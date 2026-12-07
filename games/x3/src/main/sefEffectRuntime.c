#include "common.h"
#include "main/sefEffectRuntime.h"
#include "main/sv_get_image_item.h"
#include "quadword.h"

typedef int s32;

/* One effect record of sefEffectRecords, 0x150 bytes each (sefGeometry.h has the full layout); only the fields below
 * are read here. */
typedef struct SefEffectRecord {
    unsigned char unmodeled_00[0x04];
    s32 noReleaseFlags; /* +0x04: 0x04000000 marks a record that is not released here */
    s16 resourceType;   /* +0x08: index into svResourceTypeLists */
    unsigned char unmodeled_0A[0x50 - 0x0A];
    s32 inUse; /* +0x50: zero for a free record */
    unsigned char unmodeled_54[0x58 - 0x54];
    s32 sourceActor; /* +0x58: source actor, compared with the actor argument of sefRunGroupEffectFrames */
    unsigned char unmodeled_5C[0x70 - 0x5C];
    s32 effectKey; /* +0x70: effect key, the value the table at sefKeptEffectKeys lists */
    unsigned char unmodeled_74[0x150 - 0x74];
} SefEffectRecord;

extern s32 x3_sefEffectRecordCount;

extern SefEffectRecord *x3_sefEffectRecords;
s32 x3_sefReleaseEffectRecord(s32);

/* Calls sefReleaseEffectRecord for every in-use effect record whose bit 0x04000000 (a record kept for replay) is clear.
 */
void x3_sefReleaseUnflaggedRecords(void) {
    s32 i;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0 && (x3_sefEffectRecords[i].noReleaseFlags & 0x04000000) == 0) {
            x3_sefReleaseEffectRecord(i);
        }
    }
}

/* sefKeptEffectKeys: owner keys, -1 terminated. */
extern s32 x3_sefKeptEffectKeys[];

/* Calls sefReleaseEffectRecord for every in-use effect record whose effect key is not in the sefKeptEffectKeys list
 * (the two effects kept in an E.S. battle). */
void x3_sefReleaseUnlistedEffects(void) {
    s32 i;
    s32 ownerIndex;
    s32 isUnlisted;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0) {
            isUnlisted = 1;
            for (ownerIndex = 0; x3_sefKeptEffectKeys[ownerIndex] != -1; ownerIndex++) {
                if (x3_sefEffectRecords[i].effectKey == x3_sefKeptEffectKeys[ownerIndex]) {
                    isUnlisted = 0;
                }
            }
            if (isUnlisted == 1) {
                x3_sefReleaseEffectRecord(i);
            }
        }
    }
}

extern SvTypeList x3_svResourceTypeLists[];
void *x3_sefGetActorSlot(s32 index);
s32 x3_sefEffectInstanceRelease();
s32 x3_sefReleaseSlotsByKey();

/* One actor of the table sefGetActorSlot indexes. */
typedef struct SefGroupActor {
    unsigned char unmodeled_00[0x04];
    s32 sourceActor; /* +0x04: source actor, compared with the actor argument of sefRunGroupEffectFrames */
    unsigned char unmodeled_08[0x14 - 0x08];
    s32 effectKey; /* +0x14: effect key */
    unsigned char unmodeled_18[0x5C - 0x18];
    s16 actorId; /* +0x5C: id sefGetEffectTransform maps to a spawn output */
    signed char unmodeled_5E;
    signed char resourceType; /* +0x5F: index into svResourceTypeLists */
} SefGroupActor;

extern s32 x3_gSefAllocRecordCursor;
extern s32 x3_gSefEffectSlotCursor;

/*
 * Releases the in-use effect records and the actors whose image list carries the file key fileKey
 * (the effect key of the file). A negative fileKey matches every record and actor.
 */
void x3_sefReleaseFileEffects(s32 fileKey) {
    s32 i;

    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0) {
            if (fileKey < 0 || x3_svResourceTypeLists[x3_sefEffectRecords[i].resourceType].effectKey == fileKey) {
                x3_sefReleaseSlotsByKey(i, 1);
                x3_sefReleaseEffectRecord(i);
            }
        }
    }
    for (i = 0; i < 40; i++) {
        SefGroupActor *actor = x3_sefGetActorSlot(i);
        if (actor != 0) {
            if (fileKey < 0 || x3_svResourceTypeLists[actor->resourceType].effectKey == fileKey) {
                x3_sefEffectInstanceRelease(actor);
            }
        }
    }
}

