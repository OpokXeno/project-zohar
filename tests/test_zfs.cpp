#include "synthetic_iso.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using synthetic_iso::pattern;

static void write_file(const std::filesystem::path &path, const std::vector<uint8_t> &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

static std::vector<uint8_t> read_all(ZfsSystem *fs, const char *key) {
    std::vector<uint8_t> data;
    ZfsFile *f = zfs_open(fs, key);
    if (!f)
        return data;
    data.resize(static_cast<size_t>(zfs_size(f)));
    if (zfs_read(f, 0, data.data(), zfs_size(f)) != Z_OK)
        data.clear();
    zfs_close(f);
    return data;
}

int main(int argc, char **argv) {
    std::filesystem::path dir = std::filesystem::path(argc > 1 ? argv[1] : ".") / "test_zfs_work";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "loose" / "data");
    std::string main_path = (dir / "main.zpk").string();
    std::string over_path = (dir / "over.zpk").string();

    std::vector<uint8_t> small = pattern(1000, 1);
    std::vector<uint8_t> large = pattern(900000, 2); /* several chunks */
    std::vector<uint8_t> movie = pattern(300000, 3);
    std::vector<uint8_t> disc1 = pattern(5000, 4), disc2 = pattern(6000, 5);
    std::vector<uint8_t> twin = pattern(70000, 6);
    uint8_t identity[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    uint8_t twin_key[16] = {0xAB, 0xCD, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0xEF};

    /* ---- Round trip ---- */
    ZpkWriter *w = zpk_writer_create(main_path.c_str(), ZPK_KIND_MAIN, identity, 3);
    ZTEST_CHECK(w != nullptr);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "data\\small.bin", small.data(), small.size(), 0, 0), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_begin(w, "data\\large.bin", 0, 0), Z_OK);
    for (size_t at = 0; at < large.size(); at += 77777)
        ZTEST_CHECK_EQ(zpk_writer_append(w, &large[at], std::min<size_t>(77777, large.size() - at)), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_end(w), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "mov\\intro.pss", movie.data(), movie.size(), 0, ZPK_ENTRY_RAW), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "data\\disc.bin", disc1.data(), disc1.size(), 1, 0), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "data\\disc.bin", disc2.data(), disc2.size(), 2, 0), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "empty", nullptr, 0, 0, 0), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_add(w, "abcd000102030405060708090a0b0cef", twin.data(), twin.size(), 0, 0), Z_OK);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);

    int error = 0;
    ZpkPack *pack = zpk_open(main_path.c_str(), &error);
    ZTEST_CHECK(pack != nullptr);
    if (!pack)
        ZTEST_END();
    ZTEST_CHECK_EQ(zpk_kind(pack), ZPK_KIND_MAIN);
    ZTEST_CHECK_EQ(zpk_entry_count(pack), 7);
    uint8_t got_identity[16];
    zpk_identity(pack, got_identity);
    ZTEST_CHECK(std::memcmp(identity, got_identity, 16) == 0);
    for (uint64_t i = 0; i < zpk_entry_count(pack); i++)
        ZTEST_CHECK_EQ(zpk_verify_entry(pack, i), Z_OK);
    /* Exact-case lookup. */
    ZTEST_CHECK(zpk_find(pack, "data\\small.bin", 0) >= 0);
    ZTEST_CHECK(zpk_find(pack, "DATA\\SMALL.BIN", 0) < 0);
    ZTEST_CHECK(zpk_find(pack, "data\\disc.bin", 0) < 0); /* no common entry, no disc selected */
    ZpkEntryInfo info;
    zpk_entry_info(pack, static_cast<uint64_t>(zpk_find(pack, "mov\\intro.pss", 0)), &info);
    ZTEST_CHECK_EQ(info.flags, ZPK_ENTRY_RAW);
    ZTEST_CHECK_EQ(info.size, movie.size());
    /* The compressible data really got smaller, the raw entry did not shrink the file below its size. */
    ZTEST_CHECK(std::filesystem::file_size(main_path) < small.size() + large.size() + movie.size() + twin.size());
    /* A file read in small pieces gives the same bytes and expands each compressed chunk once. */
    {
        uint64_t index = static_cast<uint64_t>(zpk_find(pack, "data\\large.bin", 0));
        std::vector<uint8_t> pieces(large.size());
        ZpkCounters before = {}, after = {};
        zpk_counters(&before);
        for (size_t at = 0; at < large.size(); at += 4096)
            ZTEST_CHECK_EQ(zpk_read(pack, index, at, &pieces[at], std::min<size_t>(4096, large.size() - at)), Z_OK);
        zpk_counters(&after);
        ZTEST_CHECK(pieces == large);
        const uint64_t chunks = (large.size() + ZPK_CHUNK_SIZE - 1) / ZPK_CHUNK_SIZE;
        ZTEST_CHECK_EQ(after.reads - before.reads, (large.size() + 4095) / 4096);
        ZTEST_CHECK(after.chunks_expanded - before.chunks_expanded >= 1);
        ZTEST_CHECK(after.chunks_expanded - before.chunks_expanded <= chunks);
        ZTEST_CHECK(after.bytes_expanded - before.bytes_expanded <= chunks * ZPK_CHUNK_SIZE);
        ZTEST_CHECK(after.read_ns > before.read_ns);
    }
    /* Reads at any offset, inside a chunk, across one or two chunk borders and up to the end, of
     * a compressed entry and of an entry stored as it is. */
    {
        const uint64_t chunk = ZPK_CHUNK_SIZE;
        struct Case {
            const char *key;
            const std::vector<uint8_t> *data;
        } cases[] = {{"data\\large.bin", &large}, {"mov\\intro.pss", &movie}};
        for (const Case &c : cases) {
            uint64_t index = static_cast<uint64_t>(zpk_find(pack, c.key, 0));
            const uint64_t size = c.data->size();
            /* Offset and length, the length cut at the end of the entry. */
            const uint64_t spans[][2] = {{0, size},     {1, size},        {chunk - 100, 200}, {chunk - 1, 2},
                                         {chunk, 1},    {chunk - 1, 1},   {12345, 3},         {size - 1, 1},
                                         {size - 5000, 5000}, {chunk / 2, chunk}, {chunk - 7, chunk + 14},
                                         {size, 0}};
            for (const auto &span : spans) {
                const uint64_t at = span[0];
                const size_t length = static_cast<size_t>(std::min(span[1], size - at));
                std::vector<uint8_t> got(length + 1, 0xEE);
                ZTEST_CHECK_EQ(zpk_read(pack, index, at, got.data(), length), Z_OK);
                ZTEST_CHECK(std::memcmp(got.data(), c.data->data() + at, length) == 0);
                ZTEST_CHECK_EQ(got[length], 0xEE); /* nothing written past the request */
            }
            uint8_t byte = 0;
            ZTEST_CHECK_EQ(zpk_read(pack, index, size, &byte, 1), Z_ERROR_RANGE);
            ZTEST_CHECK_EQ(zpk_read(pack, index, size - 1, &byte, 2), Z_ERROR_RANGE);
        }
        /* The large entry spans three chunks and the stored one two: both readings above crossed borders. */
        ZTEST_CHECK(large.size() > 2 * chunk && movie.size() > chunk);
    }
    /* Two threads read pieces of both entries at once, each with its own kept chunk. */
    {
        uint64_t large_index = static_cast<uint64_t>(zpk_find(pack, "data\\large.bin", 0));
        uint64_t movie_index = static_cast<uint64_t>(zpk_find(pack, "mov\\intro.pss", 0));
        std::atomic<int> wrong{0}, failed{0};
        auto reader = [&](uint32_t seed) {
            std::vector<uint8_t> got(70000);
            for (int i = 0; i < 3000; i++) {
                seed = seed * 1103515245u + 12345u;
                const bool use_large = (seed >> 30) & 1;
                const std::vector<uint8_t> &data = use_large ? large : movie;
                const uint64_t index = use_large ? large_index : movie_index;
                seed = seed * 1103515245u + 12345u;
                const size_t size = 1 + (seed >> 8) % got.size();
                seed = seed * 1103515245u + 12345u;
                const size_t offset = (seed >> 4) % (data.size() - size + 1);
                if (zpk_read(pack, index, offset, got.data(), size) != Z_OK)
                    failed++;
                else if (std::memcmp(got.data(), data.data() + offset, size) != 0)
                    wrong++;
            }
        };
        std::thread first(reader, 11u), second(reader, 29u);
        first.join();
        second.join();
        ZTEST_CHECK_EQ(failed.load(), 0);
        ZTEST_CHECK_EQ(wrong.load(), 0);
    }
    zpk_close(pack);

    /* A duplicate key is refused. */
    w = zpk_writer_create(over_path.c_str(), ZPK_KIND_OVERRIDE, nullptr, 3);
    zpk_writer_add(w, "a", small.data(), 10, 0, 0);
    zpk_writer_add(w, "a", small.data(), 20, 0, 0);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_ERROR_INVALID_ARGUMENT);
    ZTEST_CHECK(!std::filesystem::exists(over_path));

    /* ---- File system: packs, override order, folders, discs ---- */
    std::vector<uint8_t> small_override = pattern(1200, 7), small_loose = pattern(1300, 8);
    w = zpk_writer_create(over_path.c_str(), ZPK_KIND_OVERRIDE, nullptr, 3);
    zpk_writer_add(w, "data\\small.bin", small_override.data(), small_override.size(), 0, 0);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
    write_file(dir / "loose" / "data" / "small.bin", small_loose);

    ZfsSystem *fs = zfs_create(2);
    ZTEST_CHECK_EQ(zfs_mount_pack(fs, main_path.c_str(), 0, nullptr), Z_OK);
    ZTEST_CHECK(read_all(fs, "data\\small.bin") == small);
    ZTEST_CHECK(read_all(fs, "data\\large.bin") == large);
    ZTEST_CHECK(read_all(fs, "mov\\intro.pss") == movie);
    ZTEST_CHECK(zfs_open(fs, "data\\absent.bin") == nullptr);
    ZTEST_CHECK(zfs_open(fs, "data\\disc.bin") == nullptr);
    zfs_set_disc(fs, 1);
    ZTEST_CHECK(read_all(fs, "data\\disc.bin") == disc1);
    zfs_set_disc(fs, 2);
    ZTEST_CHECK(read_all(fs, "data\\disc.bin") == disc2);
    ZfsFile *empty = zfs_open(fs, "empty");
    ZTEST_CHECK(empty != nullptr && zfs_size(empty) == 0);
    zfs_close(empty);

    /* A read across a chunk boundary, and one past the end. */
    ZfsFile *f = zfs_open(fs, "data\\large.bin");
    std::vector<uint8_t> part(100000);
    ZTEST_CHECK_EQ(zfs_read(f, 200000, part.data(), 100000), Z_OK);
    ZTEST_CHECK(std::memcmp(part.data(), &large[200000], 100000) == 0);
    ZTEST_CHECK_EQ(zfs_read(f, 899999, part.data(), 2), Z_ERROR_RANGE);

    /* Asynchronous reads: several at once, with progress and completion. */
    std::vector<uint8_t> a(large.size()), b(300000);
    ZfsJob *ja = zfs_read_async(f, 0, a.data(), static_cast<int64_t>(a.size()));
    ZfsJob *jb = zfs_read_async(f, 600000, b.data(), 300000);
    ZTEST_CHECK_EQ(zfs_job_wait(ja), Z_OK);
    ZTEST_CHECK_EQ(zfs_job_wait(jb), Z_OK);
    int64_t done = 0;
    ZTEST_CHECK_EQ(zfs_job_poll(ja, &done), 1);
    ZTEST_CHECK_EQ(done, large.size());
    ZTEST_CHECK(a == large);
    ZTEST_CHECK(std::memcmp(b.data(), &large[600000], 300000) == 0);
    zfs_job_release(ja);
    zfs_job_release(jb);
    ZfsJob *bad = zfs_read_async(f, 800000, a.data(), 200000); /* past the end */
    ZTEST_CHECK_EQ(zfs_job_wait(bad), Z_ERROR_RANGE);
    zfs_job_release(bad);
    ZfsJob *cancelled = zfs_read_async(f, 0, a.data(), static_cast<int64_t>(a.size()));
    zfs_job_cancel(cancelled);
    int cancel_result = zfs_job_wait(cancelled);
    ZTEST_CHECK(cancel_result == Z_OK || cancel_result == Z_ERROR_BUSY);
    zfs_job_release(cancelled);
    /* In a deterministic run a cancelled read is read whole: what it leaves in its buffer does not
     * depend on how far the worker had come. */
    zfs_set_reads_complete_at_poll(fs, true);
    std::fill(a.begin(), a.end(), 0);
    cancelled = zfs_read_async(f, 0, a.data(), static_cast<int64_t>(a.size()));
    zfs_job_cancel(cancelled);
    ZTEST_CHECK_EQ(zfs_job_wait(cancelled), Z_OK);
    ZTEST_CHECK(a == large);
    zfs_job_release(cancelled);
    zfs_set_reads_complete_at_poll(fs, false);
    zfs_close(f);

    /* Higher priority wins, whatever the mount order. */
    ZTEST_CHECK_EQ(zfs_mount_pack(fs, over_path.c_str(), 10, nullptr), Z_OK);
    ZTEST_CHECK(read_all(fs, "data\\small.bin") == small_override);
    ZTEST_CHECK(read_all(fs, "data\\large.bin") == large);
    ZTEST_CHECK_EQ(zfs_mount_folder(fs, (dir / "loose").string().c_str(), 20, ZFS_FOLDER_SLASHES), Z_OK);
    ZTEST_CHECK(read_all(fs, "data\\small.bin") == small_loose);
    ZTEST_CHECK(zfs_open(fs, "..\\main.zpk") == nullptr);

    /* Twins by content key. */
    const void *twin_data = nullptr;
    size_t twin_size = 0;
    ZTEST_CHECK_EQ(zfs_twin_open(fs, twin_key, &twin_data, &twin_size), Z_OK);
    ZTEST_CHECK_EQ(twin_size, twin.size());
    ZTEST_CHECK(twin_data && std::memcmp(twin_data, twin.data(), twin.size()) == 0);
    const void *again = nullptr;
    ZTEST_CHECK_EQ(zfs_twin_open(fs, twin_key, &again, &twin_size), Z_OK);
    ZTEST_CHECK(again == twin_data);
    zfs_twin_release(fs, again);
    zfs_twin_release(fs, twin_data);
    twin_key[0] = 0;
    ZTEST_CHECK_EQ(zfs_twin_open(fs, twin_key, &twin_data, &twin_size), Z_ERROR_NOT_FOUND);
    zfs_destroy(fs);

    /* ---- Damage ---- */
    {
        /* A flipped byte inside a compressed chunk: the entry reports an error, others still read. */
        std::ifstream in(main_path, std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        std::vector<uint8_t> damaged = bytes;
        for (size_t i = 2000; i < 2400; i++)
            damaged[i] ^= 0xFF; /* inside large.bin's first chunks */
        write_file(dir / "damaged.zpk", damaged);
        pack = zpk_open((dir / "damaged.zpk").string().c_str(), &error);
        ZTEST_CHECK(pack != nullptr);
        if (pack) {
            int bad_entries = 0;
            for (uint64_t i = 0; i < zpk_entry_count(pack); i++)
                bad_entries += zpk_verify_entry(pack, i) != Z_OK;
            ZTEST_CHECK_EQ(bad_entries, 1);
            zpk_close(pack);
        }
        /* A truncated file and a wrong magic are refused. */
        std::vector<uint8_t> truncated(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(bytes.size() / 2));
        write_file(dir / "truncated.zpk", truncated);
        ZTEST_CHECK(zpk_open((dir / "truncated.zpk").string().c_str(), &error) == nullptr);
        ZTEST_CHECK_EQ(error, Z_ERROR_CORRUPT);
        bytes[0] = 'X';
        write_file(dir / "magic.zpk", bytes);
        ZTEST_CHECK(zpk_open((dir / "magic.zpk").string().c_str(), &error) == nullptr);
        ZTEST_CHECK_EQ(error, Z_ERROR_FORMAT);
        bytes[0] = 'Z';
        bytes[4] = 99;
        write_file(dir / "version.zpk", bytes);
        ZTEST_CHECK(zpk_open((dir / "version.zpk").string().c_str(), &error) == nullptr);
        ZTEST_CHECK_EQ(error, Z_ERROR_UNSUPPORTED);
    }

    /* ---- Override mounts and layers ---- */
    {
        std::filesystem::create_directories(dir / "mod" / "data");
        std::filesystem::create_directories(dir / "mod" / "twin" / "data");
        std::vector<uint8_t> modded = pattern(900, 9), twin_entry = pattern(16, 10);
        write_file(dir / "mod" / "data" / "small.bin", modded);
        write_file(dir / "mod" / "twin" / "data" / "font.tex", twin_entry);
        ZfsSystem *layered = zfs_create(1);
        ZTEST_CHECK_EQ(zfs_mount_pack(layered, main_path.c_str(), 0, nullptr), Z_OK);
        ZfsOverrideInfo info = {};
        ZTEST_CHECK_EQ(zfs_mount_override(layered, over_path.c_str(), ZFS_OVERRIDE_PRIORITY, &info), Z_OK);
        ZTEST_CHECK(!info.folder && info.entry_count == 1);
        ZTEST_CHECK_EQ(zfs_mount_override(layered, (dir / "mod").string().c_str(), ZFS_OVERRIDE_PRIORITY + 1, &info),
                       Z_OK);
        ZTEST_CHECK(info.folder && info.entry_count == 2);
        /* A missing path and a damaged pack mount nothing. */
        ZTEST_CHECK_EQ(zfs_mount_override(layered, (dir / "absent").string().c_str(), ZFS_OVERRIDE_PRIORITY + 2, &info),
                       Z_ERROR_NOT_FOUND);
        ZTEST_CHECK_EQ(
            zfs_mount_override(layered, (dir / "damaged.zpk").string().c_str(), ZFS_OVERRIDE_PRIORITY + 3, &info),
            Z_ERROR_CORRUPT);
        /* The later override wins, the one below it and the game's pack stay reachable by layer. */
        ZTEST_CHECK(read_all(layered, "data\\small.bin") == modded);
        ZTEST_CHECK(read_all(layered, "data\\large.bin") == large);
        ZTEST_CHECK(read_all(layered, "twin:data\\font.tex") == twin_entry);
        const std::vector<uint8_t> *expected[] = {&modded, &small_override, &small};
        for (int depth = 0; depth < 3; depth++) {
            ZfsFile *layer = zfs_open_layer(layered, "data\\small.bin", depth);
            ZTEST_CHECK(layer != nullptr);
            if (!layer)
                continue;
            std::vector<uint8_t> got(static_cast<size_t>(zfs_size(layer)));
            ZTEST_CHECK_EQ(zfs_read(layer, 0, got.data(), zfs_size(layer)), Z_OK);
            ZTEST_CHECK(got == *expected[depth]);
            zfs_close(layer);
        }
        ZTEST_CHECK(zfs_open_layer(layered, "data\\small.bin", 3) == nullptr);
        ZTEST_CHECK(zfs_open_layer(layered, "data\\large.bin", 1) == nullptr);
        zfs_destroy(layered);
    }

    std::filesystem::remove_all(dir);
    ZTEST_END();
}
