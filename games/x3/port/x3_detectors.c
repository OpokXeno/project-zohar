/* The detectors of Episode III, see x3_detectors.h. */
#include "x3_detectors.h"

#include "x3_battle_tools.h"
#include "x3_boot.h"
#include "x3_memory.h"
#include "x3_script_debug.h"
#include "x3_script_hooks.h"
#include "x3_sound.h"
#include "main/gameLoop.h"
#include "main/heap_test.h"
#include "main/poolBlock.h"
#include "main/rg_dispmodel.h"
#include "main/sb_vm.h"
#include "main/sefGeometry.h"
#include "main/xenoActor.h"
#include "main/xglCdReadQueue.h"
#include "main/xgl_2.h"

#include "zohar/za.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Read-only views of main/heap_test.c, main/poolBlock.c, main/xenoActor.c, main/sefEffectRuntime.c. */
#define HEAP_COUNT 6
#define POOL_BLOCK_MAGIC_LIVE 0xAAAA
#define POOL_BLOCK_MAGIC_FREE 0x1111
#define POOL_BLOCK_UNIT_SHIFT 6
#define STUDIO_CAMERAS 2

struct RgHeapBlock {
    struct RgHeapBlock *chainPrev;
    struct RgHeapBlock *chainNext;
    u32 blockLength;
    u16 mark;
    u16 line;
    char module[32];
    u8 magic[16];
} __attribute__((aligned(16)));

struct RgHeap {
    void *top;
    u32 arenaSize;
    struct RgHeapBlock *freeHead;
    struct RgHeapBlock *allocHead;
    int mapStride;
};

typedef struct PoolBlockTag {
    u16 magic;
    u8 unk_02[2];
    s32 blockUnits;
    zref prevRef;
    zref nextRef;
    s32 tagWords[12];
} PoolBlockTag;

_Static_assert(sizeof(PoolBlockTag) == 0x40, "pool block header size");

extern int x3_heapArenaInitialized[HEAP_COUNT];
extern PoolBlockTag *x3_gPoolActiveTagHead;
extern s32 x3_gPoolTotalUnits;
extern XenoActor **x3_XenoActorActiveTable;
extern int x3_XenoActorPoolCount;
extern SefEffectRecord *x3_sefEffectRecords;
extern int x3_sefEffectRecordCount;
extern RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];

/* The game runs 30 logic frames per second: the thresholds are in logic frames. */
#define SECONDS(n) ((uint64_t)(n) * 30u)

/* The logic frames from a detector's last check to this one. The checks run once per main turn, and above the logic
 * rate a main turn comes once per drawn frame: several turns see the same logic frame (four at 120 frames a second),
 * and only the turn on which the count moves on counts it. */
static uint64_t frames_since(uint64_t frame, uint64_t last) {
    return frame > last ? frame - last : 0;
}

/* ---- The problems ---- */

#define PROBLEM(name, id, severity)                                                                                    \
    static const ZdbgProblem name = {id, severity, "x3.problem." id, "x3.problem." id ".advice", 0}

PROBLEM(kWait, "x3.script.wait", ZDBG_WARNING);
PROBLEM(kStall, "x3.scene.stall", ZDBG_WARNING);
PROBLEM(kLoad, "x3.scene.load", ZDBG_WARNING);
PROBLEM(kBattle, "x3.battle.stall", ZDBG_WARNING);
PROBLEM(kHeapClose, "x3.heap.close", ZDBG_WARNING);
PROBLEM(kPoolFull, "x3.pool.full", ZDBG_WARNING);
PROBLEM(kNan, "x3.nan", ZDBG_ERROR);
PROBLEM(kRunaway, "x3.runaway", ZDBG_WARNING);
PROBLEM(kFell, "x3.fell", ZDBG_WARNING);
PROBLEM(kSoftlock, "x3.softlock", ZDBG_WARNING);
PROBLEM(kVoices, "x3.sound.voices", ZDBG_NOTE);

/* ---- Detectors fed by the game's code (x3_detector_hooks.c): their checks arm the hooks ---- */

static const int kHookIds[X3_HOOK_COUNT] = {X3_HOOK_GUARD, X3_HOOK_NO_YIELD, X3_HOOK_FATAL,
                                            X3_HOOK_NATIVE, X3_HOOK_FILE,     X3_HOOK_HEAP,  X3_HOOK_SAVE};

