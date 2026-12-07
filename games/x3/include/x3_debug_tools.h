/* The debug option of Episode III and the helpers the debug files share.
 *
 * The debug option switches on what the developers' builds had and the retail build masks off:
 *   - the font's debug print (xglFontDebugPrintf), which the developers' test programs, the debug menu and the
 *     profile lines write with. The retail font code masks the debug bit in xglFontSetFlags and its start-up flags
 *     lack it, so the font keeps the bit while the option is on (x3_xglFontDebugPrintEnable, main/xgl_font.c).
 *     The main menu reads the same bit and opens the entry of its main list that it keeps closed until the story
 *     sets unlock bit 0x2 of the roster table (mainMenu.c), as the developers' builds did
 *   - the pad chords of the field (gameLoopDebugPadUpdate, which nothing in the retail game calls): L2 held with L3
 *     pressed opens the game's nine-page debug menu (debugMenuLoop), Select held with L2 pressed writes the report
 *     of the pool blocks, L2 held with R3 pressed calls battleAlwaysEnabled, L1 held with R3 pressed switches bit 1
 *     of the loop block's second flag word (the idle step of the cycle then runs every frame). The field's gate calls
 *     it once per frame while the option is on and the player is in control (x3_debug_tools_field_frame)
 * The setting game.x3.debug.menus switches it on when a session starts, and the game argument debug=1 or debug=0
 * (--game-arg) sets it for one run whatever the setting says. Without either the game behaves as the retail build.
 *
 * The helpers below write the sentences of the debug panels and the reports (where the play is, the party, the play
 * time) from the language files. */
#ifndef X3_DEBUG_TOOLS_H
#define X3_DEBUG_TOOLS_H

#include <stddef.h>

/* True when the debug option is on. */
int x3_debug_tools_enabled(void);
/* Switches the debug option on or off, and the font's debug print with it. */
void x3_debug_tools_set_enabled(int enabled);
/* Switches the debug option on when the setting game.x3.debug.menus is on, at the start of a session before the
 * game arguments are read. Returns 1 when it did. */
int x3_debug_tools_read_option(void);
/* Once per frame of play, from the field's gate: the game's own debug chords while the option is on. */
void x3_debug_tools_field_frame(void);

/* Switches the font's debug print on or off (main/xgl_font.c). A build whose font code has no such function ignores
 * the switch. */
void x3_xglFontDebugPrintEnable(int enable);

/* ---- Shared helpers of the debug files ---- */

/* A sentence of the language file, with {1} to {9} filled from args: English (the log and the run report) when
 * english is not 0, else the reader's language. A key the files do not hold is written as it is. */
void x3_debug_format(char *text, size_t size, int english, const char *key, const char *const *args, int count);
/* True while the play session (Game) runs. */
int x3_debug_in_game(void);
/* The members of the roster that is shown (roster 0, or roster 1 of the E.S. units) as "1 Shion, 8 Miyuki", the
 * leader first marked with a star, or the sentence of nobody. */
void x3_debug_party_text(char *out, size_t size, int english);
/* The play time as hours:minutes:seconds, the figure the main menu and the save screen show. */
void x3_debug_play_time_text(char *out, size_t size);

#endif
