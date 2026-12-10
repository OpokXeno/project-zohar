/* The packs of a game's discs while a session runs (app/disc_packs.h): a pack present at the start
 * is mounted, a pack that is absent, still being written or cut is not, and one that appears whole
 * is mounted by a later look, once, no sooner than the interval allows. */
#include "disc_packs.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace stdfs = std::filesystem;

static const char *kOne = "disc-one.zpk";
static const char *kTwo = "disc-two.zpk";

static void add_pack(const std::string &path, const char *key, int tag) {
    uint8_t identity[16] = {static_cast<uint8_t>(tag)};
    ZpkWriter *w = zpk_writer_create(path.c_str(), ZPK_KIND_MAIN, identity, 3);
    const std::vector<uint8_t> data(3000, static_cast<uint8_t>(tag));
    zpk_writer_add(w, key, data.data(), data.size(), static_cast<uint32_t>(tag), 0);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
}

static void add_render_pack(const std::string &path, const char *key, int tag) {
    uint8_t identity[16] = {static_cast<uint8_t>(0x80 + tag)};
    ZpkWriter *w = zpk_writer_create(path.c_str(), ZPK_KIND_RENDER, identity, 3);
    const std::vector<uint8_t> data(16, static_cast<uint8_t>(tag));
    zpk_writer_add(w, key, data.data(), data.size(), static_cast<uint32_t>(tag), 0);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
}

static bool opens(ZfsSystem *fs, const char *key) {
    ZfsFile *f = zfs_open(fs, key);
    if (f)
        zfs_close(f);
    return f != nullptr;
}

