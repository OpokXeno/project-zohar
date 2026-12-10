/* The program's settings in a game's own options screen: the tabs after the game's own list, the
 * rows of each, their texts in English and the changes the player makes.
 *
 * The tabs show the player's categories of the settings page (zsettings.h): display, graphics,
 * audio, and the speed, saves and field options of gameplay. Options set by text (the audio device, the full-screen
 * resolution) stay on the settings page. A change is kept until the game's next main turn, where it
 * goes into the settings, which apply it as a change on the settings page does. The screen's calls
 * come from the game's threads. One game runs at a time. */
#ifndef ZOHAR_ZSETTINGS_PAGE_H
#define ZOHAR_ZSETTINGS_PAGE_H

#include "zohar/zbase.h"
#include "zohar/zcfg.h"

#include <stddef.h>

ZOHAR_EXTERN_C_BEGIN

/* The bytes the game's font reads as codes, which the texts leave out with every byte outside
 * printable ASCII. Kept until changed: the game sets it when its session starts. */
void zsettings_page_set_reserved(const char *bytes);

/* The tabs: the game's own list first, then the program's categories. */
enum { ZSETTINGS_PAGE_TAB_GAME = 0, ZSETTINGS_PAGE_TAB_COUNT = 5 };

/* The tab's name, "Game" for the game's own list. */
const char *zsettings_page_tab_name(int tab);
/* The rows of a program tab in their order, at most max: the options shown now. An option that only
 * acts under a choice of another is left out while it does not act. Returns the count. */
int zsettings_page_rows(ZcfgRegistry *registry, int tab, ZcfgOption **rows, int max);
/* The label of an option in English, without the bytes the game's font takes as codes. */
void zsettings_page_label(const ZcfgOption *o, char *text, size_t size);
/* The value of an option as the screen shows it, with a change not yet in the settings. */
void zsettings_page_value(const ZcfgOption *o, char *text, size_t size);
/* The choices the screen offers for an option, in their order, at most max (values may be NULL
 * to count them): an option of choices' choices, a range's steps (a float's choice is the number
 * of its step). Returns the count, 0 for an option without choices. */
int zsettings_page_choices(const ZcfgOption *o, int *values, int max);
/* The text of one choice of an option (zsettings_page_choices). */
void zsettings_page_choice_text(const ZcfgOption *o, int value, char *text, size_t size);
/* The option's choice (zsettings_page_choices) or value, 1 or 0 for a switch. */
int zsettings_page_current(const ZcfgOption *o);
/* Sets an option to a choice (zsettings_page_choices) or a switch to 1 or 0. */
void zsettings_page_set(ZcfgOption *o, int value);
/* The help bar's text: when a change applies, and the description, in lines as written. */
void zsettings_page_help(const ZcfgOption *o, char *text, size_t size);
/* Moves the value one step (direction -1 or 1): the next choice, the other state of a switch, a
 * step of a range. Returns 1 when the value changed. */
int zsettings_page_step(ZcfgOption *o, int direction);
/* Writes the changes kept since the last turn into the settings. On the main thread, while the
 * game's threads wait. */
void zsettings_page_main_turn(void);

ZOHAR_EXTERN_C_END

#endif
