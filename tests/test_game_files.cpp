/* The discs a player chose (disc_choice.h) and the files of a game's converted data (game_files.h), in a
 * folder whose name has letters of several languages. */
#include "disc_choice.h"
#include "game_files.h"
#include "ztest.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace stdfs = std::filesystem;

static std::string utf8(const stdfs::path &path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

static void write_bytes(const stdfs::path &path, size_t size) {
    stdfs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << std::string(size, 'z');
}

int main(int argc, char **argv) {
    const stdfs::path dir =
        stdfs::path(argc > 1 ? argv[1] : ".") / "test_game_files_work" / u8"ñ ディスク";
    stdfs::remove_all(dir);
    const std::string folder = utf8(dir / "data");

    /* ---- The chosen discs ---- */
    ZTEST_CHECK((disc_choices_read(folder, 2) == std::vector<std::string>{"", ""}));
    write_bytes(dir / u8"disc ñ.iso", 10);
    const std::string image = utf8(dir / u8"disc ñ.iso");
    ZTEST_CHECK(disc_choices_write(folder, {"", image})); /* makes the folder */
    ZTEST_CHECK((disc_choices_read(folder, 2) == std::vector<std::string>{"", image}));
    ZTEST_CHECK_EQ(disc_choices_read(folder, 1).size(), 1); /* a disc the game does not have is left out */
    ZTEST_CHECK(disc_choice_present(image));
    ZTEST_CHECK(!disc_choice_present("") && !disc_choice_present(image + ".gone"));

    /* Looking for one does not wait for its drive. */
    {
        static std::atomic<int> asked{0};
        static std::atomic<bool> awake{false};
        const auto slow = [](const std::string &) {
            asked++;
            while (!awake.load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return true;
        };
        const auto settled = [](DiscLook &look, DiscPresence wanted) {
            for (int i = 0; i < 5000 && look.state() != wanted; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return look.state() == wanted;
        };
        DiscLook look;
        look.ask("");
        ZTEST_CHECK_EQ(look.state(), DISC_ABSENT);
        look.ask("/slow", slow);
        look.ask("/slow", slow);
        ZTEST_CHECK_EQ(look.state(), DISC_CHECKING);
        look.ask(image); /* another disc, while the drive of the first still sleeps */
        ZTEST_CHECK(settled(look, DISC_THERE));
        look.ask(image + ".gone");
        ZTEST_CHECK(settled(look, DISC_ABSENT));
        look.ask("/off", [](const std::string &) { return false; });
        ZTEST_CHECK(settled(look, DISC_ABSENT));
        look.ask("/off", slow);
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        ZTEST_CHECK_EQ(look.state(), DISC_ABSENT);
        look.found("/slow");
        look.ask("/slow", slow);
        ZTEST_CHECK_EQ(look.state(), DISC_THERE); /* the last answer holds for a moment */
        ZTEST_CHECK(settled(look, DISC_CHECKING));
        awake = true;
        ZTEST_CHECK(settled(look, DISC_THERE));
        ZTEST_CHECK_EQ(asked.load(), 2); /* the still-running probe of /slow is reused, not duplicated */
    }
    ZTEST_CHECK_STR(disc_choice_name("/a/b/long name.iso", 44).c_str(), "long name.iso");

    /* ---- The converted data ---- */
    const ZGameDiscSpec discs[2] = {{"disc 1", "ONE.BIN", "ONE", 59940, "disc1.zpk", nullptr, nullptr},
                                    {"disc 2", "TWO.BIN", "TWO", 59940, "disc2.zpk", "render2.zpk", nullptr}};
    ZGameModule game = {};
    game.id = "test";
    game.main_pack = "main.zpk";
    game.discs = discs;
    game.disc_count = 2;
    ZTEST_CHECK_EQ(game_files_bytes(&game, folder), 0); /* discs.txt is not of the data */
    write_bytes(dir / "data" / "main.zpk", 1000);
    write_bytes(dir / "data" / "disc1.zpk", 200);
    write_bytes(dir / "data" / "disc2.zpk.part", 30);
    write_bytes(dir / "data" / "disc2.zpk.journal", 4);
    write_bytes(dir / "data" / "render.zpk", 5000);
    write_bytes(dir / "data" / "render2.zpk", 100000);
    write_bytes(dir / "data" / "saves" / "slot.zsav", 70);
    ZTEST_CHECK_EQ(game_files_bytes(&game, folder), 106234);

    std::string failed;
    ZTEST_CHECK(game_files_remove(&game, folder, failed));
    ZTEST_CHECK_EQ(game_files_bytes(&game, folder), 0);
    ZTEST_CHECK(stdfs::exists(dir / "data" / "saves" / "slot.zsav"));
    ZTEST_CHECK(stdfs::exists(dir / "data" / "discs.txt"));
    ZTEST_CHECK(game_files_remove(&game, folder, failed)); /* nothing left is no failure */

    /* ---- Room ---- */
    uint64_t bytes = 0;
    ZTEST_CHECK(folder_bytes_free(utf8(dir / "not" / "there" / "yet"), bytes) && bytes > 0);
    write_bytes(dir / "disc" / "A.BIN", 1000);
    write_bytes(dir / "disc" / "SUB" / "B.BIN", 3000);
    int error = 0;
    ZdDisc *disc = zd_open(utf8(dir / "disc").c_str(), &error);
    ZTEST_CHECK(disc != nullptr);
    if (disc) {
        ZTEST_CHECK_EQ(disc_bytes_needed(disc), 4200);
        zd_close(disc);
    }
    ZTEST_END();
}
