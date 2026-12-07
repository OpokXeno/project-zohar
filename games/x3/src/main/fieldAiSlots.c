#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/xzSegmentBox.h"
#include "main/mapProbeTransform.h"
#include "main/undulate.h"

/* One value of the scratchpad block at 0x70000000 (the field AI work block lives at +0x3F10). */
#define SLOT_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

typedef signed char s8;

typedef int s32;

typedef short s16;

typedef float f32;

typedef unsigned char u8;

typedef unsigned int u32;

typedef unsigned short u16;

/* Control block of the field AI (global gFieldAiWork). */
/* Address of a byte at a runtime offset from a base pointer. */
#define BYTE_OFFSET(base, offset) ((u8 *)(base) + (offset))
/* The s32 entry at byte offset 8 + index * 4 of a SlotRuntime (indexed by index). */
#define SLOT_TABLE_VALUE(state, index) (*(s32 *)BYTE_OFFSET(state, ((index) << 2) + 8))

typedef struct FieldAi {
    u8 *memoryBase;
    s32 currentRecord;
    s32 memorySize;
    u32 slotCount;
    s32 cursor;
    u8 *sectionBuffer;
    s32 playerActor;
    s16 channelHandle;
    u16 subRecordIndex;
    void *unk_20;
    u8 *playerMotionTable;
    s32 frameRequests;
    struct FieldAiWorkBlock *workBlock;
    s32 lastMover;
    s32 flags;
} FieldAi;

typedef struct FieldAiInstanceView {
    u8 unk_00[0x10];
    s32 cursor;
    u8 *sectionBuffer;
    s32 playerActor;
    s16 channelHandle;
    s16 unk_1E;
    struct SlotInstance *slotInstance;
    u8 unk_24[4];
    s32 frameRequests;
    u8 unk_2C[8];
    s32 flags;
} FieldAiInstanceView;

extern FieldAi x3_gFieldAiWork[];

typedef struct SlotSavedValue {
    s32 storedValue;
    s32 unk_04;
} SlotSavedValue;

typedef struct SlotRecord {
    u8 unk_00[0xE];
    u16 pendingFlag;
    u16 slotOffset;
    u16 used;
    u16 limit;
} SlotRecord;

typedef struct SlotRuntime {
    u8 unk_00[0xC];
    void *callback;
    s32 unk_10;
    void *boundRequest;
    SlotSavedValue savedValues[8];
    s32 valueSelector;
    s32 unk_5C;
} SlotRuntime;

typedef struct SlotBinding {
    s32 bindingBits;
    struct ActorSlot *actorSlot;
    SlotRuntime *runtime;
    s16 channelHandle;
} SlotBinding;

typedef struct SlotInstance {
    u8 unk_00[2];
    s16 initialValue;
    s16 unk_04;
    s16 unk_06;
    s16 unk_08;
    u8 unk_0A[0x26];
    f32 scale;
} SlotInstance;

static SlotBinding **gSlotBindingTable;

typedef struct MoveRequest {
    u8 unk_00[0xE];
    u16 issuedBits;
    DoublewordVector4 vec10;
    f32 unk_20;
    s16 slotNumber;
    s16 rotationAngle;
    s16 rotationStep;
    s16 setFlag800;
    f32 unk_2C;
    f32 unk_30;
    u8 unk_34[8];
    f32 speed;
} MoveRequest;

typedef union ActorRefFlags {
    u32 word;
    s32 signedWord;
} ActorRefFlags;

typedef struct ActorRef {
    u32 flags;
    u8 unk_04[8];
    s16 slotId;
} ActorRef;

typedef struct ActorLink {
    u8 unk_00[0x3C];
    f32 speed;
} ActorLink;

typedef struct ActorParams {
    u8 unk_00[0x10];
    f32 unk_10;
    f32 unk_14;
} ActorParams;

typedef struct ActorSlot {
    u8 unk_00[0x10];
    f32 radius;
    f32 height;
    u8 unk_18[8];
    DoublewordAlignedVector4 position;
    u8 unk_30[0x24];
    f32 motionValue;
    u8 unk_58[0x648];
    u8 probe[0xC]; /* kept: the probe calls read this block as FloorKindView (tu350.c) or as MapCollisionObject
                      (undulate.c); the casts sit at each call */
    s32 probeCount;
} ActorSlot;

typedef struct ActorBinding {
    u8 unk_00[0x1C];
    ActorLink *motionLink;
    u8 unk_20[0xC];
    ActorParams *motionParams;
    u8 unk_30[0x2C];
    s32 unk_5C;
} ActorBinding;

typedef struct FieldAiWorkBlock {
    AlignedVector4 offset;
    u8 unk_10[0x20];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[0x1C];
    f32 stepRate;
    u8 unk_5C[8];
    s32 targetId;
    u8 unk_68[0x14];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlot *actorSlot;
    void *subRecord;
    ActorRef *actorRef;
    ActorBinding *binding_AC;
    u8 unk_B0[8];
    void *unk_B8;
    s16 subRecordIndex;
    u8 unk_BE[2];
    u8 unk_C0[0xA];
    s16 unk_CA;
} FieldAiWorkBlock;

extern FieldAiWorkBlock *gFieldAiWorkBlock[];
extern MoveRequest *gFieldAiCurrentRecord[];
extern s32 x3_gSysHandle[];

/* Sets gSysHandle[0] to requestedHandle, or creates a 0x100-byte record through mapRecordGroupFind when requestedHandle
 * is 0. */
void x3_sysHandleSetOrCreate(s32 requestedHandle) {
    MapRecordGroup *createdHandle;

    if (requestedHandle != 0) {
        x3_gSysHandle[0] = requestedHandle;
        return;
    }
    createdHandle = x3_mapRecordGroupFind(0x100, -1);
    x3_gSysHandle[0] = (s32)createdHandle; /* kept: the handle word stores the record address */
}

/* Empty hook for a slot bind. */
void x3_slotBindNoop(s16 slotId) {}

/* Empty hook for a slot unbind. */
void x3_slotUnbindNoop(void) {}

/* Clears unk_10, the callback and the eight saved values of a slot runtime. */
void x3_slotStateReset(SlotBinding *slotBinding) {
    SlotSavedValue *recordCursor;
    s32 i;
    SlotRuntime *slotRuntime;
    slotRuntime = slotBinding->runtime;
    if (slotRuntime != 0) {
        recordCursor = &slotRuntime->savedValues[7];
        slotRuntime->unk_10 = 0;
        slotRuntime->callback = 0;
        for (i = 0; i < 8; i++) {
            recordCursor->storedValue = 0;
            recordCursor--;
        }
    }
}

/* Clears unk_10 and the eight saved values of a slot runtime, from the last one down. */
void x3_slotSavedValuesClear(SlotBinding *slotBinding) {
    SlotSavedValue *recordCursor;
    s32 i;
    SlotRuntime *slotRuntime;

    slotRuntime = slotBinding->runtime;
    if (slotRuntime != 0) {
        slotRuntime->unk_10 = 0;
        recordCursor = &slotRuntime->savedValues[7];
        for (i = 0; i < 8; i++) {
            recordCursor->storedValue = 0;
            recordCursor--;
        }
    }
}

extern unsigned char x3_gSectionOffsetBytes[];

typedef union RecordHalfword {
    s16 value;
} RecordHalfword;

void x3_slotSectionRecordsReset();

typedef struct SlotBindingChannel {
    s32 bindingBits;
    s32 channelId;
    SlotRuntime *runtime;
    s16 channelHandle;
    u16 stateFlags;
} SlotBindingChannel;

/*
 * Resets the section records of one slot binding: for each of the 10 sections
 * (sizes in gSectionOffsetBytes) clears two halfwords of the record and, for
 * section 1, fills 32 bytes counting down from 31. Then clears the slot's
 * value selector and its unk_5C word.
 */
void x3_slotSectionRecordsReset(SlotBindingChannel *slotBinding) {
    SlotRuntime *runtime;
    s32 sectionIndex;
    s32 sectionOffset;
    u8 *record;
    u8 *fillAddress;
    s32 fillValue;

    runtime = slotBinding->runtime;
    if (runtime != 0) {
        sectionOffset = 0;
        for (sectionIndex = 0; sectionIndex < 10; sectionIndex++) {
            sectionOffset += x3_gSectionOffsetBytes[sectionIndex];
            record = BYTE_OFFSET(SLOT_TABLE_VALUE(runtime, 0), sectionOffset);
            ((RecordHalfword *)(record + 12))->value = 0;
            ((RecordHalfword *)(record + 14))->value = 0;
            if (sectionIndex == 1) {
                fillAddress = BYTE_OFFSET(SLOT_TABLE_VALUE(runtime, 0), sectionOffset + 55);
                fillValue = 31;
                do {
                    *fillAddress-- = fillValue;
                    fillValue--;
                } while (fillValue >= 0);
                runtime = slotBinding->runtime;
            }
        }
        runtime->valueSelector = 0;
        runtime->unk_5C = 0;
    }
    slotBinding->stateFlags = 0;
}

extern s32 x3_obstacleClaim();
s32 x3_obstacleRelease();

/* Releases the obstacle handle of the player when set, then claims a new one with the 0x3260 request. */
void x3_playerObstacleRecreate(void) {
    if (x3_gFieldAiWork[0].channelHandle != -1) {
        x3_obstacleRelease(x3_gFieldAiWork[0].channelHandle);
    }
    x3_gFieldAiWork[0].channelHandle = x3_obstacleClaim(x3_gFieldAiWork[0].playerActor, 0x3260);
}

void x3_slotSetValueSelector(s32 slotNumber, s32 valueSelector);
void x3_slotApplyPendingFlags(s32 slotNumber);

/* Ends the pending value-selector update of a slot (flag bit 1) and clears its state flags. */
void x3_slotEndSelectorUpdate(s32 slotNumber) {
    SlotBindingChannel *slotBinding;

    slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[slotNumber];
    if (slotBinding->stateFlags != 0) {
        if (slotBinding->stateFlags & 1) {
            x3_slotSetValueSelector(slotNumber, slotBinding->runtime->valueSelector);
            x3_slotApplyPendingFlags(slotNumber);
        }
    }
    ((SlotBindingChannel **)gSlotBindingTable)[slotNumber]->stateFlags = 0;
    ((SlotBindingChannel **)gSlotBindingTable)[slotNumber]->runtime->unk_5C = 0;
}

/* kept apart: it reads up to +0x38 (unk_38), one word past the 0x38-byte FieldAi; a 0x3C struct was NOTSTRICT when
 * merged. */
typedef struct FieldAiExtendedView {
    u8 unk_00[0xC];
    u32 slotCount;
    s32 cursor;
    u8 *sectionBuffer;
    s32 playerActor;
    s16 channelHandle;
    u16 subRecordIndex;
    s32 unk_20;
    u8 unk_24[4];
    s32 frameRequests;
    struct FieldAiWorkBlock *workBlock;
    s32 lastMover;
    s32 flags;
    s32 warningFrames;
} FieldAiExtendedView;

/* Per-frame update of the field AI block: recreates the player's obstacle when request bit 1 is set, mirrors request
 * bit 2 (an enemy chased) into flags bit 3 and counts the warning counter down, then clears the frame requests. */
s32 x3_fieldAiFrameUpdate(void) {
    if (x3_gFieldAiWork[0].frameRequests & 1) {
        x3_playerObstacleRecreate();
    }
    if (x3_gFieldAiWork[0].frameRequests & 2) {
        x3_gFieldAiWork[0].flags |= 8;
    } else {
        x3_gFieldAiWork[0].flags &= ~8;
    }
    if (((FieldAiExtendedView *)&x3_gFieldAiWork)->warningFrames != 0) {
        ((FieldAiExtendedView *)&x3_gFieldAiWork)->warningFrames--;
    }
    x3_gFieldAiWork[0].frameRequests = 0;
    x3_gFieldAiWork->lastMover = 0;
    return 1;
}

typedef struct StreamDevice {
    u8 unk_000[0x6BC];
    s32 requestedHandle;
} StreamDevice;

void x3_pathAgentsTick(void);

/* Binds the field AI block to the work block: sets the system handle from the player's actor, then records the actor
 * and the 2051 status word. */
void x3_fieldAiBindWorkBlock(void) {
    FieldAiWorkBlock *runtime;

    runtime = x3_gFieldAiWork[0].workBlock;
    x3_sysHandleSetOrCreate(((StreamDevice *)x3_gFieldAiWork[0].playerActor)->requestedHandle);
    x3_pathAgentsTick();
    runtime->unk_9C = x3_gFieldAiWork[0].playerActor;
    x3_mapCollisionObjectInit(
        (MapCollisionObject *)&runtime->unk_C0); /* kept: unk_C0 is the head of the collision object */
    runtime->unk_CA = 2051;
}

typedef struct SlotCache {
    u8 unk_00[0x60];
    f32 stepThreshold;
    u8 unk_64[0x18];
    SlotInstance *instance0;
    SlotInstance *instance7;
    u8 unk_84[0x14];
    SlotInstance *instance2;
    s32 unk_9C;
    s32 bindingWord;
    s32 subRecord;
    SlotBindingChannel *binding;
    SlotRuntime *runtime;
    s32 slotNumber;
    SlotInstance *instance9;
    SlotInstance *instance8;
} SlotCache;

SlotBinding *x3_slotBindingFetch(s32 slotNumber);
SlotInstance *x3_slotSectionGet(s32 slotNumber, s32 valueSelector, s32 summedLength);
s32 x3_pathAgentSteerOutput();

/* Caches the binding and the slot instances of slotNumber in the actor runtime's SlotCache view. */
void x3_slotCacheFill(s32 slotNumber) {
    SlotCache *cache;

    cache = (SlotCache *)gFieldAiWorkBlock[0];
    cache->binding = ((SlotBindingChannel * (*)(s32 slotNumber)) x3_slotBindingFetch)(slotNumber);
    cache->subRecord = x3_pathAgentSteerOutput(cache->binding->channelHandle);
    cache->runtime = cache->binding->runtime;
    cache->bindingWord = cache->binding->channelId;
    cache->slotNumber = slotNumber;
    cache->instance9 = x3_slotSectionGet(slotNumber, 0, 9);
    cache->instance8 = x3_slotSectionGet(cache->slotNumber, 0, 8);
    cache->stepThreshold = 0.1f;
    cache->instance0 = x3_slotSectionGet(cache->slotNumber, 0, 0);
    cache->instance7 = x3_slotSectionGet(cache->slotNumber, 0, 7);
    cache->instance2 = x3_slotSectionGet(cache->slotNumber, 0, 2);
    cache->instance0->scale = -1000.0f;
}

void x3_playerScriptedMoveUpdate(void);

/* While flags bit 2 (player under script control) is set, copies the track handle, actor and motion table into the work
 * block, then calls playerScriptedMoveUpdate (playerScriptedMoveUpdate). */
