/* Start-up of the game in the port: the game arguments (--game-arg) and what they start in
 * place of the logos and the title screen.
 *
 *   scene=ID[,ENTRY]   the play session starts in a map
 *   debug=1|0          the original's debug text (x2_debug_tools.h)
 *   test=NAME|INDEX    a test program of the developers runs once before the title screen
 *   end=1[,stall=N,settle=N]   with --report, the program ends with the map's event
 *                      (x2_run_report.h)
 *   battle=SET[,KEY=VALUE...]  a battle with the enemy group SET (below); the keys are the battle tools'
 *                      (x2_battle_tools.h: pilot, turns, party, level, invincible, ichigeki, defeat, stock, learn, quit)
 *   effect=LIST        effects played one after another in a battle (x2_effect_probe.h)
 *   sound=SPEC         one sound played alone in place of the title (x2_sound_probe.h)
 * Unknown keys and bad values are logged and ignored. */
#ifndef X2_BOOT_H
#define X2_BOOT_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* Reads the game's arguments. */
void x2_boot_read_arguments(int argc, const char *const *argv);

/* ---- A session that starts in a chosen map ----
 *
 * The place number ID is the number the game calls gameWork.nextMap: up to four decimal digits
 * that name the place's scene resource script cf\cfNNNN.txt and its place script
 * cf\scNNNN.sb. It is written as a number (7001, 0x1B59), as the resource script's name
 * (cf7001, cf7001.txt) or as the place script's (sc7001, sc7001.sb). ENTRY is the entry key
 * gameWork.entryKey: -1 for none (the default), -2 for the position stored with the party
 * progress, or the key of an entry point of the map (0 to 32767).
 *
 * The control thread then does what the title screen's New Game does (TitleGameInit, the
 * first place of a new game as next map, no save to load) and calls Game, which loads the
 * synopsis-free New Game start; just before its place loop begins the requested place and entry
 * key replace the first place. The state is that of a New Game: the game work cleared, the
 * flags clear, the story at its start. Where the story's flags matter the place may not
 * behave as it does later in the game. */
/* The place number of a number or a scene script name, -1 when the text is neither. */
int x2_boot_scene_id(const char *text);
/* Whether the data holds the place's script (cf\scNNNN.sb). A change of place to a number without one cannot
 * load: the debug overlay's travel and the scene= argument refuse it. Without a file system it says yes. */
int x2_boot_place_exists(int place);
/* Runs the play session in the requested map when scene= was given (once) and returns 1. Returns
 * 0 when it was not given or already used: the caller shows the logos and the title. */
int x2_boot_run_start_scene(void);
/* Called by Game right before its place loop: replaces the first place by the requested one.
 * Returns 1 when it did. */
int x2_boot_apply_start_scene(void);

/* ---- The developers' test programs ----
 *
 * The original kept a table of 14 title results behind the logo data (the developer launcher
 * of the retail executable, never read): each the overlay and the entry of a test program
 * (YajimaTest, YamamotoTest, YosikawaTest and others). test=NAME or test=INDEX runs one of
 * them once, after the logos in place of the first title screen, with the font's debug print
 * on (every test program writes its screen with it). The title screen follows when the program
 * returns. A slot whose program is not in this build (the empty slots 0, 9 and 13, the
 * programs of overlay 99 and 98 that were not on the disc) reports that when chosen. */
#define X2_TEST_COUNT 14
/* The index of the table slot for a test name or number, -1 when there is none. */
int x2_boot_test_index(const char *text);
/* Runs the test program that test= asked for, once. Returns 1 when one ran or was reported. */
int x2_boot_run_test(void);

/* ---- The play session ---- */

/* Runs the play session (Game) and counts its end. The control thread calls it where the
 * title's New Game or Continue leads. */
void x2_boot_run_game(void);
/* True while Game runs. */
int x2_boot_in_game(void);
/* The number of play sessions that returned to the title. */
unsigned int x2_boot_session_ends(void);

/* battle=SET[,quit=1]: a battle with the enemy group SET, started the first time the field gives
 * the player control. x2_boot_start_battle starts it (called by the run report's frame step when
 * the field is in control); x2_boot_battle_quit says whether the program ends when it is over. */
int x2_boot_battle_pending(void);
/* Whether the place's resources hold a battle script image. */
int x2_boot_battle_script_present(void);
void x2_boot_start_battle(void);
/* Starts a battle with the enemy group set at once, as the encounter without a map enemy does (the
 * tester's battle action). Returns 0, and starts nothing, when the place holds no battle script. */
int x2_boot_encounter(int set);
int x2_boot_battle_quit(void);

ZOHAR_EXTERN_C_END

#endif
