/* The mod support on the user's converted data of all three games (zgame.h ZGameModding, zmod.h):
 *
 *   - every container of each game splits into its members and joins back byte for byte, and a
 *     member replaced by other bytes comes back from a split of the joined file with the others kept;
 *   - a mod that replaces one texture set file and one model member gets their twins built into the
 *     generated layer, found by the lookups the game makes: Episode I by "twin:<path>" entries,
 *     Episode II and Episode III by the content keys of the bytes they hold.
 *
 *   test_mods_data <output folder>
 *
 * A game whose packs are absent is skipped; with none, the test exits with 77. */
#include "x1_convert.h"
#include "x1_lex.h"
#include "x1_model_twin.h"
#include "x2_convert.h"
#include "x2_model_twin.h"
#include "x2_pxy.h"
#include "x3_convert.h"
#include "x3_model_twin.h"

#include "engine/zgc_font_twin.h"
#include "engine/zgc_model_twin.h"
#include "engine/zgc_texture_twin.h"
#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"

#include <algorithm>
#include <chrono>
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

extern "C" const ZGameModding x3_game_modding;

namespace fs = std::filesystem;

namespace {

struct Members {
    std::vector<std::vector<uint8_t>> list;
};

void take(void *user, int index, const void *data, size_t size) {
    Members &m = *static_cast<Members *>(user);
    if (static_cast<size_t>(index) >= m.list.size())
        m.list.resize(static_cast<size_t>(index) + 1);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    m.list[static_cast<size_t>(index)].assign(p, p + size);
}

void append(void *user, const void *data, size_t size) {
    std::vector<uint8_t> &out = *static_cast<std::vector<uint8_t> *>(user);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    out.insert(out.end(), p, p + size);
}

bool split(const ZGameModding &m, const std::string &path, const std::vector<uint8_t> &data, Members &out) {
    char error[256] = "";
    out.list.clear();
    return m.split(path.c_str(), data.data(), data.size(), take, &out, error, sizeof(error)) >= 0;
}

bool join(const ZGameModding &m, const std::string &path, const std::vector<uint8_t> &original,
          const std::vector<std::vector<uint8_t>> &members, std::vector<uint8_t> &out) {
    std::vector<ZGameBytes> list;
    for (const std::vector<uint8_t> &b : members)
        list.push_back({b.data(), b.size()});
    char error[256] = "";
    out.clear();
    return m.join(path.c_str(), original.data(), original.size(), list.data(), static_cast<int>(list.size()), append,
                  &out, error, sizeof(error)) == Z_OK;
}

bool read_entry(const ZpkPack *pack, const std::string &key, std::vector<uint8_t> &data) {
    int64_t index = zpk_find(pack, key.c_str(), 0xFFFFFFFFu);
    ZpkEntryInfo info;
    if (index < 0 || zpk_entry_info(pack, static_cast<uint64_t>(index), &info) != Z_OK)
        return false;
    data.resize(static_cast<size_t>(info.size));
    return zpk_read(pack, static_cast<uint64_t>(index), 0, data.data(), data.size()) == Z_OK;
}

bool read_file(ZfsSystem *files, const std::string &key, std::vector<uint8_t> &data) {
    ZfsFile *f = zfs_open(files, key.c_str());
    if (!f)
        return false;
    data.resize(static_cast<size_t>(zfs_size(f)));
    bool ok = zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

bool has_twin(ZfsSystem *files, const uint8_t key[16]) {
    const void *data = nullptr;
    size_t size = 0;
    if (zfs_twin_open(files, key, &data, &size) != Z_OK)
        return false;
    zfs_twin_release(files, data);
    return size > 0;
}

/* Every container of the main pack: split, join, and one member replaced. */
void round_trips(const ZGameModding &modding, const std::string &main_pack, const char *game) {
    int error = 0;
    ZpkPack *pack = zpk_open(main_pack.c_str(), &error);
    ZTEST_CHECK(pack != nullptr);
    if (!pack)
        return;
    uint64_t containers = 0, exact = 0, replaced = 0, members = 0;
    std::vector<std::string> failed;
    for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, i, &info) != Z_OK || !modding.is_container(info.key))
            continue;
        const std::string path = info.key;
        std::vector<uint8_t> data(static_cast<size_t>(info.size)), back;
        zpk_read(pack, i, 0, data.data(), data.size());
        Members m;
        containers++;
        if (!split(modding, path, data, m)) {
            /* The effect name tables share the extension of the effect files. */
            if (path.find(".esd") == std::string::npos && path.find(".esp") == std::string::npos)
                failed.push_back(path);
            continue;
        }
        members += m.list.size();
        if (join(modding, path, data, m.list, back) && back == data)
            exact++;
        else
            failed.push_back(path + " (join)");
        if (m.list.empty())
            continue;
        /* The last member grows by 100 bytes of zeros after its own: the others stay, and it comes
         * back with its bytes first, but for the size a member states in its first 8 bytes. */
        std::vector<std::vector<uint8_t>> changed = m.list;
        std::vector<uint8_t> &last = changed.back();
        last.resize(last.size() + 100, 0);
        Members again;
        if (join(modding, path, data, changed, back) && split(modding, path, back, again) &&
            again.list.size() == m.list.size()) {
            bool same = true;
            for (size_t k = 0; k + 1 < m.list.size(); k++)
                same = same && again.list[k] == m.list[k];
            const std::vector<uint8_t> &got = again.list.back();
            same = same && got.size() >= last.size() && last.size() >= 8 &&
                   std::equal(last.begin() + 8, last.end(), got.begin() + 8);
            replaced += same ? 1 : 0;
            if (!same)
                failed.push_back(path + " (member)");
        } else {
            failed.push_back(path + " (replaced member)");
        }
    }
    zpk_close(pack);
    std::printf("%s: %llu containers, %llu members, %llu joined back byte for byte, %llu with a replaced member\n",
                game, static_cast<unsigned long long>(containers), static_cast<unsigned long long>(members),
                static_cast<unsigned long long>(exact), static_cast<unsigned long long>(replaced));
    for (size_t k = 0; k < failed.size() && k < 20; k++)
        std::printf("  failed: %s\n", failed[k].c_str());
    ZTEST_CHECK(containers > 0);
    ZTEST_CHECK_EQ(failed.size(), 0);
}

