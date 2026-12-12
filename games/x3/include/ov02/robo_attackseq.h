/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_ATTACKSEQ_H
#define INCLUDE_OV02_ROBO_ATTACKSEQ_H

/* The attack sequence of ov02/robo_attackseq (also used by tu078 and tu079). */

#include "ov02/calc_hit.h"
#include "ov02/robo_battle_table.h"

/* The move script distance of roboAttackSeqSetupFlags for a far or unlevel attack (else 0). */
#define ROBO_ATTACK_MOVE_DISTANCE 80.0f
/* Entries of the state table gRoboAttackSeqStates. */
#define ROBO_ATTACK_SEQ_STATE_COUNT 7

/* RoboAttackSeq.attackFlags. */
#define ROBO_ATTACK_FLAG_SHOT 0x01 /* marks a shot (ranged) technique, like BATTLE_SLOT_SHOT of the slot record */
#define ROBO_ATTACK_FLAG_NEAR 0x04 /* the actors are within range of each other (roboActorsAreNear) */
#define ROBO_ATTACK_FLAG_TARGET_ABOVE 0x08 /* the second actor is higher */
#define ROBO_ATTACK_FLAG_TARGET_BELOW 0x10 /* the second actor is lower */

/* An entry of the state table gRoboAttackSeqStates: the handler and its "as_state_..." name. */
typedef struct RoboAttackSeqHandler {
    void (*callback)(void);
    const char *name;
} RoboAttackSeqHandler;

/* BattleStats.hitRate and evadeRate of one unit, kept while the sequence runs. */
typedef struct RoboAttackSavedStats {
    int evadeRate;
    int hitRate;
} RoboAttackSavedStats;

/* Attack sequence state at gRoboAttackSeq (0xE8 bytes). */
typedef struct RoboAttackSeq {
    int attackPhase;              /* 0x00: 1 while the callback runs in roboAttackSeqUpdate */
    RoboAttackSeqHandler handler; /* 0x04 */
    int idleFrames;               /* 0x0C: counts up to 0x14 before the start poll */
    /* 0x10: the record of the running attack, a tech record for a queued command; roboCommandSubmit also stores action
     * and battle slot records here. */
    CombatCommand *tech;
    const char *attackName; /* 0x14: the %s of roboAttackSeqStartMoveScript's failure message */
    int combinationState;   /* 0x18: 0 undecided, 1 no combination attack (set when a record state is posted), 2 granted
                             */
    unsigned int unk_1C;    /* 0x1C: 0..2, selects the result of roboAttackSeqKindGet */
    int unk_20; /* 0x20: roboAttackSeqStartSwappedFlagsOne and roboAttackSeqStartSwappedFlagsTwo clear it with the role
                   exchange */
    int startRequested; /* 0x24 */
    /* 0x28: roboAttackSeqUpdateCombination sets 10 and roboCommandSubmit clears it; roboAttackSeqUpdateTargets
     * decrements it while positive, then calls roboAttackSeqIsStartReady, which requires it to be <= 0. */
    int startDelayFrames;
    int targetScriptPending; /* 0x2C: set by roboAttackSeqBeginEvasion; the hit state restarts the target's script */
    int attackStartPending; /* 0x30: set by roboAttackSeqBeginCounter; the hit state returns to as_state_attack_start */
    int keyRangeResetRequested; /* 0x34: consumed by roboAttackSeqResetKeyRanges */
    /* 0x38: when nonzero, roboAttackSeqStartAttackerScript sets bit 3 of MoveScriptParam.selectFlags */
    int moveSelectBit3;
    /* 0x3C: when nonzero, roboAttackSeqStartAttackerScript sets bit 1 of MoveScriptParam.selectFlags */
    int moveSelectBit1;
    int pendingHandle; /* 0x40 */
    int pendingCount;  /* 0x44 */
    unsigned char unmodeled_48[0x4];
    BattleActor *attackActor;   /* 0x4C */
    int attackFlags;            /* 0x50: ROBO_ATTACK_FLAG_*, set by roboAttackSeqSetupFlags */
    BattleActor *requestTarget; /* 0x54: the actor whose move script roboAttackSeqApplyParams starts */
    int categoryBit;           /* 0x58: moveScriptCategoryGet turns it into MoveScriptParam.category */
    BattleActor *attackers[3]; /* 0x5C..0x64: [0] is the lead attacker (the unit whose queue the sequence advances),
                                  [1..2] are combination follow-up attackers */
    int attackerCurrent; /* 0x68: nAttackerCurrent; roboAttackSeqUpdateCombination selects state 5 while it is below
                            combinationAttackersGranted */
    int attackerCount; /* 0x6C: the attacker count (nAttackerNum); roboAttackSeqUpdateCombination needs 2 or more for a
                          bonus roll, 3 for two rounds */
    int combinationAttackersGranted; /* 0x70: 1 or 2; roboAttackSeqKindGet returns 2 for 1 and 3 for 2 */
    int actionEntryNumber; /* 0x74: the action entry of an entry-record attack (roboAttackSeqPlayActionEntry) */
    float moveDistance; /* 0x78: MoveScriptParam.distance, 0 or 80 */
    int hasSavedStats;  /* 0x7C: set by roboAttackSeqSaveStats, cleared by roboAttackSeqRestoreStats */
    RoboAttackSavedStats savedStats[ROBO_BATTLE_UNIT_COUNT]; /* 0x80: one per battle slot */
} RoboAttackSeq;

RoboAttackSeq *x3_roboAttackSeqGetState(void);
void x3_roboAttackSeqClear(void);
void x3_roboAttackSeqEnd(void);

/* RoboAttackSeq.attackPhase value. RoboAttackSeq.attackPhase while the handler callback runs in roboAttackSeqUpdate
 * (the header comment of attackPhase). */
#define ROBO_ATTACK_PHASE_CALLBACK 1

/* Functions of ov02/robo_attackseq. */
void x3_roboAttackSeqUpdate(void);
void x3_roboAttackSeqResetKeyRanges(void);
void x3_roboAttackSeqSetState(BattleActor *leadAttacker, s32 flag);
void x3_roboAttackSeqUpdateMoveVectors(void);
s32 x3_roboAttackSeqIsActive(void);
void x3_roboAttackSeqSaveStats(void);
void x3_roboAttackSeqRestoreStats(void);

#endif /* INCLUDE_OV02_ROBO_ATTACKSEQ_H */
