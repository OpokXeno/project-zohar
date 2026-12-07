#include "common.h"

#include "shared.h"
#include "main/undulate.h"
#include "quadword.h"
#include "vu0_macro.h"
typedef int s32;

typedef float f32;

typedef struct SpawnRequest {
    u32 kind;  /* +0x00 */
    s32 state; /* +0x04 */
    unsigned char unmodeled_08[0x10 - 0x08];
    AlignedVector4 position; /* +0x10 */
    AlignedVector4 offset;   /* +0x20 */
    f32 extent;              /* +0x30 */
    f32 sinCos;              /* +0x34 */
    f32 angle;               /* +0x38 */
} SpawnRequest;

void *x3_RgDispModelAlloc(s32);

typedef struct MotionRecord {
    unsigned char unmodeled_00[0x40];
} MotionRecord;

typedef struct SpawnVector4 {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} SpawnVector4;

typedef struct {
    SpawnVector4 m[4];
} SpawnMatrix4;

enum SpawnModelKind { SPAWN_MODEL_KIND_NONE, SPAWN_MODEL_KIND_WIDTH = 0x7fffffff };

enum SpawnActorFlagsKind { SPAWN_ACTOR_FLAGS_NONE, SPAWN_ACTOR_FLAGS_WIDTH = 0x7fffffff };

typedef struct SpawnModel {
    s32 unmodeled_00;
    s32 modelKind; /* +0x04: set from the decoded record word 0 */
    u8 unmodeled_08[8];
    union {
        SpawnVector4 vector;
        s32 words[4];
    } extents;             /* +0x10: kept as a union, the word view decides the emitted order */
    SpawnVector4 position; /* +0x20 */
    SpawnVector4 vector30;
    SpawnVector4 angle;    /* +0x40 */
    SpawnVector4 rotation; /* +0x50 */
    SpawnVector4 vector60;
    SpawnVector4 vector70;
    SpawnVector4 scale;
    s32 drawFlags;
    u8 unmodeled_94[8];
    s16 unk_9C;
    s16 unk_9E;
    f32 unk_A0;
    u8 unmodeled_A4[0xf8 - 0xa4];
    s32 unk_F8;
    u8 unmodeled_FC[0x12c - 0xfc];
    f32 unk_12C;
    u8 unmodeled_130[0x4ec - 0x130];
    s32 unk_4EC;
    u8 unmodeled_4F0[0x510 - 0x4f0];
    void *unk_510;
    u8 unmodeled_514[0x528 - 0x514];
    void *unk_528;
} SpawnModel;

typedef struct SpawnActorState {
    s32 displayIndex;
    u8 *record;
    SpawnMatrix4 *sourceMatrix;
    s32 pad;
    SpawnMatrix4 matrix;
    enum SpawnStateWordKind { SPAWN_STATE_WORD_NONE, SPAWN_STATE_WORD_WIDTH = 0x7fffffff } unk_50, unk_54, unk_58;
} SpawnActorState;

typedef struct SpawnMotionState {
    MotionRecord motion;
    AlignedVector4 delta;
} SpawnMotionState;

typedef struct SpawnEffectSlot {
    unsigned char unmodeled_00[0x54];
    s32 sefEffectHandle; /* +0x54 */
    s32 voiceHandle;     /* +0x58 */
    s32 voiceCountdown;  /* +0x5C */
} SpawnEffectSlot;

typedef struct SpawnActor {
    enum SpawnActorFlagsKind flags;
    unsigned char unmodeled_04[0x08 - 0x04];
    s32 stateFlags; /* +0x08: bit 0 gates the update */
    unsigned char unmodeled_0C[0x10 - 0x0C];
    enum SpawnModelKind kind; /* +0x10 */
    s32 ownerModel;           /* +0x14: non-zero stops the update */
    unsigned char unmodeled_18[0x1C - 0x18];
    void (*update)();  /* +0x1C */
    void (*release)(); /* +0x20 */
    SpawnModel *actor; /* +0x24 */
    s32 key;           /* +0x28 */
    unsigned char unmodeled_2C[0x30 - 0x2C];
    s32 actorHandle; /* +0x30: result of slotBindingClaim on the actor */
    s32 drawHandle;  /* +0x34 */
    unsigned char unmodeled_38[0x40 - 0x38];
    SpawnVector4 position; /* +0x40 */
    SpawnVector4 vector50; /* +0x50 */
    SpawnVector4 rotation; /* +0x60 */
    SpawnVector4 vector70; /* +0x70 */
    SpawnVector4 scale;    /* +0x80 */
    unsigned char unmodeled_90[0x130 - 0x90];
    void *effectHandle; /* +0x130 */
    f32 halfScale;      /* +0x134 */
    unsigned char unmodeled_138[0x150 - 0x138];
    union {
        SpawnActorState bound;
        SpawnMotionState spawned;
        SpawnEffectSlot effects;
    } state; /* +0x150: kept as a union, the two spawners lay it out differently */
} SpawnActor;
void x3_locatorUpdate(SpawnActor *object);
void x3_locatorRecordSetPoints();
void x3_locatorRecordSetKind(void *, s32);
void x3_locatorRecordSetButtonMask(void *, s32);
void x3_locatorRecordSetHalfHeight(void *, f32);
void x3_locatorRecordSetFacing(void *, f32);
void x3_locatorRecordSetFanAngle(void *, f32);

