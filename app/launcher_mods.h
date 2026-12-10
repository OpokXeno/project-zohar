/* The launcher's Mods screen: a tab for each game, its enabled mods in their order, the others, and a button
 * in the bar that opens the folder. It is a part of the main screen's document (ui/launcher.rml), and
 * launcher_home.cpp gives it the input.
 *
 * Left and Right turn a mod off and on, which moves it to the other group. Choosing an enabled mod picks it
 * up: Up and Down, or the pointer over another enabled mod, then move it in the order, and choosing again or
 * going back puts it down. Every change is in the setting at once. The rows are mods_rows.h. */
#ifndef ZOHAR_APP_LAUNCHER_MODS_H
#define ZOHAR_APP_LAUNCHER_MODS_H

#include "launcher_settings.h"
#include "mods_rows.h"

#include <functional>

/* The mods behind the screen. game is an index of games. */
struct ModsSource {
    std::vector<std::string> games; /* their names */
    /* Reads the folders again at the next call of rows. */
    std::function<void()> scan;
    /* settled: false while a mod is being moved, when the conflicts may still be those from before. */
    std::function<std::vector<ModsRow>(int game, bool settled)> rows;
    /* Enables or disables a mod by id. Returns false when the enabled list did not change. */
    std::function<bool(int game, const std::string &id, bool on)> enable;
    /* Moves the enabled mod at order one place, step -1 or 1. Returns false when it did not move. */
    std::function<bool(int game, int order, int step)> move;
};

/* What the screen asks of the launcher. */
enum ModsRequest { MODS_REQUEST_NONE = 0, MODS_REQUEST_ADD, MODS_REQUEST_REMOVE, MODS_REQUEST_OPEN };

struct LauncherMods;

LauncherMods *launcher_mods_create(Rml::ElementDocument *document, const ModsSource &source);
void launcher_mods_destroy(LauncherMods *m);

/* Shows a game's mods from the first row, as the folder is now. */
void launcher_mods_show(LauncherMods *m, int game);
int launcher_mods_game(const LauncherMods *m);
/* Returns false for MOVE_BACK when the screen has no use for it: the caller leaves the screen. */
bool launcher_mods_move(LauncherMods *m, HomeMove move);
void launcher_mods_pointer(LauncherMods *m, Rml::Event &event);
void launcher_mods_keep_focus(LauncherMods *m);
/* The window has another size. */
void launcher_mods_resize(LauncherMods *m);
/* The folder may have changed, outside the program or by it. focus_id: the mod that gets the focus, empty to
 * leave it where it is. */
void launcher_mods_reload(LauncherMods *m, const std::string &focus_id);
/* Shows that changes apply at the next start of the game, until the screen is opened again. */
void launcher_mods_changed(LauncherMods *m);
void launcher_mods_update(LauncherMods *m, uint64_t now_ns);
bool launcher_mods_moving(const LauncherMods *m);

/* What was asked since the last call, once. row: for MODS_REQUEST_REMOVE, the mod. */
ModsRequest launcher_mods_take_request(LauncherMods *m, ModsRow *row);

#endif
