/* Episode III's data tables (zgame.h, ZGameModding.table_export and table_import, docs/x3/tables.md)
 * and its glyph patches (x3_glyph_patch.h).
 *
 * Without game data: a glyph patch on a made font file draws the pictures and the width entry of a
 * byte's glyph and refuses the cells the marks take.
 *
 * On the converted packs: every table is exported and every cell imported back unedited changes no
 * file and is refused nowhere. A cell of each table file is changed and changed back over the changed
 * file, which gives the game's file again byte for byte. Edits of names, numbers, shop lists and flags
 * read back from a new export with every other cell as before. Cells the game must refuse (a row
 * or a column it does not have, a value out of range, an id that names no record, a character its font
 * cannot draw, a name longer than the game's buffers) are refused with their table, row and column.
 *
 * Exit code 77 when the converted data is not there (the part without data runs first). */
#include "engine/zgc_data_table.h"
#include "x3_font_twin.h"
#include "x3_glyph_patch.h"
#include "x3_tables.h"
#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zmod.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>
#include <vector>

extern "C" const ZGameModding x3_game_modding;

namespace {

struct Table {
    std::string source;
    std::vector<std::string> columns, ids;
    std::map<std::string, std::vector<std::string>> rows;
};

using Tables = std::map<std::string, Table>;

struct Game {
    const char *id;
    const char *folder;
    std::vector<const char *> packs;
    const ZGameModding *modding;
};

/* (stat of the Microsoft runtime fails for a file over 2 GB, which every main pack is.) */
bool exists(const std::string &path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

ZfsSystem *open_game(const Game &g, std::vector<std::string> &paths) {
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
    return files;
}

Tables export_tables(const Game &g, ZfsSystem *files, const std::vector<std::string> &paths) {
    (void)paths;
    Tables tables;
    char error[512] = "";
    const int n = g.modding->table_export(
        files,
        [](void *user, const ZGameTable *t) {
            Table &table = (*static_cast<Tables *>(user))[t->name];
            table.source = t->source;
            table.columns.assign(t->columns + 1, t->columns + t->column_count);
            for (int r = 0; r < t->row_count; r++) {
                const char *const *cells = t->cells + static_cast<size_t>(r) * static_cast<size_t>(t->column_count);
                table.ids.push_back(cells[0]);
                table.rows[cells[0]].assign(cells + 1, cells + t->column_count);
            }
        },
        &tables, error, sizeof(error));
    if (n < 0)
        std::fprintf(stderr, "%s: the export failed: %s\n", g.id, error);
    return tables;
}

struct Edit {
    std::string file, id, column, value;
};

struct Imported {
    std::map<std::string, std::string> files;
    std::vector<std::pair<int, std::string>> problems;
};

Imported import(const Game &g, ZfsSystem *files, const std::vector<Edit> &edits) {
    std::vector<ZGameTableCell> list;
    for (const Edit &e : edits)
        list.push_back({e.file.c_str(), e.id.c_str(), e.column.c_str(), e.value.c_str()});
    Imported out;
    char error[512] = "";
    const int r = g.modding->table_import(
        files, list.data(), static_cast<int>(list.size()),
        [](void *user, const char *key, const void *data, size_t size) {
            static_cast<Imported *>(user)->files[key] = std::string(static_cast<const char *>(data), size);
        },
        [](void *user, int edit, const char *text) { static_cast<Imported *>(user)->problems.push_back({edit, text}); },
        &out, error, sizeof(error));
    if (r != Z_OK)
        out.problems.push_back({-1, error});
    return out;
}

std::string read_entry(ZfsSystem *files, const std::string &path) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return std::string();
    std::string data(static_cast<size_t>(zfs_size(f)), '\0');
    zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size()));
    zfs_close(f);
    return data;
}

