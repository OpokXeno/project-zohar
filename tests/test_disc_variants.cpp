/* The user's own discs identified by their structure: each must be a disc of a game, complete,
 * of the program the game's code follows, and named by the catalog as the variant given. The
 * discs are given on the command line as VARIANT=PATH (the CMake cache variable ZOHAR_TEST_DISCS);
 * without them, or when one is not there, the test is skipped (status 77). */
#include "conversion.h"
#include "ztest.h"

#include <filesystem>
#include <string>
#include <vector>

extern "C" const ZGameConverter x1_game_converter, x2_game_converter, x3_game_converter;

int main(int argc, char **argv) {
    const std::vector<const ZGameConverter *> games = {&x1_game_converter, &x2_game_converter, &x3_game_converter};
    std::vector<std::pair<std::string, std::string>> discs;
    for (int i = 2; i < argc; i++) {
        std::string arg = argv[i];
        size_t equals = arg.find('=');
        if (equals == std::string::npos)
            continue;
        discs.emplace_back(arg.substr(0, equals), arg.substr(equals + 1));
    }
    if (discs.empty()) {
        std::printf("no discs given (ZOHAR_TEST_DISCS): skipped\n");
        return 77;
    }
    for (const auto &disc : discs) {
        if (!std::filesystem::exists(disc.second)) {
            std::printf("%s is not there: skipped\n", disc.second.c_str());
            return 77;
        }
    }
    for (const auto &disc : discs) {
        DiscMatch m;
        match_disc(disc.second, games, m);
        std::printf("%s: game %d, release %s, program %s, variant '%s', %s\n", disc.second.c_str(), m.game,
                    m.identity.release, m.identity.program, m.identity.variant,
                    m.identity.complete ? "complete" : "not complete");
        ZTEST_CHECK(m.disc != nullptr && m.game >= 0);
        ZTEST_CHECK(m.identity.complete && m.identity.supported);
        ZTEST_CHECK_STR(m.identity.variant, disc.first.c_str());
    }
    ZTEST_END();
}
