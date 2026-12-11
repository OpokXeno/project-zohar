/* The game's detectors, see x2_detectors.h. */
#include "x2_detectors.h"

#include "x2_boot.h"
#include "x2_debug_actions.h"
#include "x2_debug_content.h"
#include "x2_script_debug.h"
#include "main/game_data.h"
#include "main/pad.h"
#include "main/sef.h"
#include "main/test_128.h"
#include "main/xenoActor.h"
#include "main/xgl_camera.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "main/ytachi_test.h"
#include "ov01/sb_vm.h"
#include "x2_script_hooks.h"
#include "x2_sound.h"

#include "zohar/za.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* main/xenoActor.c, main/sef.c */
extern XenoActor **x2_XenoActorActiveTable;
extern int x2_XenoActorPoolCount;
extern SefEffectRecord *x2_sefEffectRecords;
extern int x2_sefEffectRecordCount;
/* The model library's queues (main/nml_model_set.c): the number in use of queue 0 (the packet entries) and
 * queue 1 (the draw entries) with the limit in *limit, -1 for another queue. Weak: counted only once that
 * file defines it. */
extern int x2_nmlModelQueueUsage(int queue, int *limit) __attribute__((weak));

/* The game runs 30 logic frames per second: the thresholds are in logic frames. */
#define SECONDS(n) ((uint64_t)(n) * 30u)
#define RECORD_COUNT MAP_RECORD_COUNT
#define HEAP_COUNT 6

/* The logic frames from a detector's last check to this one. The checks run once per main turn, and above the logic
 * rate a main turn comes once per drawn frame: several turns see the same logic frame (four at 120 frames a second),
 * and only the turn on which the count moves on counts it. */
static uint64_t frames_since(uint64_t frame, uint64_t last) {
    return frame > last ? frame - last : 0;
}

/* Two fields of the 60 Hz mode make one logic frame of game time. */
#define FIELD_MILLIONTHS_PER_FRAME (2u * 1000000u)

uint64_t x2_detect_game_frame(uint64_t logic_frame) {
    return logic_frame + x2_xglRenderPaces[X2_RENDER_PACE_FIELD].fieldMillionths / FIELD_MILLIONTHS_PER_FRAME;
}

/* ---- The problems ---- */

#define PROBLEM(name, id, severity)                                                                                    \
    static const ZdbgProblem name = {id, severity, "x2.problem." id, "x2.problem." id ".advice", 0}

PROBLEM(kWait, "x2.script.wait", ZDBG_WARNING);
PROBLEM(kStall, "x2.scene.stall", ZDBG_WARNING);
PROBLEM(kLoad, "x2.scene.load", ZDBG_WARNING);
PROBLEM(kBattle, "x2.battle.stall", ZDBG_WARNING);
PROBLEM(kHeapClose, "x2.heap.close", ZDBG_WARNING);
PROBLEM(kPoolFull, "x2.pool.full", ZDBG_WARNING);
PROBLEM(kNan, "x2.nan", ZDBG_ERROR);
PROBLEM(kRunaway, "x2.runaway", ZDBG_WARNING);
PROBLEM(kFell, "x2.fell", ZDBG_WARNING);
PROBLEM(kSoftlock, "x2.softlock", ZDBG_WARNING);
PROBLEM(kVoices, "x2.sound.voices", ZDBG_NOTE);

/* ---- Detectors fed by the game's code (x2_detector_hooks.c): their checks arm the hooks ---- */

static const int kHookIds[X2_HOOK_COUNT] = {X2_HOOK_GUARD, X2_HOOK_NO_YIELD, X2_HOOK_FATAL,
                                            X2_HOOK_NATIVE, X2_HOOK_FILE,     X2_HOOK_HEAP,  X2_HOOK_SAVE};

static void arm(void *user, const ZdbgDetectorContext *context) {
    x2_detectorHookArmedUntil[*(const int *)user] = context->frame + X2_HOOK_ARM_FRAMES + 1;
}

/* ---- What the checks read ---- */

/* Game time for the waits and the stalls: the play session runs, no battle, not paused. */
static int game_time_runs(void) {
    return x2_boot_in_game() && x2_gameWork.encounterReaction == -1 && !(x2_gameWork.control & CONTROL_PAUSED);
}

/* The native a thread waits in, when it does. */
static int thread_native(const SbThread *thread, const char **owner, const char **method) {
    if ((thread->status & SB_THREAD_SUSPENDED) || !(thread->status & 1) || thread->image == 0)
        return 0;
    return x2_script_native_at(thread, thread->pc, owner, method);
}

/* A thread is in the native that plays a movie (runtime.mpeg2): the movie runs inside the call, with the program's
 * frames going on and no script running, until it ends or the person skips it. */
static int movie_playing(void) {
    const SbThread *thread;

    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        const char *owner, *method;

        if (x2_script_native_running(thread, &owner, &method) && strcmp(owner, "runtime") == 0 &&
            strcmp(method, "mpeg2") == 0)
            return 1;
    }
    return 0;
}

/* A thread that waits in a native of the "talk" owner (the message windows, the menus) waits for the
 * person. So does a movie that a script plays (movie_playing). */
