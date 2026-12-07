#include "common.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/sound_driver.h"
#include "shared.h"
#include "main/mapProbeTransform.h"

typedef unsigned char u8;

typedef signed char s8;

typedef short s16;

typedef unsigned short u16;

typedef int s32;

typedef float f32;

/* Stored kind and flag words of a map unit slot; only the declared width matters. */
enum SlotKind { SLOT_KIND_NONE = 0, SLOT_KIND_FLAT_MODEL = 0x10000, SLOT_KIND_WIDTH = 0x7fffffff };

enum SlotFlags { SLOT_FLAGS_NONE = 0, SLOT_FLAGS_WIDTH = 0x7fffffff };

/* The actor a trap draws, allocated by XenoActorAlloc. */
typedef struct SpawnedModel {
    s32 unmodeled_00;
    s32 active; /* +0x04 */
    u8 unmodeled_08[8];
    union {
        Vector4 vector;
        s32 words[4];
    } extents;        /* +0x10: (half scale, 0.15, 0, half scale) */
    Vector4 position; /* +0x20 */
    Vector4 unmodeled_30;
    Vector4 unmodeled_40;
    Vector4 rotation; /* +0x50 */
    Vector4 unmodeled_60;
    Vector4 unmodeled_70;
    Vector4 scale; /* +0x80 */
    s32 drawFlags; /* +0x90: bits 0xC set on creation */
    u8 unmodeled_94[0x6a0 - 0x94];
    u8 collisionObjectHead[0x6aa - 0x6a0]; /* +0x6A0, passed to mapCollisionObjectInit */
    s16 collisionBits;                     /* +0x6AA */
    u8 unmodeled_6AC[0x6b3 - 0x6ac];
    s8 collisionProbeMode; /* +0x6B3 */
    u8 unmodeled_6B4[0x6bc - 0x6b4];
    s32 collisionBlock; /* +0x6BC */
    u8 unmodeled_6C0[0x6cc - 0x6c0];
    f32 copiedScale; /* +0x6CC: copy of the value at +0x10 */
} SpawnedModel;

typedef struct SpawnSlotState {
    s32 spawnParam; /* +0x0: the request word at +0x10 */
    s32 unmodeled_04;
    s32 unmodeled_08;
    s32 clearedWord; /* +0xC: cleared on creation */
} SpawnSlotState;

/* Map unit slot allocated by RgDispModelAlloc (stride 0x230, see rg_dispmodel.c). */
typedef struct SpawnSlot {
    enum SlotFlags flags;
    u8 unmodeled_04[0xC];
    enum SlotKind kind; /* +0x10 */
    u8 unmodeled_14[8];
    void (*update)();    /* +0x1C */
    void (*release)();   /* +0x20 */
    SpawnedModel *model; /* +0x24 */
    s32 slotId;          /* +0x28: the id from mapUnitNextKey */
    s32 objectId;        /* +0x2C */
    u8 unmodeled_30[0x134 - 0x30];
    f32 halfScale; /* +0x134 */
    u8 unmodeled_138[0x150 - 0x138];
    SpawnSlotState state; /* +0x150 */
} SpawnSlot;

typedef struct SpawnRequest {
    Vector4 position;
    s32 spawnParam; /* +0x10 */
    s32 layerId;    /* +0x14 */
} SpawnRequest;

/* The part of the game loop runtime this TU reads. */
typedef struct GameLoopRuntimeView {
    s32 flags;
    u8 unmodeled_04[0x168];
    f32 spawnUnitScale; /* +0x16C */
    u16 spawnedCount; /* +0x170: incremented for every flat slot spawned here, decremented when the final stage releases
                         one */
    u8 unmodeled_172[0x100];
} GameLoopRuntimeView;

extern GameLoopRuntimeView x3_gGameLoopRuntimeStorage;

s32 x3_mapUnitNextKey(void);

SpawnSlot *x3_RgDispModelAlloc(s32 id);

SpawnedModel *x3_XenoActorAlloc(void);

void x3_mapUnitRelease();

s32 x3_residentFilePartGet(s32 index);

void x3_actorModelLocate(SpawnedModel *model, s32 value);

void x3_trapStageStart();

void x3_trapBindGround(SpawnSlot *slot, s32 layerId);