void x3_fieldAiPlayerScriptedMove(void) {
    FieldAiWorkBlock *runtime;
    s32 subRecordIndex;

    if ((x3_gFieldAiWork[0].flags & 2) == 0) {
        return;
    }
    runtime = x3_gFieldAiWork[0].workBlock;
    subRecordIndex = x3_gFieldAiWork[0].subRecordIndex;
    runtime->subRecordIndex = subRecordIndex;
    runtime->actorSlot = (ActorSlot *)x3_gFieldAiWork[0].playerActor;
    runtime->unk_B8 = x3_gFieldAiWork[0].unk_20;
    runtime->subRecord = ((void *(*)(s16 index))x3_pathAgentSteerOutput)((s16)subRecordIndex);
    x3_playerScriptedMoveUpdate();
}

typedef struct SlotBufferView {
    s32 bufferSize;
    u8 *bufferStart;
    u8 *bufferCursor;
} SlotBufferView;

typedef struct {
    SlotBinding **table;
} SlotTableViewA;

static s32 gWarningOffFrames[];
static unsigned char gSlotMemoryBlock[];

// Lays out the stream-writer slot state in the scratchpad-backed block at gSlotMemoryBlock: the binding table, 128
// binding records, one runtime record and 0x900-byte channel area per slot, then the per-slot 1280-byte buffers.
void x3_slotMemoryLayoutInit(s32 layoutSlotCount) {
    u8 *memoryCursor;
    u8 *runtimeBuffer;
    s32 bufferSize;
    SlotBinding *nextRecord;
    s32 i;
    u8 *buffer = gSlotMemoryBlock;
    SlotBinding **bindingTable;

    if (layoutSlotCount < 33) {
        buffer = x3_pathAgentSystemInitBuffer(buffer);
        x3_gFieldAiWork[0].memoryBase = buffer;
        x3_gFieldAiWork[0].slotCount = layoutSlotCount;
        bindingTable = (SlotBinding **)buffer;
        ((SlotTableViewA *)&gSlotBindingTable)->table = bindingTable;
        buffer = (u8 *)bindingTable + 512;
        nextRecord = (SlotBinding *)buffer;
        for (i = 0; i < 128; i++) {
            bindingTable[i] = nextRecord;
            nextRecord->bindingBits = 0;
            nextRecord->runtime = 0;
            nextRecord++;
        }
        for (i = 0; i < layoutSlotCount; i++) {
            bindingTable[i]->runtime = (SlotRuntime *)nextRecord;
            nextRecord = (SlotBinding *)((u8 *)nextRecord + 0x60);
        }
        memoryCursor = (u8 *)(((s32)nextRecord + 15) & ~15);
        for (i = 0; i < layoutSlotCount; i++) {
            gSlotBindingTable[i]->channelHandle = x3_pathAgentAllocate(memoryCursor, 128);
            memoryCursor += 0x900;
        }
        x3_gFieldAiWork[0].subRecordIndex = x3_pathAgentAllocate(memoryCursor, 128);
        memoryCursor += 0x900;
        x3_gFieldAiWork[0].unk_20 = memoryCursor;
        memoryCursor = memoryCursor + 128;
        x3_gFieldAiWork[0].playerMotionTable = memoryCursor;
        memoryCursor += 32;
        for (i = 0; i < 32; i++) {
            x3_gFieldAiWork[0].playerMotionTable[i] = i;
        }
        memoryCursor = (u8 *)(((s32)memoryCursor + 15) & ~15);
        for (i = layoutSlotCount; i < 128; i++) {
            bindingTable = gSlotBindingTable;
            bindingTable[i]->channelHandle = -1;
        }
        bufferSize = 1280;
        for (i = 0; i < layoutSlotCount; i++) {
            SlotBinding *binding = gSlotBindingTable[i];

            runtimeBuffer = memoryCursor + i * bufferSize;
            ((SlotBufferView *)binding->runtime)->bufferCursor = runtimeBuffer;
            ((SlotBufferView *)binding->runtime)->bufferStart = runtimeBuffer;
            ((SlotBufferView *)binding->runtime)->bufferSize = bufferSize;
            x3_slotStateReset(binding);
            x3_slotSectionRecordsReset((SlotBindingChannel *)gSlotBindingTable[i]);
        }
        x3_gFieldAiWork[0].workBlock = &SLOT_SCRATCHPAD(struct FieldAiWorkBlock, 0x3F10);
        x3_gFieldAiWork[0].channelHandle = -1;
        x3_gFieldAiWork[0].memorySize = memoryCursor + bufferSize * i - gSlotMemoryBlock;
        x3_gFieldAiWork[0].frameRequests = 0;
        x3_gFieldAiWork[0].flags = 0;
        ((s32 *)x3_gFieldAiWork)[14] = 0;
        x3_gFieldAiWork[0].playerActor = 0;
    }
}

void x3_pathAgentReset();
void x3_slotStateReset(SlotBinding *slotBinding);

/* Claims the first free slot binding below the slot count of the field AI, marks it with 0x10000000 and returns its
 * index, or -1. */
s32 x3_slotBindingClaimFirst(s32 channelId) {
    s32 i;
    SlotBindingChannel *slotBinding;

    for (i = 0; i < x3_gFieldAiWork[0].slotCount; i++) {
        slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[i];
        if (slotBinding->bindingBits == 0) {
            x3_pathAgentReset(slotBinding->channelHandle);
            {
                SlotBindingChannel *record = ((SlotBindingChannel **)gSlotBindingTable)[i];
                record->bindingBits = 0x10000000;
                record->channelId = channelId;
                x3_slotStateReset((SlotBinding *)record); /* kept: record is the SlotBindingChannel view of this binding */
            }
            x3_slotSectionRecordsReset(((SlotBindingChannel **)gSlotBindingTable)[i]);
            return i;
        }
    }
    return -1;
}

/* Claims a free slot binding (marked 0x30000000): first from the slot count up to 128, then from 0 up to that count.
 * Returns its index, or -1. */
s32 x3_slotBindingClaim(s32 channelId) {
    s32 i;
    SlotBindingChannel *slotBinding;

    for (i = x3_gFieldAiWork[0].slotCount; i < 128; i++) {
        slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[i];
        if (slotBinding->bindingBits == 0) {
            slotBinding->bindingBits = 0x30000000;
            slotBinding->channelId = channelId;
            x3_slotSectionRecordsReset(slotBinding);
            return i;
        }
    }
    for (i = 0; i < x3_gFieldAiWork[0].slotCount; i++) {
        slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[i];
        if (slotBinding->bindingBits == 0) {
            slotBinding->bindingBits = 0x30000000;
            slotBinding->channelId = channelId;
            x3_slotSectionRecordsReset(slotBinding);
            return i;
        }
    }
    return -1;
}

// Per-frame slot callback pass: for each active slot (bindingBits 0x10000000 set, 0x20000000 clear, state 1) it
// runs the slot callback, or else the stored primary and saved callbacks; then slotEndSelectorUpdate for slots still
// bound.
void x3_slotRunCallbacks(void) {
    /* kept apart: the primary slot is a SlotSavedValue view of runtime unk_10/boundRequest; the field types decide the
     * emitted order. */
    typedef struct SlotRuntimeDispatch {
        u8 unk_00[0xC];
        void *callback;
        SlotSavedValue primary[1];
        SlotSavedValue savedValues[8];
    } SlotRuntimeDispatch;
    SlotBinding *slotBinding;
    s32 slotIndex;
    s32 savedIndex;
    void (*callback)(void);

    if (x3_fieldAiFrameUpdate() == 0) {
        return;
    }
    x3_fieldAiBindWorkBlock();
    slotBinding = gSlotBindingTable[0];
    for (slotIndex = 0; slotIndex < x3_gFieldAiWork[0].slotCount; slotIndex++, slotBinding++) {
        if (!(slotBinding->bindingBits & 0x10000000)) {
            continue;
        }
        if (slotBinding->bindingBits & 0x20000000) {
            continue;
        }
        if ((slotBinding->bindingBits & 0xF) != 1) {
            continue;
        }
        x3_slotCacheFill(slotIndex);
        callback = (void (*)(void))slotBinding->runtime->callback;
        if (callback != 0) {
            callback();
        } else {
            for (savedIndex = 0; savedIndex < 1; savedIndex++) {
                SlotRuntimeDispatch *runtime = (SlotRuntimeDispatch *)slotBinding->runtime;
                void (*primaryCallback)(void) = (void (*)(void))runtime->primary[savedIndex].storedValue;

                if (primaryCallback != 0) {
                    x3_gFieldAiWork[0].currentRecord = runtime->primary[savedIndex].unk_04;
                    primaryCallback();
                }
            }
            for (savedIndex = 0; savedIndex < 8; savedIndex++) {
                SlotRuntime *runtime = slotBinding->runtime;
                void (*savedCallback)(void) = (void (*)(void))runtime->savedValues[savedIndex].storedValue;

                if (savedCallback != 0) {
                    x3_gFieldAiWork[0].currentRecord = runtime->savedValues[savedIndex].unk_04;
                    savedCallback();
                }
            }
        }
    }
    for (slotIndex = 0; slotIndex < x3_gFieldAiWork[0].slotCount; slotIndex++) {
        if (gSlotBindingTable[slotIndex]->bindingBits & 0x10000000) {
            x3_slotEndSelectorUpdate(slotIndex);
        }
    }
    x3_fieldAiPlayerScriptedMove();
}

/* When bindingBits bit 0x10000000 is set, resets the channel, the slot state and its section records (the runtime must
 * exist). */
void x3_slotFlagsNotify(s32 slotNumber) {
    extern void x3_slotStateReset();
    s32 flag_bit;
    SlotBinding *slotBinding;

    slotBinding = gSlotBindingTable[slotNumber];
    flag_bit = slotBinding->bindingBits & 0x10000000;
    if (flag_bit != 0) {
        slotBinding->bindingBits = flag_bit;
        if (slotBinding->runtime != 0) {
            x3_pathAgentReset(slotBinding->channelHandle);
            x3_slotStateReset(gSlotBindingTable[slotNumber]);
            x3_slotSectionRecordsReset(
                (SlotBindingChannel *)gSlotBindingTable[slotNumber]); /* kept: the SlotBindingChannel view, as in
                                                                         slotSectionRecordsReset's definition */
        }
    }
}

/* Applies the pending flags of a slot: when bit 0x10000000 is set the low nibble becomes 1, and bit 0x20000000
 * re-acquires the channel handle. */
void x3_slotApplyPendingFlags(s32 slotNumber) {
    SlotBindingChannel *slotBinding;

    slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[slotNumber];
    if (slotBinding->bindingBits & 0x10000000) {
        slotBinding->bindingBits = (slotBinding->bindingBits & ~0xF) | 1;
        if (slotBinding->bindingBits & 0x20000000) {
            if (slotBinding->channelHandle != -1) {
                x3_obstacleRelease(slotBinding->channelHandle);
            }
            ((SlotBindingChannel **)gSlotBindingTable)[slotNumber]->channelHandle =
                x3_obstacleClaim(((SlotBindingChannel **)gSlotBindingTable)[slotNumber]->channelId, 0x3260);
        }
    }
}

/* Applies the pending flags of every slot below the slot count of the field AI. */
void x3_slotBindingApplyAll(void) {
    s32 slotIndex;

    for (slotIndex = 0; slotIndex < x3_gFieldAiWork[0].slotCount; slotIndex++) {
        x3_slotApplyPendingFlags(slotIndex);
    }
}

/* When bindingBits bit 0x10000000 is set, sets the low nibble of the binding word to 2. */
void x3_slotStateSetReady(s32 slotNumber) {
    SlotBinding *slotBinding;
    s32 bindingBits;

    slotBinding = gSlotBindingTable[slotNumber];
    bindingBits = slotBinding->bindingBits;
    if (bindingBits & 0x10000000) {
        slotBinding->bindingBits = (bindingBits & ~0xF) | 2;
    }
}

/* Moves every pending slot (bit 0x10000000) below the slot count of the field AI to state 2. */
void x3_slotMarkPendingReady(void) {
    s32 slotIndex;
    SlotBindingChannel *slotBinding;

    for (slotIndex = 0; slotIndex < x3_gFieldAiWork[0].slotCount; slotIndex++) {
        slotBinding = ((SlotBindingChannel **)gSlotBindingTable)[slotIndex];
        if (slotBinding->bindingBits & 0x10000000) {
            slotBinding->bindingBits = (slotBinding->bindingBits & ~0xF) | 2;
        }
    }
}

/* Releases a slot binding: with bit 0x20000000 set, clears its channel handle, otherwise calls pathAgentReset; then
 * zeroes bindingBits. */
void x3_slotReleaseBinding(s32 slotNumber) {
    SlotBinding *slotBinding;
    SlotBinding **table;

    table = gSlotBindingTable;
    slotBinding = table[slotNumber];
    if (slotBinding->bindingBits & 0x20000000) {
        if (slotBinding->channelHandle != -1) {
            x3_obstacleRelease(slotBinding->channelHandle);
            table = gSlotBindingTable;
            table[slotNumber]->channelHandle = -1;
        }
    } else {
        x3_pathAgentReset(slotBinding->channelHandle);
        table = gSlotBindingTable;
    }
    table[slotNumber]->bindingBits = 0;
}

/* Returns the scale of a slot instance. */
f32 x3_slotGetScale(s32 slotNumber) {
    return x3_slotSectionGet(slotNumber, 0, 0)->scale;
}

/* Sets the scale of a slot instance. */
void x3_slotSetScale(s32 slotNumber, f32 scale) {
    x3_slotSectionGet(slotNumber, 0, 0)->scale = scale;
}

void x3_slotSavedValuesClear(SlotBinding *slotBinding);
void x3_slotSelectMovementRequest();
void x3_slotBuildSectionHandlers();

/* Sets the valueSelector of a slot: clears its saved values, stores the selector, selects the movement request handler
 * and rebuilds the section handlers. */
void x3_slotSetValueSelector(s32 slotNumber, s32 valueSelector) {
    extern void x3_slotSavedValuesClear();
    SlotBinding *slotBinding;
    SlotBinding *refreshedBinding;

    slotBinding = gSlotBindingTable[slotNumber];
    if (slotBinding->runtime != 0) {
        x3_slotSavedValuesClear(slotBinding);
        refreshedBinding = gSlotBindingTable[slotNumber];
        refreshedBinding->runtime->valueSelector = valueSelector;
        x3_slotSelectMovementRequest(refreshedBinding);
        x3_slotBuildSectionHandlers(gSlotBindingTable[slotNumber]);
    }
}

extern unsigned char x3_npcTalkUpdate[];

/* Arms a slot with the talk handler (npcTalkUpdate) as its override handler: sets request bit 1 of flags, bindingBits
 * 0x100000 and the instance to 1000 with zero unk_04 and unk_06. */
void x3_slotArmTalkHandler(s32 slotNumber) {
    SlotInstance *slotInstance;
    SlotBinding *slotBinding;
    s32 bindingBits;

    slotInstance = x3_slotSectionGet(slotNumber, 0, 8);
    x3_gFieldAiWork[0].flags |= 1;
    slotBinding = gSlotBindingTable[slotNumber];
    slotBinding->runtime->callback = x3_npcTalkUpdate;
    bindingBits = slotBinding->bindingBits;
    slotBinding->bindingBits = bindingBits | 0x100000;
    slotInstance->initialValue = 1000;
    slotInstance->unk_06 = 0;
    slotInstance->unk_04 = 0;
}