static int player_asked(void) {
    const SbThread *thread;

    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        const char *owner, *method;

        if (thread_native(thread, &owner, &method) && strcmp(owner, "talk") == 0)
            return 1;
    }
    return movie_playing();
}

/* ---- Script waits that never end ----
 *
 * A thread that waits in a native for something the scene itself must bring about (a camera move, an
 * actor's motion, a fade) and not for the person. Such a wait that lasts a minute of game time is
 * reported once. Waits for frames and for the windows of the talk natives are not watched, and a movie that a
 * script plays does not count: no thread runs inside its call, so no wait can end meanwhile. */

#define WAIT_FRAMES SECONDS(60)
#define WAIT_SLOTS 64

typedef struct WaitSlot {
    X2DetectWait wait;
    uint64_t frames;
    int reported;
    int seen;
} WaitSlot;

static WaitSlot sWaits[WAIT_SLOTS];
static uint64_t sWaitFrame;

void x2_detect_waits_step(uint64_t frame, int counted, const X2DetectWait *waits, int count) {
    uint64_t elapsed = frames_since(frame, sWaitFrame);
    int i, j;

    sWaitFrame = frame;
    for (j = 0; j < WAIT_SLOTS; j++)
        sWaits[j].seen = 0;
    for (i = 0; i < count; i++) {
        const X2DetectWait *w = &waits[i];
        WaitSlot *slot = 0;

        for (j = 0; j < WAIT_SLOTS && !slot; j++) {
            if (sWaits[j].wait.thread == w->thread && sWaits[j].frames > 0)
                slot = &sWaits[j];
        }
        if (slot && (slot->wait.position != w->position || slot->wait.image != w->image)) {
            memset(slot, 0, sizeof(*slot));
            slot->wait = *w;
        }
        for (j = 0; j < WAIT_SLOTS && !slot; j++) {
            if (sWaits[j].frames == 0 && !sWaits[j].seen) {
                slot = &sWaits[j];
                memset(slot, 0, sizeof(*slot));
                slot->wait = *w;
            }
        }
        if (!slot)
            continue;
        slot->seen = 1;
        /* A new wait starts at one frame: a slot with none is free, and after a reset the logic frames since the
         * last check are all of them. A later turn adds the logic frames that passed, none on another turn of the
         * same logic frame. */
        if (slot->frames == 0)
            slot->frames = 1;
        else if (counted)
            slot->frames += elapsed;
        if (slot->frames >= WAIT_FRAMES && !slot->reported) {
            slot->reported = 1;
            zdbg_problem(&kWait, "thread %d (img%d) has waited %llu s in %s at 0x%x", w->thread, w->image,
                         (unsigned long long)(slot->frames / 30u), w->what, (unsigned int)w->position);
        }
    }
    for (j = 0; j < WAIT_SLOTS; j++) {
        if (!sWaits[j].seen)
            memset(&sWaits[j], 0, sizeof(sWaits[j]));
    }
}

static void check_waits(void *user, const ZdbgDetectorContext *context) {
    static X2DetectWait waits[WAIT_SLOTS];
    const SbThread *thread;
    int count = 0;

    (void)user;
    for (thread = x2_script_thread_next(0); thread != 0 && count < WAIT_SLOTS; thread = x2_script_thread_next(thread)) {
        const char *owner, *method;
        X2DetectWait *w = &waits[count];

        if (!thread_native(thread, &owner, &method) || strcmp(owner, "talk") == 0)
            continue;
        w->thread = x2_script_thread_index(thread);
        w->image = x2_script_image_number(thread->image);
        w->position = thread->pc;
        snprintf(w->what, sizeof(w->what), "%s.%s", owner, method);
        count++;
    }
    x2_detect_waits_step(x2_detect_game_frame(context->frame), game_time_runs() && !movie_playing(), waits, count);
}

/* ---- A place that does nothing ----
 *
 * The scripts call no native for a minute of game time while nothing asks the person for anything (no
 * thread waits in a window native, and no movie plays): every thread waits for something that does not
 * come. The same rule ends an automated run with end=1. */

#define STALL_FRAMES SECONDS(60)

static struct {
    uint64_t frame;
    unsigned long calls;
    uint64_t quiet;
    int map_id;
    int reported;
} sStall;

void x2_detect_stall_step(uint64_t frame, int in_scene, unsigned long native_calls, int asked, int map_id) {
    uint64_t elapsed = frames_since(frame, sStall.frame);

    sStall.frame = frame;
    if (map_id != sStall.map_id) {
        sStall.map_id = map_id;
        sStall.reported = 0;
        sStall.quiet = 0;
    }
    if (!in_scene || asked || native_calls != sStall.calls) {
        sStall.calls = native_calls;
        sStall.quiet = 0;
        return;
    }
    sStall.quiet += elapsed;
    if (sStall.quiet >= STALL_FRAMES && !sStall.reported) {
        sStall.reported = 1;
        zdbg_problem(&kStall, "place %d: no script native was called for %llu s", map_id,
                     (unsigned long long)(sStall.quiet / 30u));
    }
}

