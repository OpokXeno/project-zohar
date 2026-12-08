/* The rows of the launcher's Mods screen (app/mods_rows.h): the enabled mods in their order with one that is
 * gone, the conflicts, the others with the reason of those that cannot be used, and an empty folder. */
#include "mods_rows.h"
#include "ui_strings.h"

#include "ztest.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

void write_mod(const fs::path &folder, const char *id, const char *game, const char *more) {
    fs::create_directories(folder / id);
    std::ofstream(folder / id / "mod.toml", std::ios::binary)
        << "id = \"" << id << "\"\nname = \"Mod " << id << "\"\nversion = \"1.0\"\ngame = \"" << game << "\"\n" << more;
}

std::string label(const char *id) {
    return std::string("Game ") + id;
}

const ModsRow *find(const std::vector<ModsRow> &rows, const char *id) {
    for (const ModsRow &row : rows)
        if (row.kind == MODS_ROW_MOD && row.id == id)
            return &row;
    return nullptr;
}

} // namespace

int main(int argc, char **argv) {
    const fs::path root = fs::path(argc > 1 ? argv[1] : ".") / "mods_rows_work";
    std::error_code ec;
    fs::remove_all(root, ec);
    ui_strings_register();

    const fs::path folder = root / "x1";
    write_mod(folder, "a", "x1", "author = \"Someone\"\ndescription = \"About a.\"\n");
    write_mod(folder, "b", "x1", "");
    write_mod(folder, "c", "x1", "");
    write_mod(folder, "other", "x2", "");
    fs::create_directories(folder / "broken");
    std::ofstream(folder / "broken" / "mod.toml") << "name = \"x\"\n";
    ModsFound found;
    found.scan_folder(folder.string(), "x1");

    ModsConflictRow conflict;
    conflict.kind = ZMOD_CONFLICT_FILE;
    conflict.path = "files/x";
    conflict.winner = "Mod a";
    conflict.loser = "Mod b";
    const std::vector<ModsRow> rows = mods_rows_list(found, {"b", "gone", "a"}, {conflict}, label);
    /* Heading, b, gone, a, conflicts, heading, the three others, the row that adds one. */
    ZTEST_CHECK_EQ(rows.size(), 10);
    ZTEST_CHECK(rows[0].kind == MODS_ROW_HEAD && rows[4].kind == MODS_ROW_CONFLICTS && rows[5].kind == MODS_ROW_HEAD);
    ZTEST_CHECK(rows[9].kind == MODS_ROW_ADD);
    ZTEST_CHECK_STR(rows[1].id.c_str(), "b");
    ZTEST_CHECK_STR(rows[3].id.c_str(), "a");
    ZTEST_CHECK(rows[1].order == 0 && rows[2].order == 1 && rows[3].order == 2 && rows[3].on);
    ZTEST_CHECK_STR(rows[1].meta.c_str(), "1.0");
    ZTEST_CHECK_STR(rows[3].meta.c_str(), "1.0 \xC2\xB7 Someone");
    ZTEST_CHECK(rows[3].about.size() == 1 && rows[3].about[0] == "About a.");
    /* One that is gone can be switched off, and has nothing to remove. */
    ZTEST_CHECK(rows[2].id == "gone" && rows[2].on && rows[2].path.empty() && !rows[2].problem.empty());
    ZTEST_CHECK(rows[4].about.size() == 1 && rows[4].about[0].find("files/x") != std::string::npos);

    const ModsRow *c = find(rows, "c"), *other = find(rows, "other");
    ZTEST_CHECK(c && !c->on && c->order == -1 && c->problem.empty() && !c->path.empty());
    ZTEST_CHECK(other && other->problem.find("Game x2") != std::string::npos);
    int broken = 0;
    for (const ModsRow &row : rows)
        broken += row.kind == MODS_ROW_MOD && row.name == "x" && !row.problem.empty();
    for (const ModsRow &row : rows)
        broken += row.kind == MODS_ROW_MOD && row.name == "broken" && !row.problem.empty();
    ZTEST_CHECK_EQ(broken, 1);
    ZTEST_CHECK(!mods_row_chosen(rows[0]) && mods_row_chosen(rows[1]) && mods_row_chosen(rows[4]) && mods_row_chosen(rows[9]));

    /* An empty folder: two headings, each with its line, and the row that adds a mod. */
    fs::create_directories(root / "empty");
    ModsFound none;
    none.scan_folder((root / "empty").string(), "x1");
    const std::vector<ModsRow> empty = mods_rows_list(none, {}, {}, label);
    ZTEST_CHECK_EQ(empty.size(), 5);
    ZTEST_CHECK(empty[1].kind == MODS_ROW_TEXT && empty[3].kind == MODS_ROW_TEXT && empty[4].kind == MODS_ROW_ADD);
    ZTEST_END();
}
