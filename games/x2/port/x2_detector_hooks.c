/* The detectors' hooks that the game's code calls where a thing happens, see x2_detectors.h. This file
 * needs only the program's base, so that any part of the game, and the tests that link a few of its
 * files, can call them. */
#include "x2_detectors.h"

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

uint64_t x2_detectorHookArmedUntil[X2_HOOK_COUNT] = {
    X2_HOOK_ARM_FRAMES + 1, X2_HOOK_ARM_FRAMES + 1, X2_HOOK_ARM_FRAMES + 1,
    X2_HOOK_ARM_FRAMES + 1, X2_HOOK_ARM_FRAMES + 1, X2_HOOK_ARM_FRAMES + 1, X2_HOOK_ARM_FRAMES + 1};

int x2_detector_hook_armed(int hook) {
    return hook >= 0 && hook < X2_HOOK_COUNT && zrt_clock_frame_count() < x2_detectorHookArmedUntil[hook];
}

#define PROBLEM(name, id, severity)                                                                                    \
    static const ZdbgProblem name = {id, severity, "x2.problem." id, "x2.problem." id ".advice", 0}

/* ---- A request that a guard refused ---- */

void x2_detect_script_guard(const char *text) {
    PROBLEM(kGuard, "x2.script.guard", ZDBG_WARNING);

    if (x2_detector_hook_armed(X2_HOOK_GUARD))
        zdbg_problem(&kGuard, "%s", text ? text : "");
}

/* ---- A script that never yields ---- */

void x2_detect_script_no_yield(int image, int position) {
    PROBLEM(kNoYield, "x2.script.no_yield", ZDBG_ERROR);

    if (!x2_detector_hook_armed(X2_HOOK_NO_YIELD))
        return;
    zlog_write(zlog_channel("x2.script"), ZLOG_ERROR,
               "a script thread has run %lu instructions in img%d from position 0x%x without letting the game go on",
               X2_SCRIPT_NO_YIELD_STEPS, image, (unsigned int)position);
    zdbg_problem(&kNoYield, "img%d: %lu instructions in one run, now at 0x%x", image, X2_SCRIPT_NO_YIELD_STEPS,
                 (unsigned int)position);
}

/* ---- The machine stops ---- */

void x2_detect_script_fatal(const char *text) {
    PROBLEM(kFatal, "x2.script.fatal", ZDBG_ERROR);

    if (x2_detector_hook_armed(X2_HOOK_FATAL))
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

void x2_detect_native_missing(const char *owner, const char *method) {
    PROBLEM(kMissing, "x2.missing_native", ZDBG_WARNING);
    char name[96];
    const char *key;

    if (sMissingList == -2)
        sMissingList = zdbg_missing_list("missing_natives");
    snprintf(name, sizeof(name), "%s.%s", owner, method);
    key = missing_key(name);
    /* The list counts a native under its name, so a method met again costs one entry. */
    if (sMissingList >= 0 && key != 0)
        zdbg_missing_note(sMissingList, key, name_of, 0);
    if (x2_detector_hook_armed(X2_HOOK_NATIVE))
        zdbg_problem(&kMissing, "%s", name);
}

/* ---- Files ---- */

void x2_detect_file_missing(const char *name) {
    PROBLEM(kFile, "x2.file.missing", ZDBG_WARNING);

    if (x2_detector_hook_armed(X2_HOOK_FILE))
        zdbg_problem(&kFile, "%s", name ? name : "?");
}

/* ---- The original's heaps ---- */

void x2_detect_heap_assert(const char *expression, const char *file, int line) {
    PROBLEM(kHeap, "x2.heap.assert", ZDBG_ERROR);

    if (x2_detector_hook_armed(X2_HOOK_HEAP))
        zdbg_problem(&kHeap, "%s (in %s at %d)", expression ? expression : "?", file ? file : "?", line);
}

/* ---- Saves ---- */

void x2_detect_save_read_failed(const char *path, int size) {
    PROBLEM(kSaveRead, "x2.save.read", ZDBG_ERROR);

    if (x2_detector_hook_armed(X2_HOOK_SAVE))
        zdbg_problem(&kSaveRead, "the save %s (%d bytes) cannot be read", path ? path : "?", size);
}

/* ---- Battles ---- */

static uint64_t sBattleProgress;
static int sBattleTurnSide = -1;

void x2_detect_battle_turn(int started, int party) {
    sBattleProgress = zrt_clock_frame_count();
    /* A turn that began is watched; one that ended leaves the battle free to wait for the person. */
    sBattleTurnSide = started ? (party ? 0 : 1) : -1;
}

/* A battle can end inside an enemy's turn, before the turn's end: a timed battle whose time runs out while an
 * enemy picks its command (battleEndChk waits only for a command being carried out), or a soft reset, which
 * leaves the battle at once. That turn would still be noted when the next battle begins, which is a battle for
 * the detector from its encounter on, before its first turn, and the time between the two battles would count
 * as a stall of the new one. */
void x2_detect_battle_end(void) {
    sBattleProgress = zrt_clock_frame_count();
    sBattleTurnSide = -1;
}

uint64_t x2_detect_battle_progress_frame(void) {
    return sBattleProgress;
}

int x2_detect_battle_turn_side(void) {
    return sBattleTurnSide;
}

void x2_detector_hooks_reset(void) {
    uint64_t until = zrt_clock_frame_count() + X2_HOOK_ARM_FRAMES + 1;
    int i;

    for (i = 0; i < X2_HOOK_COUNT; i++)
        x2_detectorHookArmedUntil[i] = until;
    sBattleProgress = 0;
    sBattleTurnSide = -1;
}