static void check_stall(void *user, const ZdbgDetectorContext *context) {
    const char *reason = x2_boot_in_game() ? x2_debug_gate_wait_reason() : 0;
    /* Only a place that a script holds is watched: with the player in control nothing has to happen. */
    int held = reason != 0 && strcmp(reason, "x2.debug.wait.script") == 0;

    (void)user;
    x2_detect_stall_step(x2_detect_game_frame(context->frame),
                         held && game_time_runs() && x2_script_thread_next(0) != 0, x2_script_native_calls(),
                         player_asked(), x2_boot_in_game() ? x2_gameWork.mapId : -1);
}

/* ---- A place that never finishes loading ----
 *
 * The file layer has a read in progress for 20 s of game time without a break. */

#define LOAD_FRAMES SECONDS(20)

static struct {
    uint64_t frame;
    uint64_t busy;
    int reported;
} sLoad;

void x2_detect_load_step(uint64_t frame, int in_scene, int reading, int map_id) {
    uint64_t elapsed = frames_since(frame, sLoad.frame);

    sLoad.frame = frame;
    if (!in_scene || !reading) {
        sLoad.busy = 0;
        sLoad.reported = 0;
        return;
    }
    /* A read starts at one frame, as at 30 frames a second, and not at the logic frames since the last check: after
     * a reset those are all of them. */
    sLoad.busy = sLoad.busy != 0 ? sLoad.busy + elapsed : 1;
    if (sLoad.busy >= LOAD_FRAMES && !sLoad.reported) {
        sLoad.reported = 1;
        zdbg_problem(&kLoad, "place %d: the file layer has been reading for %llu s", map_id,
                     (unsigned long long)(sLoad.busy / 30u));
    }
}

static void check_load(void *user, const ZdbgDetectorContext *context) {
    (void)user;
    x2_detect_load_step(x2_detect_game_frame(context->frame), x2_boot_in_game(), !x2_xglCdSyncDone(),
                        x2_boot_in_game() ? x2_gameWork.mapId : -1);
}

/* ---- A battle that does not go on ----
 *
 * An enemy's turn began and for a minute of game time no turn began or ended: the battle waits for
 * something that does not come. After a turn of the party the battle may wait for the person's command,
 * so only an enemy turn is watched. */

#define BATTLE_STALL_FRAMES SECONDS(60)

static struct {
    uint64_t progress;
    int reported;
} sBattle;

void x2_detect_battle_step(uint64_t frame, int in_battle, uint64_t progress_frame, int turn_side, int monster_set) {
    if (progress_frame != sBattle.progress) {
        sBattle.progress = progress_frame;
        sBattle.reported = 0;
    }
    if (!in_battle || turn_side != 1 || frame < progress_frame || sBattle.reported)
        return;
    if (frame - progress_frame >= BATTLE_STALL_FRAMES) {
        sBattle.reported = 1;
        zdbg_problem(&kBattle, "battle with enemy group %d: nothing went on for %llu s after an enemy turn began",
                     monster_set, (unsigned long long)((frame - progress_frame) / 30u));
    }
}

static void check_battle(void *user, const ZdbgDetectorContext *context) {
    (void)user;
    x2_detect_battle_step(context->frame, x2_boot_in_game() && x2_gameWork.encounterReaction != -1,
                          x2_detect_battle_progress_frame(), x2_detect_battle_turn_side(), x2_gameWork.encounterTarget);
}

/* ---- Heaps and tables of the original ----
 *
 * A heap is close to full at 90 percent; a table is full when every record is in use. Each is reported
 * once for a heap, once per place for a table. */

#define LIMIT_CLOSE 0.9
#define LIMIT_SLOTS 24

static struct {
    char name[40];
    int map_id;
    int reported;
} sLimits[LIMIT_SLOTS];

static int limit_slot(const char *name) {
    int i;

    for (i = 0; i < LIMIT_SLOTS; i++) {
        if (strcmp(sLimits[i].name, name) == 0)
            return i;
        if (sLimits[i].name[0] == 0) {
            snprintf(sLimits[i].name, sizeof(sLimits[i].name), "%s", name);
            return i;
        }
    }
    return -1;
}

void x2_detect_limit_step(const char *name, int map_id, double used, double limit, int bytes) {
    int slot = limit_slot(name);

    if (slot < 0 || limit <= 0.0)
        return;
    if (!bytes && map_id != sLimits[slot].map_id) {
        sLimits[slot].map_id = map_id;
        sLimits[slot].reported = 0;
    }
    if (sLimits[slot].reported)
        return;
    if (bytes && used >= limit * LIMIT_CLOSE) {
        sLimits[slot].reported = 1;
        zdbg_problem(&kHeapClose, "%s: %.0f of %.0f bytes in use (%.0f %%)", name, used, limit, 100.0 * used / limit);
    } else if (!bytes && used >= limit) {
        sLimits[slot].reported = 1;
        zdbg_problem(&kPoolFull, "%s: all %.0f in use in place %d", name, limit, map_id);
    }
}

static int actors_in_use(void) {
    int i, count = 0;

    if (x2_XenoActorActiveTable == 0)
        return 0;
    for (i = 0; i < x2_XenoActorPoolCount; i++)
        count += x2_XenoActorActiveTable[i] != 0;
    return count;
}

