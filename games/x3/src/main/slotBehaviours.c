#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/actorMotionLength.h"

typedef unsigned short u16;

typedef struct SectionRecordHead {
    unsigned char unk_00[0xE];
    u16 doneFlag; /* +0x0E: 1 when the entry is ready */
} SectionRecordHead;

typedef float f32;

typedef struct SteeringRecordView {
    unsigned char unk_00[0x1C];
    f32 scale; /* +0x1C */
} SteeringRecordView;

typedef int s32;

typedef short s16;

typedef union VectorBlock16 {
    f32 vector[4];
    unsigned long long words[2];
} VectorBlock16;

typedef struct KindDataHead {
    s16 limit; /* +0x00 */
    s16 index; /* +0x02 */
    unsigned char unk_04[0x4];
    s32 mode08; /* +0x08 */
    unsigned char unk_0C[0x4];
} KindDataHead;

typedef struct RoutePoint {
    VectorBlock16 head; /* +0x00 */
    s32 value10;        /* +0x10 */
    s32 value14;        /* +0x14 */
    f32 value18;        /* +0x18 */
    unsigned char unk_1C[0x4];
} RoutePoint;

typedef struct BindingFlagsBlock {
    s32 flags; /* +0x00 */
    unsigned char unk_04[0xA];
    u16 doneFlag; /* +0x0E: 1 when the entry is ready */
} BindingFlagsBlock;

typedef struct BehaviourRecord {
    unsigned char unk_00[0x4];
    s32 variant; /* +0x04 */
    unsigned char unk_08[0xE - 0x8];
    u16 state; /* +0x0E: state of the record machine */
    union {
        DoublewordAlignedVector4 vector10; /* +0x10: copied to the stack by ld/sd and read by lqc2 */
        unsigned char anchor[0x10];        /* +0x10: reference point of the XZ distance test */
        VectorBlock16 headBlock;           /* +0x10: record head copied into the work */
    };
    f32 homeFacing;      /* +0x20 */
    f32 territoryRadius; /* +0x24 */
    unsigned char unk_28[0x4];
    f32 giveUpDistance; /* +0x2C */
    f32 walkSpeed;      /* +0x30 */
    f32 runSpeed;       /* +0x34 */
    f32 senseValues[3]; /* +0x38 */
    s16 firstPause;     /* +0x44 */
    s16 legsPerPause;   /* +0x46 */
    s16 secondPause;    /* +0x48 */
    unsigned char unk_4A[0x2];
    s16 stepCount; /* +0x4C */
    unsigned char unk_4E[0x2];
    union {
        unsigned char subBlock[0x10]; /* +0x50: its address goes to slotRecordAppendSubBlock */
        struct {
            f32 value50; /* +0x50 */
            f32 value54; /* +0x54 */
            s32 value58; /* +0x58 */
            s16 value5C; /* +0x5C */
            s16 value5E; /* +0x5E */
        };
    };
    union {
        f32 value60; /* +0x60 */
        s16 value60Half;
    };
    union {
        s32 value64; /* +0x64 */
        f32 value64Float;
    };
} BehaviourRecord;

typedef struct SlotBehaviourView {
    unsigned char unk_00[0x1C];
    union {
        SectionRecordHead *steeringRecord; /* +0x1C */
        SteeringRecordView *steeringView;  /* +0x1C: SlotBehaviourView */
    };
    unsigned char unk_20[0x4];
    SectionRecordHead *motionRecord; /* +0x24 */
    unsigned char unk_28[0x3C - 0x28];
    SectionRecordHead *senseRecord; /* +0x3C */
    unsigned char unk_40[0x5C - 0x40];
    s32 hitSlot; /* +0x5C: slot index + 1 of the last collision */
} SlotBehaviourView;

typedef struct ActorBodyView {
    unsigned char unk_00[0x10];
    f32 value10; /* +0x10 */
    f32 value14; /* +0x14 */
    unsigned char unk_18[0x20 - 0x18];
    unsigned char positionBlock[0x6A0 - 0x20]; /* +0x20: vector used by isOutsideRadius3D */
    unsigned char collision[0x1C];             /* +0x6A0: collision object */
    s32 value6BC;                              /* +0x6BC */
} ActorBodyView;

typedef struct RecordDoneView {
    unsigned char unk_00[0xE];
    u16 state; /* +0x0E */
} RecordDoneView;

typedef struct BehaviourWork {
    union {
        VectorBlock16 head; /* +0x00: record head copied by the state machine */
        struct {
            unsigned char unk_00[0x4];
            f32 value04; /* +0x04 */
            s32 *table;  /* +0x08: word table of the slot record builder */
            f32 value0C; /* +0x0C */
        };
    };
    unsigned char unk_10[0x20 - 0x10];
    AlignedVector4 vector20; /* +0x20: destination of the VU0 subtract in behaviourWriteRandomPointStep */
    unsigned char unk_30[0x50 - 0x30];
    f32 value50; /* +0x50 */
    unsigned char unk_54[0x8];
    f32 value5C;      /* +0x5C */
    f32 value60;      /* +0x60 */
    s32 recordFormat; /* +0x64: 1 and 0x3E8 select the record variants */
    unsigned char unk_68[0x4];
    s32 rangeEnd;   /* +0x6C */
    s32 rangeStart; /* +0x70 */
    unsigned char unk_74[0x80 - 0x74];
    BehaviourRecord *behaviour;            /* +0x80 */
    KindDataHead *subBlock;                /* +0x84: behaviour+0x50 */
    RecordDoneView *request;               /* +0x88: the request this actor serves */
    SectionRecordHead *cachedMotionRecord; /* +0x8C: cached by npcMotionDone */
    unsigned char unk_90[0xC];
    ActorBodyView *targetActor; /* +0x9C */
    ActorBodyView *actorState;  /* +0xA0 */
    unsigned char unk_a4[0x4];
    BindingFlagsBlock *bindingFlags; /* +0xA8 */
    SlotBehaviourView *runtime;      /* +0xAC */
    s32 packetHandle;                /* +0xB0: packet handle of the record builder */
    RoutePoint *routePoints;         /* +0xB4: record table */
    unsigned char unk_B8[0xC0 - 0xB8];
    s32 probeState; /* +0xC0: first word of the block passed to UnduCheck */
    unsigned char unk_C4[0xDC - 0xC4];
    s32 actorValue6BC; /* +0xDC: copy of actorState->value6BC */
} BehaviourWork;

s32 x3_accumulateTableBytes(s32 summedLength);

typedef struct BehaviourKindArg {
    unsigned char unk_00[0xC];
    u16 kind; /* +0xC */
} BehaviourKindArg;

typedef void (*SlotRecordHandler)(void);

typedef struct SlotHandlerCell {
    unsigned char unk_00[0x50];
    SlotRecordHandler handler; /* +0x50 */
    void *arg;                 /* +0x54 */
} SlotHandlerCell;

typedef struct SlotHandlerOwner {
    unsigned char unk_00[0x8];
    SlotHandlerCell *slot; /* +0x8 */
} SlotHandlerOwner;

void x3_slotInstallBehaviour(SlotHandlerOwner *owner, BehaviourKindArg *event);
void x3_npcHeadLookAtPoint();
void x3_npcHeadLookAtSlot();
void x3_npcTurnWithSpeed();
void x3_npcTurnTowardSlot();
void x3_npcTurnTowardTarget();
void x3_npcMotionBySpeed();
void x3_npcMotionForFrames();
void x3_npcMotionForFramesBySpeed();
void x3_npcReactionRuleCheck();
void x3_npcSteerStand();
void x3_npcSteerStep();
void x3_npcSteerAlongPath();
void x3_npcSteerAlongPathSlowing();
void x3_npcSteerStraightToPoint();
void x3_npcSteerToTarget();
void x3_npcSteerAroundEllipse();
void x3_npcSenseCheck();
extern u8 x3_npcTurnThreeTimesSpeed[];
extern u8 x3_npcTurnToFixedAngle[];

/* Stores wordValue as a 32-bit word at base + byteOffset. */
static inline void slotPutWord(u8 *subjectTableBase, s32 slotDisplacement, s32 storedWord) {
    *(s32 *)(subjectTableBase + slotDisplacement) = storedWord;
}

/* Returns the address of the 32-bit word at subjectTableBase + slotDisplacement. */
static inline s32 *slotWordAt(u8 *subjectTableBase, s32 slotDisplacement) {
    return (s32 *)(subjectTableBase + slotDisplacement);
}

/* Writes a handler function address at subjectHandlerTable+8 and a record entry word at
 * subjectHandlerTable+12, both at slotDisplacement. */
static inline void setSlotHandler(u8 *subjectHandlerTable, s32 slotDisplacement, s32 handlerFunction,
                                  s32 recordEntryHead) {
    s32 *handlerWord = slotWordAt(subjectHandlerTable + 8, slotDisplacement);

    slotPutWord(subjectHandlerTable + 12, slotDisplacement, recordEntryHead);
    *handlerWord = handlerFunction;
}

/* Fills the handler table of a slot (behaviour work): nine slots, each set from the record kind (11..29)
 * of its entry. Slot 6 calls slotInstallBehaviour instead. */
void x3_slotBuildSectionHandlers(BehaviourWork *work) {
    u32 handlerIndex;
    s32 recordEntry;

    for (handlerIndex = 0; handlerIndex < 9; handlerIndex++) {
        /* kept: byte-offset form, the indexed spelling changes the address code */
        recordEntry = *(s32 *)((u8 *)work->table + (work->table[22] << 2) + 8) + x3_accumulateTableBytes(handlerIndex + 1);
        if (handlerIndex == 6) {
            ((void (*)(BehaviourWork *work))x3_slotInstallBehaviour)(work);
            continue;
        }
        switch (((BehaviourKindArg *)recordEntry)->kind) {
        case 11: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcHeadLookAtPoint, recordEntry); break;
        case 12: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcHeadLookAtSlot, recordEntry); break;
        case 13: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcTurnWithSpeed, recordEntry); break;
        case 14:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcTurnThreeTimesSpeed, recordEntry);
            break;
        case 15: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcTurnTowardSlot, recordEntry); break;
        case 16: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcTurnTowardTarget, recordEntry); break;
        case 17: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcTurnToFixedAngle, recordEntry); break;
        case 19: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcMotionBySpeed, recordEntry); break;
        case 20: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcMotionForFrames, recordEntry); break;
        case 21:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcMotionForFramesBySpeed, recordEntry);
            break;
        case 22: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerStand, recordEntry); break;
        case 23: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerStep, recordEntry); break;
        case 24: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerAlongPath, recordEntry); break;
        case 25:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerAlongPathSlowing, recordEntry);
            break;
        case 26:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerStraightToPoint, recordEntry);
            break;
        case 27: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerToTarget, recordEntry); break;
        case 28:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSteerAroundEllipse, recordEntry);
            break;
        case 18: setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcSenseCheck, recordEntry); break;
        case 29:
            setSlotHandler((u8 *)work->table, handlerIndex * 8 + 16, (s32)x3_npcReactionRuleCheck, recordEntry);
            break;
        }
    }
}

typedef struct SlotBinding {
    s32 bindingBits;
    s32 unk_04;
    void *runtime;
    short channelHandle;
} SlotBinding;

SlotBinding *x3_slotBindingFetch(s32 slotNumber);

/* Finds the next active binding of kind 1 from *slotCursor (not flagged 0x10000): writes its kind to
 * *bindingKind, moves the cursor past it and returns its unk_04 value; 0 when no binding is left. */
s32 x3_slotBodyScanNext(s32 *slotCursor, s32 *bindingKind) {
    SlotBinding *binding;
    unsigned int slotIndex;
    s32 bindingFlags;
    s32 bindingValue;

    binding = x3_slotBindingFetch(*slotCursor);
    for (slotIndex = *slotCursor; slotIndex < 128; slotIndex++, binding++) {
        bindingFlags = binding->bindingBits;
        if ((bindingFlags & 0x10000000) == 0) {
            continue;
        }
        if ((bindingFlags & 0xf) != 1) {
            continue;
        }
        if ((bindingFlags & 0x10000) != 0) {
            continue;
        }
        if ((bindingFlags & 0x20000000) != 0) {
            *bindingKind = 0;
        } else if ((bindingFlags & 0x500000) != 0) {
            *bindingKind = 0;
        } else if ((bindingFlags & 0x40000000) != 0) {
            if ((bindingFlags & 0x80000000) != 0) {
                *bindingKind = (bindingFlags & 0xff00) != 0 ? (bindingFlags & 0xf) : 3;
            } else {
                *bindingKind = bindingFlags & 0xf;
            }
        } else {
            *bindingKind = 2;
        }
        bindingValue = binding->unk_04;
        *slotCursor = slotIndex + 1;
        return bindingValue;
    }
    return 0;
}

