/*
 * The game's detectors: checks that only read the game's records and report what looks wrong
 * through the problems hub (zohar/zdbg_problems.h), for a person testing by hand and for
 * automated runs. Each is a detector of the debug content registry (zohar/zdbg_content.h) and
 * can be switched off there by its id; none changes the game, so a run stays the same with them
 * on or off.
 *
 * Most run once per main turn of the program and read the game's records: script waits, a
 * stalled or a loading scene, the original's pools and heaps, the positions of the characters
 * and the cameras, a fall out of the place, a soft lock, the sound voices. A few are fed by the
 * game's code where the thing happens (the hooks below): those report only while their
 * detector is on, which the turn's check tells them by arming them for the next frames.
 */
#ifndef X1_DETECTORS_H
#define X1_DETECTORS_H

#include <stddef.h>
#include <stdint.h>

struct JThread;
struct JavaMethod;

/* Registers the detectors and the watch values, once per session (x1_debug_register). Also
 * puts the native hook in place, which notes the natives without a function in every session. */
void x1_detectors_register(void);
/* Puts the native hook in place on its own, for a run report started without the registration. */
void x1_detectors_hook_natives(void);

/* ---- Hooks of the game's code ---- */

/* A guard of the port refused what a script asked for (x1_script_fault). */
void x1_detect_script_guard(const char *text);

/* The interpreter counts its jumps back (the loops of the bytecode) since the last main turn.
 * Past the limit a script thread has kept the game from going on for many seconds: the
 * interpreter calls x1_detect_script_no_yield, which reports it once and starts the count
 * again. */
#define X1_SCRIPT_LOOP_JUMPS_LIMIT 20000000u
extern unsigned int x1_scriptLoopJumps;
void x1_detect_script_no_yield(const struct JThread *thread, const struct JavaMethod *method);

/* The sound driver started a note on a voice that was still sounding, or found no voice. */
void x1_detect_voice_taken(int dropped);

/* A save slot that exists could not be read. */
void x1_detect_save_read_failed(int slot, int size);

/* An event of a battle (X1_BATTLE_EVENT_* of x1_run_report.h, side a), from the battle's own
 * report call, in every session. */
void x1_detect_battle_event(int event, int a);
/* The battle is over (the end of x1_battleProc, which every battle passes, also one left with
 * the abort buttons): its last turn is no longer waited for. */
void x1_detect_battle_end(void);
/* The frame of the battle's last sign of progress (a turn, a command, an effect, a unit, the
 * settlement, its end), and the side of its last turn (0 the party, 1 the enemies, -1 none). */
uint64_t x1_detect_battle_progress_frame(void);
int x1_detect_battle_turn_side(void);

/* The hooks live in a file of their own (x1_detector_hooks.c) that needs nothing of the game,
 * so that every part of the game can call them. The turn's checks arm them here. */
enum { X1_HOOK_GUARD, X1_HOOK_NO_YIELD, X1_HOOK_NATIVE, X1_HOOK_SAVE, X1_HOOK_COUNT };
/* The hook reports before this logic frame: its detector's check moves it on each turn. */
#define X1_HOOK_ARM_FRAMES 4u
extern uint64_t x1_detectorHookArmedUntil[X1_HOOK_COUNT];
int x1_detector_hook_armed(int hook);
/* The notes that took a sounding voice or found none, so far. */
unsigned int x1_detect_voices_taken_total(void);
/* The no-yield check's start of a frame: the count of jumps and the report start again. */
void x1_detect_script_no_yield_turn(void);
void x1_detector_hooks_reset(void);

/* ---- For tests: one step of a detector on what it observed ----
 *
 * A step's frame is the logic frame of its turn (zrt_clock_frame_count). Above the logic rate the
 * main turn comes once per drawn frame, so several turns see the same logic frame: a step counts
 * game time by the logic frames that passed since its last turn, never by its turns. */

void x1_detectors_reset(void);

/* A script thread's wait as the script wait detector sees it each turn. */
typedef struct X1DetectWait {
    const void *thread;
    int wait_kind;      /* JTHREAD_WAIT_* */
    const void *target; /* what it waits for: an actor, a thread, a component */
    int parameter;
    char what[96]; /* class and method, for the details */
} X1DetectWait;
/* counted: the frame counts as game time (not paused, no movie, in the field or an event). */
void x1_detect_waits_step(uint64_t frame, int counted, const X1DetectWait *waits, int count);

/* The stalled scene: in_scene while a script holds the scene and game time runs (no menu screen
 * is open), native calls so far, and whether the player is asked for something (a window) or a
 * movie plays. */
void x1_detect_stall_step(uint64_t frame, int in_scene, unsigned long native_calls, int player_asked, int movie,
                          int event_id);
/* The loading scene: in a scene, the file layer reading, a movie playing. */
void x1_detect_load_step(uint64_t frame, int in_scene, int reading, int movie, int event_id);

/* The battle that does not go on: in a battle, the frame of its last progress and the side of
 * its last turn (x1_detect_battle_progress_frame), the battle's stage and monster set. */
void x1_detect_battle_step(uint64_t frame, int in_battle, uint64_t progress_frame, int turn_side, int stage,
                           int monster_set);

/* A heap or a pool: in use against the original's limit. */
enum { X1_HEAP_SCRIPT, X1_HEAP_WORK, X1_HEAP_COUNT };
enum { X1_POOL_ACTORS, X1_POOL_EFFECTS, X1_POOL_EFFECT_LINES, X1_POOL_PARTICLES, X1_POOL_COUNT };
void x1_detect_heap_step(int heap, double used, double limit);
void x1_detect_pool_step(int pool, int event_id, int in_use, int limit);

/* A position or a matrix row of a character (kind 0, index its slot) or a camera (kind 1, index
 * studio * 8 + camera) at a turn of logic frame frame. positions: the values are a position,
 * checked for a runaway too. Returns 1 when the values are sound. */
int x1_detect_values(uint64_t frame, int kind, int index, const char *member, const float *values, int count,
                     int event_id, int positions);
/* Called once per turn after the values of every character and camera. */
void x1_detect_values_end_turn(void);

/* The fall: whether the player is in control in the field, the player's height and the height
 * of the last floor under the player. */
void x1_detect_fall_step(uint64_t frame, int in_control, int event_id, float height, float ground);

/* The soft lock: whether the field is waiting for the player, the buttons and the directions
 * newly pressed in a read of the game's pad record, and a signature of everything that moves or
 * changes. The record keeps a read for the turns after it: the presses are handed on the first of
 * them only, and every press handed counts. */
void x1_detect_softlock_step(uint64_t frame, int field, unsigned buttons_pressed, unsigned directions_pressed,
                             uint64_t signature);

/* The sound voices: the voices taken so far (x1_detect_voice_taken), and the frame. */
void x1_detect_voices_step(uint64_t frame);

#endif
