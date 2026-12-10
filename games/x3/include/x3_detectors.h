/*
 * The detectors of Episode III: checks that only read the game's records and report what looks wrong through the
 * problems hub (zohar/zdbg_problems.h), for a person testing by hand and for automated runs. Each is a
 * detector of the debug content registry (zohar/zdbg_content.h) and can be switched off there by its id;
 * none changes the game, so a run stays the same with them on or off.
 *
 * This file and port/x3_detectors.c hold the detectors that need only the script machine and the base, written
 * on the model of Episode II's. A few are fed by the game's code where the thing happens (the hooks below): those
 * report only while their detector is on, which the turn's check tells them by arming them for the next frames.
 * The others run once per main turn and read the machine (and, through a view, a little of the game).
 *
 * Registered by x3_detectors_register:
 *   x3.script.guard      a guard of the script machine fired (a division by zero, too few arguments)  hook
 *   x3.script.no_yield   a script thread ran two million instructions without yielding                hook
 *   x3.script.fatal      the script machine stopped for good (a stack over or underflow)              hook
 *   x3.missing_native    an image imports a native that no table has                                  hook
 *   x3.file.missing      a file the game asked for is not in the file system                          hook
 *   x3.heap.assert       the original's heap library found a damaged heap or an impossible request    hook
 *   x3.save.read         a saved game that the card could not give back                               hook
 *   x3.script.wait       a thread waits for the scene for a minute (a native that is not a window)
 *   x3.scene.stall       no script native was called for a minute with nobody to wait for
 *   x3.scene.load        the file layer has read for 20 s without a break
 *   x3.battle.stall      an enemy's turn has gone on for a minute (the battle tools feed its hooks)
 *   x3.limits            the original's memory and tables close to full: heaps, pools, actors, effects, voices, scripts
 *   x3.values            invalid or impossibly far positions of the actors and the cameras
 *   x3.sound.voices      every voice sounding for a second
 *
 * Steps that are ready and have no check yet, because their checks read systems that are still being ported (each
 * check calls its step once per turn with what the step names; the ids are x3.fell and x3.softlock):
 *   x3_detect_fall_step and x3_detect_softlock_step.
 */
#ifndef X3_DETECTORS_H
#define X3_DETECTORS_H

#include <stddef.h>
#include <stdint.h>

/* Registers the detectors and the watch values, once per session. */
void x3_detectors_register(void);

/* What the checks of the script machine need of the rest of the game. Every function may be null. */
typedef struct X3DetectGameView {
    /* Game time runs: the play session, no battle, not paused. Null: it always does. */
    int (*game_time_runs)(void);
    /* A script holds the place (the player is not in control): only then a quiet place is a stall. Null: yes. */
    int (*script_holds_place)(void);
    /* The number of the place, -1 outside the play session. Null: -1. */
    int (*map_id)(void);
} X3DetectGameView;
/* Gives the checks the view (the structure must stay valid), or none with a null pointer. */
void x3_detectors_set_game_view(const X3DetectGameView *view);

/* ---- Hooks of the game's code (port/x3_detector_hooks.c needs the base only) ---- */

/* A guard of the machine refused or caught something (x3_sbSlotJumpRequest). */
void x3_detect_script_guard(const char *text);
/* A thread ran X3_SCRIPT_NO_YIELD_STEPS instructions in one go; image is the debugger's image number. */
#define X3_SCRIPT_NO_YIELD_STEPS 2000000ul
void x3_detect_script_no_yield(int image, int position);
/* The machine stops for good (x3_sbFatal). */
void x3_detect_script_fatal(const char *text);
/* An image imports the native owner.method and no table has it. */
void x3_detect_native_missing(const char *owner, const char *method);
/* A read of a file that is not there. */
void x3_detect_file_missing(const char *name);
/* The original's heap library stopped on an assertion: expression, file and line. */
void x3_detect_heap_assert(const char *expression, const char *file, int line);
/* A saved game that the card could not give back: path of the save file and the bytes asked. */
void x3_detect_save_read_failed(const char *path, int size);
/* A unit's turn began (started != 0) or ended; party is 1 for a party unit, 0 for an enemy. The battle tools call it
 * where a turn begins (advanceNextUnit) and where it ends, after its commands have run (contextFinishAdvance). */
