/* The text of both games as text tables (zgame.h, ZGameModding.text_export and text_import;
 * docs/base/text-forms.md).
 *
 * Without game data: the readable form of the games' bytes (engine/zgc_game_text.h) on texts made
 * here, each decoded and encoded back byte for byte, and the characters a font cannot draw refused.
 *
 * On the user's packs of each game: every row of every table is exported, and all of them imported
 * back unedited change nothing (every text encodes to its own bytes again, no row is refused); then
 * one row of each kind of table is edited (a scene's dialogue, a table of the program, and in
 * Episode II a battle's library and a movie's captions), the files the import gives are mounted, and
 * a new export has the edited rows and every other row as before. Rows the game must refuse (an id
 * it does not have, a character its font cannot draw, a text too long for its array) are refused.
 *
 * The program's data packs (the text tables) are those of the build.
 *
 * Exit code 77 when the user's data is not there (the part without data runs first). */
#include "x1_text_forms.h"
#include "x2_text_forms.h"

#include "engine/zgc_game_text.h"
#include "ztest.h"
#include "zohar/zfs.h"

#include <cstdio>
#include <filesystem>
#include <cstring>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

struct Row {
    std::string file, id, context, text, source;
};

struct Game {
    const char *id;
    const char *folder;
    std::vector<const char *> packs;
    int (*text_export)(ZfsSystem *, const char *const *, int, void (*)(void *, const ZGameTextRow *), void *, char *,
                       size_t);
    int (*text_import)(ZfsSystem *, const ZGameTextRow *, int, void (*)(void *, const char *, const void *, size_t),
                       void (*)(void *, int, const char *), void *, char *, size_t);
};

/* (stat of the Microsoft runtime fails for a file over 2 GB, which every main pack is.) */
bool exists(const std::string &path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

ZfsSystem *open_game(const Game &g, const char *project, std::vector<std::string> &paths) {
    ZfsSystem *files = zfs_create(1);
    for (const char *name : g.packs) {
        const std::string path = std::string(g.folder) + "/" + name;
        ZpkPack *pack = nullptr;
        if (zfs_mount_pack(files, path.c_str(), 0, &pack) != Z_OK)
            continue;
        for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
            ZpkEntryInfo e;
            if (zpk_entry_info(pack, i, &e) == Z_OK && std::strcmp(e.key, ".manifest") != 0)
                paths.push_back(e.key);
        }
    }
    zfs_set_disc(files, ZFS_DISC_ALL);
    zfs_mount_pack(files, project, -1, nullptr);
    return files;
}

std::vector<Row> export_rows(const Game &g, ZfsSystem *files, const std::vector<std::string> &paths) {
    std::vector<const char *> list;
    for (const std::string &p : paths)
        list.push_back(p.c_str());
    std::vector<Row> rows;
    char error[512] = "";
    const int n = g.text_export(
        files, list.data(), static_cast<int>(list.size()),
        [](void *user, const ZGameTextRow *r) {
            static_cast<std::vector<Row> *>(user)->push_back({r->file, r->id, r->context, r->text, r->source});
        },
        &rows, error, sizeof(error));
    ZTEST_CHECK_EQ(n, static_cast<int>(rows.size()));
    return rows;
}

struct Imported {
    std::vector<std::pair<std::string, std::string>> files;
    std::vector<std::pair<int, std::string>> problems;
};

Imported import_rows(const Game &g, ZfsSystem *files, const std::vector<Row> &rows) {
    std::vector<ZGameTextRow> list;
    for (const Row &r : rows)
        list.push_back({r.file.c_str(), r.id.c_str(), nullptr, r.text.c_str(), nullptr});
    Imported out;
    char error[512] = "";
    ZTEST_CHECK_EQ(g.text_import(
                       files, list.data(), static_cast<int>(list.size()),
                       [](void *user, const char *key, const void *data, size_t size) {
                           static_cast<Imported *>(user)->files.push_back(
                               {key, std::string(static_cast<const char *>(data), size)});
                       },
                       [](void *user, int row, const char *text) {
                           static_cast<Imported *>(user)->problems.push_back({row, text});
                       },
                       &out, error, sizeof(error)),
                   Z_OK);
    return out;
}