/*
 * Releases the effect records and actors of the effect key effectKey. A negative
 * effectKey matches all of them (and resets the record and slot cursors); a key of kind 3 or with sub number 0 names a
 * file and goes to sefReleaseFileEffects instead.
 */
void x3_sefReleaseOwnerEffects(s32 effectKey) {
    s32 i;

    if (effectKey < 0) {
        x3_gSefAllocRecordCursor = 0;
        x3_gSefEffectSlotCursor = 0;
    }
    if ((effectKey > 0 && ((effectKey >> 28) & 3) == 3) || (effectKey & 0x3ff) == 0) {
        x3_sefReleaseFileEffects(effectKey);
        return;
    }
    for (i = 0; i < x3_sefEffectRecordCount; i++) {
        if (x3_sefEffectRecords[i].inUse != 0 && (effectKey < 0 || x3_sefEffectRecords[i].effectKey == effectKey)) {
            x3_sefReleaseSlotsByKey(i, 1);
            x3_sefReleaseEffectRecord(i);
        }
    }
    for (i = 0; i < 40; i++) {
        SefGroupActor *actor = x3_sefGetActorSlot(i);
        if (actor != 0 && (actor->effectKey == effectKey || effectKey < 0)) {
            x3_sefEffectInstanceRelease(actor);
        }
    }
}

/* The object an effect handle names: handleClass 0 marks an effect record, any other value a group (an actor of the
 * group table). */
typedef struct SefEffectObject {
    s32 handleClass; /* +0x00 */
    unsigned char unmodeled_04[0x24 - 0x04];
    s32 playState; /* +0x24: 0, 1 or 2 (set by sefRequestInitAttached, sefRequestInitPlaced and sefRequestInitPlacedStop
                      below); the spawn code only tests for 0 */
    unsigned char unmodeled_28[0x30 - 0x28];
    f32 resetFloat30; /* +0x30: 1.0f after sefEffectObjectReset */
    s32 resetIndex34; /* +0x34: -1 after sefEffectObjectReset */
    unsigned char unmodeled_38[0x3A - 0x38];
    s16 resetShort3A; /* +0x3A: zero after sefEffectObjectReset */
    s16 resetShort3C; /* +0x3C: zero after sefEffectObjectReset */
    unsigned char unmodeled_3E[0x40 - 0x3E];
    Vector4 resetVector40; /* +0x40: zero vector */
    union {
        Vector4 resetVector50; /* +0x50: zero vector */
        s32 resetVector50Word; /* +0x50: first word, nonzero while the record still plays (tested by sefEffectIsAlive)
                                */
    };
    Vector4 resetVector60; /* +0x60: (1, 1, 1, 1) */
    Vector4 resetVector70; /* +0x70: (1, 1, 1, 1) */
    unsigned char unmodeled_80[0x13E - 0x80];
    s16 effectIndex; /* +0x13E: index into sefEffectRecords */
    unsigned char unmodeled_140[0x14A - 0x140];
    u8 liveSlotCount; /* +0x14A */
} SefEffectObject;

/* Releases the effect or group a handle names: a record (handleClass 0) frees itself when in use. */
void x3_sefEffectHandleRelease(SefEffectObject *effectObject) {
    s32 effectIndex;

    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            effectIndex = effectObject->effectIndex;
            if (x3_sefEffectRecords[effectIndex].inUse != 0) {
                x3_sefReleaseSlotsByKey(effectIndex, 1);
                x3_sefReleaseEffectRecord(effectIndex);
            }
        } else {
            x3_sefEffectInstanceRelease(effectObject);
        }
    }
}

extern SefEntryTable x3_sefEffectEntryTable;
int x3_sefEffectFlagTest(int mask);
void x3_sefRunEffectStep(void);
void x3_sefInstallDrawCallbacks(void);

/* Per-frame effect update; gGameLoopRuntimeStorage flag 0x400 resets the draw state instead. */
void x3_sefFrameUpdate(void) {
    if (x3_gGameLoopRuntimeStorage.flags & 0x400) {
        x3_sefResetDrawState();
        return;
    }
    if (x3_sefEffectFlagTest(1) == 0) {
        x3_sefRunEffectStep();
    }
    x3_sefInstallDrawCallbacks();
}