static void arm(void *user, const ZdbgDetectorContext *context) {
    x3_detectorHookArmedUntil[*(const int *)user] = context->frame + X3_HOOK_ARM_FRAMES + 1;
}

/* ---- What the checks read of the game ----
 *
 * The checks of this file read the script machine and nothing else. What they need of the rest of the game (whether game
 * time runs, whether a script holds the place, which place it is) comes through a view that the game gives them once
 * its systems exist (x3_detectors_set_game_view). Without a view game time runs all the time, a place that has script
 * threads counts as held, and the place is -1. */

static const X3DetectGameView *sView;

void x3_detectors_set_game_view(const X3DetectGameView *view) {
    sView = view;
}

/* Game time for the waits and the stalls: the play session runs, no battle, not paused. */
static int game_time_runs(void) {
    return sView == 0 || sView->game_time_runs == 0 || sView->game_time_runs() != 0;
}

static int map_id_now(void) {
    return sView != 0 && sView->map_id != 0 ? sView->map_id() : -1;
}

/* The native a thread waits in, when it does. */
static int thread_native(const SbThread *thread, const char **owner, const char **method) {
    if (((unsigned int)thread->status & 0x80000000u) || !(thread->status & 1) || thread->image == 0)
        return 0;
    return x3_script_native_at(thread, thread->pc, owner, method);
}

/* The natives that run a screen of their own inside the call, with the program's frames going on and no script
 * running until the call returns: the main menu and a shop, which return when the person closes them, and a movie,
 * which returns at its end or when the person skips it. */
static const char *const kScreenNatives[][2] = {{"mm", "OpenMenu"}, {"mm", "OpenShop"}, {"runtime", "mpeg2"}};

static int thread_in_screen(const SbThread *thread) {
    const char *owner, *method;
    size_t i;

    if (!x3_script_native_running(thread, &owner, &method))
        return 0;
    for (i = 0; i < sizeof(kScreenNatives) / sizeof(kScreenNatives[0]); i++) {
        if (strcmp(owner, kScreenNatives[i][0]) == 0 && strcmp(method, kScreenNatives[i][1]) == 0)
            return 1;
    }
    return 0;
}

/* A thread is in a native that runs a screen of its own (kScreenNatives): no script runs until that call returns. */
static int screen_open(void) {
    const SbThread *thread;

    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        if (thread_in_screen(thread))
            return 1;
    }
    return 0;
}

/* A thread that waits in a native of the "talk" owner (the message windows, the menus) waits for the
 * person, and so does a screen that a script opens (screen_open). */
static int player_asked(void) {
    const SbThread *thread;

    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        const char *owner, *method;

        if (thread_native(thread, &owner, &method) && strcmp(owner, "talk") == 0)
            return 1;
    }
    return screen_open();
}

/* ---- Script waits that never end ----
 *
 * A thread that waits in a native for something the scene itself must bring about (a camera move, an
 * actor's motion, a fade) and not for the person. Such a wait that lasts a minute of game time is
 * reported once. Waits for frames and for the windows of the talk natives are not watched, and a menu, a shop or a
 * movie that a script opens (screen_open) does not count: no thread runs inside its call, so no wait can end
 * meanwhile. */

#define WAIT_FRAMES SECONDS(60)
#define WAIT_SLOTS 64

typedef struct WaitSlot {
    X3DetectWait wait;
    uint64_t frames;
    int reported;
    int seen;
} WaitSlot;

static WaitSlot sWaits[WAIT_SLOTS];
static uint64_t sWaitFrame;