void write_file(const fs::path &path, const void *data, size_t size) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
}

std::string mod_file(const std::string &key) {
    /* The place of a key in the layout of a mod folder (zmod.h). */
    char place[1024];
    zmod_path_of_key(key.c_str(), 0, place, sizeof(place));
    return place;
}

/* Builds the layer of one mod and mounts the game's packs, the mod and the layer. */
ZfsSystem *mount_with_layer(const ZGameModule &module, const std::string &folder, const fs::path &mod,
                            const fs::path &cache, ZmodLayerJob &job) {
    ZmodList *mods = zmod_list_create();
    zmod_list_add(mods, mod.string().c_str(), module.id);
    const std::string main_pack = folder + "/main.zpk";
    const std::string cache_folder = cache.string();
    job = ZmodLayerJob();
    job.game = &module;
    job.mods = mods;
    job.main_pack = main_pack.c_str();
    job.cache_folder = cache_folder.c_str();
    const int result = zmod_layer_prepare(&job);
    ZTEST_CHECK_EQ(result, Z_OK);
    if (result != Z_OK)
        std::printf("  layer: %s\n", job.error);
    ZfsSystem *files = zfs_create(1);
    zfs_mount_pack(files, main_pack.c_str(), 0, nullptr);
    zfs_mount_pack(files, (folder + "/render.zpk").c_str(), 0, nullptr);
    zmod_mount(files, mods, zlog_channel("test"));
    if (job.needed)
        ZTEST_CHECK_EQ(zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr), Z_OK);
    /* The same mod again: the layer is in the cache. */
    ZmodLayerJob again = {};
    again.game = &module;
    again.mods = mods;
    again.main_pack = main_pack.c_str();
    again.cache_folder = cache_folder.c_str();
    ZTEST_CHECK_EQ(zmod_layer_prepare(&again), Z_OK);
    ZTEST_CHECK(again.needed && !again.built && std::strcmp(again.path, job.path) == 0);
    zmod_list_destroy(mods);
    return files;
}

