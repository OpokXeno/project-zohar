/* zmod on the user's converted data of all three games: a few paths extracted, with --raw for their
 * members, into the kind folders of a mod's layout, one picture and one member edited, the edit made into a mod by
 * "zmod diff", the mod checked, and then mounted with its generated layer, where the file system gives the edited
 * member inside the recomposed container and the edited picture by its path.
 *
 *   test_zmod_data <output folder> [<x1 packs> [<x2 packs> [<x3 packs>]]]
 *
 * A game whose packs are absent is skipped; with none, the test exits with 77. */
#include "zmod_games.h"
#include "zmod_tool.h"

#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zr.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef ZOHAR_X1_DATA_DIR
#define ZOHAR_X1_DATA_DIR "out/x1"
#endif
#ifndef ZOHAR_X2_DATA_DIR
#define ZOHAR_X2_DATA_DIR "out/x2"
#endif
#ifndef ZOHAR_X3_DATA_DIR
#define ZOHAR_X3_DATA_DIR "out/x3"
#endif

namespace fs = std::filesystem;

namespace {

std::string read_text(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string read_entry(ZfsSystem *files, const std::string &path) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return "<none>";
    std::string text(static_cast<size_t>(zfs_size(f)), '\0');
    zfs_read(f, 0, text.data(), static_cast<int64_t>(text.size()));
    zfs_close(f);
    return text;
}

int zmod(const ZGameModule *const *games, int count, const std::vector<std::string> &words) {
    std::vector<std::string> all = {"zmod"};
    all.insert(all.end(), words.begin(), words.end());
    all.push_back("--quiet");
    std::vector<char *> argv;
    for (std::string &w : all)
        argv.push_back(w.data());
    return zmod_tool_run(static_cast<int>(argv.size()), argv.data(), games, count);
}

struct Case {
    const char *game;
    std::string folder;
    const char *container; /* a container: one of its members is edited */
    int member;
    const char *picture; /* a picture of a twin, edited */
};

void run_case(const ZGameModule *const *games, int count, const ZGameModule &game, const Case &k, const fs::path &out) {
    const fs::path work = out / k.game;
    std::error_code ec;
    fs::remove_all(work, ec);
    const std::string main_pack = k.folder + "/main.zpk";
    const std::vector<std::string> common = {"--game", k.game,   "--data-dir", (work / "user").string(),
                                             "--pack", main_pack};
    auto with = [&](std::vector<std::string> words) {
        words.insert(words.end(), common.begin(), common.end());
        return words;
    };
    const fs::path tree = work / "tree", mod = work / "mod";
    const std::string picture = k.picture;
    const std::string owner = picture.substr(0, picture.find(ZMOD_FORMS_SUFFIX "\\"));
    std::string owner_file = owner;
    if (owner_file.find('#') != std::string::npos)
        owner_file = owner_file.substr(0, owner_file.find('#'));
    ZTEST_CHECK_EQ(zmod(games, count, with({"extract", tree.string(), k.container, owner_file, "--raw"})), 0);
    auto disk = [&](const std::string &key) {
        char place[1024];
        zmod_path_of_key(key.c_str(), 0, place, sizeof(place));
        return tree / place;
    };
    const std::string member = std::string(k.container) + "#" + std::to_string(k.member);
    ZTEST_CHECK(fs::is_regular_file(disk(k.container)));
    ZTEST_CHECK(fs::is_regular_file(disk(member)));
    ZTEST_CHECK(fs::is_regular_file(disk(picture)));
    ZTEST_CHECK(fs::is_regular_file(disk(owner + ZMOD_FORMS_SUFFIX "\\index.txt")));

    /* The edits: one byte of the member, the red of the picture's first row. */
    std::string bytes = read_text(disk(member));
    ZTEST_CHECK(bytes.size() > 8);
    if (bytes.size() <= 8)
        return;
    bytes[bytes.size() - 1] = static_cast<char>(bytes[bytes.size() - 1] ^ 0x5A);
    std::ofstream(disk(member), std::ios::binary) << bytes;
    const std::string png = read_text(disk(picture));
    int w = 0, h = 0;
    uint8_t *rgba = nullptr;
    ZTEST_CHECK_EQ(zr_image_read_png(png.data(), png.size(), &w, &h, nullptr, nullptr, &rgba), Z_OK);
    if (!rgba)
        return;
    for (int i = 0; i < w * h * 4; i += 4) {
        if (i < w * 4)
            rgba[i] = static_cast<uint8_t>(rgba[i] ^ 0xFF);
    }
    zr_image_write_png_as_is(disk(picture).string().c_str(), w, h, rgba);
    zr_image_free_png(rgba);

    ZTEST_CHECK_EQ(zmod(games, count, with({"diff", tree.string(), mod.string(), "--id", "edited"})), 0);
    size_t files = 0;
    for (fs::recursive_directory_iterator it(mod, ec), end; !ec && it != end; it.increment(ec))
        files += it->is_regular_file(ec) ? 1 : 0;
    ZTEST_CHECK_EQ(files, 3); /* mod.toml, the member, the picture */
    ZTEST_CHECK(fs::is_regular_file(mod / fs::relative(disk(member), tree)));
    ZTEST_CHECK(fs::is_regular_file(mod / fs::relative(disk(picture), tree)));
    ZTEST_CHECK_EQ(zmod(games, count, with({"check", mod.string()})), 0);

    /* Mounted as a session mounts it. */
    ZmodList *list = zmod_list_create();
    zmod_list_add(list, mod.string().c_str(), game.id);
    const std::string cache = (work / "cache").string();
    ZmodLayerJob job = {};
    job.game = &game;
    job.mods = list;
    job.main_pack = main_pack.c_str();
    job.cache_folder = cache.c_str();
    ZTEST_CHECK_EQ(zmod_layer_prepare(&job), Z_OK);
    ZTEST_CHECK(job.needed);
    ZfsSystem *files_view = zfs_create(1);
    zfs_mount_pack(files_view, main_pack.c_str(), 0, nullptr);
    for (int d = 0; d < game.disc_count; d++) {
        if (game.discs[d].pack)
            zfs_mount_pack(files_view, (k.folder + "/" + game.discs[d].pack).c_str(), 0, nullptr);
        if (game.discs[d].render_pack)
            zfs_mount_pack(files_view, (k.folder + "/" + game.discs[d].render_pack).c_str(), 0, nullptr);
    }
    zfs_mount_pack(files_view, (k.folder + "/render.zpk").c_str(), 0, nullptr);
    zfs_set_disc(files_view, ZFS_DISC_ALL);
    ZTEST_CHECK_EQ(zmod_mount(files_view, list, zlog_channel("test")), 1);
    ZTEST_CHECK_EQ(zfs_mount_pack(files_view, job.path, ZMOD_LAYER_PRIORITY, nullptr), Z_OK);
    const std::string container = read_entry(files_view, k.container);
    struct Got {
        int want;
        std::string member;
    } got = {k.member, ""};
    char error[256] = "";
    game.modding->split(
        k.container, container.data(), container.size(),
        [](void *user, int index, const void *data, size_t size) {
            Got &g = *static_cast<Got *>(user);
            if (index == g.want)
                g.member.assign(static_cast<const char *>(data), size);
        },
        &got, error, sizeof(error));
    ZTEST_CHECK(got.member.size() >= bytes.size() && got.member.compare(0, bytes.size(), bytes) == 0);
    ZTEST_CHECK(read_entry(files_view, picture) == read_text(disk(picture)));
    std::printf("%s: %s edited inside %s, %s replaced; the layer built in %.2f s\n", k.game, member.c_str(),
                k.container, picture.c_str(), job.seconds);
    zfs_destroy(files_view);
    zmod_list_destroy(list);
}

} // namespace

