/* The report of an automated run, see x1_run_report.h. */
#include "x1_run_report.h"

#include "x1_boot.h"
#include "x1_effect.h"
#include "x1_frame.h"
#include "x1_movie.h"
#include "x1_sound_hw.h"
#include "x1_script_debug.h"
#include "x1_script_mem.h"
#include "main/find_native_method.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/init_vm.h"
#include "main/jni.h"
#include "main/runtime.h"
#include "main/script.h"

#include "zohar/zdbg_stand_in.h"
#include "zohar/zreport.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- The counters of a reported run ---- */

#define SCENE_LIMIT 16
#define SCRIPT_LIMIT 16

typedef struct Visit {
    int event_id;
    unsigned long first_frame, frames;
} Visit;

static int reportOn;
static int missingNatives = -1; /* the report's list of the natives without a function */
static unsigned long nativeCalls, nativeCallsMissing;
static VMNativeHook nextHook;

static unsigned long frames;
static unsigned long framesByKind[9];
static unsigned long framesRunnable, framesScene;
static int maxRunnable, maxThreads;
static int lastThreads, lastRunnable, lastFaulted;
static unsigned long nativeCallsAtFrame[2]; /* calls up to the frame 100 frames before the last, and its frame */
static Visit visits[SCENE_LIMIT];
static int visitCount;
static char scripts[SCRIPT_LIMIT][48];
static int scriptCount;
static unsigned long sceneEntryFrame;
static int sceneEntered;

/* ---- The scene section and the end of the event ---- */

#define NATIVE_NAME 96

static unsigned long windowsCreated, windowPrints, menusCreated;
static char lastNative[NATIVE_NAME];
static unsigned long lastNativeFrame;
/* The last frame the scene did something: a native call, or a full-screen movie playing (a
 * scene's resource script plays its movies one after the other before it starts a script). */
static unsigned long lastBusyFrame;
static unsigned long effectsStarted;
static int effectSchedulers, effectSchedulersMax;

/* The name of a script native, for the stand-ins and the missing natives (zdbg_stand_in.h). */
static bool native_name(const void *method, char *out, size_t size, void *user) {
    (void)user;
    return x1_nativeMethodName((JavaMethod *)method, out, (int)size) != 0;
}

static const void *current_native(void *user) {
    (void)user;
    return x1_currentNativeMethod();
}

/* The report's phase "battle": the battle entry's battle runs. */
static bool battle_phase(void *user) {
    (void)user;
    return x1_battle_report_active() != 0;
}

/* What a script native means for the scene section and the end of the event. Returns 1 when
 * the native must not run (the run ends at it). */
static int note_native(JavaMethod *method, const VMSlot *arguments) {
    char name[NATIVE_NAME];

    if (!x1_nativeMethodName(method, name, sizeof(name)))
        snprintf(name, sizeof(name), "?");
    memcpy(lastNative, name, sizeof(lastNative));
    lastNativeFrame = lastBusyFrame = frames;
    if (strncmp(name, "Java_xeno_util_Window_create_", 29) == 0)
        windowsCreated++;
    else if (strncmp(name, "Java_xeno_util_Window_print_", 28) == 0)
        windowPrints++;
    else if (strncmp(name, "Java_xeno_util_Menu_create_", 27) == 0)
        menusCreated++;
    else if (x1_run_report_end_asked() && strncmp(name, "Java_xeno_util_Runtime_execBattle_", 34) == 0) {
        x1_scene_report_end(X1_SCENE_END_BATTLE, arguments[0].i, arguments[1].i);
        return 1;
    } else if (x1_run_report_end_asked() && strncmp(name, "Java_xeno_util_Runtime_minigameExec_", 36) == 0) {
        x1_scene_report_end(X1_SCENE_END_MINIGAME, arguments[0].i, 0);
        return 1;
    }
    return 0;
}