/* Mounts the files of an import above everything, in a pack of the test's own. */
void mount_files(ZfsSystem *files, const std::map<std::string, std::string> &entries, const std::string &pack,
                 int priority) {
    ZpkWriter *w = zpk_writer_create(pack.c_str(), ZPK_KIND_OVERRIDE, nullptr, 1);
    for (const auto &e : entries)
        zpk_writer_add(w, e.first.c_str(), e.second.data(), e.second.size(), 0, 0);
    zpk_writer_finish(w);
    zfs_mount_pack(files, pack.c_str(), priority, nullptr);
}

const std::string *cell(const Tables &tables, const std::string &file, const std::string &id,
                        const std::string &column) {
    auto t = tables.find(file);
    if (t == tables.end())
        return nullptr;
    auto r = t->second.rows.find(id);
    if (r == t->second.rows.end())
        return nullptr;
    for (size_t k = 0; k < t->second.columns.size(); k++)
        if (t->second.columns[k] == column)
            return &r->second[k];
    return nullptr;
}

/* Every cell of the export but those named, as before: the information columns and the names beside
 * references follow the records they name. */
int cells_changed(const Tables &a, const Tables &b) {
    int changed = 0;
    for (const auto &t : a)
        for (const auto &row : t.second.rows) {
            auto other = b.find(t.first);
            if (other == b.end() || !other->second.rows.count(row.first)) {
                changed += static_cast<int>(row.second.size());
                continue;
            }
            const auto &cells = other->second.rows.at(row.first);
            for (size_t k = 0; k < row.second.size(); k++)
                if (k >= cells.size() || (!zmod_table_column_is_info(t.second.columns[k].c_str()) &&
                                          !zmod_table_cells_equal(cells[k].c_str(), row.second[k].c_str()))) {
                    changed++;
                    std::printf("  changed: %s row %s column %s: %s -> %s\n", t.first.c_str(), row.first.c_str(),
                                t.second.columns[k].c_str(), row.second[k].c_str(),
                                k < cells.size() ? cells[k].c_str() : "");
                }
        }
    return changed;
}

/* A glyph patch on a made font file: the byte e9 draws glyph 361 in the fixed picture and in the
 * proportional picture 937, with its inked columns as the width entry. A cell of the mark area and a
 * width past the cell are refused. */
void test_glyph_patch(const std::string &work) {
    std::vector<uint8_t> font(x3::kFontFileSize, 0);
    /* plane 1 ink in picture 5, which a glyph of plane 0 keeps */
    font[x3::kFontImageSize * 5] = 0x04;
    font[x3::kFontImageSize * 5 + 3 * 20 + 3] = 0x04;
    std::string rows;
    for (int y = 0; y < 24; y++)
        rows += y == 3 ? "|   #+.              |\n" : "|                    |\n";
    const std::string path = work + "/x3_patch.txt";
    auto write_patch = [&](const std::string &text) { std::ofstream(path, std::ios::binary) << text; };
    write_patch("font mnu\\us\\font1.bin\nglyph byte e9\nwidth auto\n" + rows + "glyph cell 5\n" + rows);
    std::string name, why;
    std::vector<uint8_t> out;
    std::vector<std::string> lines;
    ZTEST_CHECK(x3::apply_glyph_patch(path, font, name, out, lines, why));
    ZTEST_CHECK_STR(name.c_str(), "mnu\\us\\font1.bin");
    ZTEST_CHECK_EQ(lines.size(), 2u);
    if (out.size() == font.size()) {
        const size_t fixed = x3::kFontImageSize * 361 + 3 * 20, proportional = x3::kFontImageSize * 937 + 3 * 20;
        ZTEST_CHECK_EQ(out[fixed + 3], 3);
        ZTEST_CHECK_EQ(out[fixed + 4], 2);
        ZTEST_CHECK_EQ(out[proportional + 5], 1);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 361 * 2], 3);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 361 * 2 + 1], 5);
        ZTEST_CHECK_EQ(out[x3::kFontImageSize * 5], 0x04);
        ZTEST_CHECK_EQ(out[x3::kFontImageSize * 5 + 3 * 20 + 3], 0x07);
    }
    write_patch("font mnu\\us\\font1.bin\nglyph cell 970\n" + rows);
    ZTEST_CHECK(!x3::apply_glyph_patch(path, font, name, out, lines, why));
    write_patch("font mnu\\us\\font1.bin\nglyph proportional 41\nwidth 3 20\n" + rows);
    ZTEST_CHECK(!x3::apply_glyph_patch(path, font, name, out, lines, why));
}