/* Zeroes the 16 bytes at destination with a sqc2 of vf0; the memory clobber keeps the store in program order. */
static inline void ZeroVectorMemory(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores the zero vector (vf0) at destination. */
static inline void ZeroVector(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

/* Copies the 16-byte vector at source to destination with lq/sq through $8 (T0). */
static inline void CopyVectorT0(Vector4 *destination, Vector4 *source) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)" : : "r"(destination), "r"(source) : "$8", "memory");
}

/* Stores (value, value, value, 1) at destination: the float goes through $8 into vf1, and vf0 supplies w. */
static inline void BroadcastScalarXYZ(Vector4 *destination, f32 value) {
    __asm__ __volatile__(
        "mfc1 $8, %5\n qmtc2 $8, $vf1\n vaddx.xyz $vf2, $vf0, $vf1x\n vmove.w $vf2, $vf0\n sqc2 $vf2, 0(%4)"
        : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
        : "r"(destination), "f"(value)
        : "$8");
}

/* Creates a trap (kind 0x10000) with a flat cylinder actor (radius 0.5 * unit scale, height 0.15, hidden) at the
 * request position: reach 3.2 * the unit scale of the game loop block, start delay from the request, first stage
 * trapStageStart, bound to the ground mesh of the player; the trap count of the game loop block increases. */