void x1_mod(const std::string &folder, const fs::path &out) {
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_204.69", "SLUS-20469", 59940, nullptr, nullptr, nullptr}};
    ZGameModule module = {};
    module.id = "x1";
    module.discs = discs;
    module.disc_count = 1;
    module.main_pack = "main.zpk";
    module.modding = &x1_game_modding;
    int error = 0;
    ZpkPack *main = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZpkPack *render = zpk_open((folder + "/render.zpk").c_str(), &error);
    ZTEST_CHECK(main && render);
    if (!main || !render)
        return;
    /* A texture set file with a twin, and a model member of a scene archive with one. */
    std::vector<std::string> paths;
    for (uint64_t i = 0, n = zpk_entry_count(main); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(main, i, &info) == Z_OK)
            paths.push_back(info.key);
    }
    std::sort(paths.begin(), paths.end());
    std::string set_path, archive_path;
    int member = -1;
    std::vector<uint8_t> set, archive, old_key;
    Members archive_members;
    for (const std::string &p : paths) {
        if (set_path.empty() && p.rfind("data\\char\\", 0) == 0 && p.size() > 4 &&
            p.compare(p.size() - 4, 4, ".xtx") == 0 && read_entry(render, "twin:" + p, old_key))
            set_path = p;
        if (member < 0 && p.rfind("data\\scene\\", 0) == 0 && p.compare(p.size() - 2, 2, ".a") == 0 &&
            read_entry(main, p, archive) && split(x1_game_modding, p, archive, archive_members)) {
            for (size_t k = 0; k < archive_members.list.size() && member < 0; k++) {
                std::vector<uint8_t> key;
                const std::vector<uint8_t> &m = archive_members.list[k];
                if (m.size() > 0xB0 && std::memcmp(m.data(), "lex", 4) == 0 &&
                    read_entry(render, "twin:" + p + "#" + std::to_string(k), key)) {
                    member = static_cast<int>(k);
                    archive_path = p;
                }
            }
        }
    }
    ZTEST_CHECK(!set_path.empty() && member >= 0);
    if (set_path.empty() || member < 0) {
        zpk_close(main);
        zpk_close(render);
        return;
    }
    read_entry(main, set_path, set);
    std::vector<uint8_t> old_set_twin;
    std::vector<uint8_t> old_set_key;
    read_entry(render, "twin:" + set_path, old_set_key);
    read_entry(render, x1::twin_entry_name(old_set_key.data()), old_set_twin);
    /* The new bytes: the last byte of the set's pixels, and a larger bounding sphere of the model. */
    set.back() ^= 0x5A;
    std::vector<uint8_t> model = archive_members.list[static_cast<size_t>(member)];
    float radius;
    std::memcpy(&radius, model.data() + 0x9C, 4);
    radius = radius * 1.5f + 1.0f;
    std::memcpy(model.data() + 0x9C, &radius, 4);

    const fs::path mod = out / "x1-mod";
    fs::remove_all(mod);
    const std::string manifest = "id = \"test\"\nname = \"Test\"\nversion = \"1\"\ngame = \"x1\"\n";
    write_file(mod / "mod.toml", manifest.data(), manifest.size());
    write_file(mod / mod_file(set_path), set.data(), set.size());
    const std::string member_path = archive_path + "#" + std::to_string(member);
    write_file(mod / mod_file(member_path), model.data(), model.size());

    ZmodLayerJob job;
    ZfsSystem *files = mount_with_layer(module, folder, mod, out / "x1-cache", job);
    std::printf("x1: the layer of a texture set (%s) and a model member (%s) took %.2f s: %llu containers, %llu "
                "twins, %llu paths\n",
                set_path.c_str(), member_path.c_str(), job.seconds, static_cast<unsigned long long>(job.containers),
                static_cast<unsigned long long>(job.twins), static_cast<unsigned long long>(job.paths));
    ZTEST_CHECK(job.built && job.containers == 1);

    /* The set: twin:<path> names the twin of the new bytes, with the images of the old twin. */
    uint8_t key[16];
    zgc::content_key(set.data(), set.size(), key);
    std::vector<uint8_t> entry, twin;
    ZTEST_CHECK(read_file(files, "twin:" + set_path, entry) && entry.size() == 16 &&
                std::memcmp(entry.data(), key, 16) == 0);
    ZTEST_CHECK(has_twin(files, key));
    zgc::TextureTwinView view, old_view;
    std::string why;
    ZTEST_CHECK(read_file(files, x1::twin_entry_name(key), twin) &&
                zgc::parse_texture_twin(twin.data(), twin.size(), view, why));
    ZTEST_CHECK(zgc::parse_texture_twin(old_set_twin.data(), old_set_twin.size(), old_view, why));
    ZTEST_CHECK_EQ(view.images.size(), old_view.images.size());

    /* The member: the archive is recomposed, and twin:<archive>#<n> names the model twin of the new bytes. */
    std::vector<uint8_t> recomposed;
    Members again;
    ZTEST_CHECK(read_file(files, archive_path, recomposed) && split(x1_game_modding, archive_path, recomposed, again));
    ZTEST_CHECK(again.list.size() == archive_members.list.size());
    if (again.list.size() == archive_members.list.size()) {
        bool same = true;
        for (size_t k = 0; k < again.list.size(); k++)
            same = same && (static_cast<int>(k) == member
                                ? again.list[k].size() >= model.size() &&
                                      std::equal(model.begin(), model.end(), again.list[k].begin()) /* padded to 64 */
                                : again.list[k] == archive_members.list[k]);
        ZTEST_CHECK(same);
    }
    x1::LexFile lex;
    ZTEST_CHECK(lex.parse(model.data(), model.size()));
    x1::model_content_key(lex, model.data(), key);
    ZTEST_CHECK(read_file(files, "twin:" + member_path, entry) && entry.size() == 16 &&
                std::memcmp(entry.data(), key, 16) == 0);
    zgc::ModelTwin model_twin;
    ZTEST_CHECK(read_file(files, x1::twin_entry_name(key), twin) &&
                zgc::parse_model_twin(twin.data(), twin.size(), model_twin, why));
    ZTEST_CHECK(!model_twin.bindings.empty()); /* bound as the model it replaced */
    zfs_destroy(files);
    zpk_close(main);
    zpk_close(render);
}

