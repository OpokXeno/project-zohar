/* The report of an automated run, see x3_run_report.h. */
#include "x3_run_report.h"
#include "zohar/zrt.h"

#include "x3_autosave.h"
#include "x3_battle_report.h"
#include "x3_boot.h"
#include "x3_frame.h"
#include "main/gameLoop.h"
#include "main/gameScene.h"
#include "main/sb_vm.h"
#include "main/xgl_render.h"

#include "zohar/zreport.h"

#include <stdio.h>

/* The step stack's top routine (see x3_autosave.c). Weak: without it the battle is told by loop flag 0x10000 alone and
 * the report leaves out its frames by mode. */
__attribute__((weak)) GameRoutine x3_gameRoutineCurrent(void);
/* Script machine counters (x3_script_debug.h). Weak: tests without the debugger omit them cleanly. */
__attribute__((weak)) unsigned long x3_script_native_calls(void);
__attribute__((weak)) unsigned int x3_script_fault_count(void);
/* The script machine's threads (main/sb_vm.c). */
struct SbThread *x3_sbThreadTableGet(void);
/* Frames left of the cross fade or wipe (fixed slot 1) and of the global fade (fixed slot 2) (main/filter.c). */
int x3_slotTransitionFramesLeft(void);
int x3_slotGlobalFadeFramesLeft(void);

/* The thread table's size and the suspended bit of a thread's status, which main/sb_vm.c defines for itself (its header
 * has the types only). */
#ifndef SB_THREAD_COUNT
#define SB_THREAD_COUNT 32
#endif
#ifndef SB_THREAD_SUSPENDED
#define SB_THREAD_SUSPENDED 0x80000000
#endif

/* The loop flags that the report reads beyond gameLoop.h's: a place is loading (cleared when its load ends), a battle is
 * requested by a script. */
#define LOOP_FLAG_LOADING 0x1
#define LOOP_FLAG_BATTLE_REQUEST 0x10000
/* The player unit's model flag that tells that the player takes the pad (main/gameScene.c x3_gameMainPlayStep). */
#define MODEL_PLAYER_CONTROLLED 0x400000

#define SCENE_LIMIT 16

typedef struct Visit {
    int place;
    unsigned long first_frame, frames;
} Visit;

static int reportOn;
static unsigned long frames, framesInGame;
static Visit visits[SCENE_LIMIT];
static int visitCount;
static int sceneEntered;
/* The script machine's threads in use at the last frame and the most at once. */
static int lastThreads, maxThreads;
/* The threads that were not waiting at the last frame, the most at once, and the frames with one. */
static int lastRunnable, maxRunnable;
static unsigned long framesRunnable;
/* The frames in game by what the game ran: a battle's steps or the field. */
static unsigned long framesBattle;
static unsigned long sceneEntryFrame;
/* The last frame the place showed a sign of work: an event, a fade, a place change. */
static unsigned long lastBusyFrame;

static void write_section(ZreportWriter *writer, void *user);

void x3_run_report_start(const char *path) {
    const ZGameRunArgs *session = x3_frame_session();

    if (!path || reportOn || !zreport_start(path, session ? session->render : 0))
        return;
    reportOn = 1;
    x3_scene_report_enable();
    zreport_add_section("x3", write_section, 0);
}

/* A battle's steps run (the request of a contact battle or a script's, the place script's suspension, the battle). */
static int battle_running(void) {
    GameRoutine routine = x3_gameRoutineCurrent ? x3_gameRoutineCurrent() : 0;

    if (GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_BATTLE_REQUEST)
        return 1;
    return routine == x3_gameRequestContactBattle || routine == x3_gameRequestScriptedBattle ||
           routine == x3_gameRunBattle || routine == x3_gameSuspendPlaceScript ||
           routine == x3_gameActorSetupStep;
}

/* The fades of the filters or the global fade hold the picture. */
static int fading(void) {
    return x3_slotTransitionFramesLeft() != 0 || x3_slotGlobalFadeFramesLeft() != 0 || x3_xglRenderGlobalFadeValueGet() < 0;
}