/* Real-font glyph patch check on mnu\us\font1.bin: verifies that the original font's width table
 * stores exact first and last inked columns (and 0, 19 for blank glyphs), and that x3::glyph_patch
 * patches the real font cleanly while preserving other planes and producing a valid font twin. */
void test_real_font_glyph_patch(ZfsSystem *files, const std::string &work) {
    const std::string original = read_entry(files, "mnu\\us\\font1.bin");
    ZTEST_CHECK_EQ(original.size(), x3::kFontFileSize);
    if (original.size() != x3::kFontFileSize)
        return;
    const auto *orig = reinterpret_cast<const uint8_t *>(original.data());
    int span_mismatches = 0, inked_glyphs = 0, blank_glyphs = 0;
    for (uint32_t g = 0; g < 0x180; g++) {
        const uint32_t img = 0x240u + g;
        const uint32_t plane = img >> 10;
        const size_t off = static_cast<size_t>(img & (x3::kFontImages - 1)) * x3::kFontImageSize;
        int first = -1, last = -1;
        for (int y = 0; y < 24; y++)
            for (int x = 0; x < 20; x++)
                if (((orig[off + static_cast<size_t>(y * 20 + x)] >> (plane * 2)) & 3u) != 0) {
                    first = first < 0 || x < first ? x : first;
                    last = x > last ? x : last;
                }
        const uint8_t e0 = orig[x3::kFontSpanTableOffset + static_cast<size_t>(g) * 2];
        const uint8_t e1 = orig[x3::kFontSpanTableOffset + static_cast<size_t>(g) * 2 + 1];
        if (first < 0) {
            blank_glyphs++;
            if (e0 != 0 || e1 != 19)
                span_mismatches++;
        } else {
            inked_glyphs++;
            if (e0 != first || e1 != last)
                span_mismatches++;
        }
    }
    ZTEST_CHECK(inked_glyphs > 0);
    ZTEST_CHECK_EQ(span_mismatches, 0);

    std::string rows;
    for (int y = 0; y < 24; y++)
        rows += y == 3 ? "|   #+.              |\n" : "|                    |\n";
    const std::string path = work + "/x3_real_patch.txt";
    std::ofstream(path, std::ios::binary)
        << "font mnu\\us\\font1.bin\nglyph byte e9\nwidth auto\n" << rows << "glyph proportional 41\nwidth 2 14\n"
        << rows;
    struct Patched {
        std::map<std::string, std::vector<uint8_t>> files;
        std::vector<std::string> notes;
    } patched;
    char error[512] = "";
    const int r = x3::glyph_patch(
        files, path.c_str(),
        [](void *user, const char *key, const void *data, size_t size) {
            const auto *p = static_cast<const uint8_t *>(data);
            static_cast<Patched *>(user)->files[key].assign(p, p + size);
        },
        [](void *user, const char *text) { static_cast<Patched *>(user)->notes.push_back(text); }, &patched, error,
        sizeof(error));
    ZTEST_CHECK_EQ(r, Z_OK);
    ZTEST_CHECK_EQ(patched.files.size(), 1u);
    ZTEST_CHECK_EQ(patched.notes.size(), 2u);
    auto it = patched.files.find("mnu\\us\\font1.bin");
    ZTEST_CHECK(it != patched.files.end() && it->second.size() == x3::kFontFileSize);
    if (it != patched.files.end() && it->second.size() == x3::kFontFileSize) {
        const std::vector<uint8_t> &out = it->second;
        const size_t fixed = x3::kFontImageSize * 361 + 3 * 20;
        const size_t proportional = x3::kFontImageSize * 937 + 3 * 20;
        const size_t prop_41 = x3::kFontImageSize * (0x41 + 0x240) + 3 * 20;
        ZTEST_CHECK_EQ(out[fixed + 3] & 3u, 3u);
        ZTEST_CHECK_EQ(out[fixed + 4] & 3u, 2u);
        ZTEST_CHECK_EQ(out[fixed + 5] & 3u, 1u);
        ZTEST_CHECK_EQ(out[fixed + 3] & 0xFCu, orig[fixed + 3] & 0xFCu);
        ZTEST_CHECK_EQ(out[proportional + 3] & 3u, 3u);
        ZTEST_CHECK_EQ(out[proportional + 4] & 3u, 2u);
        ZTEST_CHECK_EQ(out[proportional + 5] & 3u, 1u);
        ZTEST_CHECK_EQ(out[proportional + 3] & 0xFCu, orig[proportional + 3] & 0xFCu);
        ZTEST_CHECK_EQ(out[prop_41 + 3] & 3u, 3u);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 361 * 2], 3u);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 361 * 2 + 1], 5u);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 0x41 * 2], 2u);
        ZTEST_CHECK_EQ(out[x3::kFontSpanTableOffset + 0x41 * 2 + 1], 14u);
        ZTEST_CHECK(std::equal(out.begin() + static_cast<long>(x3::kFontMarkSheetOffset), out.end(),
                               orig + x3::kFontMarkSheetOffset));
        std::vector<uint8_t> twin;
        std::string why;
        ZTEST_CHECK(x3::build_font_twin(out.data(), out.size(), twin, why));
        ZTEST_CHECK(!twin.empty());
    }
    std::printf("x3: real font1.bin checked (%d inked, %d blank proportional glyphs) and patched\n", inked_glyphs,
                blank_glyphs);
}

