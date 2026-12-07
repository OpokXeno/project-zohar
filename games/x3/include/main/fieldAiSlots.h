/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_FIELDAISLOTS_H
#define INCLUDE_MAIN_FIELDAISLOTS_H

#include <stddef.h>

#include "main/mapUnitKinds.h"
#include "main/pathAgent.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "shared.h"

/*
 * The slot system of the field AI (fieldAiSlots.c, slotBehaviours.c, npcBehaviourSetup.c, enepcNatives.c): a table of
 * 128 bindings, a runtime record for each of the first slotCount of them, and ten section records in the buffer of each
 * slot. Everything the original reached through addresses, offsets and a block in the scratchpad is a typed object
 * here. The records that are written to or read from the section buffers hold no pointers.
 */

/* Number of slot bindings, the most a slot buffer can have, and the number of sections of a slot buffer. */
#define SLOT_BINDING_COUNT 128
#define SLOT_RUNTIME_LIMIT 32
#define SLOT_SECTION_COUNT 10
/* Bits of SlotBinding.bindingBits: the slot has a behaviour (the low nibble is its run state), and the slot is a light. */
#define SLOT_BIND_BEHAVIOUR (1 << 28)
#define SLOT_BIND_LIGHT (1 << 29)
/* The slot number of the player in the script values. */
#define SLOT_NUMBER_PLAYER 1000

/* One handler of a slot: a function called every frame with the work block of the field AI filled in. */
typedef void (*SlotHandler)(void);

/* A handler with the record it works on. The record is the section record that chose the handler. */
typedef struct SlotSavedValue {
    SlotHandler handler;
    void *record;
} SlotSavedValue;

/* The runtime record of a slot (0x60 bytes on the console, larger here for its pointers). */
typedef struct SlotRuntime {
    s32 bufferSize;               /* +0x00: bytes of the slot buffer */
    u8 *bufferStart;              /* +0x04 */
    u8 *sectionBase;              /* +0x08: the start of the ten section records */
    SlotHandler callback;         /* +0x0C: the override handler (talk, reaction, scripted move), 0 for none */
    SlotSavedValue primary;       /* +0x10: the movement request handler and its record */
    SlotSavedValue savedValues[8]; /* +0x18: the handlers of the sections 1 to 9 */
    s32 valueSelector;            /* +0x58: always 0, there is one set of sections */
    s32 followFlag;               /* +0x5C: slot number + 1 of the last collision, also the "slow down" request */
} SlotRuntime;

/* A slot binding. objectRef is the reference number (main x3_sb_ref.h) of the actor the slot stands for, the console
 * kept its address here. */
typedef struct SlotBinding {
    s32 bindingBits;
    s32 objectRef;
    SlotRuntime *runtime;
    s16 channelHandle; /* the path agent index, or the obstacle index of a slot of bits 0x20000000 */
    u16 stateFlags;
} SlotBinding;

/* The actor of a binding, 0 for none. */
XenoActor *x3_slotBindingActor(const SlotBinding *binding);

/* A section record of a slot: the first fields that every kind shares. */
typedef struct SlotInstance {
    u8 unk_00[2];
    s16 initialValue;
    s16 unk_04;
    s16 unk_06;
    s16 unk_08;
    u8 unk_0A[0x26];
    f32 scale;
} SlotInstance;

/* A movement request record of section 0 (and the records of the steering, motion and look sections that begin the
 * same way). It holds no pointers. */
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
    f32 unk_34;
    f32 unk_38;
    f32 speed;
} MoveRequest;

/* The control block of the field AI (x3_gFieldAiWork). */
typedef struct FieldAiWorkBlock FieldAiWorkBlock;
typedef struct FieldAi {
    u8 *memoryBase;
    void *currentRecord;          /* the record of the handler that runs now */
    s32 memorySize;
    u32 slotCount;
    s32 cursor;                   /* the write cursor of the section buffer */
    u8 *sectionBuffer;
    XenoActor *playerActor;
    s16 channelHandle;            /* the obstacle of the player, -1 for none */
    u16 subRecordIndex;           /* the path agent of the player */
    u8 *playerSection8;           /* 128 bytes: the section 8 record of the player */
    u8 *playerMotionTable;        /* 32 bytes, the motion numbers of the player */
    s32 frameRequests;
    FieldAiWorkBlock *workBlock;
    s32 lastMover;
    s32 flags;                    /* bit 0 a talk runs, bit 1 the player is scripted, bit 3 a warning */
    s32 warningFrames;
} FieldAi;
extern FieldAi x3_gFieldAiWork[1];

