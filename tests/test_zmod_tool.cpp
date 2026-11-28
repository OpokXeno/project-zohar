/* zmod, the modding tool (tools/zmod/zmod_tool.h), on a small game made here: new, extract into the
 * kind folders (with --raw also the files and members), its patterns and its second run, diff of an
 * edited tree into a mod (a member, a picture enlarged by a
 * whole factor, a form of the game's export hook; a picture saved again with the same pixels is no
 * change), check of a sound and of a faulty mod, pack, the mod mounted with its generated layer, and
 * a recipe with its copy, script and glyphs lines. */
#include "zmod_tool.h"

#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zr.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

namespace fs = std::filesystem;

#define CHECK_TEXT(a, b) ZTEST_CHECK(std::string(a) == std::string(b))

namespace {

std::string read_text(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void write_text(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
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

/* ---- The game: data\box.bin of 4-byte members, data\pic.xtx with a twin of two pictures,
 * data\plain.txt with a form words.wav (the text in capitals), data\script.bin of strings, one a
 * line ---- */

bool t_is_container(const char *path) {
    return std::strcmp(path, "data\\box.bin") == 0;
}

int t_split(const char *path, const void *data, size_t size, void (*member)(void *, int, const void *, size_t),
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

int t_join(const char *path, const void *original, size_t size, const ZGameBytes *members, int count,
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

bool t_feeds_twins(const char *path) {
    return t_is_container(path);
}

int t_build_twins(ZGameTwinJob *job) {
    (void)job;
    return Z_OK;
}

std::string capitals(const void *data, size_t size) {
    std::string text(static_cast<const char *>(data), size);
    for (char &c : text)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

int t_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                   void (*form)(void *, const char *, const void *, size_t), void *user, char *error,
                   size_t error_size) {
    (void)files;
    (void)error;
    (void)error_size;
    if (std::strcmp(path, "data\\plain.txt") != 0)
        return 0;
    const std::string text = capitals(data, size);
    form(user, "words.wav", text.data(), text.size());
    return 1;
}

int t_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                   int count, void (*replace)(void *, const void *, size_t),
                   void (*entry)(void *, const char *, const void *, size_t), void *user, char *error,
                   size_t error_size) {
    (void)files;
    (void)data;
    (void)size;
    (void)entry;
    if (std::strcmp(path, "data\\plain.txt") != 0 || count != 1 || std::strcmp(forms[0].name, "words.wav") != 0) {
        std::snprintf(error, error_size, "no such form");
        return Z_ERROR_UNSUPPORTED;
    }
    replace(user, forms[0].data, forms[0].size);
    return Z_OK;
}

std::vector<std::string> script_lines(const void *data, size_t size) {
    std::vector<std::string> lines;
    std::string text(static_cast<const char *>(data), size), line;
    for (char c : text) {
        if (c == '\n') {
            lines.push_back(line);
            line.clear();
        } else {
            line += c;
        }
    }
    return lines;
}

uint32_t fnv(const std::string &text) {
    uint32_t h = 2166136261u;
    for (unsigned char c : text)
        h = (h ^ c) * 16777619u;
    return h;
}

int t_script_strings(const char *path, const void *data, size_t size, void (*string)(void *, const ZGameScriptString *),
                     void *user, char *error, size_t error_size) {
    (void)path;
    (void)error;
    (void)error_size;
    const std::vector<std::string> lines = script_lines(data, size);
    for (size_t i = 0; i < lines.size(); i++) {
        ZGameScriptString s = {"main", static_cast<int>(i), fnv(lines[i]), lines[i].data(), lines[i].size()};
        string(user, &s);
    }
    return static_cast<int>(lines.size());
}

int t_script_replace(const char *path, const void *data, size_t size, const char *scope, int number, const void *text,
                     size_t text_size, const uint32_t *expect, void (*out)(void *, const void *, size_t),
                     void (*note)(void *, const char *), void *user, char *error, size_t error_size) {
    (void)path;
    (void)note;
    std::vector<std::string> lines = script_lines(data, size);
    if (std::strcmp(scope, "main") != 0 || number < 0 || static_cast<size_t>(number) >= lines.size() ||
        (expect && fnv(lines[static_cast<size_t>(number)]) != *expect)) {
        std::snprintf(error, error_size, "no such string, or another hash");
        return Z_ERROR_FORMAT;
    }
    lines[static_cast<size_t>(number)] = std::string(static_cast<const char *>(text), text_size);
    std::string bytes;
    for (const std::string &l : lines)
        bytes += l + "\n";
    out(user, bytes.data(), bytes.size());
    return Z_OK;
}

/* A glyph patch of this game is the font file itself. */
int t_glyph_patch(ZfsSystem *files, const char *patch_path, void (*file)(void *, const char *, const void *, size_t),
                  void (*note)(void *, const char *), void *user, char *error, size_t error_size) {
    (void)files;
    (void)note;
    (void)error;
    (void)error_size;
    const std::string text = read_text(patch_path);
    file(user, "data\\font.bin", text.data(), text.size());
    file(user, "twin:data\\font.bin", "0123456789abcdef", 16);
    return Z_OK;
}

const ZGameModding kModding = {3,
                               t_is_container,
                               t_split,
                               t_join,
                               t_feeds_twins,
                               t_build_twins,
                               t_export_forms,
                               t_import_forms,
                               t_script_strings,
                               t_script_replace,
                               t_glyph_patch};

const ZGameDiscSpec kDiscs[] = {{"disc 1", "BOOT", "TEST-00001", 59940, nullptr}};

ZGameModule make_game() {
    ZGameModule game = {};
    game.id = "t1";
    game.label = "test";
    game.discs = kDiscs;
    game.disc_count = 1;
    game.main_pack = "main.zpk";
    game.modding = &kModding;
    return game;
}

/* A texture set twin of pictures of 4 x 2 pixels, each pixel of its picture's colour. */
std::string make_twin(const uint8_t key[16], int pictures) {
    const size_t header = 32, record = 48, pixels = 4 * 2 * 4;
    std::string twin(header + record * static_cast<size_t>(pictures) + pixels * static_cast<size_t>(pictures), '\0');
    auto put32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++)
            twin[at + static_cast<size_t>(i)] = static_cast<char>(v >> (8 * i));
    };
    put32(0, 0x3158545Au);
    put32(4, 1);
    std::memcpy(&twin[8], key, 16);
    put32(24, static_cast<uint32_t>(twin.size()));
    put32(28, static_cast<uint32_t>(pictures));
    for (int p = 0; p < pictures; p++) {
        const size_t r = header + record * static_cast<size_t>(p);
        const size_t offset = header + record * static_cast<size_t>(pictures) + pixels * static_cast<size_t>(p);
        twin[r] = 4;
        twin[r + 2] = 2;
        put32(r + 4, 3);
        put32(r + 16, static_cast<uint32_t>(offset));
        put32(r + 44, 0xFFFFFFFFu);
        for (size_t i = 0; i < 8; i++) {
            twin[offset + i * 4 + 0] = static_cast<char>(40 * (p + 1));
            twin[offset + i * 4 + 1] = static_cast<char>(i * 10);
            twin[offset + i * 4 + 2] = 7;
            twin[offset + i * 4 + 3] = static_cast<char>(i == 0 ? 0x80 : 0x40);
        }
    }
    return twin;
}

void make_pack(const fs::path &path, uint32_t kind, const std::vector<std::pair<std::string, std::string>> &entries) {
    fs::create_directories(path.parent_path());
    ZpkWriter *w = zpk_writer_create(path.string().c_str(), kind, nullptr, 1);
    for (const auto &e : entries)
        zpk_writer_add(w, e.first.c_str(), e.second.data(), e.second.size(), 0, 0);
    zpk_writer_finish(w);
}

const ZGameModule kGame = make_game();

int run(std::initializer_list<std::string> words, const std::vector<std::string> &common) {
    std::vector<std::string> all = {"zmod"};
    all.insert(all.end(), words.begin(), words.end());
    all.insert(all.end(), common.begin(), common.end());
    all.push_back("--quiet");
    std::vector<char *> argv;
    for (std::string &w : all)
        argv.push_back(w.data());
    const ZGameModule *games[] = {&kGame};
    return zmod_tool_run(static_cast<int>(argv.size()), argv.data(), games, 1);
}

/* Writes a picture of width by height with every pixel the colour given, alpha on the console's scale. */
void write_picture(const fs::path &path, int width, int height, uint8_t red) {
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4, 0x40);
    for (size_t i = 0; i < rgba.size(); i += 4)
        rgba[i] = red;
    zr_image_write_png(path.string().c_str(), width, height, rgba.data());
}

} // namespace

