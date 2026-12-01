/* Episode I's data tables (zgame.h, ZGameModding.table_export and table_import;
 * docs/x1/data-tables.md) on the user's main pack:
 *
 * - every table is exported, and every cell imported back unedited changes no file and is refused
 *   nowhere;
 * - each record file is built again from zero bytes (the battle data keeps its header) by importing
 *   every cell of its tables: the files whose every byte is a field come back byte for byte, and a
 *   new export of every rebuilt file gives every cell of the game again;
 * - edited cells (a price, an enemy's HP, a save point's name, a segment item's name) read back from
 *   a new export, with every other cell as before;
 * - cells the game must refuse are refused with the reason: a value of no number, outside its range,
 *   a row or a column the table does not have, a text longer than its field, a character the font
 *   cannot draw.
 *
 * Exit code 77 when the user's data is not there. */
#include "x1_table_forms.h"

#include "engine/zgc_data_table.h"
#include "zohar/zmod.h"

#include "ztest.h"
#include "zohar/zfs.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

struct Table {
    std::string source;
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

using Tables = std::map<std::string, Table>;

/* (stat of the Microsoft runtime fails for a file over 2 GB, which every main pack is.) */
bool exists(const std::string &path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

Tables export_tables(ZfsSystem *files) {
    Tables tables;
    char error[512] = "";
    const int n = x1::table_export(
        files,
        [](void *user, const ZGameTable *t) {
            Table &table = (*static_cast<Tables *>(user))[t->name];
            table.source = t->source;
            table.columns.assign(t->columns, t->columns + t->column_count);
            for (int r = 0; r < t->row_count; r++)
                table.rows.emplace_back(t->cells + r * t->column_count, t->cells + (r + 1) * t->column_count);
        },
        &tables, error, sizeof(error));
    ZTEST_CHECK(n > 0);
    return tables;
}

struct Imported {
    std::map<std::string, std::vector<uint8_t>> files;
    std::vector<std::pair<int, std::string>> problems;
};

struct Cell {
    std::string table, id, column, value;
};

Imported import_cells(ZfsSystem *files, const std::vector<Cell> &cells) {
    std::vector<ZGameTableCell> list;
    for (const Cell &c : cells)
        list.push_back({c.table.c_str(), c.id.c_str(), c.column.c_str(), c.value.c_str()});
    Imported out;
    char error[512] = "";
    const int r = x1::table_import(
        files, list.data(), static_cast<int>(list.size()),
        [](void *user, const char *key, const void *data, size_t size) {
            const uint8_t *p = static_cast<const uint8_t *>(data);
            static_cast<Imported *>(user)->files[key].assign(p, p + size);
        },
        [](void *user, int cell, const char *text) { static_cast<Imported *>(user)->problems.push_back({cell, text}); },
        &out, error, sizeof(error));
    ZTEST_CHECK_EQ(r, Z_OK);
    return out;
}

std::vector<Cell> all_cells(const Tables &tables, const std::string &source) {
    std::vector<Cell> cells;
    for (const auto &t : tables)
        if (source.empty() || t.second.source.substr(0, t.second.source.find(';')) == source)
            for (const auto &row : t.second.rows)
                for (size_t c = 1; c < row.size(); c++)
                    cells.push_back({t.first, row[0], t.second.columns[c], row[c]});
    return cells;
}

std::vector<uint8_t> read_file(ZfsSystem *files, const char *path) {
    std::vector<uint8_t> data;
    ZfsFile *f = zfs_open(files, path);
    if (!f)
        return data;
    data.resize(static_cast<size_t>(zfs_size(f)));
    zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size()));
    zfs_close(f);
    return data;
}

bool write_file(const std::string &path, const std::vector<uint8_t> &data) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    std::fclose(f);
    return ok;
}