void x2_mod(const std::string &folder, const fs::path &out) {
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_208.92", "SLUS-20892", 59940, "disc1.zpk", nullptr, nullptr},
                                   {"disc 2", "SLUS_211.33", "SLUS-21133", 59940, "disc2.zpk", nullptr, nullptr}};
    ZGameModule module = {};
    module.id = "x2";
    module.discs = discs;
    module.disc_count = 2;
    module.main_pack = "main.zpk";
    module.modding = &x2_game_modding;
    int error = 0;
    ZpkPack *main = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZpkPack *render = zpk_open((folder + "/render.zpk").c_str(), &error);
    ZTEST_CHECK(main && render);
    if (!main || !render)
        return;
    std::vector<std::string> paths;
    for (uint64_t i = 0, n = zpk_entry_count(main); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(main, i, &info) == Z_OK && info.tag == 0)
            paths.push_back(info.key);
    }
    std::sort(paths.begin(), paths.end());
    std::string set_path;
    std::vector<uint8_t> set, key_bytes;
    for (const std::string &p : paths)
        if (set_path.empty() && p.size() > 4 && p.compare(p.size() - 4, 4, ".xtx") == 0 &&
            read_entry(render, "twin:" + p, key_bytes))
            set_path = p;
    const std::string archive_path = "yajima\\titlebg2.bin";
    std::vector<uint8_t> archive;
    Members members;
    int member = -1;
    if (read_entry(main, archive_path, archive) && split(x2_game_modding, archive_path, archive, members))
        for (size_t k = 0; k < members.list.size() && member < 0; k++)
            if (members.list[k].size() > 0x4B0 && std::memcmp(members.list[k].data(), "pxy", 4) == 0)
                member = static_cast<int>(k);
    ZTEST_CHECK(!set_path.empty() && member >= 0);
    if (set_path.empty() || member < 0) {
        zpk_close(main);
        zpk_close(render);
        return;
    }
    read_entry(main, set_path, set);
    set.back() ^= 0x5A;
    std::vector<uint8_t> model = members.list[static_cast<size_t>(member)];
    model[0x10] = static_cast<uint8_t>(model[0x10] == 'Z' ? 'Y' : 'Z'); /* the first letter of the model's name */

    const fs::path mod = out / "x2-mod";
    fs::remove_all(mod);
    const std::string manifest = "id = \"test\"\nname = \"Test\"\nversion = \"1\"\ngame = \"x2\"\n";
    write_file(mod / "mod.toml", manifest.data(), manifest.size());
    write_file(mod / mod_file(set_path), set.data(), set.size());
    const std::string member_path = archive_path + "#" + std::to_string(member);
    write_file(mod / mod_file(member_path), model.data(), model.size());

    ZmodLayerJob job;
    ZfsSystem *files = mount_with_layer(module, folder, mod, out / "x2-cache", job);
    std::printf("x2: the layer of a texture set (%s) and a model member (%s) took %.2f s: %llu containers, %llu "
                "twins, %llu paths\n",
                set_path.c_str(), member_path.c_str(), job.seconds, static_cast<unsigned long long>(job.containers),
                static_cast<unsigned long long>(job.twins), static_cast<unsigned long long>(job.paths));
    ZTEST_CHECK(job.built && job.containers == 1);
    /* The run time finds both by the content keys of the bytes it holds. */
    uint8_t key[16];
    zgc::content_key(set.data(), set.size(), key);
    ZTEST_CHECK(has_twin(files, key));
    std::vector<uint8_t> entry;
    ZTEST_CHECK(read_file(files, "twin:" + set_path, entry) && entry.size() == 16 &&
                std::memcmp(entry.data(), key, 16) == 0);
    x2::PxyFile pxy;
    zgc::ModelTwin twin;
    std::string why;
    ZTEST_CHECK(pxy.parse(model.data(), model.size()) && x2::build_model_twin(pxy, model.data(), twin, why));
    ZTEST_CHECK(has_twin(files, twin.content_key));
    std::vector<uint8_t> recomposed;
    Members again;
    ZTEST_CHECK(read_file(files, archive_path, recomposed) && split(x2_game_modding, archive_path, recomposed, again) &&
                again.list.size() == members.list.size() &&
                std::equal(model.begin(), model.end(), again.list[static_cast<size_t>(member)].begin()));
    zfs_destroy(files);
    zpk_close(main);
    zpk_close(render);
}