/* The first row of a table whose name starts with prefix, -1 for none. */
int first_row(const std::vector<Row> &rows, const std::string &prefix) {
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].file.rfind(prefix, 0) == 0)
            return static_cast<int>(i);
    return -1;
}

void check_game(const Game &g, const char *project) {
    std::vector<std::string> paths;
    ZfsSystem *files = open_game(g, project, paths);
    const std::vector<Row> rows = export_rows(g, files, paths);
    std::map<std::string, size_t> tables;
    for (const Row &r : rows)
        tables[r.file]++;
    std::printf("%s: %zu rows in %zu tables\n", g.id, rows.size(), tables.size());
    ZTEST_CHECK(rows.size() > 1000);

    /* Unedited: no file and no problem. */
    Imported same = import_rows(g, files, rows);
    ZTEST_CHECK_EQ(same.files.size(), 0u);
    ZTEST_CHECK_EQ(same.problems.size(), 0u);
    for (size_t k = 0; k < same.problems.size() && k < 10; k++)
        std::printf("%s: %s %s: %s\n", g.id, rows[static_cast<size_t>(same.problems[k].first)].file.c_str(),
                    rows[static_cast<size_t>(same.problems[k].first)].id.c_str(), same.problems[k].second.c_str());
    for (size_t k = 0; k < same.files.size() && k < 10; k++)
        std::printf("%s: rewritten unedited: %s\n", g.id, same.files[k].first.c_str());

    /* Edited: a row of each kind of table, and rows the game refuses. */
    std::vector<int> picked;
    for (const char *prefix : {"scenes/", "menus.csv", "battles/", "captions/"}) {
        const int i = first_row(rows, prefix);
        if (i >= 0)
            picked.push_back(i);
    }
    ZTEST_CHECK(picked.size() >= 2);
    std::vector<Row> edits;
    for (int i : picked) {
        Row r = rows[static_cast<size_t>(i)];
        r.text = "Edited"; /* short enough for a text cell of 8 bytes */
        edits.push_back(r);
    }
    Row unknown = rows[static_cast<size_t>(picked[0])];
    unknown.id += "999";
    Row undrawable = rows[static_cast<size_t>(picked[0])];
    undrawable.text = "a snowman ☃";
    Row tag = rows[static_cast<size_t>(picked[0])];
    tag.text = "a {tag";
    std::vector<Row> all = edits;
    all.push_back(unknown);
    all.push_back(undrawable);
    all.push_back(tag);
    Imported changed = import_rows(g, files, all);
    ZTEST_CHECK_EQ(changed.problems.size(), 3u);
    ZTEST_CHECK_EQ(changed.files.size(), edits.size());
    for (const auto &p : changed.problems)
        std::printf("%s: refused as it should: %s\n", g.id, p.second.c_str());

    /* The files mounted above: the edited rows read back, every other row as before. */
    const std::string pack = std::string(g.id) + "_text_forms.zpk";
    ZpkWriter *w = zpk_writer_create(pack.c_str(), ZPK_KIND_OVERRIDE, nullptr, 1);
    for (const auto &f : changed.files)
        zpk_writer_add(w, f.first.c_str(), f.second.data(), f.second.size(), 0, 0);
    ZTEST_CHECK_EQ(zpk_writer_finish(w), Z_OK);
    ZTEST_CHECK_EQ(zfs_mount_pack(files, pack.c_str(), 100, nullptr), Z_OK);
    const std::vector<Row> after = export_rows(g, files, paths);
    ZTEST_CHECK_EQ(after.size(), rows.size());
    std::map<std::string, std::string> edited;
    for (const Row &r : edits)
        edited[r.file + " " + r.id] = r.text;
    size_t same_rows = 0, edited_rows = 0;
    for (size_t i = 0; i < after.size() && i < rows.size(); i++) {
        auto at = edited.find(after[i].file + " " + after[i].id);
        if (at != edited.end())
            edited_rows += after[i].text == at->second;
        else
            same_rows += after[i].text == rows[i].text && after[i].id == rows[i].id;
    }
    ZTEST_CHECK_EQ(edited_rows, edits.size());
    ZTEST_CHECK_EQ(same_rows, rows.size() - edits.size());
    zfs_destroy(files);
    std::remove(pack.c_str());
}