extern s32 x3_sefKeyframeStepBlock[];
void x3_sefClearEffectTallies(void);
void x3_sefRunEffectRecords(SefEffectObject *effectObject);
void x3_sdvExecOwnerAlters(SefEffectObject *effectObject);
void *x3_sefFindEffectById(s32 index);
void x3_sefEffectGroupStep(void *target);
void x3_sefRunEffectFrames(SefEffectObject *effectObject, f32 frames, f32 frameStep);

/*
 * Runs the effect object for `frames` frames, `frameStep` at a time (with no
 * object, the whole effect system). sefKeyframeStepBlock[0] holds the step in
 * thousandths for the length of the run and is restored afterwards.
 */
void x3_sefRunEffectFrames(SefEffectObject *effectObject, f32 frames, f32 frameStep) {
    f32 elapsed;
    s32 savedStepBlock;

    if (frameStep <= 0.0f) {
        return;
    }
    savedStepBlock = x3_sefKeyframeStepBlock[0];
    x3_sefKeyframeStepBlock[0] = (s32)((frameStep + 0.0001f) * 1000.0f);
    elapsed = 0.0f;
    if (effectObject == 0) {
        while (elapsed < frames) {
            elapsed += frameStep;
            x3_sefRunEffectStep();
        }
    } else {
        x3_sefClearEffectTallies();
        if (effectObject->handleClass == 0) {
            elapsed = 0.0f;
            while (elapsed < frames) {
                elapsed += frameStep;
                x3_sefRunEffectRecords(effectObject);
                x3_sdvExecOwnerAlters(effectObject);
                x3_sefEffectGroupStep(x3_sefFindEffectById(effectObject->effectIndex));
            }
        } else {
            for (elapsed = 0.0f; elapsed < frames; elapsed += frameStep) {
                x3_sefEffectGroupStep(effectObject);
            }
        }
    }
    x3_sefKeyframeStepBlock[0] = savedStepBlock;
}

/*
 * Runs the records and groups of the source actor for `frames` frames, `frameStep` at a
 * time; a negative effectKey matches every effect key.
 */
void x3_sefRunGroupEffectFrames(s32 sourceActor, s32 effectKey, f32 frames, f32 frameStep) {
    s32 i;
    SefGroupActor *actor;

    if (sourceActor != 0) {
        for (i = 0; i < x3_sefEffectRecordCount; i++) {
            if (x3_sefEffectRecords[i].inUse != 0 && x3_sefEffectRecords[i].sourceActor == sourceActor) {
                if (x3_sefEffectRecords[i].effectKey == effectKey || effectKey < 0) {
                    x3_sefRunEffectFrames((SefEffectObject *)&x3_sefEffectRecords[i], frames, frameStep);
                }
            }
        }
        for (i = 0; i < 40; i++) {
            actor = x3_sefGetActorSlot(i);
            if (actor != 0 && actor->sourceActor == sourceActor) {
                if (actor->effectKey == effectKey || effectKey < 0) {
                    x3_sefRunEffectFrames((SefEffectObject *)actor, frames, frameStep);
                }
            }
        }
    }
}

/* Starts the effect object for effectScale frames, stepping one frame at a time. */
void x3_sefEffectStartScaled(SefEffectObject *effectObject, f32 effectScale) {
    x3_sefRunEffectFrames(effectObject, effectScale, 1.0f);
}

/* Stores the zero vector (vf0) to *vector with sqc2. */
static inline void effectVectorZero(Vector4 *vector) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(vector) : "memory");
}

/* Stores (1, 1, 1, 1) to *vector: vmaxw of vf0 with its w component (1) broadcasts the one. */
static inline void effectVectorSetOne(Vector4 *vector) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(vector) : "memory");
}


/*
 * Resets an effect object: clears its first 0x80 bytes, then writes the reset
 * values of SefEffectObject (float 1.0 and index -1, zero shorts and vectors,
 * and (1, 1, 1, 1) in the two last vectors).
 */
void x3_sefEffectObjectReset(SefEffectObject *effectObject) {
    memset(effectObject, 0, 0x80);
    effectObject->resetFloat30 = 1.0f;
    effectObject->resetIndex34 = -1;
    effectObject->resetShort3A = 0;
    effectObject->resetShort3C = 0;
    effectVectorZero(&effectObject->resetVector40);
    effectVectorZero(&effectObject->resetVector50);
    effectVectorSetOne(&effectObject->resetVector60);
    effectVectorSetOne(&effectObject->resetVector70);
}

