/* The tabs of the game's options page.
 *
 * Episode III lists its own options in one window: on the options page of the main menu and, for a new game, on the
 * save screen. The port puts the program's settings beside them, as tabs (zohar/zsettings_page.h): the game's
 * options first, then the settings by category. L1 and R1 change the tab, which a row above the list names. A tab
 * of the program's settings lists them in a window like that of the game's options, ten to a page. Left and right
 * change a value, the confirm button switches a setting on or off or moves it to its next choice, square turns the
 * pages of a long help.
 *
 * The screen that shows the page is the host. It keeps its own list for the first tab and calls this module for
 * the rest: once to open the page, once an update, and to draw. All state changes in the update: the draws only
 * read it. */
#ifndef X3_OPTIONS_TABS_H
#define X3_OPTIONS_TABS_H

/* What the host does after one update of the tabs. */
enum {
    X3_OPTIONS_TABS_GAME,    /* the game's options are open: the host runs its list */
    X3_OPTIONS_TABS_CHANGED, /* another tab opened: x3_options_tabs_current names it */
    X3_OPTIONS_TABS_PROGRAM, /* a tab of the program's settings took the update */
    X3_OPTIONS_TABS_CANCEL   /* the cancel button on a tab of the program's settings: the host closes the page */
};

/* The row of the tabs' names and the lists below it, in cells of the screen. */
#define X3_OPTIONS_TABS_X 0x30
#define X3_OPTIONS_TABS_BAR_Y 0x2C
#define X3_OPTIONS_TABS_LIST_Y 0x44

/* Builds the host's key guide. more_help is 1 while the help of a setting has more pages than the help line shows:
 * the guide then names the square button with x3_options_tabs_help_key. The host adds the tabs' own buttons with
 * x3_options_tabs_guide_add before it commits the guide. */
typedef void (*X3OptionsTabsGuide)(int more_help);

/* Opens the page on the game's options and builds the key guide. */
void x3_options_tabs_open(X3OptionsTabsGuide guide);
/* The open tab: 0 the game's options. */
int x3_options_tabs_current(void);
/* One update: L1 and R1 change the tab, and a tab of the program's settings runs its list. */
int x3_options_tabs_update(void);
/* The buttons of the tabs, for the key guide being built. */
void x3_options_tabs_guide_add(void);
/* The name of the square button in the key guide. */
const char *x3_options_tabs_help_key(void);
/* The row of the tabs' names at cell (X3_OPTIONS_TABS_X, y). */
void x3_options_tabs_draw(int y);
/* The list of the open tab of the program's settings, below the row of names at y. */
void x3_options_tabs_list_draw(int y);

#endif