/* Initialises a slot instance with initialValue, unk_06 = -1, unk_04 = 0, the talk handler npcTalkUpdate as override
 * handler and bindingBits bit 0x100000. */
void x3_slotInstanceInit(s32 slotNumber, s32 initialValue) {
    SlotInstance *slotInstance;
    SlotBinding *slotBinding;
    slotInstance = x3_slotSectionGet(slotNumber, 0, 8);
    slotInstance->initialValue = initialValue;
    slotBinding = gSlotBindingTable[slotNumber];
    slotInstance->unk_06 = -1;
    slotBinding->runtime->callback = x3_npcTalkUpdate;
    slotBinding->bindingBits = slotBinding->bindingBits | 0x100000;
    slotInstance->unk_04 = 0;
}

/* Disarms the talk handler: clears bindingBits bit 0x100000 and the override handler of a slot, then clears bit 1 of
 * the AI flags (a talk is running). */
void x3_slotDisarmTalkHandler(s32 slotNumber) {
    SlotBinding *slotBinding;
    s32 bindingBits;
    s32 flags34;
    slotBinding = gSlotBindingTable[slotNumber];
    bindingBits = slotBinding->bindingBits & 0xFFEFFFFF;
    slotBinding->bindingBits = bindingBits;
    slotBinding->runtime->callback = 0;
    flags34 = x3_gFieldAiWork[0].flags & (~1);
    x3_gFieldAiWork[0].flags = flags34;
}

extern unsigned char x3_npcReactionRuleUpdate[];

/* Arms the reaction-rule handler: sets the override handler of a slot to npcReactionRuleUpdate and bindingBits bit
 * 0x100000. */
void x3_slotArmReactionHandler(s32 slotNumber) {
    s32 bindingBits;
    SlotBinding *slotBinding;
    slotBinding = gSlotBindingTable[slotNumber];
    slotBinding->runtime->callback = x3_npcReactionRuleUpdate;
    bindingBits = slotBinding->bindingBits | 0x100000;
    slotBinding->bindingBits = bindingBits;
}

/* Disarms the override handler of a slot: clears bindingBits bit 0x100000 and the handler. */
void x3_slotDisarm(s32 slotNumber) {
    SlotBinding *slotBinding;

    slotBinding = gSlotBindingTable[slotNumber];
    slotBinding->bindingBits &= 0xFFEFFFFF;
    slotBinding->runtime->callback = 0;
}

extern unsigned char x3_slotRecordClearVector[];

typedef struct ChannelRuntime {
    u8 unk_00[0xC];
    union {
        void *callback;
        s32 callbackWord;
    };
} ChannelRuntime;

typedef struct ChannelBinding {
    s32 bindingBits;
    u8 unk_04[4];
    ChannelRuntime *runtime;
} ChannelBinding;

/* Returns the slot binding of slotNumber as a ChannelBinding view. */
static inline ChannelBinding *slotBindingAt(s32 slotNumber) {
    return (ChannelBinding *)gSlotBindingTable[slotNumber];
}

void x3_xenoActorSetResetFlags(ChannelBinding *slotBinding);

/* Arms the reset path of a slot with callback slotRecordClearVector and bit 0x200000, unless bit 0x100000 is already
 * set, then sets its reset flags. */
void x3_slotArmResetPath(s32 slotNumber) {
    SlotInstance *slotInstance;
    ChannelBinding *slotBinding;
    s32 bindingBits;

    slotInstance =
        ((SlotInstance * (*)(s32 slotNumber, s32 valueSelector, s32 summedLength)) x3_slotSectionGet)(slotNumber, 0, 8);
    slotBinding = slotBindingAt(slotNumber);
    bindingBits = slotBinding->bindingBits;
    slotBinding->runtime->callback = x3_slotRecordClearVector;
    if (!(bindingBits & 0x100000)) {
        slotBinding->bindingBits = bindingBits | 0x200000;
        slotInstance->unk_04 = 0;
    }
    x3_xenoActorSetResetFlags(slotBindingAt(slotNumber));
}

void x3_sbNativeActorClearResetFlags(SlotBinding *slotBinding);

typedef struct SlotTableRef {
    SlotBinding **entries;
} SlotTableRef;

/* Clears the callback and bit 0x200000 of a slot, then its state bits. */
void x3_slotClearResetPath(s32 slotNumber) {
    SlotBinding *slotBinding;
    s32 bindingBits;

    slotBinding = ((SlotTableRef *)&gSlotBindingTable)->entries[slotNumber];
    bindingBits = slotBinding->bindingBits;
    slotBinding->runtime->callback = 0;
    slotBinding->bindingBits = bindingBits & 0xFFDFFFFF;
    x3_sbNativeActorClearResetFlags(slotBinding);
}

extern unsigned char x3_npcScriptedMoveUpdate[];
void x3_xenoActorActivateChannel(ChannelBinding *slotBinding);

/* Puts a slot under script control: override handler npcScriptedMoveUpdate and bit 0x400000 (instance counters cleared
 * on the first activation). */
void x3_slotBeginScriptControl(s32 slotNumber) {
    SlotInstance *slotInstance;
    ChannelBinding *slotBinding;
    s32 bindingBits;

    slotInstance =
        ((SlotInstance * (*)(s32 slotNumber, s32 valueSelector, s32 summedLength)) x3_slotSectionGet)(slotNumber, 0, 8);
    slotBinding = slotBindingAt(slotNumber);
    bindingBits = slotBinding->bindingBits;
    slotBinding->runtime->callback = x3_npcScriptedMoveUpdate;
    if (!(bindingBits & 0x400000)) {
        slotBinding->bindingBits = bindingBits | 0x400000;
        slotInstance->unk_04 = 0;
        slotInstance->unk_08 = 0;
    }
    x3_xenoActorActivateChannel(slotBindingAt(slotNumber));
}

void x3_xenoActorClearResetFlags(SlotBinding *slotBinding);

/* Gives a slot back to its behaviour: clears the override handler and bit 0x400000, then its channel reset flags. */
void x3_slotEndScriptControl(s32 slotNumber) {
    SlotBinding *slotBinding;
    s32 bindingBits;

    slotBinding = ((SlotTableRef *)&gSlotBindingTable)->entries[slotNumber];
    bindingBits = slotBinding->bindingBits;
    slotBinding->runtime->callback = 0;
    slotBinding->bindingBits = bindingBits & 0xFFBFFFFF;
    x3_xenoActorClearResetFlags(slotBinding);
}

typedef struct {
    SlotBindingChannel **table;
} SlotTableView;

// Slot binding record for index, through the table in gSlotBindingTable.
static inline SlotBindingChannel *bindingAt(s32 slotNumber) {
    return ((SlotTableView *)&gSlotBindingTable)->table[slotNumber];
}

// Re-claims the stream channel of slot slotNumber when its 0x20000000 flag is set; clears 0x10000 afterwards.
void x3_slotReclaimObstacle(s32 slotNumber) {
    SlotBindingChannel *slotBinding;
    s16 channelHandle;

    slotBinding = bindingAt(slotNumber);
    if (slotBinding->bindingBits & 0x20000000) {
        if (slotBinding->channelHandle != -1) {
            x3_obstacleRelease(slotBinding->channelHandle);
        }
        channelHandle = x3_obstacleClaim(bindingAt(slotNumber)->channelId, 0x3260);
        bindingAt(slotNumber)->channelHandle = channelHandle;
    }
    bindingAt(slotNumber)->bindingBits &= ~0x10000;
}

/* Marks a slot pending with bit 0x10000; when bit 0x20000000 is set, its channel handle is released first. */
void x3_slotMarkPending(s32 slotNumber) {
    SlotBinding **table;
    s32 channelHandle;

    table = gSlotBindingTable;
    if ((table[slotNumber]->bindingBits & 0x20000000) != 0) {
        channelHandle = table[slotNumber]->channelHandle;
        if (channelHandle != -1) {
            x3_obstacleRelease(channelHandle);
            table = gSlotBindingTable;
            table[slotNumber]->channelHandle = -1;
        }
    }
    table[slotNumber]->bindingBits |= 0x10000;
}

/* kept apart: the word at +0x20 is a SlotInstance pointer here but a void pointer or s32 in FieldAi, and +0x1E is
 * unk_1E[2]. */
/* While flags bit 2 (player under script control) is clear, sets it, releases the obstacle of the player and clears the
 * slot instance's unk_04 and unk_08. */
void x3_playerScriptControlBegin(void) {
    s32 channelHandle;
    SlotInstance *slotInstance;

    if ((x3_gFieldAiWork[0].flags & 2) == 0) {
        channelHandle = x3_gFieldAiWork[0].channelHandle;
        x3_gFieldAiWork[0].flags |= 2;
        slotInstance = ((FieldAiInstanceView *)&x3_gFieldAiWork)->slotInstance;
        if (channelHandle != -1) {
            x3_obstacleRelease(channelHandle);
        }
        slotInstance->unk_04 = 0;
        slotInstance->unk_08 = 0;
    }
}

/* kept apart: the word at +0x20 is a SlotInstance pointer here and +0x1E a signed halfword, not the FieldAi
 * subRecordIndex. */
/* Clears flags bit 2, resets the track of unk_1E and creates the player's obstacle again with the 0x3260 request. */
void x3_playerScriptControlEnd(void) {
    x3_gFieldAiWork[0].flags &= ~2;
    x3_pathAgentReset(((FieldAiInstanceView *)&x3_gFieldAiWork)->unk_1E);
    if (x3_gFieldAiWork[0].channelHandle != -1) {
        x3_obstacleRelease(x3_gFieldAiWork[0].channelHandle);
    }
    x3_gFieldAiWork[0].channelHandle = x3_obstacleClaim(x3_gFieldAiWork[0].playerActor, 0x3260);
}

/* Stores the player's actor, sets request bit 1 (claim the player's obstacle again) and returns the request bits. */
s32 x3_fieldAiSetPlayerActor(s32 channelId) {
    s32 requestBits;
    requestBits = x3_gFieldAiWork[0].frameRequests | 1;
    x3_gFieldAiWork[0].playerActor = channelId;
    x3_gFieldAiWork[0].frameRequests = requestBits;
    return requestBits;
}

static s32 gWarningOffFrames[2];

/* Sets the warning counter (gWarningOffFrames[0]): while it runs, no character notices the player. */
void x3_warningOffFramesSet(s32 pendingCount) {
    gWarningOffFrames[0] = pendingCount;
}

/* Returns the warning counter (gWarningOffFrames[0]). */
s32 x3_warningOffFramesGet(void) {
    return gWarningOffFrames[0];
}

/* Sums the first summedLength bytes of gSectionOffsetBytes (at most 10): the offset a record section starts from. */
/* kept: the loop_2 label and goto are the loop shape the match needs. */
s32 x3_accumulateTableBytes(s32 summedLength) {
    s32 runningSum;
    u32 summedIndex;
    int zero;
    u8 *summedByte;
    runningSum = 0;
    summedIndex = 0;
    zero = 0;
    if (summedLength != zero) {
    loop_2:
        summedByte = &x3_gSectionOffsetBytes[summedIndex];

        summedIndex += 1;
        runningSum += *summedByte;
        if (summedIndex < 0xAU) {
            if (summedIndex != summedLength) {
                goto loop_2;
            }
        }
    }
    return runningSum;
}

s32 x3_accumulateTableBytes(s32 count);

/* Opens a record section of a slot: the buffer is the slot table value plus accumulateTableBytes(summedLength), cursor
 * 0. */
void x3_slotRecordOpenSection(SlotBinding *slotBinding, s32 valueSelector, s32 summedLength) {
    extern s32 x3_accumulateTableBytes();
    s32 sectionAddress;
    sectionAddress = SLOT_TABLE_VALUE(slotBinding->runtime, valueSelector) + x3_accumulateTableBytes(summedLength);
    x3_gFieldAiWork[0].sectionBuffer = (u8 *)sectionAddress;
    x3_gFieldAiWork[0].cursor = 0;
}

void x3_slotRecordOpenSection(SlotBinding *owner, s32 index, s32 count);

/* The 0x10-byte header written at the start of each slot record. */
typedef struct SectionRecordHeader {
    u8 unk_00[4];
    s32 unk_04;
    u8 unk_08[4];
    s16 recordId;
    s16 unk_0E;
} SectionRecordHeader;

/* Starts a slot record: opens the section of the slot and writes a 0x10-byte record header with recordId. */
void x3_slotRecordOpen(s32 slotNumber, s32 valueSelector, s32 summedLength, s32 recordId) {
    s32 cursor;
    SectionRecordHeader *recordHeader;
    x3_slotRecordOpenSection(gSlotBindingTable[slotNumber], valueSelector, summedLength);
    recordHeader = (SectionRecordHeader *)x3_gFieldAiWork[0].sectionBuffer;
    recordHeader->unk_04 = 0;
    recordHeader->recordId = recordId;
    cursor = x3_gFieldAiWork[0].cursor + 0x10;
    recordHeader->unk_0E = 0;
    x3_gFieldAiWork[0].cursor = cursor;
}

void x3_slotRecordOpenSection(SlotBinding *slotBinding, s32 valueSelector, s32 summedLength);

/* Begins a slot record (same as slotRecordOpen): opens a section for the slot and writes the 0x10-byte record header
 * with recordId. */
void x3_slotRecordOpenAt(s32 slotNumber, s32 valueSelector, s32 summedLength, s32 recordId) {
    s32 cursor;
    SectionRecordHeader *recordHeader;
    x3_slotRecordOpenSection(gSlotBindingTable[slotNumber], valueSelector, summedLength);
    recordHeader = (SectionRecordHeader *)x3_gFieldAiWork[0].sectionBuffer;
    recordHeader->unk_04 = 0;
    recordHeader->recordId = recordId;
    cursor = x3_gFieldAiWork[0].cursor + 0x10;
    recordHeader->unk_0E = 0;
    x3_gFieldAiWork[0].cursor = cursor;
}

/* Appends a 0x10-byte record header at the section cursor and advances the cursor by 0x10. */
void x3_slotRecordAppendHeader(SectionRecordHeader *recordHeader) {
    *(SectionRecordHeader *)(x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor) = *recordHeader;
    x3_gFieldAiWork[0].cursor = x3_gFieldAiWork[0].cursor + 0x10;
}

/* Writes one byte at the section cursor, advances it by 1 and returns the address written. */
s8 *x3_slotRecordPutByte(s32 value) {
    s8 *writeAddress;
    s32 cursor;
    writeAddress = (s8 *)(x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor);
    *writeAddress = value;
    cursor = x3_gFieldAiWork[0].cursor + 1;
    x3_gFieldAiWork[0].cursor = cursor;
    return writeAddress;
}

