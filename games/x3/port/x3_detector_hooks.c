/* The detectors' hooks that the game's code calls where a thing happens, see x3_detectors.h. This file
 * needs only the program's base, so that any part of the game, and the tests that link a few of its
 * files, can call them. */
#include "x3_detectors.h"

#include "zohar/zdbg_problems.h"
#include "zohar/zdbg_stand_in.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <string.h>

/* ---- Arming ----
 *
 * The registry runs a detector's check only while the detector is on. The check of a detector fed by a
 * hook arms it for the next few frames; the hook reports only while it is armed. A detector switched
 * off is no longer armed after those frames, and a hook that runs while the main turn cannot come (a
 * script that never yields) stays armed, since the frame count does not move either. Before the first
 * turn every hook is armed. */

uint64_t x3_detectorHookArmedUntil[X3_HOOK_COUNT] = {
    X3_HOOK_ARM_FRAMES + 1, X3_HOOK_ARM_FRAMES + 1, X3_HOOK_ARM_FRAMES + 1,
    X3_HOOK_ARM_FRAMES + 1, X3_HOOK_ARM_FRAMES + 1, X3_HOOK_ARM_FRAMES + 1, X3_HOOK_ARM_FRAMES + 1};

int x3_detector_hook_armed(int hook) {
    return hook >= 0 && hook < X3_HOOK_COUNT && zrt_clock_frame_count() < x3_detectorHookArmedUntil[hook];
}

#define PROBLEM(name, id, severity)                                                                                    \
    static const ZdbgProblem name = {id, severity, "x3.problem." id, "x3.problem." id ".advice", 0}

/* ---- A request that a guard refused ---- */

void x3_detect_script_guard(const char *text) {
    PROBLEM(kGuard, "x3.script.guard", ZDBG_WARNING);

    if (x3_detector_hook_armed(X3_HOOK_GUARD))
        zdbg_problem(&kGuard, "%s", text ? text : "");
}

/* ---- A script that never yields ---- */

void x3_detect_script_no_yield(int image, int position) {
    PROBLEM(kNoYield, "x3.script.no_yield", ZDBG_ERROR);

    if (!x3_detector_hook_armed(X3_HOOK_NO_YIELD))
        return;
    zlog_write(zlog_channel("x3.script"), ZLOG_ERROR,
               "a script thread has run %lu instructions in img%d from position 0x%x without letting the game go on",
               X3_SCRIPT_NO_YIELD_STEPS, image, (unsigned int)position);
    zdbg_problem(&kNoYield, "img%d: %lu instructions in one run, now at 0x%x", image, X3_SCRIPT_NO_YIELD_STEPS,
                 (unsigned int)position);
}

/* ---- The machine stops ---- */

void x3_detect_script_fatal(const char *text) {
    PROBLEM(kFatal, "x3.script.fatal", ZDBG_ERROR);

    if (x3_detector_hook_armed(X3_HOOK_FATAL))
        zdbg_problem(&kFatal, "%s", text ? text : "");
}

/* ---- Natives without a function ---- */

static int sMissingList = -2;
#define MISSING_NAMES 256
static char sMissingNames[MISSING_NAMES][96];
static int sMissingNameCount;

static bool name_of(const void *key, char *out, size_t size, void *user) {
    (void)user;
    snprintf(out, size, "%s", (const char *)key);
    return true;
}

/* The key of a missing native for the list: its name kept in a table, so that the same native always has the same
 * key. Null when the table is full. */
static const char *missing_key(const char *name) {
    int i;

    for (i = 0; i < sMissingNameCount; i++) {
        if (strcmp(sMissingNames[i], name) == 0)
            return sMissingNames[i];
    }
    if (sMissingNameCount >= MISSING_NAMES)
        return 0;
    snprintf(sMissingNames[sMissingNameCount], sizeof(sMissingNames[0]), "%s", name);
    return sMissingNames[sMissingNameCount++];
}

void x3_detect_native_missing(const char *owner, const char *method) {
    PROBLEM(kMissing, "x3.missing_native", ZDBG_WARNING);
    char name[96];
    const char *key;

    if (sMissingList == -2)
        sMissingList = zdbg_missing_list("missing_natives");
    snprintf(name, sizeof(name), "%s.%s", owner, method);
    key = missing_key(name);
    /* The list counts a native under its name, so a method met again costs one entry. */
    if (sMissingList >= 0 && key != 0)
        zdbg_missing_note(sMissingList, key, name_of, 0);
    if (x3_detector_hook_armed(X3_HOOK_NATIVE))
        zdbg_problem(&kMissing, "%s", name);
}

/* ---- Files ---- */

void x3_detect_file_missing(const char *name) {
    PROBLEM(kFile, "x3.file.missing", ZDBG_WARNING);

    if (x3_detector_hook_armed(X3_HOOK_FILE))
        zdbg_problem(&kFile, "%s", name ? name : "?");
}

/* ---- The original's heaps ---- */

void x3_detect_heap_assert(const char *expression, const char *file, int line) {
    PROBLEM(kHeap, "x3.heap.assert", ZDBG_ERROR);

    if (x3_detector_hook_armed(X3_HOOK_HEAP))
        zdbg_problem(&kHeap, "%s (in %s at %d)", expression ? expression : "?", file ? file : "?", line);
}

/* ---- Saves ---- */

void x3_detect_save_read_failed(const char *path, int size) {
    PROBLEM(kSaveRead, "x3.save.read", ZDBG_ERROR);

    if (x3_detector_hook_armed(X3_HOOK_SAVE))
        zdbg_problem(&kSaveRead, "the save %s (%d bytes) cannot be read", path ? path : "?", size);
}

/* ---- Battles ---- */

static uint64_t sBattleProgress;
static int sBattleTurnSide = -1;

void x3_detect_battle_turn(int started, int party) {
    sBattleProgress = zrt_clock_frame_count();
    /* A turn that began is watched; one that ended leaves the battle free to wait for the person. */
    sBattleTurnSide = started ? (party ? 0 : 1) : -1;
}

/* A battle can end inside an enemy's turn, before the turn's end (a soft reset leaves the battle at once). That turn
 * would still be noted when the next battle begins, which is a battle for the detector from its set-up on, before its
 * first turn, and the time between the two battles would count as a stall of the new one. */
void x3_detect_battle_end(void) {
    sBattleProgress = zrt_clock_frame_count();
    sBattleTurnSide = -1;
}

uint64_t x3_detect_battle_progress_frame(void) {
    return sBattleProgress;
}

int x3_detect_battle_turn_side(void) {
    return sBattleTurnSide;
}

void x3_detector_hooks_reset(void) {
    uint64_t until = zrt_clock_frame_count() + X3_HOOK_ARM_FRAMES + 1;
    int i;

    for (i = 0; i < X3_HOOK_COUNT; i++)
        x3_detectorHookArmedUntil[i] = until;
    sBattleProgress = 0;
    sBattleTurnSide = -1;
}
