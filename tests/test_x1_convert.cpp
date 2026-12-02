/* The packed file coder, the resumable pack writer and a whole conversion of a synthetic disc. */
#include "synthetic_iso.h"
#include "conversion.h"
#include "engine/zgc_arx.h"
#include "x1_convert.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static void write_file(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static void dir_record(std::vector<uint8_t> &d, int up, const char *name) {
    d.push_back(static_cast<uint8_t>(0x80 | (2 + std::strlen(name))));
    d.push_back(static_cast<uint8_t>(up));
    d.insert(d.end(), name, name + std::strlen(name));
}
static void file_record(std::vector<uint8_t> &d, const char *name, uint32_t sector, uint32_t stored, int unpacked) {
    d.push_back(static_cast<uint8_t>((unpacked >= 0 ? 0x40 : 0) | (1 + std::strlen(name))));
    d.insert(d.end(), name, name + std::strlen(name));
    for (int i = 0; i < 3; i++)
        d.push_back(static_cast<uint8_t>(sector >> (8 * i)));
    for (int i = 0; i < 4; i++)
        d.push_back(static_cast<uint8_t>(stored >> (8 * i)));
    if (unpacked >= 0)
        for (int i = 0; i < 3; i++)
            d.push_back(static_cast<uint8_t>(unpacked >> (8 * i)));
}

/* Model-like data: many repeated words, some unique ones. */
static std::vector<uint8_t> wordy(size_t words, uint32_t seed) {
    std::vector<uint8_t> data(words * 4);
    uint32_t x = seed;
    for (size_t i = 0; i < words; i++) {
        x = x * 1664525u + 1013904223u;
        uint32_t pick = (x >> 16) % 48; /* 40 frequent values of varying frequency, the rest unique */
        uint32_t value = pick < 40 ? 0x3F800000u + (pick * pick % 37) * 0x1000u : x;
        std::memcpy(&data[i * 4], &value, 4);
    }
    return data;
}

