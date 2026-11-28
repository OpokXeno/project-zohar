/* The mod module (zmod.h) on mods made here: manifests, discovery in a mods folder, the active list
 * and its order, the files of a mod, conflicts, mounting, and the generated layer with a game whose
 * hooks are simple enough to check by hand: a container of 4-byte members and a twin that is the
 * hash of its file. */
#include "zohar/zmod.h"

#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <xxhash.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void write_file(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string manifest(const char *id, const char *game, const char *version = "1.0") {
    return std::string("id = \"") + id + "\"\nname = \"Mod " + id + "\"\nversion = \"" + version + "\"\ngame = \"" +
           game + "\"\nauthor = \"Someone\"\ndescription = \"A test mod.\"\n";
}

std::string read_entry(ZfsSystem *files, const char *path) {
    ZfsFile *f = zfs_open(files, path);
    if (!f)
        return "<none>";
    std::string text(static_cast<size_t>(zfs_size(f)), '\0');
    zfs_read(f, 0, text.data(), static_cast<int64_t>(text.size()));
    zfs_close(f);
    return text;
}

/* ---- A game for the layer: data\box.bin holds 4-byte members, data\\pic.xtx has a twin ---- */

bool test_is_container(const char *path) {
    return std::strcmp(path, "data\\box.bin") == 0;
}

int test_split(const char *path, const void *data, size_t size, void (*member)(void *, int, const void *, size_t),
               void *user, char *error, size_t error_size) {
    (void)path;
    if (size % 4 != 0) {
        std::snprintf(error, error_size, "not whole members");
        return Z_ERROR_FORMAT;
    }
    for (size_t i = 0; i < size / 4; i++)
        member(user, static_cast<int>(i), static_cast<const uint8_t *>(data) + i * 4, 4);
    return static_cast<int>(size / 4);
}

int test_join(const char *path, const void *original, size_t size, const ZGameBytes *members, int count,
              void (*out)(void *, const void *, size_t), void *user, char *error, size_t error_size) {
    (void)path;
    (void)original;
    if (static_cast<size_t>(count) != size / 4) {
        std::snprintf(error, error_size, "other count");
        return Z_ERROR_FORMAT;
    }
    for (int i = 0; i < count; i++)
        out(user, members[i].data, members[i].size);
    return Z_OK;
}

bool test_feeds_twins(const char *path) {
    const size_t n = std::strlen(path);
    return test_is_container(path) || (n > 4 && std::strcmp(path + n - 4, ".xtx") == 0);
}

int built_twin_jobs = 0;

int test_build_twins(ZGameTwinJob *job) {
    built_twin_jobs++;
    for (int i = 0; i < job->changed_count; i++) {
        const std::string bytes = read_entry(job->files, job->changed[i]);
        const std::string twin = "twin of " + bytes;
        const std::string key = std::string("twin:") + job->changed[i];
        if (zpk_writer_add(job->writer, key.c_str(), twin.data(), twin.size(), 0, 0) != Z_OK)
            return Z_ERROR_IO;
        job->paths_written++;
    }
    return Z_OK;
}

/* The form "<path>.edit/notes.txt" of data\\pic.xtx: the file becomes "XTX" and the note, and its twin
 * entry is the import's. */
int test_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                      int count, void (*replace)(void *, const void *, size_t),
                      void (*entry)(void *, const char *, const void *, size_t), void *user, char *error,
                      size_t error_size) {
    (void)files;
    (void)data;
    (void)size;
    if (std::strcmp(path, "data\\pic.xtx") != 0 || count != 1 || std::strcmp(forms[0].name, "notes.txt") != 0) {
        std::snprintf(error, error_size, "no such form");
        return Z_ERROR_UNSUPPORTED;
    }
    const std::string bytes = "XTX" + std::string(static_cast<const char *>(forms[0].data), forms[0].size);
    replace(user, bytes.data(), bytes.size());
    entry(user, "twin:data\\pic.xtx", "imported twin", 13);
    return Z_OK;
}

const ZGameModding kModding = {7,       test_is_container, test_split, test_join, test_feeds_twins, test_build_twins,
                               nullptr, test_import_forms, nullptr,    nullptr,   nullptr};