s32 x3_trapCreate(SpawnRequest *request) {
    SpawnSlot *slot;
    SpawnedModel *model;
    s32 slotId;

    slotId = x3_mapUnitNextKey();
    slot = x3_RgDispModelAlloc(slotId);
    if (slot == 0) {
        return 0;
    }
    {
        SpawnSlotState *state = &slot->state;
        slot->kind = SLOT_KIND_FLAT_MODEL;
        slot->slotId = slotId;
        slot->halfScale = x3_gGameLoopRuntimeStorage.spawnUnitScale * 3.2f;
        slot->update = x3_trapStageStart;
        state->spawnParam = request->spawnParam;
        state->clearedWord = 0;
        model = x3_XenoActorAlloc();
        slot->model = model;
        if (model == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        model->drawFlags |= 0xc;
        ZeroVectorMemory(&model->extents.vector);
        model->active = 0;
        model->extents.vector.x = model->extents.vector.w = x3_gGameLoopRuntimeStorage.spawnUnitScale * 0.5f;
        model->extents.vector.y = 0.15f;
        CopyVectorT0(&model->position, &request->position);
        ZeroVector(&model->rotation);
        BroadcastScalarXYZ(&model->scale, x3_gGameLoopRuntimeStorage.spawnUnitScale);
        x3_actorModelLocate(model, x3_residentFilePartGet(0x16));
        x3_trapBindGround(slot, request->layerId);
        x3_gGameLoopRuntimeStorage.spawnedCount++;
        return 1;
    }
}

s32 x3_mapRecordGroupFind();

void x3_mapCollisionObjectInit();

/* Ground binder of kind 0x10000 (traps, bits 0x102, class 3): stores the ground mesh id in the unit and restarts the
 * collision object of the actor with it. */
void x3_trapBindGround(SpawnSlot *slot, s32 layerId) {
    f32 baseScale;
    s32 collisionBlock;
    s32 storedLayerId;
    SpawnedModel *model;

    storedLayerId = layerId;
    slot->objectId = storedLayerId;
    model = slot->model;
    if (model != 0) {
        x3_mapCollisionObjectInit(model->collisionObjectHead);
        model->collisionBits = 0x102;
        model->collisionProbeMode = 3;
        collisionBlock = x3_mapRecordGroupFind(0x100, slot->objectId);
        baseScale = model->extents.vector.x;
        model->copiedScale = baseScale;
        model->collisionBlock = collisionBlock;
    }
}

struct EffectActor;

typedef struct RgDispModel {
    s32 modelFlags; /* +0x00, bit 0x10000 is set here */
    unsigned char unmodeled_04[0x10 - 0x04];
    s32 kindBits; /* +0x10, ANDed with the iterator kind */
    unsigned char unmodeled_14[0x1C - 0x14];
    void (*handlerFn)(struct EffectActor *self); /* +0x1C */
    unsigned char unmodeled_20[0x230 - 0x20];
} RgDispModel;

RgDispModel *x3_RgDispModelNextByKind(s32 kind, RgDispModel *previous);

void x3_trapStageStun(struct EffectActor *self);

/* Native clearTrap: counts the traps whose update is trapStageStun, flagging each with 0x100000 so it cuts its timer to
 * 30 frames and stuns nobody more. */
s32 x3_trapClearAll(void) {
    RgDispModel *model;
    s32 count;

    count = 0;
    model = 0;
    while ((model = x3_RgDispModelNextByKind(SLOT_KIND_FLAT_MODEL, model)) != 0) {
        if (model->handlerFn == x3_trapStageStun) {
            model->modelFlags |= 0x100000;
            count++;
        }
    }
    return count;
}

typedef struct EffectProgress EffectProgress;

typedef struct EffectState EffectState;

typedef struct EffectActor EffectActor;

struct SefEffectObject;

/* Kind block of a trap at +0x150: start delay, fuse, final-stage timer and the effect (map-units.md Traps). */
struct EffectProgress {
    int startDelay;                       /* +0x00: frames before the first effect, counted down by trapStageStart */
    int hitCount;                         /* +0x04: remaining pad hits, counted down by trapStageFuse */
    int timer;                            /* +0x08: frames left of the final effect */
    struct SefEffectObject *effectObject; /* +0x0C: effect started by mapUnitEffectSpawn */
};

/* The actor of a trap (+0x24 of the slot). */
struct EffectState {
    unsigned char unmodeled_00[0x10];
    union {
        float triggerRadius; /* +0x10 */
        int radiusWord;
    };
    unsigned char unmodeled_14[0xC];
    union {
        Vector4 probePoint; /* +0x20; y is written from the float result */
        int probeWords[4];
    };
    unsigned char unmodeled_30[0x60];
    union {
        int stateFlags; /* +0x90 */
        struct {
            u32 low2 : 2;
            u32 hidden : 1;
            u32 high : 29;
        } bits;
    };
    unsigned char unmodeled_94[0x6A0 - 0x94];
    unsigned char probeRecord[0x10]; /* +0x6A0: passed by address to the probe calls */
};

/* Trap slot (kind 0x10000) allocated by RgDispModelAlloc (stride 0x230, see rg_dispmodel.c). */
struct EffectActor {
    union {
        int flags; /* +0x00 */
        struct {
            u32 low21 : 21;
            u32 stageDone : 1;
            u32 high : 10;
        } bits;
    };
    unsigned char unmodeled_04[0x18];
    void (*update)(EffectActor *self); /* +0x1C */
    unsigned char unmodeled_20[4];
    EffectState *state; /* +0x24 */
    unsigned char unmodeled_28[0x18];
    Vector4 position; /* +0x40 */
    unsigned char unmodeled_50[0x100];
    EffectProgress progress; /* +0x150 */
};

struct SefEffectObject *x3_mapUnitEffectSpawn(u32 id, Vector4 *position);

void x3_trapStageFuse(EffectActor *self);

/* Stage 1 of a trap: counts the start delay down; at 0 the trap can be struck (flag 0x200000), is shown, plays sound
 * 0x12, starts effects 0x10064027 and 0x1006402C and installs trapStageFuse. */
void x3_trapStageStart(EffectActor *self) {
    EffectProgress *progress = &self->progress;

    if (--progress->startDelay > 0) {
        return;
    }
    self->bits.stageDone = 1;
    self->state->bits.hidden = 0;
    self->update = x3_trapStageFuse;
    x3_seVoiceStartDefault(0x12);
    x3_mapUnitEffectSpawn(0x10064027, &self->position);
    progress->effectObject = x3_mapUnitEffectSpawn(0x1006402C, &self->position);
}

float x3_UnduCheck(void *a0, void *a1, void *a2);

void x3_sefHandleSetPosition(void *a0, void *a1);

void x3_sefEffectHandleRelease(struct SefEffectObject *effectObject);

void x3_breakableVibrationSet(int a0);

void x3_trapStageStun(EffectActor *self);

extern f32 x3_gEffectScaleConstant[];

/* Stage 2 of a trap: probes the ground under it each frame; on a strike or shootTrap (flag 0x20) the fuse counts down
 * and at 0 the explosion effect 0x10064028 and sound 0x13 start, the trigger radius grows to four times
 * gEffectScaleConstant[0], the timer is set to 300 frames and trapStageStun is installed. */
void x3_trapStageFuse(EffectActor *self) {
    Vector4 probe;
    int flags;
    int newFlags;
    int hitCount;
    EffectProgress *progress = &self->progress;
    EffectState *state = self->state;

    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(&probe) : "memory");
    /* kept: probeRecord is declared as 0x10 bytes, but the probe takes the 0x2C floor kind view of mapProbeTransform.h,
     * which is not visible here */
    x3_floorKindMoveAlways(&probe, &probe, (struct FloorKindView *)state->probeRecord);
    state->probePoint.y = x3_UnduCheck(&state->probePoint, &probe, state->probeRecord);
    x3_sefHandleSetPosition(progress->effectObject, &state->probePoint);
    flags = self->flags;
    if (!(flags & 0x20)) {
        return;
    }
    newFlags = flags & ~0x200000;
    hitCount = progress->hitCount - 1;
    self->flags = newFlags;
    progress->hitCount = hitCount;
    if (hitCount > 0) {
        return;
    }
    x3_sefEffectHandleRelease(progress->effectObject);
    progress->effectObject = x3_mapUnitEffectSpawn(0x10064028, &self->position);
    x3_seVoiceStartDefault(0x13);
    x3_breakableVibrationSet(1);
    self->update = x3_trapStageStun;
    self->state->triggerRadius = x3_gEffectScaleConstant[0] * 4.0f;
    self->state->stateFlags |= 4;
    progress->timer = 300;
}