/* destination = left - right on xyz (VU0 vsub.xyz); the stored w lane is left's w. */
static inline void spawnVectorSubtract(AlignedVector4 *destination, AlignedVector4 *left, AlignedVector4 *right) {
    __asm__ __volatile__("lqc2 $vf1,0(%5)\n"
                         "lqc2 $vf2,0(%6)\n"
                         "vsub.xyz $vf1,$vf1,$vf2\n"
                         "sqc2 $vf1,0(%4)\n"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(left), "r"(right));
}

/* Creates a locator (kind 0x1000, native setLocator): an invisible area trigger, a unit with no actor whose position is
 * the first point; the kind block holds the 0x40-byte motion probe record (two points, probe type, angle with sine and
 * cosine, width). Nothing moves. */
s32 x3_locatorCreate(SpawnRequest *spawnRequest) {
    SpawnActor *spawnActor;
    SpawnMotionState *motionState;
    s32 modelKind;

    spawnActor = x3_RgDispModelAlloc(spawnRequest->kind);
    if (spawnActor == 0) {
        return 0;
    }
    modelKind = spawnRequest->kind;
    spawnActor->kind = 0x1000;
    spawnActor->update = x3_locatorUpdate;
    spawnActor->key = modelKind;
    QuadwordCopyT0(&spawnActor->position, &spawnRequest->position);
    motionState = &spawnActor->state.spawned;
    spawnVectorSubtract(&spawnActor->state.spawned.delta, &spawnRequest->offset, &spawnRequest->position);
    memset(motionState, 0, 0x40);
    x3_locatorRecordSetPoints(motionState, &spawnRequest->position, &spawnRequest->offset);
    x3_locatorRecordSetKind(motionState, spawnRequest->state);
    x3_locatorRecordSetButtonMask(motionState, 0x20);
    x3_locatorRecordSetFanAngle(motionState, spawnRequest->angle);
    x3_locatorRecordSetFacing(motionState, spawnRequest->sinCos);
    x3_locatorRecordSetHalfHeight(motionState, spawnRequest->extent);
    return 1;
}

typedef signed char s8;

typedef short s16;

typedef unsigned short u16;

typedef struct GameLoopState {
    s32 loopFlags; /* +0x00: bit 0x800 stops the scan */
} GameLoopState;

extern unsigned char x3_gGameLoopRuntimeStorage[];
void x3_locatorFrameSet(MotionRecord *motion);

typedef struct DispModelState {
    unsigned char unmodeled_000[4];
    s32 field04; /* +0x04: the first word of actorExtentShapeFromName's output */
    unsigned char unmodeled_008[0x1C - 0x08];
    f32 scale; /* +0x1C */
    unsigned char unmodeled_020[0x50 - 0x20];
    f32 angle50; /* +0x50 */
    f32 angle54; /* +0x54 */
    unsigned char unmodeled_058[0x6A0 - 0x58];
    unsigned char collision[0x6AA - 0x6A0];
    s16 counter6AA; /* +0x6AA: cleared to 0 by breakablePartBindGround */
    unsigned char unmodeled_6AC[0x6B3 - 0x6AC];
    s8 mode6B3; /* +0x6B3: set to 3 by breakablePartBindGround */
    unsigned char unmodeled_6B4[0x6BC - 0x6B4];
    MapRecordGroup *allocatedHandle; /* +0x6BC: the allocatedHandle allocated by mapRecordGroupFind */
    unsigned char unmodeled_6C0[0x6CC - 0x6C0];
    f32 savedScale; /* +0x6CC: a copy of scale */
} DispModelState;