/* The place is loaded and no place change is pending: the place's own play has begun. */
static int place_ready(void) {
    const int flags = GAME_LOOP_BLOCK->loopFlags;

    return (flags & LOOP_FLAG_SCENE_ENABLED) && !(flags & (LOOP_FLAG_SLOT_CHANGE_PENDING | LOOP_FLAG_LOADING));
}

/* The end conditions that the state of the game shows, once per frame. */
static void check_end(void) {
    const unsigned int flags = (unsigned int)GAME_LOOP_BLOCK->loopFlags;
    const RgDispModel *player;

    if (!x3_run_report_end_asked())
        return;
    if (x3_boot_session_ends() > 0) {
        x3_scene_report_end(X3_SCENE_END_TITLE, 0, 0);
        return;
    }
    if (!sceneEntered)
        return;
    if (flags & LOOP_FLAG_ABORT) {
        x3_scene_report_end(X3_SCENE_END_ABORT, 0, 0);
        return;
    }
    if (flags & LOOP_FLAG_SLOT_CHANGE_PENDING) {
        x3_scene_report_end(X3_SCENE_END_JUMP, GAME_LOOP_BLOCK->placeNumber, (s16)GAME_LOOP_BLOCK->entryMarker);
        return;
    }
    if (visitCount > 1) {
        x3_scene_report_end(X3_SCENE_END_JUMP, visits[visitCount - 1].place, (s16)GAME_LOOP_BLOCK->entryMarker);
        return;
    }
    if (battle_running()) {
        x3_scene_report_end(X3_SCENE_END_BATTLE, GAME_LOOP_BLOCK->param160, GAME_LOOP_BLOCK->effectMode);
        return;
    }
    if (frames - sceneEntryFrame >= x3_scene_report_settle_frames() && x3_autosave_wait_reason() == 0) {
        x3_scene_report_end(X3_SCENE_END_CONTROL, 0, 0);
        return;
    }
    player = x3_RgDispModelFindByKey(0);
    if (fading() || !place_ready() ||
        (player ? (!(player->modelFlags & MODEL_PLAYER_CONTROLLED) || player->block.player.mode != 0)
                : lastRunnable > 0))
        lastBusyFrame = frames;
    if (frames - lastBusyFrame >= x3_scene_report_stall_frames())
        x3_scene_report_end(X3_SCENE_END_STALL, 0, 0);
}

void x3_run_report_frame(void) {
    int in_game = x3_boot_in_game();

    if (!reportOn)
        return;
    frames++;
    x3_scene_report_frame(in_game);
    if (!in_game) {
        check_end();
        return;
    }
    framesInGame++;
    {
        const SbThread *table = x3_sbThreadTableGet();
        int threads = 0, runnable = 0, i;

        for (i = 0; i < SB_THREAD_COUNT; i++) {
            if (table[i].image == 0)
                continue;
            threads++;
            runnable += ((unsigned int)table[i].status & SB_THREAD_SUSPENDED) == 0;
        }
        lastThreads = threads;
        if (threads > maxThreads)
            maxThreads = threads;
        lastRunnable = runnable;
        if (runnable > maxRunnable)
            maxRunnable = runnable;
        framesRunnable += runnable > 0;
        framesBattle += battle_running() != 0;
    }
    /* The place is entered when its load has ended and none is pending. Before that the session is still
     * starting (the synopsis, the load of the first place). */
    if (!sceneEntered) {
        if (!place_ready())
            return;
        sceneEntered = 1;
        sceneEntryFrame = lastBusyFrame = frames;
    }
    if (place_ready() && (visitCount == 0 || visits[visitCount - 1].place != GAME_LOOP_BLOCK->placeNumber)) {
        if (visitCount < SCENE_LIMIT) {
            visits[visitCount].place = GAME_LOOP_BLOCK->placeNumber;
            visits[visitCount].first_frame = frames;
            visitCount++;
        }
    }
    if (visitCount > 0 && visits[visitCount - 1].place == GAME_LOOP_BLOCK->placeNumber)
        visits[visitCount - 1].frames++;
    check_end();
}

