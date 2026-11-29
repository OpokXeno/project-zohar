/* The model of the launcher's Mods page (app/mods.h): the list of enabled ids and its edits, the mods
 * a folder holds with the ones that name another game or have a bad manifest, and the conflicts of
 * an enabled set with the names of the mods. */
#include "mods.h"

#include "ztest.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

void write_file(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string manifest(const char *id, const char *game) {
    return std::string("id = \"") + id + "\"\nname = \"Mod " + id + "\"\nversion = \"1.0\"\ngame = \"" + game +
           "\"\nauthor = \"Someone\"\ndescription = \"A test mod.\"\n";
}

bool is_box(const char *path) {
    return std::strcmp(path, "data\\box.bin") == 0;
}

} // namespace

int main(int argc, char **argv) {
    const fs::path root = fs::path(argc > 1 ? argv[1] : ".") / "mods_manager_work";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    /* ---- The list of ids ---- */
    {
        std::vector<std::string> ids = mods_split_ids(" a , b,,a,c ,");
        ZTEST_CHECK(ids.size() == 3 && ids[0] == "a" && ids[1] == "b" && ids[2] == "c");
        ZTEST_CHECK(mods_split_ids("").empty());
        ZTEST_CHECK(mods_join_ids(ids) == "a,b,c");
        ZTEST_CHECK(mods_join_ids({}).empty());
        ZTEST_CHECK(mods_set_enabled(ids, "d", true));
        ZTEST_CHECK(mods_join_ids(ids) == "a,b,c,d"); /* enabled goes last: the highest */
        ZTEST_CHECK(!mods_set_enabled(ids, "d", true));
        ZTEST_CHECK(mods_set_enabled(ids, "b", false));
        ZTEST_CHECK(!mods_set_enabled(ids, "b", false));
        ZTEST_CHECK(mods_join_ids(ids) == "a,c,d");
        ZTEST_CHECK(mods_move(ids, 2, -1) && mods_join_ids(ids) == "a,d,c");
        ZTEST_CHECK(mods_move(ids, 0, 1) && mods_join_ids(ids) == "d,a,c");
        ZTEST_CHECK(!mods_move(ids, 0, -1) && !mods_move(ids, 2, 1) && !mods_move(ids, 3, -1) && !mods_move(ids, 1, 0));
        ZTEST_CHECK(mods_join_ids(ids) == "d,a,c");
    }

    /* ---- A folder of mods ---- */
    const fs::path folder = root / "mods" / "x1";
    write_file(folder / "low" / "mod.toml", manifest("low", "x1"));
    write_file(folder / "low" / "files" / "data" / "box.bin#1", "aaaa");
    write_file(folder / "low" / "files" / "data" / "plain.txt", "low");
    write_file(folder / "high" / "mod.toml", manifest("high", "x1"));
    write_file(folder / "high" / "files" / "data" / "box.bin#1", "bbbb");
    write_file(folder / "high" / "files" / "data" / "plain.txt", "high");
    write_file(folder / "high" / "textures" / "data" / "chara" / "k.xtx" / "02.png", "p");
    write_file(folder / "third" / "mod.toml", manifest("third", "x1"));
    write_file(folder / "third" / "textures" / "data" / "chara" / "k.xtx" / "02.png", "q");
    write_file(folder / "third" / "files" / "data" / "box.bin", "whole");
    write_file(folder / "other" / "mod.toml", manifest("other", "x2"));
    write_file(folder / "broken" / "mod.toml", "id = \"broken\"\n");
    write_file(folder / "nomanifest" / "data" / "x", "x");

    ModsFound found;
    found.scan_folder(folder.string(), "x1");
    ZTEST_CHECK_EQ(zmod_list_count(found.list), 6);
    ZTEST_CHECK_EQ(found.other_game.size(), 6);
    int sound = 0, other = 0;
    for (int i = 0; i < zmod_list_count(found.list); i++) {
        sound += zmod_list_at(found.list, i)->valid;
        other += found.other_game[static_cast<size_t>(i)];
        if (found.other_game[static_cast<size_t>(i)])
            ZTEST_CHECK_STR(zmod_list_at(found.list, i)->manifest.id, "other");
    }
    ZTEST_CHECK_EQ(sound, 3);
    ZTEST_CHECK_EQ(other, 1); /* the broken and the manifest-less ones are no mods of another game */
    ZTEST_CHECK(found.find("high") && found.find("high")->valid);
    ZTEST_CHECK(found.find("other") && !found.find("other")->valid);
    ZTEST_CHECK(!found.find("none"));

    /* ---- Conflicts of the enabled set, by names ---- */
    ZGameModding modding = {};
    modding.version = 1;
    modding.is_container = is_box;
    ZGameModule game = {};
    game.id = "t1";
    game.modding = &modding;
    {
        const std::vector<ModsConflictRow> none = mods_conflict_rows(&game, "", found, mods_split_ids("low"));
        ZTEST_CHECK(none.empty());
        const std::vector<ModsConflictRow> rows =
            mods_conflict_rows(&game, "", found, mods_split_ids("low,high,missing,other"));
        int files = 0, members = 0;
        for (const ModsConflictRow &c : rows) {
            files += c.kind == ZMOD_CONFLICT_FILE;
            members += c.kind == ZMOD_CONFLICT_MEMBER;
            ZTEST_CHECK_STR(c.winner.c_str(), "Mod high");
            ZTEST_CHECK_STR(c.loser.c_str(), "Mod low");
        }
        ZTEST_CHECK_EQ(rows.size(), 2); /* plain.txt, and member 1 of box.bin */
        ZTEST_CHECK_EQ(files, 1);
        ZTEST_CHECK_EQ(members, 1);
        /* The order decides the winner, and a picture two mods replace is a conflict too. */
        const std::vector<ModsConflictRow> reversed =
            mods_conflict_rows(&game, "", found, mods_split_ids("high,low,third"));
        int images = 0, wholes = 0;
        for (const ModsConflictRow &c : reversed) {
            images += c.kind == ZMOD_CONFLICT_IMAGE;
            wholes += c.kind == ZMOD_CONFLICT_FILE_AND_MEMBER;
            if (c.kind == ZMOD_CONFLICT_FILE)
                ZTEST_CHECK_STR(c.winner.c_str(), "Mod low");
            if (c.kind == ZMOD_CONFLICT_IMAGE) {
                ZTEST_CHECK_STR(c.winner.c_str(), "Mod third");
                /* The launcher's line names the picture as a mod folder holds it. */
                ZTEST_CHECK_STR(c.path.c_str(), "textures/data/chara/k.xtx/02.png");
            }
        }
        ZTEST_CHECK_EQ(images, 1);
        ZTEST_CHECK_EQ(wholes, 2);
    }
    ZTEST_END();
}