/* Effect chunk-list containers (.esd and .esp) in main.zpk: every non-empty container splits and
 * joins back byte for byte, and a replaced member round-trips with the other members intact. */
void test_effect_containers(const Game &g, ZfsSystem *files) {
    ZTEST_CHECK_EQ(g.modding->version, 3u);
    ZTEST_CHECK(g.modding->is_container("ef\\esd\\pe700\\pe715_001.esd"));
    ZTEST_CHECK(g.modding->is_container("ef\\esp\\pe511.ESP"));
    ZTEST_CHECK(!g.modding->is_container("mnu\\us\\font1.bin"));
    ZTEST_CHECK(!g.modding->is_container(nullptr));

    const std::string main_pack = std::string(g.folder) + "/" + g.packs[0];
    int error_code = 0;
    ZpkPack *pack = zpk_open(main_pack.c_str(), &error_code);
    ZTEST_CHECK(pack != nullptr);
    if (!pack)
        return;

    struct Members {
        std::vector<std::vector<uint8_t>> list;
    };
    auto take = [](void *user, int index, const void *data, size_t size) {
        auto &m = *static_cast<Members *>(user);
        if (static_cast<size_t>(index) >= m.list.size())
            m.list.resize(static_cast<size_t>(index) + 1);
        const auto *p = static_cast<const uint8_t *>(data);
        m.list[static_cast<size_t>(index)].assign(p, p + size);
    };
    auto append = [](void *user, const void *data, size_t size) {
        auto &out = *static_cast<std::vector<uint8_t> *>(user);
        const auto *p = static_cast<const uint8_t *>(data);
        out.insert(out.end(), p, p + size);
    };
    auto do_split = [&](const std::string &path, const std::vector<uint8_t> &data, Members &out) {
        char err[256] = "";
        out.list.clear();
        return g.modding->split(path.c_str(), data.data(), data.size(), take, &out, err, sizeof(err)) >= 0;
    };
    auto do_join = [&](const std::string &path, const std::vector<uint8_t> &original,
                       const std::vector<std::vector<uint8_t>> &members, std::vector<uint8_t> &out) {
        std::vector<ZGameBytes> list;
        for (const std::vector<uint8_t> &b : members)
            list.push_back({b.data(), b.size()});
        char err[256] = "";
        out.clear();
        return g.modding->join(path.c_str(), original.data(), original.size(), list.data(),
                               static_cast<int>(list.size()), append, &out, err, sizeof(err)) == Z_OK;
    };

    uint64_t containers = 0, exact = 0, replaced = 0, total_members = 0, empty_skipped = 0;
    bool checked_export_forms = false;
    std::vector<std::string> failed;
    for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, i, &info) != Z_OK || !g.modding->is_container(info.key))
            continue;
        const std::string path = info.key;
        std::vector<uint8_t> data(static_cast<size_t>(info.size)), back;
        if (!data.empty())
            zpk_read(pack, i, 0, data.data(), data.size());
        containers++;
        Members m;
        if (data.empty()) {
            ZTEST_CHECK(!do_split(path, data, m));
            empty_skipped++;
            continue;
        }
        if (!do_split(path, data, m)) {
            failed.push_back(path + " (split)");
            continue;
        }
        total_members += m.list.size();
        if (do_join(path, data, m.list, back) && back == data)
            exact++;
        else
            failed.push_back(path + " (join)");
        if (!checked_export_forms && !m.list.empty() && g.modding->export_forms) {
            checked_export_forms = true;
            char err[256] = "";
            int forms = 0;
            const int exported = g.modding->export_forms(
                files, path.c_str(), data.data(), data.size(),
                [](void *user, const char *, const void *, size_t) { (*static_cast<int *>(user))++; }, &forms, err,
                sizeof(err));
            ZTEST_CHECK_EQ(exported, 0);
            ZTEST_CHECK_EQ(forms, 0);
        }
        if (m.list.empty())
            continue;
        std::vector<std::vector<uint8_t>> changed = m.list;
        std::vector<uint8_t> &last = changed.back();
        last.resize(last.size() + 100, 0);
        Members again;
        if (do_join(path, data, changed, back) && do_split(path, back, again) && again.list.size() == m.list.size()) {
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
    std::printf("%s: %llu effect containers (%llu empty skipped), %llu members, %llu joined back byte for byte, "
                "%llu with a replaced member\n",
                g.id, static_cast<unsigned long long>(containers), static_cast<unsigned long long>(empty_skipped),
                static_cast<unsigned long long>(total_members), static_cast<unsigned long long>(exact),
                static_cast<unsigned long long>(replaced));
    for (size_t k = 0; k < failed.size() && k < 20; k++)
        std::printf("  failed: %s\n", failed[k].c_str());
    ZTEST_CHECK(containers > 0);
    ZTEST_CHECK(exact > 0);
    ZTEST_CHECK(replaced > 0);
    ZTEST_CHECK_EQ(failed.size(), 0u);
}

