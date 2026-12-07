#include "zmod_games.h"

extern "C" const ZGameModding x1_game_modding;
extern "C" const ZGameModding x2_game_modding;

namespace {

const ZGameDiscSpec kX1Discs[] = {{"disc 1", "SLUS_204.69", "SLUS-20469", 59940, nullptr, nullptr}};
const ZGameDiscSpec kX2Discs[] = {
    {"disc 1", "SLUS_208.92", "SLUS-20892", 59940, "disc1.zpk", nullptr},
    {"disc 2", "SLUS_211.33", "SLUS-21133", 59940, "disc2.zpk", nullptr},
};

ZGameModule game(const char *id, const ZGameDiscSpec *discs, int disc_count, const ZGameModding *modding) {
    ZGameModule module = {};
    module.id = id;
    module.label = id;
    module.discs = discs;
    module.disc_count = disc_count;
    module.main_pack = "main.zpk";
    module.modding = modding;
    return module;
}

const ZGameModule kX1 = game("x1", kX1Discs, 1, &x1_game_modding);
const ZGameModule kX2 = game("x2", kX2Discs, 2, &x2_game_modding);
const ZGameModule *const kGames[] = {&kX1, &kX2};

} // namespace

int zmod_project_games(const ZGameModule *const **games) {
    *games = kGames;
    return 2;
}
