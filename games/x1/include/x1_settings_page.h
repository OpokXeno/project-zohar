/* The program's settings in the game's own options screen (src/main/menu_system.c): the tabs after
 * the game's own list, the rows of each, their texts in English and the changes the player makes.
 *
 * The tabs show the player's categories of the settings page (zsettings.h): display, graphics,
 * audio, and the speed and saves of gameplay. Options set by text (the audio device, the full-screen
 * resolution) stay on the settings page. A change is kept until the next main turn, where it goes
 * into the settings, which apply it as a change on the settings page does. The screen's calls come
 * from the game's threads. */
#ifndef X1_SETTINGS_PAGE_H
#define X1_SETTINGS_PAGE_H

#include "zohar/zcfg.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The tabs: the game's own list first, then the program's categories. */
enum { X1_SETTINGS_TAB_GAME = 0, X1_SETTINGS_TAB_COUNT = 5 };

/* The tab's name, "Game" for the game's own list. */
const char *x1_settings_tab_name(int tab);
/* The rows of a program tab in their order, at most max: the options shown now. An option that only
 * acts under a choice of another is left out while it does not act. Returns the count. */
int x1_settings_rows(int tab, ZcfgOption **rows, int max);
/* The label of an option in English, without characters the game's font takes as codes. */
void x1_settings_label(const ZcfgOption *o, char *text, size_t size);
/* The value of an option as the screen shows it, with a change not yet in the settings. */
void x1_settings_value(const ZcfgOption *o, char *text, size_t size);
/* The choices the screen offers for an option, in their order, at most max (values may be NULL
 * to count them): an option of choices' choices, a range's steps (a float's choice is the number
 * of its step). Returns the count, 0 for an option without choices. */
int x1_settings_choices(const ZcfgOption *o, int *values, int max);
/* The text of one choice of an option (x1_settings_choices). */
void x1_settings_choice_text(const ZcfgOption *o, int value, char *text, size_t size);
/* The option's choice (x1_settings_choices) or value, 1 or 0 for a switch. */
int x1_settings_current(const ZcfgOption *o);
/* Sets an option to a choice (x1_settings_choices) or a switch to 1 or 0. */
void x1_settings_set(ZcfgOption *o, int value);
/* The help bar's text: when a change applies, and the description, in lines as written. */
void x1_settings_help(const ZcfgOption *o, char *text, size_t size);
/* Moves the value one step (direction -1 or 1): the next choice, the other state of a switch, a
 * step of a range. Returns 1 when the value changed. */
int x1_settings_step(ZcfgOption *o, int direction);
/* Writes the changes kept since the last turn into the settings. On the main thread, while the
 * game's threads wait. */
void x1_settings_main_turn(void);

#ifdef __cplusplus
}
#endif

#endif