static int records_in_use(void) {
    int i, count = 0;

    for (i = 0; i < RECORD_COUNT; i++)
        count += x2_uwamonoRecords[i].kind != MAP_KIND_FREE;
    return count;
}

static int effects_in_use(void) {
    int i, count = 0;

    if (x2_sefEffectRecords == 0)
        return 0;
    for (i = 0; i < x2_sefEffectRecordCount; i++)
        count += x2_sefEffectRecords[i].inUse != 0;
    return count;
}

static int threads_in_use(void) {
    const SbThread *thread;
    int count = 0;

    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread))
        count++;
    return count;
}

/* The deepest operand stack of the threads, in words. */
static int stack_deepest(void) {
    const SbThread *thread;
    int deepest = 0;

    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        if (thread->sp > deepest)
            deepest = thread->sp;
    }
    return deepest;
}

static int voices_sounding(int *total) {
    ZaBank *bank = x2_snd_bank();
    int i, count = 0;

    *total = 0;
    if (bank == 0)
        return 0;
    *total = za_bank_voice_count(bank);
    for (i = 0; i < *total; i++) {
        ZaVoiceInfo info;

        za_voice_info(bank, i, &info);
        count += info.active;
    }
    return count;
}

static void check_limits(void *user, const ZdbgDetectorContext *context) {
    char name[40];
    int map_id = x2_boot_in_game() ? x2_gameWork.mapId : -1;
    int heap, total, limit, used;

    (void)user;
    (void)context;
    for (heap = 0; heap < HEAP_COUNT; heap++) {
        int size, blocks = 0;

        used = x2_RgHeapUsage((unsigned)heap, &size, &blocks);
        if (used >= 0) {
            snprintf(name, sizeof(name), "the original's heap %d", heap);
            x2_detect_limit_step(name, map_id, used, size, 1);
        }
    }
    x2_detect_limit_step("the deepest script stack (words)", map_id, stack_deepest(), SB_STACK_WORDS, 1);
    if (!x2_boot_in_game())
        return;
    x2_detect_limit_step("the actor pool", map_id, actors_in_use(), x2_XenoActorPoolCount, 0);
    x2_detect_limit_step("the map object records", map_id, records_in_use(), RECORD_COUNT, 0);
    x2_detect_limit_step("the effect records", map_id, effects_in_use(), x2_sefEffectRecordCount, 0);
    x2_detect_limit_step("the script threads", map_id, threads_in_use(), SB_THREAD_COUNT, 0);
    used = voices_sounding(&total);
    x2_detect_limit_step("the sound voices", map_id, used, total, 0);
    if (x2_nmlModelQueueUsage != 0) {
        for (heap = 0; heap < 2; heap++) {
            used = x2_nmlModelQueueUsage(heap, &limit);
            if (used >= 0) {
                snprintf(name, sizeof(name), "the model library's queue %d", heap);
                x2_detect_limit_step(name, map_id, used, limit, 0);
            }
        }
    }
}

static double watch_heap(void *user) {
    int size, blocks, used = x2_RgHeapUsage((unsigned)(intptr_t)user, &size, &blocks);

    return used >= 0 ? (double)used : 0.0;
}

static double watch_effects(void *user) {
    (void)user;
    return x2_boot_in_game() ? (double)effects_in_use() : 0.0;
}

static double watch_voices(void *user) {
    int total;

    (void)user;
    return (double)voices_sounding(&total);
}

static double watch_stack(void *user) {
    (void)user;
    return (double)stack_deepest();
}

/* ---- Invalid and runaway values ----
 *
 * The original's float unit has no infinity and no NaN: such a value in a position of the port is a
 * fault of the port, reported at once. A position beyond a million units for a second means an actor or a
 * camera has run away. */

#define RUNAWAY_LIMIT 1.0e6f
#define RUNAWAY_FRAMES 30
#define VALUE_SLOTS 288

static struct {
    int map_id;
    unsigned char nan_reported[2][VALUE_SLOTS];
    unsigned char runaway_reported[2][VALUE_SLOTS];
    unsigned char far_now[2][VALUE_SLOTS];    /* far on this turn */
    unsigned char far_frames[2][VALUE_SLOTS]; /* logic frames far on every turn that checked it */
    uint64_t far_frame[2][VALUE_SLOTS];       /* the logic frame counted last in far_frames */
} sValues;