typedef struct DispModelTail {
    unsigned char unmodeled_00[0x08];
    s32 unk_08; /* +0x158 */
} DispModelTail;

typedef struct DispModel {
    s32 flags; /* +0x00 */
    unsigned char unmodeled_04[0x08 - 0x04];
    s32 unk_08; /* +0x08: bit 2 is set on the target entry */
    unsigned char unmodeled_0C[0x24 - 0x0C];
    DispModelState *modelState; /* +0x24 */
    s32 unk_28;                 /* +0x28 */
    s32 bindValue;              /* +0x2C */
    s32 drawHandle;             /* +0x30: released with slotReleaseBinding, then set to -1 */
    s32 displayEntryKey;        /* +0x34: looked up with RgDispModelFindByKey */
    unsigned char unmodeled_38[0x50 - 0x38];
    unsigned char unk_50[0x150 - 0x50]; /* +0x50: an address passed to locatorTriggerTest */
    DispModelTail tail;                 /* +0x150 */
} DispModel;

typedef struct DispModelEntry {
    s32 ownerFlags; /* +0x00: bit 0x40 is set by breakablePartUpdate */
    unsigned char unmodeled_04[0x10 - 0x04];
    s32 kind; /* +0x10: 0x200 for the entries breakableDetachOpenBox releases */
    unsigned char unmodeled_14[0x150 - 0x14];
    u16 flags; /* +0x150: bit 0x10 is tested */
} DispModelEntry;

DispModel *x3_RgDispModelNextByKind(s32 type, DispModel *previous);
s32 x3_locatorTriggerTest(DispModelState *modelState, void *area, float scale);
void x3_sbEventMessagePost(s32 a, s32 b, s32 key);
DispModelEntry *x3_RgDispModelFindByKey(s32);

/* Locator update: makes its record the current probe and returns at once while loop flag 0x800 or slot flag 0x800 is
 * set; otherwise tests every character (kind mask 0x7) with locatorTriggerTest, scale 5.0 for an E.S. character (flag
 * 0x100), and sends event 1 to the place script on a match. */
void x3_locatorUpdate(SpawnActor *spawnActor) {
    DispModelTail *modelTail;
    DispModel *displayModel;
    DispModel *ownerModel;
    MotionRecord *motionState;
    float scale;

    displayModel = 0;
    motionState = &spawnActor->state.spawned.motion;
    /* kept: the lookup returns the entry view; ownerModel is compared with DispModel pointers */
    ownerModel = (DispModel *)x3_RgDispModelFindByKey(0);
    x3_locatorFrameSet(motionState);
    if ((*(GameLoopState *)x3_gGameLoopRuntimeStorage).loopFlags & 0x800) {
        return;
    }
    if (spawnActor->flags & 0x800) {
        return;
    }
    for (; (displayModel = x3_RgDispModelNextByKind(7, displayModel)) != 0;) {
        if (displayModel == ownerModel) {
            modelTail = &displayModel->tail;
            if (!(displayModel->flags & 0x400000)) {
                continue;
            }
            if (modelTail->unk_08 != 0) {
                continue;
            }
        }
        if (displayModel->flags & 0x100) {
            scale = 5.0f;
        } else {
            scale = 1.0f;
        }
        if (x3_locatorTriggerTest(displayModel->modelState, displayModel->unk_50, scale) != 0) {
            if (displayModel == ownerModel) {
                displayModel->unk_08 |= 2;
            }
            x3_sbEventMessagePost(1, displayModel->unk_28, spawnActor->key);
        }
    }
}

typedef struct StateBitTable {
    unsigned char unmodeled_000[0x310];
    unsigned int bits[1]; /* indexed by bit index >> 5; longer in the original */
} StateBitTable;

typedef struct SpawnMatrixTable {
    unsigned char unmodeled_00[0x68];
    s32 matricesOffset; /* +0x68: byte offset of the matrix array from the table */
} SpawnMatrixTable;

typedef struct StateBlock {
    unsigned char unmodeled_000[0x830];
    StateBitTable *bitTable; /* +0x830 */
    unsigned char unmodeled_834[0xC94 - 0x834];
    s32 displayCount;              /* +0xC94 */
    unsigned char *displayRecords; /* +0xC98: 112-byte records */
    SpawnMatrixTable *matrixTable; /* +0xC9C: 64-byte matrices */
} StateBlock;