typedef struct EffectListEntry {
    int flags; /* +0x00 */
    unsigned char unmodeled_04[0x24];
    int id28; /* +0x28 */
    unsigned char unmodeled_2C[0x40 - 0x2C];
    Vector4 position; /* +0x40 */
} EffectListEntry;

float x3_MMathCalcDist(Vector4 *a, Vector4 *b);

void x3_sefRunEffectFrames(struct SefEffectObject *effectObject, int timer, float remaining, float value);

void x3_characterStunStart(void *entry, int mode);

void x3_sbEventMessagePost(int kind, int value, int extra);

/* Stage 3 of a trap: counts the timer down; unless cut short (flag 0x400000) it stuns every character of kinds 2 and 4
 * inside the radius (effect 0x10064029, event 5) and releases the trap at 0. */
void x3_trapStageStun(EffectActor *self) {
    EffectProgress *progress;
    EffectListEntry *entry;
    int timer;
    int remaining;
    int oldTimer;
    int remainingTimer;
    unsigned short *activeEffectCounter;
    int counterValue;

    progress = &self->progress;
    entry = 0;
    if (self->flags & 0x100000) {
        timer = progress->timer;
        remaining = timer - 30;
        self->flags = (self->flags & 0xFFEFFFFF) | 0x400000;
        if (remaining > 0) {
            progress->timer = timer - remaining;
            x3_sefRunEffectFrames(progress->effectObject, timer, (float)remaining, 10.0f);
            oldTimer = progress->timer;
        } else {
            oldTimer = timer;
        }
    } else {
        oldTimer = progress->timer;
    }
    remainingTimer = oldTimer - 1;
    progress->timer = remainingTimer;
    if (remainingTimer <= 0) {
        /* kept: the u16 counter is read into a temporary through the word view; the plain spawnedCount-- spelling does
         * not match */
        activeEffectCounter = (unsigned short *)&x3_gGameLoopRuntimeStorage;
        counterValue = activeEffectCounter[0xB8];
        activeEffectCounter[0xB8] = counterValue - 1;
        x3_mapUnitRelease(self, oldTimer);
        return;
    }
    if (!(self->flags & 0x400000)) {
        while ((entry = (EffectListEntry *)x3_RgDispModelNextByKind(6, (RgDispModel *)entry)) != 0) {
            if (entry->flags & 0x2000) {
                continue;
            }
            if (!(entry->flags & 0x20)) {
                continue;
            }
            if (x3_MMathCalcDist(&self->position, &entry->position) < self->state->triggerRadius) {
                x3_characterStunStart(entry, 0);
                x3_sbEventMessagePost(5, entry->id28, 0);
            }
        }
    }
}
