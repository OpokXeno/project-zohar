/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_H
#define INCLUDE_OV02_ROBO_H

/* The battle actor of ov02/robo, its battle unit and the unit's stats record, shared by the robo battle TUs of ov02
 * (tu003, tu069, tu071, tu074..tu078, tu081, tu082, tu084 and tu093). */

#include "shared.h"
#include "main/xenoActor.h"
#include "main/battle_stats.h"
#include "ov02/unit_tbl.h"
#include "ov02/kmisc.h"
#include "ov02/movescript.h"
#include "main/xgl_pad.h"

/* Records private to single files of the robo battle TUs, named here so that the prototypes of the headers can use them
 * (their members are defined in the .c file that owns them). */
typedef struct CombatCommand CombatCommand;
typedef struct RoboIndexRow RoboIndexRow;
typedef struct RoboNameEntry RoboNameEntry;
typedef struct BattleTextRecordTable BattleTextRecordTable;
typedef struct BattleTextRecord BattleTextRecord;
typedef struct UnitSnapshot UnitSnapshot;
typedef struct RoboPosRecord RoboPosRecord;
typedef struct RoboWeaponEntry RoboWeaponEntry;
typedef struct RoboKeyEntry RoboKeyEntry;

/* BattleUnitSide.targetingFlags bit: the unit was attacked from behind and still has to turn round
 * (battleUnitsFaceFront, battleActorApplyPendingHalfTurn); until then it does not evade or counter. */
#define BATTLE_UNIT_FACING_AWAY 0x400

/* The effect category of the battle actor effects (battleActorSpawnEvent, battleActorPostEvent). */
#define ROBO_EFFECT_CATEGORY 0x136
/* Entries of BattleActor.members, the actor's weapons (the name is from the "nActorIndex < WPN_EQU_MAX" assert). */
#define WPN_EQU_MAX 4

/* The unit of a battle actor (+0xA0). */
typedef struct BattleUnit BattleUnitSide;

/* The slot range of one side in gRoboBattleTable.units. */
typedef struct RoboSlotRange {
    int firstSlot;
    int endSlot; /* one past the last */
} RoboSlotRange;

/* BattleActor.endAction; with neither bit the motion loops. */
#define BATTLE_MOTION_END_LOOP 0
#define BATTLE_MOTION_END_HOLD 1
#define BATTLE_MOTION_END_CHAIN 2

/* One battle actor, 0x2F0 bytes: the element of gRoboBattleTable.units. +0x260..+0x2DC is its command queue, cleared as
 * one block by queueReset. */