typedef struct ScanEntry {
    unsigned char unk_00[0x4];
    int kind; /* +0x04 */
    unsigned char unk_08[0x8];
    float radius;   /* +0x10 */
    float value14;  /* +0x14 */
    float value18;  /* +0x18 */
    float value1C;  /* +0x1C */
    Vector4 center; /* +0x20: quadword */
    unsigned char unk_30[0x54 - 0x30];
    float value54; /* +0x54 */
    unsigned char unk_58[0x6A0 - 0x58];
    unsigned char collision[0x10]; /* +0x6A0 */
} ScanEntry;

typedef struct SlotBindingView {
    int bindingBits;  /* +0x00 */
    ScanEntry *entry; /* +0x04 */
    unsigned char unk_08[0x8];
} SlotBindingView;

int x3_isOutsideRadiusXZ(void *targetPosition, void *objectPosition, float radius);
int x3_isOtherCenterInRotatedBox(void *, void *, void *);
float x3_UnduCheck(void *, s32, void *);

/* Returns the ground height under probe: the top of the first solid slot entry it overlaps, otherwise the
 * collision ray of UnduCheck (probe->center.y when the ray misses). */
float x3_standingHeightGet(ScanEntry *probe) {
    ScanEntry *candidate;
    SlotBindingView *bindingView;
    int slotIndex;
    int bindingFlags;
    float probeMargin;
    float groundY;
    float radiusFactor;
    DoublewordAlignedVector4 box;
    DoublewordAlignedVector4 extents;

    radiusFactor = 0.9f;
    if (probe->kind == 0) {
        probeMargin = probe->radius * radiusFactor;
    } else {
        probeMargin = 0.0f;
    }
    slotIndex = 0;
    do {
        bindingView = (SlotBindingView *)x3_slotBindingFetch(slotIndex);
        candidate = bindingView->entry;
        if (candidate == probe) {
            continue;
        }
        bindingFlags = bindingView->bindingBits;
        if ((bindingFlags & 0x10000) != 0) {
            continue;
        }
        if ((bindingFlags & 0x10000000) == 0) {
            continue;
        }
        if ((bindingFlags & 0xf) != 1) {
            continue;
        }
        if (candidate->center.y + candidate->value14 < probe->center.y) {
            continue;
        }
        if (probe->center.y < candidate->center.y) {
            continue;
        }
        if (candidate->kind == 0) {
            if (x3_isOutsideRadiusXZ(&probe->center, &candidate->center, candidate->radius * radiusFactor + probeMargin) !=
                0) {
                continue;
            }
            if (candidate->radius == 0.0f) {
                continue;
            }
            groundY = candidate->center.y + candidate->value14;
            return groundY;
        } else {
            if (candidate->kind != 1) {
                continue;
            }
            extents.x = candidate->radius + (probeMargin + probeMargin);
            extents.y = candidate->value54;
            extents.z = candidate->value18 + (probeMargin + probeMargin);
            extents.w = candidate->value1C + probeMargin;
            box = extents;
            if (x3_isOtherCenterInRotatedBox(&probe->center, &candidate->center, &box) == 0) {
                continue;
            }
            if (candidate->radius == 0.0f) {
                continue;
            }
            if (candidate->value18 == 0.0f) {
                continue;
            }
            groundY = candidate->center.y + candidate->value14;
            return groundY;
        }
    } while (++slotIndex < 128);
    groundY = x3_UnduCheck(&probe->center, 0, probe->collision);
    if (groundY == -1000.0f) {
        return probe->center.y;
    }
    return groundY;
}

typedef struct SlotPushTarget {
    unsigned char unk_00[0x10];
    Vector4 push; /* +0x10 */
} SlotPushTarget;

typedef struct SlotOwner {
    unsigned char unk_00[0x1C];
    SlotPushTarget *target; /* +0x1C */
    unsigned char unk_20[0x5C - 0x20];
    s32 hitHandle; /* +0x5C */
} SlotOwner;

typedef struct SlotEntry {
    u32 flags;        /* +0x00 */
    ScanEntry *shape; /* +0x04 */
    SlotOwner *owner; /* +0x08 */
    unsigned char unk_0C[0x4];
} SlotEntry;

s32 x3_xzSegmentRangeTest(Vector4 *, Vector4 *, Vector4 *, Vector4 *);
s32 x3_xzBoxSegmentPush(Vector4 *segment, Vector4 *point, f32 *box, Vector4 *start, Vector4 *center, f32 radius);
s32 x3_lastMoverGet(void);
void x3_lastMoverSet(s32 actorId);

/* outputVector.xyz = leftVector.xyz + rightVector.xyz (VU0 vadd.xyz); w is leftVector.w. */
static inline void sefAddVector(Vector4 *outputVector, const Vector4 *leftVector, const Vector4 *rightVector) {
    __asm__ __volatile__("lqc2 vf1, 0(%5)\n"
                         "lqc2 vf2, 0(%6)\n"
                         "vadd.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(outputVector->x), "=m"(outputVector->y), "=m"(outputVector->z), "=m"(outputVector->w)
                         : "r"(outputVector), "r"(leftVector), "r"(rightVector)
                         : "memory");
}

/* outputVector.xyz = minuend.xyz - subtrahend.xyz (VU0 vsub.xyz); w is minuend.w. */
static inline void sefSubVector(Vector4 *outputVector, const Vector4 *minuend, const Vector4 *subtrahend) {
    __asm__ __volatile__("lqc2 vf1, 0(%5)\n"
                         "lqc2 vf2, 0(%6)\n"
                         "vsub.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(outputVector->x), "=m"(outputVector->y), "=m"(outputVector->z), "=m"(outputVector->w)
                         : "r"(outputVector), "r"(minuend), "r"(subtrahend)
                         : "memory");
}

/* outputVector.xyz = vector.xyz * scale (VU0 vmulx.xyz with scale in vf2.x); w is vector.w. */
static inline void sefScaleVector(Vector4 *outputVector, const Vector4 *vector, float scale) {
    __asm__ __volatile__("lqc2 vf1, 0(%5)\n"
                         "mfc1 $8, %6\n"
                         "qmtc2.ni $8, vf2\n"
                         "vmulx.xyz vf1, vf1, vf2x\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(outputVector->x), "=m"(outputVector->y), "=m"(outputVector->z), "=m"(outputVector->w)
                         : "r"(outputVector), "r"(vector), "f"(scale), "m"(*vector)
                         : "$8", "memory");
}

/* outputVector.xyz += addend.xyz (VU0 vadd.xyz); w is kept. */
static inline void sefAccumulateVector(Vector4 *outputVector, const Vector4 *addend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n"
                         "lqc2 vf2, 0(%5)\n"
                         "vadd.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(outputVector->x), "=m"(outputVector->y), "=m"(outputVector->z), "=m"(outputVector->w)
                         : "r"(outputVector), "r"(addend)
                         : "memory");
}

// outputVector.xyz += addend.xyz (VU0 vadd.xyz); the w component is stored back unchanged.
static inline void sefAddAssignVector(Vector4 *outputVector, const Vector4 *addend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n"
                         "lqc2 vf2, 0(%5)\n"
                         "vadd.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "+m"(outputVector->x), "+m"(outputVector->y), "+m"(outputVector->z), "+m"(outputVector->w)
                         : "r"(outputVector), "r"(addend)
                         : "memory");
}

// target->push.xyz -= subtrahend.xyz (VU0 vsub.xyz).
static inline void sefSubPushVector(SlotPushTarget *target, const Vector4 *subtrahend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n"
                         "lqc2 vf2, 0(%5)\n"
                         "vsub.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%4)\n"
                         : "=m"(target->push.x), "=m"(target->push.y), "=m"(target->push.z), "=m"(target->push.w)
                         : "r"(&target->push), "r"(subtrahend)
                         : "memory");
}

// Slide query for a behaviour work: tests the slot shapes (kind 0 segment, kind 1 box) that the work moves
// through and accumulates their push into pushSum; when any slot hit, out = dir + pushSum.
void x3_slideSweepSlotPush(Vector4 *out, BehaviourWork *work, Vector4 *dir) {
    AlignedVector4 slidePosition;
    union {
        AlignedVector4 vector;
        s32 words[4];
    } segmentView;
    AlignedVector4 scaledPush;
    AlignedVector4 hitPoint;
    AlignedVector4 pushSum;
    f32 boxParams[4];
    SlotEntry *slot;
    ScanEntry *shape;
    s32 slotIndex;
    s32 hitCount;
    s32 actorId;
    s32 ignoredSlotIndex;
    SteeringRecordView *subjectTypeInfo;
    u32 subjectFlags;
    f32 hitScale;
    f32 radius;
    f32 height;
    SlotOwner *targetOwner;
    SlotPushTarget *pushTarget;
    AlignedVector4 *pushSumPtr;
    AlignedVector4 *scaledPtr;

    hitCount = 0;
    pushSumPtr = &pushSum;
    memset(pushSumPtr, 0, 16);
    height = work->actorState->value14;
    radius = work->actorState->value10;
    ignoredSlotIndex = -1;
    actorId = x3_lastMoverGet();
    subjectFlags = work->bindingFlags->flags;
    subjectTypeInfo = work->runtime->steeringView;
    if ((subjectFlags & 0x40010000) != 0x40000000) {
        return;
    }
    if (subjectFlags & 0x80000000) {
        ignoredSlotIndex = ((subjectFlags & 0xFF00) >> 8) - 1;
    }
    sefAddVector(&slidePosition, (Vector4 *)work->actorState->positionBlock, dir);
    hitScale = 1.0f;
    slot = (SlotEntry *)x3_slotBindingFetch(0);
    scaledPtr = &scaledPush;
    for (slotIndex = 0; slotIndex < 128; slotIndex++, slot++) {
        if ((slot->flags & 0x10000000) == 0) {
            continue;
        }
        if ((slot->flags & 0xF) != 1) {
            continue;
        }
        if ((slot->flags & 0x10000) != 0) {
            continue;
        }
        if ((slot->flags & 0x40000000) != 0) {
            if (slotIndex < actorId) {
                if ((slot->flags & 0x500000) == 0) {
                    if ((slot->flags & 0x300000) == 0) {
                        continue;
                    }
                }
            }
            if (slotIndex == ignoredSlotIndex) {
                continue;
            }
        }
        if (slotIndex == work->packetHandle) {
            continue;
        }
        shape = slot->shape;
        if (shape->center.y + shape->value14 < slidePosition.y) {
            continue;
        }
        if (slidePosition.y + height < shape->center.y) {
            continue;
        }
        if (shape->kind == 0) {
            segmentView.vector.z = radius + shape->radius;
            if (x3_xzSegmentRangeTest(&segmentView.vector, &hitPoint, &slidePosition, &shape->center) == 0) {
                continue;
            }
        } else if (shape->kind == 1) {
            boxParams[0] = shape->radius;
            boxParams[1] = shape->value54;
            boxParams[2] = shape->value18;
            boxParams[3] = radius + shape->value1C;
            if (x3_xzBoxSegmentPush(&segmentView.vector, &hitPoint, boxParams, &slidePosition, &shape->center, radius) ==
                0) {
                continue;
            }
        } else {
            continue;
        }
        work->runtime->hitSlot = slotIndex + 1;
        if ((slot->flags & 0x40300000) != 0x40000000) {
            segmentView.words[1] = 0;
            sefAccumulateVector(pushSumPtr, &segmentView.vector);
            sefAccumulateVector(&slidePosition, &segmentView.vector);
            hitCount++;
        } else {
            targetOwner = slot->owner;
            pushTarget = targetOwner->target;
            segmentView.words[1] = 0;
            if ((slot->flags & 0x500000) != 0) {
                sefScaleVector(scaledPtr, &segmentView.vector, hitScale);
                sefAccumulateVector(pushSumPtr, scaledPtr);
                sefAccumulateVector(&slidePosition, scaledPtr);
                hitCount++;
            } else {
                if ((slot->flags & 0x80000000) != 0 && ((slot->flags & 0xFF00) >> 8) - 1 == work->packetHandle) {
                    sefScaleVector(scaledPtr, &segmentView.vector, hitScale);
                } else {
                    targetOwner->hitHandle = work->packetHandle;
                    sefScaleVector(scaledPtr, &segmentView.vector, subjectTypeInfo->scale);
                    sefAccumulateVector(pushSumPtr, scaledPtr);
                    hitCount++;
                    sefScaleVector(scaledPtr, &segmentView.vector, pushTarget->push.w);
                }
                sefSubPushVector(pushTarget, scaledPtr);
            }
        }
    }
    if (hitCount != 0) {
        sefAddVector(out, dir, pushSumPtr);
    }
    x3_lastMoverSet(work->packetHandle);
}

