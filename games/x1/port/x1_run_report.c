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

#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_gpu.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Stand-ins ---- */

static X1PendingCall *pendingFirst;

void x1_pending_called(X1PendingCall *call) {
    static const ZdbgProblem kStandIn = {"x1.stand_in", ZDBG_WARNING, "problem.stand_in", "problem.stand_in.advice", 0};
    const JavaMethod *native = x1_currentNativeMethod();

    zdbg_problem(&kStandIn, "%s", call->name);
    if (call->count++ == 0) {
        call->next = pendingFirst;
        pendingFirst = call;
        call->last_slot = -1;
    }
    if (x1_battle_report_active())
        call->battle_count++;
    if (!native) {
        call->last_native = 0;
        return;
    }
    if (native != call->last_native) {
        char name[96];
        int slot;

        if (!x1_nativeMethodName((JavaMethod *)native, name, sizeof(name)))
            snprintf(name, sizeof(name), "?");
        call->last_native = native;
        call->last_slot = -1;
        for (slot = 0; slot < 4; slot++) {
            if (call->natives[slot][0] == 0) {
                snprintf(call->natives[slot], sizeof(call->natives[slot]), "%s", name);
                call->last_slot = slot;
                break;
            }
            if (strcmp(call->natives[slot], name) == 0) {
                call->last_slot = slot;
                break;
            }
        }
    }
    if (call->last_slot >= 0)
        call->native_counts[call->last_slot]++;
}

/* ---- The counters of a reported run ---- */

#define MESSAGE_LIMIT 400
#define MESSAGE_TEXT 240
#define MISSING_LIMIT 256
#define SCENE_LIMIT 16
#define SCRIPT_LIMIT 16

typedef struct Message {
    char channel[24];
    char text[MESSAGE_TEXT];
    int level;
    unsigned long count;
    unsigned long battle_count; /* while the battle entry's battle ran */
} Message;

typedef struct Missing {
    char name[160];
    unsigned long count;
    const void *method;
} Missing;

typedef struct Visit {
    int event_id;
    unsigned long first_frame, frames;
} Visit;

static const char *reportPath;
static Message messages[MESSAGE_LIMIT];
static int messageCount;
static unsigned long messagesDropped;
static Missing missing[MISSING_LIMIT];
static int missingCount;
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

static void log_sink(void *user, int channel, int level, const char *text) {
    const char *name = zlog_channel_name(channel);
    int i;

    (void)user;
    if (level < ZLOG_WARN && !strstr(text, "not ported"))
        return;
    for (i = 0; i < messageCount; i++) {
        if (messages[i].level == level && strncmp(messages[i].text, text, MESSAGE_TEXT - 1) == 0 &&
            strcmp(messages[i].channel, name) == 0) {
            messages[i].count++;
            if (x1_battle_report_active())
                messages[i].battle_count++;
            return;
        }
    }
    if (messageCount >= MESSAGE_LIMIT) {
        messagesDropped++;
        return;
    }
    snprintf(messages[messageCount].channel, sizeof(messages[0].channel), "%s", name);
    snprintf(messages[messageCount].text, sizeof(messages[0].text), "%s", text);
    messages[messageCount].level = level;
    messages[messageCount].count = 1;
    messages[messageCount].battle_count = x1_battle_report_active() ? 1 : 0;
    messageCount++;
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
        int i;

        nativeCallsMissing++;
        for (i = 0; i < missingCount && missing[i].method != method; i++) {
        }
        if (i == missingCount) {
            char name[160];
            int j;

            if (!x1_nativeMethodName(method, name, sizeof(name)))
                snprintf(name, sizeof(name), "?");
            /* A method of a script that was loaded again has a new record with the same name. */
            for (j = 0; j < missingCount && strcmp(missing[j].name, name) != 0; j++) {
            }
            if (j == missingCount && missingCount < MISSING_LIMIT) {
                snprintf(missing[j].name, sizeof(missing[j].name), "%s", name);
                missingCount++;
            }
            if (j < missingCount) {
                missing[j].method = method;
                missing[j].count++;
            }
        } else {
            missing[i].count++;
        }
    }
    return nextHook ? nextHook(thread, method, arguments, result, bound) : 0;
}