/* The end conditions that the state of the game shows, once per frame. */
static void check_end(void) {
    int destination, entrance;

    if (!x1_run_report_end_asked())
        return;
    if (x1_boot_session_ends() > 0) {
        x1_scene_report_end(X1_SCENE_END_TITLE, 0, 0);
        return;
    }
    if (!sceneEntered)
        return;
    if (x1_GameLoopState.flags & GAME_FLAG_GAME_OVER) {
        x1_scene_report_end(X1_SCENE_END_GAME_OVER, 0, 0);
        return;
    }
    if (x1_RuntimeJumpPending(&destination, &entrance)) {
        x1_scene_report_end(X1_SCENE_END_JUMP, destination & ~0xF0000, entrance);
        return;
    }
    if (visitCount > 1) {
        x1_scene_report_end(X1_SCENE_END_JUMP, visits[visitCount - 1].event_id, x1_GameLoopState.entrance);
        return;
    }
    if (x1_GameLoopState.kind == GAME_MODE_CF_MAIN && x1_GameLoopState.event_sub_id != 0) {
        x1_scene_report_end(X1_SCENE_END_FIELD_BATTLE, x1_GameLoopState.encount.map_number,
                            x1_GameLoopState.encount.monster_set_number);
        return;
    }
    if (x1_movie_stream_open())
        lastBusyFrame = frames;
    if (frames - lastBusyFrame >= x1_scene_report_stall_frames())
        x1_scene_report_end(X1_SCENE_END_STALL, 0, 0);
}

static int native_hook(JThread *thread, JavaMethod *method, VMSlot *arguments, VMSlot *result, int bound) {
    nativeCalls++;
    if (note_native(method, arguments))
        return 1;
    if (!bound) {
        nativeCallsMissing++;
        /* A method of a script that was loaded again has a new record with the same name: the
         * list counts it under that name. */
        zdbg_missing_note(missingNatives, method, native_name, 0);
    }
    return nextHook ? nextHook(thread, method, arguments, result, bound) : 0;
}

static void write_section(ZreportWriter *writer, void *user);

void x1_run_report_start(const char *path) {
    const ZGameRunArgs *session = x1_frame_session();

    if (!path || reportOn || !zreport_start(path, session ? session->render : 0))
        return;
    reportOn = 1;
    x1_scene_report_enable();
    zreport_add_section("x1", write_section, 0);
    zreport_set_phase("battle", battle_phase, 0);
    /* The notes of the parts of the game that the port leaves out are kept with the warnings. */
    zreport_keep_info_containing("not ported");
    zdbg_stand_in_set_context("natives", current_native, native_name, 0);
    missingNatives = zdbg_missing_list("missing_natives");
    nextHook = x1_setNativeHook(native_hook);
}

static void note_script(const char *name) {
    int i;

    if (!name || !*name)
        return;
    for (i = 0; i < scriptCount; i++) {
        if (strcmp(scripts[i], name) == 0)
            return;
    }
    if (scriptCount < SCRIPT_LIMIT)
        snprintf(scripts[scriptCount++], sizeof(scripts[0]), "%s", name);
}

void x1_run_report_frame(void) {
    const JThread *thread;
    X1ScriptSlotInfo slot;
    int threads = 0, runnable = 0, faulted = 0;
    int kind = x1_GameLoopState.kind;
    int in_game = x1_GameLoopState.scheduler != 0;

    if (!reportOn)
        return;
    frames++;
    x1_battle_report_frame();
    if (frames % 100 == 0) {
        nativeCallsAtFrame[0] = nativeCalls;
        nativeCallsAtFrame[1] = frames;
    }
    x1_scene_report_frame(in_game);
    if (!in_game) {
        check_end();
        return;
    }
    if (!sceneEntered) {
        sceneEntered = 1;
        sceneEntryFrame = frames;
    }
    framesScene++;
    if (kind >= 0 && kind < 9)
        framesByKind[kind]++;
    for (thread = x1_script_debug_first_thread(); thread != 0; thread = x1_script_debug_next_thread(thread)) {
        threads++;
        if (thread->flags & JTHREAD_FLAG_FAULTED)
            faulted++;
        else if ((thread->flags & JTHREAD_FLAG_RUNNABLE) && thread->kind != 0)
            runnable++;
    }
    lastThreads = threads;
    lastRunnable = runnable;
    lastFaulted = faulted;
    if (runnable > 0)
        framesRunnable++;
    if (runnable > maxRunnable)
        maxRunnable = runnable;
    if (threads > maxThreads)
        maxThreads = threads;
    if (visitCount == 0 || visits[visitCount - 1].event_id != x1_GameLoopState.current_event_id) {
        if (visitCount < SCENE_LIMIT) {
            visits[visitCount].event_id = x1_GameLoopState.current_event_id;
            visits[visitCount].first_frame = frames;
            visitCount++;
        }
    }
    if (visitCount > 0 && visits[visitCount - 1].event_id == x1_GameLoopState.current_event_id)
        visits[visitCount - 1].frames++;
    x1_SCRIPT_getSlot(0, &slot);
    note_script(slot.active);
    {
        X1EffectCounts effects;

        x1_sefGetCounts(&effects);
        if (effects.schedulers > effectSchedulers)
            effectsStarted += (unsigned long)(effects.schedulers - effectSchedulers);
        effectSchedulers = effects.schedulers;
        if (effectSchedulers > effectSchedulersMax)
            effectSchedulersMax = effectSchedulers;
    }
    check_end();
}