typedef struct RadiusEntry {
    unsigned char unk_00[0x4];
    s32 kind; /* +0x04 */
    unsigned char unk_08[0x8];
    float radius; /* +0x10 */
    unsigned char unk_14[0x8];
    float altRadius; /* +0x1C */
    Vector4 center;  /* +0x20: quadword */
} RadiusEntry;

typedef struct RadiusPair {
    unsigned char unk_00[0x9C];
    RadiusEntry *first;  /* +0x9C */
    RadiusEntry *second; /* +0xA0 */
} RadiusPair;

/* Returns 0 when position lies inside the first radius of radiusPair or inside the radius of an active
 * slot binding (kind 0: radius, kind 1: altRadius); 1 when no such overlap exists. */
s32 x3_bodyPositionClear(Vector4 *position, RadiusPair *radiusPair) {
    SlotBinding *slotBinding;
    RadiusEntry *runtimeEntry;
    float secondRadius;
    s32 slotIndex;

    secondRadius = radiusPair->second->radius;
    if (x3_isOutsideRadiusXZ(&radiusPair->first->center, position, radiusPair->first->radius + secondRadius) == 0) {
        return 0;
    }
    slotBinding = x3_slotBindingFetch(0);
    for (slotIndex = 0; slotIndex < 128; slotIndex++, slotBinding++) {
        if ((slotBinding->bindingBits & 0x10000000) == 0) {
            continue;
        }
        if ((slotBinding->bindingBits & 0xf) != 1) {
            continue;
        }
        runtimeEntry = (RadiusEntry *)slotBinding->unk_04;
        if (runtimeEntry->kind == 0) {
            if (x3_isOutsideRadiusXZ(&runtimeEntry->center, position, runtimeEntry->radius + secondRadius) == 0) {
                return 0;
            }
        } else if (runtimeEntry->kind == 1) {
            if (x3_isOutsideRadiusXZ(&runtimeEntry->center, position, runtimeEntry->altRadius + secondRadius) == 0) {
                return 0;
            }
        }
    }
    return 1;
}

typedef struct SweepSource {
    unsigned char unk_00[0x10];
    Vector4 vector10; /* +0x10: quadword */
    unsigned char unk_20[0x4];
    float extent; /* +0x24 */
} SweepSource;

typedef struct SweepTarget {
    unsigned char unk_00[0x10];
    float radius; /* +0x10 */
    unsigned char unk_14[0xC];
    Vector4 positionBlock; /* +0x20: quadword */
} SweepTarget;

typedef struct SweepBlock {
    Vector4 position; /* +0x00: written on every path */
    unsigned char unk_10[0x20];
    Vector4 offset; /* +0x30 */
    unsigned char unk_40[0x40];
    SweepSource *source; /* +0x80 */
    unsigned char unk_84[0x1C];
    SweepTarget *target; /* +0xA0 */
} SweepBlock;

/* Writes sweepBlock->position from the source and target vectors and sweepBlock->offset (VU0 blocks). When
 * the radius gap is not positive it copies sweepBlock->offset itself. */
void x3_behaviourClampToArea(SweepBlock *sweepBlock) {
    AlignedVector4 scratch;
    SweepSource *source;
    SweepTarget *target;
    Vector4 *offset;
    Vector4 *sourceVector;
    Vector4 *targetVector;
    Vector4 *copySource;
    float distance;

    source = sweepBlock->source;
    target = sweepBlock->target;
    offset = &sweepBlock->offset;
    sourceVector = &source->vector10;
    targetVector = &target->positionBlock;
    copySource = &sweepBlock->offset;
    distance = source->extent - target->radius;
    scratch.z = distance;
    if (distance <= 0.0f) {
        __asm__ __volatile__("lqc2 vf1, 0(%0)"
                             :
                             : "r"(copySource), "m"(copySource->x), "m"(copySource->y), "m"(copySource->z),
                               "m"(copySource->w)
                             : "memory");
        __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(&sweepBlock->position) : "memory");
    } else {
        __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(&scratch) : "memory");
        __asm__ __volatile__("lqc2 vf1, 0(%0)" : : "r"(targetVector) : "memory");
        __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(offset) : "memory");
        __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(sourceVector) : "memory");
        __asm__ __volatile__("vadd.xyzw vf11, vf1, vf2" : : : "memory");
        __asm__ __volatile__("vmul.xyz vf21, vf20, vf20" : : : "memory");
        __asm__ __volatile__("vsub.xyz vf12, vf11, vf3" : : : "memory");
        __asm__ __volatile__("vmul.xyz vf13, vf12, vf12" : : : "memory");
        __asm__ __volatile__("vaddz.x vf13, vf13, vf13z" : : : "memory");
        __asm__ __volatile__("vaddx.x vf20, vf0, vf13x" : : : "memory");
        __asm__ __volatile__("vaddz.y vf20, vf0, vf21z" : : : "memory");
        __asm__ __volatile__("sqc2 vf20, 0(%0)" : : "r"(&scratch) : "memory");
        if (scratch.y < scratch.x) {
            __asm__ __volatile__("vsqrt Q, vf13x" : : : "memory");
            __asm__ __volatile__("vwaitq" : : : "memory");
            __asm__ __volatile__("vaddq.z vf13, vf0, Q" : : : "memory");
            __asm__ __volatile__("vdiv Q, vf0w, vf13z" : : : "memory");
            __asm__ __volatile__("vwaitq" : : : "memory");
            __asm__ __volatile__("vmulq.xyz vf3, vf12, Q" : : : "memory");
            __asm__ __volatile__("vsub.xyz vf14, vf20, vf13" : : : "memory");
            __asm__ __volatile__("vmulz.xyz vf4, vf3, vf14z" : : : "memory");
            __asm__ __volatile__("vadd.xyz vf4, vf4, vf2" : : : "memory");
            __asm__ __volatile__("sqc2 vf4, 0(%0)" : : "r"(&sweepBlock->position) : "memory");
        } else {
            __asm__ __volatile__("sqc2 vf2, 0(%0)" : : "r"(&sweepBlock->position) : "memory");
        }
    }
}

f32 x3_MMathCalcLength(const Vector4 *vector);
void x3_MMathNormalizeVector2(Vector4 *destination, const Vector4 *source);
float dptofp(double value);

/* Writes slideDisplacement only when the dot product of the unit direction with offset (x and z) is
 * negative. The scale is |dot| - 0.2 through dptofp, clamped to [0.2, 0.8]. */
void x3_slideDisplacementGet(Vector4 *slideDisplacement, const Vector4 *direction, const Vector4 *offset) {
    Vector4 unitDirection;
    Vector4 scaledOffset;
    f32 directionLength;
    double dotMagnitude;
    f32 dot;
    f32 productX;
    f32 productZ;
    f32 unitX;

    directionLength = x3_MMathCalcLength(direction);
    x3_MMathNormalizeVector2(&unitDirection, direction);
    unitX = unitDirection.x;
    productX = unitX * offset->x;
    productZ = unitDirection.z * offset->z;
    dot = productX + productZ;
    if (dot < 0.0f) {
        dotMagnitude = dot;
        if (dotMagnitude < 0.0) {
            dotMagnitude = 0.0 - dotMagnitude;
        }
        dot = dptofp(dotMagnitude - 0.2f);
        if (0.8f < dot) {
            dot = 0.8f;
        }
        if (dot < 0.2f) {
            dot = 0.2f;
        }
        __asm__ __volatile__("lqc2 vf1, 0(%1)\n\t"
                             "mfc1 $8, %3\n\t"
                             "qmtc2 $8, vf2\n\t"
                             "vmulx.xyz vf1, vf1, vf2x\n\t"
                             "sqc2 vf1, 0(%2)\n\t"
                             "lqc2 vf1, 0(%2)\n\t"
                             "lqc2 vf2, 0(%0)\n\t"
                             "vadd.xyz vf1, vf1, vf2\n\t"
                             "sqc2 vf1, 0(%0)\n\t"
                             :
                             : "r"(&unitDirection), "r"(offset), "r"(&scaledOffset), "f"(dot)
                             : "$8", "memory");
        x3_MMathNormalizeVector2(&unitDirection, &unitDirection);
        __asm__ __volatile__("lqc2 vf1, 0(%5)\n\t"
                             "mfc1 $8, %6\n\t"
                             "qmtc2 $8, vf2\n\t"
                             "vmulx.xyz vf1, vf1, vf2x\n\t"
                             "sqc2 vf1, 0(%4)\n\t"
                             : "=m"(slideDisplacement->x), "=m"(slideDisplacement->y), "=m"(slideDisplacement->z),
                               "=m"(slideDisplacement->w)
                             : "r"(slideDisplacement), "r"(&unitDirection), "f"(directionLength)
                             : "$8", "memory");
    }
}

typedef struct ActorColliderTable {
    unsigned char unmodeled_00[0x4];
    Vector4 *points; /* +0x04 */
} ActorColliderTable;

typedef struct ActorSlideState {
    unsigned char unmodeled_00[0x10];
    f32 radius; /* +0x10 */
    f32 height; /* +0x14 */
    unsigned char unmodeled_18[0x20 - 0x18];
    Vector4 position; /* +0x20 */
    unsigned char unmodeled_30[0x54 - 0x30];
    f32 yaw; /* +0x54 */
    unsigned char unmodeled_58[0x6AC - 0x58];
    u32 slideSegments; /* +0x6AC: high half and low half index the collider points */
    unsigned char unmodeled_6B0[0x6BC - 0x6B0];
    ActorColliderTable *colliderTable; /* +0x6BC */
    unsigned char unmodeled_6C0[0x4];
    u32 mapFlags; /* +0x6C4 */
} ActorSlideState;

typedef struct SlideProbeHit {
    ScanEntry *entry; /* +0x00 */
    f32 localX;       /* +0x04 */
    f32 localZ;       /* +0x08 */
} SlideProbeHit;

void x3_projectPointOntoSegment(Vector4 *projected, Vector4 *segmentEndpointA, Vector4 *segmentEndpointB, Vector4 *point);
s32 x3_fieldAiTalkRunning(void);
s32 x3_elevatorTestBox(s32 elevatorIndex);
void x3_elevatorBoxPush(s32, Vector4 *, Vector4 *, ActorSlideState *);
float x3_xglSin(float angle);
float x3_xglCos(float angle);

// outputVector.xyz += addend.xyz (VU0 vadd.xyz), same operation as sefAddAssignVector with a separate output spelling.
static inline void sefAddSlideSumVector(Vector4 *outputVector, const Vector4 *addend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n"
                         "lqc2 vf2, 0(%5)\n"
                         "vadd.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%6)\n"
                         : "=m"(outputVector->x), "=m"(outputVector->y), "=m"(outputVector->z), "=m"(outputVector->w)
                         : "r"(outputVector), "r"(addend), "r"(outputVector)
                         : "memory");
}

/* Resolves actor movement dir against active slot bindings: accumulates slide and push displacements,
 * pushes slot targets back, routePoints the first non-slide hit, clamps out to the length of dir, and applies
 * map-flag adjustment (elevatorBoxPush). Returns 1 when at least one collision occurred. */