void x3_detect_battle_turn(int started, int party);
/* The battle is over (x3_battle_tools_end, which every character battle passes, also one left with a soft reset): its
 * last turn is no longer waited for. */
void x3_detect_battle_end(void);

/* The hooks report while their detector is on: the turn's check arms them for the next frames. */
enum {
    X3_HOOK_GUARD,
    X3_HOOK_NO_YIELD,
    X3_HOOK_FATAL,
    X3_HOOK_NATIVE,
    X3_HOOK_FILE,
    X3_HOOK_HEAP,
    X3_HOOK_SAVE,
    X3_HOOK_COUNT
};
#define X3_HOOK_ARM_FRAMES 4u
extern uint64_t x3_detectorHookArmedUntil[X3_HOOK_COUNT];
int x3_detector_hook_armed(int hook);
/* The frame of the battle's last turn event and the side of its last turn (0 party, 1 enemies, -1 none). */
uint64_t x3_detect_battle_progress_frame(void);
int x3_detect_battle_turn_side(void);
void x3_detector_hooks_reset(void);

/* ---- One step of a detector on what it observed (for the checks and for tests) ----
 *
 * A step's frame is the logic frame of its turn (zrt_clock_frame_count). Above the logic rate the main turn comes once
 * per drawn frame, so several turns see the same logic frame: a step counts game time by the logic frames that passed
 * since its last turn, never by its turns. */

void x3_detectors_reset(void);

/* A thread's wait as the script wait detector sees it each turn. */
typedef struct X3DetectWait {
    int thread;
    int image;
    int position; /* the instruction it waits in: a repeat of the same wait */
    char what[96]; /* owner.method, for the details */
} X3DetectWait;
/* counted: the frame counts as game time. */
void x3_detect_waits_step(uint64_t frame, int counted, const X3DetectWait *waits, int count);
/* Stall: native calls so far, and whether the player is asked for something. */
void x3_detect_stall_step(uint64_t frame, int in_scene, unsigned long native_calls, int player_asked, int map_id);
/* Load: in a scene, the file layer reading. */
void x3_detect_load_step(uint64_t frame, int in_scene, int reading, int map_id);
/* Battle: in a battle, the frame of its last progress and the side of its last turn. */
void x3_detect_battle_step(uint64_t frame, int in_battle, uint64_t progress_frame, int turn_side, int monster_set);
/* A heap or a table: in use against the original's limit. */
void x3_detect_limit_step(const char *name, int map_id, double used, double limit, int bytes);
/* Positions and matrix rows of an actor (kind 0) or a camera (kind 1) at a turn of logic frame frame. Returns 1 when
 * sound. */
int x3_detect_values(uint64_t frame, int kind, int index, const char *member, const float *values, int count,
                     int map_id, int positions);
void x3_detect_values_end_turn(void);
/* The fall: the player's height and the height of the last floor under the player. */
void x3_detect_fall_step(uint64_t frame, int in_control, int map_id, float height, float ground);
/* The soft lock: the presses are those of a read of the game's pad record. The record keeps a read for the turns
 * after it: the presses are handed on the first of them only, and every press handed counts. The signature is a hash
 * of what a person could see change: the game mixes its actors, cameras and flags into the hash that
 * x3_detect_script_signature returns for the scripts' part. */
void x3_detect_softlock_step(uint64_t frame, int field, unsigned buttons_pressed, unsigned directions_pressed,
                             uint64_t signature);
uint64_t x3_detect_script_signature(uint64_t hash);
/* The voices: how many of how many sound. */
void x3_detect_voices_step(uint64_t frame, int sounding, int total, int map_id);

#endif
