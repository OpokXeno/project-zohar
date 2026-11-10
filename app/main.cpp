/* Program entry: the launcher, or one game session when a game is named. */
#include "app.h"

#include "x1_module.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <cstdlib>
#include <cstring>

const std::vector<const ZGameModule *> &app_games() {
    static const std::vector<const ZGameModule *> games = {&x1_game_module};
    return games;
}

const ZGameModule *app_find_game(const std::string &id) {
    for (const ZGameModule *game : app_games()) {
        if (id == game->id)
            return game;
    }
    return nullptr;
}

std::string app_pack_path(const ZGameModule *game) {
    char folder[1024];
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK)
        return game->main_pack;
    return std::string(folder) + game->id + "/" + game->main_pack;
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    AppArgs args;
    for (int i = 1; i < argc; i++) {
        auto value = [&]() -> const char * { return i + 1 < argc ? argv[++i] : ""; };
        if (!std::strcmp(argv[i], "--game"))
            args.game = value();
        else if (!std::strcmp(argv[i], "--pack"))
            args.pack = value();
        else if (!std::strcmp(argv[i], "--backend"))
            args.backend = value();
        else if (!std::strcmp(argv[i], "--frames"))
            args.frame_limit = std::atoi(value());
        else if (!std::strcmp(argv[i], "--data-dir")) {
            args.data_dir = value();
            zp_set_data_root(args.data_dir.c_str());
        } else if (!std::strcmp(argv[i], "--launcher-frames"))
            args.launcher_frames = std::atoi(value());
        else if (!std::strcmp(argv[i], "--capture"))
            args.capture_path = value();
        else if (!std::strcmp(argv[i], "--capture-frame"))
            args.capture_frame = std::atoi(value());
        else if (!std::strcmp(argv[i], "--overlay"))
            args.overlay = true;
        else if (!std::strcmp(argv[i], "--hidden"))
            args.hidden = true;
        else if (!std::strcmp(argv[i], "--replay"))
            args.replay = value();
    }
    return args.game.empty() ? app_run_launcher(args) : app_run_session(args);
}