/* The files mounted over the game's, under their game paths. */
void mount_files(ZfsSystem *files, const std::map<std::string, std::vector<uint8_t>> &bytes, int priority,
                 const char *tag) {
    std::vector<std::string> keys, paths;
    int n = 0;
    for (const auto &f : bytes) {
        const std::string path = std::string(ZOHAR_TEST_OUTPUT_DIR) + "/x1_tables_" + tag + std::to_string(n++);
        ZTEST_CHECK(write_file(path, f.second));
        keys.push_back(f.first);
        paths.push_back(path);
    }
    std::vector<const char *> k, p;
    for (size_t i = 0; i < keys.size(); i++) {
        k.push_back(keys[i].c_str());
        p.push_back(paths[i].c_str());
    }
    ZTEST_CHECK_EQ(zfs_mount_files(files, k.data(), p.data(), k.size(), priority), Z_OK);
}

const std::string *cell_of(const Tables &tables, const std::string &table, const std::string &id,
                           const std::string &column) {
    auto t = tables.find(table);
    if (t == tables.end())
        return nullptr;
    size_t col = 0;
    while (col < t->second.columns.size() && t->second.columns[col] != column)
        col++;
    for (const auto &row : t->second.rows)
        if (row[0] == id && col < row.size())
            return &row[col];
    return nullptr;
}

/* The cells two exports differ in. */
int differing_cells(const Tables &a, const Tables &b) {
    int n = 0;
    for (const auto &t : a) {
        auto other = b.find(t.first);
        if (other == b.end() || other->second.rows.size() != t.second.rows.size()) {
            n += 1000000;
            continue;
        }
        /* By values: the names beside references and in the information columns follow the names. */
        for (size_t r = 0; r < t.second.rows.size(); r++)
            for (size_t c = 0; c < t.second.rows[r].size(); c++)
                n += !zmod_table_column_is_info(t.second.columns[c].c_str()) &&
                     zgc::reference_value(t.second.rows[r][c]) != zgc::reference_value(other->second.rows[r][c]);
    }
    return n;
}

} // namespace