s32 x3_actorSlideMove(Vector4 *out, ActorSlideState *actor, Vector4 *dir, SlideProbeHit *hit) {
    AlignedVector4 slidePosition;
    union {
        AlignedVector4 vector;
        s32 words[4];
    } segment;
    AlignedVector4 scaledPush;
    AlignedVector4 hitPoint;
    AlignedVector4 pushSum;
    AlignedVector4 slideSum;
    union {
        AlignedVector4 vector;
        s32 words[4];
    } slideDir;
    f32 boxParams[4];
    union {
        s32 value;
        f32 floatValue;
    } scanCursor;
    union {
        s32 value;
        f32 floatValue;
    } scanKind;
    s32 hitCount;
    s32 hasSlide;
    ScanEntry *hitEntry;
    SlotOwner *owner;
    SlotPushTarget *target;
    SlotOwner *slideOwner;
    SlotPushTarget *slideTarget;
    u32 slidePointPair;
    f32 scale;
    f32 radius;
    f32 height;
    f32 pushDot;
    f32 dirLength;
    f32 outLength;
    u32 mapFlags;
    s32 elevatorIndex;

    memset(&pushSum, 0, 16);
    /* kept: the self store decides the sched1 order around the memset. */
    {
        f32 pushKeep = pushSum.x;
        pushSum.x = pushKeep;
    }
    memset(&slideSum, 0, 16);
    scanCursor.value = 0;
    hitCount = 0;
    scanKind.value = 0;
    hasSlide = 0;
    height = actor->height;
    radius = actor->radius;
    sefAddVector(&slidePosition, &actor->position, dir);
    hit->entry = 0;
    slidePointPair = actor->slideSegments;
    if (slidePointPair != 0) {
        if (actor->colliderTable != 0) {
            x3_projectPointOntoSegment(&slideDir.vector, &actor->colliderTable->points[slidePointPair & 0xFFFF],
                                    &actor->colliderTable->points[slidePointPair >> 16], &actor->position);
            slideDir.words[1] = 0;
            sefSubVector(&slideDir.vector, &actor->position, &slideDir.vector);
            hasSlide = 1;
            x3_MMathNormalizeVector2(&slideDir.vector, &slideDir.vector);
        }
    }
    scale = 1.0f;
    while ((hitEntry = (ScanEntry *)x3_slotBodyScanNext(&scanCursor.value, &scanKind.value)) != 0) {
        if (hitEntry->center.y + hitEntry->value14 < slidePosition.y) {
            continue;
        }
        if (slidePosition.y + height < hitEntry->center.y) {
            continue;
        }
        if (hitEntry->kind == 0) {
            segment.vector.z = radius + hitEntry->radius;
            if (x3_xzSegmentRangeTest(&segment.vector, &hitPoint, &slidePosition, &hitEntry->center) == 0) {
                continue;
            }
        } else if (hitEntry->kind == 1) {
            boxParams[0] = hitEntry->radius;
            boxParams[1] = hitEntry->value54;
            boxParams[2] = hitEntry->value18;
            boxParams[3] = radius + hitEntry->value1C;
            if (x3_xzBoxSegmentPush(&segment.vector, &hitPoint, boxParams, &slidePosition, &hitEntry->center, radius) ==
                0) {
                continue;
            }
        } else {
            continue;
        }
        if (scanKind.value == 0) {
            segment.words[1] = 0;
            if (hasSlide != 0) {
                x3_slideDisplacementGet(&segment.vector, &segment.vector, &slideDir.vector);
            }
            sefAddSlideSumVector(&slideSum, &segment.vector);
            sefAddAssignVector(&slidePosition, &segment.vector);
            hitCount++;
        } else if (scanKind.value == 2) {
            slideOwner = (SlotOwner *)x3_slotBindingFetch(scanCursor.value - 1)->runtime;
            slideTarget = slideOwner->target;
            if (slideTarget != 0) {
                segment.words[1] = 0;
                if (hasSlide != 0) {
                    x3_slideDisplacementGet(&segment.vector, &segment.vector, &slideDir.vector);
                }
                sefAddSlideSumVector(&slideSum, &segment.vector);
                sefAddAssignVector(&slidePosition, &segment.vector);
                hitCount++;
            }
        } else {
            owner = (SlotOwner *)x3_slotBindingFetch(scanCursor.value - 1)->runtime;
            target = owner->target;
            if (target != 0) {
                segment.words[1] = 0;
                if (scanKind.value == 3) {
                    sefScaleVector(&scaledPush, &segment.vector, scale);
                    sefSubPushVector(target, &scaledPush);
                } else {
                    if (x3_fieldAiTalkRunning() == 0) {
                        sefScaleVector(&scaledPush, &segment.vector, target->push.w);
                        sefAddAssignVector(&pushSum, &scaledPush);
                        sefAddAssignVector(&slidePosition, &scaledPush);
                        hitCount++;
                    }
                    sefScaleVector(&scaledPush, &segment.vector, scale - target->push.w);
                    sefSubPushVector(target, &scaledPush);
                }
                owner->hitHandle = 1000;
            }
        }
        if (hit->entry == 0) {
            if (scanKind.value != 0) {
                hit->entry = hitEntry;
                hit->localX = -hitPoint.x * x3_xglSin(actor->yaw) + -hitPoint.z * x3_xglCos(actor->yaw);
                hit->localZ = hitPoint.x * x3_xglSin(hitEntry->value54) + hitPoint.z * x3_xglCos(hitEntry->value54);
            }
        }
    }
    if (hitCount != 0) {
        pushDot = dir->x * pushSum.x + dir->z * pushSum.z;
        dirLength = x3_MMathCalcLength(dir);
        if (pushDot < 0.0f) {
            Vu0SefAddVectorXYZ(out, dir, &pushSum);
            sefAddAssignVector(out, &slideSum);
        } else {
            Vu0SefAddVectorXYZ(out, dir, &slideSum);
        }
        outLength = x3_MMathCalcLength(out);
        if (dirLength != 0.0f) {
            if (dirLength < outLength) {
                x3_MMathNormalizeVector2(&segment.vector, out);
                sefScaleVector(out, &segment.vector, dirLength);
            }
        }
    }
    mapFlags = actor->mapFlags;
    if ((mapFlags & 0xFFFFFF00) == 0x200) {
        elevatorIndex = mapFlags & 0xF;
        if (x3_elevatorTestBox(elevatorIndex) != 0) {
            x3_elevatorBoxPush(elevatorIndex, out, out, actor);
        }
    }
    return hitCount != 0;
}

s32 x3_warningOffFramesGet();

/* Noticing state from the sense record (section 5) of the slot: 0 when there is none, 2 or 4 when the character senses
 * the player, 1 or 3 while it does not (flag 0x02000000 selects the 1/2 pair, which also needs the warning counter to
 * be zero). */
s32 x3_npcNoticeState(BehaviourWork *work) {
    SectionRecordHead *senseRecord;

    if ((work->bindingFlags->flags & 0x02000000) != 0) {
        if (x3_warningOffFramesGet() == 0) {
            senseRecord = work->runtime->senseRecord;
            work->cachedMotionRecord = senseRecord;
            if (senseRecord == 0) {
                return 0;
            }
            if (senseRecord->doneFlag == 1) {
                return 2;
            }
        }
        return 1;
    }
    senseRecord = work->runtime->senseRecord;
    work->cachedMotionRecord = senseRecord;
    if (senseRecord == 0) {
        return 0;
    }
    if (senseRecord->doneFlag == 1) {
        return 4;
    }
    return 3;
}

/* Stores runtime->motionRecord in work->cachedMotionRecord; returns 1 when that motion record's doneFlag is 1 (the
 * motion finished). */
s32 x3_npcMotionDone(BehaviourWork *work) {
    SectionRecordHead *motionRecord;

    motionRecord = work->runtime->motionRecord;
    work->cachedMotionRecord = motionRecord;
    return motionRecord->doneFlag == 1;
}

u32 x3_xglSRand(void);

/* Sets the range of work: with flag 0x02000000 a random pick (start 4 with end behaviour->secondPause, or
 * start 0 with end behaviour->firstPause); otherwise start 0 with end behaviour->secondPause. An end of -1 is resolved
 * by actorMotionLength. */
void x3_npcPickPauseFrames(BehaviourWork *work) {
    if ((work->bindingFlags->flags & 0x02000000) != 0) {
        if ((u16)(x3_xglSRand() & 1) != 0) {
            work->rangeStart = 4;
            work->rangeEnd = work->behaviour->secondPause;
        } else {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
        }
    } else {
        work->rangeStart = 0;
        work->rangeEnd = work->behaviour->secondPause;
    }
    if (work->rangeEnd == -1) {
        work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, work->rangeStart);
    }
}

s32 x3_isOutsideRadius3D(void *, void *, f32);

/* Returns 1 when the player is outside behaviour->giveUpDistance (3D) or the warning counter (warningOffFramesGet) is
 * nonzero, i.e. the chase ends; otherwise 0. */
s32 x3_npcChaseShouldEnd(BehaviourWork *work) {
    s32 needsUpdate;

    if ((x3_isOutsideRadius3D(work->targetActor->positionBlock, work->actorState->positionBlock,
                           work->behaviour->giveUpDistance) != 0) ||
        (needsUpdate = x3_warningOffFramesGet(), (needsUpdate != 0))) {
        needsUpdate = 1;
    }
    return needsUpdate;
}

void x3_slotRecordOpen();
void x3_slotRecordPutFloat(f32);
void x3_slotRecordFlushNoop();
void x3_vectorRandomOffsetXZ(void *, f32, void *);

/* difference.xyz = minuend.xyz - subtrahend.xyz (VU0 vsub.xyz); w is minuend.w. */
static inline void subtractVectorXYZ(AlignedVector4 *difference, const AlignedVector4 *minuend,
                                     const DoublewordAlignedVector4 *subtrahend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n"
                         "lqc2 vf2, 0(%5)\n"
                         "vsub.xyz vf1, vf1, vf2\n"
                         "sqc2 vf1, 0(%6)\n"
                         : "=m"(difference->x), "=m"(difference->y), "=m"(difference->z), "=m"(difference->w)
                         : "r"(minuend), "r"(subtrahend), "r"(difference));
}

void x3_slotRecordOpenAt();
void x3_slotRecordAppendSubBlock(void *);

/* Steps a probe point up to 10 times toward the block behaviour (UnduCheck, bodyPositionClear checks), then
 * writes the work record through slotRecordOpenAt and slotRecordPutFloat. */
void x3_behaviourWriteRandomPointStep(BehaviourWork *work) {
    AlignedVector4 probePosition;
    BehaviourRecord *behaviour;
    s32 savedProbeState;
    s32 probeCount;
    s32 probeResult;
    BindingFlagsBlock *bindingFlags;
    s32 flagWord;

    work->value50 = (work->behaviour->territoryRadius - work->actorState->value10) * 0.99f;
    work->actorValue6BC = work->actorState->value6BC;
    work->probeState = 0;
    x3_UnduCheck(&work->behaviour->vector10, 0, &work->probeState);
    probeCount = 0;
    do {
        savedProbeState = work->probeState;
        x3_vectorRandomOffsetXZ(&probePosition, work->value50, &work->behaviour->vector10);
        behaviour = work->behaviour;
        subtractVectorXYZ(&work->vector20, &probePosition, &behaviour->vector10);
        probePosition = behaviour->vector10;
        probeCount++;
        x3_UnduCheck(&probePosition, (s32)&work->vector20, &work->probeState);
        work->probeState = savedProbeState;
        probeResult = x3_bodyPositionClear(&probePosition, work);
        if (probeResult != 0) {
            break;
        }
    } while (probeCount < 10);

    x3_slotRecordOpen(work->packetHandle, 0, 0, 2);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 26);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(&probePosition);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordFlushNoop();

    bindingFlags = work->bindingFlags;
    flagWord = (bindingFlags->flags & 0x7fffffff) | 0x40000000;
    bindingFlags->flags = flagWord;
    if (flagWord & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 18);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 14);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 19);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 29);
    x3_slotRecordFlushNoop();
}

void x3_slotRecordPutWord();

/* Writes a block record (type 2): the sub-block pair, value5C, behaviour value60 and value64, then the position when
 * flag 0x02000000 is set. Sets flag bit 30 and clears bit 31. */
void x3_behaviourWriteArcStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 2);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x1C);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(work->behaviour->subBlock);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordPutFloat(work->behaviour->value60);
    x3_slotRecordPutWord(work->behaviour->value64);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = (streamFlagWord->flags & 0x7FFFFFFF) | 0x40000000;
    streamFlagWord->flags = updatedFlags;
    if (updatedFlags & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

void x3_slotRecordPutHalfword(s16);

/* Writes a state record: type 6 when recordFormat is 1000, otherwise type 5 with recordFormat as a halfword. Then sets
 * flag bit 30 and clears bit 31. */
void x3_behaviourWriteFollowSlotStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;
    s32 packetHandle;

    packetHandle = work->packetHandle;
    if (work->recordFormat == 0x3E8) {
        x3_slotRecordOpen(packetHandle, 0, 0, 6);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpen(packetHandle, 0, 0, 5);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordPutHalfword(work->recordFormat);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x18);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = (streamFlagWord->flags & 0x7FFFFFFF) | 0x40000000;
    streamFlagWord->flags = updatedFlags;
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0xC);
    x3_slotRecordPutWord(work->recordFormat);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

/* Writes a range record (type 1): the position when flag 0x02000000 is set, then rangeStart and rangeEnd as halfwords.
 * Clears flag bits 30 and 31, then runs UnduCheck on the actor position block. */
void x3_behaviourWriteStandRangeStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;
    ActorBodyView *actorState;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 1);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x16);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = streamFlagWord->flags & 0x3FFFFFFF;
    streamFlagWord->flags = updatedFlags;
    if (updatedFlags & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x14);
    x3_slotRecordPutHalfword(work->rangeStart);
    x3_slotRecordPutHalfword(work->rangeEnd);
    x3_slotRecordPutHalfword(0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
    actorState = work->actorState;
    x3_UnduCheck(actorState->positionBlock, 0, actorState->collision);
}

