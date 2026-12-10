/*
 * The game's detectors: checks that only read the game's records and report what looks wrong through the
 * problems hub (zohar/zdbg_problems.h), for a person testing by hand and for automated runs. Each is a
 * detector of the debug content registry (zohar/zdbg_content.h) and can be switched off there by its id;
 * none changes the game, so a run stays the same with them on or off.
 *
 * Most run once per main turn of the program and read the game's records: script waits, a stalled or
 * loading place, a battle that does not go on, the memory heaps and tables of the original, the
 * positions of the actors and the cameras, a fall out of the place, a soft lock, the sound voices. A few
 * are fed by the game's code where the thing happens (the hooks below): those report only while their
 * detector is on, which the turn's check tells them by arming them for the next frames.
 *
 * Which of Episode I's detectors Episode II has, and what each watches:
 *   x2.script.guard      a guard of the script machine fired (a division by zero, too few arguments)  hook
 *   x2.script.no_yield   a script thread ran two million instructions without yielding                hook
 *   x2.script.fatal      the script machine stopped for good (a stack over or underflow)              hook
 *   x2.missing_native    an image imports a native that no table has                                  hook
 *   x2.file.missing      a file the game asked for is not in the file system                          hook
 *   x2.heap.assert       the original's heap library found a damaged heap or an impossible request    hook
 *   x2.script.wait       a thread waits for the scene for a minute (a native that is not a window)
 *   x2.scene.stall       no script native was called for a minute with nobody to wait for
 *   x2.scene.load        the file layer has been reading for 20 seconds
 *   x2.battle.stall      an enemy's turn began and a minute went by without a turn or a command
 *   x2.limits            heaps and tables of the original close to full: the heaps 0 to 5, the actor
 *                        pool, the map object records, the effect records, the script threads, a script
 *                        stack, the sound voices and, when the model library gives them, its queues
 *   x2.values            a position that is not a number, or a million units away
 *   x2.fell              the player falls for three seconds
 *   x2.softlock          buttons pressed for 30 seconds and nothing changed
 *   x2.sound.voices      every voice of the sound bank sounded for a second
 */
#ifndef X2_DETECTORS_H
#define X2_DETECTORS_H

#include <stddef.h>
#include <stdint.h>

/* Registers the detectors and the watch values, once per session (x2_debug_register). */
void x2_detectors_register(void);

/* ---- Hooks of the game's code (port/x2_detector_hooks.c needs the base only) ---- */

/* A guard of the machine refused or caught something (x2_sbSlotJumpRequest). */
void x2_detect_script_guard(const char *text);
/* A thread ran X2_SCRIPT_NO_YIELD_STEPS instructions in one go; image is the debugger's image number. */
#define X2_SCRIPT_NO_YIELD_STEPS 2000000ul
void x2_detect_script_no_yield(int image, int position);
/* The machine stops for good (x2_sbFatal). */
void x2_detect_script_fatal(const char *text);
/* An image imports the native owner.method and no table has it. */
void x2_detect_native_missing(const char *owner, const char *method);
/* A read of a file that is not there. */
void x2_detect_file_missing(const char *name);
/* The original's heap library stopped on an assertion (x2__Error): expression, file and line. */
void x2_detect_heap_assert(const char *expression, const char *file, int line);
/* A saved game that the card could not give back: path of the save file and the bytes asked (xglMcEasyLoad). */
void x2_detect_save_read_failed(const char *path, int size);
/* A unit's turn began (started != 0) or ended; party is 1 for a party unit, 0 for an enemy. */
void x2_detect_battle_turn(int started, int party);
/* The battle is over (ov01SceneEnd, which every battle passes, also one whose time ran out or that a soft reset
 * left): its last turn is no longer waited for. */
void x2_detect_battle_end(void);

/* The hooks report while their detector is on: the turn's check arms them for the next frames. */
enum {
    X2_HOOK_GUARD,
    X2_HOOK_NO_YIELD,
    X2_HOOK_FATAL,
    X2_HOOK_NATIVE,
    X2_HOOK_FILE,
    X2_HOOK_HEAP,
    X2_HOOK_SAVE,
    X2_HOOK_COUNT
};
#define X2_HOOK_ARM_FRAMES 4u
extern uint64_t x2_detectorHookArmedUntil[X2_HOOK_COUNT];
int x2_detector_hook_armed(int hook);
/* The frame of the battle's last turn event and the side of its last turn (0 party, 1 enemies, -1 none). */
uint64_t x2_detect_battle_progress_frame(void);
int x2_detect_battle_turn_side(void);
void x2_detector_hooks_reset(void);

/* ---- For tests: one step of a detector on what it observed ----
 *
 * A step's frame is the game time of its turn in logic frames (x2_detect_game_frame). Above the logic rate the main
 * turn comes once per drawn frame, so several turns see the same logic frame: a step counts game time by the logic
 * frames that passed since its last turn, never by its turns. */

void x2_detectors_reset(void);

/* The game time of a turn in logic frames, from the clock's count of logic frames (zrt_clock_frame_count): the frames
 * of the 60 Hz mode (the configuration screen, the save and load screen, the battle's result) count no logic frame,
 * and two of their fields make one here (x2_xglRenderPaces). The checks that count game time count by it, all but
 * the battle's. */
uint64_t x2_detect_game_frame(uint64_t logic_frame);

/* A thread's wait as the script wait detector sees it each turn. */
typedef struct X2DetectWait {
    int thread;
    int image;
    int position; /* the instruction it waits in: a repeat of the same wait */
    char what[96]; /* owner.method, for the details */
} X2DetectWait;
/* counted: the frame counts as game time. */
void x2_detect_waits_step(uint64_t frame, int counted, const X2DetectWait *waits, int count);
/* Stall: native calls so far, and whether the player is asked for something. */
void x2_detect_stall_step(uint64_t frame, int in_scene, unsigned long native_calls, int player_asked, int map_id);
/* Load: in a scene, the file layer reading. */
void x2_detect_load_step(uint64_t frame, int in_scene, int reading, int map_id);
/* Battle: in a battle, the frame of its last progress and the side of its last turn. */
void x2_detect_battle_step(uint64_t frame, int in_battle, uint64_t progress_frame, int turn_side, int monster_set);
/* A heap or a table: in use against the original's limit. */
void x2_detect_limit_step(const char *name, int map_id, double used, double limit, int bytes);
/* Positions and matrix rows of an actor (kind 0) or a camera (kind 1) at a turn of logic frame frame. Returns 1 when
 * sound. */
int x2_detect_values(uint64_t frame, int kind, int index, const char *member, const float *values, int count,
                     int map_id, int positions);
void x2_detect_values_end_turn(void);
/* The fall: the player's height and the height of the last floor under the player. */
void x2_detect_fall_step(uint64_t frame, int in_control, int map_id, float height, float ground);
/* The soft lock: the presses are those of a read of the game's pad record. The record keeps a read for the turns
 * after it: the presses are handed on the first of them only, and every press handed counts. */
void x2_detect_softlock_step(uint64_t frame, int field, unsigned buttons_pressed, unsigned directions_pressed,
                             uint64_t signature);
/* The voices: how many of how many sound. */
void x2_detect_voices_step(uint64_t frame, int sounding, int total, int map_id);

#endif