void x3_mod(const std::string &folder, const fs::path &out) {
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_213.89", "SLUS-21389", 59940, "disc1.zpk", "render1.zpk", nullptr},
                                   {"disc 2", "SLUS_214.17", "SLUS-21417", 59940, "disc2.zpk", "render2.zpk", nullptr}};
    ZGameModule module = {};
    module.id = "x3";
    module.discs = discs;
    module.disc_count = 2;
    module.main_pack = "main.zpk";
    module.modding = &x3_game_modding;
    int error = 0;
    ZpkPack *main = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZpkPack *render = zpk_open((folder + "/render.zpk").c_str(), &error);
    ZTEST_CHECK(main && render);
    if (!main || !render)
        return;
    std::vector<std::string> paths;
    for (uint64_t i = 0, n = zpk_entry_count(main); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(main, i, &info) == Z_OK && info.tag == 0)
            paths.push_back(info.key);
    }
    std::sort(paths.begin(), paths.end());
    std::string set_path;
    std::vector<uint8_t> set, key_bytes;
    for (const std::string &p : paths)
        if (set_path.empty() && p.size() > 4 && p.compare(p.size() - 4, 4, ".xtx") == 0 &&
            read_entry(render, "twin:" + p, key_bytes))
            set_path = p;
    const std::string archive_path = "ef\\esd\\ee100\\ee109_010.esd";
    std::vector<uint8_t> archive;
    Members members;
    int member = -1;
    if (read_entry(main, archive_path, archive) && split(x3_game_modding, archive_path, archive, members))
        for (size_t k = 0; k < members.list.size() && member < 0; k++)
            if (members.list[k].size() > 0x40 + 0x4B0 && std::memcmp(members.list[k].data() + 0x40, "pxy", 4) == 0)
                member = static_cast<int>(k);
    ZTEST_CHECK(!set_path.empty() && member >= 0);
    if (set_path.empty() || member < 0) {
        zpk_close(main);
        zpk_close(render);
        return;
    }
    read_entry(main, set_path, set);
    set.back() ^= 0x5A;
    std::vector<uint8_t> model = members.list[static_cast<size_t>(member)];
    model[0x40 + 0x10] = static_cast<uint8_t>(model[0x40 + 0x10] == 'Z' ? 'Y' : 'Z'); /* first letter of model name */

    const fs::path mod = out / "x3-mod";
    fs::remove_all(mod);
    const std::string manifest = "id = \"test\"\nname = \"Test\"\nversion = \"1\"\ngame = \"x3\"\n";
    write_file(mod / "mod.toml", manifest.data(), manifest.size());
    write_file(mod / mod_file(set_path), set.data(), set.size());
    const std::string member_path = archive_path + "#" + std::to_string(member);
    write_file(mod / mod_file(member_path), model.data(), model.size());

    ZmodLayerJob job;
    ZfsSystem *files = mount_with_layer(module, folder, mod, out / "x3-cache", job);
    std::printf("x3: the layer of a texture set (%s) and a model member (%s) took %.2f s: %llu containers, %llu "
                "twins, %llu paths\n",
                set_path.c_str(), member_path.c_str(), job.seconds, static_cast<unsigned long long>(job.containers),
                static_cast<unsigned long long>(job.twins), static_cast<unsigned long long>(job.paths));
    ZTEST_CHECK(job.built && job.containers == 1);
    /* The run time finds both by the content keys of the bytes it holds. */
    uint8_t key[16];
    zgc::content_key(set.data(), set.size(), key);
    ZTEST_CHECK(has_twin(files, key));
    std::vector<uint8_t> entry;
    ZTEST_CHECK(read_file(files, "twin:" + set_path, entry) && entry.size() == 16 &&
                std::memcmp(entry.data(), key, 16) == 0);
    x3::ModelTwinResult built;
    std::string why;
    ZTEST_CHECK(x3::build_model_twin(model.data() + 0x40, model.size() - 0x40, built, why));
    ZTEST_CHECK(has_twin(files, built.key));
    std::vector<uint8_t> recomposed;
    Members again;
    ZTEST_CHECK(read_file(files, archive_path, recomposed) && split(x3_game_modding, archive_path, recomposed, again) &&
                again.list.size() == members.list.size() &&
                std::equal(model.begin(), model.end(), again.list[static_cast<size_t>(member)].begin()));
    zfs_destroy(files);
    zpk_close(main);
    zpk_close(render);
}

