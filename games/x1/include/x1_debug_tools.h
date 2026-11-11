/* The debug option of the port: the original's debug tools that the retail build had no way
 * into (the field's debug menu, the script debug menu with the event tools and the light and
 * wind editors) open with it, and the font's debug print is switched on so that their text
 * shows.
 *
 * The setting game.x1.debug.menus switches it on when a session starts, and the game argument
 * debug=1 or debug=0 (--game-arg) sets it for one run whatever the setting says. Without either
 * the game behaves as the retail build. */
#ifndef X1_DEBUG_TOOLS_H
#define X1_DEBUG_TOOLS_H

/* True when the debug option is on. */
int x1_debug_tools_enabled(void);
/* Switches the debug option on or off, and the font's debug print with it. */
void x1_debug_tools_set_enabled(int enabled);
/* Switches the debug option on when the setting game.x1.debug.menus is on, at the start of a
 * session before the game arguments are read. Returns 1 when it did. */
int x1_debug_tools_read_option(void);

/* Switches the font's debug print on or off (main/xgl_font.c). */
void x1_xglFontDebugPrintEnable(int enable);

#endif
