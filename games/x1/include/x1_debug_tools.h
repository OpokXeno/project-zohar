/* The debug option of the port: the original's debug tools that the retail build had no way
 * into (the field's debug menu, the script debug menu with the event tools and the light and
 * wind editors) open with it, and the font's debug print is switched on so that their text
 * shows.
 *
 * The game argument debug=1 (--game-arg) switches it on. Without it the game behaves as the
 * retail build. */
#ifndef X1_DEBUG_TOOLS_H
#define X1_DEBUG_TOOLS_H

/* True when the debug option is on. */
int x1_debug_tools_enabled(void);
/* Switches the debug option on or off, and the font's debug print with it. */
void x1_debug_tools_set_enabled(int enabled);

/* Switches the font's debug print on or off (main/xgl_font.c). */
void x1_xglFontDebugPrintEnable(int enable);

#endif