int x2_detect_values(uint64_t frame, int kind, int index, const char *member, const float *values, int count,
                     int map_id, int positions) {
    int i, sound = 1, far = 0;

    if (map_id != sValues.map_id) {
        memset(&sValues, 0, sizeof(sValues));
        sValues.map_id = map_id;
    }
    if (kind < 0 || kind > 1 || index < 0 || index >= VALUE_SLOTS)
        return 1;
    for (i = 0; i < count; i++) {
        if (!isfinite(values[i])) {
            if (!sValues.nan_reported[kind][index]) {
                sValues.nan_reported[kind][index] = 1;
                zdbg_problem(&kNan, "%s %d: %s[%d] is %s", kind ? "camera" : "actor", index, member, i,
                             isnan(values[i]) ? "NaN" : "infinite");
            }
            return 0;
        }
        if (positions && fabsf(values[i]) > RUNAWAY_LIMIT)
            far = 1;
    }
    if (far) {
        /* The second is counted in logic frames, this one included: above the logic rate several turns see the same
         * logic frame, and only the first of them counts it. */
        if (sValues.far_frames[kind][index] == 0 || sValues.far_frame[kind][index] != frame) {
            if (sValues.far_frames[kind][index] < 255)
                sValues.far_frames[kind][index]++;
            sValues.far_frame[kind][index] = frame;
        }
        sValues.far_now[kind][index] = 1;
        if (sValues.far_frames[kind][index] >= RUNAWAY_FRAMES && !sValues.runaway_reported[kind][index]) {
            sValues.runaway_reported[kind][index] = 1;
            zdbg_problem(&kRunaway, "%s %d: %s is beyond %.0f units for %d frames (%g, %g, %g)", kind ? "camera" : "actor",
                         index, member, (double)RUNAWAY_LIMIT, RUNAWAY_FRAMES, (double)values[0],
                         count > 1 ? (double)values[1] : 0.0, count > 2 ? (double)values[2] : 0.0);
        }
        sound = 0;
    }
    return sound;
}

/* A turn that finds a value near again ends its count. A turn that checks nothing (out of the game, no actors) neither
 * counts nor ends it, as at 30 frames a second. */
void x2_detect_values_end_turn(void) {
    int kind, index;

    for (kind = 0; kind < 2; kind++) {
        for (index = 0; index < VALUE_SLOTS; index++) {
            if (!sValues.far_now[kind][index])
                sValues.far_frames[kind][index] = 0;
            sValues.far_now[kind][index] = 0;
        }
    }
}

static void check_values(void *user, const ZdbgDetectorContext *context) {
    uint64_t frame = x2_detect_game_frame(context->frame);
    int map_id = x2_gameWork.mapId;
    int i;

    (void)user;
    if (!x2_boot_in_game() || x2_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x2_XenoActorPoolCount && i < VALUE_SLOTS - 8; i++) {
        const XenoActor *actor = x2_XenoActorActiveTable[i];

        if (actor == 0)
            continue;
        x2_detect_values(frame, 0, i, "position", &actor->position.x, 3, map_id, 1);
        x2_detect_values(frame, 0, i, "velocity", &actor->velocity.x, 3, map_id, 0);
        x2_detect_values(frame, 0, i, "rotation", &actor->rotation.x, 3, map_id, 0);
    }
    for (i = 0; i < 4; i++) {
        const XglCamera *camera = x2_xglStudioGetCamera2(i);

        if (camera == 0)
            continue;
        x2_detect_values(frame, 1, VALUE_SLOTS - 8 + i, "position", &camera->travel.position.x, 3, map_id, 1);
        x2_detect_values(frame, 1, VALUE_SLOTS - 8 + i, "rotation", &camera->travel.rotation.x, 3, map_id, 0);
    }
    x2_detect_values_end_turn();
}

/* ---- A fall out of the place ----
 *
 * In the field with the player in control, the player's height keeps moving away from the last height
 * at which the player stood (no fall speed) for three seconds and is far from it. Events move
 * characters freely and are not watched. */

#define FALL_FRAMES 90
#define FALL_DISTANCE 2000.0f

static struct {
    int map_id;
    uint64_t frame;  /* the logic frame of the last check */
    uint64_t frames; /* logic frames the player has kept moving away */
    float last_gap;
    int reported;
} sFall;

void x2_detect_fall_step(uint64_t frame, int in_control, int map_id, float height, float ground) {
    float gap = fabsf(height - ground);
    uint64_t elapsed = frames_since(frame, sFall.frame);

    if (map_id != sFall.map_id) {
        memset(&sFall, 0, sizeof(sFall));
        sFall.map_id = map_id;
    }
    sFall.frame = frame;
    if (!in_control || !isfinite(gap)) {
        sFall.frames = 0;
        sFall.last_gap = 0.0f;
        return;
    }
    /* The height is compared once per logic frame, on the turn on which the count of logic frames moves on: the other
     * turns of a logic frame may show the player part of the way along it. A fall starts at one frame, as at 30
     * frames a second, and not at the logic frames since the last check: after a reset those are all of them. */
    if (elapsed == 0)
        return;
    if (gap > sFall.last_gap && gap > 1.0f)
        sFall.frames = sFall.frames != 0 ? sFall.frames + elapsed : 1;
    else
        sFall.frames = 0;
    sFall.last_gap = gap;
    if (sFall.frames >= FALL_FRAMES && gap >= FALL_DISTANCE && !sFall.reported) {
        sFall.reported = 1;
        zdbg_problem(&kFell, "place %d: the player is %.0f units from the last floor and still moving away", map_id,
                     (double)gap);
    }
}

static void check_fall(void *user, const ZdbgDetectorContext *context) {
    static float ground;
    const UwamonoRecord *record;
    int in_control;

    (void)user;
    in_control = x2_boot_in_game() && x2_uwamonoCurrentIndex >= 0 && x2_uwamonoCurrentIndex < RECORD_COUNT &&
                 x2_debug_gate_wait_reason() == 0;
    if (!in_control) {
        x2_detect_fall_step(x2_detect_game_frame(context->frame), 0, x2_gameWork.mapId, 0.0f, 0.0f);
        return;
    }
    record = &x2_uwamonoRecords[x2_uwamonoCurrentIndex];
    /* The record's velocity y is the fall speed: the last height with none is the floor. */
    if (fabsf(record->velocity.y) < 0.001f || ground == 0.0f)
        ground = record->position.y;
    x2_detect_fall_step(x2_detect_game_frame(context->frame), 1, x2_gameWork.mapId, record->position.y, ground);
}