int main(int argc, char **argv) {
    const stdfs::path dir = stdfs::path(argc > 1 ? argv[1] : ".") / "test_disc_packs_work";
    stdfs::remove_all(dir);
    stdfs::create_directories(dir);
    const std::string folder = dir.string() + "/";
    const ZGameDiscSpec discs[3] = {{"disc 1", "ONE.BIN", "ONE", 59940, kOne, nullptr, nullptr},
                                    {"disc 2", "TWO.BIN", "TWO", 59940, kTwo, nullptr, nullptr},
                                    {"disc 3", "THREE.BIN", "THREE", 59940, nullptr, nullptr, nullptr}};
    const uint64_t second = 1000000000ull;

    ZfsSystem *fs = zfs_create(1);
    zfs_set_disc(fs, ZFS_DISC_ALL);
    add_pack(folder + kOne, "one.bin", 1);
    DiscPacks *packs = disc_packs_create(fs, folder, discs, 3, 0);

    /* The start: the pack that is there is mounted, and the disc without a pack counts as there. */
    ZTEST_CHECK_EQ(disc_packs_mount_present(packs), 1u | 4u);
    ZTEST_CHECK(opens(fs, "one.bin"));
    ZTEST_CHECK(!opens(fs, "two.bin"));

    /* The pack is absent: the look finds nothing. */
    ZTEST_CHECK_EQ(disc_packs_look(packs, 10 * second, second), 1u | 4u);

    /* A pack still being written lies beside its name with a journal, and is not mounted. */
    uint8_t identity[16] = {2};
    ZpkWriter *writer = zpk_writer_open_resumable((folder + kTwo).c_str(), ZPK_KIND_MAIN, identity, 3);
    ZTEST_CHECK(writer != nullptr);
    const std::vector<uint8_t> data(3000, 2);
    ZTEST_CHECK_EQ(zpk_writer_add(writer, "two.bin", data.data(), data.size(), 2, 0), Z_OK);
    ZTEST_CHECK(stdfs::exists(folder + kTwo + ".part"));
    ZTEST_CHECK_EQ(disc_packs_look(packs, 12 * second, second), 1u | 4u);
    ZTEST_CHECK(!opens(fs, "two.bin"));

    /* A pack cut at its name (a copy that stopped) does not open either. */
    {
        std::ifstream whole(folder + kOne, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(whole)), std::istreambuf_iterator<char>());
        std::ofstream cut(folder + kTwo, std::ios::binary);
        cut.write(bytes.data(), static_cast<std::streamsize>(bytes.size() / 2));
    }
    ZTEST_CHECK_EQ(disc_packs_look(packs, 14 * second, second), 1u | 4u);
    ZTEST_CHECK(!opens(fs, "two.bin"));
    stdfs::remove(folder + kTwo);

    /* The writer finishes: the pack is whole at its name now. A look sooner than the interval
     * after the last one does not look. */
    ZTEST_CHECK_EQ(zpk_writer_finish(writer), Z_OK);
    ZTEST_CHECK(!stdfs::exists(folder + kTwo + ".part"));
    ZTEST_CHECK_EQ(disc_packs_look(packs, 14 * second + second / 2, second), 1u | 4u);
    ZTEST_CHECK(!opens(fs, "two.bin"));
    ZTEST_CHECK_EQ(disc_packs_look(packs, 15 * second, second), 1u | 2u | 4u);
    ZTEST_CHECK(opens(fs, "two.bin"));
    ZTEST_CHECK(opens(fs, "one.bin"));

    /* Mounted once: later looks leave the file system as it is, and a clock that went back looks. */
    ZTEST_CHECK_EQ(disc_packs_look(packs, 20 * second, second), 1u | 2u | 4u);
    ZTEST_CHECK_EQ(disc_packs_look(packs, 0, second), 1u | 2u | 4u);
    ZTEST_CHECK(opens(fs, "two.bin"));

    disc_packs_destroy(packs);
    zfs_destroy(fs);

    /* A disc with a render pack of its own (ZGameDiscSpec.render_pack): it counts as there when
     * both packs are mounted. The render pack written after the disc's pack is mounted by a later
     * look, and one of the wrong kind never is. */
    {
        const std::string render_folder = folder + "render/";
        stdfs::create_directories(render_folder);
        const ZGameDiscSpec render_discs[2] = {{"disc 1", "ONE.BIN", "ONE", 59940, kOne, "twins-one.zpk", nullptr},
                                               {"disc 2", "TWO.BIN", "TWO", 59940, kTwo, "twins-two.zpk", nullptr}};
        add_pack(render_folder + kOne, "one.bin", 1);
        add_render_pack(render_folder + "twins-one.zpk", "twin:one.bin", 1);
        add_pack(render_folder + kTwo, "two.bin", 2);
        add_pack(render_folder + "twins-two.zpk", "twin:two.bin", 2); /* a main pack at the name */
        ZfsSystem *rfs = zfs_create(1);
        zfs_set_disc(rfs, ZFS_DISC_ALL);
        DiscPacks *rpacks = disc_packs_create(rfs, render_folder, render_discs, 2, 0);
        ZTEST_CHECK_EQ(disc_packs_mount_present(rpacks), 1u);
        ZTEST_CHECK(opens(rfs, "one.bin"));
        ZTEST_CHECK(opens(rfs, "twin:one.bin"));
        ZTEST_CHECK(opens(rfs, "two.bin"));
        ZTEST_CHECK(!opens(rfs, "twin:two.bin"));

        /* The converter writes the render pack of disc 2: the next look mounts it, and only it. */
        stdfs::remove(render_folder + "twins-two.zpk");
        add_render_pack(render_folder + "twins-two.zpk", "twin:two.bin", 2);
        ZTEST_CHECK_EQ(disc_packs_look(rpacks, 3 * second, second), 1u | 2u);
        ZTEST_CHECK(opens(rfs, "twin:two.bin"));
        ZTEST_CHECK_EQ(disc_packs_look(rpacks, 5 * second, second), 1u | 2u);
        disc_packs_destroy(rpacks);
        zfs_destroy(rfs);
    }
    ZTEST_END();
}