void make_pack(const fs::path &path, uint32_t kind, const std::vector<std::pair<std::string, std::string>> &entries) {
    fs::create_directories(path.parent_path());
    ZpkWriter *w = zpk_writer_create(path.string().c_str(), kind, nullptr, 1);
    for (const auto &e : entries)
        zpk_writer_add(w, e.first.c_str(), e.second.data(), e.second.size(), 0, 0);
    zpk_writer_finish(w);
}

struct Lines {
    std::vector<std::string> lines;
};

void add_line(void *user, const char *text) {
    static_cast<Lines *>(user)->lines.push_back(text);
}

struct Conflicts {
    std::vector<ZmodConflict> list;
    std::vector<std::string> paths;
};

void add_conflict(void *user, const ZmodConflict *c) {
    Conflicts &all = *static_cast<Conflicts *>(user);
    all.list.push_back(*c);
    all.paths.push_back(c->path);
}

struct Files {
    std::vector<std::string> paths;
};

void add_file(void *user, const char *path, uint64_t size) {
    (void)size;
    static_cast<Files *>(user)->paths.push_back(path);
}

} // namespace

int main(int argc, char **argv) {
    const fs::path root = fs::path(argc > 1 ? argv[1] : ".") / "zmod_work";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    /* ---- Manifests ---- */
    {
        ZmodManifest m;
        char error[256] = "";
        const std::string good = manifest("better-floors_2", "x1", "2.1");
        ZTEST_CHECK_EQ(zmod_parse_manifest(good.data(), good.size(), &m, error, sizeof(error)), Z_OK);
        ZTEST_CHECK_STR(m.id, "better-floors_2");
        ZTEST_CHECK_STR(m.version, "2.1");
        ZTEST_CHECK_STR(m.game, "x1");
        ZTEST_CHECK_STR(m.author, "Someone");
        const char *bad[] = {
            "name = \"a\"\nversion = \"1\"\ngame = \"x1\"\n",               /* no id */
            "id = \"Big\"\nname = \"a\"\nversion = \"1\"\ngame = \"x1\"\n", /* upper case in the id */
            "id = \"a,b\"\nname = \"a\"\nversion = \"1\"\ngame = \"x1\"\n", /* a comma */
            "id = \"a\"\nname = \"a\"\nversion = 1\ngame = \"x1\"\n",       /* a number */
            "id = \"a\"\nname = \"a\"\nversion = \"1\"\n",                  /* no game */
            "id = \"a\" name",                                              /* not TOML */
        };
        for (const char *text : bad) {
            error[0] = 0;
            ZTEST_CHECK_EQ(zmod_parse_manifest(text, std::strlen(text), &m, error, sizeof(error)), Z_ERROR_FORMAT);
            ZTEST_CHECK(error[0] != 0);
        }
        const std::string long_name =
            "id = \"a\"\nname = \"" + std::string(200, 'n') + "\"\nversion = \"1\"\ngame = \"x1\"\n";
        ZTEST_CHECK_EQ(zmod_parse_manifest(long_name.data(), long_name.size(), &m, error, sizeof(error)),
                       Z_ERROR_FORMAT);
    }

    /* ---- Discovery and the active list ---- */
    const fs::path mods = root / "mods" / "t1";
    write_file(mods / "a" / "mod.toml", manifest("a", "t1"));
    write_file(mods / "a" / "data" / "pic.xtx", "AAAA");
    write_file(mods / "a" / "data" / "box.bin#1", "a111");
    write_file(mods / "a" / "data" / "box.bin.edit" / "03.png", "png a");
    write_file(mods / "a" / "data" / "pic.xtx.edit" / "00.png", "png pic a");
    write_file(mods / "a" / "data" / "plain.txt", "plain a");
    write_file(mods / "b" / "mod.toml", manifest("b", "x2"));
    write_file(mods / "e" / "data" / "x.txt", "no manifest");
    write_file(mods / "notes.txt", "not a mod");
    write_file(root / "pack-source" / "mod.toml", manifest("c", "t1"));
    make_pack(mods / "c.zpk", ZPK_KIND_OVERRIDE,
              {{"mod.toml", manifest("c", "t1")},
               {"data\\box.bin#1", "c111"},
               {"data\\box.bin#2", "c222"},
               {"data\\box.bin.edit\\03.png", "png c"},
               {"data\\plain.txt", "plain c"}});
    write_file(mods / "d" / "mod.toml", manifest("d", "t1"));
    write_file(mods / "d" / "data" / "box.bin", "DDDDDDDDDDDDDDDD");
    write_file(mods / "d" / "twin" / "data" / "pic.xtx", "a path entry");

    ZmodList *found = zmod_list_create();
    ZTEST_CHECK_EQ(zmod_discover(found, mods.string().c_str(), "t1"), 5); /* a, b, c.zpk, d, e */
    ZTEST_CHECK_EQ(zmod_list_count(found), 5);
    ZTEST_CHECK(zmod_list_at(found, 0)->valid && !zmod_list_at(found, 0)->pack);
    ZTEST_CHECK(!zmod_list_at(found, 1)->valid); /* a mod of x2 */
    ZTEST_CHECK(std::strstr(zmod_list_at(found, 1)->error, "x2") != nullptr);
    ZTEST_CHECK(zmod_list_at(found, 2)->valid && zmod_list_at(found, 2)->pack);
    ZTEST_CHECK(!zmod_list_at(found, 4)->valid); /* no mod.toml */
    ZTEST_CHECK_EQ(zmod_discover(found, (root / "nothing").string().c_str(), "t1"), 0);

    Lines problems;
    ZmodList *active = zmod_list_create();
    ZTEST_CHECK_EQ(zmod_activate(found, " d , a,missing,b,a, c", active, add_line, &problems), 3);
    ZTEST_CHECK_EQ(zmod_list_count(active), 3);
    ZTEST_CHECK_STR(zmod_list_at(active, 0)->manifest.id, "d");
    ZTEST_CHECK_STR(zmod_list_at(active, 1)->manifest.id, "a");
    ZTEST_CHECK_STR(zmod_list_at(active, 2)->manifest.id, "c");
    ZTEST_CHECK_EQ(problems.lines.size(), 3); /* missing, b not valid, a twice */

    /* ---- The files of a mod, by game path ---- */
    {
        Files files;
        ZTEST_CHECK_EQ(zmod_files(zmod_list_at(active, 0), add_file, &files), 2);
        ZTEST_CHECK(files.paths.size() == 2 && files.paths[0] == "data\\box.bin" &&
                    files.paths[1] == "twin:data\\pic.xtx");
        Files packed;
        ZTEST_CHECK_EQ(zmod_files(zmod_list_at(active, 2), add_file, &packed), 4); /* mod.toml left out */
    }

    /* ---- Conflicts ---- */
    {
        Conflicts c;
        ZTEST_CHECK_EQ(zmod_conflicts(active, &kModding, add_conflict, &c), 6);
        int members = 0, images = 0, files = 0, whole = 0;
        for (const ZmodConflict &k : c.list) {
            members += k.kind == ZMOD_CONFLICT_MEMBER;
            images += k.kind == ZMOD_CONFLICT_IMAGE;
            files += k.kind == ZMOD_CONFLICT_FILE;
            whole += k.kind == ZMOD_CONFLICT_FILE_AND_MEMBER;
        }
        ZTEST_CHECK_EQ(members, 1); /* box.bin#1 in a and c: c wins */
        ZTEST_CHECK_EQ(images, 1);
        ZTEST_CHECK_EQ(files, 1); /* plain.txt */
        ZTEST_CHECK_EQ(whole, 3); /* d's whole box.bin under a's #1 and c's #1 and #2 */
        for (const ZmodConflict &k : c.list) {
            if (k.kind == ZMOD_CONFLICT_MEMBER)
                ZTEST_CHECK(k.winner == 2 && k.loser == 1);
            if (k.kind == ZMOD_CONFLICT_FILE_AND_MEMBER)
                ZTEST_CHECK(k.loser == 0); /* the members are above the whole file */
        }
        /* Without the game's hooks a member path is a file of its own. */
        Conflicts plain;
        zmod_conflicts(active, nullptr, add_conflict, &plain);
        for (const ZmodConflict &k : plain.list)
            ZTEST_CHECK(k.kind == ZMOD_CONFLICT_FILE || k.kind == ZMOD_CONFLICT_IMAGE);
    }

    /* ---- Mounting: the order of the list is the order of the stack ---- */
    {
        ZfsSystem *files = zfs_create(1);
        ZTEST_CHECK_EQ(zmod_mount(files, active, zlog_channel("test")), 3);
        ZTEST_CHECK(read_entry(files, "data\\plain.txt") == "plain c");
        ZTEST_CHECK(read_entry(files, "data\\box.bin") == "DDDDDDDDDDDDDDDD");
        ZTEST_CHECK(read_entry(files, "data\\box.bin.edit\\03.png") == "png c");
        /* A file and the folder of its forms lie side by side in one mod. */
        ZTEST_CHECK(read_entry(files, "data\\pic.xtx") == "AAAA");
        ZTEST_CHECK(read_entry(files, "data\\pic.xtx.edit\\00.png") == "png pic a");
        zfs_destroy(files);
    }

    /* ---- The generated layer ---- */
    const fs::path game = root / "data" / "t1";
    make_pack(game / "main.zpk", ZPK_KIND_MAIN,
              {{"data\\box.bin", "0000111122223333"}, {"data\\pic.xtx", "XTX0"}, {"data\\plain.txt", "plain"}});
    const ZGameDiscSpec discs[] = {{"disc 1", "BOOT", "SET-1", 59940, nullptr}};
    ZGameModule module = {};
    module.id = "t1";
    module.discs = discs;
    module.disc_count = 1;
    module.main_pack = "main.zpk";
    module.modding = &kModding;
    const std::string main_pack = (game / "main.zpk").string();
    const std::string cache = (game / "modcache").string();
    auto prepare = [&](const ZmodList *list, ZmodLayerJob &job) {
        job = ZmodLayerJob();
        job.game = &module;
        job.mods = list;
        job.main_pack = main_pack.c_str();
        job.cache_folder = cache.c_str();
        return zmod_layer_prepare(&job);
    };
    {
        /* Members over the game's container: a's #1 below c's #1 and #2. */
        ZmodList *two = zmod_list_create();
        zmod_list_add(two, (mods / "a").string().c_str(), "t1");
        zmod_list_add(two, (mods / "c.zpk").string().c_str(), "t1");
        ZmodLayerJob job;
        built_twin_jobs = 0;
        ZTEST_CHECK_EQ(prepare(two, job), Z_OK);
        ZTEST_CHECK(job.needed && job.built);
        ZTEST_CHECK_EQ(job.containers, 1);
        ZTEST_CHECK_EQ(built_twin_jobs, 1);
        ZfsSystem *files = zfs_create(1);
        zfs_mount_pack(files, main_pack.c_str(), 0, nullptr);
        zmod_mount(files, two, zlog_channel("test"));
        ZTEST_CHECK_EQ(zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr), Z_OK);
        ZTEST_CHECK(read_entry(files, "data\\box.bin") == "0000c111c2223333");
        /* The twins of the recomposed container and of the changed file, read through the mods. */
        ZTEST_CHECK(read_entry(files, "twin:data\\box.bin") == "twin of 0000c111c2223333");
        ZTEST_CHECK(read_entry(files, "twin:data\\pic.xtx") == "twin of AAAA");
        ZTEST_CHECK(read_entry(files, "twin:data\\plain.txt") == "<none>"); /* feeds no twin */
        zfs_destroy(files);
        const std::string first = job.path;

        /* The same mods again: the layer is in the cache. */
        built_twin_jobs = 0;
        ZTEST_CHECK_EQ(prepare(two, job), Z_OK);
        ZTEST_CHECK(job.needed && !job.built && first == job.path);
        ZTEST_CHECK_EQ(built_twin_jobs, 0);

        /* A whole file above the members hides them; below them it is their base. */
        ZmodList *over = zmod_list_create();
        zmod_list_add(over, (mods / "a").string().c_str(), "t1");
        zmod_list_add(over, (mods / "d").string().c_str(), "t1");
        ZTEST_CHECK_EQ(prepare(over, job), Z_OK);
        ZTEST_CHECK(job.needed && job.path != first);
        ZTEST_CHECK_EQ(job.containers, 0);
        ZmodList *under = zmod_list_create();
        zmod_list_add(under, (mods / "d").string().c_str(), "t1");
        zmod_list_add(under, (mods / "a").string().c_str(), "t1");
        ZTEST_CHECK_EQ(prepare(under, job), Z_OK);
        ZTEST_CHECK_EQ(job.containers, 1);
        files = zfs_create(1);
        zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr);
        ZTEST_CHECK(read_entry(files, "data\\box.bin") == "DDDDa111DDDDDDDD");
        zfs_destroy(files);

        /* A changed file of a mod is another layer; the folder keeps four. */
        for (int i = 0; i < 6; i++) {
            write_file(mods / "a" / "data" / "pic.xtx", "AAA" + std::to_string(i));
            ZTEST_CHECK_EQ(prepare(two, job), Z_OK);
            ZTEST_CHECK(job.built);
        }
        int layers = 0;
        for (const auto &entry : fs::directory_iterator(cache))
            layers += entry.path().extension() == ".zpk";
        ZTEST_CHECK_EQ(layers, 4);
        ZTEST_CHECK(fs::exists(job.path));

        /* Mods that change nothing the layer holds need none. */
        ZmodList *plain = zmod_list_create();
        write_file(root / "plain-mod" / "mod.toml", manifest("plain", "t1"));
        write_file(root / "plain-mod" / "data" / "plain.txt", "other text");
        zmod_list_add(plain, (root / "plain-mod").string().c_str(), "t1");
        ZTEST_CHECK_EQ(prepare(plain, job), Z_OK);
        ZTEST_CHECK(!job.needed);

        /* An editable form: imported into a whole file of the layer and an entry that takes the place of
         * the builder's. */
        write_file(root / "form-mod" / "mod.toml", manifest("form", "t1"));
        write_file(root / "form-mod" / "data" / "pic.xtx.edit" / "notes.txt", "edit");
        write_file(root / "form-mod" / "data" / "pic.xtx.edit" / "00.png", "a picture, read at run time");
        ZmodList *form = zmod_list_create();
        zmod_list_add(form, (root / "form-mod").string().c_str(), "t1");
        ZTEST_CHECK_EQ(prepare(form, job), Z_OK);
        ZTEST_CHECK(job.needed && job.built);
        ZTEST_CHECK_EQ(job.forms, 1);
        files = zfs_create(1);
        zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr);
        ZTEST_CHECK(read_entry(files, "data\\pic.xtx") == "XTXedit");
        ZTEST_CHECK(read_entry(files, "twin:data\\pic.xtx") == "imported twin");
        ZTEST_CHECK(read_entry(files, "data\\pic.xtx.edit\\00.png") == "<none>");
        zfs_destroy(files);
        zmod_list_destroy(form);

        /* A member past the end of its container is left out with a note. */
        write_file(root / "far-mod" / "mod.toml", manifest("far", "t1"));
        write_file(root / "far-mod" / "data" / "box.bin#9", "9999");
        ZmodList *far = zmod_list_create();
        zmod_list_add(far, (root / "far-mod").string().c_str(), "t1");
        Lines notes;
        job = ZmodLayerJob();
        job.game = &module;
        job.mods = far;
        job.main_pack = main_pack.c_str();
        job.cache_folder = cache.c_str();
        job.note = add_line;
        job.user = &notes;
        ZTEST_CHECK_EQ(zmod_layer_prepare(&job), Z_OK);
        ZTEST_CHECK_EQ(job.containers, 0);
        ZTEST_CHECK_EQ(notes.lines.size(), 1);
        zmod_list_destroy(far);
        zmod_list_destroy(plain);
        zmod_list_destroy(under);
        zmod_list_destroy(over);
        zmod_list_destroy(two);
    }
    zmod_list_destroy(active);
    zmod_list_destroy(found);
    ZTEST_END();
}
