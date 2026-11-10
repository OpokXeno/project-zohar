/* The render pack: a synthetic disc with two fonts is converted, and the twins are built from
 * its main pack and found by content key and by game path. */
#include "x1_convert.h"
#include "x1_font_twin.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static void write_file(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static void file_record(std::vector<uint8_t> &d, const char *name, uint32_t sector, uint32_t stored) {
    d.push_back(static_cast<uint8_t>(1 + std::strlen(name)));
    d.insert(d.end(), name, name + std::strlen(name));
    for (int i = 0; i < 3; i++)
        d.push_back(static_cast<uint8_t>(sector >> (8 * i)));
    for (int i = 0; i < 4; i++)
        d.push_back(static_cast<uint8_t>(stored >> (8 * i)));
}

struct Group {
    std::vector<uint8_t> directory, data;
    uint32_t next_sector = 1;
    void add(const char *name, const std::vector<uint8_t> &stored) {
        file_record(directory, name, next_sector, static_cast<uint32_t>(stored.size()));
        size_t at = data.size();
        data.resize(at + (stored.size() + 2047) / 2048 * 2048, 0);
        std::memcpy(&data[at], stored.data(), stored.size());
        next_sector += static_cast<uint32_t>((stored.size() + 2047) / 2048);
    }
    void write(const std::filesystem::path &dir, int group) {
        directory.push_back(0);
        directory.resize(2048, 0);
        write_file(dir / ("ARCHIVE." + std::to_string(group) + "0"), directory);
        write_file(dir / ("ARCHIVE." + std::to_string(group) + "1"), data);
    }
    Group() { directory.push_back(1); }
};