typedef struct BattleActor {
    Vector4 rotation;       /* +0x00: y is the facing angle */
    Vector4 targetRotation; /* +0x10 */
    Vector4 position;       /* +0x20 */
    Vector4 targetPosition; /* +0x30 */
    Vector4 homePosition;   /* +0x40: battleActorCountdownCheck (the countdown check) moves the actor back to it */
    /* +0x50: the union is a codegen device: with a plain Vector4 member, battleActorApplyPendingHalfTurn (ov02/robo)
       differs by 9 words (14 words instead of 16). */
    union {
        Vector4 vector;
        unsigned char bytes[0x10];
    } homeRotation;
    VectorRows vectorRows;                  /* +0x60: cleared by vectorRowsZero */
    struct XenoActor *members[WPN_EQU_MAX]; /* +0x90 */
    BattleUnitSide *battleUnit;             /* +0xA0 */
    void *unitSefHandle;                    /* +0xA4 */
    unsigned char unk_A8[0x04];
    int battleKey;       /* +0xAC: the actor key */
    int entryKey;        /* +0xB0: the key of the actor's table entry (battleActorInit) */
    int secondRecordKey; /* +0xB4: the entry's secondRecordKey */
    const char *name;    /* +0xB8: the unit name, printed with the actor's log and assert messages */
    int actorFlags;      /* +0xBC */
    float alpha;         /* +0xC0: the current opacity (alpha) */
    float targetAlpha;   /* +0xC4: the target opacity; written together with ratio */
    /* +0xC8: BATTLE_MOTION_END_*, what battleActorHandleMotionEnd does at the motion's end */
    int endAction;
    /* +0xCC: battleActorHandleMotionEnd takes the motion as done this many frames early */
    int motionEndMargin;
    /* +0xD0: set when battleActorHandleMotionEnd holds or chains, cleared when it loops */
    int motionEnded;
    int chainMotion; /* +0xD4: the motion BATTLE_MOTION_END_CHAIN changes to */
    int actorState;  /* +0xD8 */
    int isLeader;    /* +0xDC: the leader flag, set and cleared by roboParamSetActive */
    int delay; /* +0xE0: the delay of the last turn, 0..100 (roboParamAddDelay); set to 1 by battleActorBeginEntry */
    int targetSlot; /* +0xE4: the slot of the current target, handed to roboBattleUnitGet; also written by
                       battleActorStoreAndRefresh */
    int turnCount;  /* +0xE8: the turn counter (1 at init, +1 per battleActorEndAction action end) */
    /* +0xEC: battleActorInit sets 15.0; roboAttackSeqStartAttackerScript subtracts it from the move distance */
    float distanceMargin;
    MoveScriptPlayer moveScript; /* +0xF0 */
    int stateEventSpawned;       /* +0x220: set when battleActorUpdateMoveScript starts the sound and event of a state
                                    change to 7..12; cleared by battleActorStateReset */
    int facesScriptTarget;       /* +0x224: while set, battleActorUpdateMoveScript turns the actor towards the script
                                    target; cleared by battleActorStateReset */
    const Vector4 *stateTarget;  /* +0x228: the position battleActorStateReset stores, or 0 */
    unsigned char unk_22C[0x04];
    int hitReactFlag; /* +0x230: set by battleActorApplyEntryFlags when a hit reaction was requested */
    struct SefEffectObject *damageEffect; /* +0x234: the effect spawned on the target by the attack sequence */
    int mode4Requested;                   /* set once the owner was asked for mode 4 (requestOwnerMode4) */
    int mode1Requested;                   /* set once the owner was asked for mode 1 (requestOwnerMode1) */
    int unk_240;                            /* +0x240: cleared by battleActorResetForTurn */
    int modeWaitCount;                      /* +0x244: frames left of the running mode (battleActorEndAction) */
    struct SefEffectObject *modeSefHandle;                      /* +0x248 */
    int modeActive;                         /* +0x24C */
    int sequencePhase;                      /* +0x250: the dead sequence: 0 idle, 1..3 running, 3 done */
    int deadSeqState;                       /* +0x254: the state of roboDeadseqUpdatePlayer/Enemy */
    float deadSeqTimer;                     /* +0x258: the timer of the dead sequence updates */
    void (*callback)(struct BattleActor *); /* +0x25C: set by roboDeadseqSetMotion */
    int commandCount;                       /* +0x260 */
    int commandIndex;                       /* +0x264: the next command of commands */
    int execRequested;                      /* +0x268: bExecRequest of the queuePush message */
    int unk_26C;                            /* +0x26C: cleared by queueClearCommands */
    int unk_270;                            /* +0x270: set to -1 by queueClearCommands */
    int commands[20];                       /* +0x274 */
    int commandTargetIndex;                 /* +0x2C4 */
    int secondarySlot;                      /* +0x2C8 */
    int linkedIndex;                        /* +0x2CC */
    int selectedCommandIndex;               /* +0x2D0 */
    int commandArgA;                        /* +0x2D4 */
    int commandArgB;                        /* +0x2D8 */
    void *extMotion; /* +0x2DC ("pRobo->pExtMotion"): stored to rsrc[5] of the motion actor (XAct_Rsrc_5) */
    /* +0x2E0: the special-move effect resource (pExtEffect) battleActorFinishEntry hands to roboExtEffectLoad */
    void *extEffect;
    unsigned char unk_2E4[0x2F0 - 0x2E4];
} BattleActor;

/* Stats of the actor's battle unit, null without a unit. A macro because the same expression written as a static
 * inline function leaves roboAttackSeqSaveStats 6 words short. */
#define ROBO_ACTOR_STATS(actor) ((actor)->battleUnit != 0 ? (actor)->battleUnit->stats : 0)

