/* The launcher: lists the games of the program and starts a session in a new process.
 * This first version has no window of its own: it reports the state of each game's data
 * and starts the first game that is ready. The windowed launcher with the disc conversion
 * flow replaces it. */
#include "app.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <cstdio>

int app_run_launcher(const AppArgs &args) {
    int log = zlog_channel("launcher");
    if (zp_init("zohar") != Z_OK)
        return Z_EXIT_ERROR;
    const ZGameModule *ready = nullptr;
    for (const ZGameModule *game : app_games()) {
        std::string pack = app_pack_path(game);
        int error = 0;
        ZpkPack *opened = zpk_open(pack.c_str(), &error);
        if (opened) {
            zlog_write(log, ZLOG_INFO, "%s (%s): data ready, %llu entries", game->label, game->id,
                       static_cast<unsigned long long>(zpk_entry_count(opened)));
            zpk_close(opened);
            if (!ready)
                ready = game;
        } else {
            zlog_write(log, ZLOG_INFO, "%s (%s): no data yet. Convert the disc with: zconv convert <disc> \"%s\"",
                       game->label, game->id, pack.substr(0, pack.find_last_of("/\\")).c_str());
        }
    }
    if (!ready) {
        zp_message_box("Project Zohar", "No game data was found. Convert a disc with the zconv tool first.", false);
        return Z_EXIT_QUIT;
    }
    /* A session runs in a process of its own. */
    std::vector<std::string> strings = {"--game", ready->id};
    if (args.frame_limit > 0) {
        strings.push_back("--frames");
        strings.push_back(std::to_string(args.frame_limit));
    }
    if (args.hidden)
        strings.push_back("--hidden");
    if (args.overlay)
        strings.push_back("--overlay");
    if (!args.backend.empty()) {
        strings.push_back("--backend");
        strings.push_back(args.backend);
    }
    std::vector<const char *> argv;
    for (const std::string &text : strings)
        argv.push_back(text.c_str());
    argv.push_back(nullptr);
    int exit_code = 0;
    if (zp_spawn_self(argv.data(), &exit_code) != Z_OK)
        return Z_EXIT_ERROR;
    zlog_write(log, ZLOG_INFO, "the session ended with reason %d", exit_code);
    return exit_code == Z_EXIT_ERROR ? Z_EXIT_ERROR : Z_EXIT_QUIT;
}
