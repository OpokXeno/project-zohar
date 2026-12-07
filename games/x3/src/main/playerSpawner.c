#include "common.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/gameLoopRuntime.h"

typedef signed char s8;

typedef short s16;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

typedef struct SpawnVector4 {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} SpawnVector4;

enum SpawnKind { SPAWN_KIND_NONE, SPAWN_KIND_WIDTH = 0x7fffffff };

enum SpawnFlagsKind { SPAWN_FLAGS_NONE, SPAWN_FLAGS_WIDTH = 0x7fffffff };

typedef struct SpawnModel {
    s32 unmodeled_00;
    s32 modelKind; /* +0x04 */
    u8 unmodeled_08[8];
    union {
        SpawnVector4 vector;
        struct {
            f32 x;
            f32 y;
            f32 z;
            f32 w;
        };
        s32 words[4];
    } extents;             /* +0x10: kept as a union, the views decide the emitted order */
    SpawnVector4 position; /* +0x20 */
    SpawnVector4 vector30;
    SpawnVector4 angle;    /* +0x40 */
    SpawnVector4 rotation; /* +0x50 */
    SpawnVector4 vector60;
    SpawnVector4 vector70;
    SpawnVector4 scale; /* +0x80 */
    s32 drawFlags;
    u8 unmodeled_94[8];
    s16 unk_9C;
    s16 unk_9E;
    f32 unk_A0;
    u8 unmodeled_A4[0xf8 - 0xa4];
    s32 unk_F8;
    u8 unmodeled_FC[0x12c - 0xfc];
    f32 unk_12C;
    u8 unmodeled_130[0x2f0 - 0x130];
    s32 flags2F0;
    u8 unmodeled_2F4[0x4ec - 0x2f4];
    s32 flags4EC;
    u8 unmodeled_4F0[0x504 - 0x4f0];
    u8 *payload504;
    u8 *payload508;
    u8 *payload50C;
    void *unk_510;
    s32 child514;
    u8 unmodeled_518[0x528 - 0x518];
    void *unk_528;
    u8 unmodeled_52C[0x530 - 0x52c];
    s32 payload530;
    u8 unmodeled_534[0x6A0 - 0x534];
    u8 setupBlock[0xA];    /* +0x6A0: the block passed to mapCollisionObjectInit */
    s16 emitterStartFlags; /* +0x6AA */
    u8 unmodeled_6AC[0x7];
    s8 startModeId; /* +0x6B3 */
    u8 unmodeled_6B4[0x8];
    MapRecordGroup *emitterEffectHandle; /* +0x6BC */
    u8 unmodeled_6C0[0xC];
    f32 emitterScale; /* +0x6CC */
} SpawnModel;
typedef struct SpawnStateBasic {
    s32 value;
    s32 valueAux;
} SpawnStateBasic;

typedef struct SpawnStateEnumWords {
    s32 value;
    s32 valueAux;
    enum SpawnStateWordKind { SPAWN_STATE_WORD_NONE, SPAWN_STATE_WORD_WIDTH = 0x7fffffff } word08, word0C, word10;
} SpawnStateEnumWords;

typedef struct SpawnStateFull {
    s32 value;
    s32 valueAux;
    s32 word08;
    s32 word0C;
    s32 word10;
    s32 word14;
    f32 unk_18;
    f32 unk_1C;
    f32 unk_20;
    u8 unmodeled_24[0x90 - 0x24];
    s16 unk_90;
    s16 unk_92;
    s32 firstActor;         /* +0x94: released by playerRebuild */
    s32 secondActor;        /* +0x98 */
    SpawnModel *thirdActor; /* +0x9C: made by trapAimMarkerCreate */
} SpawnStateFull;

typedef struct EmitterSlotState {
    s32 emitterId; /* +0x00 */
    s32 unk_04;
    s32 sefEffectCountdown; /* +0x08 */
    s32 sefEffectHandle;    /* +0x0C */
    s32 voiceHandle;        /* +0x10 */
    s32 voiceCountdown;     /* +0x14 */
    f32 unk_18;
    f32 unk_1C;
    f32 unk_20;
    unsigned char unk_24[0x90 - 0x24];
    s16 unk90;
    s16 unk92;
    s32 firstActor;  /* +0x94 */
    s32 secondActor; /* +0x98 */
    s32 unk_9C;
} EmitterSlotState;

typedef struct SpawnActor {
    enum SpawnFlagsKind flags;
    unsigned char unmodeled_04[0x08 - 0x04];
    s32 stateFlags; /* +0x08: bit 0 gates the slot routine */
    unsigned char unmodeled_0C[0x10 - 0x0C];
    enum SpawnKind kind; /* +0x10 */
    s32 ownerModel;      /* +0x14: non-zeroFloat stops the update */
    unsigned char unmodeled_18[0x1C - 0x18];
    void (*update)();  /* +0x1C */
    void (*release)(); /* +0x20 */
    SpawnModel *actor; /* +0x24 */
    s32 key;           /* +0x28 */
    s32 emitterKind;   /* +0x2C */
    s32 actorHandle;   /* +0x30 */
    unsigned char unmodeled_34[0x40 - 0x34];
    SpawnVector4 position; /* +0x40 */
    SpawnVector4 vector50; /* +0x50 */
    SpawnVector4 rotation; /* +0x60 */
    SpawnVector4 vector70; /* +0x70 */
    unsigned char unmodeled_80[0x130 - 0x80];
    void *effectHandle; /* +0x130 */
    unsigned char unmodeled_134[0x150 - 0x134];
    union {
        SpawnStateBasic basic;
        SpawnStateEnumWords enumWords;
        SpawnStateFull full;
        EmitterSlotState emitterSlot;
    } state; /* +0x150: kept as a union, the spawners lay it out differently */
} SpawnActor;

