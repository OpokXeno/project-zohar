/* Shared by the program's entry, the launcher and the game session. */
#ifndef ZOHAR_APP_H
#define ZOHAR_APP_H

#include "zohar/zgame.h"

#include <string>
#include <vector>

struct AppArgs {
    std::string game;         /* id of the game to run, empty for the launcher */
    std::string pack;         /* main pack to mount instead of the one in the data folder */
    std::string backend;      /* graphics backend name, empty for the setting */
    int frame_limit = 0;      /* stop after this many frames and check the run */
    bool overlay = false;     /* open with the debug overlay shown */
    bool hidden = false;      /* do not show the window (automated runs) */
    int launcher_frames = 0;  /* show the launcher for this many frames, then check and quit */
    std::string capture_path; /* write the game target of one frame to this file (PPM) */
    int capture_frame = 0;
    std::string data_dir; /* root of the user folders, empty for the system's */
    std::string replay;   /* input recording (.zrec) to play instead of the devices */
};

/* The game modules linked into the program. */
const std::vector<const ZGameModule *> &app_games();
const ZGameModule *app_find_game(const std::string &id);
/* Where a game's main pack is expected: <user data>/<id>/<pack name>. */
std::string app_pack_path(const ZGameModule *game);

int app_run_session(const AppArgs &args);
int app_run_launcher(const AppArgs &args);

#endif