/* Writes a mode record (type 1): the position when flag 0x02000000 is set, a field 3 payload (value60 and word 1000 for
 * recordFormat 1, otherwise value50 and value60), then rangeStart and rangeEnd as halfwords. Clears flag bits 30 and
 * 31, then runs UnduCheck on the actor position block. */
void x3_behaviourWriteStandFaceStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;
    s32 packetHandle;
    ActorBodyView *actorState;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 1);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x16);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = streamFlagWord->flags & 0x3FFFFFFF;
    streamFlagWord->flags = updatedFlags;
    if (updatedFlags & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    packetHandle = work->packetHandle;
    if (work->recordFormat == 1) {
        x3_slotRecordOpenAt(packetHandle, 0, 3, 0xF);
        x3_slotRecordPutFloat(work->value60);
        x3_slotRecordPutWord(0x3E8);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(packetHandle, 0, 3, 0x11);
        x3_slotRecordPutFloat(work->value50);
        x3_slotRecordPutFloat(work->value60);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x14);
    x3_slotRecordPutHalfword(work->rangeStart);
    x3_slotRecordPutHalfword(work->rangeEnd);
    x3_slotRecordPutHalfword(0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
    actorState = work->actorState;
    x3_UnduCheck(actorState->positionBlock, 0, actorState->collision);
}

/* Writes a simple record (type 1): value5C, the position when flag 0x02000000 is set, then rangeStart and rangeEnd as
 * halfwords. Sets flag bit 30 and clears bit 31. */
void x3_behaviourWriteStepToPointStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 1);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x17);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = (streamFlagWord->flags & 0x7FFFFFFF) | 0x40000000;
    streamFlagWord->flags = updatedFlags;
    if (updatedFlags & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x15);
    x3_slotRecordPutHalfword(work->rangeStart);
    x3_slotRecordPutHalfword(work->rangeEnd);
    x3_slotRecordPutHalfword(0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

/* Writes a minimal record (type 2): value5C and the position unconditionally. Clears flag bits 30 and 31. */
void x3_behaviourWriteGoToPointStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 2);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x1B);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(work);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    streamFlagWord->flags &= 0x3FFFFFFF;
    x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
    x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
    x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
    x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

/* Writes the record of a behaviour work (second variant). Its flag word gets bit 30 set and bit 31 cleared. */
void x3_behaviourWriteFollowAgentStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;

    x3_slotRecordOpen(work->packetHandle, 0, 0, 4);
    x3_slotRecordAppendSubBlock(work);
    x3_slotRecordPutFloat(work->actorState->value10);
    x3_slotRecordPutWord(0);
    x3_slotRecordPutWord(0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x18);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = (streamFlagWord->flags & 0x7FFFFFFF) | 0x40000000;
    streamFlagWord->flags = updatedFlags;
    if (updatedFlags & 0x02000000) {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0x12);
        x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
        x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
    x3_slotRecordFlushNoop();
    work->value04 = work->value04 + work->actorState->value14;
    work->value0C = 1.0f;
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0xB);
    x3_slotRecordAppendSubBlock(work);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

typedef struct HalfwordView {
    s16 value;
} HalfwordView;

/* Writes the record of a behaviour work (third variant). behaviour->value58 == 1000 selects the first record header;
 * both paths share the tail that sets flag bit 30 and clears bit 31. */
void x3_behaviourWriteFollowAtDistanceStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 updatedFlags;

    if (work->behaviour->value58 == 1000) {
        x3_slotRecordOpen(work->packetHandle, 0, 0, 6);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordPutWord(0);
        x3_slotRecordPutWord(0);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpen(work->packetHandle, 0, 0, 5);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordPutHalfword(((HalfwordView *)&work->behaviour->value58)->value);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x19);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordPutFloat(work->behaviour->value50);
    x3_slotRecordPutFloat(work->behaviour->value54);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    updatedFlags = (streamFlagWord->flags & 0x7FFFFFFF) | 0x40000000;
    streamFlagWord->flags = updatedFlags;
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0x10);
    x3_slotRecordPutFloat(0.1f);
    x3_slotRecordPutWord(work->behaviour->value58);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0xC);
    x3_slotRecordPutWord(work->behaviour->value58);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
    x3_slotRecordFlushNoop();
}

/* Writes the record of a behaviour work (fourth variant). Its flag word gets bits 30 and 31 set and its record
 * counter (bits 8..15) advanced; behaviour->value58 == 1000 resets the counter to 0. */
void x3_behaviourWriteOrbitStep(BehaviourWork *work) {
    BindingFlagsBlock *streamFlagWord;
    s32 recordCounter;

    if (work->behaviour->value58 == 1000) {
        x3_slotRecordOpen(work->packetHandle, 0, 0, 9);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordPutHalfword(0);
        x3_slotRecordPutHalfword(work->behaviour->value5C);
        x3_slotRecordPutHalfword(work->behaviour->value5E);
        x3_slotRecordPutHalfword(work->behaviour->value60Half);
        x3_slotRecordPutFloat(work->behaviour->value64Float);
        x3_slotRecordFlushNoop();
    } else {
        x3_slotRecordOpen(work->packetHandle, 0, 0, 8);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(work->actorState->value10);
        x3_slotRecordPutHalfword(work->behaviour->value58);
        x3_slotRecordPutHalfword(work->behaviour->value5C);
        x3_slotRecordPutHalfword(work->behaviour->value5E);
        x3_slotRecordPutHalfword(work->behaviour->value60Half);
        x3_slotRecordPutFloat(work->behaviour->value64Float);
        x3_slotRecordFlushNoop();
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 1, 25);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordAppendSubBlock(0);
    x3_slotRecordPutFloat(work->value5C);
    x3_slotRecordPutFloat(work->behaviour->value50);
    x3_slotRecordPutFloat(work->behaviour->value54);
    x3_slotRecordFlushNoop();
    streamFlagWord = work->bindingFlags;
    streamFlagWord->flags |= 0xC0000000;
    recordCounter = work->behaviour->value58;
    if (recordCounter == 1000) {
        streamFlagWord->flags = streamFlagWord->flags & 0xFFFF00FF;
    } else {
        recordCounter = recordCounter + 1;
        streamFlagWord->flags = (streamFlagWord->flags & 0xFFFF00FF) + ((recordCounter & 0xFF) << 8);
    }
    x3_slotRecordOpenAt(work->packetHandle, 0, 3, 14);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 4, 12);
    x3_slotRecordPutWord(work->behaviour->value58);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 2, 19);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
    x3_slotRecordFlushNoop();
    x3_slotRecordOpenAt(work->packetHandle, 0, 6, 29);
    x3_slotRecordFlushNoop();
}

BehaviourWork *x3_fieldAiWorkBlockGet(void);
RecordDoneView *x3_fieldAiCurrentRecordGet(void);
void x3_walkMeshRandomTriangleCentroid(void *, void *);

/* Request handler: a four-state machine on request->state: 0 writes the first record and moves to 1; 1 waits
 * for runtime->steeringRecord to be ready, then moves to 2; 2 writes the second record and moves to 3; 3 waits for
 * the load again and returns to 0. */
void x3_npcBehaviourRoundTrip(void) {
    BehaviourWork *work;
    RecordDoneView *request;

    work = x3_fieldAiWorkBlockGet();
    request = x3_fieldAiCurrentRecordGet();
    work->request = request;
    if (request->state == 0) {
        DoublewordAlignedVector4 recordBlock = {-18.71f, 0.0f, 0.29f, 1.0f};

        request->state = 1;
        x3_walkMeshRandomTriangleCentroid(&recordBlock, work->actorState->value6BC);
        x3_slotRecordOpen(work->packetHandle, 0, 0, 4);
        x3_slotRecordAppendSubBlock(&recordBlock);
        x3_slotRecordPutFloat(1.8f);
        x3_slotRecordPutWord(0);
        x3_slotRecordPutWord(0);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x18);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(0.03f);
        x3_slotRecordFlushNoop();
        work->bindingFlags->flags = (work->bindingFlags->flags & 0x7FFFFFFF) | 0x40000000;
        x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0xB);
        x3_slotRecordAppendSubBlock(&recordBlock);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
        x3_slotRecordFlushNoop();
        (work->bindingFlags)->doneFlag |= 1;
    } else if (request->state == 1) {
        work->cachedMotionRecord = work->runtime->steeringRecord;
        if (work->cachedMotionRecord->doneFlag == 1) {
            request->state = 2;
        }
        return;
    } else if (request->state == 2) {
        request->state = 3;
        x3_slotRecordOpen(work->packetHandle, 0, 0, 6);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(1.8f);
        x3_slotRecordPutWord(0);
        x3_slotRecordPutWord(0);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 1, 0x18);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordAppendSubBlock(0);
        x3_slotRecordPutFloat(0.03f);
        x3_slotRecordFlushNoop();
        work->bindingFlags->flags = (work->bindingFlags->flags & 0x7FFFFFFF) | 0x40000000;
        x3_slotRecordOpenAt(work->packetHandle, 0, 3, 0xE);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 4, 0xC);
        x3_slotRecordPutWord(0x3E8);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 2, 0x13);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 5, 0);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(work->packetHandle, 0, 6, 0x1D);
        x3_slotRecordFlushNoop();
        (work->bindingFlags)->doneFlag |= 1;
    } else if (request->state == 3) {
        work->cachedMotionRecord = work->runtime->steeringRecord;
        if (work->cachedMotionRecord->doneFlag == 1) {
            request->state = 0;
        }
        return;
    }
}

void x3_npcRaiseWarning(BehaviourRecord *behaviour);

/* Behaviour program: a state machine on work->behaviour->state (0..4) that writes the record routePoints and
 * sets the doneFlag bit of the flag word; state 4 waits for the cached load and returns to 0. */
void x3_npcBehaviourWander(void) {
    BehaviourWork *work;
    s32 loadStatus;

    work = x3_fieldAiWorkBlockGet();
    switch (work->behaviour->state) {
    case 0:
        work->value5C = work->behaviour->walkSpeed;
        x3_behaviourWriteRandomPointStep(work);
        work->behaviour->state = 1;
        work->behaviour->stepCount = 0;
        (work->bindingFlags)->doneFlag |= 1;
        return;
    case 1:
        loadStatus = x3_npcNoticeState(work);
        if (loadStatus == 2) {
            work->rangeStart = 3;
            work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
            work->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            (work->bindingFlags)->doneFlag |= 1;
            work->behaviour->state = loadStatus;
            return;
        }
        work->cachedMotionRecord = work->runtime->steeringRecord;
        if (work->cachedMotionRecord->doneFlag != 1) {
            return;
        }
        work->behaviour->stepCount = work->behaviour->stepCount + 1;
        if (work->behaviour->stepCount >= work->behaviour->legsPerPause) {
            x3_npcPickPauseFrames(work);
            work->value5C = work->behaviour->runSpeed;
            x3_behaviourWriteStepToPointStep(work);
            (work->bindingFlags)->doneFlag |= 1;
            work->behaviour->state = 4;
            work->behaviour->stepCount = 0;
            return;
        }
        work->value5C = work->behaviour->walkSpeed;
        x3_behaviourWriteRandomPointStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        return;
    case 2:
        if (x3_npcMotionDone(work) == 0) {
            return;
        }
        work->recordFormat = 1000;
        work->value5C = work->behaviour->runSpeed;
        x3_behaviourWriteFollowSlotStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 3;
        return;
    case 3:
        x3_npcRaiseWarning(work->behaviour);
        if (x3_npcChaseShouldEnd(work) == 0) {
            return;
        }
        work->rangeStart = 0;
        work->rangeEnd = work->behaviour->firstPause;
        x3_behaviourWriteStandRangeStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 4;
        return;
    case 4:
        if (x3_npcMotionDone(work) == 0) {
            return;
        }
        work->behaviour->state = 0;
        work->behaviour->stepCount = 0;
        return;
    default: return;
    }
}

s32 x3_isPointInsideRotatedEllipse(unsigned char *positionBlock, void *subBlock, f32 value60);
void x3_positionOnRotatedEllipse(BehaviourWork *work, unsigned char *positionBlock, void *subBlock, f32 value60);

/* Behaviour program: a state machine on behaviour->state (0..5) that writes one record per step
 * and returns to state 0 when the work is done. */
