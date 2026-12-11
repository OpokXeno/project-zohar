/* A file or folder that the player chooses for a setting in the system's dialog: the font of the interface and
 * the folder of the dumped textures, rows of the settings screen in the launcher and over a game. */
#ifndef ZOHAR_APP_PATH_PICK_H
#define ZOHAR_APP_PATH_PICK_H

#include "zohar/zcfg.h"
#include "zohar/zp.h"

#include <mutex>
#include <string>

/* The dialog's callback may run on another thread. */
struct PathPick {
    std::mutex mutex;
    bool ready = false;
    std::string path;             /* empty when cancelled */
    ZcfgOption *option = nullptr; /* the setting, while the dialog is open */
};

/* Opens the dialog of SETTINGS_LINK_FONT or SETTINGS_LINK_DUMP. Returns false for another link. The pick must
 * live until the dialog has closed. */
bool path_pick_open(PathPick *pick, int link, ZcfgRegistry *registry, ZpWindow *window);
/* Every frame: gives the setting what was chosen. Returns true when a dialog has ended. */
bool path_pick_take(PathPick *pick);

#endif