/* The changes a game's data must show: per game, edits and the cells they give, and edits refused. */
struct Case {
    Edit edit;
    std::string expect; /* the cell a new export gives; empty for an edit the game refuses */
};

std::vector<Case> cases_of(const std::string &game) {
    if (game == "x3")
        return {
            {{"items/items.csv", "1", "name", "Medical Kit"}, "Medical Kit"},
            {{"items/items.csv", "1", "description", "Restores a little HP."}, "Restores a little HP."},
            {{"items/items.csv", "1", "price", "77"}, "77"},
            {{"units/enemies.csv", "20", "max_hp", "12345"}, "12345"},
            {{"units/enemies.csv", "20", "exp", "777"}, "777"},
            {{"units/enemies.csv", "20", "immune_statuses", "poison|slow"}, "poison|slow"},
            {{"units/characters.csv", "1", "physical_attack", "150"}, "150"},
            {{"units/start_equipment.csv", "1", "[name]", "ignored"}, "Shion"},
            {{"battle/tech_attacks.csv", "1", "power", "40"}, "40"},
            {{"battle/messages.csv", "1", "text", "BOOST"}, "BOOST"},
            {{"shops/shops.csv", "1", "items", "1 2 3"}, "1 2 3"},
            {{"units/enemies.csv", "20", "level", "120"}, ""},
            {{"units/enemies.csv", "999", "max_hp", "1"}, ""},
            {{"units/enemies.csv", "20", "power", "1"}, ""},
            {{"units/enemies.csv", "20", "skill_1", "250"}, ""},
            {{"units/enemies.csv", "190", "exp", "1"}, ""},
            {{"items/weapons.csv", "1", "name", std::string(120, 'x')}, ""},
            {{"items/items.csv", "3", "name", "Snow☃man"}, ""},
            {{"battle/formations.csv", "1", "enemy_1", "5"}, ""},
            {{"shops/shops.csv", "2", "weapons", "1 200"}, ""},
            {{"items/nothing.csv", "1", "name", "x"}, ""},
        };
    return {};
}