void x3_npcBehaviourEllipse(void) {
    BehaviourWork *work;
    BehaviourRecord *behaviour;
    s32 loadStatus;
    work = x3_fieldAiWorkBlockGet();
    behaviour = work->behaviour;
    switch (behaviour->state) {
    case 0:
        work->value5C = behaviour->walkSpeed;
        x3_behaviourWriteArcStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 1;
        return;
    case 1:
        loadStatus = x3_npcNoticeState(work);
        if (loadStatus != 2) {
            return;
        }
        work->rangeStart = 3;
        work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
        work->recordFormat = 1;
        x3_behaviourWriteStandFaceStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = loadStatus;
        return;
    case 2:
        if (x3_npcMotionDone(work) == 0) {
            return;
        }
        work->recordFormat = 0x3E8;
        work->value5C = work->behaviour->runSpeed;
        x3_behaviourWriteFollowSlotStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 3;
        return;
    case 3:
        x3_npcRaiseWarning(behaviour);
        if (x3_npcChaseShouldEnd(work) == 0) {
            return;
        }
        work->rangeStart = 0;
        work->rangeEnd = work->behaviour->firstPause;
        x3_behaviourWriteStandRangeStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 4;
        return;
    case 4:
        if (x3_npcMotionDone(work) == 0) {
            return;
        }
        x3_positionOnRotatedEllipse(work, work->actorState->positionBlock, &work->behaviour->value50,
                                 work->behaviour->value60);
        work->value5C = work->behaviour->walkSpeed;
        x3_behaviourWriteFollowAgentStep(work);
        (work->bindingFlags)->doneFlag |= 1;
        work->behaviour->state = 5;
        return;
    case 5:
        if (x3_npcNoticeState(work) == 2) {
            work->recordFormat = 0x3E8;
            work->value5C = work->behaviour->runSpeed;
            x3_behaviourWriteFollowSlotStep(work);
            (work->bindingFlags)->doneFlag |= 1;
            work->behaviour->state = 3;
        } else {
            if (x3_isPointInsideRotatedEllipse(work->actorState->positionBlock, &work->behaviour->value50,
                                            work->behaviour->value60) != 0 ||
                (work->cachedMotionRecord = work->runtime->steeringRecord, work->cachedMotionRecord->doneFlag == 1)) {
                work->behaviour->state = 0;
            }
        }
        return;
    default: return;
    }
}

/* kept apart: +0x1C is senseRecord here, steeringRecord in SlotBehaviourView */
typedef struct FollowRuntimeView {
    unsigned char unk_00[0x1C];
    SectionRecordHead *senseRecord; /* +0x1C */
    unsigned char unk_20[0x4];
    SectionRecordHead *motionRecord; /* +0x24 */
} FollowRuntimeView;

/* kept apart: record head (VectorBlock16) at +0x10 and its record-machine fields differ from BehaviourRecord */
/* kept apart: record head at +0x00 and record table fields differ from BehaviourWork */
/* Behaviour program (record writer) on behaviour->state (0..8 and 12): writes the range, mode and state routePoints as
 * the load and cache checks of each state allow. */
void x3_npcBehaviourStand(void) {
    BehaviourWork *work;

    work = x3_fieldAiWorkBlockGet();
    switch (work->behaviour->state) {
    case 0:
        work->rangeStart = 0;
        work->rangeEnd = work->behaviour->firstPause;
        x3_behaviourWriteStandRangeStep(work);
        work->bindingFlags->doneFlag |= 1;
        work->behaviour->state = 1;
        break;
    case 1:
        if (work->behaviour->variant != 0) {
            if (x3_npcNoticeState(work) == 2) {
                work->rangeStart = 3;
                work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
                work->recordFormat = 1;
                x3_behaviourWriteStandFaceStep(work);
                work->bindingFlags->doneFlag |= 1;
                work->behaviour->state = 12;
            }
        } else {
            if (x3_npcNoticeState(work) == 2) {
                work->recordFormat = 1;
                work->rangeEnd = work->behaviour->firstPause;
                work->rangeStart = 0;
                x3_behaviourWriteStandFaceStep(work);
                work->bindingFlags->doneFlag |= 1;
                work->behaviour->state = 5;
            }
        }
        break;
    case 12:
        if (x3_npcMotionDone(work)) {
            work->recordFormat = 1000;
            work->value5C = work->behaviour->runSpeed;
            x3_behaviourWriteFollowSlotStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 2;
        }
        break;
    case 2:
        ((void (*)(void))x3_npcRaiseWarning)(); /* kept: no argument */
        if (x3_npcChaseShouldEnd(work) != 0) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 3;
        }
        break;
    case 3:
        if (x3_npcMotionDone(work)) {
            work->head = work->behaviour->headBlock;
            work->value5C = work->behaviour->walkSpeed;
            x3_behaviourWriteFollowAgentStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 4;
        }
        break;
    case 4:
        if (x3_npcNoticeState(work) == 2) {
            work->rangeStart = 3;
            work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
            work->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 12;
        } else if (x3_isOutsideRadiusXZ(&work->behaviour->headBlock, work->actorState->positionBlock,
                                     work->actorState->value10) == 0) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            work->value50 = work->behaviour->homeFacing;
            work->recordFormat = 0;
            x3_behaviourWriteStandFaceStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 1;
        }
        break;
    case 5:
        if (x3_npcNoticeState(work) == 1) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 6;
        }
        break;
    case 6:
        if (x3_npcMotionDone(work)) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            work->value50 = work->behaviour->homeFacing;
            work->recordFormat = 0;
            x3_behaviourWriteStandFaceStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 1;
        } else if (work->behaviour->variant == 0) {
            if (x3_npcNoticeState(work) == 2) {
                work->recordFormat = 1;
                work->rangeEnd = work->behaviour->firstPause;
                work->rangeStart = 0;
                x3_behaviourWriteStandFaceStep(work);
                work->bindingFlags->doneFlag |= 1;
                work->behaviour->state = 5;
            }
        }
        break;
    case 7:
        work->rangeEnd = work->behaviour->firstPause;
        work->value50 = work->behaviour->homeFacing;
        work->rangeStart = 0;
        work->recordFormat = 0;
        x3_behaviourWriteStandFaceStep(work);
        work->bindingFlags->doneFlag |= 1;
        work->behaviour->state = 8;
        break;
    case 8:
        if (x3_npcMotionDone(work)) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 1;
        }
        break;
    default: break;
    }
}

/* kept apart: +0x1C is senseRecord here, steeringRecord in SlotBehaviourView */
/* kept apart: KindDataHead at +0x50 and record fields differ from BehaviourRecord */
/* kept apart: record head at +0x00 and sub-block fields differ from BehaviourWork */
typedef struct RouteWalkWork {
    DoublewordAlignedVector4 head; /* +0x00: record head copied by the state machine */
    unsigned char unk_10[0x40];
    f32 value50; /* +0x50 */
    unsigned char unk_54[0x8];
    f32 value5C;      /* +0x5C */
    f32 value60;      /* +0x60 */
    s32 recordFormat; /* +0x64: 1 and 0x3E8 select the record variants */
    unsigned char unk_68[0x4];
    s32 rangeEnd;   /* +0x6C */
    s32 rangeStart; /* +0x70 */
    unsigned char unk_74[0x80 - 0x74];
    BehaviourRecord *behaviour; /* +0x80 */
    KindDataHead *subBlock;     /* +0x84: behaviour+0x50 */
    unsigned char unk_88[0x4];
    SectionRecordHead *cachedMotionRecord; /* +0x8C: cached by npcMotionDone */
    unsigned char unk_90[0xC];
    ActorBodyView *targetActor; /* +0x9C */
    ActorBodyView *actorState;  /* +0xA0 */
    unsigned char unk_a4[0x4];
    BindingFlagsBlock *bindingFlags; /* +0xA8 */
    FollowRuntimeView *runtime;      /* +0xAC */
    s32 packetHandle;                /* +0xB0: packet handle of the record builder */
    Vector4 *routePoints;            /* +0xB4: record table */
} RouteWalkWork;

/* walkSubject.xyz -= right->positionBlock.xyz (VU0 vsub.xyz); w is kept. */
static inline void routeSubXYZ(RouteWalkWork *walkSubject, ActorBodyView *right) {
    __asm__ __volatile__("lqc2 vf1,0(%0)\n\tlqc2 vf2,0(%1)\n\tvsub.xyz vf1,vf1,vf2\n\tsqc2 vf1,0(%2)"
                         :
                         : "r"(walkSubject), "r"(&right->positionBlock), "r"(walkSubject)
                         : "memory");
}


/* Behaviour program (route walk, types 4 and 5): steps subBlock->index through the record table (limit 2 or more) on
 * the state machine behaviour->state (0..6, 13) and writes the mode, minimal and range routePoints of each step. */
void x3_npcBehaviourPatrol(void) {
    RouteWalkWork *work;

    work = (RouteWalkWork *)x3_fieldAiWorkBlockGet();
    work->subBlock = &work->behaviour->subBlock;
    if (work->subBlock->limit < 2) {
        return;
    }
    switch (work->behaviour->state) {
    case 0:
        work->subBlock->index = 0;
        work->behaviour->stepCount = 0;
        work->head = work->routePoints[work->subBlock->index];
        work->value5C = work->behaviour->walkSpeed;
        x3_behaviourWriteGoToPointStep((BehaviourWork *)work);
        work->bindingFlags->doneFlag |= 1;
        work->behaviour->state = 1;
        break;
    case 1:
        work->recordFormat = x3_npcNoticeState((BehaviourWork *)work);
        if (work->recordFormat == 2) {
            work->rangeStart = 3;
            work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
            work->recordFormat = 1;
            x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 13;
        } else if (work->recordFormat == 4) {
            if (work->subBlock->index > 1000) {
                work->recordFormat = work->subBlock->index - 1000;
            } else {
                work->recordFormat = work->subBlock->index;
            }
            work->head = work->routePoints[work->recordFormat];
            routeSubXYZ(work, work->actorState);
            work->rangeEnd = work->behaviour->firstPause;
            work->rangeStart = 0;
            work->value50 = atan2f(work->head.x, work->head.z);
            work->recordFormat = 0;
            x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
            x3_slotRecordOpenAt(work->packetHandle, 0, 5, 18);
            x3_slotRecordPutFloat(work->behaviour->senseValues[0]);
            x3_slotRecordPutFloat(work->behaviour->senseValues[1]);
            x3_slotRecordPutFloat(work->behaviour->senseValues[2]);
            x3_slotRecordFlushNoop();
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 6;
        } else {
            work->cachedMotionRecord = work->runtime->senseRecord;
            if (work->cachedMotionRecord->doneFlag != 1) {
                break;
            }
            if (work->behaviour->variant != 0) {
                if (work->subBlock->index > 1000) {
                    work->subBlock->index = work->subBlock->index - 1;
                    if (work->subBlock->index < 1001) {
                        work->subBlock->index = 0;
                    }
                } else {
                    work->subBlock->index = work->subBlock->index + 1;
                    if (work->subBlock->index >= work->subBlock->limit) {
                        work->subBlock->index = work->subBlock->index + 998;
                        if (work->subBlock->index < 1001) {
                            work->subBlock->index = 0;
                        }
                    }
                }
                if (work->subBlock->index > 1000) {
                    work->recordFormat = work->subBlock->index - 1000;
                } else {
                    work->recordFormat = work->subBlock->index;
                }
            } else {
                work->subBlock->index = work->subBlock->index + 1;
                if (work->subBlock->index >= work->subBlock->limit) {
                    work->subBlock->index = 0;
                }
                work->recordFormat = work->subBlock->index;
            }
            work->behaviour->stepCount += 1;
            if ((s16)work->behaviour->stepCount >= work->behaviour->legsPerPause) {
                x3_npcPickPauseFrames((BehaviourWork *)work);
                x3_behaviourWriteStandRangeStep((BehaviourWork *)work);
                work->behaviour->stepCount = 0;
                work->bindingFlags->doneFlag |= 1;
                work->behaviour->state = 2;
            } else {
                work->head = work->routePoints[work->recordFormat];
                work->value5C = work->behaviour->walkSpeed;
                x3_behaviourWriteGoToPointStep((BehaviourWork *)work);
                work->bindingFlags->doneFlag |= 1;
                work->behaviour->state = 1;
            }
        }
        break;
    case 2:
        if (x3_npcNoticeState((BehaviourWork *)work) == 2) {
            work->rangeStart = 3;
            work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
            work->recordFormat = 1;
            x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 13;
        } else if (x3_npcMotionDone((BehaviourWork *)work)) {
            work->behaviour->stepCount = 0;
            if (work->subBlock->index > 1000) {
                work->recordFormat = work->subBlock->index - 1000;
            } else {
                work->recordFormat = work->subBlock->index;
            }
            work->head = work->routePoints[work->recordFormat];
            work->value5C = work->behaviour->walkSpeed;
            x3_behaviourWriteGoToPointStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 1;
        }
        break;
    case 13:
        if (x3_npcMotionDone((BehaviourWork *)work)) {
            work->recordFormat = 1000;
            work->value5C = work->behaviour->runSpeed;
            x3_behaviourWriteFollowSlotStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 3;
        }
        break;
    case 3:
        ((void (*)(void))x3_npcRaiseWarning)();
        if (x3_npcChaseShouldEnd((BehaviourWork *)work) != 0) {
            work->rangeStart = 0;
            work->rangeEnd = work->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 4;
        }
        break;
    case 4:
        if (x3_npcMotionDone((BehaviourWork *)work)) {
            if (work->subBlock->index > 1000) {
                work->recordFormat = work->subBlock->index - 1000;
            } else {
                work->recordFormat = work->subBlock->index;
            }
            work->head = work->routePoints[work->recordFormat];
            work->value5C = work->behaviour->walkSpeed;
            x3_behaviourWriteFollowAgentStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 5;
        }
        break;
    case 5:
        if (x3_npcNoticeState((BehaviourWork *)work) == 2) {
            work->rangeStart = 3;
            work->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)work->actorState, 3);
            work->recordFormat = 1;
            x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 13;
        } else {
            work->cachedMotionRecord = work->runtime->senseRecord;
            if (work->cachedMotionRecord->doneFlag == 1) {
                work->behaviour->state = 1;
            }
        }
        break;
    case 6:
        if (x3_npcNoticeState((BehaviourWork *)work) == 3) {
            if (work->subBlock->index > 1000) {
                work->recordFormat = work->subBlock->index - 1000;
            } else {
                work->recordFormat = work->subBlock->index;
            }
            work->head = work->routePoints[work->recordFormat];
            work->value5C = work->behaviour->walkSpeed;
            x3_behaviourWriteGoToPointStep((BehaviourWork *)work);
            work->bindingFlags->doneFlag |= 1;
            work->behaviour->state = 1;
        }
        break;
    default: break;
    }
}