int main(int argc, char **argv) {
    const fs::path out = fs::path(argc > 1 ? argv[1] : ".") / "zmod_data_work";
    const ZGameModule *const *games = nullptr;
    const int count = zmod_project_games(&games);
    const Case cases[] = {
        {"x1", argc > 2 ? argv[2] : ZOHAR_X1_DATA_DIR, "data\\scene\\cf2030.a", 1,
         "data\\scene\\cf2030.a#8.edit\\01.png"},
        {"x2", argc > 3 ? argv[3] : ZOHAR_X2_DATA_DIR, "yajima\\titlebg2.bin", 4,
         "model\\robo\\pc_robo\\pcr05.txy#0.edit\\00.png"},
        {"x3", argc > 4 ? argv[4] : ZOHAR_X3_DATA_DIR, "ef\\esd\\ee100\\ee109_010.esd", 3,
         "mdl\\chr\\npc\\C3virhelm00.txy#0.edit\\00.png"},
    };
    int ran = 0;
    for (const Case &k : cases) {
        std::error_code ec;
        if (!fs::is_regular_file(k.folder + "/main.zpk", ec)) {
            std::printf("%s: no packs in %s, skipped\n", k.game, k.folder.c_str());
            continue;
        }
        for (int i = 0; i < count; i++)
            if (std::strcmp(games[i]->id, k.game) == 0)
                run_case(games, count, *games[i], k, out);
        ran++;
    }
    if (ran == 0)
        return 77;
    ZTEST_END();
}