/* Writes one halfword at the section cursor and advances it by 2. */
void x3_slotRecordPutHalfword(s32 value) {
    s32 cursor;
    s16 *writeAddress;
    cursor = x3_gFieldAiWork[0].cursor + 2;
    writeAddress = (s16 *)(x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor);
    x3_gFieldAiWork[0].cursor = cursor;
    *writeAddress = value;
}

/* Writes one word at the section cursor, advances it by 4 and returns the address written. */
s32 *x3_slotRecordPutWord(s32 value) {
    s32 *writeAddress;
    s32 cursor;
    writeAddress = (s32 *)(x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor);
    *writeAddress = value;
    cursor = x3_gFieldAiWork[0].cursor + 4;
    x3_gFieldAiWork[0].cursor = cursor;
    return writeAddress;
}

/* Writes one float at the section cursor and advances it by 4. */
void x3_slotRecordPutFloat(f32 value) {
    s32 cursor;
    f32 *writeAddress;
    cursor = x3_gFieldAiWork[0].cursor + 4;
    writeAddress = (f32 *)(x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor);
    x3_gFieldAiWork[0].cursor = cursor;
    *writeAddress = value;
}

/* Copies a 16-byte sub-block (when given) to the section cursor and advances the cursor by 16. */
void x3_slotRecordAppendSubBlock(void *subBlockData) {
    s32 cursor;
    u8 *dst;
    dst = x3_gFieldAiWork[0].sectionBuffer + x3_gFieldAiWork[0].cursor;
    if (subBlockData != 0) {
        __builtin_memcpy(dst, subBlockData, 16);
    }
    cursor = x3_gFieldAiWork[0].cursor + 16;
    x3_gFieldAiWork[0].cursor = cursor;
}

/* Empty hook that the slot record writers call after a record (does nothing). */
void x3_slotRecordFlushNoop(void) {}

/* Returns the slot instance: the table value of valueSelector plus accumulateTableBytes(summedLength). */
SlotInstance *x3_slotSectionGet(s32 slotNumber, s32 valueSelector, s32 summedLength) {
    extern s32 x3_accumulateTableBytes();
    return (SlotInstance *)(SLOT_TABLE_VALUE(gSlotBindingTable[slotNumber]->runtime, valueSelector) +
                            x3_accumulateTableBytes(summedLength));
}

/* kept apart: the word at 0x04 is actorId here, but the channel id or actor slot pointer in the other binding views */
typedef struct SlotBindingActorView {
    s32 bindingBits;
    s32 actorId;
    SlotRuntime *runtime;
    s16 channelHandle;
} SlotBindingActorView;

/* Returns the index of the first of the 128 slot bindings in use whose actorId is the given one, or -1. */
s32 x3_slotFindActorBinding(s32 actorId) {
    s32 i;
    SlotBindingActorView *slotBinding;

    for (i = 0; i < 128; i++) {
        slotBinding = ((SlotBindingActorView **)gSlotBindingTable)[i];
        if (slotBinding->bindingBits != 0) {
            if (slotBinding->actorId == actorId) {
                return i;
            }
        }
    }
    return -1;
}

/* Returns the slot binding pointer of slotNumber. */
SlotBinding *x3_slotBindingFetch(s32 slotNumber) {
    return gSlotBindingTable[slotNumber];
}

/* Returns the table value at the runtime valueSelector. */
s32 x3_slotSelectedTableValueGet(SlotBinding *slotBinding) {
    SlotRuntime *slotRuntime;
    slotRuntime = slotBinding->runtime;
    return SLOT_TABLE_VALUE(slotRuntime, slotRuntime->valueSelector);
}

/* Returns the unk_04 of the saved value savedValueIndex of a slot runtime. */
s32 x3_slotRecordValueGet(SlotBinding *slotBinding, s32 savedValueIndex) {
    return slotBinding->runtime->savedValues[savedValueIndex].unk_04;
}

/* Returns the record of the handler that runs now (gFieldAiCurrentRecord[0]). */
MoveRequest *x3_fieldAiCurrentRecordGet(void) {
    return gFieldAiCurrentRecord[0];
}

/* Returns the work block of the field AI (gFieldAiWorkBlock[0]). */
FieldAiWorkBlock *x3_fieldAiWorkBlockGet(void) {
    return gFieldAiWorkBlock[0];
}

extern s32 gFieldAiLastMover[];

/* Returns the current actor id (gFieldAiLastMover[0]). */
s32 x3_lastMoverGet(void) {
    return gFieldAiLastMover[0];
}

/* Sets the current actor id (gFieldAiLastMover[0]). */
void x3_lastMoverSet(s32 actorId) {
    gFieldAiLastMover[0] = actorId;
}

extern s32 gFieldAiPlayerActor[];

/* Returns the scene word (gFieldAiPlayerActor[0]). */
s32 x3_playerActorGet(void) {
    return gFieldAiPlayerActor[0];
}

extern s32 gFieldAiPlayerLookBlock[];

/* Returns the scene count (gFieldAiPlayerLookBlock[0]). */
s32 x3_playerLookBlockGet(void) {
    return gFieldAiPlayerLookBlock[0];
}

extern s32 gFieldAiPlayerMotionTable[];

/* Returns the scene flag word (gFieldAiPlayerMotionTable[0]). */
s32 x3_playerMotionTableGet(void) {
    return gFieldAiPlayerMotionTable[0];
}

extern s32 gFieldAiFlags[];

/* Returns bit 1 of the scene bits (gFieldAiFlags). */
s32 x3_fieldAiTalkRunning(void) {
    return gFieldAiFlags[0] & 1;
}

/* Returns bit 8 of the scene bits (gFieldAiFlags). */
s32 x3_fieldAiWarningOn(void) {
    return gFieldAiFlags[0] & 8;
}

/* Sets bit 2 of the frame requests of the field AI. */
void x3_npcRaiseWarning(void) {
    x3_gFieldAiWork[0].frameRequests = x3_gFieldAiWork[0].frameRequests | 2;
}

static unsigned char gSlotMemoryBlock[32918];

/* Returns the slot memory block (gSlotMemoryBlock). */
u8 *x3_auxBufferGet(void) {
    return gSlotMemoryBlock;
}

/* Empty hook. */
void x3_auxBufferNoop(void) {}

MoveRequest *x3_fieldAiCurrentRecordGet(void);
FieldAiWorkBlock *x3_fieldAiWorkBlockGet(void);

/* Movement request 1 (stand): binds the request record to the work block (unk_88); the first issue starts the path
 * agent with mode 0x1021 through pathAgentSetGoal. Same body as the Secondary and Tertiary binders. */
void x3_npcRequestStand(void) {
    extern s32 x3_pathAgentSetGoal(s16, ActorSlot *, s32, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    issuedBits = request->issuedBits;
    work->unk_88 = request;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, 0, 0x1021, 0.0f);
    }
}

/* Binds the actor request command to the runtime (unk_88); same body as npcRequestStand. */
void x3_npcRequestStandSecond(void) {
    extern s32 x3_pathAgentSetGoal(s16, ActorSlot *, s32, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    issuedBits = request->issuedBits;
    work->unk_88 = request;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, 0, 0x1021, 0.0f);
    }
}

/* Binds the actor request command to the runtime (unk_88); same body as npcRequestStand. */
void x3_npcRequestStandThird(void) {
    extern s32 x3_pathAgentSetGoal(s16, ActorSlot *, s32, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    issuedBits = request->issuedBits;
    work->unk_88 = request;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, 0, 0x1021, 0.0f);
    }
}

void x3_slotBindNoop(s16 slotId);
void x3_pathAgentSetScale(s16, f32);

/* Movement request 4 (go to the point): once per issue (record bit 1), starts the path agent with mode 0x10105011 at
 * the vec10 point and scale 0.2, then calls slotBindNoop. */