void test_game(const Game &g, const std::string &work, bool &ran) {
    if (!g.modding->table_export || !g.modding->table_import)
        return;
    if (!exists(std::string(g.folder) + "/" + g.packs[0])) {
        std::printf("%s: no packs in %s\n", g.id, g.folder);
        return;
    }
    ran = true;
    std::vector<std::string> paths;
    ZfsSystem *files = open_game(g, paths);
    const Tables tables = export_tables(g, files, paths);
    size_t rows = 0, all_cells = 0;
    std::vector<Edit> unedited;
    std::set<std::string> sources;
    for (const auto &t : tables) {
        sources.insert(t.second.source);
        rows += t.second.ids.size();
        for (const std::string &id : t.second.ids) {
            const auto &cells = t.second.rows.at(id);
            for (size_t k = 0; k < cells.size(); k++)
                unedited.push_back({t.first, id, t.second.columns[k], cells[k]});
        }
    }
    all_cells = unedited.size();
    std::printf("%s: %zu tables of %zu rows and %zu cells from %zu files\n", g.id, tables.size(), rows, all_cells,
                sources.size());
    ZTEST_CHECK(!tables.empty());
    /* every cell back unedited: no file, no refusal */
    const Imported same = import(g, files, unedited);
    ZTEST_CHECK_EQ(same.files.size(), 0u);
    ZTEST_CHECK_EQ(same.problems.size(), 0u);
    for (size_t k = 0; k < same.problems.size() && k < 5; k++)
        std::printf("  refused: %s\n", same.problems[k].second.c_str());
    /* each table file: one cell changed, then changed back over the changed file, gives the file
     * again byte for byte (the whole file is written again from its records) */
    int pack_number = 0;
    for (const std::string &source : sources) {
        const Table *table = nullptr;
        std::string file;
        for (const auto &t : tables)
            if (t.second.source == source && !table) {
                table = &t.second;
                file = t.first;
            }
        /* a column that holds a number, a name or a float that can take another value */
        std::string column, id = table->ids[0], before;
        for (size_t k = 0; k < table->columns.size() && column.empty(); k++) {
            const std::string &v = table->rows.at(id)[k];
            if (table->columns[k] == "name" || table->columns[k] == "text" ||
                (!v.empty() && v.find_first_not_of("0123456789.") == std::string::npos)) {
                column = table->columns[k];
                before = v;
            }
        }
        if (column.empty()) {
            std::printf("  %s: no column to change\n", file.c_str());
            ZTEST_CHECK(false);
            continue;
        }
        const std::string other = column == "name" || column == "text" ? before + "x" : before == "0" ? "1" : "0";
        const Imported changed = import(g, files, {{file, id, column, other}});
        ZTEST_CHECK_EQ(changed.problems.size(), 0u);
        /* A table of several files (the shops) names them all, separated by semicolons, and writes the one it
         * changes. */
        ZTEST_CHECK_EQ(changed.files.size(), 1u);
        ZfsSystem *view = zfs_create(1);
        for (const char *name : g.packs)
            zfs_mount_pack(view, (std::string(g.folder) + "/" + name).c_str(), 0, nullptr);
        zfs_set_disc(view, ZFS_DISC_ALL);
        mount_files(view, changed.files, work + "/changed" + std::to_string(pack_number++) + ".zpk",
                    ZFS_OVERRIDE_PRIORITY);
        const Imported back = import(g, view, {{file, id, column, before}});
        ZTEST_CHECK_EQ(back.problems.size(), 0u);
        bool identical = !changed.files.empty() && back.files.size() == changed.files.size();
        for (const auto &again : back.files)
            identical = identical && changed.files.count(again.first) && again.second == read_entry(files, again.first);
        ZTEST_CHECK(identical);
        std::printf("  %s: %s changed and back, %s\n", source.c_str(), (file + " " + id + " " + column).c_str(),
                    identical ? "the same bytes" : "OTHER BYTES");
        zfs_destroy(view);
    }
    /* the edits a mod makes: names and numbers read back, every other cell as before. The edits the
     * game must refuse are refused with their table, row and column */
    std::vector<Case> cases = cases_of(g.id);
    std::vector<Edit> edits;
    for (const Case &c : cases)
        edits.push_back(c.edit);
    const Imported result = import(g, files, edits);
    std::set<int> refused;
    for (const auto &p : result.problems) {
        refused.insert(p.first);
        std::printf("  refused: %s\n", p.second.c_str());
    }
    for (size_t k = 0; k < cases.size(); k++)
        ZTEST_CHECK(refused.count(static_cast<int>(k)) == (cases[k].expect.empty() ? 1u : 0u));
    ZfsSystem *view = zfs_create(1);
    for (const char *name : g.packs)
        zfs_mount_pack(view, (std::string(g.folder) + "/" + name).c_str(), 0, nullptr);
    zfs_set_disc(view, ZFS_DISC_ALL);
    mount_files(view, result.files, work + "/edited.zpk", ZFS_OVERRIDE_PRIORITY);
    const Tables edited = export_tables(g, view, paths);
    int expected_changes = 0;
    for (const Case &c : cases) {
        if (c.expect.empty())
            continue;
        const std::string *was = cell(tables, c.edit.file, c.edit.id, c.edit.column);
        const std::string *now = cell(edited, c.edit.file, c.edit.id, c.edit.column);
        ZTEST_CHECK(now && *now == c.expect);
        expected_changes += was && *was != c.expect;
    }
    ZTEST_CHECK_EQ(cells_changed(tables, edited), expected_changes);
    std::printf("%s: %zu edits, %d cells changed as asked, %zu refused, %zu files written\n", g.id, cases.size(),
                expected_changes, refused.size(), result.files.size());
    test_real_font_glyph_patch(files, work);
    test_effect_containers(g, files);
    zfs_destroy(view);
    zfs_destroy(files);
}

} // namespace

int main(int argc, char **argv) {
    const std::string work = std::string(argc > 1 ? argv[1] : ".");
    test_glyph_patch(work);
    /* The table hooks themselves, also before the game's modding names them. */
    ZGameModding modding = x3_game_modding;
    modding.table_export = x3::table_export;
    modding.table_import = x3::table_import;
    const Game games[] = {
        {"x3", ZOHAR_X3_DATA_DIR, {"main.zpk", "disc1.zpk", "disc2.zpk"}, &modding},
    };
    bool ran = false;
    for (const Game &g : games)
        test_game(g, work, ran);
    if (!ran && ztest_failures == 0) {
        std::printf("no game data: skipped\n");
        return 77;
    }
    ZTEST_END();
}