/*
 * The work block of the handlers: the console kept it at 0x70003F10 of the scratchpad and every handler laid its own
 * view over it. The part before +0x7C holds floats and is named by each handler. The part from +0x7C holds what the
 * slot cache (slotCacheFill) fills for the running slot, and is the same for every handler: FIELDAI_WORK_TAIL.
 * Every view ends with it, so that the pointers sit in the same places for all of them.
 */
#define FIELDAI_WORK_TAIL_T(BEHAVIOUR, SUBBLOCK, REQUEST, CACHED, SECTION9)                                         \
    MoveRequest *requestRecord;       /* +0x7C: the record of section 0 */                                       \
    BEHAVIOUR *behaviour;             /* +0x80: the record of section 7 */                                       \
    SUBBLOCK *subBlock;               /* +0x84 */                                                                \
    REQUEST *request;                 /* +0x88: the record the running handler serves */                         \
    CACHED *cachedMotionRecord;       /* +0x8C */                                                                \
    MoveRequest *activeMotionLink;    /* +0x90 */                                                                \
    void *unk_94;                     /* +0x94 */                                                                \
    u8 *section2;                     /* +0x98: the record of section 2 */                                       \
    XenoActor *targetActor;           /* +0x9C: the player's actor */                                            \
    union {                                                                                                       \
        XenoActor *actorSlot;         /* +0xA0: the actor of the slot */                                         \
        XenoActor *actorState;                                                                                    \
    };                                                                                                            \
    PathSteerOutput *subRecord;       /* +0xA4: what the path agent of the slot says */                          \
    union {                                                                                                       \
        SlotBinding *actorRef;        /* +0xA8: the binding */                                                   \
        SlotBinding *bindingFlags;                                                                                \
    };                                                                                                            \
    union {                                                                                                       \
        SlotRuntime *binding_AC;      /* +0xAC: the runtime of the binding */                                    \
        SlotRuntime *runtime;                                                                                     \
    };                                                                                                            \
    union {                                                                                                       \
        s32 slotNumber;               /* +0xB0 */                                                                \
        s32 packetHandle;                                                                                         \
    };                                                                                                            \
    union {                                                                                                       \
        SECTION9 *section9;           /* +0xB4: the record of section 9 */                                       \
        SECTION9 *routePoints;                                                                                    \
    };                                                                                                            \
    u8 *section8;                     /* +0xB8: the record of section 8 */                                       \
    s16 subRecordIndex;               /* +0xBC */                                                                \
    MapCollisionObject collision      /* +0xC0 */

#define FIELDAI_WORK_TAIL FIELDAI_WORK_TAIL_T(void, void, void, void, void)

struct FieldAiWorkBlock {
    Vector4 offset;                  /* +0x00: the step or the target offset of the handler */
    DoublewordAlignedVector4 unk_10; /* +0x10: the position before the move, the offset to the target */
    Vector4 direction;               /* +0x20: the direction of the handler, w is its square length */
    DoublewordVector4 vec30;         /* +0x30: the step vector */
    f32 distance;                    /* +0x40 */
    f32 deltaX;                      /* +0x44 */
    f32 unk_48;
    f32 deltaZ;                      /* +0x4C */
    f32 unk_50;
    f32 unk_54;
    f32 stepRate;                    /* +0x58 */
    f32 linkValue;                   /* +0x5C */
    f32 stepThreshold;               /* +0x60 */
    s32 unk_64;                      /* +0x64: the slot number or the motion table entry */
    u8 unk_68[0x14];
    FIELDAI_WORK_TAIL;
};

