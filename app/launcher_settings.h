/* The launcher's settings screen: the categories in a row of tabs, the settings of one category in a
 * list with their values between two arrows, and beside it a text for the few that need one. It is a
 * part of the main screen's document (ui/launcher.rml), and launcher_home.cpp gives it the input.
 *
 * Up and Down move along the rows that can be chosen, Left and Right change the value, and every change
 * is in the registry at once. The rows themselves are settings_rows.h. */
#ifndef ZOHAR_APP_LAUNCHER_SETTINGS_H
#define ZOHAR_APP_LAUNCHER_SETTINGS_H

#include "launcher_home.h"
#include "settings_rows.h"

#include <cstdint>

namespace Rml {
class ElementDocument;
class Event;
}

/* What the keys and buttons mean on the launcher's screens. */
enum HomeMove {
    MOVE_NONE = 0,
    MOVE_UP,
    MOVE_DOWN,
    MOVE_LEFT,
    MOVE_RIGHT,
    MOVE_SELECT,
    MOVE_BACK,
    MOVE_DATA,  /* main screen: the game data */
    MOVE_RESET, /* settings: the focused row's default */
    MOVE_PREV,  /* settings: the category before */
    MOVE_NEXT   /* and the one after */
};

struct LauncherSettings;

LauncherSettings *launcher_settings_create(Rml::ElementDocument *document, const SettingsRows &rows);
void launcher_settings_destroy(LauncherSettings *s);

/* Shows a category from its first row. */
void launcher_settings_show(LauncherSettings *s, int category);
/* MOVE_BACK is the caller's. */
void launcher_settings_move(LauncherSettings *s, HomeMove move);
/* An event of the pointer inside the document. */
void launcher_settings_pointer(LauncherSettings *s, Rml::Event &event);
/* Gives the focus back to its row: after a click beside the rows, a dialog or another page. */
void launcher_settings_keep_focus(LauncherSettings *s);
/* The window has another size, or something outside the screen changed a setting. */
void launcher_settings_refresh(LauncherSettings *s);
/* Brings the document up to date, before each frame that shows the screen. */
void launcher_settings_update(LauncherSettings *s, uint64_t now_ns);
/* Whether the next frame is different without any input. */
bool launcher_settings_moving(const LauncherSettings *s);

/* Whether a row waits for the key or button to bind: every event is then the input module's alone. */
bool launcher_settings_capturing(const LauncherSettings *s);
/* The question about a key or button that another control already has. */
bool launcher_settings_question(LauncherSettings *s, HomeDialog *dialog);
void launcher_settings_answer(LauncherSettings *s, int choice);
/* The SETTINGS_LINK_ chosen since the last call, once. */
int launcher_settings_take_link(LauncherSettings *s);

#endif