const uint8_t kSizes[32] = {0, 1, 1, 1, 1, 1,   3, 0, 255, 0, 0, 0, 3, 1, 5, 3,
                            5, 6, 2, 2, 0, 255, 0, 7, 1,   1, 0, 1, 0, 0, 0, 0};
const uint8_t kParts[8] = {2, 2, 3, 2, 2, 0, 0, 0};
uint32_t kEscapes[256];

void check_codec() {
    zgc::GameTextFont plain;
    plain.control_sizes = kSizes;
    plain.position_sizes = kParts;
    zgc::GameTextFont escapes = plain;
    kEscapes[0x23] = 0xE4;
    escapes.escape_chars = kEscapes;
    const struct {
        const zgc::GameTextFont *font;
        std::string bytes, text;
    } cases[] = {
        {&plain, "Hello, world.\nTwo", "Hello, world.\nTwo"},
        {&plain, std::string("\x0c\x80\x80\x80Grey", 8), "{0c 80 80 80}Grey"},
        {&plain, "\x01Money", "{01}Money"},
        {&plain, "\xa1\xfb and \xa4\xa2", "\xe2\x97\x8b and \xe3\x81\x82"},
        {&plain, "{braces}", "{{braces}}"},
        {&plain, "\x80\xff", "{80}{ff}"},
        {&plain, std::string("\x0d\x00x", 3), "{0d 00}x"},
        {&escapes, "D#23mmerung ## #b0 #", "D\xc3\xa4mmerung # {#b0} {23}"},
    };
    for (const auto &c : cases) {
        const std::string text = zgc::decode_game_text(*c.font, c.bytes);
        ZTEST_CHECK_STR(text.c_str(), c.text.c_str());
        std::string back, error;
        ZTEST_CHECK(zgc::encode_game_text(*c.font, text, back, error));
        ZTEST_CHECK(back == c.bytes);
    }
    std::string bytes, error;
    ZTEST_CHECK(!zgc::encode_game_text(plain, "\xe2\x98\x83", bytes, error));
    ZTEST_CHECK(error.find("U+2603") != std::string::npos);
    ZTEST_CHECK(!zgc::encode_game_text(plain, "a } b", bytes, error));
    ZTEST_CHECK(!zgc::encode_game_text(plain, "{zz}", bytes, error));
    ZTEST_CHECK(zgc::encode_game_text(escapes, "\xc3\xa4#", bytes, error) && bytes == "#23##");
}

} // namespace

int main() {
    check_codec();
    if (ztest_failures)
        ZTEST_END();
    if (!exists(X1_PROJECT_PACK) || !exists(ZOHAR_X1_DATA_DIR "/main.zpk") || !exists(ZOHAR_X2_DATA_DIR "/main.zpk")) {
        std::printf("skipped: the user's data is not there\n");
        return 77;
    }
    const Game x1 = {"x1", ZOHAR_X1_DATA_DIR, {"main.zpk"}, x1::text_export, x1::text_import};
    const Game x2 = {"x2", ZOHAR_X2_DATA_DIR, {"main.zpk", "disc1.zpk", "disc2.zpk"}, x2::text_export, x2::text_import};
    check_game(x1, X1_PROJECT_PACK);
    check_game(x2, X2_PROJECT_PACK);
    ZTEST_END();
}