typedef struct SpawnDecodeOut {
    s32 modelKind;
    s32 unmodeled_04[3];
    SpawnVector4 extents;
    enum SpawnDecodeWordKind { SPAWN_DECODE_WORD_NONE, SPAWN_DECODE_WORD_WIDTH = 0x7fffffff } unk_20, unk_24;
    s32 unk_28;
    s32 unk_2C;
} SpawnDecodeOut;

void x3_breakablePartUpdate(SpawnActor *object);

typedef struct BitIndexedObject {
    unsigned char unmodeled_000[0x150];
    s32 bitIndex; /* +0x150 */
} BitIndexedObject;

/* Release handler of a breakable part: sets the bit of the part in the visibility mask of the map model, so the part
 * disappears. */
void x3_breakablePartRelease(BitIndexedObject *obj);
s32 x3_actorExtentShapeFromName(SpawnDecodeOut *, unsigned char *);
SpawnModel *x3_XenoActorAlloc();
void x3_mapUnitRelease(void *);
void x3_MMathCalcAngleMatrixZ(void *, void *);
void x3_MMathRotateMatrixY(void *, void *, f32);
void x3_MMathRotateMatrixX(void *, void *, f32);
s32 x3_slotBindingClaim(s32 channelId);
void x3_slotSetValueSelector(s32, s32);
void x3_slotApplyPendingFlags(s32);
void x3_slotMarkPending(s32);

void x3_breakablePartBindGround(DispModel *dispModel, s32 bindValue);
StateBlock *x3_stateBlockGet();

/* Stores the all-ones vector: vmaxw.xyzw takes the max with vf0.w (1.0) in every lane. */
static inline void spawnVectorSetOne(SpawnVector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores VU0 vf0, the constant (0, 0, 0, 1) of the hardware; the name keeps the zero xyz. */
static inline void spawnVectorZero(SpawnVector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(destination) : "memory");
}

/* Copies the four words of source to destination through $8 (lq/sq). */
static inline void spawnVectorCopy(SpawnVector4 *destination, SpawnVector4 *source) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)" : : "r"(destination), "r"(source) : "$8", "memory");
}

/* Stores the translation row (fourth row at +0x30) of the 4x4 matrix source into destination, with w set from vf0.w
 * (1.0). */