/* Initialises a request block (resets it) with play state 0: the effect attaches to its actors. */
void x3_sefRequestInitAttached(SefEffectObject *effectObject) {
    x3_sefEffectObjectReset(effectObject);
    effectObject->playState = 0;
}

/* Initialises a request block with play state 1: the effect is placed with the vectors of the block. */
void x3_sefRequestInitPlaced(SefEffectObject *effectObject) {
    x3_sefEffectObjectReset(effectObject);
    effectObject->playState = 1;
}

/* Initialises a request block with play state 2 (treated like state 1 by the spawn code); it stops nothing. */
void x3_sefRequestInitPlacedStop(SefEffectObject *effectObject) {
    x3_sefEffectObjectReset(effectObject);
    effectObject->playState = 2;
}

extern s32 x3_sefCountOwnerGroupRecords();
extern void x3_sefClearOwnerGroupFlags();
extern void x3_sefRegisterGroupCenter();
extern s32 x3_sefCountFlaggedEffects();
extern s32 x3_sefGroupSpawn();
extern s32 x3_sefScheduleEffectRecord();
extern s32 x3_srsParseEffectFileName();
extern void x3_svSceneFlagsSet();

typedef long long s64;

/* The key block sefCreateScheduler reads (source and target actor, children, effect key); sefRequestKeyBlock keeps the
 * last one stored with earlyMode 0. */
typedef struct SefSpawnKey {
    s32 unk_00;
    s32 unk_04;
    s32 unk_08;
    s32 unk_0C;
    s32 unk_10;
    s32 unk_14;
    s32 *effectKey; /* +0x18: the effect key, stored as a pointer (the scheduler reads it so) */
    f32 scale;      /* +0x1C */
    u16 unk_20;
    u16 unk_22;
    s32 unk_24;
    s32 unk_28;
    s32 unk_2C;
} SefSpawnKey;

/* One scheduler entry (0x150 bytes) of the table sefGetScheduler returns. */
typedef struct SefSchedulerEntry {
    s32 unk_00;
    u32 schedFlags; /* +0x04 */
    s16 refId;      /* +0x08: index into sefReferenceCounts for sefIncrementRef */
    s16 unk_0A;
    s32 unk_0C;
    AlignedVector4 vector10;
    AlignedVector4 vector20;
    AlignedVector4 vector30;
    AlignedVector4 vector40;
    char unk_50[0xFC - 0x50];
    s16 subSlotBusy[32]; /* +0xFC: a value of 0 or more marks a busy sub-slot */
    s16 unk_13C;
    s16 unk_13E;
    u16 spawnCounter; /* +0x140 */
    char unk_142[0x150 - 0x142];
} SefSchedulerEntry;

/* One output record of sefGetEffectTransform (0x3C bytes). */
typedef struct SefSpawnOutput {
    AlignedVector4 vector00;
    AlignedVector4 vector10;
    AlignedVector4 vector20;
    s32 unk_30;
    s32 unk_34;
    s32 effectKey; /* +0x38 */
} SefSpawnOutput;

/* A reference count per entry of sefReferenceCounts (one per type list: 0x13DC bytes, the size of an SvTypeList). */
typedef struct SefReferenceCount {
    char unk_00[8];
    u16 referenceCount; /* +0x08 */
    char unk_0A[0x13DC - 10];
} SefReferenceCount;

/* An effect slot of the table sefGetEffectSlot returns: flags at +0x64. */
typedef struct SefEffectSlot {
    char unk_00[0x64];
    u32 effectFlags; /* +0x64 */
} SefEffectSlot;

/* The studio block (gSbStudioBlock): flags at +0x10. */
typedef struct SbStudioBlock {
    char unk_00[0x10];
    union {
        s64 studioFlags;
        u64 studioFlagsUnsigned;
    };
} SbStudioBlock;

extern SbStudioBlock x3_gSbStudioBlock;
extern s32 x3_sefScriptKind;
extern s32 x3_sefOwnerGroupDelay;
extern s32 x3_sefSpecListAddress;
extern u16 x3_gSefExecSteps;
extern SefReferenceCount sefReferenceCounts[];
extern SefSpawnKey x3_sefRequestKeyBlock;
SefSchedulerEntry *x3_sefGetScheduler(void);
s16 *x3_scScriptLookup(s32, s32 *, s32, s32 *);
s32 x3_sefCreateScheduler(s16 *, SefSpawnKey *, s32, s16 *, s32);
SefSpawnOutput *x3_sefGetEffectTransform(s32);
SefEffectSlot *x3_sefGetEffectSlot(s32);

