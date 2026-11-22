/* The report of an automated run, see x2_run_report.h. */
#include "x2_run_report.h"
#include "zohar/zrt.h"

#include "x2_battle_report.h"
#include "x2_battle_tools.h"
#include "x2_boot.h"
#include "x2_frame.h"
#include "x2_script_debug.h"
#include "main/game_data.h"
#include "main/get_ladder.h"
#include "main/gr_screen.h"
#include "ov01/sb_vm.h"
#include "main/xgl_render.h"

#include "zohar/zreport.h"

#include <stdio.h>

/* The bits of gameWork.control that the report reads beyond game_data.h's. */
#define CONTROL_GAME_OVER 0x08000000
/* The bits that stop the field loop from accepting the pause button (game_data.c): 0x20 a map
 * just loaded (CONTROL_MAP_LOADED), 0x200 a cut scene (CONTROL_CFE_SCENE) and 0x10. */
#define CONTROL_PAUSE_BLOCKED 0x230

#define SCENE_LIMIT 16

typedef struct Visit {
    int map_id;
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
/* The frames in game by what the game ran: a battle or the field. */
static unsigned long framesBattle;
static unsigned long sceneEntryFrame;
/* The last frame the map showed a sign of work: a cut scene, a fade, a map change. */
static unsigned long lastBusyFrame;

static void write_section(ZreportWriter *writer, void *user);

void x2_run_report_start(const char *path) {
    const ZGameRunArgs *session = x2_frame_session();

    if (!path || reportOn || !zreport_start(path, session ? session->render : 0))
        return;
    reportOn = 1;
    x2_scene_report_enable();
    zreport_add_section("x2", write_section, 0);
}

/* The conditions under which the field loop accepts the pause button (game_data.c): the player
 * is in control of the field. */
static int field_in_control(void) {
    int ladder = x2_uwamonoLadderState.state;

    return x2_sRender.fade_update_callback == 0 && x2_gameWork.encounterReaction == -1 &&
           (x2_gameWork.control & CONTROL_PAUSE_BLOCKED) == 0 && x2_gameWork.nextMap == -1 && ladder != 2 &&
           ladder != 3 && ladder != 7 && x2_gameWork.inputDelay == 0 && x2_xglRenderGlobalFadeGet() >= 0;
}

/* The end conditions that the state of the game shows, once per frame. */
static void check_end(void) {
    if (!x2_run_report_end_asked())
        return;
    if (x2_boot_session_ends() > 0) {
        x2_scene_report_end(X2_SCENE_END_TITLE, 0, 0);
        return;
    }
    if (!sceneEntered)
        return;
    if (x2_gameWork.control & CONTROL_GAME_OVER) {
        x2_scene_report_end(X2_SCENE_END_GAME_OVER, 0, 0);
        return;
    }
    if (x2_gameWork.nextMap != -1) {
        x2_scene_report_end(X2_SCENE_END_JUMP, x2_gameWork.nextMap, x2_gameWork.entryKey);
        return;
    }
    if (visitCount > 1) {
        x2_scene_report_end(X2_SCENE_END_JUMP, visits[visitCount - 1].map_id, x2_gameWork.entryKey);
        return;
    }
    if (x2_gameWork.encounterReaction != -1) {
        x2_scene_report_end(X2_SCENE_END_BATTLE, x2_gameWork.encounterRecord, x2_gameWork.encounterTarget);
        return;
    }
    if (frames - sceneEntryFrame >= x2_scene_report_settle_frames() && field_in_control()) {
        x2_scene_report_end(X2_SCENE_END_CONTROL, 0, 0);
        return;
    }
    if ((x2_gameWork.control & CONTROL_CFE_SCENE) || x2_sRender.fade_update_callback != 0 ||
        x2_xglRenderGlobalFadeGet() < 0)
        lastBusyFrame = frames;
    if (frames - lastBusyFrame >= x2_scene_report_stall_frames())
        x2_scene_report_end(X2_SCENE_END_STALL, 0, 0);
}

/* The battle of battle=: decided the first time the field gives control. The check reads the
 * state that the logic frame left, before the render step of its picture runs (the fades step
 * there); the battle starts between two logic frames. With quit=1 the program ends when the
 * field loop has left it. */
static int battleDue;
static int battleSeen;
/* The battle started on this turn: the end is looked for from the next one. */
static int battleStartedNow;

void x2_run_report_battle_check(void) {
    if (x2_boot_in_game() && x2_boot_battle_pending() && field_in_control())
        battleDue = 1;
}

void x2_run_report_battle_start(void) {
    if (!battleDue)
        return;
    battleDue = 0;
    x2_boot_start_battle();
    battleSeen = 1;
    battleStartedNow = 1;
}

void x2_run_report_frame(void) {
    int in_game = x2_boot_in_game();

    if (battleStartedNow) {
        battleStartedNow = 0;
    } else if (battleSeen && x2_boot_battle_quit() && x2_gameWork.encounterReaction == -1) {
        battleSeen = 0;
        zrt_coop_request_exit(Z_EXIT_QUIT);
    }
    if (!reportOn)
        return;
    frames++;
    x2_scene_report_frame(in_game);
    if (!in_game) {
        check_end();
        return;
    }
    framesInGame++;
    {
        const struct SbThread *thread;
        int threads = 0, runnable = 0;

        for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
            threads++;
            runnable += ((unsigned int)thread->status & SB_THREAD_SUSPENDED) == 0;
        }
        lastThreads = threads;
        if (threads > maxThreads)
            maxThreads = threads;
        lastRunnable = runnable;
        if (runnable > maxRunnable)
            maxRunnable = runnable;
        framesRunnable += runnable > 0;
        framesBattle += x2_battle_tools_in_battle() != 0;
    }
    /* The next map is -1 from the load of a map until a request for another one. Before that
     * the session is still starting (the synopsis, the load of the first place). */
    if (!sceneEntered) {
        if (x2_gameWork.nextMap != -1)
            return;
        sceneEntered = 1;
        sceneEntryFrame = lastBusyFrame = frames;
    }
    if (visitCount == 0 || visits[visitCount - 1].map_id != x2_gameWork.mapId) {
        if (visitCount < SCENE_LIMIT) {
            visits[visitCount].map_id = x2_gameWork.mapId;
            visits[visitCount].first_frame = frames;
            visitCount++;
        }
    }
    if (visitCount > 0 && visits[visitCount - 1].map_id == x2_gameWork.mapId)
        visits[visitCount - 1].frames++;
    check_end();
}