/* ---- Writing ---- */

/* The game's members of the report, after the program's first ones (zreport.h). */
static void write_section(ZreportWriter *w, void *user) {
    X1ScriptSlotInfo slot;
    int i;

    (void)user;
    x1_SCRIPT_getSlot(0, &slot);
    zreport_uint(w, "flips", (unsigned int)x1_frame_flips());
    zreport_int(w, "scene_entered", sceneEntered);
    zreport_uint(w, "scene_entry_frame", sceneEntryFrame);
    zreport_uint(w, "frames_in_game", framesScene);
    zreport_uint(w, "session_ends", x1_boot_session_ends());
    zreport_begin_array(w, "frames_by_mode", 0);
    for (i = 0; i < 9; i++)
        zreport_uint(w, 0, framesByKind[i]);
    zreport_end_array(w);
    zreport_int(w, "final_mode", x1_GameLoopState.kind);
    zreport_int(w, "final_event_id", x1_GameLoopState.current_event_id);
    zreport_string(w, "final_script", slot.active ? slot.active : "");
    zreport_int(w, "final_script_kind", slot.active ? slot.skip_count : -1);
    zreport_begin_array(w, "scripts", 0);
    for (i = 0; i < scriptCount; i++)
        zreport_string(w, 0, scripts[i]);
    zreport_end_array(w);
    zreport_begin_array(w, "scenes", 0);
    for (i = 0; i < visitCount; i++) {
        zreport_begin_object(w, 0, 0);
        zreport_int(w, "event_id", visits[i].event_id);
        zreport_uint(w, "first_frame", visits[i].first_frame);
        zreport_uint(w, "frames", visits[i].frames);
        zreport_end_object(w);
    }
    zreport_end_array(w);
    zreport_begin_object(w, "threads", 0);
    zreport_int(w, "last", lastThreads);
    zreport_int(w, "last_runnable", lastRunnable);
    zreport_int(w, "last_faulted", lastFaulted);
    zreport_int(w, "max", maxThreads);
    zreport_int(w, "max_runnable", maxRunnable);
    zreport_uint(w, "frames_runnable", framesRunnable);
    zreport_end_object(w);
    zreport_begin_object(w, "natives", 0);
    zreport_uint(w, "calls", nativeCalls);
    zreport_uint(w, "calls_missing", nativeCallsMissing);
    zreport_uint(w, "calls_last_100_frames", nativeCalls - nativeCallsAtFrame[0]);
    zreport_end_object(w);
    zreport_uint(w, "script_faults", x1_script_fault_count());

    x1_battle_report_write(w, x1_GameLoopState.encount.map_number, x1_GameLoopState.encount.monster_set_number);

    x1_scene_report_write_end(w, frames);
    zreport_begin_object(w, "scene", 0);
    zreport_uint(w, "windows", windowsCreated);
    zreport_uint(w, "prints", windowPrints);
    zreport_uint(w, "menus", menusCreated);
    zreport_uint(w, "effects_started", effectsStarted);
    zreport_int(w, "effect_schedulers_max", effectSchedulersMax);
    zreport_uint(w, "voices_keyed", x1_sound_hw_keyed_voices());
    zreport_uint(w, "last_native_frame", lastNativeFrame);
    zreport_string(w, "last_native", lastNative);
    x1_scene_report_write_movies(w, frames);
    zreport_end_object(w);
}

void x1_run_report_write(int exit_reason) {
    if (reportOn)
        zreport_write(exit_reason);
}