typedef struct KindDataWindow {
    s16 count; /* +0x00 */
    s16 index; /* +0x02 */
    unsigned char unk_04[0xC];
} KindDataWindow;

/* kept apart: KindDataWindow at +0x50 differs from BehaviourRecord subBlock */
typedef struct PoseRouteEntry {
    DoublewordAlignedVector4 head; /* +0x00 */
    s32 rangeEnd;                  /* +0x10 */
    s32 rangeStart;                /* +0x14 */
    f32 value18;                   /* +0x18 */
    unsigned char unk_1C[0x4];
} PoseRouteEntry;

/* kept apart: record head at +0x00 and entry fields differ from BehaviourWork */
typedef struct PoseRouteWork {
    DoublewordAlignedVector4 head00; /* +0x00: entry head copied by the state machine */
    unsigned char unk_10[0x40];
    f32 value50; /* +0x50 */
    unsigned char unk_54[0x8];
    f32 value5C;      /* +0x5C */
    f32 value60;      /* +0x60 */
    s32 recordFormat; /* +0x64: 1 and 0x3E8 select the record variants */
    unsigned char unk_68[0x4];
    s32 rangeEnd;   /* +0x6C */
    s32 rangeStart; /* +0x70 */
    unsigned char unk_74[0x80 - 0x74];
    BehaviourRecord *behaviour;            /* +0x80 */
    KindDataWindow *subBlockPtr;           /* +0x84 */
    RecordDoneView *request;               /* +0x88 */
    SectionRecordHead *cachedMotionRecord; /* +0x8C: cached by npcMotionDone */
    unsigned char unk_90[0xC];
    ActorBodyView *targetActor; /* +0x9C */
    ActorBodyView *actorState;  /* +0xA0 */
    unsigned char unk_a4[0x4];
    BindingFlagsBlock *bindingFlags; /* +0xA8: flag word, bit 30 and bit 31 are set/cleared by the writers */
    SlotBehaviourView *runtime;      /* +0xAC */
    s32 packetHandle;                /* +0xB0: packet handle of the record builder */
    PoseRouteEntry *entries;         /* +0xB4 */
} PoseRouteWork;

/* Behaviour program (pose route, type 7): a state machine on behaviour->state (0..5, 14) that copies
 * entries[index].head into the work and writes the mode, state and range routePoints. */
void x3_npcBehaviourPoseRoute(void) {
    BehaviourWork *work;
    PoseRouteWork *view;
    PoseRouteEntry *entry;

    work = (BehaviourWork *)x3_fieldAiWorkBlockGet();
    view = (PoseRouteWork *)work;
    view->subBlockPtr = &view->behaviour->subBlock;
    switch (view->behaviour->state) {
    case 0:
        view->subBlockPtr->index = 0;
        view->head00 = view->entries[0].head;
        view->value5C = view->behaviour->walkSpeed;
        x3_behaviourWriteFollowAgentStep(work);
        (view->bindingFlags)->doneFlag |= 1;
        view->behaviour->state = 1;
        break;
    case 1:
        if (x3_npcNoticeState(work) == 2) {
            view->rangeStart = 3;
            view->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)view->actorState, 3);
            view->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 14;
            break;
        }
        view->cachedMotionRecord = view->runtime->steeringRecord;
        if (view->cachedMotionRecord->doneFlag != 1) {
            break;
        }
        entry = view->entries;
        entry += view->subBlockPtr->index;
        if (entry->rangeEnd != 0) {
            view->value50 = entry->value18;
            view->rangeStart = entry->rangeStart;
            view->rangeEnd = entry->rangeEnd;
            view->recordFormat = 0;
            view->value60 = view->behaviour->walkSpeed + view->behaviour->walkSpeed;
            x3_behaviourWriteStandFaceStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 2;
        } else {
            view->behaviour->state = 3;
        }
        view->subBlockPtr->index = view->subBlockPtr->index + 1;
        if (view->subBlockPtr->index >= view->subBlockPtr->count) {
            view->subBlockPtr->index = 0;
        }
        break;
    case 2:
        if (x3_npcNoticeState(work) == 2) {
            view->rangeStart = 3;
            view->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)view->actorState, 3);
            view->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 14;
            break;
        }
        if (x3_npcMotionDone(work) != 0) {
            view->behaviour->state = 3;
        }
        break;
    case 3:
        view->head00 = view->entries[view->subBlockPtr->index].head;
        view->value5C = view->behaviour->walkSpeed;
        x3_behaviourWriteFollowAgentStep(work);
        (view->bindingFlags)->doneFlag |= 1;
        view->behaviour->state = 1;
        break;
    case 14:
        if (x3_npcMotionDone(work) != 0) {
            view->recordFormat = 1000;
            view->value5C = view->behaviour->runSpeed;
            x3_behaviourWriteFollowSlotStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 4;
        }
        break;
    case 4:
        ((void (*)(void))x3_npcRaiseWarning)();
        if (x3_npcChaseShouldEnd(work) != 0) {
            view->rangeStart = 0;
            view->rangeEnd = view->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 5;
        }
        break;
    case 5:
        if (x3_npcMotionDone(work) != 0) {
            view->head00 = view->entries[view->subBlockPtr->index].head;
            view->value5C = view->behaviour->walkSpeed;
            x3_behaviourWriteFollowAgentStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 1;
        }
        break;
    }
}

/* kept apart: +0x1C is senseRecord here, steeringRecord in SlotBehaviourView */

/* kept apart: KindDataHead at +0x50 and record fields differ from BehaviourRecord */
typedef struct FollowBehaviourRecord {
    unsigned char unk_00[0x4];
    s32 variant; /* +0x04 */
    unsigned char unk_08[0x6];
    u16 state;                          /* +0x0E: state of the record machine, 15 cases */
    DoublewordAlignedVector4 headBlock; /* +0x10: record head copied into the work */
    f32 homeFacing;                     /* +0x20 */
    f32 territoryRadius;                /* +0x24 */
    unsigned char unk_28[0x4];
    f32 giveUpDistance; /* +0x2C */
    f32 walkSpeed;      /* +0x30 */
    f32 runSpeed;       /* +0x34 */
    f32 senseValues[3]; /* +0x38 */
    s16 firstPause;     /* +0x44 */
    s16 legsPerPause;   /* +0x46 */
    unsigned char unk_48[0x4];
    u16 stepCount; /* +0x4C */
    unsigned char unk_4E[0x2];
    KindDataHead subBlock; /* +0x50: its address goes to slotRecordAppendSubBlock */
    f32 value60;           /* +0x60 */
    s32 value64;           /* +0x64 */
} FollowBehaviourRecord;

/* kept apart: record head at +0x00 and sub-block fields differ from BehaviourWork */
typedef struct FollowWork {
    DoublewordAlignedVector4 head; /* +0x00: record head copied by the state machine */
    unsigned char unk_10[0x40];
    f32 value50; /* +0x50 */
    unsigned char unk_54[0x8];
    f32 value5C;      /* +0x5C */
    f32 value60;      /* +0x60 */
    s32 recordFormat; /* +0x64: 1 and 0x3E8 select the record variants */
    unsigned char unk_68[0x4];
    s32 rangeEnd;   /* +0x6C */
    s32 rangeStart; /* +0x70 */
    unsigned char unk_74[0x80 - 0x74];
    FollowBehaviourRecord *behaviour; /* +0x80 */
    KindDataHead *subBlock;           /* +0x84: behaviour+0x50 */
    unsigned char unk_88[0x4];
    SectionRecordHead *cachedMotionRecord; /* +0x8C: cached by npcMotionDone */
    unsigned char unk_90[0xC];
    ActorBodyView *targetActor; /* +0x9C */
    ActorBodyView *actorState;  /* +0xA0 */
    unsigned char unk_a4[0x4];
    BindingFlagsBlock *bindingFlags; /* +0xA8 */
    FollowRuntimeView *runtime;      /* +0xAC */
    s32 packetHandle;                /* +0xB0: packet handle of the record builder */
    Vector4 *routePoints;            /* +0xB4: record table */
} FollowWork;

typedef struct SlotBindingRef {
    unsigned char unk_00[0x4];
    ActorBodyView *actor; /* +0x04 */
} SlotBindingRef;

/* Behaviour program (wander and follow a leader, types 8 and 9): position is the target actor position for mode08 1000,
 * otherwise the position of the slot binding named by mode08; state machine on behaviour->state. */