/* The checks that every view of the work block puts the pointers where the work block has them. */
#define FIELDAI_WORK_VIEW_CHECK(view) \
    _Static_assert(offsetof(view, requestRecord) == offsetof(FieldAiWorkBlock, requestRecord), #view " tail"); \
    _Static_assert(offsetof(view, collision) == offsetof(FieldAiWorkBlock, collision), #view " collision")

/* The slide and area helpers of the behaviours (slotBehaviours.c), they work on the work block. */
void x3_slideSweepSlotPush(Vector4 *out, FieldAiWorkBlock *state, Vector4 *dir);
XenoActor *x3_slotBodyScanNext(s32 *slotCursor, s32 *bindingKind);
void x3_behaviourClampToArea(FieldAiWorkBlock *state);

/* SlideProbeHit (what the slide of an actor reports about the first body it ran into) is declared in mapUnitKinds.h,
 * it is the probe block of the player. */
s32 x3_actorSlideMove(Vector4 *out, XenoActor *actor, Vector4 *dir, SlideProbeHit *hit);

/* The slot system. */
extern unsigned char x3_gSectionOffsetBytes[];
SlotBinding *x3_slotBindingFetch(s32 slotNumber);
SlotInstance *x3_slotSectionGet(s32 slotNumber, s32 valueSelector, s32 summedLength);
FieldAiWorkBlock *x3_fieldAiWorkBlockGet(void);
MoveRequest *x3_fieldAiCurrentRecordGet(void);
s32 x3_accumulateTableBytes(s32 summedLength);
s32 x3_slotBindingClaim(s32 objectRef);
s32 x3_slotBindingClaimFirst(void *object);
s32 x3_slotFindActorBinding(const XenoActor *actor);
void x3_fieldAiSetPlayerActor(XenoActor *actor);
XenoActor *x3_playerActorGet(void);
u8 *x3_playerLookBlockGet(void);
u8 *x3_playerMotionTableGet(void);
s32 x3_lastMoverGet(void);
void x3_lastMoverSet(s32 actorId);
void x3_slotRunCallbacks(void);
void x3_slotBuildSectionHandlers(SlotBinding *binding);
void x3_slotSelectMovementRequest(SlotBinding *slotBinding);
void x3_slotStateReset(SlotBinding *slotBinding);
void x3_slotSavedValuesClear(SlotBinding *slotBinding);
void x3_slotSectionRecordsReset(SlotBinding *slotBinding);
void x3_slotSetValueSelector(s32 slotNumber, s32 valueSelector);
void x3_slotApplyPendingFlags(s32 slotNumber);
void x3_slotArmTalkHandler(s32 slotNumber);
void x3_slotDisarmTalkHandler(s32 slotNumber);
void x3_slotDisarm(s32 slotNumber);
void x3_slotBeginScriptControl(s32 slotNumber);
void x3_slotEndScriptControl(s32 slotNumber);
void x3_playerScriptControlBegin(void);
void x3_playerScriptControlEnd(void);
s32 x3_warningOffFramesGet(void);
s32 x3_fieldAiWarningOn(void);
s32 x3_fieldAiTalkRunning(void);

/* The handlers that overrides the behaviour of a slot (enepcNatives.c). */
void x3_npcTalkUpdate(void);
void x3_npcReactionRuleUpdate(void);
void x3_slotRecordClearVector(void);
void x3_npcScriptedMoveUpdate(void);
void x3_playerScriptedMoveUpdate(void);

/* The steering, turning, motion, head and sense handlers of the section records (fieldAiSlots.c). */
void x3_npcHeadLookAtPoint(void);
void x3_npcHeadLookAtSlot(void);
void x3_npcTurnWithSpeed(void);
void x3_npcTurnThreeTimesSpeed(void);
void x3_npcTurnTowardSlot(void);
void x3_npcTurnTowardTarget(void);
void x3_npcTurnToFixedAngle(void);
void x3_npcMotionBySpeed(void);
void x3_npcMotionForFrames(void);
void x3_npcMotionForFramesBySpeed(void);
void x3_npcReactionRuleCheck(void);
void x3_npcSteerStand(void);
void x3_npcSteerStep(void);
void x3_npcSteerAlongPath(void);
void x3_npcSteerAlongPathSlowing(void);
void x3_npcSteerStraightToPoint(void);
void x3_npcSteerToTarget(void);
void x3_npcSteerAroundEllipse(void);
void x3_npcSenseCheck(void);

void x3_slotRecordFlushNoop(void);

void x3_slotRecordOpen(s32 slotNumber, s32 valueSelector, s32 summedLength, s32 recordId);

void x3_slotRecordOpenAt(s32 slotNumber, s32 valueSelector, s32 summedLength, s32 recordId);

void x3_slotRecordPutHalfword(s32 value);

s32 *x3_slotRecordPutWord(s32 value);

/* Sets bit 2 of the frame requests of the field AI. */
void x3_npcRaiseWarning(void);

#endif /* INCLUDE_MAIN_FIELDAISLOTS_H */