extern unsigned char x3_gCharacterFaceTable[];

typedef struct SpawnParams {
    s32 key;
    s32 value;
} SpawnParams;

extern unsigned char x3_gGameLoopRuntimeStorage[];
s32 x3_resourceKeyReplace(s32 value);
s32 x3_motionPackKeyFieldGet(s32 value);

void x3_personRelease(SpawnActor *owner);

void x3_personUpdate(SpawnActor *owner);
void x3_personBindGround(SpawnActor *owner, s32 emitterKind);
void x3_slotRecordOpen(s32 handle, s32 a, s32 b, s32 c);
void x3_slotRecordFlushNoop(void);
void x3_slotRecordOpenAt(s32 stream, s32 a, s32 b, s32 c);
void x3_slotApplyPendingFlags(s32 stream);
SpawnModel *x3_XenoActorAlloc(void);
SpawnActor *x3_RgDispModelAlloc(s32 key);
typedef struct StateBlockHeader {
    s32 unmodeled_00;
    s32 mode; /* +0x04 */
} StateBlockHeader;

typedef struct StateBlock {
    unsigned char unmodeled_000[0x310];
    StateBlockHeader header; /* +0x310 */
    unsigned char unmodeled_318[0xC74 - 0x318];
    f32 unk_C74; /* +0xC74: copied into the model field +0xA0 */
} StateBlock;

StateBlock *x3_stateBlockGet(void);
void x3_actorModelLoad(SpawnModel *node, s32 value);
s32 x3_actorModelSectionELoad(SpawnModel *node, s32 value, s32 flag);
void x3_mapUnitRelease(SpawnActor *owner);
void x3_XenoActorRebuildBuffers(SpawnModel *node);
void x3_XenoActorSetBlendFrames(SpawnModel *node, f32 value);
void x3_XenoActorSetMode(SpawnModel *node, s32 mode);
void x3_XenoActorSetFaceBlendFrames(SpawnModel *node, f32 value);
void x3_XenoActorRequestLocalBlendB(SpawnModel *node);
void x3_XenoActorSetFaceMode(SpawnModel *node, s32 value);
s32 x3_slotBindingClaimFirst(SpawnModel *node);
void x3_slotSetValueSelector(s32 value, s32 which);

