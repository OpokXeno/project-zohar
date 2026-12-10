/* The detectors' hooks that the game's code calls where a thing happens, see x1_detectors.h.
 * This file needs only the program's base, so that any part of the game, and the tests that
 * link a few of its files, can call them. */
#include "x1_detectors.h"

#include "shared.h"
#include "x1_run_report.h"

#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

/* ---- Arming ----
 *
 * The registry runs a detector's check only while the detector is on. The check of a detector
 * fed by a hook arms it for the next few frames; the hook reports only while it is armed. A
 * detector switched off is no longer armed after those frames, and a hook that runs while the
 * main turn cannot come (a script that never yields) stays armed, since the frame count does
 * not move either. Before the first turn every hook is armed. */

uint64_t x1_detectorHookArmedUntil[X1_HOOK_COUNT] = {X1_HOOK_ARM_FRAMES + 1, X1_HOOK_ARM_FRAMES + 1,
                                                     X1_HOOK_ARM_FRAMES + 1, X1_HOOK_ARM_FRAMES + 1};

int x1_detector_hook_armed(int hook) {
    return hook >= 0 && hook < X1_HOOK_COUNT && zrt_clock_frame_count() < x1_detectorHookArmedUntil[hook];
}

/* ---- A request that a guard refused ---- */

void x1_detect_script_guard(const char *text) {
    static const ZdbgProblem kGuard = {"x1.script.guard", ZDBG_WARNING, "x1.problem.x1.script.guard",
                                       "x1.problem.x1.script.guard.advice", 0};

    if (x1_detector_hook_armed(X1_HOOK_GUARD))
        zdbg_problem(&kGuard, "%s", text ? text : "");
}

/* ---- A script that never yields ---- */

unsigned int x1_scriptLoopJumps;
static int sNoYieldReported;

static const char *method_part(const JavaMethod *method, int owner) {
    const SceneString *name;

    if (method == 0)
        return "?";
    name = owner ? (method->owner != 0 ? method->owner->name : 0) : method->name;
    return name != 0 && name->bytes != 0 ? name->bytes : "?";
}

void x1_detect_script_no_yield(const struct JThread *thread, const JavaMethod *method) {
    static const ZdbgProblem kNoYield = {"x1.script.no_yield", ZDBG_ERROR, "x1.problem.x1.script.no_yield",
                                         "x1.problem.x1.script.no_yield.advice", 0};

    (void)thread;
    x1_scriptLoopJumps = 0;
    if (!x1_detector_hook_armed(X1_HOOK_NO_YIELD) || sNoYieldReported)
        return;
    sNoYieldReported = 1;
    zlog_write(zlog_channel("x1.script"), ZLOG_ERROR,
               "a script thread has run %u loops in %s.%s without letting the game go on", X1_SCRIPT_LOOP_JUMPS_LIMIT,
               method_part(method, 1), method_part(method, 0));
    zdbg_problem(&kNoYield, "%s.%s: %u jumps back within one frame", method_part(method, 1), method_part(method, 0),
                 X1_SCRIPT_LOOP_JUMPS_LIMIT);
}

void x1_detect_script_no_yield_turn(void) {
    x1_scriptLoopJumps = 0;
    sNoYieldReported = 0;
}

/* ---- Sound voices ---- */

/* Counted where the driver runs, read at the main turn: like the driver's own key-on count
 * (x1_sound_hw_keyed_voices), a count that is a note late at times does no harm. */
static unsigned int sVoicesTaken;

void x1_detect_voice_taken(int dropped) {
    (void)dropped;
    sVoicesTaken++;
}

unsigned int x1_detect_voices_taken_total(void) {
    return sVoicesTaken;
}

/* ---- Saves ---- */

void x1_detect_save_read_failed(int slot, int size) {
    static const ZdbgProblem kSaveRead = {"x1.save.read", ZDBG_ERROR, "x1.problem.x1.save.read",
                                          "x1.problem.x1.save.read.advice", 0};

    if (x1_detector_hook_armed(X1_HOOK_SAVE))
        zdbg_problem(&kSaveRead, "the save of slot %d (%d bytes) cannot be read", slot, size);
}

/* ---- Battles ---- */

static uint64_t sBattleProgress;
static int sBattleTurnSide = -1;

void x1_detect_battle_event(int event, int a) {
    if (event == X1_BATTLE_EVENT_UNIT || event == X1_BATTLE_EVENT_TURN || event == X1_BATTLE_EVENT_COMMAND ||
        event == X1_BATTLE_EVENT_EFFECT || event == X1_BATTLE_EVENT_SETTLEMENT) {
        sBattleProgress = zrt_clock_frame_count();
        if (event == X1_BATTLE_EVENT_TURN)
            sBattleTurnSide = a != 0;
        else if (event == X1_BATTLE_EVENT_UNIT || event == X1_BATTLE_EVENT_SETTLEMENT)
            sBattleTurnSide = -1;
    }
}

/* Only a settlement or the units of the next battle put the turn back to none, and a battle that
 * the enemies win in their own turn has no settlement. Its enemy turn would still be noted when
 * the next battle begins, which is a battle for the detector from its first frame on, before its
 * units come, and the time between the two battles would count as a stall of the new one. */
void x1_detect_battle_end(void) {
    sBattleProgress = zrt_clock_frame_count();
    sBattleTurnSide = -1;
}

uint64_t x1_detect_battle_progress_frame(void) {
    return sBattleProgress;
}

int x1_detect_battle_turn_side(void) {
    return sBattleTurnSide;
}

void x1_detector_hooks_reset(void) {
    uint64_t until = zrt_clock_frame_count() + X1_HOOK_ARM_FRAMES + 1;
    int i;

    for (i = 0; i < X1_HOOK_COUNT; i++)
        x1_detectorHookArmedUntil[i] = until;
    x1_scriptLoopJumps = 0;
    sNoYieldReported = 0;
    sVoicesTaken = 0;
    sBattleProgress = 0;
    sBattleTurnSide = -1;
}