/* ---- A soft lock ----
 *
 * In the field, not paused, nothing loading, a script holds the player (the player is not in control) and
 * nothing asks the person for anything (no window waits for an answer, no movie plays): the person
 * pressed directions and other buttons at least ten times in all, and for 30 s nothing changed: no actor
 * or camera moved, no script thread went on, the place and the game's flags stayed. With the player in
 * control, buttons that do nothing are no sign of a lock. */

#define SOFTLOCK_FRAMES SECONDS(30)
#define SOFTLOCK_PRESSES 10

static struct {
    uint64_t frame;
    uint64_t signature;
    uint64_t still;
    int presses, direction_presses, button_presses;
    int reported;
} sSoft;

static int bit_count(unsigned value) {
    int count = 0;

    for (; value != 0; value &= value - 1)
        count++;
    return count;
}

void x2_detect_softlock_step(uint64_t frame, int field, unsigned buttons_pressed, unsigned directions_pressed,
                             uint64_t signature) {
    uint64_t elapsed = frames_since(frame, sSoft.frame);

    sSoft.frame = frame;
    if (!field || signature != sSoft.signature) {
        sSoft.signature = signature;
        sSoft.still = 0;
        sSoft.presses = sSoft.direction_presses = sSoft.button_presses = 0;
        sSoft.reported = 0;
        return;
    }
    /* The time in logic frames; the presses as the check hands them, each read of the pad once. */
    sSoft.still += elapsed;
    sSoft.direction_presses += bit_count(directions_pressed);
    sSoft.button_presses += bit_count(buttons_pressed);
    sSoft.presses = sSoft.direction_presses + sSoft.button_presses;
    if (sSoft.still >= SOFTLOCK_FRAMES && sSoft.presses >= SOFTLOCK_PRESSES && sSoft.direction_presses > 0 &&
        sSoft.button_presses > 0 && !sSoft.reported) {
        sSoft.reported = 1;
        zdbg_problem(&kSoftlock, "%d presses (%d of directions) in %llu s and nothing in the place changed", sSoft.presses,
                     sSoft.direction_presses, (unsigned long long)(sSoft.still / 30u));
    }
}

static uint64_t mix(uint64_t hash, const void *bytes, size_t size) {
    const unsigned char *b = bytes;
    size_t i;

    for (i = 0; i < size; i++)
        hash = (hash ^ b[i]) * 0x100000001B3ull;
    return hash;
}

/* Everything a person could see change, and the scripts' progress. */
static uint64_t scene_signature(void) {
    uint64_t hash = 0xCBF29CE484222325ull;
    const SbThread *thread;
    int i;

    hash = mix(hash, &x2_gameWork.mapId, sizeof(x2_gameWork.mapId));
    hash = mix(hash, &x2_gameWork.control, sizeof(x2_gameWork.control));
    hash = mix(hash, &x2_gameWork.nextMap, sizeof(x2_gameWork.nextMap));
    for (i = 0; x2_XenoActorActiveTable != 0 && i < x2_XenoActorPoolCount; i++) {
        const XenoActor *actor = x2_XenoActorActiveTable[i];

        if (actor == 0)
            continue;
        hash = mix(hash, &i, sizeof(i));
        hash = mix(hash, &actor->position, sizeof(float) * 3);
        hash = mix(hash, &actor->rotation, sizeof(float) * 3);
    }
    for (i = 0; i < 4; i++) {
        const XglCamera *camera = x2_xglStudioGetCamera2(i);

        if (camera != 0) {
            hash = mix(hash, &camera->travel.position, sizeof(float) * 3);
            hash = mix(hash, &camera->travel.rotation, sizeof(float) * 3);
        }
    }
    for (thread = x2_script_thread_next(0); thread != 0; thread = x2_script_thread_next(thread)) {
        int index = x2_script_thread_index(thread);

        hash = mix(hash, &index, sizeof(index));
        hash = mix(hash, &thread->pc, sizeof(thread->pc));
        hash = mix(hash, &thread->status, sizeof(thread->status));
    }
    return hash;
}

static void check_softlock(void *user, const ZdbgDetectorContext *context) {
    /* The render step after a turn reads the game's pad record when its frame holds the start of a logic frame
     * (x2_xglRenderFrame), and the record keeps that read on the frames after it. The next turn hands over that frame,
     * so the presses count on the turn whose handed frame holds a logic frame's start, once per read, at any frame
     * rate. */
    int read = x2_xglStepHandedSpan().ticks != 0;
    int field;

    (void)user;
    field = game_time_runs() && !(x2_gameWork.control & CONTROL_MAP_LOADED) && x2_xglCdSyncDone() &&
            x2_debug_gate_wait_reason() != 0 && !player_asked();
    x2_detect_softlock_step(x2_detect_game_frame(context->frame), field, field && read ? x2_PadData[0].pressed : 0u,
                            field && read ? x2_PadData[0].directionPressed : 0u, field ? scene_signature() : 0u);
}