/* Adds one reference to the sefReferenceCounts entry at index. */
static inline void sefIncrementRef(s32 referenceIndex) {
    SefReferenceCount *referenceSlot = &sefReferenceCounts[referenceIndex];
    referenceSlot->referenceCount++;
}

/* Copies the request's vectors into the output record and stores the group. */
static inline void copyRequestVectorsToOutput(SefSpawnOutput *spawnOutput, SefSpawnRequest *spawnRequest,
                                              s32 effectKey) {
    QuadwordCopyT0(&spawnOutput->vector00, &spawnRequest->vector40);
    QuadwordCopyT0(&spawnOutput->vector10, &spawnRequest->vector60);
    QuadwordCopyT0(&spawnOutput->vector20, &spawnRequest->vector70);
    spawnOutput->effectKey = effectKey;
}

/*
 * Output link used by two spawn modes: when sefSpecListAddress is set, sefGroupSpawn
 * picks an actor, and that actor's output record receives the request.
 */
#define SPAWN_LINK_OUTPUT()                                                                                            \
    if (x3_sefSpecListAddress) {                                                                                          \
        schedIndex = x3_sefGroupSpawn(x3_sefSpecListAddress, schedTable, schedIndex, effectKey, &requestKey);                \
        if (schedIndex >= 0) {                                                                                         \
            actor = x3_sefGetActorSlot(schedIndex);                                                                       \
            spawnOutput = x3_sefGetEffectTransform(actor->actorId);                                                       \
            if (spawnOutput) {                                                                                         \
                copyRequestVectorsToOutput(spawnOutput, spawnRequest, effectKey);                                      \
            }                                                                                                          \
        }                                                                                                              \
    }

/*
 * Spawns the effect a request describes: picks the scheduler table of its
 * group, creates the scheduler entry for the current spawn mode (sefScriptKind),
 * then either stores the vectors of an early request in the entry or keeps
 * the key block for the next request. Returns the entry, or the actor when no
 * entry was made.
 */
