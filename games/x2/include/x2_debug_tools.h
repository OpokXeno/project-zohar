/* The debug option of the port: the original's debug text (the font's debug print, which the
 * retail build masks off and which the developers' test programs and the field's debug lines
 * write with) is switched on. The original's debug menus of Episode I (the field menu, the
 * event tools, the light and wind editors) are not in Episode II's code.
 *
 * The setting game.x2.debug.menus switches it on when a session starts, and the game argument
 * debug=1 or debug=0 (--game-arg) sets it for one run whatever the setting says. Without either
 * the game behaves as the retail build. */
#ifndef X2_DEBUG_TOOLS_H
#define X2_DEBUG_TOOLS_H

/* True when the debug option is on. */
int x2_debug_tools_enabled(void);
/* Switches the debug option on or off, and the font's debug print with it. */
void x2_debug_tools_set_enabled(int enabled);
/* Switches the debug option on when the setting game.x2.debug.menus is on, at the start of a
 * session before the game arguments are read. Returns 1 when it did. */
int x2_debug_tools_read_option(void);

/* Switches the font's debug print on or off (main/xgl_font.c). The retail font code masks the
 * debug bit in xglFontSetFlags and its start-up flags lack it, so the game's font code has to
 * keep the bit while this is on. A build whose font code has no such function ignores the
 * switch. */
void x2_xglFontDebugPrintEnable(int enable);

#endif