/* ---- Writing ---- */

/* The game's members of the report, after the program's first ones (zreport.h). */
static void write_section(ZreportWriter *w, void *user) {
    int i;

    (void)user;
    zreport_uint(w, "flips", (unsigned int)x3_frame_flips());
    zreport_int(w, "scene_entered", sceneEntered);
    zreport_uint(w, "scene_entry_frame", sceneEntryFrame);
    zreport_uint(w, "frames_in_game", framesInGame);
    zreport_uint(w, "session_ends", x3_boot_session_ends());
    zreport_int(w, "final_place", GAME_LOOP_BLOCK->placeNumber);
    zreport_int(w, "final_previous_place", GAME_LOOP_BLOCK->previousPlaceNumber);
    zreport_int(w, "final_entry_marker", (s16)GAME_LOOP_BLOCK->entryMarker);
    zreport_uint(w, "final_loop_flags", (unsigned int)GAME_LOOP_BLOCK->loopFlags);
    zreport_uint(w, "final_sub_flags", (unsigned int)GAME_LOOP_BLOCK->subFlags);
    zreport_int(w, "battle_script", GAME_LOOP_BLOCK->pendingHandle != 0);
    zreport_begin_array(w, "scenes", 0);
    for (i = 0; i < visitCount; i++) {
        zreport_begin_object(w, 0, 0);
        zreport_int(w, "place", visits[i].place);
        zreport_uint(w, "first_frame", visits[i].first_frame);
        zreport_uint(w, "frames", visits[i].frames);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    /* Without the step stack's accessor a battle is told by one loop flag only, and the split would mislead. */
    if (x3_gameRoutineCurrent) {
        zreport_begin_array(w, "frames_by_mode", 0);
        zreport_begin_object(w, 0, 0);
        zreport_string(w, "mode", "field");
        zreport_uint(w, "frames", framesInGame - framesBattle);
        zreport_end_object(w);
        zreport_begin_object(w, 0, 0);
        zreport_string(w, "mode", "battle");
        zreport_uint(w, "frames", framesBattle);
        zreport_end_object(w);
        zreport_end_array(w);
    }
    zreport_begin_object(w, "threads", 0);
    zreport_int(w, "last", lastThreads);
    zreport_int(w, "last_runnable", lastRunnable);
    zreport_int(w, "max", maxThreads);
    zreport_int(w, "max_runnable", maxRunnable);
    zreport_uint(w, "frames_runnable", framesRunnable);
    zreport_end_object(w);
    if (x3_script_native_calls) {
        zreport_begin_object(w, "natives", 0);
        zreport_uint(w, "calls", (unsigned int)x3_script_native_calls());
        zreport_end_object(w);
    }
    if (x3_script_fault_count)
        zreport_uint(w, "script_faults", x3_script_fault_count());
    /* The pacing by kind of loop: the pictures, the logic frames they counted and the display fields they
     * lasted. Whole logic frames and pieces last two fields per logic frame at every rate. */
    zreport_begin_object(w, "pacing", 0);
    for (i = 0; i < X3_RENDER_PACE_KINDS; i++) {
        static const char *const kinds[X3_RENDER_PACE_KINDS] = {"pieces", "whole"};

        zreport_begin_object(w, kinds[i], 0);
        zreport_uint(w, "pictures", (unsigned int)x3_xglRenderPaces[i].pictures);
        zreport_uint(w, "logic_frames", (unsigned int)x3_xglRenderPaces[i].logicFrames);
        zreport_uint(w, "fields", (unsigned int)((x3_xglRenderPaces[i].fieldMillionths + 500000ull) / 1000000ull));
        zreport_end_object(w);
    }
    zreport_end_object(w);
    x3_scene_report_write_end(w, frames);
    x3_battle_report_write(w);
}

void x3_run_report_write(int exit_reason) {
    if (reportOn)
        zreport_write(exit_reason);
}