static inline void spawnMatrixCopyTranslation(SpawnVector4 *destination, SpawnMatrix4 *source) {
    __asm__ __volatile__("lqc2 $vf1, 0x30(%5)\n vmove.w $vf1,$vf0\n sqc2 $vf1, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source));
}

/* Copies the 64-byte matrix source to destination as four quadword rows through $8-$11. */
static inline void spawnMatrixCopy(SpawnMatrix4 *destination, SpawnMatrix4 *source) {
    __asm__ __volatile__("lq $8,0(%1)\n lq $9,0x10(%1)\n lq $10,0x20(%1)\n lq $11,0x30(%1)\n sq $8,0(%0)\n sq "
                         "$9,0x10(%0)\n sq $10,0x20(%0)\n sq $11,0x30(%0)"
                         :
                         : "r"(destination), "r"(source)
                         : "$8", "$9", "$10", "$11", "memory");
}

typedef struct SpawnSlotRequest {
    s32 kind;         /* kind of the slot object to allocate */
    s32 displayIndex; /* index into the display records */
} SpawnSlotRequest;

/* Creates a breakable part (kind 0x10, native setNumber argument 3 is the part index): the part must exist in the part
 * table of the stage state; it copies the part matrix, decodes the shape from the part name (actorExtentShapeFromName),
 * creates the actor and clears the visibility bit of the part so it is drawn. */
int x3_breakablePartCreate(SpawnSlotRequest *bindRequest) {
    SpawnDecodeOut decoded;
    StateBlock *displayStateBlock = x3_stateBlockGet();
    SpawnActor *spawnActor;
    SpawnModel *model;
    if (bindRequest->displayIndex < 0 || bindRequest->displayIndex >= displayStateBlock->displayCount) {
        return 0;
    }
    spawnActor = x3_RgDispModelAlloc(bindRequest->kind);
    if (spawnActor == 0) {
        return 0;
    }
    {
        SpawnActorState *boundState = &spawnActor->state.bound;
        spawnActor->key = bindRequest->kind;
        spawnActor->flags |= 0x210000;
        spawnActor->kind = 0x10;
        spawnActor->update = x3_breakablePartUpdate;
        spawnActor->release = x3_breakablePartRelease;
        boundState->displayIndex = bindRequest->displayIndex;
        boundState->record = displayStateBlock->displayRecords + boundState->displayIndex * 112;
        boundState->sourceMatrix =
            (SpawnMatrix4 *)((u8 *)displayStateBlock->matrixTable + displayStateBlock->matrixTable->matricesOffset) +
            bindRequest->displayIndex;
        spawnMatrixCopy(&boundState->matrix, boundState->sourceMatrix);
        x3_actorExtentShapeFromName(&decoded, boundState->record);
        if (decoded.unk_2C == 0) {
            spawnActor->flags &= ~0x210000;
        }
        boundState->unk_50 = decoded.unk_20;
        boundState->unk_54 = decoded.unk_24;
        boundState->unk_58 = decoded.unk_28;
        model = x3_XenoActorAlloc();
        spawnActor->actor = model;
        if (model == 0) {
            x3_mapUnitRelease(spawnActor);
            return 0;
        }
        spawnVectorZero(&model->extents.vector);
        model->modelKind = decoded.modelKind;
        spawnVectorCopy(&model->extents.vector, &decoded.extents);
        spawnMatrixCopyTranslation(&model->position, boundState->sourceMatrix);
        x3_MMathCalcAngleMatrixZ(&model->rotation, boundState->sourceMatrix);
        spawnVectorSetOne(&model->scale);
        spawnVectorCopy(&spawnActor->position, &model->position);
        spawnVectorCopy(&spawnActor->rotation, &model->rotation);
        spawnVectorCopy(&spawnActor->scale, &model->scale);
        x3_MMathRotateMatrixY(&boundState->matrix, &boundState->matrix, -model->rotation.y);
        x3_MMathRotateMatrixX(&boundState->matrix, &boundState->matrix, -model->rotation.x);
        displayStateBlock->bitTable->bits[boundState->displayIndex >> 5] &= ~(1 << (boundState->displayIndex & 0x1f));
        /* kept: spawnActor is the DispModel that RgDispModelAlloc returns, viewed as SpawnActor here */
        x3_breakablePartBindGround((DispModel *)spawnActor, -1);
        /* kept: slotBindingClaim takes the channel id (tu298.c); the model pointer is passed as its word */
        spawnActor->actorHandle = x3_slotBindingClaim((s32)model);
        x3_slotSetValueSelector(spawnActor->actorHandle, 0);
        x3_slotApplyPendingFlags(spawnActor->actorHandle);
        if (decoded.unk_2C == 0) {
            x3_slotMarkPending(spawnActor->actorHandle);
        }
        return 1;
    }
}

extern f32 x3_gDispModelProbeDelta[];
void x3_UnduCheck();

/* Ground binder of kind 0x10 (breakable parts, bits 0, class 3): stores the id and, when the part has an actor, resets
 * its collision object, sets class 3, binds the ground mesh, saves the radius and probes once on the spot with
 * UnduCheck. */
void x3_breakablePartBindGround(DispModel *dispModel, s32 bindValue) {
    s32 probePosition[4];
    f32 scale;
    void *collision;
    MapRecordGroup *allocatedHandle;
    DispModelState *modelState;

    dispModel->bindValue = bindValue;
    modelState = dispModel->modelState;
    collision = modelState->collision;
    if (modelState != 0) {
        x3_mapCollisionObjectInit(collision);
        modelState->mode6B3 = 3;
        modelState->counter6AA = 0;
        allocatedHandle = x3_mapRecordGroupFind(0x100, dispModel->bindValue);
        scale = modelState->scale;
        modelState->allocatedHandle = allocatedHandle;
        modelState->savedScale = scale;
        x3_UnduCheck(&probePosition[0], x3_gDispModelProbeDelta, collision);
    }
}

void x3_treasureBoxReset(void *);
void x3_slotReleaseBinding(s32);

/* Native sikomi, mode 1: when the unit hidden inside the breakable is a treasure box that is already open (kind 0x200,
 * box flag 0x10), releases the breakable at once and resets the box to its waiting handler (treasureBoxReset). */
void x3_breakableDetachOpenBox(DispModel *dispModel) {
    s32 displayEntryKey;
    DispModelEntry *displayEntry;

    displayEntryKey = dispModel->displayEntryKey;
    if (displayEntryKey != 0) {
        displayEntry = x3_RgDispModelFindByKey(displayEntryKey);
        if ((displayEntry != 0) && (displayEntry->kind == 0x200) && (displayEntry->flags & 0x10)) {
            x3_slotReleaseBinding(dispModel->drawHandle);
            dispModel->drawHandle = -1;
            x3_mapUnitRelease(dispModel);
            x3_treasureBoxReset(displayEntry);
        }
    }
}

/* Release handler of a breakable part: sets the bit of the part in the visibility mask of the map model, so the part
 * disappears. */
void x3_breakablePartRelease(BitIndexedObject *bitIndexedActor) {
    StateBlock *displayStateBlock;
    s32 *bitIndexPtr;
    s32 bitIndexValue;

    bitIndexPtr = &bitIndexedActor->bitIndex;
    displayStateBlock = x3_stateBlockGet();
    bitIndexValue = *bitIndexPtr;
    displayStateBlock->bitTable->bits[bitIndexValue >> 5] |= 1 << (bitIndexValue & 0x1f);
}

f32 x3_standingHeightGet(SpawnModel *actor);
s32 x3_mapUnitFollowGround(SpawnActor *object, f32 scale);
void x3_mapUnitSetPosition(void *owner, void *block);
s32 x3_breakableShakeClassGet(SpawnActor *object);
void x3_breakableVibrationSet(s32 kind);
void x3_breakableDebrisStart(SpawnActor *object, s32 handle);
void x3_seVoiceStartDefault(unsigned int handle);

/* Update handler of a breakable part: follows the ground and runs the break countdown (map-units.md Breaking); at 0 it
 * posts event 0, throws the debris, plays the voice, wakes the unit hidden inside and releases the part. */
void x3_breakablePartUpdate(SpawnActor *spawnActor) {
    SpawnEffectSlot *effectSlot;
    SpawnModel *actor;
    DispModelEntry *displayEntry;
    f32 modelScale;
    s32 actorFlags;
    s32 sefEffectHandle;

    actor = spawnActor->actor;
    effectSlot = &spawnActor->state.effects;
    if (spawnActor->ownerModel != 0) {
        return;
    }
    modelScale = x3_standingHeightGet(actor);
    if (x3_mapUnitFollowGround(spawnActor, modelScale) != 0) {
        x3_mapUnitSetPosition(spawnActor, &actor->position);
    }
    actorFlags = spawnActor->flags;
    if (actorFlags & 0x20) {
        effectSlot->voiceCountdown -= 1;
        if (effectSlot->voiceCountdown <= 0) {
            if ((actorFlags & 0x800) == 0) {
                x3_sbEventMessagePost(0, spawnActor->key, 0);
                actorFlags = spawnActor->flags;
            }
            if (actorFlags & 0x800000) {
                spawnActor->flags = actorFlags & ~0x20;
                if ((spawnActor->stateFlags & 1) == 0) {
                    x3_breakableVibrationSet(x3_breakableShakeClassGet(spawnActor) == 3 ? 1 : 2);
                }
            } else {
                sefEffectHandle = effectSlot->sefEffectHandle;
                spawnActor->flags = actorFlags & ~0x200000;
                if (sefEffectHandle != 0) {
                    x3_breakableDebrisStart(spawnActor, sefEffectHandle);
                }
                if (effectSlot->voiceHandle != 0) {
                    x3_seVoiceStartDefault(effectSlot->voiceHandle);
                }
                if ((spawnActor->stateFlags & 1) == 0) {
                    x3_breakableVibrationSet(x3_breakableShakeClassGet(spawnActor) == 3 ? 1 : 2);
                }
                if (spawnActor->drawHandle != 0) {
                    displayEntry = x3_RgDispModelFindByKey(spawnActor->drawHandle);
                    if (displayEntry != 0) {
                        displayEntry->ownerFlags |= 0x40;
                        x3_mapUnitSetPosition(displayEntry, &spawnActor->position);
                    }
                    spawnActor->drawHandle = 0;
                }
                x3_mapUnitRelease(spawnActor);
            }
        }
    }
}

f32 x3_gDispModelProbeDelta[4] = {0.0f, 0.0f, 0.0f, 1.0f};

f32 x3_gEmitterStartDelta[4] = {0.0f, 0.0f, 0.0f, 1.0f};