/* ---- Sound voices ----
 *
 * A note that finds no free voice takes one that still sounds, in the original driver as here. Only a
 * second with every voice sounding is worth a note: the person may miss a sound. */

#define VOICES_FULL_FRAMES SECONDS(1)

static struct {
    uint64_t frame;
    uint64_t full;
    int map_id;
    int reported;
} sVoices;

void x2_detect_voices_step(uint64_t frame, int sounding, int total, int map_id) {
    uint64_t elapsed = frames_since(frame, sVoices.frame);

    sVoices.frame = frame;
    if (map_id != sVoices.map_id) {
        sVoices.map_id = map_id;
        sVoices.reported = 0;
    }
    if (total <= 0 || sounding < total) {
        sVoices.full = 0;
        return;
    }
    /* A second of every voice sounding starts at one frame, as at 30 frames a second, and not at the logic frames
     * since the last check: after a reset those are all of them. */
    sVoices.full = sVoices.full != 0 ? sVoices.full + elapsed : 1;
    if (sVoices.full >= VOICES_FULL_FRAMES && !sVoices.reported) {
        sVoices.reported = 1;
        zdbg_problem(&kVoices, "all %d voices sounded for %llu s in place %d", total,
                     (unsigned long long)(sVoices.full / 30u), map_id);
    }
}

static void check_voices(void *user, const ZdbgDetectorContext *context) {
    int total;
    int sounding = voices_sounding(&total);

    (void)user;
    x2_detect_voices_step(x2_detect_game_frame(context->frame), sounding, total,
                          x2_boot_in_game() ? x2_gameWork.mapId : -1);
}

/* ---- Registration ---- */

void x2_detectors_reset(void) {
    memset(sWaits, 0, sizeof(sWaits));
    sWaitFrame = 0;
    memset(&sStall, 0, sizeof(sStall));
    memset(&sLoad, 0, sizeof(sLoad));
    memset(&sBattle, 0, sizeof(sBattle));
    memset(sLimits, 0, sizeof(sLimits));
    memset(&sValues, 0, sizeof(sValues));
    memset(&sFall, 0, sizeof(sFall));
    memset(&sSoft, 0, sizeof(sSoft));
    memset(&sVoices, 0, sizeof(sVoices));
    x2_detector_hooks_reset();
}

static void reset_detector(void *user) {
    (void)user;
    x2_detectors_reset();
}

/* The detectors, in the order of the registry. */
typedef struct DetectorEntry {
    const char *id;
    void (*check)(void *user, const ZdbgDetectorContext *context);
    const void *user;
} DetectorEntry;

static const DetectorEntry kDetectors[] = {
    {"x2.script.guard", arm, &kHookIds[X2_HOOK_GUARD]},
    {"x2.script.no_yield", arm, &kHookIds[X2_HOOK_NO_YIELD]},
    {"x2.script.fatal", arm, &kHookIds[X2_HOOK_FATAL]},
    {"x2.missing_native", arm, &kHookIds[X2_HOOK_NATIVE]},
    {"x2.file.missing", arm, &kHookIds[X2_HOOK_FILE]},
    {"x2.heap.assert", arm, &kHookIds[X2_HOOK_HEAP]},
    {"x2.save.read", arm, &kHookIds[X2_HOOK_SAVE]},
    {"x2.script.wait", check_waits, 0},
    {"x2.scene.stall", check_stall, 0},
    {"x2.scene.load", check_load, 0},
    {"x2.battle.stall", check_battle, 0},
    {"x2.limits", check_limits, 0},
    {"x2.values", check_values, 0},
    {"x2.fell", check_fall, 0},
    {"x2.softlock", check_softlock, 0},
    {"x2.sound.voices", check_voices, 0},
};

#define DETECTOR_COUNT ((int)(sizeof(kDetectors) / sizeof(kDetectors[0])))

static void add_detector(const DetectorEntry *entry) {
    ZdbgDetectorDesc d;
    char key[64];

    memset(&d, 0, sizeof(d));
    /* The label's key is the id with "detector" in place of the game's prefix. */
    snprintf(key, sizeof(key), "x2.detector.%s", entry->id + 3);
    d.id = entry->id;
    d.label_key = key;
    d.audience = ZDBG_FOR_TESTER;
    d.period_turns = 1;
    d.check = entry->check;
    d.reset = reset_detector;
    d.user = (void *)entry->user;
    zdbg_add_detector(&d);
}

/* The developer action "x2.detectors name=ID on=0|1": switches one of the game's detectors, or all of
 * them with the name "all", from the command line or the console. */