void x1_run_report_start(const char *path) {
    if (!path || reportPath)
        return;
    reportPath = path;
    x1_scene_report_enable();
    zlog_add_sink(log_sink, 0);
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

    if (!reportPath)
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

/* Where the scene's vertex stage ran: the stage in use, the items of the last frame by where
 * their stage ran (processor, card, and kept on the processor for wide normals, for joints beyond
 * the item's matrices, for want of room), the vertices of that frame and those on the card, and
 * in the comparison the totals of the vertices and triangle decisions compared and those that
 * differ, for the integer passes and the native ones. */
static void write_vertex_stage(FILE *file, ZrContext *render, const ZrSceneStats *stats) {
    static const char *const names[ZR_VERTEX_STAGE_COUNT] = {"precise", "fast", "very_fast", "compare"};
    int stage = render ? zr_scene_vertex_stage(render) : ZR_VERTEX_STAGE_PRECISE;
    int i;

    if (stage < 0 || stage >= ZR_VERTEX_STAGE_COUNT)
        stage = ZR_VERTEX_STAGE_PRECISE;
    fprintf(file, "  \"vertex_stage\": {\"stage\": \"%s\", \"card\": %d, \"items_by_stage\": [", names[stage],
            render ? zr_scene_vertex_stage_card(render) : -1);
    for (i = 0; i < ZR_ITEM_STAGE_COUNT; i++)
        fprintf(file, "%s%u", i ? ", " : "", stats->items_by_stage[i]);
    fprintf(file, "], \"vertices\": %u, \"vertices_card\": %u", stats->vertices_in, stats->vertices_card);
    if (stage == ZR_VERTEX_STAGE_COMPARE) {
        static ZrVertexStageCompare compare;
        unsigned long long totals[2][4] = {{0}};
        int family, variant, side;

        zr_scene_vertex_stage_compare(&compare);
        for (family = 0; family < ZR_FAMILY_COUNT; family++)
            for (variant = 0; variant < ZR_VSTAGE_VARIANTS; variant++)
                for (side = 0; side < 2; side++) {
                    const ZrVertexStageDiff *d =
                        side ? &compare.native[family][variant] : &compare.integer[family][variant];
                    totals[side][0] += d->vertices;
                    totals[side][1] += d->differ;
                    totals[side][2] += d->triangles;
                    totals[side][3] += d->triangles_differ;
                }
        fprintf(file, ", \"compared_frames\": %llu", (unsigned long long)compare.frames);
        for (side = 0; side < 2; side++)
            fprintf(file,
                    ", \"%s\": {\"vertices\": %llu, \"differ\": %llu, \"triangles\": %llu, \"triangles_differ\": "
                    "%llu}",
                    side ? "native" : "integer", totals[side][0], totals[side][1], totals[side][2], totals[side][3]);
    }
    fprintf(file, "},\n");
}

static void put_string(FILE *file, const char *text) {
    const unsigned char *c;

    fputc('"', file);
    for (c = (const unsigned char *)text; *c; c++) {
        if (*c == '"' || *c == '\\')
            fprintf(file, "\\%c", *c);
        else if (*c < 0x20)
            fprintf(file, "\\u%04x", *c);
        else if (*c >= 0x80)
            fprintf(file, "\\u%04x", *c); /* the bytes of the game's own encodings, one by one */
        else
            fputc(*c, file);
    }
    fputc('"', file);
}

static const char *level_text(int level) {
    return level >= ZLOG_ERROR ? "error" : level == ZLOG_WARN ? "warn" : "info";
}

void x1_run_report_write(int exit_reason) {
    const ZGameRunArgs *session = x1_frame_session();
    ZrSceneStats stats;
    X1ScriptSlotInfo slot;
    const X1PendingCall *call;
    FILE *file;
    int i, first;
    char temporary[1024];

    if (!reportPath)
        return;
    snprintf(temporary, sizeof(temporary), "%s.part", reportPath);
    file = fopen(temporary, "w");
    if (!file) {
        zlog_write(zlog_channel("x1"), ZLOG_WARN, "the report '%s' cannot be written", reportPath);
        return;
    }
    memset(&stats, 0, sizeof(stats));
    /* The scene counters are those of the last executed frame: with a render thread the last
     * submitted frame is drawn first, and with the vertex stage on the card its triangle counts
     * come back, so the report is the same with and without either. */
    if (session && session->render)
        zr_scene_settle(session->render);
    zr_scene_last_stats(&stats);
    x1_SCRIPT_getSlot(0, &slot);

    fprintf(file, "{\n  \"exit_reason\": %d,\n", exit_reason);
    fprintf(file, "  \"frames\": %lu,\n  \"logic_frames\": %llu,\n  \"flips\": %u,\n", frames,
            (unsigned long long)zrt_clock_frame_count(), (unsigned int)x1_frame_flips());
    fprintf(file, "  \"gpu_errors\": %llu,\n",
            session && session->render ? (unsigned long long)zr_gpu_error_count(zr_context_gpu(session->render)) : 0ull);
    fprintf(file, "  \"scene_entered\": %d,\n  \"scene_entry_frame\": %lu,\n  \"frames_in_game\": %lu,\n", sceneEntered,
            sceneEntryFrame, framesScene);
    fprintf(file, "  \"session_ends\": %u,\n", x1_boot_session_ends());
    fprintf(file, "  \"frames_by_mode\": [");
    for (i = 0; i < 9; i++)
        fprintf(file, "%s%lu", i ? ", " : "", framesByKind[i]);
    fprintf(file, "],\n  \"final_mode\": %d,\n  \"final_event_id\": %d,\n", x1_GameLoopState.kind,
            x1_GameLoopState.current_event_id);
    fprintf(file, "  \"final_script\": ");
    put_string(file, slot.active ? slot.active : "");
    fprintf(file, ",\n  \"final_script_kind\": %d,\n", slot.active ? slot.skip_count : -1);
    fprintf(file, "  \"scripts\": [");
    for (i = 0; i < scriptCount; i++) {
        fprintf(file, "%s", i ? ", " : "");
        put_string(file, scripts[i]);
    }
    fprintf(file, "],\n  \"scenes\": [");
    for (i = 0; i < visitCount; i++)
        fprintf(file, "%s{\"event_id\": %d, \"first_frame\": %lu, \"frames\": %lu}", i ? ", " : "", visits[i].event_id,
                visits[i].first_frame, visits[i].frames);
    fprintf(file, "],\n");
    fprintf(file,
            "  \"threads\": {\"last\": %d, \"last_runnable\": %d, \"last_faulted\": %d, \"max\": %d, "
            "\"max_runnable\": %d, \"frames_runnable\": %lu},\n",
            lastThreads, lastRunnable, lastFaulted, maxThreads, maxRunnable, framesRunnable);
    fprintf(file,
            "  \"natives\": {\"calls\": %lu, \"calls_missing\": %lu, \"calls_last_100_frames\": %lu},\n",
            nativeCalls, nativeCallsMissing, nativeCalls - nativeCallsAtFrame[0]);
    fprintf(file, "  \"script_faults\": %u,\n", x1_script_fault_count());
    fprintf(file, "  \"asserts\": {\"invariant\": %llu, \"limit\": %llu, \"original_bug\": %llu},\n",
            (unsigned long long)zdbg_assert_count(ZDBG_KIND_INVARIANT),
            (unsigned long long)zdbg_assert_count(ZDBG_KIND_LIMIT),
            (unsigned long long)zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG));
    fprintf(file,
            "  \"draw\": {\"views\": %u, \"items\": %u, \"items_skipped\": %u, \"triangles_out\": %u, "
            "\"untextured_runs\": %u, \"items_by_family\": [",
            stats.views, stats.items, stats.items_skipped, stats.triangles_out, stats.untextured_runs);
    for (i = 0; i < ZR_FAMILY_COUNT; i++)
        fprintf(file, "%s%u", i ? ", " : "", stats.items_by_family[i]);
    fprintf(file, "]},\n");
    write_vertex_stage(file, session ? session->render : NULL, &stats);

    x1_battle_report_write(file, x1_GameLoopState.encount.map_number, x1_GameLoopState.encount.monster_set_number);

    x1_scene_report_write_end(file, frames);
    fprintf(file,
            "  \"scene\": {\"windows\": %lu, \"prints\": %lu, \"menus\": %lu, \"effects_started\": %lu, "
            "\"effect_schedulers_max\": %d, \"voices_keyed\": %lu, \"last_native_frame\": %lu, \"last_native\": ",
            windowsCreated, windowPrints, menusCreated, effectsStarted, effectSchedulersMax, x1_sound_hw_keyed_voices(),
            lastNativeFrame);
    put_string(file, lastNative);
    fprintf(file, ", ");
    x1_scene_report_write_movies(file, frames);
    fprintf(file, "},\n");

    fprintf(file, "  \"missing_natives\": [");
    for (i = 0; i < missingCount; i++) {
        fprintf(file, "%s\n    {\"name\": ", i ? "," : "");
        put_string(file, missing[i].name);
        fprintf(file, ", \"calls\": %lu}", missing[i].count);
    }
    fprintf(file, "%s],\n", missingCount ? "\n  " : "");

    fprintf(file, "  \"stand_ins\": [");
    first = 1;
    for (call = pendingFirst; call != 0; call = call->next) {
        int slot_index;

        fprintf(file, "%s\n    {\"name\": ", first ? "" : ",");
        first = 0;
        put_string(file, call->name);
        fprintf(file, ", \"calls\": %lu, \"battle_calls\": %lu, \"natives\": [", call->count,
                call->battle_count);
        for (slot_index = 0; slot_index < 4 && call->natives[slot_index][0]; slot_index++) {
            fprintf(file, "%s{\"name\": ", slot_index ? ", " : "");
            put_string(file, call->natives[slot_index]);
            fprintf(file, ", \"calls\": %lu}", call->native_counts[slot_index]);
        }
        fprintf(file, "]}");
    }
    fprintf(file, "%s],\n", first ? "" : "\n  ");

    fprintf(file, "  \"messages_dropped\": %lu,\n  \"messages\": [", messagesDropped);
    for (i = 0; i < messageCount; i++) {
        fprintf(file, "%s\n    {\"channel\": ", i ? "," : "");
        put_string(file, messages[i].channel);
        fprintf(file, ", \"level\": \"%s\", \"count\": %lu, \"battle_count\": %lu, \"text\": ",
                level_text(messages[i].level), messages[i].count, messages[i].battle_count);
        put_string(file, messages[i].text);
        fprintf(file, "}");
    }
    fprintf(file, "%s]\n}\n", messageCount ? "\n  " : "");
    if (fclose(file) != 0 || rename(temporary, reportPath) != 0)
        zlog_write(zlog_channel("x1"), ZLOG_WARN, "the report '%s' cannot be written", reportPath);
}