/* Stores (1, 1, 1, 1): vmaxw.xyzw takes the max of vf0 and vf0.w, and vf0 is (0, 0, 0, 1). */
static inline void spawnVectorSetOne(SpawnVector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores vf0, which is (0, 0, 0, 1), into the vector; the outputs tell the compiler that all four words change. */
static inline void spawnVectorZeroOut(SpawnVector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

typedef struct GameLoopRuntimeView {
    union {
        unsigned long long flags64; /* +0x00: the 64-bit flag view */
        s32 flags;                  /* +0x00 */
    };
    u8 unmodeled_08[0x10C - 0x08];
    s16 unk_10C;
    s16 unk_10E;
    u8 unmodeled_110[0x16C - 0x110];
    f32 scaleFactor; /* +0x16C */
    u8 unmodeled_170[0x1F0 - 0x170];
    s32 unk_1F0; /* +0x1F0: bit 0x10 is tested */
    u8 unmodeled_1F4[0x270 - 0x1F4];
} GameLoopRuntimeView;

#define gGameLoopView ((GameLoopRuntimeView *)x3_gGameLoopRuntimeStorage)

/* Creates a person or an object that moves like one (kind 2; no emitter is made): from the model key (argument 3 of
 * setNumber, E.S. keys 0x02060000 and 0x02070000 are large) it builds the unit with a 0.25 x 1.5 cylinder actor (4.5
 * x 8.0 for an E.S.), loads the model and a second resource, binds it to the ground (class 2) and gives it a character
 * slot. */
s32 x3_personCreate(SpawnParams *spawnParams) {
    StateBlock *stateBlock;
    StateBlockHeader *stateBlockHeader;
    SpawnActor *spawnActor;
    SpawnModel *actorModel;
    SpawnStateBasic *spawnState;
    s32 valueTypeKey;
    stateBlock = x3_stateBlockGet();
    if (gGameLoopView->flags64 & 0x0400000001000000LL) {
        spawnParams->value = x3_resourceKeyReplace(spawnParams->value);
    }
    spawnActor = x3_RgDispModelAlloc(spawnParams->key);
    if (spawnActor == 0) {
        return 0;
    }
    spawnActor->flags |= 0x10000;
    valueTypeKey = spawnParams->value & 0x7FFF0000;
    if (valueTypeKey == 0x02060000 || valueTypeKey == 0x02070000) {
        spawnActor->flags |= 0x100;
    } else {
        spawnActor->flags |= 0x80;
    }
    spawnState = &spawnActor->state.basic;
    spawnActor->kind = 2;
    spawnActor->key = spawnParams->key;
    spawnState->value = spawnParams->value;
    spawnActor->update = x3_personUpdate;
    spawnActor->release = x3_personRelease;
    spawnActor->effectHandle = 0;
    spawnState->valueAux = x3_motionPackKeyFieldGet(spawnParams->value);
    actorModel = x3_XenoActorAlloc();
    spawnActor->actor = actorModel;
    if (actorModel == 0) {
        x3_mapUnitRelease(spawnActor);
        return 0;
    }
    actorModel->drawFlags |= 0x20008;
    if (!(gGameLoopView->unk_1F0 & 0x10)) {
        actorModel->drawFlags |= 0x4000;
    }
    stateBlockHeader = &stateBlock->header;
    if (stateBlockHeader != 0 && stateBlockHeader->mode != 3) {
        actorModel->flags4EC |= 0x8000;
    }
    actorModel->unk_9C = 3;
    actorModel->unk_A0 = stateBlock->unk_C74;
    actorModel->unk_12C = 1.0f;
    actorModel->unk_F8 = 0;
    spawnVectorZeroOut(&actorModel->extents.vector);
    actorModel->modelKind = 0;
    actorModel->extents.x = actorModel->extents.w = (spawnActor->flags & 0x100) ? 4.5f : 0.25f;
    actorModel->extents.y = (spawnActor->flags & 0x100) ? 8.0f : 1.5f;
    spawnVectorZeroOut(&actorModel->position);
    spawnVectorZeroOut(&actorModel->rotation);
    spawnVectorSetOne(&actorModel->scale);
    x3_actorModelLoad(actorModel, spawnState->value);
    x3_actorModelSectionELoad(actorModel, spawnState->valueAux, 0);
    actorModel->unk_528 = x3_gCharacterFaceTable;
    x3_XenoActorRebuildBuffers(actorModel);
    x3_XenoActorSetBlendFrames(actorModel, 12.0f);
    x3_XenoActorSetMode(actorModel, 0);
    x3_XenoActorSetFaceBlendFrames(actorModel, 12.0f);
    x3_XenoActorRequestLocalBlendB(actorModel);
    x3_XenoActorSetFaceMode(actorModel, 0);
    x3_personBindGround(spawnActor, -1);
    spawnActor->actorHandle = x3_slotBindingClaimFirst(actorModel);
    x3_slotRecordOpen(spawnActor->actorHandle, 0, 0, 1);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(spawnActor->actorHandle, 0, 7, 40);
    x3_slotRecordFlushNoop();
    x3_slotSetValueSelector(spawnActor->actorHandle, 0);
    x3_slotApplyPendingFlags(spawnActor->actorHandle);
    return 1;
}

/* Ground binder of kind 2 (people, bits 0x2112, class 2): resets the collision object of the actor, binds the ground
 * mesh and saves the radius; the second argument is the keep id. */
void x3_personBindGround(SpawnActor *spawnActor, s32 emitterKind) {
    f32 startScale;
    MapRecordGroup *effectHandle;
    SpawnModel *emitterModel;

    spawnActor->emitterKind = emitterKind;
    emitterModel = spawnActor->actor;
    if (emitterModel != 0) {
        /* kept: setupBlock is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)emitterModel->setupBlock);
        emitterModel->emitterStartFlags = 0x2112;
        emitterModel->startModeId = 2;
        effectHandle = x3_mapRecordGroupFind(0x100, spawnActor->emitterKind);
        startScale = emitterModel->extents.x;
        emitterModel->emitterScale = startScale;
        emitterModel->emitterEffectHandle = effectHandle;
    }
}

s32 x3_sefEffectHandleRelease(s32);

/* Release handler of a person (kind 2): frees the sef effect handle held by the unit. */
void x3_personRelease(SpawnActor *spawnActor) {
    s32 sefEffectHandle;
    EmitterSlotState *sefEffectSlot;

    sefEffectSlot = &spawnActor->state.emitterSlot;
    sefEffectHandle = sefEffectSlot->sefEffectHandle;
    if (sefEffectHandle != 0) {
        x3_sefEffectHandleRelease(sefEffectHandle);
        sefEffectSlot->sefEffectHandle = 0;
    }
}

f32 x3_slotGetScale(s32);
s32 x3_mapUnitFollowGround(SpawnActor *owner, f32 scale);
void x3_sefHandleSetPosition(s32 handle, SpawnVector4 *work);
void x3_slotClearResetPath(s32);
void x3_mapUnitStateEdgeUpdate(SpawnActor *owner);
void x3_scGroundEffectUpdate(SpawnActor *owner);

/* Update handler of a person (kind 2): follows the ground, runs the stun of a trap (flag 0x2000), releases the effect
 * when its timer expires and updates the edge flags and the sound cues. */
void x3_personUpdate(SpawnActor *spawnActor) {
    EmitterSlotState *effectSlot;
    s32 sefEffectHandle;
    f32 slotScale;

    effectSlot = &spawnActor->state.emitterSlot;
    slotScale = x3_slotGetScale(spawnActor->actorHandle);
    x3_mapUnitFollowGround(spawnActor, slotScale);
    if (spawnActor->flags & 0x2000) {
        x3_sefHandleSetPosition(effectSlot->sefEffectHandle, &spawnActor->position);
        effectSlot->sefEffectCountdown -= 1;
        if (effectSlot->sefEffectCountdown <= 0) {
            sefEffectHandle = effectSlot->sefEffectHandle;
            spawnActor->flags &= ~0x2000;
            if (sefEffectHandle != 0) {
                x3_sefEffectHandleRelease(sefEffectHandle);
                effectSlot->sefEffectHandle = 0;
            }
            x3_slotClearResetPath(spawnActor->actorHandle);
        }
    }
    x3_mapUnitStateEdgeUpdate(spawnActor);
    x3_scGroundEffectUpdate(spawnActor);
}

typedef struct SpawnDecodeOut {
    s32 modelKind;
    s32 unmodeled_04[3];
    SpawnVector4 v10;
    s32 word20;
    s32 word24;
    s32 word28;
    s32 word2C;
} SpawnDecodeOut;

s32 x3_actorExtentShapeFromName();
void x3_breakableObjectBindGround(SpawnActor *owner, s32 emitterKind);

void x3_breakableObjectUpdate(SpawnActor *owner);

/* Kept as its own helper: merging it with spawnVectorSetOne renumbers the compiler's labels. */
static inline void spawnRecordSetOne(SpawnVector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores vf0, which is (0, 0, 0, 1), into the vector. */
static inline void spawnVectorZero(SpawnVector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(destination) : "memory");
}

/* Copies one 16-byte vector with a quadword load and store through $8. */
static inline void spawnVectorCopy(SpawnVector4 *destination, SpawnVector4 *source) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)" : : "r"(destination), "r"(source) : "$8", "memory");
}

/* Creates a breakable object with its own model (kind 0x40) from a model key: decodes a null name (a 1 x 1 x 1 box with
 * the default break values), loads the model, binds it to the ground (class 3, one probe on the spot) and registers it
 * in the stream binding table. */
int x3_breakableObjectCreate(SpawnParams *spawnParams) {
    SpawnDecodeOut decodedRecord;
    SpawnActor *spawnActor = x3_RgDispModelAlloc(spawnParams->key);
    StateBlockHeader *stateBlockHeader;
    SpawnModel *actorModel;
    SpawnStateEnumWords *spawnState;
    if (spawnActor == 0) {
        return 0;
    }
    spawnState = &spawnActor->state.enumWords;
    spawnActor->kind = 0x40;
    spawnActor->key = spawnParams->key;
    spawnActor->update = x3_breakableObjectUpdate;
    spawnState->value = spawnParams->value;
    spawnState->valueAux = 0;
    x3_actorExtentShapeFromName(&decodedRecord, 0);
    spawnState->word08 = decodedRecord.word20;
    spawnState->word0C = decodedRecord.word24;
    spawnState->word10 = decodedRecord.word28;
    actorModel = x3_XenoActorAlloc();
    spawnActor->actor = actorModel;
    if (actorModel == 0) {
        x3_mapUnitRelease(spawnActor);
        return 0;
    }
    actorModel->drawFlags |= 8;
    stateBlockHeader = &x3_stateBlockGet()->header;
    if (stateBlockHeader != 0 && stateBlockHeader->mode != 3) {
        actorModel->flags4EC |= 0x8000;
    }
    spawnVectorZero(&actorModel->extents.vector);
    actorModel->modelKind = decodedRecord.modelKind;
    spawnVectorCopy(&actorModel->extents.vector, &decodedRecord.v10);
    spawnVectorZero(&actorModel->position);
    spawnVectorZero(&actorModel->rotation);
    spawnRecordSetOne(&actorModel->scale);
    x3_actorModelLoad(actorModel, spawnState->value);
    x3_actorModelSectionELoad(actorModel, spawnState->valueAux, 0);
    x3_XenoActorRebuildBuffers(actorModel);
    x3_XenoActorSetBlendFrames(actorModel, 12.0f);
    x3_XenoActorSetMode(actorModel, 0);
    x3_breakableObjectBindGround(spawnActor, -1);
    spawnActor->actorHandle = x3_slotBindingClaimFirst(actorModel);
    x3_slotSetValueSelector(spawnActor->actorHandle, 0);
    return 1;
}

extern unsigned char x3_gEmitterStartDelta[];
void x3_UnduCheck();

/* Ground binder of kind 0x40 (breakable objects, bits 0, class 3): resets the collision object and probes once on the
 * spot. */
void x3_breakableObjectBindGround(SpawnActor *spawnActor, s32 emitterKind) {
    s32 probePosition[4];
    f32 startScale;
    unsigned char *setupBlock;
    MapRecordGroup *effectHandle;
    SpawnModel *emitterModel;

    spawnActor->emitterKind = emitterKind;
    emitterModel = spawnActor->actor;
    setupBlock = emitterModel->setupBlock;
    if (emitterModel != 0) {
        x3_mapCollisionObjectInit((MapCollisionObject *)setupBlock);
        emitterModel->startModeId = 3;
        emitterModel->emitterStartFlags = 0;
        effectHandle = x3_mapRecordGroupFind(0x100, spawnActor->emitterKind);
        startScale = emitterModel->extents.w;
        emitterModel->emitterEffectHandle = effectHandle;
        emitterModel->emitterScale = startScale;
        x3_UnduCheck(&probePosition[0], x3_gEmitterStartDelta, setupBlock);
    }
}

f32 x3_standingHeightGet(SpawnModel *emitter);
void x3_mapUnitSetPosition(SpawnActor *owner, SpawnVector4 *position);
void x3_sbEventMessagePost(s32 a, s32 b, s32 c);
s32 x3_breakableShakeClassGet(SpawnActor *owner);
void x3_breakableVibrationSet(s32 kind);
void x3_breakableDebrisStart(SpawnActor *owner, s32 handle);
void x3_seVoiceStartDefault(unsigned int handle);

/* Update handler of a breakable object (kind 0x40): follows the ground and runs the break countdown; at 0 it posts
 * event 0, throws the debris, plays the voice, wakes the unit hidden inside and releases the object. */
void x3_breakableObjectUpdate(SpawnActor *spawnActor) {
    EmitterSlotState *effectSlot;
    SpawnModel *emitterModel;
    f32 slotScale;
    s32 actorFlags;
    s32 sefEffectHandle;
    s32 vibrationMode;
    s32 slotKindValue;

    effectSlot = &spawnActor->state.emitterSlot;
    emitterModel = spawnActor->actor;
    if (spawnActor->ownerModel != 0) {
        return;
    }
    slotScale = x3_standingHeightGet(emitterModel);
    if (x3_mapUnitFollowGround(spawnActor, slotScale) != 0) {
        x3_mapUnitSetPosition(spawnActor, &emitterModel->position);
    }
    actorFlags = spawnActor->flags;
    if ((actorFlags & 0x20) == 0) {
        return;
    }
    effectSlot->voiceCountdown -= 1;
    if (effectSlot->voiceCountdown > 0) {
        return;
    }
    if ((actorFlags & 0x800) == 0) {
        x3_sbEventMessagePost(0, spawnActor->key, 0);
        actorFlags = spawnActor->flags;
    }
    if (actorFlags & 0x800000) {
        spawnActor->flags = actorFlags & ~0x20;
        if ((spawnActor->stateFlags & 1) == 0) {
            slotKindValue = x3_breakableShakeClassGet(spawnActor);
            if (slotKindValue == 3) {
                vibrationMode = 1;
            } else {
                vibrationMode = 2;
            }
            x3_breakableVibrationSet(vibrationMode);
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
            slotKindValue = x3_breakableShakeClassGet(spawnActor);
            if (slotKindValue == 3) {
                vibrationMode = 1;
            } else {
                vibrationMode = 2;
            }
            x3_breakableVibrationSet(vibrationMode);
        }
        x3_mapUnitRelease(spawnActor);
    }
}

typedef struct ActorSlotBlock {
    unsigned char unk_00[0x10];
    s32 sefResource;
    unsigned char unk_14[0x80];
    s32 firstActor;
    s32 secondActor;
    s32 thirdActor;
} ActorSlotBlock;

typedef struct ActorSlotHost {
    unsigned char unk_000[0x150];
    ActorSlotBlock actorSlots;
} ActorSlotHost;

s32 *x3_characterResourceGet(s32 kind);

void x3_playerHeldModelsAttach(SpawnActor *owner);
void x3_playerBindGround(SpawnActor *owner, s32 emitterKind);
void x3_playerFrameUpdate(SpawnActor *owner);
void x3_playerRelease(ActorSlotHost *host);
XenoActor *x3_trapAimMarkerCreate(void);

s32 x3_characterInfoHasFlag800(s32 kind);

/* Kept as its own helper: merging it with spawnVectorSetOne renumbers the compiler's labels. */
static inline void spawnActorSetOne(SpawnVector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Kept as its own helper: merging it with spawnVectorZeroOut renumbers the compiler's labels. */
static inline void spawnActorZeroVector(SpawnVector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

/* Creates the player unit (kind 1, key 0): flags 0x410000 (control, follows the ground), update handler
 * playerFrameUpdate, release handler playerRelease; a cylinder actor of 0.64 x 1.5 (4.5 x 8.0 for an E.S.), the model
 * from the character bank of the leader, ground binding with class 1, the cast id and resource word in the kind block,
 * the held models, and the aim marker of a trap. */
SpawnActor *x3_playerSlotCreate(void) {
    StateBlock *stateBlock = x3_stateBlockGet();
    SpawnActor *spawnActor = x3_RgDispModelAlloc(0);
    SpawnModel *actorModel;
    s32 *gameOverEntry;
    SpawnStateFull *spawnState;
    if (spawnActor == 0) {
        return 0;
    }
    spawnActor->flags |= 0x410000;
    if (x3_characterInfoHasFlag800(gGameLoopView->unk_10C)) {
        spawnActor->flags |= 0x100;
    }
    if (gGameLoopView->flags & 0x20) {
        spawnActor->flags |= 0x100000;
    }
    spawnActor->kind = 1;
    spawnActor->update = x3_playerFrameUpdate;
    spawnActor->release = x3_playerRelease;
    spawnActor->effectHandle = 0;
    actorModel = x3_XenoActorAlloc();
    spawnActor->actor = actorModel;
    if (actorModel == 0) {
        x3_mapUnitRelease(spawnActor);
        return 0;
    }
    actorModel->drawFlags |= 8;
    actorModel->flags4EC |= 0x8000;
    actorModel->unk_9C = 1;
    actorModel->unk_A0 = stateBlock->unk_C74;
    actorModel->unk_12C = 1.0f;
    actorModel->unk_F8 = 0;
    spawnActorZeroVector(&actorModel->extents.vector);
    actorModel->modelKind = 0;
    actorModel->extents.vector.x = actorModel->extents.vector.w = (spawnActor->flags & 0x100) ? 4.5f : 0.64f;
    actorModel->extents.vector.y = (spawnActor->flags & 0x100) ? 8.0f : 1.5f;
    spawnActorZeroVector(&actorModel->position);
    spawnActorZeroVector(&actorModel->rotation);
    spawnActorSetOne(&actorModel->scale);
    if (gGameLoopView->flags & 1) {
        spawnActor->flags = (spawnActor->flags | 8) & 0xFFBEFFFF;
        return spawnActor;
    }
    x3_actorModelLoad(actorModel, gGameLoopView->unk_10E + 0xCF010100);
    x3_actorModelSectionELoad(actorModel, 0xCF010300, 1);
    spawnState = &spawnActor->state.full;
    actorModel->unk_528 = x3_gCharacterFaceTable;
    x3_XenoActorRebuildBuffers(actorModel);
    x3_XenoActorSetBlendFrames(actorModel, 12.0f);
    x3_XenoActorSetMode(actorModel, 0);
    x3_XenoActorSetFaceBlendFrames(actorModel, 12.0f);
    x3_XenoActorRequestLocalBlendB(actorModel);
    x3_XenoActorSetFaceMode(actorModel, 0);
    x3_playerBindGround(spawnActor, -1);
    spawnState->value = gGameLoopView->unk_10C;
    gameOverEntry = x3_characterResourceGet(gGameLoopView->unk_10C);
    spawnState->word08 = 0;
    spawnState->unk_18 = gGameLoopView->scaleFactor * 0.16666667f;
    spawnState->valueAux = *gameOverEntry;
    x3_playerHeldModelsAttach(spawnActor);
    spawnState->thirdActor = x3_trapAimMarkerCreate();
    return spawnActor;
}

/* Ground binder of kind 1 (the player, bits 0x2132, class 1). */
void x3_playerBindGround(SpawnActor *spawnActor, s32 emitterKind) {
    f32 startScale;
    MapRecordGroup *effectHandle;
    SpawnModel *emitterModel;

    spawnActor->emitterKind = emitterKind;
    emitterModel = spawnActor->actor;
    if (emitterModel != 0) {
        /* kept: setupBlock is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)emitterModel->setupBlock);
        emitterModel->emitterStartFlags = 0x2132;
        emitterModel->startModeId = 1;
        effectHandle = x3_mapRecordGroupFind(0x100, spawnActor->emitterKind);
        startScale = emitterModel->extents.x;
        emitterModel->emitterScale = startScale;
        emitterModel->emitterEffectHandle = effectHandle;
    }
}

void x3_warningEffectRelease(SpawnActor *owner);
void x3_warningOffFramesSet(s32 count);
void x3_XenoActorRelease(s32 handle);
void x3_XenoActorSetSolverPasses(SpawnModel *node, s32 value);

/* Stores (value, value, value, 1) built from the scalar with VU0. */
static inline void spawnVectorSetUniform(SpawnVector4 *destination, f32 value) {
    __asm__ __volatile__(
        "mfc1 $8, %5\n qmtc2 $8, $vf1\n vaddx.xyz $vf2, $vf0, $vf1x\n vmove.w $vf2, $vf0\n sqc2 $vf2, 0(%4)"
        : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
        : "r"(destination), "f"(value)
        : "$8");
}

/* Rebuilds the player unit in place when the leader of the party changes: releases the held models and the effect,
 * reloads the model of the new leader, updates the E.S. flag and, when the size changed, the game scale and the
 * cylinder; then binds the ground again and attaches the new held models. */
s32 x3_playerRebuild(SpawnActor *spawnActor) {
    SpawnStateFull *spawnState = &spawnActor->state.full;
    SpawnModel *actorModel = spawnActor->actor;
    s32 typeId = gGameLoopView->unk_10C;
    s32 payloadKeyOffset = gGameLoopView->unk_10E;
    s32 oldFlags = spawnActor->flags;
    s32 *gameOverEntry;
    f32 zeroFloat;
    x3_warningEffectRelease(spawnActor);
    x3_warningOffFramesSet(3);
    if (spawnState->firstActor != 0) {
        x3_XenoActorRelease(spawnState->firstActor);
        spawnState->firstActor = 0;
    }
    if (spawnState->secondActor != 0) {
        x3_XenoActorRelease(spawnState->secondActor);
        spawnState->secondActor = 0;
    }
    if (spawnState->word10 != 0) {
        x3_sefEffectHandleRelease(spawnState->word10);
        spawnState->word10 = 0;
    }
    if (x3_characterInfoHasFlag800(typeId)) {
        spawnActor->flags |= 0x100;
    } else {
        spawnActor->flags &= ~0x100;
    }
    spawnState->value = typeId;
    gameOverEntry = x3_characterResourceGet(typeId);
    spawnState->word08 = 0;
    spawnState->unk_92 = 0;
    spawnState->unk_90 = 0;
    spawnState->valueAux = *gameOverEntry;
    zeroFloat = 0.0f;
    spawnState->unk_20 = zeroFloat;
    spawnState->unk_1C = zeroFloat;
    if (((spawnActor->flags ^ oldFlags) & 0x100)) {
        if (x3_characterInfoHasFlag800(typeId)) {
            gGameLoopView->scaleFactor = 5.0f;
            actorModel->extents.vector.x = 4.5f;
            actorModel->extents.vector.y = 8.0f;
        } else {
            gGameLoopView->scaleFactor = 1.0f;
            actorModel->extents.vector.x = 0.64f;
            actorModel->extents.vector.y = 1.5f;
        }
        spawnState->unk_18 = gGameLoopView->scaleFactor * 0.16666667f;
    }
    x3_actorModelLoad(actorModel, payloadKeyOffset + 0xCF010100);
    x3_actorModelSectionELoad(actorModel, 0xCF010300, 1);
    actorModel->unk_528 = x3_gCharacterFaceTable;
    x3_XenoActorRebuildBuffers(actorModel);
    x3_XenoActorSetBlendFrames(actorModel, 12.0f);
    x3_XenoActorSetMode(actorModel, 0);
    x3_XenoActorSetFaceBlendFrames(actorModel, 1.0f);
    x3_XenoActorRequestLocalBlendB(actorModel);
    x3_XenoActorSetFaceMode(actorModel, 0);
    x3_XenoActorSetSolverPasses(actorModel, 0x1e);
    actorModel->flags2F0 &= ~4;
    x3_playerBindGround(spawnActor, spawnActor->emitterKind);
    x3_playerHeldModelsAttach(spawnActor);
    if (spawnState->thirdActor != 0) {
        spawnVectorSetUniform(&spawnState->thirdActor->scale, gGameLoopView->scaleFactor);
    }
    return 0;
}

typedef struct EmitterCurve {
    unsigned char unk_00[0x40];
    s16 firstResourceKey;  /* +0x40 */
    s16 secondResourceKey; /* +0x42 */
} EmitterCurve;

EmitterCurve *x3_battleEntrySlot(s32 key);

s32 x3_heldModelAttach(SpawnModel *owner, s32 key, s32 jointId, s32 mode);

/* Attaches the held models of the character: for cast ids below 13 two child actors on joints 0 and 1 of the skeleton,
 * for cast id 5 a single child on joint 3; the resource keys come from the record of the character. */
void x3_playerHeldModelsAttach(SpawnActor *spawnActor) {
    EmitterSlotState *emitterSlot;
    SpawnModel *emitterModel;
    EmitterCurve *slotCurve;

    emitterSlot = &spawnActor->state.emitterSlot;
    emitterModel = spawnActor->actor;
    slotCurve = x3_battleEntrySlot(emitterSlot->emitterId);
    if (emitterSlot->emitterId < 13) {
        if (emitterSlot->emitterId == 5) {
            emitterSlot->secondActor = x3_heldModelAttach(emitterModel, slotCurve->secondResourceKey, 3, 5);
        } else {
            emitterSlot->firstActor =
                x3_heldModelAttach(emitterModel, slotCurve->firstResourceKey, 0, emitterSlot->emitterId);
            emitterSlot->secondActor =
                x3_heldModelAttach(emitterModel, slotCurve->secondResourceKey, 1, emitterSlot->emitterId);
        }
    }
}

/* One slot of a payload table: present flag and byte offset from the payload base. */
typedef struct PayloadEntry {
    s32 offset; /* from the payload base */
    s32 present;
} PayloadEntry;

typedef struct Payload {
    PayloadEntry entries[4];
} Payload;

s32 x3_weaponModelKeyAt();
s32 x3_poolBlockFindByTag();
void x3_xcLocatePayload(Payload **payload, s32 base);
s32 x3_XenoActorAttachChildToJoint(SpawnModel *actor, SpawnModel *child, s32 jointId);

/* Creates a held model from a resource key, locates its payload table and attaches it to a joint of the parent. */
s32 x3_heldModelAttach(SpawnModel *parentModel, s32 resourceKey, s32 jointId, s32 mode) {
    Payload *payloadLocation;
    Payload *payloadTable;
    SpawnModel *childModel;
    s32 resourceBase;

    if (resourceKey == 0) {
        return 0;
    }
    resourceBase = x3_poolBlockFindByTag(0, 0, *(s32 *)x3_weaponModelKeyAt(resourceKey), -1);
    if (resourceBase == 0) {
        return 0;
    }
    childModel = x3_XenoActorAlloc();
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(&childModel->position) : "memory");
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(&childModel->rotation) : "memory");
    __asm__ __volatile__("vmaxw.xyzw vf1, vf0, vf0w\n\tsqc2 vf1, 0(%0)" : : "r"(&childModel->scale) : "memory");
    x3_xcLocatePayload(&payloadLocation, resourceBase);
    payloadTable = payloadLocation;
    childModel->payload504 =
        payloadTable->entries[0].present ? (unsigned char *)payloadTable + payloadTable->entries[0].offset : 0;
    childModel->payload508 =
        payloadTable->entries[1].present ? (unsigned char *)payloadTable + payloadTable->entries[1].offset : 0;
    childModel->payload50C =
        payloadTable->entries[2].present ? (unsigned char *)payloadTable + payloadTable->entries[2].offset : 0;
    childModel->payload530 = payloadTable->entries[3].present ? (s32)payloadTable + payloadTable->entries[3].offset : 0;
    childModel->child514 = parentModel->child514;
    x3_XenoActorAttachChildToJoint(parentModel, childModel, jointId);
    if (mode != 4 && mode != 6) {
        x3_XenoActorRebuildBuffers(childModel);
    }
    childModel->drawFlags |= 4;
    return (s32)childModel;
}

unsigned char x3_gCharacterFaceTable[32768] = {0};
unsigned char x3_gMenuAtlasBuffer[266240] = {0};
char x3_gFieldEffectPackage[196608] = {0};
char x3_gSceneMode0File[196608] = {0};
unsigned char x3_gSystemMessageTable[16384] = {0};

typedef struct ActorTransform {
    unsigned char unmodeled_00[0x54];
    float heading; /* +0x54: MMathCalcDir result */
} ActorTransform;

typedef struct ActorSlotState {
    unsigned char unmodeled_00[0x8];
    s32 slotLimit;    /* +0x08 */
    short slotCursor; /* +0x0C */
    unsigned char unmodeled_0e[0x90 - 0x0E];
    short slotState; /* +0x90 */
    unsigned char unmodeled_92[0xD0 - 0x92];
    AlignedVector4 aimPoint; /* +0xD0: x, y, z from the caller; w = MMathCalcDir result */
} ActorSlotState;

typedef struct ActorSpawnRequest {
    AlignedVector4 position; /* +0x00: copy of the aim point */
    s32 kind;                /* +0x10 */
    s32 ownerModel;          /* +0x14 */
} ActorSpawnRequest;

typedef union ModelFlags {
    s32 bits;
} ModelFlags; /* kept: the union member access decides the emitted order */

typedef struct ActorObject {
    ModelFlags modelFlags; /* +0x00: bit 0x100 */
    unsigned char unmodeled_04[0x24 - 0x04];
    ActorTransform *transform; /* +0x24 */
    unsigned char unmodeled_28[0x2C - 0x28];
    s32 parentHandle; /* +0x2C: passed to trapCreate in trapSetStart */
    unsigned char unmodeled_30[0x40 - 0x30];
    float position[4]; /* +0x40 */
    unsigned char unmodeled_50[0x150 - 0x50];
    ActorSlotState spawnerState; /* +0x150 */
} ActorObject;

ActorObject *x3_RgDispModelFindByKey(s32 kind);
float x3_MMathCalcDir(float *from, float *to);
void x3_trapCreate(ActorSpawnRequest *spawnRequest);

/* Native setTrap: sets the player action state to 7 with a limit of 4, turns the player toward (x, y, z), creates the
 * trap through trapCreate (start delay of 10 frames, ground mesh id of the player) and takes one item 0x38 (category
 * 0), the trap item, from the inventory. */
s32 x3_trapSetStart(float x, float y, float z) {
    ActorObject *ownerModel;
    ActorSlotState *spawnerState;
    ActorSpawnRequest spawnRequest;
    s32 itemCount;

    ownerModel = x3_RgDispModelFindByKey(0);
    spawnerState = &ownerModel->spawnerState;
    spawnerState->slotLimit = 4;
    spawnerState->slotState = 7;
    spawnerState->aimPoint.x = x;
    spawnerState->aimPoint.y = y;
    spawnerState->aimPoint.z = z;
    spawnerState->aimPoint.w = 1.0f;
    ownerModel->transform->heading = x3_MMathCalcDir(&ownerModel->position[0], &spawnerState->aimPoint.x);
    __asm__ __volatile__("lq $8, 0(%1)\n"
                         "sq $8, 0(%0)\n"
                         :
                         : "r"(&spawnRequest.position), "r"(&spawnerState->aimPoint)
                         : "$8", "memory");
    spawnRequest.kind = 10;
    spawnRequest.ownerModel = ownerModel->parentHandle;
    x3_trapCreate(&spawnRequest);
    itemCount = x3_itemCountGet(0, 0x38);
    x3_itemCountSet(0, 0x38, itemCount - 1);
    return 1;
}

ActorObject *x3_RgDispModelNextByKind(s32 kind, ActorObject *previous);
void x3_breakableCountdownStart(ActorObject *targetModel, s32 level);
void x3_playerActionEffectStart(ActorObject *ownerModel, ActorObject *targetModel);

/* Native shootTrap: sets the player action state to 3 with a limit of 5, turns the player toward the first trap of the
 * table (kind 0x10000) and sets its fuse to 15 frames for an E.S. or 10 otherwise. */
s32 x3_trapShootAim(void) {
    ActorObject *ownerModel;
    ActorObject *targetModel;
    ActorSlotState *spawnerState;
    s32 level;

    ownerModel = x3_RgDispModelFindByKey(0);
    targetModel = x3_RgDispModelNextByKind(0x10000, 0);
    if (targetModel == 0) {
        return 0;
    }
    spawnerState = &ownerModel->spawnerState;
    spawnerState->slotState = 3;
    spawnerState->slotLimit = 5;
    ownerModel->transform->heading = x3_MMathCalcDir(&ownerModel->position[0], &targetModel->position[0]);
    x3_breakableCountdownStart(targetModel, spawnerState->slotCursor = (ownerModel->modelFlags.bits & 0x100) ? 15 : 10);
    x3_playerActionEffectStart(ownerModel, targetModel);
    return 1;
}

s32 x3_residentFilePartGet(s32 kind);
s32 x3_actorModelLocate(XenoActor *actor, s32 effectHandle);
void x3_XenoActorRelease(s32 actor);
extern float x3_gEffectScaleConstant[];

/* Creates the aim marker of a trap: an actor of system payload 0x16 (the model of a trap), hidden, at zero position and
 * rotation, scaled by gEffectScaleConstant[0]; releases it on failure. */
XenoActor *x3_trapAimMarkerCreate(void) {
    XenoActor *actor;
    s32 effectHandle;

    actor = x3_XenoActorAlloc();
    effectHandle = x3_residentFilePartGet(0x16);
    if (x3_actorModelLocate(actor, effectHandle) == 0) {
        x3_XenoActorRelease((s32)actor);
        return 0;
    }
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(&actor->position) : "memory");
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(&actor->rotation) : "memory");
    __asm__ __volatile__("mfc1 $8, %0\n"
                         "qmtc2.ni $8, vf1\n"
                         "vaddx.xyz vf2, vf0, vf1x\n"
                         "vmove.w vf2, vf0\n"
                         "sqc2 vf2, 0(%1)\n"
                         :
                         : "f"(x3_gEffectScaleConstant[0]), "r"(&actor->scale)
                         : "$8", "memory");
    actor->drawFlags |= 4;
    return actor;
}

/* Release handler of the player: frees the three extra actors (the two held models and the aim marker) and the effect
 * held by the kind block. */
void x3_playerRelease(ActorSlotHost *host) {
    ActorSlotBlock *actorSlotBlock;
    s32 firstActor;
    s32 secondActor;
    s32 thirdActor;
    s32 sefResource;

    actorSlotBlock = &host->actorSlots;
    firstActor = actorSlotBlock->firstActor;
    if (firstActor != 0) {
        x3_XenoActorRelease(firstActor);
    }
    secondActor = actorSlotBlock->secondActor;
    if (secondActor != 0) {
        x3_XenoActorRelease(secondActor);
    }
    thirdActor = actorSlotBlock->thirdActor;
    if (thirdActor != 0) {
        x3_XenoActorRelease(thirdActor);
    }
    sefResource = actorSlotBlock->sefResource;
    if (sefResource != 0) {
        x3_sefEffectHandleRelease(sefResource);
    }
}
