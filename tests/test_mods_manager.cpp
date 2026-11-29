/* The model of the launcher's Mods page (app/mods.h): the list of enabled ids and its edits, the mods
 * a folder holds with the ones that name another game or have a bad manifest, and the conflicts of
 * an enabled set with the names of the mods. */
#include "mods.h"

#include "ztest.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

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

    /* ---- Adding a mod: the checks ---- */
    {
        ZTEST_CHECK(mods_compare_versions("1.0", "1.0") == 0);
        ZTEST_CHECK(mods_compare_versions("1.2", "1.10") < 0);
        ZTEST_CHECK(mods_compare_versions("2.0", "1.10") > 0);
        ZTEST_CHECK(mods_compare_versions("1.0", "1.0.1") < 0);
        ZTEST_CHECK(mods_compare_versions("1.01", "1.1") == 0);
        ZTEST_CHECK(mods_compare_versions("beta", "alpha") > 0);

        const fs::path sources = root / "sources";
        const std::string mods = (root / "added" / "x1").string() + "/";
        fs::create_directories(mods);
        ModsFound installed;
        installed.scan_folder(mods, "x1");

        /* A folder with another name than its id, with a file of some size. */
        const fs::path weird = sources / "My Weird Folder (1)";
        write_file(weird / "mod.toml", manifest("newmod", "x1"));
        write_file(weird / "files" / "data" / "plain.txt", "new");
        write_file(weird / "textures" / "data" / "chara" / "k.xtx" / "02.png", "png");
        write_file(weird / "files" / "data" / "big.bin", std::string(3u << 20, 'z'));

        ZTEST_CHECK_EQ(mods_add_check(mods, "x1", installed, (sources / "nothing").string()).status, MODS_ADD_NOT_FOUND);
        ZTEST_CHECK_EQ(mods_add_check(mods, "x1", installed, "").status, MODS_ADD_NOT_FOUND);
        write_file(sources / "no manifest" / "data" / "x", "x");
        ModsAddPlan plan = mods_add_check(mods, "x1", installed, (sources / "no manifest").string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_NOT_A_MOD);
        ZTEST_CHECK_STR(plan.detail.c_str(), "the folder has no mod.toml");
        write_file(sources / "broken" / "mod.toml", "id = \"Bad Id\"\n");
        ZTEST_CHECK_EQ(mods_add_check(mods, "x1", installed, (sources / "broken").string()).status, MODS_ADD_NOT_A_MOD);
        write_file(sources / "text.txt", "not a pack");
        plan = mods_add_check(mods, "x1", installed, (sources / "text.txt").string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_NOT_A_MOD);
        ZTEST_CHECK(!plan.detail.empty());
        write_file(sources / "other game" / "mod.toml", manifest("foreign", "x2"));
        plan = mods_add_check(mods, "x1", installed, (sources / "other game").string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_OTHER_GAME);
        ZTEST_CHECK_STR(plan.manifest.game, "x2");
        /* The source folder given with a trailing separator. */
        plan = mods_add_check(mods, "x1", installed, weird.string() + "/");
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_OK);
        ZTEST_CHECK(!plan.pack);
        ZTEST_CHECK(fs::path(plan.target) == fs::path(mods) / "newmod");
        ZTEST_CHECK_STR(plan.manifest.id, "newmod");
        /* The mods folder inside the source: refused. */
        write_file(root / "holder" / "mod.toml", manifest("holder", "x1"));
        ModsFound inner;
        inner.scan_folder((root / "holder" / "mods").string(), "x1");
        ZTEST_CHECK_EQ(mods_add_check((root / "holder" / "mods").string() + "/", "x1", inner, (root / "holder").string()).status,
                       MODS_ADD_INSIDE);

        /* ---- Copying a folder ---- */
        ModsCopyState state;
        std::string error;
        ZTEST_CHECK_EQ(mods_add_copy(plan, mods, state, error), MODS_COPY_OK);
        ZTEST_CHECK_STR(error.c_str(), "");
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "mod.toml"));
        ZTEST_CHECK_EQ(fs::file_size(fs::path(mods) / "newmod" / "files" / "data" / "big.bin"), 3u << 20);
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "textures" / "data" / "chara" / "k.xtx" / "02.png"));
        ZTEST_CHECK_EQ(state.done.load(), state.total.load());
        ZTEST_CHECK(state.total.load() > (3u << 20));
        /* Nothing is left beside the folder, and the source is still there. */
        size_t beside = 0;
        for (const fs::directory_entry &e : fs::directory_iterator(root / "added"))
            beside += e.path().filename() != "x1";
        ZTEST_CHECK_EQ(beside, 0);
        ZTEST_CHECK(fs::exists(weird / "mod.toml"));
        installed.scan_folder(mods, "x1");
        ZTEST_CHECK(installed.find("newmod") && installed.find("newmod")->valid);

        /* Added again: the question of replacing, then the replacement (a file that the new one
         * no longer has is gone, a new one is there). */
        plan = mods_add_check(mods, "x1", installed, weird.string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_REPLACE);
        ZTEST_CHECK_STR(plan.installed.manifest.version, "1.0");
        ZTEST_CHECK(fs::path(plan.installed.path) == fs::path(mods) / "newmod");
        ZTEST_CHECK_EQ(mods_add_check(mods, "x1", installed, (fs::path(mods) / "newmod").string()).status, MODS_ADD_ALREADY_HERE);
        const fs::path newer = sources / "newer";
        {
            std::string text = manifest("newmod", "x1");
            text.replace(text.find("1.0"), 3, "1.1");
            write_file(newer / "mod.toml", text);
        }
        write_file(newer / "files" / "data" / "other.txt", "other");
        plan = mods_add_check(mods, "x1", installed, newer.string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_REPLACE);
        ZTEST_CHECK(mods_compare_versions(plan.manifest.version, plan.installed.manifest.version) > 0);
        ZTEST_CHECK_EQ(mods_add_copy(plan, mods, state, error), MODS_COPY_OK);
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "files" / "data" / "other.txt"));
        ZTEST_CHECK(!fs::exists(fs::path(mods) / "newmod" / "files" / "data" / "big.bin"));
        beside = 0;
        for (const fs::directory_entry &e : fs::directory_iterator(root / "added"))
            beside += e.path().filename() != "x1";
        ZTEST_CHECK_EQ(beside, 0);

        /* A cancelled copy leaves nothing: neither the temporary place nor a changed target. */
        plan = mods_add_check(mods, "x1", installed, weird.string());
        ZTEST_CHECK_EQ(plan.status, MODS_ADD_REPLACE);
        ModsCopyState cancelled;
        cancelled.cancel = true;
        ZTEST_CHECK_EQ(mods_add_copy(plan, mods, cancelled, error), MODS_COPY_CANCELLED);
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "files" / "data" / "other.txt"));
        beside = 0;
        for (const fs::directory_entry &e : fs::directory_iterator(root / "added"))
            beside += e.path().filename() != "x1";
        ZTEST_CHECK_EQ(beside, 0);
        /* A failed copy (the source vanished) leaves the installed mod as it was. */
        ModsAddPlan gone = plan;
        gone.source = (sources / "vanished").string();
        ZTEST_CHECK_EQ(mods_add_copy(gone, mods, state, error), MODS_COPY_FAILED);
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "files" / "data" / "other.txt"));
        ZTEST_CHECK(fs::exists(fs::path(mods) / "newmod" / "mod.toml"));

        /* A pack, copied as <id>.zpk whatever its file was called, on the thread of a job. */
        char pack_error[256] = "";
        ZTEST_CHECK(zmod_pack_folder(weird.string().c_str(), (sources / "Some Pack.zpk").string().c_str(), nullptr, nullptr,
                                     pack_error, sizeof(pack_error)) > 0);
        installed.scan_folder(mods, "x1");
        plan = mods_add_check(mods, "x1", installed, (sources / "Some Pack.zpk").string());
        ZTEST_CHECK(plan.pack);
        ZTEST_CHECK(fs::path(plan.target) == fs::path(mods) / "newmod.zpk");
        {
            /* The same id as an installed folder: replaced by the pack, the folder is gone. */
            ZTEST_CHECK_EQ(plan.status, MODS_ADD_REPLACE);
            ModsAddJob job(plan, mods);
            while (!job.finished())
                std::this_thread::yield();
            job.wait();
            ZTEST_CHECK_EQ(job.result, MODS_COPY_OK);
            ZTEST_CHECK_EQ(job.state.done.load(), job.state.total.load());
        }
        ZTEST_CHECK(fs::is_regular_file(fs::path(mods) / "newmod.zpk"));
        ZTEST_CHECK(!fs::exists(fs::path(mods) / "newmod"));
        installed.scan_folder(mods, "x1");
        ZTEST_CHECK(installed.find("newmod") && installed.find("newmod")->valid && installed.find("newmod")->pack);
        ZTEST_CHECK_EQ(zmod_list_count(installed.list), 1);
        /* The place of a mod held by another one: refused. */
        write_file(fs::path(mods) / "second" / "mod.toml", manifest("other_mod", "x1"));
        fs::create_directories(fs::path(mods) / "taken");
        write_file(fs::path(mods) / "taken" / "mod.toml", manifest("something", "x1"));
        write_file(sources / "taken" / "mod.toml", manifest("taken", "x1"));
        installed.scan_folder(mods, "x1");
        ZTEST_CHECK_EQ(mods_add_check(mods, "x1", installed, (sources / "taken").string()).status, MODS_ADD_NAME_TAKEN);

        /* ---- Removing ---- */
        ZTEST_CHECK(!mods_remove(mods, (sources / "taken").string(), error));
        ZTEST_CHECK(!error.empty());
        ZTEST_CHECK(fs::exists(sources / "taken"));
        ZTEST_CHECK(mods_remove(mods, (fs::path(mods) / "second").string(), error));
        ZTEST_CHECK(!fs::exists(fs::path(mods) / "second"));
        ZTEST_CHECK(mods_remove(mods, (fs::path(mods) / "newmod.zpk").string(), error));
        ZTEST_CHECK(!fs::exists(fs::path(mods) / "newmod.zpk"));
        ZTEST_CHECK(!mods_remove(mods, (fs::path(mods) / "newmod.zpk").string(), error));
    }
    ZTEST_END();
}