void *x3_sefSpawnEffectFromRequest(SefSpawnRequest *spawnRequest) {
    SefSpawnKey requestKey;
    s32 schedTableOffset;
    s32 schedTableFlag;
    s32 otherSchedOffset;
    SefSchedulerEntry *ownerGroupSlot;
    s32 ownerGroupCount;
    SefSchedulerEntry *schedSlot;
    SefGroupActor *actor;
    s32 effectKey;
    SefSchedulerEntry *sched;
    s16 *schedTable;
    s16 *otherSchedTable;
    u32 updatedFlags;
    s32 schedIndex;
    s32 spawnMode;
    s32 anySlotBusy;
    s32 subSlotNumber;
    SefSpawnOutput *spawnOutput;
    SefEffectSlot *effectSlot;
    SefSchedulerEntry *schedEntry;

    schedSlot = 0;
    actor = 0;
    ownerGroupSlot = 0;
    if (spawnRequest->effectName) {
        effectKey = x3_srsParseEffectFileName(spawnRequest->effectName);
    } else {
        effectKey = spawnRequest->effectKey;
    }
    if (spawnRequest->playState && ((effectKey >> 12) & 0x3FF) == 200) {
        return 0;
    }
    sched = x3_sefGetScheduler();
    schedIndex = -1;
    schedTableFlag = 0;
    schedTable = x3_scScriptLookup(effectKey, &schedTableOffset, 1, &schedTableFlag);
    if (!schedTable) {
        return 0;
    }
    memset(&requestKey, 0, sizeof(requestKey));
    requestKey.unk_00 = spawnRequest->sourceActor;
    requestKey.unk_04 = spawnRequest->target;
    requestKey.unk_08 = spawnRequest->children[0];
    requestKey.unk_0C = spawnRequest->children[1];
    requestKey.unk_10 = spawnRequest->children[2];
    requestKey.unk_14 = spawnRequest->unk_14;
    requestKey.effectKey = (s32 *)effectKey;
    requestKey.scale = spawnRequest->speed;
    requestKey.unk_20 = spawnRequest->unk_3A;
    requestKey.unk_22 = spawnRequest->unk_3C;
    requestKey.unk_24 = spawnRequest->unk_18;
    requestKey.unk_28 = spawnRequest->unk_1C;
    requestKey.unk_2C = spawnRequest->unk_20;
    x3_gSbStudioBlock.studioFlags &= ~0x10;
    spawnMode = x3_sefScriptKind;
    if (spawnMode == 64) {
        if (schedTableOffset) {
            schedIndex = x3_sefCreateScheduler(schedTable + schedTableOffset, &requestKey, 0, schedTable,
                                            spawnRequest->reuseRecord);
            if (schedIndex >= 0) {
                schedSlot = sched + schedIndex;
                subSlotNumber = 0;
                anySlotBusy = 0;
                for (; subSlotNumber < 32; subSlotNumber++) {
                    if (schedSlot->subSlotBusy[subSlotNumber] >= 0) {
                        anySlotBusy = 1;
                        break;
                    }
                }
                if (!anySlotBusy) {
                    sefIncrementRef(schedSlot->refId);
                    schedSlot = 0;
                    x3_sefReleaseEffectRecord(schedIndex);
                    schedIndex = -1;
                }
            }
        }
        SPAWN_LINK_OUTPUT()
    } else if (spawnMode == 62 || spawnMode == 65 || spawnMode == 66) {
        ownerGroupCount = x3_sefCountOwnerGroupRecords(effectKey, x3_gSefExecSteps);
        if (x3_sefScriptKind == 65) {
            x3_svSceneFlagsSet(1);
        }
        if (ownerGroupCount == 0) {
            otherSchedTable = x3_scScriptLookup(effectKey, &otherSchedOffset, 0, 0);
            if (otherSchedTable) {
                schedIndex =
                    x3_sefCreateScheduler(otherSchedTable + otherSchedOffset, &requestKey, 0, otherSchedTable, -1);
                if (schedIndex >= 0) {
                    schedEntry = sched + schedIndex;
                    if (x3_sefCountFlaggedEffects(schedEntry) == 0) {
                        schedEntry->schedFlags = (schedEntry->schedFlags | 0x08000000) & 0xFDFFFFFF;
                    } else {
                        schedEntry->schedFlags |= 0x0A000000;
                    }
                    ownerGroupSlot = &sched[schedIndex];
                    if (x3_sefScriptKind == 65) {
                        updatedFlags = ownerGroupSlot->schedFlags | 0x00802000;
                        ownerGroupSlot->schedFlags = updatedFlags;
                    }
                }
            }
            if (x3_sefScriptKind == 66) {
                SPAWN_LINK_OUTPUT()
            }
        } else {
            x3_sefClearOwnerGroupFlags(effectKey, x3_gSefExecSteps, 0x02000000);
            x3_gSbStudioBlock.studioFlags |= 0x10;
        }
        if (schedTableOffset) {
            schedIndex = x3_sefScheduleEffectRecord(schedTable + schedTableOffset, &requestKey, 0, schedTable,
                                                 x3_sefOwnerGroupDelay * ownerGroupCount, -1, 1, 0);
            if (schedIndex >= 0) {
                schedSlot = sched + schedIndex;
                if (x3_sefScriptKind == 65) {
                    schedSlot->schedFlags |= 0x00804000;
                }
                effectSlot = x3_sefGetEffectSlot(schedSlot->subSlotBusy[0]);
                if (effectSlot && schedTableFlag) {
                    effectSlot->effectFlags |= 0x20000000;
                }
            }
        }
        x3_sefRegisterGroupCenter(effectKey, x3_gSefExecSteps);
    } else {
        schedIndex =
            x3_sefCreateScheduler(schedTable + schedTableOffset, &requestKey, 0, schedTable, spawnRequest->reuseRecord);
        if (schedIndex >= 0) {
            schedSlot = sched + schedIndex;
            if (x3_sefScriptKind == 61) {
                schedSlot->schedFlags |= 0x00800000;
            }
        }
    }
    if (schedSlot) {
        sefIncrementRef(schedSlot->refId);
    }
    if (ownerGroupSlot) {
        sefIncrementRef(ownerGroupSlot->refId);
    }
    if (actor) {
        sefIncrementRef(actor->resourceType);
    }
    if (schedSlot == 0) {
        return actor;
    }
    schedSlot->spawnCounter = spawnRequest->spawnCounter;
    if (spawnRequest->playState == 0) {
        x3_sefRequestKeyBlock.unk_00 = spawnRequest->sourceActor;
        x3_sefRequestKeyBlock.unk_20 = spawnRequest->unk_3A;
        x3_sefRequestKeyBlock.unk_04 = spawnRequest->target;
        x3_sefRequestKeyBlock.unk_22 = spawnRequest->unk_3C;
        x3_sefRequestKeyBlock.unk_08 = spawnRequest->children[0];
        x3_sefRequestKeyBlock.effectKey = (s32 *)effectKey;
        x3_sefRequestKeyBlock.scale = spawnRequest->speed;
        x3_sefRequestKeyBlock.unk_0C = spawnRequest->children[1];
        x3_sefRequestKeyBlock.unk_10 = spawnRequest->children[2];
        x3_sefRequestKeyBlock.unk_14 = spawnRequest->unk_14;
    } else {
        QuadwordCopyT0(&schedSlot->vector10, &spawnRequest->vector40);
        QuadwordCopyT0(&schedSlot->vector20, &spawnRequest->vector50);
        QuadwordCopyT0(&schedSlot->vector30, &spawnRequest->vector60);
        QuadwordCopyT0(&schedSlot->vector40, &spawnRequest->vector70);
        {
            updatedFlags = schedSlot->schedFlags | 0x12;
            schedSlot->schedFlags = updatedFlags;
        }
    }
    return schedSlot;
}