int main(int argc, char **argv) {
    const fs::path root = fs::path(argc > 1 ? argv[1] : ".") / "zmod_tool_work";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path packs = root / "packs";
    const std::string pic = "XTX pic file";
    uint8_t key[16];
    zfs_content_key(pic.data(), pic.size(), key);
    char hex[33];
    for (int i = 0; i < 16; i++)
        std::snprintf(hex + i * 2, 3, "%02x", key[i]);
    make_pack(packs / "main.zpk", ZPK_KIND_MAIN,
              {{"data\\box.bin", "AAAABBBBCCCC"},
               {"data\\pic.xtx", pic},
               {"data\\plain.txt", "some words"},
               {"data\\script.bin", "first line\nsecond line\n"},
               {"data\\font.bin", "the font"}});
    make_pack(packs / "render.zpk", ZPK_KIND_RENDER,
              {{hex, make_twin(key, 2)}, {"twin:data\\pic.xtx", std::string(reinterpret_cast<char *>(key), 16)}});
    const std::vector<std::string> common = {"--data-dir", (root / "user").string(), "--pack",
                                             (packs / "main.zpk").string()};
    const fs::path mods = root / "user" / "mods" / "t1";

    /* new */
    ZTEST_CHECK_EQ(run({"new", "fresh", "--name", "A fresh mod", "--author", "Me"}, common), 0);
    {
        ZmodInfo info;
        zmod_read((mods / "fresh").string().c_str(), "t1", &info);
        ZTEST_CHECK(info.valid);
        ZTEST_CHECK_STR(info.manifest.name, "A fresh mod");
        ZTEST_CHECK_STR(info.manifest.author, "Me");
    }
    ZTEST_CHECK_EQ(run({"new", "fresh"}, common), 1); /* there already */
    ZTEST_CHECK_EQ(run({"new", "Bad Id"}, common), 2);

    /* extract: everything, then a pattern */
    const fs::path tree = root / "tree";
    const fs::path pictures = tree / "textures" / "data" / "pic.xtx";
    ZTEST_CHECK_EQ(run({"extract", tree.string()}, common), 0);
    ZTEST_CHECK(fs::exists(pictures / "00.png"));
    ZTEST_CHECK(fs::exists(pictures / "01.png"));
    ZTEST_CHECK(!fs::exists(pictures / "02.png"));
    ZTEST_CHECK(read_text(pictures / "index.txt").find("01.png 4 x 2") != std::string::npos);
    CHECK_TEXT(read_text(tree / "sounds" / "data" / "plain.txt" / "words.wav"), "SOME WORDS");
    ZTEST_CHECK(!fs::exists(tree / "files")); /* no file as the game reads it without --raw */
    ZTEST_CHECK(!fs::exists(tree / "data"));
    ZTEST_CHECK_EQ(run({"extract", tree.string(), "--raw"}, common), 0);
    CHECK_TEXT(read_text(tree / "files" / "data" / "box.bin"), "AAAABBBBCCCC");
    CHECK_TEXT(read_text(tree / "files" / "data" / "box.bin#1"), "BBBB");
    CHECK_TEXT(read_text(tree / "files" / "data" / "box.bin#2"), "CCCC");
    const auto written = fs::last_write_time(tree / "files" / "data" / "box.bin#1");
    const auto form_written = fs::last_write_time(tree / "sounds" / "data" / "plain.txt" / "words.wav");
    ZTEST_CHECK_EQ(run({"extract", tree.string(), "--raw"}, common), 0); /* again: kept */
    ZTEST_CHECK(fs::last_write_time(tree / "files" / "data" / "box.bin#1") == written);
    ZTEST_CHECK(fs::last_write_time(tree / "sounds" / "data" / "plain.txt" / "words.wav") == form_written);
    ZTEST_CHECK_EQ(run({"extract", tree.string(), "--verify"}, common), 0);
    const fs::path some = root / "some";
    ZTEST_CHECK_EQ(run({"extract", some.string(), "data/pic*", "--raw"}, common), 0);
    ZTEST_CHECK(fs::exists(some / "files" / "data" / "pic.xtx"));
    ZTEST_CHECK(fs::exists(some / "textures" / "data" / "pic.xtx" / "00.png"));
    ZTEST_CHECK(!fs::exists(some / "files" / "data" / "box.bin"));
    ZTEST_CHECK(!fs::exists(some / "sounds"));

    /* edit and diff */
    write_text(tree / "files" / "data" / "box.bin#1", "bbbb");
    write_picture(pictures / "01.png", 8, 4, 200); /* twice the size */
    {
        /* 00.png saved again: other bytes, the same pixels */
        const fs::path p = pictures / "00.png";
        const std::string png = read_text(p);
        int w = 0, h = 0;
        uint8_t *rgba = nullptr;
        ZTEST_CHECK_EQ(zr_image_read_png(png.data(), png.size(), &w, &h, nullptr, nullptr, &rgba), Z_OK);
        zr_image_write_png_as_is(p.string().c_str(), w, h, rgba);
        zr_image_free_png(rgba);
        write_text(p, read_text(p) + std::string(4, '\0')); /* bytes after the picture's end */
    }
    write_text(tree / "sounds" / "data" / "plain.txt" / "words.wav", "OTHER WORDS");
    write_text(tree / "data" / "stray.bak", "a backup");           /* outside the kind folders */
    write_text(tree / "files" / "data" / "stray.bak", "a backup"); /* no file of the game */
    const fs::path mod = root / "made";
    ZTEST_CHECK_EQ(run({"diff", tree.string(), mod.string(), "--id", "made", "--name", "Made"}, common), 0);
    CHECK_TEXT(read_text(mod / "files" / "data" / "box.bin#1"), "bbbb");
    ZTEST_CHECK(fs::exists(mod / "textures" / "data" / "pic.xtx" / "01.png"));
    ZTEST_CHECK(!fs::exists(mod / "textures" / "data" / "pic.xtx" / "00.png"));
    ZTEST_CHECK(!fs::exists(mod / "textures" / "data" / "pic.xtx" / "index.txt"));
    ZTEST_CHECK(!fs::exists(mod / "files" / "data" / "box.bin"));
    ZTEST_CHECK(!fs::exists(mod / "files" / "data" / "box.bin#0"));
    ZTEST_CHECK(!fs::exists(mod / "files" / "data" / "stray.bak"));
    ZTEST_CHECK(!fs::exists(mod / "data"));
    CHECK_TEXT(read_text(mod / "sounds" / "data" / "plain.txt" / "words.wav"), "OTHER WORDS");
    {
        ZmodInfo info;
        zmod_read(mod.string().c_str(), "t1", &info);
        ZTEST_CHECK(info.valid);
        ZTEST_CHECK_STR(info.manifest.id, "made");
    }
    /* a file edited back to the game's leaves the mod at the next diff */
    write_text(tree / "files" / "data" / "box.bin#2", "XXXX");
    ZTEST_CHECK_EQ(run({"diff", tree.string(), mod.string()}, common), 0);
    ZTEST_CHECK(fs::exists(mod / "files" / "data" / "box.bin#2"));
    write_text(tree / "files" / "data" / "box.bin#2", "CCCC");
    ZTEST_CHECK_EQ(run({"diff", tree.string(), mod.string()}, common), 0);
    ZTEST_CHECK(!fs::exists(mod / "files" / "data" / "box.bin#2"));

    /* check */
    ZTEST_CHECK_EQ(run({"check", mod.string()}, common), 0);
    const fs::path bad = root / "bad";
    fs::copy(mod, bad, fs::copy_options::recursive, ec);
    write_picture(bad / "textures" / "data" / "pic.xtx" / "02.png", 4, 2, 1); /* no picture 2 */
    write_text(bad / "files" / "data" / "box.bin#7", "late");                 /* past the last member */
    write_text(bad / "files" / "data" / "nothing.bin", "?");                  /* no such file */
    ZTEST_CHECK_EQ(run({"check", bad.string()}, common), 1);
    fs::remove_all(bad, ec);
    fs::copy(mod, bad, fs::copy_options::recursive, ec);
    write_text(bad / "data" / "box.bin#1", "bbbb"); /* outside the kind folders */
    ZTEST_CHECK_EQ(run({"check", bad.string()}, common), 1);
    fs::remove_all(bad, ec);
    fs::copy(mod, bad, fs::copy_options::recursive, ec);
    write_picture(bad / "textures" / "data" / "pic.xtx" / "01.png", 6, 2, 1); /* not a whole factor */
    ZTEST_CHECK_EQ(run({"check", bad.string()}, common), 1);
    fs::remove_all(bad, ec);
    fs::copy(mod, bad, fs::copy_options::recursive, ec);
    write_text(bad / "sounds" / "data" / "plain.txt" / "other.wav", "?"); /* a form the import refuses */
    ZTEST_CHECK_EQ(run({"check", bad.string()}, common), 1);

    /* pack */
    const fs::path zpk = root / "made.zpk";
    ZTEST_CHECK_EQ(run({"pack", mod.string(), zpk.string()}, common), 0);
    {
        ZmodInfo info;
        zmod_read(zpk.string().c_str(), "t1", &info);
        ZTEST_CHECK(info.valid && info.pack);
        ZTEST_CHECK_EQ(run({"check", zpk.string()}, common), 0);
    }

    /* the mod mounted with its layer: the member, the picture and the imported form are seen */
    {
        ZmodList *list = zmod_list_create();
        zmod_list_add(list, zpk.string().c_str(), "t1");
        const std::string main_pack = (packs / "main.zpk").string(), cache = (root / "cache").string();
        ZmodLayerJob job = {};
        job.game = &kGame;
        job.mods = list;
        job.main_pack = main_pack.c_str();
        job.cache_folder = cache.c_str();
        ZTEST_CHECK_EQ(zmod_layer_prepare(&job), Z_OK);
        ZTEST_CHECK(job.needed);
        ZfsSystem *files = zfs_create(1);
        zfs_mount_pack(files, main_pack.c_str(), 0, nullptr);
        zfs_mount_pack(files, (packs / "render.zpk").string().c_str(), 0, nullptr);
        ZTEST_CHECK_EQ(zmod_mount(files, list, zlog_channel("test")), 1);
        ZTEST_CHECK_EQ(zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr), Z_OK);
        CHECK_TEXT(read_entry(files, "data\\box.bin"), "AAAAbbbbCCCC");
        CHECK_TEXT(read_entry(files, "data\\plain.txt"), "OTHER WORDS");
        CHECK_TEXT(read_entry(files, "data\\pic.xtx.edit\\01.png"),
                   read_text(mod / "textures" / "data" / "pic.xtx" / "01.png"));
        CHECK_TEXT(read_entry(files, "data\\pic.xtx.edit\\00.png"), "<none>");
        zfs_destroy(files);
        zmod_list_destroy(list);
    }

    /* extract with the active mods: the setting names the mod, which lies in the mods folder */
    fs::copy(mod, mods / "made", fs::copy_options::recursive, ec);
    write_text(root / "user" / "config" / "settings.toml", "[files.mods]\nt1 = \"made\"\n");
    ZTEST_CHECK_EQ(run({"list"}, common), 0);
    ZTEST_CHECK_EQ(run({"info", "data/box.bin"}, common), 0);
    ZTEST_CHECK_EQ(run({"info", "data/none.bin"}, common), 1);
    const fs::path modded = root / "modded";
    ZTEST_CHECK_EQ(run({"extract", modded.string(), "data/box.bin", "data/pic.xtx", "--with-mods", "--raw"}, common),
                   0);
    CHECK_TEXT(read_text(modded / "files" / "data" / "box.bin#1"), "bbbb");
    CHECK_TEXT(read_text(modded / "textures" / "data" / "pic.xtx" / "01.png"),
               read_text(mod / "textures" / "data" / "pic.xtx" / "01.png"));
    /* a second mod over the same member conflicts with the active one */
    const fs::path second = root / "second";
    write_text(second / "mod.toml", "id = \"second\"\nname = \"Second\"\nversion = \"1\"\ngame = \"t1\"\n");
    write_text(second / "files" / "data" / "box.bin#1", "2222");
    ZTEST_CHECK_EQ(run({"check", second.string()}, common), 0);

    /* recipe */
    const fs::path recipe_folder = root / "recipe";
    write_text(recipe_folder / "tables" / "text" / "main.txt", "hello \"Hello\"\n");
    write_text(recipe_folder / "patch.txt", "the new font");
    char line[256];
    std::snprintf(line, sizeof(line), "script data/script.bin main 1 %08x \"other\\tline\" # a comment\n",
                  fnv("second line"));
    write_text(recipe_folder / "recipe.txt", std::string("# a recipe\ncopy tables\n") + line + "glyphs patch.txt\n");
    const fs::path made = root / "translation";
    ZTEST_CHECK_EQ(run({"recipe", (recipe_folder / "recipe.txt").string(), made.string(), "--id", "tr", "--zpk",
                        (root / "tr.zpk").string()},
                       common),
                   0);
    CHECK_TEXT(read_text(made / "text" / "main.txt"), "hello \"Hello\"\n");
    CHECK_TEXT(read_text(made / "files" / "data" / "script.bin"), "first line\nother\tline\n");
    CHECK_TEXT(read_text(made / "files" / "data" / "font.bin"), "the new font");
    CHECK_TEXT(read_text(made / "files" / "twin" / "data" / "font.bin"), "0123456789abcdef");
    ZTEST_CHECK(fs::exists(root / "tr.zpk"));
    ZTEST_CHECK_EQ(run({"check", made.string()}, common), 0);
    ZTEST_CHECK_EQ(run({"strings", "data/script.bin"}, common), 0);
    /* a hash of other data is refused, and the folder is not emptied without --clean */
    write_text(recipe_folder / "wrong.txt", "script data/script.bin main 1 00000000 \"x\"\n");
    ZTEST_CHECK_EQ(run({"recipe", (recipe_folder / "wrong.txt").string(), (root / "wrong").string()}, common), 1);
    ZTEST_CHECK_EQ(run({"recipe", (recipe_folder / "recipe.txt").string(), made.string()}, common), 1);
    ZTEST_CHECK_EQ(run({"recipe", (recipe_folder / "recipe.txt").string(), made.string(), "--clean"}, common), 0);

    ZTEST_CHECK_EQ(run({"nonsense"}, common), 2);
    ZTEST_END();
}