void x3_npcBehaviourFollowLeader(void) {
    BehaviourWork *work;
    FollowWork *view;
    unsigned char *position;

    work = (BehaviourWork *)x3_fieldAiWorkBlockGet();
    view = (FollowWork *)work;
    if (view->behaviour->subBlock.mode08 == 1000) {
        position = view->targetActor->positionBlock;
    } else {
        position = ((SlotBindingRef *)x3_slotBindingFetch(view->behaviour->subBlock.mode08))->actor->positionBlock;
    }

    switch (view->behaviour->state) {
    case 0:
        view->value5C = view->behaviour->walkSpeed;
        x3_behaviourWriteRandomPointStep(work);
        view->behaviour->state = 1;
        view->behaviour->stepCount = 0;
        view->bindingFlags->doneFlag |= 1;
        break;
    case 1:
        if (x3_npcNoticeState(work) == 2) {
            view->rangeStart = 3;
            view->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)view->actorState, 3);
            view->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 14;
        } else if (x3_isOutsideRadiusXZ(&view->behaviour->headBlock, position,
                                     view->behaviour->territoryRadius - view->targetActor->value10) == 0) {
            view->value5C = view->behaviour->runSpeed;
            if (view->behaviour->variant != 0) {
                x3_behaviourWriteOrbitStep(work);
            } else {
                x3_behaviourWriteFollowAtDistanceStep(work);
            }
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 3;
        } else {
            view->cachedMotionRecord = view->runtime->senseRecord;
            if (view->cachedMotionRecord->doneFlag != 1) {
                break;
            }
            view->behaviour->stepCount += 1;
            if ((s16)view->behaviour->stepCount >= view->behaviour->legsPerPause) {
                view->rangeStart = 0;
                view->rangeEnd = view->behaviour->firstPause;
                x3_behaviourWriteStandRangeStep(work);
                view->bindingFlags->doneFlag |= 1;
                view->behaviour->state = 2;
                view->behaviour->stepCount = 0;
            } else {
                view->value5C = view->behaviour->walkSpeed;
                x3_behaviourWriteRandomPointStep(work);
                view->bindingFlags->doneFlag |= 1;
            }
        }
        break;
    case 2:
        if (x3_npcNoticeState(work) == 2) {
            view->rangeStart = 3;
            view->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)view->actorState, 3);
            view->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 14;
        } else if (x3_isOutsideRadiusXZ(&view->behaviour->headBlock, position,
                                     view->behaviour->territoryRadius - view->targetActor->value10) == 0) {
            view->value5C = view->behaviour->runSpeed;
            if (view->behaviour->variant != 0) {
                x3_behaviourWriteOrbitStep(work);
            } else {
                x3_behaviourWriteFollowAtDistanceStep(work);
            }
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 3;
        } else {
            goto outsideReady;
        }
        break;
    notOutside:
        view->value5C = view->behaviour->runSpeed;
        if (view->behaviour->variant != 0) {
            x3_behaviourWriteOrbitStep(work);
        } else {
            x3_behaviourWriteFollowAtDistanceStep(work);
        }
        view->bindingFlags->doneFlag |= 1;
        view->behaviour->state = 3;
        break;
    outsideReady:
        if (x3_npcMotionDone(work)) {
            view->behaviour->state = 0;
            view->behaviour->stepCount = 0;
        }
        break;
    case 3:
        if (x3_npcNoticeState(work) == 2) {
            view->rangeStart = 3;
            view->rangeEnd = x3_actorMotionLength((struct ActorMotionView *)view->actorState, 3);
            view->recordFormat = 1;
            x3_behaviourWriteStandFaceStep(work);
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 14;
        } else if (x3_isOutsideRadiusXZ(&view->behaviour->headBlock, position,
                                     view->behaviour->territoryRadius - view->targetActor->value10) != 0) {
            view->behaviour->state = 0;
            view->behaviour->stepCount = 0;
        }
        break;
    case 14:
        if (x3_npcMotionDone(work)) {
            view->recordFormat = 1000;
            view->value5C = view->behaviour->runSpeed;
            x3_behaviourWriteFollowSlotStep(work);
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 4;
        }
        break;
    case 4:
        ((void (*)(void))x3_npcRaiseWarning)();
        if (x3_npcChaseShouldEnd(work) != 0) {
            view->rangeStart = 0;
            view->rangeEnd = view->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            view->bindingFlags->doneFlag |= 1;
            view->behaviour->state = 5;
        }
        break;
    case 5:
        if (x3_npcMotionDone(work)) {
            view->behaviour->state = 0;
        }
        break;
    default: break;
    }
}

/* Empty handler: a slot state with no action installs it (see npcBehaviourVisitOthers). */
void x3_slotBehaviourNoop(void) {}

typedef struct RecordHeadBytes {
    unsigned long long word0;
    unsigned long long word1;
} RecordHeadBytes;

typedef struct FlagRecordHead {
    s32 flags;
    unsigned char unk_04[0xA];
    u16 state; /* +0xE */
} FlagRecordHead;

/* kept apart: record header at +0x00 and probe fields differ from BehaviourWork */
typedef struct HideWork {
    RecordHeadBytes header; /* +0x00 */
    unsigned char unk_10[0x40];
    f32 value50; /* +0x50 */
    unsigned char unk_54[0x8];
    f32 value5C;      /* +0x5C */
    f32 value60;      /* +0x60 */
    s32 recordFormat; /* +0x64: 1 and 0x3E8 select the record variants */
    unsigned char unk_68[0x4];
    s32 rangeEnd;   /* +0x6C */
    s32 rangeStart; /* +0x70 */
    unsigned char unk_74[0x80 - 0x74];
    BehaviourRecord *behaviour; /* +0x80 */
    unsigned char unk_84[0x8];
    SectionRecordHead *cachedMotionRecord; /* +0x8C: cached by npcMotionDone */
    unsigned char unk_90[0xC];
    ActorBodyView *targetActor; /* +0x9C */
    ActorBodyView *actorState;  /* +0xA0 */
    unsigned char unk_a4[0x4];
    BindingFlagsBlock *bindingFlags; /* +0xA8: flag word, bit 30 and bit 31 are set/cleared by the writers */
    SlotBehaviourView *runtime;      /* +0xAC */
    s32 packetHandle;                /* +0xB0: packet handle of the record builder */
    RecordHeadBytes *recordBuffer;   /* +0xB4 */
} HideWork;

s32 x3_walkMeshSegmentClear(void *, void *, void *, void *);
s32 x3_walkMeshFindHidingCentroid(void *, void *, void *, void *, f32);

/* Behaviour program (hide from the player, type 11) on behaviour->state (0..3): state 0 writes the mode record; state 1
 * waits for walkMeshSegmentClear, state 2 for walkMeshFindHidingCentroid (then writes the header record); state 3
 * returns to 1 when the recorded position is outside isOutsideRadiusXZ. */
void x3_npcBehaviourHide(void *actor) {
    HideWork *work;
    s32 state;

    work = ((HideWork * (*)(void *)) x3_fieldAiWorkBlockGet)(actor); /* kept: this handler passes actor */
    state = work->behaviour->state;
    switch (state) {
    case 0: {
        FlagRecordHead *flags;
        work->rangeStart = 0;
        work->rangeEnd = work->behaviour->firstPause;
        work->recordFormat = 1;
        x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
        work->behaviour->stepCount = 0;
        flags = (FlagRecordHead *)work->bindingFlags;
        flags->state |= 1;
        work->behaviour->state = 1;
        break;
    }
    case 1: {
        FlagRecordHead *flags;
        if (x3_walkMeshSegmentClear(work->targetActor->positionBlock, work->actorState->positionBlock,
                                 work->targetActor->collision, work->actorState->collision) != 0) {
            work->behaviour->state = 2;
        }
        break;
    }
    case 2: {
        FlagRecordHead *flags;
        ActorBodyView *targetState = work->targetActor;
        ActorBodyView *actorState = work->actorState;
        if (x3_walkMeshFindHidingCentroid(work, targetState->positionBlock, actorState->positionBlock,
                                       actorState->collision, 2.0f) != 0) {
            RecordHeadBytes *record;

            work->value5C = work->behaviour->runSpeed;
            record = work->recordBuffer;
            x3_behaviourWriteFollowAgentStep((BehaviourWork *)work);
            *record = work->header;
            flags = (FlagRecordHead *)work->bindingFlags;
            flags->state |= 1;
            work->behaviour->state = 3;
        }
        break;
    }
    case 3: {
        FlagRecordHead *flags;
        if (x3_isOutsideRadiusXZ(work->recordBuffer, work->actorState->positionBlock, work->actorState->value10 * 1.4f) ==
            0) {
            work->rangeStart = 0;
            work->recordFormat = 1;
            work->rangeEnd = work->behaviour->firstPause;
            x3_behaviourWriteStandFaceStep((BehaviourWork *)work);
            flags = (FlagRecordHead *)work->bindingFlags;
            flags->state |= 1;
            work->behaviour->state = 1;
        }
        break;
    }
    }
}

/* Empty handler: a slot state with no action installs it (see npcBehaviourVisitOthers). */
void x3_slotBehaviourNoopSecond(void) {}

/* kept apart: record head at +0x00 and scan fields differ from BehaviourWork */

typedef struct VisitCursor {
    s16 slot;         /* +0x00 */
    s16 previousSlot; /* +0x02 */
    s16 scanIndex;    /* +0x04 */
} VisitCursor;

typedef struct VisitScan {
    s32 index;
    s32 value;
} VisitScan;

typedef struct VisitBindingRef {
    unsigned char unk_00[0x4];
    ActorBodyView *target; /* +0x4 */
} VisitBindingRef;

void x3_slotInstanceInit(s32 slotNumber, s32 initialValue);
void x3_slotDisarmTalkHandler(s32 slotNumber);

/* Slot scanner on behaviour->state (0..3): state 0 resets the cursor and writes the range record; state 1 scans
 * the slot bindings for the next candidate (slotBodyScanNext); state 2 binds the found slot and writes its
 * routePoints; state 3 waits for the cache and disarms the slot. */
void x3_npcBehaviourVisitOthers(void) {
    BehaviourWork *work;
    PoseRouteWork *view;
    BehaviourRecord *behaviour;
    VisitCursor *cursor;
    ActorBodyView *scanTarget;
    ActorBodyView *boundTarget;
    VisitBindingRef *binding;
    VisitScan scan;

    work = (BehaviourWork *)x3_fieldAiWorkBlockGet();
    view = (PoseRouteWork *)work;
    behaviour = view->behaviour;
    cursor = behaviour->subBlock;
    switch (behaviour->state) {
    case 0:
        cursor->slot = -1;
        cursor->previousSlot = -1;
        cursor->scanIndex = 0;
        view->rangeStart = 0;
        view->rangeEnd = behaviour->firstPause;
        x3_behaviourWriteStandRangeStep(work);
        (view->bindingFlags)->doneFlag |= 1;
        view->behaviour->state = 1;
        break;
    case 1:
        scan.index = cursor->scanIndex;
        scanTarget = x3_slotBodyScanNext(&scan.index, &scan.value);
        if (scanTarget != 0) {
            cursor->scanIndex = scan.index;
            scan.index = scan.index - 1;
            if (scan.value == 0) {
                break;
            }
            if (view->packetHandle == scan.index || scan.index == cursor->slot) {
                break;
            }
            if (x3_isOutsideRadiusXZ(scanTarget->positionBlock, view->actorState->positionBlock,
                                  view->behaviour->territoryRadius) != 0) {
                break;
            }
            view->value5C = view->behaviour->runSpeed;
            view->recordFormat = scan.index;
            x3_behaviourWriteFollowSlotStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            cursor->slot = scan.index;
            view->behaviour->state = 2;
        } else {
            cursor->scanIndex = 0;
        }
        break;
    case 2:
        binding = x3_slotBindingFetch(cursor->slot);
        boundTarget = binding->target;
        if (x3_isOutsideRadiusXZ(boundTarget->positionBlock, view->actorState->positionBlock,
                              (view->actorState->value10 + boundTarget->value10) * 1.1f) == 0) {
            __asm__ __volatile__("lqc2 $vf1,0(%4)\n\tlqc2 $vf2,0(%5)\n\tvsub.xyz $vf1,$vf1,$vf2\n\tsqc2 $vf1,0(%6)"
                                 : "=m"(view->head00.x), "=m"(view->head00.y), "=m"(view->head00.z),
                                   "=m"(view->head00.w)
                                 : "r"(boundTarget->positionBlock), "r"(view->actorState->positionBlock), "r"(work));
            view->rangeEnd = view->behaviour->firstPause;
            view->rangeStart = 0;
            view->value50 = atan2f(view->head00.x, view->head00.z);
            view->recordFormat = 0;
            x3_behaviourWriteStandFaceStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 3;
            x3_slotInstanceInit(cursor->slot, view->packetHandle);
        } else if (x3_isOutsideRadiusXZ(boundTarget->positionBlock, view->behaviour->anchor,
                                     view->behaviour->territoryRadius) != 0) {
            view->rangeStart = 0;
            view->rangeEnd = view->behaviour->firstPause;
            x3_behaviourWriteStandRangeStep(work);
            (view->bindingFlags)->doneFlag |= 1;
            view->behaviour->state = 3;
        }
        break;
    case 3:
        if (x3_npcMotionDone(work) != 0) {
            view->behaviour->state = 1;
            x3_slotDisarmTalkHandler(cursor->slot);
        }
        break;
    }
}

/* Installs the behaviour handler for a record kind (0x1E..0x28) into owner->slot and stores the event as its
 * argument; other kinds leave the slot unchanged. */
void x3_slotInstallBehaviour(SlotHandlerOwner *owner, BehaviourKindArg *event) {
    switch (event->kind) {
    case 0x28: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourRoundTrip;
        slot->arg = event;
        break;
    }
    case 0x1E: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourWander;
        slot->arg = event;
        break;
    }
    case 0x1F: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourEllipse;
        slot->arg = event;
        break;
    }
    case 0x20: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourStand;
        slot->arg = event;
        break;
    }
    case 0x21: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourPatrol;
        slot->arg = event;
        break;
    }
    case 0x22: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourPoseRoute;
        slot->arg = event;
        break;
    }
    case 0x23: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourFollowLeader;
        slot->arg = event;
        break;
    }
    case 0x24: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_slotBehaviourNoop;
        slot->arg = event;
        break;
    }
    case 0x25: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourHide;
        slot->arg = event;
        break;
    }
    case 0x26: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_slotBehaviourNoopSecond;
        slot->arg = event;
        break;
    }
    case 0x27: {
        SlotHandlerCell *slot = owner->slot;
        slot->handler = x3_npcBehaviourVisitOthers;
        slot->arg = event;
        break;
    }
    default: return;
    }
}