bool packs_present(const std::string &folder) {
    std::error_code ec;
    return fs::exists(folder + "/main.zpk", ec) && fs::exists(folder + "/render.zpk", ec);
}

} // namespace

int main(int argc, char **argv) {
    const fs::path out = fs::path(argc > 1 ? argv[1] : ".") / "mods_data_work";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    const bool x1 = packs_present(ZOHAR_X1_DATA_DIR), x2 = packs_present(ZOHAR_X2_DATA_DIR),
               x3 = packs_present(ZOHAR_X3_DATA_DIR);
    if (!x1 && !x2 && !x3) {
        std::printf("no converted data of any game: skipped\n");
        return 77;
    }
    if (x1) {
        round_trips(x1_game_modding, ZOHAR_X1_DATA_DIR "/main.zpk", "x1");
        x1_mod(ZOHAR_X1_DATA_DIR, out);
    }
    if (x2) {
        round_trips(x2_game_modding, ZOHAR_X2_DATA_DIR "/main.zpk", "x2");
        x2_mod(ZOHAR_X2_DATA_DIR, out);
    }
    if (x3) {
        round_trips(x3_game_modding, ZOHAR_X3_DATA_DIR "/main.zpk", "x3");
        x3_mod(ZOHAR_X3_DATA_DIR, out);
    }
    ZTEST_END();
}