int x3_battleActorHasUnitHandle(BattleActor *actor);
void x3_battleActorHide(BattleActor *actor);
void x3_battleActorApplyModeFlags(BattleActor *actor, int actionFlags);
void x3_battleActorApplyPendingHalfTurn(BattleActor *actor);
void x3_battleActorRequestSlotState(BattleActor *actor);
void x3_battleActorFaceHome(BattleActor *actor, int mode);
void x3_battleActorReset(BattleActor *actor);
/* Starts sound `number` of the actor's unit. */
void x3_battleActorSoundStart(BattleActor *actor, int number);
void x3_battleActorRemove(BattleActor *actor, int flag);
void x3_battleActorResetToStart(BattleActor *actor);
void x3_battleActorSetPosition(BattleActor *actor, const Vector4 *src);
void x3_battleActorSetRotation(BattleActor *actor, const Vector4 *src);
void x3_battleActorStoreAndRefresh(BattleActor *actor, int slot);
void x3_battleActorAttachActionPayload(BattleActor *actor, int actionNumber);
void x3_battleActorResetForTurn(BattleActor *actor);
void x3_battleActorStateReset(BattleActor *actor, const Vector4 *stateTarget);
/* Spawns effect `event` of `category` on the actor's motion actor, aimed at `target` (or none); returns the handle. */
struct SefEffectObject *x3_battleActorSpawnEvent(BattleActor *actor, BattleActor *target, int category, int event);
/* Starts the status effects of the actor's unit. */
void x3_battleActorSpawnStatusEffects(BattleActor *actor);

/* BattleActor.actorFlags bit set by roboDeadseqFinish; battleActorRetireDeadSeq (ov02/robo) then removes the actor and
 * clears the bit. */
#define ROBO_ACTOR_FLAG_DEAD_SEQ_DONE 0x800

/* BattleActor.sequencePhase of the death sequence: 0 idle, 1 started by roboDeadseqStart, 2 running (set by the
 * update), 3 done (roboDeadseqFinish). */
#define ROBO_DEADSEQ_PHASE_STARTED 1
#define ROBO_DEADSEQ_PHASE_RUNNING 2
#define ROBO_DEADSEQ_PHASE_DONE 3

/* BattleActor.gauge (the delay of the last turn) runs from 0 to ROBO_DELAY_MAX (roboParamAddDelay). */
#define ROBO_DELAY_MAX 0x64

/* Functions of ov02/robo. */
s32 x3_battleSlotHasUnitHandle(s32 battleSlotIndex);
void x3_battleActorInit(BattleActor *actor, s32 battleKey);
void x3_battleActorAttachUnitSide(BattleActor *actor);
void x3_battleActorDetachUnitSide(BattleActor *actor);
void x3_roboActorLoadModelResources(BattleActor *actor);
void x3_battleActorReleaseUnit(BattleActor *actor);
void x3_roboActorBindGameOverEntry(BattleActor *actor);
void x3_battleActorApplyEntryFlags(BattleActor *actor);
void x3_roboActorSteerTowardTarget(BattleActor *actor);
void x3_battleActorRunCallback(BattleActor *actor);
void x3_battleActorRetireDeadSeq(BattleActor *actor);
void x3_roboActorDrawTurnDebug(BattleActor *actor);
char *x3_battleActorLabel(BattleActor *actor);
void x3_battleActorSetTargetPosition(BattleActor *actor, const Vector4 *newTargetPosition);
void x3_battleActorSetTargetRotation(BattleActor *actor, const Vector4 *newTargetRotation);
void x3_battleActorFaceTargetUnit(BattleActor *actor, s32 turnToTarget);
s32 x3_battleActorIsMoving(BattleActor *actor);
s32 x3_battleActorIsStateActive(BattleActor *actor);
void x3_battleActorSideSlotRange(BattleActor *actor, s32 advance, s32 *sideFirstSlot, s32 *sideEndSlot);
s32 x3_battleActorFirstOpponentSlot(BattleActor *actor);
s32 x3_battleActorFirstAllySlot(BattleActor *actor);
void x3_battleActorBeginEntry(BattleActor *actor);
void x3_battleActorEndAction(BattleActor *actor);
s32 x3_battleActorCountdownCheck(BattleActor *actor);
s32 x3_battleActorIsReady(BattleActor *actor);
void x3_roboActorMountWeapon(BattleActor *actor, s32 slot);
void x3_battleActorReleaseWeapon(BattleActor *actor, s32 weaponIndex);
void x3_battleActorFinishEntry(BattleActor *actor);
void x3_roboExtEffectPayloadLoad(void);
void x3_battleActorPostEvent(BattleActor *actor, s32 category, s32 event);
void x3_battleActorPostResetEvents(BattleActor *actor);
void x3_battleActorPostStartEvent(BattleActor *actor);
void x3_battleActorPostEndEvent(BattleActor *actor);
void x3_battleActorHandleCommand(BattleActor *actor, CombatCommand *command);

#endif /* INCLUDE_OV02_ROBO_H */