extern s32 x3_gSefFieldTypeFlags[];
void x3_scWaterCrossingTableReset(s32 mode);

/* Stores the field type of the stage (the value a battle script native keeps in gMapFieldType): resets the water
 * crossing table with it (scWaterCrossingTableReset), then sets the three gSefFieldTypeFlags words: field type 1 clears
 * them all, 2 clears word 2 and sets words 0 and 1, any other type sets them all. Word 0 lets line effects keep their
 * gravity and word 1 their bounce (seft.c); word 2 is not read. */
void x3_sefSetFieldType(s32 fieldType) {
    x3_scWaterCrossingTableReset(fieldType);
    switch (fieldType) {
    case 1:
        x3_gSefFieldTypeFlags[0] = 0;
        x3_gSefFieldTypeFlags[1] = 0;
        x3_gSefFieldTypeFlags[2] = 0;
        break;
    case 2:
        x3_gSefFieldTypeFlags[2] = 0;
        x3_gSefFieldTypeFlags[0] = 1;
        x3_gSefFieldTypeFlags[1] = 1;
        break;
    default:
        x3_gSefFieldTypeFlags[0] = 1;
        x3_gSefFieldTypeFlags[1] = 1;
        x3_gSefFieldTypeFlags[2] = 1;
        break;
    }
}

/* Returns the effectEntryFlags of the sef entry whose id is entryId, or 0 when there is none. */
int x3_sefActorFlagsGet(int entryId) {
    SefEntryTable *effectEntryTable;
    SefEntry *effectEntry;
    int i;

    if (entryId != 0) {
        effectEntryTable = &x3_sefEffectEntryTable;
        i = 0;
        if (effectEntryTable->effectEntryCount > 0) {
            do {
                effectEntry = &effectEntryTable->effectEntries[i];
                if (effectEntry->id == entryId) {
                    return effectEntry->effectEntryFlags;
                }
                i++;
            } while (i < effectEntryTable->effectEntryCount);
        }
    }
    return 0;
}

/* Returns the count of live slots of a record (byte +0x14A), or 0 for a group handle. */
u8 x3_sefEffectLiveSlotCount(SefEffectObject *effectObject) {
    if ((effectObject != 0) && (effectObject->handleClass == 0)) {
        return effectObject->liveSlotCount;
    }
    return 0U;
}

s32 x3_sefGroupIsAlive();
s32 x3_sefKeyedSlotIsFlagged();

/* Returns nonzero while the effect still plays: for a record its word at +0x50 or its keyed-slot flag, for a group
 * sefGroupIsAlive (the group has live emitters). */
s32 x3_sefEffectIsAlive(SefEffectObject *effectObject) {
    s32 isFlagged;

    isFlagged = 0;
    if (effectObject != 0) {
        if (effectObject->handleClass == 0) {
            isFlagged = effectObject->resetVector50Word != 0;
            if (isFlagged == 0) {
                isFlagged = x3_sefKeyedSlotIsFlagged(effectObject->effectIndex);
            }
        } else {
            isFlagged = x3_sefGroupIsAlive(effectObject);
        }
    }
    return isFlagged;
}

s32 x3_sefKeptEffectKeys[] = {0x00136014, 0x00136015, -1, 0};