/* A font whose cell n is filled with one level that depends on n and the seed. */
static std::vector<uint8_t> synthetic_font(uint32_t seed) {
    std::vector<uint8_t> sheets[x1::kFontSheetCount];
    for (auto &sheet : sheets)
        sheet.assign(static_cast<size_t>(x1::kFontSheetWidth) * x1::kFontSheetHeight, 0);
    for (uint32_t cell = 0; cell < 4096; cell++)
        for (uint32_t y = 0; y < 24; y++)
            for (uint32_t x = 0; x < 20; x++)
                sheets[cell >> 10][static_cast<size_t>(((cell >> 5) & 31) * 24 + y) * 640 + (cell & 31) * 20 + x] =
                    static_cast<uint8_t>((cell + seed + (x == y)) % 4 * 85);
    uint8_t widths[512];
    for (int i = 0; i < 512; i++)
        widths[i] = static_cast<uint8_t>(i + seed);
    return x1::encode_font_file(sheets, widths);
}

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_x1_render_pack_work";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "disc");
    std::filesystem::create_directories(dir / "out");

    std::string cnf = "BOOT2 = cdrom0:\\TEST_000.01;1\r\n";
    write_file(dir / "disc" / "SYSTEM.CNF", std::vector<uint8_t>(cnf.begin(), cnf.end()));
    write_file(dir / "disc" / "TEST_000.01", std::vector<uint8_t>(4000, 7));
    std::vector<uint8_t> font0 = synthetic_font(1), font1 = synthetic_font(2), other(5000, 3);
    Group g0, g1, g2;
    g0.add("font1.tex", font1);
    g0.add("other.bin", other);
    g0.write(dir / "disc", 0);
    g1.add("font0.tex", font0);
    g1.write(dir / "disc", 1);
    g2.add("last.bin", other);
    g2.write(dir / "disc", 2);

    int error = 0;
    ZdDisc *disc = zd_open((dir / "disc").string().c_str(), &error);
    ZTEST_CHECK(disc != nullptr);
    x1::ConvertOptions options;
    options.output_dir = (dir / "out").string();
    options.allow_unknown_disc = true;
    x1::ConvertReport report;
    ZTEST_CHECK_EQ(x1::convert_main_pack(disc, options, report), Z_OK);
    zd_close(disc);

    /* ---- The render pack from the main pack ---- */
    int progress_calls = 0;
    options.progress = [&](const x1::ConvertProgress &p) { progress_calls += !std::strcmp(p.stage, "twins"); };
    x1::RenderPackReport render;
    ZTEST_CHECK_EQ(x1::build_render_pack(report.pack_path, options, render), Z_OK);
    ZTEST_CHECK_EQ(render.twins_written, 2);
    ZTEST_CHECK_EQ(render.paths_written, 2);
    ZTEST_CHECK_EQ(render.sources_missing, 0);
    ZTEST_CHECK(render.notes.empty());
    ZTEST_CHECK_EQ(progress_calls, 2);
    ZTEST_CHECK(render.pack_path == (dir / "out" / "render.zpk").string());
    options.progress = nullptr;
    std::string verify_error;
    ZTEST_CHECK_EQ(x1::verify_pack(render.pack_path, options, verify_error), Z_OK);

    ZpkPack *pack = zpk_open(render.pack_path.c_str(), &error);
    ZTEST_CHECK(pack != nullptr);
    if (pack) {
        ZTEST_CHECK_EQ(zpk_kind(pack), ZPK_KIND_RENDER);
        ZTEST_CHECK_EQ(zpk_entry_count(pack), 5); /* two twins, two paths, the manifest */
        int64_t index = zpk_find(pack, ".manifest", 0);
        ZTEST_CHECK(index >= 0);
        if (index >= 0) {
            ZpkEntryInfo info;
            zpk_entry_info(pack, static_cast<uint64_t>(index), &info);
            std::string text(static_cast<size_t>(info.size), '\0');
            zpk_read(pack, static_cast<uint64_t>(index), 0, text.data(), text.size());
            ZTEST_CHECK(text.find("format = \"zohar render pack\"") != std::string::npos);
            ZTEST_CHECK(text.find("twin_count = 2") != std::string::npos);
            ZTEST_CHECK(text.find("font_twin_version = 1") != std::string::npos);
        }
        zpk_close(pack);
    }

    /* ---- Found by the file system, by content key and by path ---- */
    ZfsSystem *fs = zfs_create(1);
    ZTEST_CHECK_EQ(zfs_mount_pack(fs, report.pack_path.c_str(), 0, nullptr), Z_OK);
    ZTEST_CHECK_EQ(zfs_mount_pack(fs, render.pack_path.c_str(), 0, nullptr), Z_OK);
    const std::vector<uint8_t> *fonts[2] = {&font0, &font1};
    const char *paths[2] = {"twin:data\\font0.tex", "twin:data\\font1.tex"};
    for (int i = 0; i < 2; i++) {
        uint8_t key[16], stored_key[16] = {};
        x1::content_key(fonts[i]->data(), fonts[i]->size(), key);
        ZfsFile *file = zfs_open(fs, paths[i]);
        ZTEST_CHECK(file != nullptr);
        if (file) {
            ZTEST_CHECK_EQ(zfs_size(file), 16);
            ZTEST_CHECK_EQ(zfs_read(file, 0, stored_key, 16), Z_OK);
            zfs_close(file);
        }
        ZTEST_CHECK(std::memcmp(key, stored_key, 16) == 0);
        ZTEST_CHECK_EQ(x1::twin_entry_name(key).size(), 32);
        const void *data = nullptr;
        size_t size = 0;
        ZTEST_CHECK_EQ(zfs_twin_open(fs, key, &data, &size), Z_OK);
        x1::FontTwinView view;
        std::string why;
        ZTEST_CHECK(data && x1::parse_font_twin(static_cast<const uint8_t *>(data), size, view, why));
        if (view.sheets) {
            std::vector<uint8_t> expected;
            ZTEST_CHECK(x1::build_font_twin(fonts[i]->data(), fonts[i]->size(), expected, why));
            ZTEST_CHECK(expected.size() == size && std::memcmp(expected.data(), data, size) == 0);
            uint32_t s = 0, x = 0, y = 0;
            view.cell_rect(1234, s, x, y);
            ZTEST_CHECK_EQ(view.sheet(s)[static_cast<size_t>(y + 3) * view.sheet_width + x + 9],
                           (1234 + i + 1) % 4 * 85);
        }
        if (data)
            zfs_twin_release(fs, data);
    }
    zfs_destroy(fs);

    /* ---- A main pack whose font is not a font: noted and skipped. One without fonts: an
     * empty render pack ---- */
    {
        std::string path = (dir / "plain.zpk").string();
        ZpkWriter *w = zpk_writer_create(path.c_str(), ZPK_KIND_MAIN, nullptr, 3);
        zpk_writer_add(w, "data\\font1.tex", other.data(), other.size(), 0, 0);
        std::vector<uint8_t> damaged = font0;
        damaged[12] ^= 0x40;
        zpk_writer_add(w, "data\\font0.tex", damaged.data(), damaged.size(), 0, 0);
        ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
        std::filesystem::create_directories(dir / "out2");
        options.output_dir = (dir / "out2").string();
        x1::RenderPackReport r;
        ZTEST_CHECK_EQ(x1::build_render_pack(path, options, r), Z_OK);
        ZTEST_CHECK_EQ(r.twins_written, 0);
        ZTEST_CHECK_EQ(r.notes.size(), 2);
        ZTEST_CHECK_EQ(x1::verify_pack(r.pack_path, options, verify_error), Z_OK);
        /* A render pack is not a source of twins. */
        x1::RenderPackReport r2;
        ZTEST_CHECK_EQ(x1::build_render_pack(render.pack_path, options, r2), Z_ERROR_FORMAT);
        ZTEST_CHECK(x1::build_render_pack((dir / "none.zpk").string(), options, r2) != Z_OK);
    }
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