void x3_detect_waits_step(uint64_t frame, int counted, const X3DetectWait *waits, int count) {
    uint64_t elapsed = frames_since(frame, sWaitFrame);
    int i, j;

    sWaitFrame = frame;
    for (j = 0; j < WAIT_SLOTS; j++)
        sWaits[j].seen = 0;
    for (i = 0; i < count; i++) {
        const X3DetectWait *w = &waits[i];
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
    static X3DetectWait waits[WAIT_SLOTS];
    const SbThread *thread;
    int count = 0;

    (void)user;
    for (thread = x3_script_thread_next(0); thread != 0 && count < WAIT_SLOTS; thread = x3_script_thread_next(thread)) {
        const char *owner, *method;
        X3DetectWait *w = &waits[count];

        if (!thread_native(thread, &owner, &method) || strcmp(owner, "talk") == 0)
            continue;
        w->thread = x3_script_thread_index(thread);
        w->image = x3_script_image_number(thread->image);
        w->position = thread->pc;
        snprintf(w->what, sizeof(w->what), "%s.%s", owner, method);
        count++;
    }
    x3_detect_waits_step(context->frame, game_time_runs() && !screen_open(), waits, count);
}

/* ---- A place that does nothing ----
 *
 * The scripts call no native for a minute of game time while nothing asks the person for anything (no
 * thread waits in a window native, and none is in a menu, a shop or a movie of kScreenNatives): every thread
 * waits for something that does not come. The same rule ends an automated run with end=1. */

#define STALL_FRAMES SECONDS(60)

static struct {
    uint64_t frame;
    unsigned long calls;
    uint64_t quiet;
    int map_id;
    int reported;
} sStall;

void x3_detect_stall_step(uint64_t frame, int in_scene, unsigned long native_calls, int asked, int map_id) {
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
    /* Only a place that a script holds is watched: with the player in control nothing has to happen. */
    int held = sView != 0 && sView->script_holds_place != 0 ? sView->script_holds_place() : 1;

    (void)user;
    x3_detect_stall_step(context->frame, held && game_time_runs() && x3_script_thread_next(0) != 0,
                         x3_script_native_calls(), player_asked(), map_id_now());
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

void x3_detect_load_step(uint64_t frame, int in_scene, int reading, int map_id) {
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
    x3_detect_load_step(context->frame, x3_boot_in_game(), x3_xglCdReadQueuedCount(0) > 0, map_id_now());
}

/* ---- A battle that does not go on ----
 *
 * An enemy's turn began and for a minute of game time no turn began or ended: the battle waits for
 * something that does not come. After a turn of the party the battle may wait for the person's command,
 * so only an enemy turn is watched. The battle tools feed the hooks: a turn begins when advanceNextUnit
 * picks its unit and ends when its commands have run (contextFinishAdvance), and the end of a battle
 * forgets a turn that the battle left unfinished. */

#define BATTLE_STALL_FRAMES SECONDS(60)

static struct {
    uint64_t progress;
    int reported;
} sBattle;

void x3_detect_battle_step(uint64_t frame, int in_battle, uint64_t progress_frame, int turn_side, int monster_set) {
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
    const int in_battle = x3_boot_in_game() && x3_battle_tools_in_battle() != 0;

    (void)user;
    x3_detect_battle_step(context->frame, in_battle, x3_detect_battle_progress_frame(), x3_detect_battle_turn_side(),
                          GAME_LOOP_BLOCK->param160);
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

void x3_detect_limit_step(const char *name, int map_id, double used, double limit, int bytes) {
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

static int pool_usage(int *total_out, int *blocks_out) {
    const PoolBlockTag *tag = x3_gPoolActiveTagHead;
    int used_units = 0, blocks = 0, guard = 0;

    if (total_out)
        *total_out = x3_gPoolTotalUnits > 0 ? (x3_gPoolTotalUnits << POOL_BLOCK_UNIT_SHIFT) : 0;
    if (blocks_out)
        *blocks_out = 0;
    if (tag == 0 || x3_gPoolTotalUnits <= 0)
        return -1;
    while (tag != 0 && guard++ < 65536) {
        if (tag->magic == POOL_BLOCK_MAGIC_LIVE) {
            used_units += tag->blockUnits + 1;
            blocks++;
        } else if (tag->magic != POOL_BLOCK_MAGIC_FREE) {
            break;
        }
        tag = tag->nextRef != 0 ? (const PoolBlockTag *)zref_to_ptr(tag->nextRef) : 0;
    }
    if (blocks_out)
        *blocks_out = blocks;
    return used_units << POOL_BLOCK_UNIT_SHIFT;
}

static int rg_heap_usage(unsigned heap_id, int *size_out, int *blocks_out) {
    const struct RgHeap *heap;
    const struct RgHeapBlock *head, *cur;
    u32 used = 0;
    int blocks = 0, guard = 0;

    if (size_out)
        *size_out = 0;
    if (blocks_out)
        *blocks_out = 0;
    if (heap_id >= HEAP_COUNT || x3_heapArenaInitialized[heap_id] == 0)
        return -1;
    heap = x3_InstanceOfRgHeapById(heap_id);
    if (heap == 0 || heap->arenaSize == 0)
        return -1;
    if (size_out)
        *size_out = (int)heap->arenaSize;
    head = heap->allocHead;
    if (head != 0) {
        cur = head;
        do {
            used += cur->blockLength;
            blocks++;
            cur = cur->chainNext;
        } while (cur != 0 && cur != head && guard++ < 65536);
    }
    if (blocks_out)
        *blocks_out = blocks;
    return (int)used;
}

static int actors_in_use(void) {
    int i, count = 0;

    if (x3_XenoActorActiveTable == 0)
        return 0;
    for (i = 0; i < x3_XenoActorPoolCount; i++)
        count += x3_XenoActorActiveTable[i] != 0;
    return count;
}

static int effects_in_use(void) {
    int i, count = 0;

    if (x3_sefEffectRecords == 0)
        return 0;
    for (i = 0; i < x3_sefEffectRecordCount; i++)
        count += x3_sefEffectRecords[i].inUse != 0;
    return count;
}

static int voices_sounding(int *total) {
    ZaBank *bank = x3_snd_bank();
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

static int threads_in_use(void) {
    const SbThread *thread;
    int count = 0;

    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread))
        count++;
    return count;
}

/* The deepest operand stack of the threads, in words. */
static int stack_deepest(void) {
    const SbThread *thread;
    int deepest = 0;

    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        if (thread->sp > deepest)
            deepest = thread->sp;
    }
    return deepest;
}

static void check_limits(void *user, const ZdbgDetectorContext *context) {
    char name[40];
    int map_id = map_id_now();
    int heap, size, blocks, used, total;

    (void)user;
    (void)context;
    used = pool_usage(&size, &blocks);
    if (used >= 0 && size > 0)
        x3_detect_limit_step("the upper memory pool", map_id, used, size, 1);
    for (heap = 0; heap < HEAP_COUNT; heap++) {
        used = rg_heap_usage((unsigned)heap, &size, &blocks);
        if (used >= 0 && size > 0) {
            snprintf(name, sizeof(name), "the original's heap %d", heap);
            x3_detect_limit_step(name, map_id, used, size, 1);
        }
    }
    x3_detect_limit_step("the deepest script stack (words)", map_id, stack_deepest(), X3_SB_STACK_WORDS, 1);
    x3_detect_limit_step("the script threads", map_id, threads_in_use(), X3_SB_THREAD_COUNT, 0);
    if (!x3_boot_in_game())
        return;
    x3_detect_limit_step("the actor pool", map_id, actors_in_use(), x3_XenoActorPoolCount, 0);
    x3_detect_limit_step("the effect records", map_id, effects_in_use(), x3_sefEffectRecordCount, 0);
    used = voices_sounding(&total);
    x3_detect_limit_step("the sound voices", map_id, used, total, 0);
}

static double watch_pool(void *user) {
    int size, blocks, used = pool_usage(&size, &blocks);

    (void)user;
    return used >= 0 ? (double)used : 0.0;
}

static double watch_heap(void *user) {
    int size, blocks, used = rg_heap_usage((unsigned)(intptr_t)user, &size, &blocks);

    return used >= 0 ? (double)used : 0.0;
}

static double watch_actors(void *user) {
    (void)user;
    return x3_boot_in_game() ? (double)actors_in_use() : 0.0;
}

static double watch_effects(void *user) {
    (void)user;
    return x3_boot_in_game() ? (double)effects_in_use() : 0.0;
}

static double watch_voices(void *user) {
    int total;

    (void)user;
    return (double)voices_sounding(&total);
}

static double watch_threads(void *user) {
    (void)user;
    return (double)threads_in_use();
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

int x3_detect_values(uint64_t frame, int kind, int index, const char *member, const float *values, int count,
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
void x3_detect_values_end_turn(void) {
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
    int map_id = map_id_now();
    int i;

    (void)user;
    if (!x3_boot_in_game() || x3_XenoActorActiveTable == 0)
        return;
    for (i = 0; i < x3_XenoActorPoolCount && i < VALUE_SLOTS - 8; i++) {
        const XenoActor *actor = x3_XenoActorActiveTable[i];

        if (actor == 0)
            continue;
        x3_detect_values(context->frame, 0, i, "position", &actor->position.x, 3, map_id, 1);
        x3_detect_values(context->frame, 0, i, "rotation", &actor->rotation.x, 3, map_id, 0);
    }
    for (i = 0; i < STUDIO_CAMERAS; i++) {
        const XglCamera *camera = x3_xglStudioGetCamera2(i);

        if (camera == 0)
            continue;
        x3_detect_values(context->frame, 1, VALUE_SLOTS - 8 + i, "position", &camera->travel.position.x, 3, map_id, 1);
        x3_detect_values(context->frame, 1, VALUE_SLOTS - 8 + i, "rotation", &camera->travel.rotation.x, 3, map_id, 0);
    }
    x3_detect_values_end_turn();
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

void x3_detect_fall_step(uint64_t frame, int in_control, int map_id, float height, float ground) {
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

/* ---- A soft lock ----
 *
 * In the field, not paused, nothing loading, a script holds the player (the player is not in control) and
 * nothing asks the person for anything (no window waits for an answer): the person pressed directions
 * and other buttons at least ten times in all, and for 30 s nothing changed: no actor or camera moved,
 * no script thread went on, the place and the game's flags stayed. With the player in control, buttons
 * that do nothing are no sign of a lock. */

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

void x3_detect_softlock_step(uint64_t frame, int field, unsigned buttons_pressed, unsigned directions_pressed,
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

/* The scripts' part of what a person could see change, for the signature of the soft lock: the thread table's records
 * and where each one is. The game mixes its own part (actors, cameras, its flags) into the same hash. */
uint64_t x3_detect_script_signature(uint64_t hash) {
    const SbThread *thread;

    for (thread = x3_script_thread_next(0); thread != 0; thread = x3_script_thread_next(thread)) {
        int index = x3_script_thread_index(thread);

        hash = mix(hash, &index, sizeof(index));
        hash = mix(hash, &thread->pc, sizeof(thread->pc));
        hash = mix(hash, &thread->status, sizeof(thread->status));
    }
    return hash;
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

void x3_detect_voices_step(uint64_t frame, int sounding, int total, int map_id) {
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
    x3_detect_voices_step(context->frame, sounding, total, map_id_now());
}

/* ---- Registration ---- */

void x3_detectors_reset(void) {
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
    x3_detector_hooks_reset();
}

static void reset_detector(void *user) {
    (void)user;
    x3_detectors_reset();
}

/* The detectors, in the order of the registry. The ones whose checks read systems that are still being ported (x3.fell,
 * x3.softlock) are not here yet: their steps above are ready and x3_detectors.h says what each check has to give its
 * step. */
typedef struct DetectorEntry {
    const char *id;
    void (*check)(void *user, const ZdbgDetectorContext *context);
    const void *user;
} DetectorEntry;

static const DetectorEntry kDetectors[] = {
    {"x3.script.guard", arm, &kHookIds[X3_HOOK_GUARD]},
    {"x3.script.no_yield", arm, &kHookIds[X3_HOOK_NO_YIELD]},
    {"x3.script.fatal", arm, &kHookIds[X3_HOOK_FATAL]},
    {"x3.missing_native", arm, &kHookIds[X3_HOOK_NATIVE]},
    {"x3.file.missing", arm, &kHookIds[X3_HOOK_FILE]},
    {"x3.heap.assert", arm, &kHookIds[X3_HOOK_HEAP]},
    {"x3.save.read", arm, &kHookIds[X3_HOOK_SAVE]},
    {"x3.script.wait", check_waits, 0},
    {"x3.scene.stall", check_stall, 0},
    {"x3.scene.load", check_load, 0},
    {"x3.battle.stall", check_battle, 0},
    {"x3.limits", check_limits, 0},
    {"x3.values", check_values, 0},
    {"x3.sound.voices", check_voices, 0},
};

#define DETECTOR_COUNT ((int)(sizeof(kDetectors) / sizeof(kDetectors[0])))

static void add_detector(const DetectorEntry *entry) {
    ZdbgDetectorDesc d;
    char key[64];

    memset(&d, 0, sizeof(d));
    /* The label's key is the id with "detector" in place of the game's prefix. */
    snprintf(key, sizeof(key), "x3.detector.%s", entry->id + 3);
    d.id = entry->id;
    d.label_key = key;
    d.audience = ZDBG_FOR_TESTER;
    d.period_turns = 1;
    d.check = entry->check;
    d.reset = reset_detector;
    d.user = (void *)entry->user;
    zdbg_add_detector(&d);
}

/* The developer action "x3.detectors name=ID on=0|1": switches one of the game's detectors, or all of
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
    a.id = "x3.detectors";
    a.label_key = "Switch the game's detectors";
    a.help_key = "x3.detectors name=x3.script.wait on=0 switches one detector off, name=all switches all of them.";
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

/* ---- The limits panel: the counterpart of Episode I's resource table, here with the script machine's tables ---- */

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
    int heap, size, blocks, used, total;
    (void)user;

    zdbg_text_wrapped("%s", zstr_get("x3.debug.limits.intro"));
    zdbg_text("Heaps and pools");
    used = pool_usage(&size, &blocks);
    if (used >= 0 && size > 0) {
        snprintf(name, sizeof(name), "Upper memory pool (%d blocks)", blocks);
        limit_row(name, used, size, ZDBG_UNIT_BYTES);
    }
    for (heap = 0; heap < HEAP_COUNT; heap++) {
        used = rg_heap_usage((unsigned)heap, &size, &blocks);
        if (used < 0 || size <= 0)
            continue;
        snprintf(name, sizeof(name), "Heap %d (%d blocks)", heap, blocks);
        limit_row(name, used, size, ZDBG_UNIT_BYTES);
    }
    zdbg_separator();
    zdbg_text("%s", zstr_get("x3.debug.limits.tables"));
    limit_row(zstr_get("x3.debug.limits.stack"), stack_deepest(), X3_SB_STACK_WORDS, ZDBG_UNIT_COUNT);
    limit_row(zstr_get("x3.debug.limits.threads"), threads_in_use(), X3_SB_THREAD_COUNT, ZDBG_UNIT_COUNT);
    if (!x3_boot_in_game())
        return;
    limit_row("Actor pool", actors_in_use(), x3_XenoActorPoolCount, ZDBG_UNIT_COUNT);
    limit_row("Effect records", effects_in_use(), x3_sefEffectRecordCount, ZDBG_UNIT_COUNT);
    used = voices_sounding(&total);
    limit_row("Sound voices", used, total, ZDBG_UNIT_COUNT);
}

static void add_limits_panel(void) {
    ZdbgPanelDesc desc;

    memset(&desc, 0, sizeof(desc));
    desc.id = "x3.limits";
    desc.title_key = "x3.debug.panel.limits";
    desc.group = ZDBG_GROUP_STATE;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.help_key = "x3.debug.panel.limits.help";
    desc.draw = draw_limits;
    zdbg_add_panel(&desc);
}

void x3_detectors_register(void) {
    int i;

    add_limits_panel();
    for (i = 0; i < DETECTOR_COUNT; i++)
        add_detector(&kDetectors[i]);
    add_switch_action();
    add_watch("x3.pool", "Upper memory pool", ZDBG_UNIT_BYTES, X3_MEM_UPPER_SIZE, watch_pool, 0);
    add_watch("x3.heap5", "Actor matrix heap 5", ZDBG_UNIT_BYTES, 0, watch_heap, 5);
    add_watch("x3.actors_in_use", "Actor pool slots in use", ZDBG_UNIT_COUNT, 128, watch_actors, 0);
    add_watch("x3.effect_records", "Active effect records", ZDBG_UNIT_COUNT, SEF_EFFECT_RECORD_POOL_COUNT,
              watch_effects, 0);
    add_watch("x3.voices", "Active sound voices", ZDBG_UNIT_COUNT, X3_SND_VOICES, watch_voices, 0);
    add_watch("x3.script_threads_in_use", "Script threads in use", ZDBG_UNIT_COUNT, X3_SB_THREAD_COUNT, watch_threads,
              0);
    add_watch("x3.script_stack", "x3.watch.script_stack", ZDBG_UNIT_COUNT, X3_SB_STACK_WORDS, watch_stack, 0);
}