/* ---- Writing ---- */

/* The game's members of the report, after the program's first ones (zreport.h). */
static void write_section(ZreportWriter *w, void *user) {
    int i;

    (void)user;
    zreport_uint(w, "flips", (unsigned int)x2_frame_flips());
    zreport_int(w, "scene_entered", sceneEntered);
    zreport_uint(w, "scene_entry_frame", sceneEntryFrame);
    zreport_uint(w, "frames_in_game", framesInGame);
    zreport_uint(w, "session_ends", x2_boot_session_ends());
    zreport_int(w, "final_map", x2_gameWork.mapId);
    zreport_int(w, "final_next_map", x2_gameWork.nextMap);
    zreport_int(w, "final_entry_key", x2_gameWork.entryKey);
    zreport_uint(w, "final_control", (unsigned int)x2_gameWork.control);
    /* Whether the place came with a battle script (the script image a battle links). */
    zreport_int(w, "battle_script", x2_boot_battle_script_present());
    zreport_begin_array(w, "scenes", 0);
    for (i = 0; i < visitCount; i++) {
        zreport_begin_object(w, 0, 0);
        zreport_int(w, "map_id", visits[i].map_id);
        zreport_uint(w, "first_frame", visits[i].first_frame);
        zreport_uint(w, "frames", visits[i].frames);
        zreport_end_object(w);
    }
    zreport_end_array(w);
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
    zreport_begin_object(w, "threads", 0);
    zreport_int(w, "last", lastThreads);
    zreport_int(w, "last_runnable", lastRunnable);
    zreport_int(w, "max", maxThreads);
    zreport_int(w, "max_runnable", maxRunnable);
    zreport_uint(w, "frames_runnable", framesRunnable);
    zreport_end_object(w);
    zreport_begin_object(w, "natives", 0);
    zreport_uint(w, "calls", (unsigned int)x2_script_native_calls());
    zreport_end_object(w);
    zreport_uint(w, "script_faults", x2_script_fault_count());
    /* The pacing by kind of loop: the pictures, the logic frames they counted and the display fields
     * they lasted. Whole logic frames and pieces last two fields per logic frame at every rate; the
     * 60 Hz mode one field per picture. */
    zreport_begin_object(w, "pacing", 0);
    for (i = 0; i < X2_RENDER_PACE_KINDS; i++) {
        static const char *const kinds[X2_RENDER_PACE_KINDS] = {"pieces", "whole", "field"};

        zreport_begin_object(w, kinds[i], 0);
        zreport_uint(w, "pictures", (unsigned int)x2_xglRenderPaces[i].pictures);
        zreport_uint(w, "logic_frames", (unsigned int)x2_xglRenderPaces[i].logicFrames);
        zreport_uint(w, "fields", (unsigned int)((x2_xglRenderPaces[i].fieldMillionths + 500000ull) / 1000000ull));
        zreport_end_object(w);
    }
    zreport_end_object(w);
    x2_scene_report_write_end(w, frames);
    /* The battle section, null when no battle was played. */
    x2_battle_report_write(w);
}

void x2_run_report_write(int exit_reason) {
    if (reportOn)
        zreport_write(exit_reason);
}
