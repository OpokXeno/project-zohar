/* Episode II's data tables (zgame.h, ZGameModding.table_export and table_import;
 * docs/x2/tables.md).
 *
 * Without game data: fields of the shared layouts (engine/zgc_data_table.h) that share their bytes
 * by masks.
 *
 * On the user's packs: every table is exported and every cell imported
 * back unedited changes no file and is refused nowhere; a cell of each table file is changed and
 * changed back over the changed file, which gives the game's file again byte for byte; edits of
 * names and numbers read back from a new export with every other cell as before; and cells the game
 * must refuse (a row or a column it does not have, a value out of range, an id that names no record,
 * a character its font cannot draw) are refused with their table, row and column.
 *
 * Exit code 77 when the user's data is not there (the part without data runs first). */
#include "engine/zgc_data_table.h"
#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zmod.h"

#include <cstdio>
#include <filesystem>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>
#include <vector>

extern "C" const ZGameModding x2_game_modding;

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

/* A field of the shared layouts that shares its bytes with another by a mask, as the amount and
 * the stats of a skill share a halfword. */
void test_masks() {
    uint8_t record[2] = {0x0A, 0x80};
    zgc::DataField amount = {};
    amount.name = "amount";
    amount.type = zgc::FieldType::U16;
    amount.mask = 0x7F;
    static const zgc::FieldBit kStats[] = {{0x8000, "physical_attack"}, {0x4000, "physical_defence"}};
    zgc::DataField stats = amount;
    stats.name = "stats";
    stats.mask = 0xFF80;
    stats.bits = kStats;
    stats.bit_count = 2;
    ZTEST_CHECK_STR(zgc::format_field(amount, record, nullptr).c_str(), "10");
    ZTEST_CHECK_STR(zgc::format_field(stats, record, nullptr).c_str(), "physical_attack");
    std::string why;
    ZTEST_CHECK(zgc::parse_field(amount, "100", record, nullptr, why));
    ZTEST_CHECK_STR(zgc::format_field(stats, record, nullptr).c_str(), "physical_attack");
    ZTEST_CHECK(!zgc::parse_field(amount, "128", record, nullptr, why));
    ZTEST_CHECK(zgc::parse_field(stats, "physical_defence|0x0100", record, nullptr, why));
    ZTEST_CHECK_EQ(record[0], 100);
    ZTEST_CHECK_EQ(record[1], 0x41);
    ZTEST_CHECK(!zgc::parse_field(stats, "0x0001", record, nullptr, why));
}

/* The changes a game's data must show: per game, edits and the cells they give, and edits refused. */
struct Case {
    Edit edit;
    std::string expect; /* the cell a new export gives; empty for an edit the game refuses */
};

std::vector<Case> cases_of(const std::string &game) {
    if (game == "x2")
        return {
            {{"items/items.csv", "1", "name", "Med Kit Small"}, "Med Kit Small"},
            {{"items/items.csv", "1", "description", "Recover a quarter of MAX HP."}, "Recover a quarter of MAX HP."},
            {{"battle/enemies.csv", "16", "max_hp", "12345"}, "12345"},
            {{"battle/enemies.csv", "16", "name", "Café Apaec"}, "Café Apaec"},
            {{"battle/enemies.csv", "16", "exp", "777"}, "777"},
            {{"battle/characters.csv", "2", "physical_attack", "150"}, "150"},
            {{"battle/techniques.csv", "1", "attributes", "fire|slash"}, "fire|slash"},
            {{"battle/skills.csv", "1", "amount", "20"}, "20"},
            {{"field/treasure_boxes.csv", "0", "count", "5"}, "5"},
            {{"field/treasure_boxes.csv", "1", "item_id", "2 (any name)"}, "2 (Med Kit M)"},
            {{"battle/think_rows.csv", "1", "[name]", "ignored"}, "chaos"},
            {{"quests/k2-debt.csv", "accessory:1", "debt_value", "5000"}, "5000"},
            {{"quests/k2-debt.csv", "item:41", "debt_value", "1"}, ""},
            {{"quests/k2-debt.csv", "item:3", "debt_value", "-5"}, ""},
            {{"field/enemy_behaviour/enemy001.csv", "0", "move_speed", "2.5"}, "2.5"},
            {{"battle/enemies.csv", "16", "level", "120"}, ""},
            {{"battle/enemies.csv", "999", "max_hp", "1"}, ""},
            {{"battle/enemies.csv", "17", "power", "1"}, ""},
            {{"items/items.csv", "2", "technique", "9999"}, ""},
            {{"items/items.csv", "3", "name", "Snow☃man"}, ""},
            {{"battle/enemies.csv", "18", "rare_drop_id", "200"}, ""},
            {{"battle/characters.csv", "3", "skill_1", "300"}, ""},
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
        const std::string other = column == "name" || column == "text" ? before + "x" : before == "1" ? "2" : "1";
        const Imported changed = import(g, files, {{file, id, column, other}});
        ZTEST_CHECK_EQ(changed.problems.size(), 0u);
        ZTEST_CHECK_EQ(changed.files.count(source), 1u);
        ZfsSystem *view = zfs_create(1);
        for (const char *name : g.packs)
            zfs_mount_pack(view, (std::string(g.folder) + "/" + name).c_str(), 0, nullptr);
        zfs_set_disc(view, ZFS_DISC_ALL);
        mount_files(view, changed.files, work + "/changed" + std::to_string(pack_number++) + ".zpk",
                    ZFS_OVERRIDE_PRIORITY);
        const Imported back = import(g, view, {{file, id, column, before}});
        ZTEST_CHECK_EQ(back.problems.size(), 0u);
        auto again = back.files.find(source);
        const bool identical = again != back.files.end() && again->second == read_entry(files, source);
        ZTEST_CHECK(identical);
        std::printf("  %s: %s changed and back, %s\n", source.c_str(), (file + " " + id + " " + column).c_str(),
                    identical ? "the same bytes" : "OTHER BYTES");
        zfs_destroy(view);
    }
    /* the edits a mod makes: names and numbers read back, every other cell as before; the edits the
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
    zfs_destroy(view);
    zfs_destroy(files);
}

} // namespace

int main(int argc, char **argv) {
    test_masks();
    const std::string work = std::string(argc > 1 ? argv[1] : ".");
    const Game games[] = {
        {"x2", ZOHAR_X2_DATA_DIR, {"main.zpk", "disc1.zpk", "disc2.zpk"}, &x2_game_modding},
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