int main() {
    const std::string pack = std::string(ZOHAR_X1_DATA_DIR) + "/main.zpk";
    if (!exists(pack)) {
        std::printf("skipped: no main pack in %s\n", ZOHAR_X1_DATA_DIR);
        return 77;
    }
    std::error_code made;
    std::filesystem::create_directories(ZOHAR_TEST_OUTPUT_DIR, made);
    ZfsSystem *files = zfs_create(1);
    ZTEST_CHECK_EQ(zfs_mount_pack(files, pack.c_str(), 0, nullptr), Z_OK);
    zfs_set_disc(files, ZFS_DISC_ALL);

    /* ---- Every table, and every cell back unedited ---- */
    const Tables tables = export_tables(files);
    size_t rows = 0, cells = 0;
    std::map<std::string, int> sources; /* the first path of each table's */
    for (const auto &t : tables) {
        rows += t.second.rows.size();
        cells += t.second.rows.size() * (t.second.columns.size() - 1);
        sources[t.second.source.substr(0, t.second.source.find(';'))]++;
        ZTEST_CHECK(!t.second.rows.empty());
        ZTEST_CHECK_STR(t.second.columns[0].c_str(), "id");
    }
    std::printf("%zu tables of %zu files, %zu rows, %zu cells\n", tables.size(), sources.size(), rows, cells);
    ZTEST_CHECK_EQ(tables.size(), 36u);
    ZTEST_CHECK_EQ(sources.size(), 17u);
    {
        const Imported same = import_cells(files, all_cells(tables, ""));
        ZTEST_CHECK(same.files.empty());
        ZTEST_CHECK(same.problems.empty());
        for (const auto &p : same.problems)
            std::printf("refused: %s\n", p.second.c_str());
    }

    /* ---- Every record file again from zero bytes ---- */
    for (const auto &source : sources) {
        /* Files whose rows are texts, or records found by their texts: a file of zeros has none. */
        if (source.first == "data\\endou\\mapex.bin" || source.first == "data\\karakama\\evtitem.dat" ||
            source.first.rfind("data\\umn\\", 0) == 0)
            continue;
        const std::vector<uint8_t> original = read_file(files, source.first.c_str());
        std::vector<uint8_t> zero(original.size(), 0);
        if (source.first == "data\\yamamoto\\batdat.bin")
            std::memcpy(zero.data(), original.data(), 0x50); /* the header says where the sections are */
        ZfsSystem *blank = zfs_create(1);
        ZTEST_CHECK_EQ(zfs_mount_pack(blank, pack.c_str(), 0, nullptr), Z_OK);
        mount_files(blank, {{source.first, zero}}, 10, "zero");
        const Imported rebuilt = import_cells(blank, all_cells(tables, source.first));
        ZTEST_CHECK(rebuilt.problems.empty());
        for (size_t p = 0; p < rebuilt.problems.size() && p < 5; p++)
            std::printf("refused: %s\n", rebuilt.problems[p].second.c_str());
        auto it = rebuilt.files.find(source.first);
        ZTEST_CHECK(it != rebuilt.files.end());
        if (it == rebuilt.files.end()) {
            zfs_destroy(blank);
            continue;
        }
        size_t differ = 0;
        for (size_t i = 0; i < original.size(); i++)
            differ += it->second[i] != original[i];
        std::printf("%s rebuilt from zeros: %zu of %zu bytes differ\n", source.first.c_str(), differ, original.size());
        /* The bytes no field holds: the two parameter rows of no character in paraup.bin. */
        if (source.first != "data\\endou\\para\\paraup.bin")
            ZTEST_CHECK_EQ(differ, 0u);
        else
            ZTEST_CHECK_EQ(differ, 16u);
        ZfsSystem *again = zfs_create(1);
        ZTEST_CHECK_EQ(zfs_mount_pack(again, pack.c_str(), 0, nullptr), Z_OK);
        mount_files(again, {{source.first, it->second}}, 10, "again");
        const Tables back = export_tables(again);
        ZTEST_CHECK_EQ(differing_cells(tables, back), 0);
        zfs_destroy(again);
        zfs_destroy(blank);
    }

    /* ---- Edits read back ---- */
    {
        const std::vector<Cell> edits = {
            {"battle/items.csv", "1", "price", "777"},
            {"battle/units.csv", "34", "max_hp", "4321"},
            {"battle/weapons.csv", "2", "attack", "-3"},
            {"battle/enemy-rewards.csv", "34", "rare_drop_kind", "accessory"},
            {"battle/techniques.csv", "1", "flags", "no_counter|0x0001"},
            {"menus/save-places.csv", "1", "place", "Lab Ü"},
            {"menus/segment-texts.csv", "item:2", "text", "A much longer robot part name, Ä"},
            {"terminal/pages.csv", "0000", "text", "Subject: {0d 02}A page written again\nwith a second line"},
            {"terminal/mails.csv", "0", "subject", "Subject: {0d 02}Another subject, longer than the game's own"},
            {"terminal/mails.csv", "1", "cost", "50"},
            {"terminal/keywords.csv", "9000", "title", "{0d 02}A keyword{0d 00}"},
            {"terminal/plugins.csv", "0", "name", "Mail Plug-in II"},
            {"terminal/mail-tree.csv", "0", "next_1", "5"},
            {"field/item-boxes.csv", "3", "money", "5000"},
            {"field/event-items.csv", "10", "name", "Renamed key item"},
            {"terminal/guide.csv", "05:02", "text", "{0d 02}Another line,\nand a second.{0d 00}{1f}"},
        };
        const Imported edited = import_cells(files, edits);
        ZTEST_CHECK(edited.problems.empty());
        for (const auto &p : edited.problems)
            std::printf("refused: %s\n", p.second.c_str());
        /* batdat.bin, savemap.bin, mapex.bin, itembox.dat, evtitem.dat, a page, header.lst,
         * dbheader.lst, umntxt.bin, histree.bin, event05.txt */
        ZTEST_CHECK_EQ(edited.files.size(), 11u);
        for (const auto &f : edited.files)
            std::printf("rewritten: %s, %zu bytes\n", f.first.c_str(), f.second.size());
        ZfsSystem *modded = zfs_create(1);
        ZTEST_CHECK_EQ(zfs_mount_pack(modded, pack.c_str(), 0, nullptr), Z_OK);
        mount_files(modded, edited.files, 10, "edit");
        const Tables back = export_tables(modded);
        for (const Cell &e : edits) {
            const std::string *v = cell_of(back, e.table, e.id, e.column);
            ZTEST_CHECK(v != nullptr);
            if (v)
                ZTEST_CHECK_STR(zgc::reference_value(*v).c_str(), e.value.c_str());
        }
        ZTEST_CHECK_EQ(differing_cells(tables, back), static_cast<int>(edits.size()));
        ZTEST_CHECK_EQ(edited.files.at("data\\yamamoto\\batdat.bin").size(),
                       read_file(files, "data\\yamamoto\\batdat.bin").size());
        zfs_destroy(modded);
    }

    /* ---- A page whose text grows past its pictures: they move behind it, and the table with them ---- */
    {
        const std::vector<uint8_t> page = read_file(files, "data\\umn\\0000.uml");
        const uint32_t old_offset = page[32] | page[33] << 8 | page[34] << 16 | static_cast<uint32_t>(page[35]) << 24;
        const Imported grown = import_cells(files, {{"terminal/pages.csv", "0000", "text", std::string(4000, 'x')}});
        ZTEST_CHECK(grown.problems.empty());
        const std::vector<uint8_t> &bytes = grown.files.at("data\\umn\\0000.uml");
        const uint32_t offset = bytes[32] | bytes[33] << 8 | bytes[34] << 16 | static_cast<uint32_t>(bytes[35]) << 24;
        ZTEST_CHECK(offset >= 0x60 + 4001 && offset % 16 == 0);
        ZTEST_CHECK_EQ(bytes.size() - offset, page.size() - old_offset);
        ZTEST_CHECK(std::memcmp(bytes.data() + offset, page.data() + old_offset, page.size() - old_offset) == 0);
    }

    /* ---- Cells the game refuses ---- */
    {
        const std::vector<Cell> wrong = {
            {"battle/items.csv", "1", "price", "cheap"},
            {"battle/units.csv", "1", "level", "100"},
            {"battle/units.csv", "999", "max_hp", "1"},
            {"battle/units.csv", "1", "luck", "1"},
            {"battle/weapons.csv", "1", "ammo", "179"},
            {"battle/enemy-rewards.csv", "34", "normal_drop_kind", "gem"},
            {"battle/items.csv", "1", "flags", "shiny"},
            {"menus/save-places.csv", "1", "area", "A name far longer than the thirty-two bytes"},
            {"menus/segment-texts.csv", "item:1", "text", "☃"},
            {"battle/nothing.csv", "1", "x", "1"},
            {"terminal/plugins.csv", "1", "name", "A plug-in name far longer than thirty-one bytes"},
            {"field/item-boxes.csv", "0", "kind", "gem"},
            {"field/event-items.csv", "1", "description", std::string(140, 'x')},
            {"terminal/guide.csv", "05:99", "text", "x"},
            {"terminal/guide.csv", "05:01", "speaker", "KOSMOS"},
            {"terminal/pages.csv", "9999", "text", "x"},
            {"terminal/mail-tree.csv", "0", "next_1", "256"},
        };
        const Imported refused = import_cells(files, wrong);
        ZTEST_CHECK(refused.files.empty());
        ZTEST_CHECK_EQ(refused.problems.size(), wrong.size());
        for (const auto &p : refused.problems)
            std::printf("refused as expected: %s, %s, %s: %s\n", wrong[static_cast<size_t>(p.first)].table.c_str(),
                        wrong[static_cast<size_t>(p.first)].id.c_str(),
                        wrong[static_cast<size_t>(p.first)].column.c_str(), p.second.c_str());
    }
    zfs_destroy(files);
    ZTEST_END();
}