void x3_npcRequestGoToPoint(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, Vector4 *, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = work->requestRecord;
    issuedBits = request->issuedBits;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, &request->vec10.vector, 0x10105011, request->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

/* Movement request 5 (follow a slot): when record bit 1 is clear, starts the path agent of the slot number with mode
 * 0x10105041 and scale 0.2 and sets bit 1. */
void x3_npcRequestFollowSlot(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, s32 *, s32, f32);
    FieldAiWorkBlock *work;
    SlotBinding *slotBinding;
    s32 channelHandle;

    work = ((FieldAiWorkBlock * (*)(void)) x3_fieldAiWorkBlockGet)();
    if (!(work->requestRecord->issuedBits & 1)) {
        slotBinding = x3_slotBindingFetch(work->requestRecord->slotNumber);
        channelHandle = slotBinding->channelHandle;
        work->requestRecord->issuedBits |= 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, &channelHandle, 0x10105041,
                         work->requestRecord->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

/* Movement request 6 (follow the player): as request 4, with mode 0x10105021 and the player's actor (unk_9C) as target.
 */
void x3_npcRequestFollowPlayer(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, s32, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = work->requestRecord;
    issuedBits = request->issuedBits;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, work->unk_9C, 0x10105021, request->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

extern void x3_xglMatrixStackUnit(void);
extern void x3_xglMatrixStackRotY(f32 angle);
extern void x3_xglMatrixStackMulVector(Vector4 *destination, Vector4 *source);

/* The movement request record of the work block, read through its MoveRequest view. */
#define ACTOR_MOVE_REQUEST(runtime) ((MoveRequest *)(runtime)->requestRecord)

/* Movement request 8 (circle round a slot): the first call starts the path agent and sets the start vector; later calls
 * step rotationAngle by rotationStep. */
void x3_npcRequestCircleSlot(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, void *, s32, f32);
    extern void x3_pathAgentQueueOffset(s16, Vector4 *);
    extern void x3_pathAgentStoreOffset(s16, Vector4 *);
    extern void x3_pathAgentSetOffsetTurns(s16, s32);
    extern void x3_xglMatrixStackUnit(void);
    extern void x3_xglMatrixStackRotY(f32);
    extern void x3_xglMatrixStackMulVector(Vector4 *, Vector4 *);
    FieldAiWorkBlock *work;
    SlotBindingChannel *binding;
    s32 handle;
    s16 angle;
    DoublewordVector4 vectorA;
    DoublewordVector4 vectorB;

    work = x3_fieldAiWorkBlockGet();
    if ((work->requestRecord->issuedBits & 1) == 0) {
        binding = (SlotBindingChannel *)x3_slotBindingFetch(
            ACTOR_MOVE_REQUEST(work)->slotNumber); /* kept: the SlotBindingChannel view of the binding */
        handle = binding->channelHandle;
        work->requestRecord->issuedBits |= 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, &handle, 0x10105041, work->requestRecord->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
        vectorB.vector.x = 0.0f;
        vectorB.vector.y = 0.0f;
        vectorB.vector.z = ACTOR_MOVE_REQUEST(work)->unk_2C;
        vectorB.vector.w = 1.0f;
        vectorA = vectorB;
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY((f32)ACTOR_MOVE_REQUEST(work)->rotationAngle * 0.1f * 3.1415927f / 180.0f);
        x3_xglMatrixStackMulVector(&vectorA.vector, &vectorA.vector);
        x3_pathAgentQueueOffset(work->actorRef->slotId, &vectorA.vector);
        if (ACTOR_MOVE_REQUEST(work)->setFlag800 != 0) {
            x3_pathAgentSetOffsetTurns(work->actorRef->slotId, 1);
        } else {
            x3_pathAgentSetOffsetTurns(work->actorRef->slotId, 0);
        }
    } else if (ACTOR_MOVE_REQUEST(work)->rotationStep != 0) {
        vectorA.vector.x = 0.0f;
        vectorA.vector.y = 0.0f;
        vectorA.vector.z = ACTOR_MOVE_REQUEST(work)->unk_2C;
        vectorA.vector.w = 1.0f;
        vectorB = vectorA;
        ACTOR_MOVE_REQUEST(work)->rotationAngle =
            (u16)ACTOR_MOVE_REQUEST(work)->rotationAngle + (u16)ACTOR_MOVE_REQUEST(work)->rotationStep;
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY((f32)ACTOR_MOVE_REQUEST(work)->rotationAngle * 0.1f * 3.1415927f / 180.0f);
        x3_xglMatrixStackMulVector(&vectorB.vector, &vectorB.vector);
        x3_pathAgentStoreOffset(work->actorRef->slotId, &vectorB.vector);
        angle = ACTOR_MOVE_REQUEST(work)->rotationAngle;
        if (angle >= 3600) {
            ACTOR_MOVE_REQUEST(work)->rotationAngle = (s16)(ACTOR_MOVE_REQUEST(work)->rotationAngle - 3600);
        } else if (angle < -3599) {
            ACTOR_MOVE_REQUEST(work)->rotationAngle = (u16)ACTOR_MOVE_REQUEST(work)->rotationAngle + 3600;
        }
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

typedef union VectorWords {
    Vector4 vec;
    u64 words[2];
} VectorWords;

/* Movement request 9 (circle round the player): rotates the start vector by the record angle; the first call starts the
 * path agent, later calls step the angle by the rotation step and wrap it at 0xE10 (3600 tenths of a degree). */
void x3_npcRequestCirclePlayer(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, s32, s32, f32);
    extern void x3_pathAgentSetOffsetTurns(s16, s32);
    extern void x3_pathAgentQueueOffset(s16, Vector4 *);
    extern void x3_pathAgentStoreOffset(s16, Vector4 *);
    extern void x3_xglMatrixStackUnit(void);
    extern void x3_xglMatrixStackRotY(f32);
    VectorWords start;
    VectorWords vector;
    u16 issuedBits;
    FieldAiWorkBlock *work;

    work = ((FieldAiWorkBlock * (*)(void)) x3_fieldAiWorkBlockGet)();
    issuedBits = work->requestRecord->issuedBits;
    if (!(issuedBits & 1 & 0xFFFF)) {
        work->requestRecord->issuedBits = issuedBits | 1;
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, work->unk_9C, 0x10105021,
                         work->requestRecord->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
        vector.vec.x = 0.0f;
        vector.vec.y = 0.0f;
        vector.vec.z = work->requestRecord->unk_2C;
        vector.vec.w = 1.0f;
        start = vector;
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY((work->requestRecord->rotationAngle * 0.1f * 3.1415927f) / 180.0f);
        x3_xglMatrixStackMulVector((Vector4 *)&start.vec, (Vector4 *)&start.vec);
        x3_pathAgentQueueOffset(work->actorRef->slotId, &start.vec);
        if (work->requestRecord->setFlag800 != 0) {
            x3_pathAgentSetOffsetTurns(work->actorRef->slotId, 1);
        } else {
            x3_pathAgentSetOffsetTurns(work->actorRef->slotId, 0);
        }
    } else if (work->requestRecord->rotationStep != 0) {
        start.vec.x = 0.0f;
        start.vec.y = 0.0f;
        start.vec.z = work->requestRecord->unk_2C;
        start.vec.w = 1.0f;
        vector = start;
        work->requestRecord->rotationAngle += work->requestRecord->rotationStep;
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY((work->requestRecord->rotationAngle * 0.1f * 3.1415927f) / 180.0f);
        x3_xglMatrixStackMulVector((Vector4 *)&vector.vec, (Vector4 *)&vector.vec);
        x3_pathAgentStoreOffset(work->actorRef->slotId, &vector.vec);
        if (work->requestRecord->rotationAngle >= 0xE10) {
            work->requestRecord->rotationAngle -= 0xE10;
        } else if (work->requestRecord->rotationAngle < -0xE0F) {
            work->requestRecord->rotationAngle += 0xE10;
        }
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

/* Movement request 7: as request 6, with the target word at +0x24 of the record (vec10 + 0x14). */
void x3_npcRequestFollowTarget(void) {
    extern void x3_pathAgentSetGoal(s16, ActorSlot *, Vector4 *, s32, f32);
    u16 issuedBits;
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = work->requestRecord;
    issuedBits = request->issuedBits;
    if (!(issuedBits & 1 & 0xFFFF)) {
        request->issuedBits = issuedBits | 1;
        /* kept: the raw +0x14 offset from vec10 is the command word at +0x24, not a vector field */
        x3_pathAgentSetGoal(work->actorRef->slotId, work->actorSlot, (Vector4 *)((u8 *)&request->vec10 + 0x14), 0x10105021,
                         request->unk_20);
        x3_pathAgentSetScale(work->actorRef->slotId, 0.2f);
    }
    x3_slotBindNoop(work->actorRef->slotId);
}

typedef struct BindRequest {
    u8 unk_00[0xC];
    u16 bindState;
    u16 pendingBits;
} BindRequest;

/* Selects the movement request handler (section 0 record 1-9) for the bind state of the slot and records it in the slot
 * runtime. */
void x3_slotSelectMovementRequest(SlotBinding *slotBinding) {
    SlotRuntime *slotRuntime;
    BindRequest *request;

    slotRuntime = slotBinding->runtime;
    request = (BindRequest *)SLOT_TABLE_VALUE(slotRuntime, slotRuntime->valueSelector);
    request->pendingBits = 0;
    switch (request->bindState) {
    case 1:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestStand;
        return;
    case 2:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestStandSecond;
        return;
    case 3:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestStandThird;
        return;
    case 4:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestGoToPoint;
        return;
    case 5:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestFollowSlot;
        return;
    case 6:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestFollowPlayer;
        return;
    case 8:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestCircleSlot;
        return;
    case 9:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestCirclePlayer;
        return;
    case 7:
        slotRuntime->boundRequest = request;
        slotRuntime->unk_10 = (s32)x3_npcRequestFollowTarget;
        break;
    }
}

/* Moves a value down toward 0.4 (pending decrease) or up toward 0.9 by 0.02 steps, then clears the pending flag. */
void x3_speedFactorStepDownUp(f32 *value, s32 *pendingDecrease) {
    if (*pendingDecrease != 0) {
        *value = *value - 0.02f;
        if (*value < 0.4f) {
            *value = 0.4f;
        }
    } else {
        *value = *value + 0.02f;
        if (0.9f < *value) {
            *value = 0.9f;
        }
    }
    *pendingDecrease = 0;
}

/* Moves a value up by 0.02, clamped to 1.0, and clears the pending flag. */
void x3_speedFactorStepUp(f32 *value, s32 *pendingFlag) {
    *value = *value + 0.02f;
    if (1.0f < *value) {
        *value = 1.0f;
    }
    *pendingFlag = 0;
}

extern f32 x3_UnduCheck(Vector4 *position, const Vector4 *delta, MapCollisionObject *object);

/* Steering record 22 (stand): resets the active motion link to the movement request (zero step, speed factor recovering
 * toward 1.0) and copies the slot scale into the request record when the slot has one. */
void x3_npcSteerStand(void) {
    FieldAiWorkBlock *work;
    MoveRequest *request;
    f32 scale;
    f32 zero;
    ActorSlot *slot;
    /* kept apart: the actorSlot word is read through the union (alias set 0); a direct pointer read was NOTSTRICT. */
    typedef union {
        s32 bits;
        ActorSlot *slot;
    } ActorSlotWordUnion;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    zero = 0.0f;
    work->activeMotionLink = (ActorLink *)request;
    *(f32 *)&request->vec10 = zero;
    request->vec10.vector.y = zero;
    request->vec10.vector.z = zero;
    slot = ((ActorSlotWordUnion *)&work->actorSlot)->slot;
    scale = x3_UnduCheck(&((ActorSlot *)slot)->position, 0, (MapCollisionObject *)((ActorSlot *)slot)->probe);
    if (scale != -1000.0f) {
        ((MoveRequest *)work->requestRecord)->unk_30 = scale;
    }
    x3_speedFactorStepUp(&((MoveRequest *)work->activeMotionLink)->vec10.vector.w, &work->binding_AC->unk_5C);
}

typedef MoveRequest ActorLinkView;

/* kept apart: the head (+0x00..+0x2F) is a named vector and float layout that differs from FieldAiWorkBlock. */
typedef struct ActorProbeMotionRuntime {
    f32 unk_00;
    s32 unk_04;
    f32 unk_08;
    u8 unk_0C[4];
    DoublewordAlignedVector4 unk_10;
    u8 unk_20[0xC];
    f32 unk_2C;
    DoublewordVector4 vec30;
    u8 unk_40[0x10];
    f32 unk_50;
    f32 unk_54;
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLinkView *activeMotionLink;
    u8 unk_94[8];
    ActorSlot *targetSlot;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} ActorProbeMotionRuntime;

extern f32 x3_MMathCalcLength(f32 *vector);
float x3_xglSin(float angle);
float x3_xglCos(float angle);
void x3_slideSweepSlotPush(f32 *position, ActorProbeMotionRuntime *state, f32 *vector);
void x3_behaviourClampToArea(ActorProbeMotionRuntime *state);

/* Steering record 23: moves by the step of the record (sin/cos of the slot motion value, or toward the slot position),
 * slides along other characters and keeps on the ground; stores the step scale and speed and steps the speed factor. */
void x3_npcSteerStep(void) {
    ActorProbeMotionRuntime *state;
    MoveRequest *request;
    ActorSlot *slot;
    f32 zero;
    f32 probeScale;
    f32 length;

    state = ((ActorProbeMotionRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    state->activeMotionLink = ((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    zero = 0.0f;
    state->vec30.vector.x = state->vec30.vector.z = state->vec30.vector.w = zero;
    state->vec30.vector.y = zero;
    probeScale = zero;
    x3_floorKindMoveStream(&state->vec30.vector, &state->vec30.vector, (struct FloorKindView *)state->actorSlot->probe);
    state->vec30.vector.x += state->activeMotionLink->vec10.vector.x;
    state->vec30.vector.z += state->activeMotionLink->vec10.vector.z;
    x3_slideSweepSlotPush(&state->vec30.vector.x, state, &state->vec30.vector.x);
    x3_behaviourClampToArea(state);
    if (state->unk_00 == probeScale && state->unk_08 == probeScale) {
        probeScale = x3_UnduCheck(&state->actorSlot->position, 0, (MapCollisionObject *)state->actorSlot->probe);
        state->unk_08 = zero;
        state->unk_00 = zero;
        state->vec30.vector.x = x3_xglSin(state->actorSlot->motionValue);
        state->vec30.vector.z = x3_xglCos(state->actorSlot->motionValue);
    } else {
        slot = state->actorSlot;
        state->unk_10 = slot->position;
        probeScale = x3_UnduCheck(&slot->position, (const Vector4 *)state, (MapCollisionObject *)slot->probe);
        Vu0SubVectorXYZ12(state, &state->unk_10, &state->actorSlot->position);
    }
    if (probeScale != -1000.0f) {
        state->requestRecord->unk_30 = probeScale;
    }
    state->unk_04 = 0;
    length = x3_MMathCalcLength((f32 *)state);
    request = state->activeMotionLink;
    request->vec10.vector.x = request->vec10.vector.y = request->vec10.vector.z = 0.0f;
    request->speed = length;
    x3_speedFactorStepDownUp(&state->activeMotionLink->vec10.vector.w, &state->binding_AC->unk_5C);
}

typedef struct ActorMotionRequest {
    u8 unk_00[0xE];
    u16 issuedBits;
    f32 offset[4];
    f32 unk_20;
    u8 unk_24[0xC];
    f32 unk_30;
    u8 unk_34[8];
    f32 length;
} ActorMotionRequest;

typedef union ActorMotionVector {
    struct {
        f32 x;
        f32 y;
        f32 z;
        f32 w;
    } vector;
    long long words[2];
} ActorMotionVector;

/* kept apart: the head (+0x00..+0x2F) is a named float layout that differs from FieldAiWorkBlock. */
typedef struct ActorProbeFlagRuntime {
    f32 unk_00;
    s32 unk_04;
    f32 unk_08;
    f32 unk_0C;
    f32 unk_10[4];
    u8 unk_20[0xC];
    f32 unk_2C;
    f32 unk_30;
    s32 unk_34;
    f32 unk_38;
    f32 unk_3C;
    u8 unk_40[0x10];
    f32 unk_50;
    f32 unk_54;
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlot *actorSlot;
    ActorBinding *binding_A4;
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} ActorProbeFlagRuntime;

extern void x3_xglVectorScaleXYZ(f32 *vector, f32 scale);
void x3_pathAgentRequestReplan(s32 slotId, ActorBinding *binding);

/* Steering record 24: walks along the path of section 0 at the speed of the record (path variant for motion flags
 * 0x4A0000000000, plain variant otherwise), stores the step scale and steps the speed factor. */
void x3_npcSteerAlongPath(void) {
    ActorProbeFlagRuntime *state;
    ActorSlot *slot;
    ActorBinding *binding;
    f32 zero;
    f32 probeScale;
    f32 length;
    ActorMotionRequest *request;

    state = ((ActorProbeFlagRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    state->activeMotionLink = (ActorLink *)((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    binding = state->binding_A4;
    if (*(s32 *)&binding->unk_00[0x14] & 0x800) {
        x3_pathAgentRequestReplan(state->actorRef->slotId, binding);
        binding = state->binding_A4;
    }
    ((ActorMotionVector *)&state->unk_30)->vector.y = 0;
    if (*(long long *)&binding->unk_00[0x10] & 0x4A0000000000LL) {
        ((ActorMotionVector *)&state->unk_30)->vector.x = 0;
        ((ActorMotionVector *)&state->unk_30)->vector.z = 0;
        ((ActorMotionVector *)&state->unk_30)->vector.w = 0;
        x3_floorKindMoveStream((Vector4 *)&state->unk_30, (Vector4 *)&state->unk_30,
                            (struct FloorKindView *)state->actorSlot->probe);
        ((ActorMotionVector *)&state->unk_30)->vector.x += ((ActorMotionRequest *)state->activeMotionLink)->offset[0];
        ((ActorMotionVector *)&state->unk_30)->vector.z += ((ActorMotionRequest *)state->activeMotionLink)->offset[2];
        x3_slideSweepSlotPush(&state->unk_30, (ActorProbeMotionRuntime *)state, &state->unk_30);
        x3_behaviourClampToArea((ActorProbeMotionRuntime *)state);
        if (state->unk_00 == 0.0f && state->unk_08 == 0.0f) {
            probeScale =
                x3_UnduCheck(&((ActorSlot *)state->actorSlot)->position, 0, (MapCollisionObject *)state->actorSlot->probe);
            state->unk_08 = 0;
            state->unk_00 = 0;
            ((ActorMotionVector *)&state->unk_30)->vector.x = x3_xglSin(((ActorSlot *)state->actorSlot)->motionValue);
            ((ActorMotionVector *)&state->unk_30)->vector.z = x3_xglCos(((ActorSlot *)state->actorSlot)->motionValue);
        } else {
            *(long long *)&state->unk_10[0] = *(long long *)&((ActorSlot *)state->actorSlot)->position;
            *(long long *)&state->unk_10[2] = *(long long *)&state->actorSlot->unk_00[0x28];
            probeScale = x3_UnduCheck(&((ActorSlot *)state->actorSlot)->position, (const Vector4 *)state,
                                   (MapCollisionObject *)state->actorSlot->probe);
            __asm__ __volatile__("lqc2 vf1, 0(%0)\n\t"
                                 "lqc2 vf2, 0(%1)\n\t"
                                 "vsub.xyz vf1, vf1, vf2\n\t"
                                 "sqc2 vf1, 0(%2)"
                                 :
                                 : "r"(state->unk_10), "r"(&((ActorSlot *)state->actorSlot)->position), "r"(state)
                                 : "memory");
        }
        if (probeScale != -1000.0f) {
            state->requestRecord->unk_30 = probeScale;
        }
        if (*(s32 *)&state->binding_A4->unk_00[0x14] & 0x200) {
            ((ActorMotionRequest *)state->activeMotionLink)->issuedBits = 1;
        }
    } else {
        probeScale = ((ActorMotionRequest *)state->activeMotionLink)->unk_30;
        x3_xglVectorScaleXYZ(&state->unk_30, probeScale);
        ((ActorMotionVector *)&state->unk_30)->vector.w = probeScale;
        x3_floorKindMoveStream((Vector4 *)&state->unk_30, (Vector4 *)&state->unk_30,
                            (struct FloorKindView *)state->actorSlot->probe);
        if (x3_fieldAiWarningOn()) {
            *(long long *)&state->unk_10[0] = ((ActorMotionVector *)&state->unk_30)->words[0];
            *(long long *)&state->unk_10[2] = ((ActorMotionVector *)&state->unk_30)->words[1];
        }
        ((ActorMotionVector *)&state->unk_30)->vector.x += ((ActorMotionRequest *)state->activeMotionLink)->offset[0];
        ((ActorMotionVector *)&state->unk_30)->vector.z += ((ActorMotionRequest *)state->activeMotionLink)->offset[2];
        x3_slideSweepSlotPush(&state->unk_30, (ActorProbeMotionRuntime *)state, &state->unk_30);
        x3_behaviourClampToArea((ActorProbeMotionRuntime *)state);
        if (x3_fieldAiWarningOn()) {
            ((ActorMotionVector *)&state->unk_30)->words[0] = *(long long *)&state->unk_10[0];
            ((ActorMotionVector *)&state->unk_30)->words[1] = *(long long *)&state->unk_10[2];
        }
        slot = state->actorSlot;
        *(long long *)&state->unk_10[0] = *(long long *)&((ActorSlot *)slot)->position;
        *(long long *)&state->unk_10[2] = *(long long *)&slot->unk_00[0x28];
        probeScale =
            x3_UnduCheck(&((ActorSlot *)slot)->position, (const Vector4 *)state, (MapCollisionObject *)slot->probe);
        __asm__ __volatile__("lqc2 vf1, 0(%0)\n\t"
                             "lqc2 vf2, 0(%1)\n\t"
                             "vsub.xyz vf1, vf1, vf2\n\t"
                             "sqc2 vf1, 0(%2)"
                             :
                             : "r"(state->unk_10), "r"(&((ActorSlot *)state->actorSlot)->position), "r"(state)
                             : "memory");
        if (probeScale != -1000.0f) {
            state->requestRecord->unk_30 = probeScale;
        }
    }
    state->unk_04 = 0;
    length = x3_MMathCalcLength((f32 *)state);
    request = (ActorMotionRequest *)state->activeMotionLink;
    zero = 0.0f;
    ((ActorMotionVector *)request->offset)->vector.z = zero;
    ((ActorMotionVector *)request->offset)->vector.y = zero;
    ((ActorMotionVector *)request->offset)->vector.x = zero;
    request->length = length;
    x3_speedFactorStepDownUp(&((ActorMotionRequest *)state->activeMotionLink)->offset[3], &state->binding_AC->unk_5C);
}

typedef struct ActorMotionRangeRequest {
    u8 unk_00[0xE];
    u16 issuedBits;
    f32 offset[4];
    f32 unk_20;
    u8 unk_24[0xC];
    f32 unk_30;
    f32 unk_34;
    f32 unk_38;
    f32 length;
} ActorMotionRangeRequest;

extern f32 x3_pathAgentGoalDistance(s32 slotId);

// Wrapper over Vu0SubVectorXYZ12 (destination = minuend - subtrahend).
static inline void vu0SubVectorXYZ12Inline(void *destination, const void *minuend, const void *subtrahend) {
    Vu0SubVectorXYZ12(destination, minuend, subtrahend);
}

/* Steering record 25: as record 24, slowing down between a near and a far distance from the target (ramp over
 * pathAgentGoalDistance), then sweeps and steps the speed factor. */
void x3_npcSteerAlongPathSlowing(void) {
    ActorProbeFlagRuntime *probeState;
    ActorMotionVector *motionVector;
    MoveRequest *linkCommand;
    f32 scale;
    f32 gain;
    f32 span;
    f32 probeScale;
    f32 length;
    f32 zeroValue;

    probeState = ((ActorProbeFlagRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    probeState->activeMotionLink = (ActorLink *)((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    scale = 0.0f;
    if (*(s32 *)&probeState->binding_A4->unk_00[0x14] & 0x800) {
        x3_pathAgentRequestReplan(probeState->actorRef->slotId, probeState->binding_A4);
    }
    ((ActorMotionVector *)&probeState->unk_30)->vector.y = scale;
    if (*(long long *)&probeState->binding_A4->unk_00[0x10] & 0xA0000000000LL) {
        probeState->unk_30 = scale;
        probeState->unk_38 = scale;
        probeState->unk_3C = scale;
        motionVector = (ActorMotionVector *)&probeState->unk_30;
        x3_floorKindMoveStream((Vector4 *)motionVector, (Vector4 *)motionVector,
                            (struct FloorKindView *)probeState->actorSlot->probe);
        motionVector->vector.x += ((ActorMotionRangeRequest *)probeState->activeMotionLink)->offset[0];
        probeState->unk_38 += ((ActorMotionRangeRequest *)probeState->activeMotionLink)->offset[2];
        x3_slideSweepSlotPush((f32 *)motionVector, (ActorProbeMotionRuntime *)probeState, (f32 *)motionVector);
        x3_behaviourClampToArea((ActorProbeMotionRuntime *)probeState);
        *(DoublewordAlignedVector4 *)probeState->unk_10 = probeState->actorSlot->position;
        probeScale = x3_UnduCheck(&probeState->actorSlot->position, (const Vector4 *)probeState,
                               (MapCollisionObject *)probeState->actorSlot->probe);
        vu0SubVectorXYZ12Inline(probeState, probeState->unk_10, &probeState->actorSlot->position);
        if (probeScale != -1000.0f) {
            probeState->requestRecord->unk_30 = probeScale;
        }
        probeState->unk_04 = 0;
    } else {
        if (((ActorMotionRangeRequest *)probeState->activeMotionLink)->issuedBits == 0) {
            scale = x3_pathAgentGoalDistance(probeState->actorRef->slotId);
            if (scale < ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_34) {
                ((ActorMotionRangeRequest *)probeState->activeMotionLink)->issuedBits = 1;
                scale = 0.0f;
            } else if (scale < ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_38) {
                gain = ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_34 * 0.9f;
                probeState->unk_54 = gain;
                span = ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_38 - gain;
                if (span == 0.0f) {
                    scale = 0.0f;
                } else {
                    scale = ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_30 * ((scale - gain) / span);
                }
            } else {
                scale = ((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_30;
            }
        } else if (((ActorMotionRangeRequest *)probeState->activeMotionLink)->issuedBits == 1) {
            scale = x3_pathAgentGoalDistance(probeState->actorRef->slotId);
            if (((ActorMotionRangeRequest *)probeState->activeMotionLink)->unk_38 < scale) {
                ((ActorMotionRangeRequest *)probeState->activeMotionLink)->issuedBits = 0;
            }
            scale = 0.0f;
        }
        ((void (*)(Vector4 *destination, const Vector4 *source, f32 scale))x3_xglVectorScaleXYZ)(
            (Vector4 *)&probeState->unk_30, (Vector4 *)probeState->binding_A4, scale);
        probeState->unk_3C = scale;
        motionVector = (ActorMotionVector *)&probeState->unk_30;
        x3_floorKindMoveStream((Vector4 *)motionVector, (Vector4 *)motionVector,
                            (struct FloorKindView *)probeState->actorSlot->probe);
        motionVector->vector.x += ((ActorMotionRangeRequest *)probeState->activeMotionLink)->offset[0];
        probeState->unk_38 += ((ActorMotionRangeRequest *)probeState->activeMotionLink)->offset[2];
        x3_slideSweepSlotPush((f32 *)motionVector, (ActorProbeMotionRuntime *)probeState, (f32 *)motionVector);
        x3_behaviourClampToArea((ActorProbeMotionRuntime *)probeState);
        *(DoublewordAlignedVector4 *)probeState->unk_10 = probeState->actorSlot->position;
        probeScale = x3_UnduCheck(&probeState->actorSlot->position, (const Vector4 *)probeState,
                               (MapCollisionObject *)probeState->actorSlot->probe);
        vu0SubVectorXYZ12Inline(probeState, probeState->unk_10, &probeState->actorSlot->position);
        if (probeScale != -1000.0f) {
            probeState->requestRecord->unk_30 = probeScale;
        }
        probeState->unk_04 = 0;
    }
    length = x3_MMathCalcLength((f32 *)probeState);
    linkCommand = (MoveRequest *)probeState->activeMotionLink;
    zeroValue = 0.0f;
    linkCommand->vec10.vector.x = linkCommand->vec10.vector.y = linkCommand->vec10.vector.z = zeroValue;
    linkCommand->speed = length;
    x3_speedFactorStepDownUp(&((MoveRequest *)probeState->activeMotionLink)->vec10.vector.w,
                          &probeState->binding_AC->unk_5C);
}

s32 x3_isOutsideRadiusXZ(f32 *target, f32 *origin, f32 radius);

/* Steering record 26: walks straight to the request point: normalizes the vector, scales and sweeps the step, checks
 * the stop radius of the own body and of the target, and updates the speed and the step counter (probeMotion). */
void x3_npcSteerStraightToPoint(void) {
    ActorProbeMotionRuntime *probeMotion;
    MoveRequest *request;
    ActorSlot *slot;
    ActorSlot *probeSlot;
    MoveRequest *link;
    /* kept apart: the union store (alias set 0) keeps sched1 before the actorSlot load. */
    typedef union {
        s32 bits;
        ActorLinkView *link;
    } ActorLinkWordUnion;
    f32 probeScale;
    f32 length;
    f32 zeroValue;
    Vector4 *previousPosition;

    probeMotion = ((ActorProbeMotionRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    request = x3_fieldAiCurrentRecordGet();
    probeMotion->unk_50 = request->unk_30;
    ((ActorLinkWordUnion *)&probeMotion->activeMotionLink)->link = request;
    probeMotion->unk_54 = probeMotion->actorSlot->radius * 0.5f;
    __asm__ __volatile__("lqc2 vf1, 0(%0)\n"
                         "lqc2 vf2, 0(%1)\n"
                         "vsub.xyzw vf11, vf1, vf2\n"
                         "vmul.xyz vf12, vf11, vf11\n"
                         "vaddz.x vf12, vf12, vf12z\n"
                         "vrsqrt Q, vf0w, vf12x\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf13, vf11, Q\n"
                         "vaddw.x vf14, vf0, vf0w\n"
                         "vaddx.w vf13, vf14, vf12x\n"
                         "sqc2 vf13, 0(%2)\n"
                         :
                         : "r"(&request->unk_20), "r"(&probeMotion->actorSlot->position), "r"(&probeMotion->unk_20)
                         : "memory");
    probeMotion->vec30.vector.y = 0.0f;
    ((void (*)(Vector4 *destination, const Vector4 *source, f32 scale))x3_xglVectorScaleXYZ)(
        (Vector4 *)&probeMotion->vec30.vector, (const Vector4 *)&probeMotion->unk_20, probeMotion->unk_50);
    probeMotion->vec30.vector.w = probeMotion->unk_50;
    x3_floorKindMoveStream(&probeMotion->vec30.vector, &probeMotion->vec30.vector,
                        (struct FloorKindView *)probeMotion->actorSlot->probe);
    probeMotion->vec30.vector.x += probeMotion->activeMotionLink->vec10.vector.x;
    probeMotion->vec30.vector.z += probeMotion->activeMotionLink->vec10.vector.z;
    x3_slideSweepSlotPush(&probeMotion->vec30.vector.x, probeMotion, &probeMotion->vec30.vector.x);
    x3_behaviourClampToArea(probeMotion);
    slot = probeMotion->actorSlot;
    probeMotion->unk_10 = slot->position;
    probeScale = x3_UnduCheck(&slot->position, (const Vector4 *)probeMotion, (MapCollisionObject *)slot->probe);
    previousPosition = &probeMotion->unk_10;
    probeSlot = probeMotion->actorSlot;
    Vu0SubVectorXYZ12(probeMotion, previousPosition, &probeSlot->position);
    if (probeScale != -1000.0f) {
        probeMotion->requestRecord->unk_30 = probeScale;
    }
    if (!(probeMotion->unk_54 * probeMotion->unk_54 < probeMotion->unk_2C) || probeSlot->probeCount != 0) {
        probeMotion->activeMotionLink->issuedBits = 1;
    } else if (probeMotion->binding_AC->unk_5C == 1000) {
        if (!x3_isOutsideRadiusXZ(&probeMotion->targetSlot->position.x, &probeMotion->activeMotionLink->unk_20,
                               probeMotion->targetSlot->radius)) {
            probeMotion->activeMotionLink->issuedBits = 1;
        }
    } else if (probeMotion->binding_AC->unk_5C != 0) {
        if (!x3_isOutsideRadiusXZ(&x3_slotBindingFetch(probeMotion->binding_AC->unk_5C - 1)->actorSlot->position.x,
                               &probeMotion->activeMotionLink->unk_20, probeMotion->targetSlot->radius)) {
            probeMotion->activeMotionLink->issuedBits = 1;
        }
    }
    probeMotion->unk_04 = 0;
    length = x3_MMathCalcLength((f32 *)probeMotion);
    link = probeMotion->activeMotionLink;
    zeroValue = 0.0f;
    link->vec10.vector.x = link->vec10.vector.y = link->vec10.vector.z = zeroValue;
    link->speed = length;
    x3_speedFactorStepDownUp(&probeMotion->activeMotionLink->vec10.vector.w, &probeMotion->binding_AC->unk_5C);
}

typedef MoveRequest ActorLinkAlt;

/* kept apart: the head (+0x00..+0x2F) is a named vector layout that differs from FieldAiWorkBlock. */
typedef struct ActorTargetSteerRuntime {
    f32 unk_00;
    s32 unk_04;
    f32 unk_08;
    u8 unk_0C[4];
    DoublewordAlignedVector4 unk_10;
    DoublewordVector4 direction;
    DoublewordVector4 vec30;
    u8 unk_40[0x10];
    f32 unk_50;
    u8 unk_54[4];
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLinkAlt *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} ActorTargetSteerRuntime;

/* Steering record 27: steers to the target of the record: the VU0 block normalizes (position - target) into the
 * direction, the step scale is stored, and the record is marked done when the actor is close to the target. */
void x3_npcSteerToTarget(void) {
    ActorTargetSteerRuntime *state;
    MoveRequest *request;
    f32 length;
    DoublewordVector4 *linkVector;
    f32 probeScale;

    state = ((ActorTargetSteerRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    state->activeMotionLink = ((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    state->unk_50 = state->activeMotionLink->unk_30;
    request = state->activeMotionLink;
    linkVector = (DoublewordVector4 *)&request->unk_20;
    __asm__ __volatile__("lqc2 vf1, 0(%0)\n\t"
                         "lqc2 vf2, 0(%1)\n\t"
                         "vsub.xyzw vf11, vf1, vf2\n\t"
                         "vmul.xyz vf12, vf11, vf11\n\t"
                         "vaddz.x vf12, vf12, vf12z\n\t"
                         "vrsqrt Q, vf0w, vf12x\n\t"
                         "vwaitq\n\t"
                         "vmulq.xyzw vf13, vf11, Q\n\t"
                         "vaddw.x vf14, vf0, vf0w\n\t"
                         "vaddx.w vf13, vf14, vf12x\n\t"
                         "sqc2 vf13, 0(%2)"
                         :
                         : "r"(linkVector), "r"(&state->actorSlot->position), "r"(&state->direction), "m"(*linkVector)
                         : "memory");
    state->vec30.vector.y = 0;
    x3_xglVectorScaleXYZ(&state->vec30.vector.x, state->unk_50);
    state->vec30.vector.w = state->unk_50;
    x3_floorKindMoveStream(&state->vec30.vector, &state->vec30.vector, (struct FloorKindView *)state->actorSlot->probe);
    probeScale =
        x3_UnduCheck(&state->actorSlot->position, &state->vec30.vector, (MapCollisionObject *)state->actorSlot->probe);
    if (probeScale != -1000.0f) {
        state->requestRecord->unk_30 = probeScale;
    }
    if (!(state->unk_50 * state->unk_50 < state->direction.vector.w) || state->actorSlot->probeCount != 0) {
        state->activeMotionLink->issuedBits = 1;
    }
    state->vec30.vector.y = 0;
    length = x3_MMathCalcLength(&state->vec30.vector.x);
    request = state->activeMotionLink;
    request->vec10.vector.x = request->vec10.vector.y = request->vec10.vector.z = 0.0f;
    request->speed = length;
    x3_speedFactorStepDownUp(&state->activeMotionLink->vec10.vector.w, &state->binding_AC->unk_5C);
}

typedef struct ActorRefFlagsView {
    ActorRefFlags flags;
    u8 unk_04[8];
    s16 slotId;
} ActorRefFlagsView;

typedef struct ActorMoveRequest {
    u8 unk_00[0x10];
    f32 unk_10;
    f32 unk_14;
    f32 unk_18;
    f32 unk_1C;
    f32 unk_20;
    f32 unk_24;
    f32 unk_28;
    f32 unk_2C;
    f32 unk_30;
    f32 unk_34;
    s32 unk_38;
    f32 unk_3C;
} ActorMoveRequest;

/* kept apart: the head (+0x00..+0x2F) is the pos, toTarget and direction vectors, not the FieldAiWorkBlock padding. */
typedef struct ActorMoveRequestRuntime {
    DoublewordAlignedVector4 pos;
    Vector4 toTarget;
    Vector4 direction;
    f32 unk_30;
    f32 unk_34;
    f32 unk_38;
    f32 unk_3C;
    u8 unk_40[0x10];
    f32 angle;
    f32 unk_54;
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    struct ActorMoveRequest *request;
    u8 unk_98[4];
    s32 unk_9C;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRefFlagsView *actorRef;
    ActorBinding *binding_AC;
    s32 slotNumber;
} ActorMoveRequestRuntime;

typedef union ActorFloatWord {
    f32 value;
    s32 bits;
} ActorFloatWord;


/* Steering record 28: walks round the arc of the move request: turns the direction to the target by the request angle,
 * places it on the arc around the slot, steps the position by the request increments and stores the step scale. */
/* kept: angle carries the heading and then the probe scale in one variable; splitting it changes the register
 * allocation. */
void x3_npcSteerAroundEllipse(void) {
    ActorMoveRequestRuntime *work;
    ActorMoveRequest *request;
    f32 angle;
    f32 cosValue;
    f32 sinValue;
    f32 length;
    f32 zero;
    ActorMoveRequest *moveRequest;

    work = ((ActorMoveRequestRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    request = (ActorMoveRequest *)((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    work->angle = request->unk_30;
    work->unk_54 = 0.0f;
    work->pos.x = request->unk_20;
    work->pos.z = request->unk_24;
    work->request = request;
    Vu0SubVectorXYZ12(&work->toTarget, &work->actorSlot->position, &work->pos);
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(-work->request->unk_34);
    x3_xglMatrixStackMulVector(&work->toTarget, &work->toTarget);
    work->toTarget.x = work->toTarget.x * work->request->unk_2C;
    angle = atan2f(work->toTarget.z, work->toTarget.x);
    work->angle = angle;
    if (work->request->unk_38 == 0) {
        work->angle = work->angle + 0.1f;
    } else {
        work->angle = work->angle - 0.1f;
    }
    cosValue = x3_xglCos(work->angle);
    work->pos.x = work->request->unk_28 * cosValue;
    sinValue = x3_xglSin(work->angle);
    work->pos.z = work->request->unk_2C * work->request->unk_28 * sinValue;
    work->pos.y = 0;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(work->request->unk_34);
    x3_xglMatrixStackMulVector(&work->pos, &work->pos);
    work->pos.x = work->pos.x + work->request->unk_20;
    work->pos.z = work->pos.z + work->request->unk_24;
    __asm__ __volatile__("lqc2 vf1, 0(%0)\n"
                         "lqc2 vf2, 0(%1)\n"
                         "vsub.xyzw vf11, vf1, vf2\n"
                         "vmul.xyz vf12, vf11, vf11\n"
                         "vaddz.x vf12, vf12, vf12z\n"
                         "vrsqrt Q, vf0w, vf12x\n"
                         "vwaitq\n"
                         "vmulq.xyzw vf13, vf11, Q\n"
                         "vaddw.x vf14, vf0, vf0w\n"
                         "vaddx.w vf13, vf14, vf12x\n"
                         "sqc2 vf13, 0(%2)\n"
                         :
                         : "r"(&work->pos), "r"(&work->actorSlot->position), "r"(&work->direction)
                         : "memory");
    work->unk_34 = 0.0f;
    ((void (*)(Vector4 *destination, const Vector4 *source, f32 scale))x3_xglVectorScaleXYZ)(
        (Vector4 *)&work->unk_30, &work->direction, work->request->unk_30);
    work->unk_3C = work->request->unk_30;
    x3_floorKindMoveStream((Vector4 *)&work->unk_30, (Vector4 *)&work->unk_30,
                        (struct FloorKindView *)work->actorSlot->probe);
    ((ActorFloatWord *)&work->unk_30)->value = work->unk_30 + work->request->unk_10;
    work->unk_38 = work->unk_38 + work->request->unk_18;
    x3_slideSweepSlotPush(&work->unk_30, (ActorProbeMotionRuntime *)work, &work->unk_30);
    x3_behaviourClampToArea((ActorProbeMotionRuntime *)work);
    angle =
        x3_UnduCheck(&work->actorSlot->position, (Vector4 *)&work->unk_30, (MapCollisionObject *)work->actorSlot->probe);
    if (angle != -1000.0f) {
        work->requestRecord->unk_30 = angle;
    }
    work->unk_34 = 0.0f;
    length = x3_MMathCalcLength(&work->unk_30);
    moveRequest = work->request;
    zero = 0.0f;
    ((ActorFloatWord *)&moveRequest->unk_18)->value = zero;
    ((ActorFloatWord *)&moveRequest->unk_14)->value = zero;
    ((ActorFloatWord *)&moveRequest->unk_10)->value = zero;
    moveRequest->unk_3C = length;
    x3_speedFactorStepDownUp(&work->request->unk_1C, &work->binding_AC->unk_5C);
}

/* kept apart: the position is a union of Vector4 and two words here (walkMeshSegmentClear reads the vector), a plain
 * Vector4 in ActorSlot */
typedef struct ActorSlotPositionUnion {
    u8 unk_00[0x14];
    f32 height;
    u8 unk_18[8];
    union {
        Vector4 vector;
        u64 words[2];
    } position;
    u8 unk_30[0x24];
    f32 motionValue;
    u8 unk_58[0x648];
    u8 unk_6A0[0x10];
} ActorSlotPositionUnion;

typedef struct XzPoint {
    f32 x;
    f32 unk_04;
    f32 z;
} XzPoint;

typedef struct SenseRequest {
    u8 unk_00[0xE];
    u16 issuedBits;
    f32 facingAngle;
    f32 radius;
    f32 limit;
} SenseRequest;

typedef struct DispModel {
    u32 flags;
} DispModel;

/* The display-model word at +8 that the motion pick handlers set (0x10000: the character moves). */
typedef struct DispModelRecord {
    u8 unk_00[8];
    u32 flags08;
} DispModelRecord;

typedef struct ActorTargetRuntime {
    XzPoint direction;
    u8 unk_0C[4];
    XzPoint facing;
    u8 unk_1C[0x14];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[4];
    f32 distance;
    f32 deltaX;
    u8 unk_48[4];
    f32 deltaZ;
    u8 unk_50[8];
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlotPositionUnion *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} ActorTargetRuntime;

/* Returns the slot position block of the target runtime (unk_9C). */
static inline ActorSlotPositionUnion *targetSlot(ActorTargetRuntime *runtime) {
    return (ActorSlotPositionUnion *)runtime->unk_9C;
}

/* Returns the proximity request of the target runtime (unk_88). */
static inline SenseRequest *proximityRequest(ActorTargetRuntime *runtime) {
    return runtime->unk_88;
}

/* Sight and hearing check (section 5, record 18): inside the request radius and facing angle (and the model flags allow
 * it) the request issuedBits is set to 1, and cleared when the actor model disagrees with the key model. */
void x3_npcSenseCheck(void) {
    extern s32 x3_xzDotWithinLimit(XzPoint *, XzPoint *, f32);
    extern s32 x3_walkMeshSegmentClear(Vector4 *, Vector4 *, u8 *, u8 *);
    extern DispModel *x3_RgDispModelFindByKey(s32);
    extern DispModel *x3_RgDispModelFindByActor(ActorSlotPositionUnion *);
    extern f32 x3_xglSin(f32);
    extern f32 x3_xglCos(f32);
    ActorTargetRuntime *work;
    DispModel *keyModel;
    DispModel *actorModel;
    f32 distance;

    work = ((ActorTargetRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    keyModel = x3_RgDispModelFindByKey(0);
    if (x3_warningOffFramesGet() != 0) {
        return;
    }
    work->unk_88 = ((MoveRequest * (*)(void)) x3_fieldAiCurrentRecordGet)();
    proximityRequest(work)->issuedBits = 0;
    if (work->actorSlot->position.vector.y > targetSlot(work)->position.vector.y + targetSlot(work)->height) {
        return;
    }
    if (work->actorSlot->position.vector.y + work->actorSlot->height < targetSlot(work)->position.vector.y) {
        return;
    }
    work->deltaX = targetSlot(work)->position.vector.x - work->actorSlot->position.vector.x;
    work->deltaZ = targetSlot(work)->position.vector.z - work->actorSlot->position.vector.z;
    work->distance = work->deltaX * work->deltaX + work->deltaZ * work->deltaZ;
    if (work->distance <= proximityRequest(work)->radius * proximityRequest(work)->radius) {
        distance = __builtin_sqrtf(work->distance);
        work->distance = 1.0f / distance;
        work->direction.x = work->deltaX * work->distance;
        work->direction.z = work->deltaZ * work->distance;
        work->facing.x = x3_xglSin(work->actorSlot->motionValue);
        work->facing.z = x3_xglCos(work->actorSlot->motionValue);
        if (x3_xzDotWithinLimit(&work->facing, &work->direction, x3_xglCos(proximityRequest(work)->facingAngle) + 1.0f)) {
            if (x3_walkMeshSegmentClear(&targetSlot(work)->position.vector, &work->actorSlot->position.vector,
                                     targetSlot(work)->unk_6A0, work->actorSlot->unk_6A0)) {
                proximityRequest(work)->issuedBits = 1;
            }
        }
    }
    if (work->actorRef->flags & 0x2000000) {
        if (work->distance <= proximityRequest(work)->limit) {
            if (keyModel->flags & 0x8000) {
                proximityRequest(work)->issuedBits = 1;
            }
        }
    }
    if (proximityRequest(work)->issuedBits == 0) {
        return;
    }
    actorModel = x3_RgDispModelFindByActor(work->actorSlot);
    if (actorModel != 0) {
        if (keyModel->flags & 0x100) {
            if (!(actorModel->flags & 0x100)) {
                proximityRequest(work)->issuedBits = 0;
            }
        } else if (actorModel->flags & 0x100) {
            proximityRequest(work)->issuedBits = 0;
        }
    }
}

void x3_XenoActorSetFocusTarget(void *, void *);

/* Head target record 11: looks at the point of the request record unless the actorRef flag 0x02000000 (kind 4
 * character) is set. */
void x3_npcHeadLookAtPoint(void) {
    FieldAiWorkBlock *work;
    MoveRequest *request;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    work->unk_88 = request;
    if (!(*(s32 *)work->actorRef & 0x02000000)) {
        x3_XenoActorSetFocusTarget(work->actorSlot, (u8 *)&request->vec10);
    }
}

typedef struct ActorFocusSource {
    u8 unk_00[0x14];
    f32 unk_14;
    u8 unk_18[0x8];
    DoublewordAlignedVector4 unk_20;
} ActorFocusSource;

typedef struct ActorEaseRuntime {
    DoublewordAlignedVector4 focusVector;
    u8 unk_10[0x20];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[0x1C];
    f32 stepRate;
    u8 unk_5C[8];
    s32 unk_64;
    u8 unk_68[0x14];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} ActorEaseRuntime;

/* Head target record 12: looks at the head of the slot named by the request mode (1000 = the player) and then points
 * the focus target at the actor. */
void x3_npcHeadLookAtSlot(void) {
    ActorEaseRuntime *runtime;
    MoveRequest *command;
    s32 mode;

    runtime = ((ActorEaseRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    command = x3_fieldAiCurrentRecordGet();
    *(s32 *)&runtime->unk_88 = (s32)command;
    mode = *(s32 *)&command->vec10;
    runtime->unk_64 = mode;
    if (mode == 1000) {
        ActorFocusSource *source = (ActorFocusSource *)runtime->unk_9C;
        runtime->focusVector = source->unk_20;
        runtime->focusVector.y = runtime->focusVector.y + source->unk_14;
    } else {
        ActorFocusSource *first;
        ActorFocusSource *second;
        first = (ActorFocusSource *)x3_slotBindingFetch(mode)->actorSlot;
        runtime->focusVector = first->unk_20;
        second = (ActorFocusSource *)x3_slotBindingFetch(runtime->unk_64)->actorSlot;
        runtime->focusVector.y = runtime->focusVector.y + second->unk_14;
    }
    if (runtime->actorRef->flags & 0x2000000) {
        return;
    }
    x3_XenoActorSetFocusTarget(runtime->actorSlot, runtime);
}

f32 x3_angleTurnTowardHeading(f32, f32, f32, f32);

/* Turning record 13: turns toward the direction of the step at a rate taken from the magnitude of the request float
 * (computed in double math by dptofp), through angleTurnTowardHeading. */
void x3_npcTurnWithSpeed(void) {
    extern double fptodp(f32);
    extern double dpsub(double, double);
    extern s32 dpcmp(double, double);
    extern f32 dptofp(double);
    extern f32 x3_angleTurnTowardHeading(f32, f32, f32, f32);
    ActorEaseRuntime *runtime;
    MoveRequest *command;
    double requestValue;
    f32 smoothedValue;

    runtime = ((ActorEaseRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    command = x3_fieldAiCurrentRecordGet();
    ((union { s32 i; } *)&runtime->unk_88)->i = (s32)command;
    requestValue = fptodp(*(f32 *)&command->vec10);
    if (dpcmp(requestValue, 0.0) < 0) {
        double negated = dpsub(0.0, requestValue);
        requestValue = negated;
    }
    runtime->stepRate = dptofp(requestValue);
    smoothedValue =
        x3_angleTurnTowardHeading(runtime->unk_30, runtime->unk_38, runtime->actorSlot->motionValue, runtime->stepRate);
    runtime->actorSlot->motionValue = smoothedValue;
}

typedef struct ActorRequest {
    u8 unk_00[0x10];
    union {
        f32 value;
        s32 bits;
    } stepRate;
    union {
        s32 value;
        f32 f;
    } targetId;
} ActorRequest;

// destination.xyz = minuend.xyz - subtrahend.xyz (VU0 vsub.xyz), the asm is inline.
static inline void actorVectorSub(Vector4 *resultVector, void *minuend, void *subtrahend) {
    __asm__("lqc2 vf1, 0(%4)\n"
            "lqc2 vf2, 0(%5)\n"
            "vsub.xyz vf1, vf1, vf2\n"
            "sqc2 vf1, 0(%6)\n"
            : "=m"(resultVector->x), "=m"(resultVector->y), "=m"(resultVector->z), "=m"(resultVector->w)
            : "r"(minuend), "r"(subtrahend), "r"(resultVector));
}

// Turning record 15: offset = target position - actor position, the target being the player (unk_9C) when targetId is
// 1000, else the slot bound to targetId; then turns the actor motionValue toward offset at stepRate.
void x3_npcTurnTowardSlot(void) {
    FieldAiWorkBlock *work;
    ActorRequest *actorRequest;
    SlotBinding *binding;
    ActorSlot *targetSlot;
    ActorSlot *actorSlot;
    s32 targetId;

    work = x3_fieldAiWorkBlockGet();
    actorRequest = (ActorRequest *)x3_fieldAiCurrentRecordGet();
    work->unk_88 = actorRequest;
    work->stepRate = actorRequest->stepRate.value;
    targetId = actorRequest->targetId.value;
    work->targetId = targetId;
    if (targetId == 1000) {
        /* kept: the do/while(0) spelling decides the emitted order of the unk_9C load. */
        do {
            targetSlot = (ActorSlot *)work->unk_9C;
        } while (0);
        actorSlot = work->actorSlot;
        actorVectorSub(&work->offset, &targetSlot->position, &actorSlot->position);
    } else {
        binding = x3_slotBindingFetch(targetId);
        actorSlot = work->actorSlot;
        actorVectorSub(&work->offset, &binding->actorSlot->position, &actorSlot->position);
    }
    work->actorSlot->motionValue =
        x3_angleTurnTowardHeading(work->offset.x, work->offset.z, actorSlot->motionValue, work->stepRate);
}

/* Turning record 14: turns toward the step direction at three times the link speed, clamped to [0.15, 0.35] radian per
 * frame; no turn below link speed 0.0001. */
f32 x3_npcTurnThreeTimesSpeed(void) {
    FieldAiWorkBlock *work;
    ActorLink *actorLink;
    f32 linkSpeed;
    f32 maxSpeed;
    f32 minSpeed;
    f32 outputRate;
    f32 scaled;
    f32 clamped;
    f32 stepped;

    work = x3_fieldAiWorkBlockGet();
    outputRate = 0.0001f;
    minSpeed = 0.15f;
    actorLink = work->binding_AC->motionLink;
    maxSpeed = 0.35f;
    linkSpeed = actorLink->speed;
    work->activeMotionLink = actorLink;
    work->stepRate = linkSpeed;
    if (!(linkSpeed < outputRate)) {
        scaled = linkSpeed * 3.0f;
        work->stepRate = scaled;
        if (maxSpeed <= scaled) {
            work->stepRate = maxSpeed;
        }
        clamped = work->stepRate;
        if (clamped <= minSpeed) {
            work->stepRate = minSpeed;
            clamped = minSpeed;
        }
        stepped = x3_angleTurnTowardHeading(work->unk_30, work->unk_38, work->actorSlot->motionValue, clamped);
        outputRate = stepped;
        work->actorSlot->motionValue = outputRate;
    }
    return outputRate;
}

void x3_npcTurnTowardSlot(void);

/* Turning record 16: eases the motion value with the link speed: below 0.0001 it first calls npcTurnTowardSlot (turn
 * toward the slot or the player), then steps the value by three times the rate. */
void x3_npcTurnTowardTarget(void) {
    FieldAiWorkBlock *work;
    ActorLink *motionLink;
    f32 linkSpeed;

    work = x3_fieldAiWorkBlockGet();
    motionLink = work->binding_AC->motionLink;
    linkSpeed = motionLink->speed;
    work->activeMotionLink = motionLink;
    work->stepRate = linkSpeed;
    if (linkSpeed < 0.0001f) {
        x3_npcTurnTowardSlot();
    }
    work->stepRate = work->stepRate * 3.0f;
    work->actorSlot->motionValue =
        x3_angleTurnTowardHeading(work->unk_30, work->unk_38, work->actorSlot->motionValue, work->stepRate);
}

f32 x3_angleStepTowardTarget(void *, f32, f32, f32);

/* Turning record 17: stores the motion parameters of the actor binding in the work block and steps motionValue toward a
 * fixed angle. */
/* kept: the do { } while (0) block decides the emitted order. */
void x3_npcTurnToFixedAngle(void) {
    FieldAiWorkBlock *work;
    ActorParams *actorParams;
    ActorSlot *actorSlot;
    do {
        work = x3_fieldAiWorkBlockGet();
        actorSlot = work->actorSlot;
        actorParams = work->binding_AC->motionParams;
        work->unk_88 = actorParams;
    } while (0);
    work->actorSlot->motionValue =
        x3_angleStepTowardTarget(actorSlot, actorParams->unk_10, actorSlot->motionValue, actorParams->unk_14);
}

typedef struct MotionPickRuntime {
    DoublewordAlignedVector4 focusVector;
    u8 unk_10[0x20];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[0x14];
    f32 unk_50;
    f32 unk_54;
    f32 stepRate;
    f32 linkValue;
    u8 unk_60[4];
    s32 unk_64;
    u8 unk_68[0x14];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[4];
    SlotRuntime *slot;
    s32 unk_9C;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} MotionPickRuntime;

/* Motion record 19: samples the speed into unk_5C, sets the display-model flag 0x10000 unless the speed is at or below
 * 0.002, and picks one of three motion table entries (byte 24, 25 or 26 of the section) as the motion, with a blend of
 * its length (actorMotionLength), capped at 10. */
void x3_npcMotionBySpeed(void) {
    extern DispModelRecord *x3_RgDispModelFindByActor(ActorSlot *);
    extern s32 x3_actorMotionLength(ActorSlot *, s32);
    MotionPickRuntime *runtime;
    DispModelRecord *actorModel;
    s32 entryIndex;
    s32 level;

    runtime = ((MotionPickRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    actorModel = x3_RgDispModelFindByActor(runtime->actorSlot);
    runtime->activeMotionLink = runtime->binding_AC->motionLink;
    runtime->linkValue = runtime->activeMotionLink->speed;
    if (runtime->actorRef->flags & 0x4000000) {
        runtime->unk_50 = 0.2f;
    } else {
        runtime->unk_50 = 0.06f;
    }
    if (runtime->linkValue <= 0.002f) {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 & ~0x10000;
        }
        entryIndex = ((u8 *)runtime->slot->savedValues)[0];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (10.0f < runtime->unk_54) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    } else if (runtime->linkValue <= runtime->unk_50) {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 | 0x10000;
        }
        entryIndex = ((u8 *)runtime->slot->savedValues)[1];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (10.0f < runtime->unk_54) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    } else {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 | 0x10000;
        }
        entryIndex = ((u8 *)runtime->slot->savedValues)[2];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (10.0f < runtime->unk_54) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    }
}

typedef struct TimedMotionRuntime {
    u8 unk_00[0x30];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[0x1C];
    f32 stepRate;
    u8 unk_5C[8];
    s32 unk_64;
    u8 unk_68[0x14];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ActorSlot *actorSlot;
    u8 unk_A4[4];
    ActorRef *actorRef;
    ActorBinding *binding_AC;
} TimedMotionRuntime;

/* Motion record 20: plays one motion table entry (byte 24 at the record offset, blend capped at 10) for a number of
 * frames: below the limit it sets the u16 at +14, otherwise it raises the limit at +20. */
/* kept: afterSlot is reloaded after the level call, the register allocation depends on it. */
void x3_npcMotionForFrames(void) {
    extern s32 x3_actorMotionLength(ActorSlot *, s32);
    TimedMotionRuntime *runtime;
    SlotRuntime *slot;
    SlotRuntime *afterSlot;
    u8 *entry;
    u16 offset;
    s32 levelValue;
    f32 level;
    u16 used;
    u16 limit;

    runtime = ((TimedMotionRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    slot = *(SlotRuntime **)&runtime->unk_94[4];
    offset = ((SlotRecord *)slot)->slotOffset;
    entry = (u8 *)((u32)offset + (u32)slot);
    runtime->unk_64 = entry[24];
    levelValue = x3_actorMotionLength(runtime->actorSlot, runtime->unk_64);
    level = (f32)levelValue;
    *(f32 *)&runtime->unk_3C[20] = level;
    if (level > 10.0f) {
        *(f32 *)&runtime->unk_3C[20] = 10.0f;
    }
    x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, *(f32 *)&runtime->unk_3C[20], runtime->unk_64);
    afterSlot = *(SlotRuntime **)&runtime->unk_94[4];
    used = ((SlotRecord *)afterSlot)->used;
    limit = ((SlotRecord *)afterSlot)->limit;
    if (used < limit) {
        ((SlotRecord *)afterSlot)->pendingFlag = 1;
    } else {
        ((SlotRecord *)afterSlot)->limit = limit + 1;
    }
}

/* Motion record 21: as record 20, but the entry is chosen between bytes 24, 25 and 26 by speed while it counts; the
 * record counters are updated as in npcMotionForFrames. */
/* kept: afterSlot is reloaded after the level calls, the register allocation depends on it. */
void x3_npcMotionForFramesBySpeed(void) {
    extern DispModelRecord *x3_RgDispModelFindByActor(ActorSlot *);
    extern s32 x3_actorMotionLength(ActorSlot *, s32);
    MotionPickRuntime *runtime;
    SlotRuntime *slot;
    SlotRuntime *afterSlot;
    u8 *entry;
    DispModelRecord *actorModel;
    s32 entryIndex;
    s32 level;
    u16 used;
    u16 limit;

    runtime = ((MotionPickRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    actorModel = x3_RgDispModelFindByActor(runtime->actorSlot);
    slot = runtime->slot;
    entry = (u8 *)((u32)((SlotRecord *)slot)->slotOffset + (u32)slot);
    runtime->unk_64 = entry[24];
    runtime->linkValue = runtime->activeMotionLink->speed;
    if (runtime->actorRef->flags & 0x4000000) {
        runtime->unk_50 = 0.2f;
    } else {
        runtime->unk_50 = 0.06f;
    }
    if (runtime->linkValue <= 0.002f) {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 & ~0x10000;
        }
        entry = (u8 *)((u32)runtime->unk_64 + (u32)slot);
        entryIndex = entry[24];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (runtime->unk_54 > 10.0f) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    } else if (runtime->linkValue <= runtime->unk_50) {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 | 0x10000;
        }
        entryIndex = ((u8 *)slot->savedValues)[1];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (runtime->unk_54 > 10.0f) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    } else {
        if (actorModel != 0) {
            actorModel->flags08 = actorModel->flags08 | 0x10000;
        }
        entryIndex = ((u8 *)slot->savedValues)[2];
        runtime->unk_64 = entryIndex;
        level = x3_actorMotionLength(runtime->actorSlot, entryIndex);
        runtime->unk_54 = (f32)level;
        if (runtime->unk_54 > 10.0f) {
            runtime->unk_54 = 10.0f;
        }
        x3_XenoActorSetMotion((XenoActor *)runtime->actorSlot, runtime->unk_54, runtime->unk_64);
    }
    afterSlot = runtime->slot;
    limit = ((SlotRecord *)afterSlot)->limit;
    used = ((SlotRecord *)afterSlot)->used;
    if (used < limit) {
        ((SlotRecord *)afterSlot)->pendingFlag = 1;
    } else {
        ((SlotRecord *)afterSlot)->limit = limit + 1;
    }
}

typedef struct ProximitySlot {
    u8 unk_00[0x14];
    f32 height;
    u8 unk_18[8];
    DoublewordAlignedVector4 pos;
    u8 unk_30[0x24];
    f32 motionValue;
} ProximitySlot;

typedef struct ActorProximityRuntime {
    DoublewordAlignedVector4 pos;
    u8 unk_10[0x20];
    f32 unk_30;
    u8 unk_34[4];
    f32 unk_38;
    u8 unk_3C[0x1C];
    f32 stepRate;
    u8 unk_5C[0x20];
    MoveRequest *requestRecord;
    u8 unk_80[8];
    void *unk_88;
    u8 unk_8C[4];
    ActorLink *activeMotionLink;
    u8 unk_94[8];
    s32 unk_9C;
    ProximitySlot *actorSlot;
    u8 unk_A4[4];
    ActorRefFlagsView *actorRef;
    ActorBinding *binding_AC;
    s32 slotNumber;
} ActorProximityRuntime;

typedef struct SlotProximity {
    u8 unk_00[0x10];
    f32 thresholdSquared;
    s32 action;
    s16 counters[10];
    u8 slotNumbers[5];
    u8 count;
} SlotProximity;

extern f32 x3_MMathCalcDistSquared(void *, void *);

/* Reaction rules (section 6, record 29): for each rule slot of the record (slot 0 is the actor own slot) closer than
 * the threshold: action 1 moves the actor above that slot and sets its focus, action 2 arms the reaction-rule handler
 * npcReactionRuleUpdate (the character watches that slot). The first hit returns. */
void x3_npcReactionRuleCheck(void) {
    extern void x3_slotArmReactionHandler(s32 slotNumber);
    ActorProximityRuntime *work;
    SlotProximity *proximity;
    ProximitySlot *sourceSlot;
    s32 count;
    s32 i;
    s32 slotNumber;

    work = ((ActorProximityRuntime * (*)(void)) x3_fieldAiWorkBlockGet)();
    proximity = (SlotProximity *)x3_slotSectionGet(work->slotNumber, 0, 6);
    if (proximity->action == 0) {
        return;
    }
    count = proximity->count;
    for (i = 0; i < count; i++) {
        slotNumber = proximity->slotNumbers[i];
        proximity->counters[i] = 0;
        if (slotNumber == 0) {
            sourceSlot = (ProximitySlot *)work->unk_9C;
        } else {
            sourceSlot = (ProximitySlot *)x3_slotBindingFetch(slotNumber)->actorSlot;
        }
        if (x3_MMathCalcDistSquared(&sourceSlot->pos, &work->actorSlot->pos) < proximity->thresholdSquared) {
            switch (proximity->action) {
            case 1:
                work->pos = sourceSlot->pos;
                work->pos.y += sourceSlot->height;
                if (!(work->actorRef->flags.word & 0x2000000)) {
                    x3_XenoActorSetFocusTarget(work->actorSlot, work);
                }
                break;
            case 2: x3_slotArmReactionHandler(work->slotNumber); break;
            }
            return;
        }
    }
}

/* gFieldAiWork is the control block of the field AI. gFieldAiCurrentRecord (the record of the running handler),
 * gFieldAiPlayerActor (the player's actor), gFieldAiPlayerLookBlock (the player's look and move block),
 * gFieldAiPlayerMotionTable (the player's motion table), gFieldAiWorkBlock (the work block), gFieldAiLastMover (the
 * slot of the last collision test) and gFieldAiFlags (flags) are labels inside it. */
FieldAi x3_gFieldAiWork[1];
u16 x3_gStreamChannelHalfwords[725];
u32 x3_gStreamSectionBuffer[15893];
u8 x3_gStreamPadBytes[6];
static u8 sStreamCodeBytes[7];
static u8 sStreamLookupBytes[161];
static u16 sStreamLookupHalfwords[163];
static unsigned char sStreamBlockBytes[1464];
static unsigned char sStreamWorkBuffer[2496];

/* .data: the section offset table read by accumulateTableBytes and slotSectionRecordsReset. */
unsigned char x3_gSectionOffsetBytes[16] = {64, 80, 64, 64, 64, 64, 64, 112, 64, 0, 0, 0, 0, 0, 0, 0};