struct Group {
    std::vector<uint8_t> directory, data;
    uint32_t next_sector = 1;
    void add(const char *name, const std::vector<uint8_t> &stored, int unpacked) {
        file_record(directory, name, next_sector, static_cast<uint32_t>(stored.size()), unpacked);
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

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_x1_convert_work";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "disc");
    std::filesystem::create_directories(dir / "out");

    /* ---- The packed file coder ---- */
    for (size_t words : {1u, 2u, 31u, 1000u, 50000u}) {
        std::vector<uint8_t> plain = wordy(words, static_cast<uint32_t>(words)), expanded;
        std::vector<uint8_t> packed = zgc::arx_pack(plain.data(), plain.size());
        ZTEST_CHECK(zgc::arx_is_packed(packed.data(), packed.size()));
        ZTEST_CHECK_EQ(zgc::arx_expanded_size(packed.data()), plain.size());
        ZTEST_CHECK(zgc::arx_expand(packed.data(), packed.size(), expanded));
        ZTEST_CHECK(expanded == plain);
        /* A size that is not a multiple of four, as some volumes on the disc have. */
        plain.resize(plain.size() - 2);
        packed = zgc::arx_pack(plain.data(), plain.size());
        ZTEST_CHECK_EQ(zgc::arx_expanded_size(packed.data()), plain.size());
        ZTEST_CHECK(zgc::arx_expand(packed.data(), packed.size(), expanded));
        ZTEST_CHECK(expanded == plain);
        if (words == 50000)
            ZTEST_CHECK(packed.size() < plain.size() / 2); /* frequent words cost a few bits */
    }
    {
        /* A stream cut short, as on a disc rebuilt by other tools: refused, unless the caller lets
         * it read zero words past the end, which a trailing run of zero words then decodes to. */
        std::vector<uint8_t> plain = wordy(1000, 7), expanded;
        plain.resize(plain.size() + 64, 0);
        std::vector<uint8_t> packed = zgc::arx_pack(plain.data(), plain.size());
        std::vector<uint8_t> cut(packed.begin(), packed.end() - 4);
        size_t past_end = 99;
        ZTEST_CHECK(zgc::arx_expand(packed.data(), packed.size(), expanded, &past_end) && past_end == 0);
        ZTEST_CHECK(!zgc::arx_expand(cut.data(), cut.size(), expanded));
        ZTEST_CHECK(zgc::arx_expand(cut.data(), cut.size(), expanded, &past_end));
        ZTEST_CHECK(past_end >= 1 && expanded.size() == plain.size());
        /* More than a sector short. */
        std::vector<uint8_t> large = wordy(20000, 8);
        packed = zgc::arx_pack(large.data(), large.size());
        std::vector<uint8_t> far(packed.begin(), packed.begin() + 34 * 4 + 8);
        ZTEST_CHECK(packed.size() > far.size() + 4096);
        ZTEST_CHECK(!zgc::arx_expand(far.data(), far.size(), expanded, &past_end));
    }
    {
        /* A hand-built stream: table entry 0 (code 1 0 0), a literal, table entry 29 (code 1 1 1 1 0 1111). */
        std::vector<uint8_t> packed(34 * 4 + 8, 0);
        auto put = [&](size_t word, uint32_t v) { std::memcpy(&packed[word * 4], &v, 4); };
        put(0, 0x00585241);
        put(1, 12);
        put(2, static_cast<uint32_t>(packed.size()));
        for (uint32_t i = 0; i < 30; i++)
            put(4 + i, 0x1000 + i);
        /* bits: 100 0 111101111 -> 1000 1111 0111 1000 ... */
        put(34, 0x8F780000u);
        put(35, 0xCAFEF00Du);
        std::vector<uint8_t> expanded;
        ZTEST_CHECK(zgc::arx_expand(packed.data(), packed.size(), expanded));
        uint32_t words[3] = {};
        if (expanded.size() == 12)
            std::memcpy(words, expanded.data(), 12);
        ZTEST_CHECK_EQ(words[0], 0x1000);
        ZTEST_CHECK_EQ(words[1], 0xCAFEF00Du);
        ZTEST_CHECK_EQ(words[2], 0x1000 + 29);
        /* Damage: a stream that ends early, and a file that is not packed. */
        packed.resize(34 * 4 + 4);
        ZTEST_CHECK(!zgc::arx_expand(packed.data(), packed.size(), expanded));
        std::vector<uint8_t> plain = wordy(100, 1);
        ZTEST_CHECK(!zgc::arx_is_packed(plain.data(), plain.size()));
    }

    /* ---- The resumable pack writer ---- */
    {
        std::string path = (dir / "resume.zpk").string();
        std::vector<uint8_t> a = synthetic_iso::pattern(700000, 1), b = synthetic_iso::pattern(50000, 2),
                             c = synthetic_iso::pattern(300000, 3);
        ZpkWriter *w = zpk_writer_open_resumable(path.c_str(), ZPK_KIND_MAIN, nullptr, 3);
        ZTEST_CHECK(w != nullptr);
        ZTEST_CHECK_EQ(zpk_writer_add(w, "a", a.data(), a.size(), 0, 0), Z_OK);
        ZTEST_CHECK_EQ(zpk_writer_add(w, "b", b.data(), b.size(), 0, 0), Z_OK);
        /* The run stops inside the third entry: the writer is never finished. */
        zpk_writer_begin(w, "c", 0, 0);
        zpk_writer_append(w, c.data(), 280000);
        ZTEST_CHECK(!std::filesystem::exists(path));
        ZTEST_CHECK(std::filesystem::exists(path + ".part") && std::filesystem::exists(path + ".journal"));
        /* (The writer's files are closed and kept, as a process that was killed leaves them.) */
        zpk_writer_suspend(w);

        w = zpk_writer_open_resumable(path.c_str(), ZPK_KIND_MAIN, nullptr, 3);
        ZTEST_CHECK_EQ(zpk_writer_entry_count(w), 2);
        ZTEST_CHECK(zpk_writer_has(w, "a", 0) && zpk_writer_has(w, "b", 0) && !zpk_writer_has(w, "c", 0));
        ZTEST_CHECK_EQ(zpk_writer_add(w, "c", c.data(), c.size(), 0, 0), Z_OK);
        ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
        ZTEST_CHECK(std::filesystem::exists(path) && !std::filesystem::exists(path + ".part") &&
                    !std::filesystem::exists(path + ".journal"));
        int error = 0;
        ZpkPack *pack = zpk_open(path.c_str(), &error);
        ZTEST_CHECK(pack != nullptr);
        if (pack) {
            ZTEST_CHECK_EQ(zpk_entry_count(pack), 3);
            for (uint64_t i = 0; i < 3; i++)
                ZTEST_CHECK_EQ(zpk_verify_entry(pack, i), Z_OK);
            std::vector<uint8_t> got(c.size());
            ZTEST_CHECK_EQ(zpk_read(pack, static_cast<uint64_t>(zpk_find(pack, "c", 0)), 0, got.data(), got.size()),
                           Z_OK);
            ZTEST_CHECK(got == c);
            zpk_close(pack);
        }
    }

    /* ---- A whole conversion of a synthetic disc, interrupted and resumed ---- */
    std::string cnf = "BOOT2 = cdrom0:\\TEST_000.01;1\r\n";
    write_file(dir / "disc" / "SYSTEM.CNF", std::vector<uint8_t>(cnf.begin(), cnf.end()));
    write_file(dir / "disc" / "TEST_000.01", synthetic_iso::pattern(4000, 9));
    std::vector<uint8_t> font = synthetic_iso::pattern(10000, 1), model = wordy(6000, 5),
                         movie = synthetic_iso::pattern(600000, 7), script = synthetic_iso::pattern(3333, 8),
                         voice = wordy(2500, 6);
    std::vector<uint8_t> model_packed = zgc::arx_pack(model.data(), model.size());
    std::vector<uint8_t> voice_packed = zgc::arx_pack(voice.data(), voice.size());
    Group g0, g1, g2;
    g0.add("font1.tex", font, -1);
    dir_record(g0.directory, 0, "chr");
    g0.add("pc01.chr", model_packed, static_cast<int>(model.size()));
    g0.write(dir / "disc", 0);
    dir_record(g1.directory, 0, "mov");
    g1.add("op.pss", movie, -1);
    dir_record(g1.directory, 1, "sce");
    g1.add("ev01.evt", script, -1);
    g1.write(dir / "disc", 1);
    dir_record(g2.directory, 0, "snd");
    g2.add("v.vds", voice_packed, static_cast<int>(voice.size()));
    g2.write(dir / "disc", 2);

    int error = 0;
    ZdDisc *disc = zd_open((dir / "disc").string().c_str(), &error);
    ZTEST_CHECK(disc != nullptr);
    x1::DiscIdentity id;
    ZTEST_CHECK_EQ(x1::identify(disc, id), Z_OK);
    /* A boot program of no release of the game, whose data the catalog does not name. */
    ZTEST_CHECK(!id.release && !id.complete && !id.missing.empty());
    ZTEST_CHECK(id.variant.empty() && !id.difference.empty());
    ZTEST_CHECK_EQ(id.file_count[0] + id.file_count[1] + id.file_count[2], 5);

    x1::ConvertOptions options;
    options.output_dir = (dir / "out").string();
    x1::ConvertReport report;
    /* A disc that is not complete is refused unless the caller skips the checks. */
    ZTEST_CHECK_EQ(x1::convert_main_pack(disc, options, report), Z_ERROR_UNSUPPORTED);
    options.skip_checks = true;
    options.stop_after_files = 2;
    report = {};
    ZTEST_CHECK_EQ(x1::convert_main_pack(disc, options, report), Z_ERROR_BUSY);
    ZTEST_CHECK_EQ(report.files_written, 2);
    ZTEST_CHECK(!std::filesystem::exists(dir / "out" / "main.zpk"));
    options.stop_after_files = 0;
    int progress_calls = 0;
    options.progress = [&](const x1::ConvertProgress &) { progress_calls++; };
    report = {};
    ZTEST_CHECK_EQ(x1::convert_main_pack(disc, options, report), Z_OK);
    ZTEST_CHECK_EQ(report.files_resumed, 2);
    ZTEST_CHECK_EQ(report.files_written, 3);
    ZTEST_CHECK_EQ(progress_calls, 3);
    zd_close(disc);

    std::string verify_error;
    ZTEST_CHECK_EQ(verify_pack(report.pack_path, ConvertControl{}, verify_error), Z_OK);
    ZfsSystem *fs = zfs_create(1);
    ZTEST_CHECK_EQ(zfs_mount_pack(fs, report.pack_path.c_str(), 0, nullptr), Z_OK);
    auto read_all = [&](const char *key) {
        std::vector<uint8_t> data;
        ZfsFile *f = zfs_open(fs, key);
        if (f) {
            data.resize(static_cast<size_t>(zfs_size(f)));
            zfs_read(f, 0, data.data(), zfs_size(f));
            zfs_close(f);
        }
        return data;
    };
    ZTEST_CHECK(read_all("data\\font1.tex") == font);
    ZTEST_CHECK(read_all("data\\chr\\pc01.chr") == model); /* stored expanded */
    ZTEST_CHECK(read_all("data\\mov\\op.pss") == movie);
    ZTEST_CHECK(read_all("data\\sce\\ev01.evt") == script);
    ZTEST_CHECK(read_all("data\\snd\\v.vds") == voice);
    ZfsFile *movie_file = zfs_open(fs, "data\\mov\\op.pss");
    ZTEST_CHECK(movie_file && (zfs_flags(movie_file) & ZPK_ENTRY_RAW));
    zfs_close(movie_file);
    std::vector<uint8_t> manifest = read_all(".manifest");
    std::string manifest_text(manifest.begin(), manifest.end());
    ZTEST_CHECK(manifest_text.find("entry_count = 5") != std::string::npos);
    ZTEST_CHECK(manifest_text.find("boot_file = \"TEST_000.01\"") != std::string::npos);
    zfs_destroy(fs);

    /* A damaged pack fails verification. */
    {
        std::ifstream in(report.pack_path, std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        for (size_t i = 300; i < 340; i++)
            bytes[i] ^= 0xFF;
        write_file(dir / "out" / "damaged.zpk", bytes);
        ZTEST_CHECK(verify_pack((dir / "out" / "damaged.zpk").string(), ConvertControl{}, verify_error) != Z_OK);
    }
    std::filesystem::remove_all(dir);
    ZTEST_END();
}
