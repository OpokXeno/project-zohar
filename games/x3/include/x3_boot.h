/* Start-up of the game in the port: the game arguments (--game-arg) and what they start in
 * place of the logos and the title screen.
 *
 *   scene=ID[,ENTRY]   the play session starts in a chosen place (read, not yet started: see below)
 *   debug=1|0          the original's debug text
 *   test=NAME|INDEX    a test program of the developers runs once before the title screen
 *   sound=SPEC         one sound played alone in place of the title (x3_sound_probe.h)
 *   battle=N[,KEY=...] start a battle in a field place with optional pilot and switches (x3_battle_tools.h)
 *   effect=LIST[,...]  play battle effects one after another (x3_effect_probe.h)
 *   end=1[,stall=N,settle=N]
 *                      with --report, end the run when the place's event ends (x3_run_report.h)
 * Unknown keys and bad values are logged and ignored. */
#ifndef X3_BOOT_H
#define X3_BOOT_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* Reads the game's arguments. */
void x3_boot_read_arguments(int argc, const char *const *argv);

/* ---- A session that starts in a chosen place ----
 *
 * scene=ID[,ENTRY] names a place by its number (up to four decimal digits) and an entry key
 * (-1 for none, the default). The session starts as the title's New Game does, without the
 * logos, the title and the screen that looks for a save of Episode II, and its first place is
 * the requested one in place of 7000. */
/* The place number of a decimal or hexadecimal number, -1 when the text is none. */
int x3_boot_scene_id(const char *text);
/* True when the place has a resource list (cf\NNNN.t) in the mounted files, or when no files are mounted. */
int x3_boot_place_exists(int place);
/* Runs the play session in the requested place when scene= was given (once) and returns 1.
 * Returns 0 when it was not given or already used: the caller shows the logos and the title. */
int x3_boot_run_start_scene(void);
/* Called by the start of a new game (x3_gameStartDefaultMap): gives the requested place and
 * entry key, once. Returns 1 when it did. */
int x3_boot_apply_start_scene(int *place, int *entry);

/* ---- The developers' test programs ----
 *
 * Slot 0 is the developer launcher debugTestMenuMain itself (its sixteen scenes in a menu),
 * slots 1 to 16 are its rows in order: EVENT VIEWER, MOVIE VIEWER, MOTION VIEWER, GLOW,
 * WATER, BLEND, CULLING, BRAVE STORY, XST ANIM, SCIS, NARR, AMURO, AMURO 2, GUNDAM,
 * MODEL VIEWER and CF LIGHT. test=NAME or test=INDEX runs one of them once, after the logos in
 * place of the first title screen, with the font's debug print on. The title screen follows
 * when the program returns. Nothing in the original calls the launcher. */
#define X3_TEST_COUNT 17
/* The index of the table slot for a test name or number, -1 when there is none. */
int x3_boot_test_index(const char *text);
/* Runs the test program that test= asked for, once. Returns 1 when one ran or was reported. */
int x3_boot_run_test(void);

/* ---- The play session ---- */

/* Runs the play session (Game) and counts its end. The control thread calls it where the
 * title's New Game or Load Game leads. */
void x3_boot_run_game(void);
/* True while Game runs. */
int x3_boot_in_game(void);
/* The number of play sessions that returned to the title. */
unsigned int x3_boot_session_ends(void);

ZOHAR_EXTERN_C_END

#endif
