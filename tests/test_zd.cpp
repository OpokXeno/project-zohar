#include "synthetic_iso.h"
#include "zohar/zd.h"
#include "ztest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static std::vector<std::string> listed;
static void on_entry(void *, const char *name, const ZdExtent *extent) {
    listed.push_back(std::string(name) + (extent->is_directory ? "/" : ""));
}

static void write_file(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static void check_disc(ZdDisc *disc, const std::vector<uint8_t> &big, bool is_image) {
    ZdDiscInfo info;
    ZTEST_CHECK_EQ(zd_info(disc, &info), Z_OK);
    ZTEST_CHECK_STR(info.boot_file, "TEST_000.01");
    if (is_image)
        ZTEST_CHECK_STR(info.volume_id, "SYNTHETIC");

    listed.clear();
    ZTEST_CHECK_EQ(zd_list(disc, "", on_entry, nullptr), Z_OK);
    ZTEST_CHECK_EQ(listed.size(), 4);
    if (listed.size() == 4) {
        ZTEST_CHECK_STR(listed[0].c_str(), "BIG.BIN");
        ZTEST_CHECK_STR(listed[1].c_str(), "DATA/");
        ZTEST_CHECK_STR(listed[2].c_str(), "SYSTEM.CNF");
        ZTEST_CHECK_STR(listed[3].c_str(), "TEST_000.01");
    }

    ZdExtent extent;
    ZTEST_CHECK_EQ(zd_find_file(disc, "big.bin;1", &extent), Z_OK);
    ZTEST_CHECK_EQ(extent.size, big.size());
    /* A read that starts and ends inside sectors. */
    std::vector<uint8_t> part(5000);
    ZTEST_CHECK_EQ(zd_read(disc, &extent, 1000, part.data(), part.size()), Z_OK);
    ZTEST_CHECK(std::memcmp(part.data(), big.data() + 1000, part.size()) == 0);
    std::vector<uint8_t> all(big.size());
    ZTEST_CHECK_EQ(zd_read(disc, &extent, 0, all.data(), all.size()), Z_OK);
    ZTEST_CHECK(all == big);
    ZTEST_CHECK_EQ(zd_read(disc, &extent, big.size() - 10, part.data(), 11), Z_ERROR_RANGE);

    ZTEST_CHECK_EQ(zd_find_file(disc, "\\DATA\\INNER.DAT", &extent), Z_OK);
    ZTEST_CHECK_EQ(extent.size, 3000);
    ZTEST_CHECK_EQ(zd_find_file(disc, "DATA/MISSING.DAT", &extent), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zd_find_file(disc, "BIG.BIN/X", &extent), Z_ERROR_NOT_FOUND);

    uint8_t h1[16], h2[16];
    ZTEST_CHECK_EQ(zd_hash_file(disc, "BIG.BIN", h1), Z_OK);
    ZTEST_CHECK_EQ(zd_hash_file(disc, "DATA/INNER.DAT", h2), Z_OK);
    ZTEST_CHECK(std::memcmp(h1, h2, 16) != 0);
}

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_zd_work";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "tree" / "DATA");

    std::string cnf = "BOOT2 = cdrom0:\\TEST_000.01;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n";
    std::vector<uint8_t> cnf_bytes(cnf.begin(), cnf.end());
    std::vector<uint8_t> big = synthetic_iso::pattern(300000, 1);
    std::vector<uint8_t> boot = synthetic_iso::pattern(5000, 2);
    std::vector<uint8_t> inner = synthetic_iso::pattern(3000, 3);
    std::vector<uint8_t> image = synthetic_iso::build(
        {{"SYSTEM.CNF", cnf_bytes}, {"TEST_000.01", boot}, {"BIG.BIN", big}}, {{"INNER.DAT", inner}});
    write_file(dir / "test.iso", image);
    write_file(dir / "tree" / "SYSTEM.CNF", cnf_bytes);
    write_file(dir / "tree" / "TEST_000.01", boot);
    write_file(dir / "tree" / "BIG.BIN", big);
    write_file(dir / "tree" / "DATA" / "INNER.DAT", inner);

    int error = 0;
    ZdDisc *iso = zd_open((dir / "test.iso").string().c_str(), &error);
    ZTEST_CHECK(iso != nullptr);
    if (iso) {
        check_disc(iso, big, true);
        ZdDiscInfo info;
        zd_info(iso, &info);
        ZTEST_CHECK_EQ(info.kind, ZD_KIND_ISO);
        ZTEST_CHECK_EQ(info.layer_count, 1);
        ZTEST_CHECK_EQ(info.sector_count, image.size() / 2048);
        uint8_t sector[2048];
        ZTEST_CHECK_EQ(zd_read_sectors(iso, 16, 1, sector), Z_OK);
        ZTEST_CHECK(std::memcmp(sector + 1, "CD001", 5) == 0);
        ZTEST_CHECK_EQ(zd_read_sectors(iso, info.sector_count, 1, sector), Z_ERROR_RANGE);
    }

    ZdDisc *folder = zd_open((dir / "tree").string().c_str(), &error);
    ZTEST_CHECK(folder != nullptr);
    if (folder) {
        check_disc(folder, big, false);
        uint8_t a[16], b[16];
        /* The same bytes hash the same through both kinds of source. */
        if (iso) {
            zd_hash_file(iso, "BIG.BIN", a);
            zd_hash_file(folder, "BIG.BIN", b);
            ZTEST_CHECK(std::memcmp(a, b, 16) == 0);
        }
        uint8_t sector[2048];
        ZTEST_CHECK_EQ(zd_read_sectors(folder, 0, 1, sector), Z_ERROR_UNSUPPORTED);
        zd_close(folder);
    }
    if (iso)
        zd_close(iso);

    /* Two layers: a second volume appended, announced by the first volume's size. */
    {
        std::vector<uint8_t> far = synthetic_iso::pattern(70000, 5);
        std::vector<uint8_t> second = synthetic_iso::build({{"FAR.BIN", far}}, {{"DEEP.BIN", inner}}, "LAYER1");
        std::vector<uint8_t> both = image;
        uint32_t layer_break = static_cast<uint32_t>(both.size() / 2048);
        synthetic_iso::put_u32_both(&both[16 * 2048 + 80], layer_break + 16);
        both.insert(both.end(), second.begin(), second.end());
        write_file(dir / "two.iso", both);
        ZdDisc *two = zd_open((dir / "two.iso").string().c_str(), &error);
        ZTEST_CHECK(two != nullptr);
        if (two) {
            ZdDiscInfo info;
            zd_info(two, &info);
            ZTEST_CHECK_EQ(info.layer_count, 2);
            ZTEST_CHECK_EQ(info.layer_break, layer_break);
            ZdExtent extent;
            ZTEST_CHECK_EQ(zd_find_file(two, "FAR.BIN", &extent), Z_OK);
            std::vector<uint8_t> got(far.size());
            ZTEST_CHECK_EQ(zd_read(two, &extent, 0, got.data(), got.size()), Z_OK);
            ZTEST_CHECK(got == far);
            ZTEST_CHECK_EQ(zd_find_file(two, "BIG.BIN", &extent), Z_OK);
            /* Both layers have a DATA directory. The first one found wins, as on the console. */
            ZTEST_CHECK_EQ(zd_find_file(two, "DATA/INNER.DAT", &extent), Z_OK);
            zd_close(two);
        }
    }

    /* Not an image. */
    write_file(dir / "junk.iso", synthetic_iso::pattern(100000, 9));
    ZTEST_CHECK(zd_open((dir / "junk.iso").string().c_str(), &error) == nullptr);
    ZTEST_CHECK_EQ(error, Z_ERROR_FORMAT);
    ZTEST_CHECK(zd_open((dir / "absent.iso").string().c_str(), &error) == nullptr);
    ZTEST_CHECK_EQ(error, Z_ERROR_NOT_FOUND);

    std::filesystem::remove_all(dir);
    ZTEST_END();
}