static const ZdbgParam kSwitchParams[] = {
    {"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
    {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
};

static int run_switch(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const char *name = texts[0];
    int i, count = 0;

    (void)user;
    for (i = 0; i < DETECTOR_COUNT; i++) {
        if (name[0] == 0 || strcmp(name, "all") == 0 || strcmp(name, kDetectors[i].id) == 0) {
            zdbg_detector_set_enabled(kDetectors[i].id, values[1] != 0);
            count++;
        }
    }
    if (count == 0) {
        snprintf(result, size, "The game has no detector %s.", name);
        return Z_ERROR_NOT_FOUND;
    }
    snprintf(result, size, "%d of the game's detectors switched %s.", count, values[1] ? "on" : "off");
    return Z_OK;
}

static void add_switch_action(void) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = "x2.detectors";
    a.label_key = "Switch the game's detectors";
    a.help_key = "x2.detectors name=x2.softlock on=0 switches one detector off; name=all switches all of them.";
    a.audience = ZDBG_FOR_DEVELOPER;
    a.params = kSwitchParams;
    a.param_count = 2;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.run = run_switch;
    zdbg_add_action(&a);
}

static void add_watch(const char *id, const char *label_key, ZdbgUnit unit, double limit, double (*get)(void *),
                      intptr_t which) {
    ZdbgWatchDesc w;

    memset(&w, 0, sizeof(w));
    w.id = id;
    w.label_key = label_key;
    w.group = ZDBG_GROUP_STATE;
    w.unit = unit;
    w.limit = limit;
    w.warn_at = limit * LIMIT_CLOSE;
    w.error_at = limit;
    w.get = get;
    w.user = (void *)which;
    zdbg_add_watch(&w);
}

/* ---- The limits panel: the counterpart of Episode I's resource table ---- */

static void limit_row(const char *label, double used, double limit, ZdbgUnit unit) {
    ZdbgState state = ZDBG_STATE_GOOD;

    if (limit > 0.0 && used >= limit)
        state = ZDBG_STATE_ERROR;
    else if (limit > 0.0 && used >= limit * LIMIT_CLOSE)
        state = ZDBG_STATE_WARNING;
    zdbg_meter(label, used, limit, unit, state);
}

static void draw_limits(void *user) {
    char name[64];
    int heap, size, blocks, used, total, limit;
    (void)user;

    zdbg_text_wrapped("%s", zstr_get("x2.debug.limits.intro"));
    zdbg_text("%s", zstr_get("x2.debug.limits.heaps"));
    for (heap = 0; heap < HEAP_COUNT; heap++) {
        used = x2_RgHeapUsage((unsigned)heap, &size, &blocks);
        if (used < 0)
            continue;
        snprintf(name, sizeof(name), "%s %d (%d %s)", zstr_get("x2.debug.limits.heap"), heap, blocks,
                 zstr_get("x2.debug.limits.blocks"));
        limit_row(name, used, size, ZDBG_UNIT_BYTES);
    }
    if (x2_nmlModelQueueUsage != 0) {
        for (heap = 0; heap < 2; heap++) {
            used = x2_nmlModelQueueUsage(heap, &limit);
            if (used < 0)
                continue;
            snprintf(name, sizeof(name), "%s %d", zstr_get("x2.debug.limits.queue"), heap);
            limit_row(name, used, limit, ZDBG_UNIT_COUNT);
        }
    }
    zdbg_separator();
    zdbg_text("%s", zstr_get("x2.debug.limits.tables"));
    limit_row(zstr_get("x2.debug.limits.stack"), stack_deepest(), SB_STACK_WORDS, ZDBG_UNIT_COUNT);
    if (!x2_boot_in_game())
        return;
    limit_row(zstr_get("x2.debug.limits.actors"), actors_in_use(), x2_XenoActorPoolCount, ZDBG_UNIT_COUNT);
    limit_row(zstr_get("x2.debug.limits.records"), records_in_use(), RECORD_COUNT, ZDBG_UNIT_COUNT);
    limit_row(zstr_get("x2.debug.limits.effects"), effects_in_use(), x2_sefEffectRecordCount, ZDBG_UNIT_COUNT);
    limit_row(zstr_get("x2.debug.limits.threads"), threads_in_use(), SB_THREAD_COUNT, ZDBG_UNIT_COUNT);
    used = voices_sounding(&total);
    limit_row(zstr_get("x2.debug.limits.voices"), used, total, ZDBG_UNIT_COUNT);
}

static void add_limits_panel(void) {
    ZdbgPanelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.id = "x2.limits";
    desc.title_key = "x2.debug.panel.limits";
    desc.group = ZDBG_GROUP_STATE;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.help_key = "x2.debug.panel.limits.help";
    desc.draw = draw_limits;
    zdbg_add_panel(&desc);
}

void x2_detectors_register(void) {
    int i;

    add_limits_panel();
    for (i = 0; i < DETECTOR_COUNT; i++)
        add_detector(&kDetectors[i]);
    add_switch_action();

    add_watch("x2.heap4", "x2.watch.heap4", ZDBG_UNIT_BYTES, 0, watch_heap, 4);
    add_watch("x2.heap5", "x2.watch.heap5", ZDBG_UNIT_BYTES, 0, watch_heap, 5);
    add_watch("x2.effect_records", "x2.watch.effect_records", ZDBG_UNIT_COUNT, 64, watch_effects, 0);
    add_watch("x2.voices", "x2.watch.voices", ZDBG_UNIT_COUNT, X2_SND_VOICES, watch_voices, 0);
    add_watch("x2.script_stack", "x2.watch.script_stack", ZDBG_UNIT_COUNT, SB_STACK_WORDS, watch_stack, 0);
}
