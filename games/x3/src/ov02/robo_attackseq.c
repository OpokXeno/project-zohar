/*
 * OV02 original TU 77: 0x00aa7160..0x00aa7890 (10 functions)
 */
#include "common.h"
#include "main/xgl_2.h"
#include "ov02/robo_res.h"
#include "ov02/robo_map.h"
#include "ov02/robo_order.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "engine/zgs_vec.h"
#include "main/assert_fail.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_battle.h"
#include "ov02/robo_param.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "ov02/robo_cmd.h"
#include "ov02/movescript.h"
#include "ov02/robo_motion.h"
#include "ov02/battle_scene.h"
#include "main/runtime.h"

typedef int s32;

static RoboAttackSeq gRoboAttackSeq;

/* The attack sequence state block. */
RoboAttackSeq *x3_roboAttackSeqGetState(void) {
    return &gRoboAttackSeq;
}

/* Zeroes the whole attack sequence state. */
void x3_roboAttackSeqClear(void) {
    RoboAttackSeq *attackSeq;
    attackSeq = x3_roboAttackSeqGetState();
    memset(attackSeq, 0, sizeof(RoboAttackSeq));
}

void x3_battleActorAdvanceMoveScript(BattleActor *actor);

/* One update of the attack sequence: moves every battle actor by its move script, runs the state callback while the
 * sequence is in the callback phase, steps the E.S. caption box and advances every actor again. */
void x3_roboAttackSeqUpdate(void) {
    s32 scriptSlot;
    s32 advanceSlot;
    RoboAttackSeq *attackSeq;
    BattleActor *scriptActor;
    BattleActor *advanceActor;
    BattleActor *leadAttacker;
    s32 leadIsAutomatic = 0;

    attackSeq = x3_roboAttackSeqGetState();
    scriptSlot = 0;
    do {
        scriptActor = x3_roboBattleUnitGet(scriptSlot, "robo_attackseq.euc.c", 0x27);
        x3_battleActorUpdateMoveScript(scriptActor);
        scriptSlot += 1;
    } while (scriptSlot < ROBO_BATTLE_UNIT_COUNT);
    if (attackSeq->attackPhase == ROBO_ATTACK_PHASE_CALLBACK) {
        if (attackSeq->handler.callback == 0) {
            x3_assertFailed("pAS->StateFunc", "robo_attackseq.euc.c", 0x2B);
        }
        attackSeq->handler.callback();
        leadAttacker = attackSeq->leadAttacker;
        if (x3_battleActorHasUnitHandle(leadAttacker) != 0 && x3_roboCurrentIsPlayer(leadAttacker) != 0) {
            leadIsAutomatic = x3_roboActorIsManual(leadAttacker) == 0;
        }
    }
    /* The caption box shows while the lead attacker is a player unit under automatic control. */
    x3_battleCaptionBoxShow(leadIsAutomatic);
    advanceSlot = 0;
    do {
        advanceActor = x3_roboBattleUnitGet(advanceSlot, "robo_attackseq.euc.c", 0x3F);
        x3_battleActorAdvanceMoveScript(advanceActor);
        advanceSlot += 1;
    } while (advanceSlot < ROBO_BATTLE_UNIT_COUNT);
}

void x3_scWaterCrossingReset(XenoActor *actor);

/* Resets the key ranges of every battle unit when a reset is requested, then clears the request. */
void x3_roboAttackSeqResetKeyRanges(void) {
    RoboAttackSeq *attackSeq;
    s32 index;
    BattleActor *slotActor;

    attackSeq = x3_roboAttackSeqGetState();
    if (attackSeq->keyRangeResetRequested != 0) {
        for (index = 0; index < ROBO_BATTLE_UNIT_COUNT; index += 1) {
            slotActor = x3_roboBattleUnitGet(index, "robo_attackseq.euc.c", 0x4B);
            if (x3_battleActorHasUnitHandle(slotActor) != 0) {
                /* Null-guarded: slotActor->battleUnit->motionActor alone differs by 13 words. */
                x3_scWaterCrossingReset(slotActor->battleUnit != 0 ? slotActor->battleUnit->motionActor : 0);
            }
        }
        attackSeq->keyRangeResetRequested = 0;
    }
}

/* BattleActor.actorFlags: the positions keep their height. */
#define ROBO_ACTOR_FLAG_NO_HEIGHT_CLAMP 0x8

void x3_scSampleEnableClear(void);

/* Clamps the heights of the attack actor and of every record actor, makes each current height its home height, applies
 * the main record entry to every record actor, resets the actors and clears the record block. */
void x3_roboAttackSeqEnd(void) {
    RoboAttackSeq *attackSeq;
    CombatSession *recordBlock;
    BattleCombatant *mainAttacker;
    BattleActor *actor;
    s32 i;

    attackSeq = x3_roboAttackSeqGetState();
    recordBlock = x3_battleRecordBlockGet();
    mainAttacker = recordBlock->attackers;
    attackSeq->attackPhase = 0;
    x3_moveScriptClampHeight(&attackSeq->attackActor->position);
    /* Stored through the DoublewordVector4 union (alias set 0, as the original's store): the plain
     * `attackSeq->attackActor->homePosition.y = attackSeq->attackActor->position.y;` does not reload attackActor for
     * the reset call (2 words differ). */
    ((DoublewordVector4 *)&attackSeq->attackActor->homePosition)->vector.y = attackSeq->attackActor->position.y;
    x3_battleActorStateReset(attackSeq->attackActor, 0);
    x3_roboAttackSeqRestoreStats();
    for (i = 0; i < recordBlock->targetCount; i++) {
        actor = x3_roboBattleActorFindByUnit(recordBlock->targets[i].unit);
        if (x3_battleActorHasUnitHandle(actor) != 0) {
            if ((actor->actorFlags & ROBO_ACTOR_FLAG_NO_HEIGHT_CLAMP) == 0) {
                x3_moveScriptClampHeight(&actor->position);
                x3_moveScriptClampHeight(&actor->targetPosition);
            }
            actor->homePosition.y = actor->position.y;
            x3_calcStatAtk(mainAttacker, &recordBlock->targets[i]);
            x3_battleActorStateReset(actor, 0);
        }
    }
    x3_scSampleEnableClear();
    x3_battleRecordBlockClear();
}

/* Sets the phase after a queued command of the lead attacker: 3 when the queue is exhausted or flag is set, else 2. */
void x3_roboAttackSeqSetState(BattleActor *leadAttacker, s32 flag) {
    RoboAttackSeq *attackSeq;

    attackSeq = x3_roboAttackSeqGetState();
    if ((x3_queueIsExhausted(leadAttacker) != 0) || (flag != 0)) {
        attackSeq->attackPhase = 3;
        x3_roboBattleFlowSetState(8, "robo_attackseq.euc.c", 0x9F);
        return;
    }
    attackSeq->attackPhase = 2;
}

const int x3_gRoboAttackSeqFullWeights[4] = {128, 128, 128, 128};

const int x3_gRoboAttackSeqMaskTable[20] = {128, 0,   0,   128, 0, 128, 0,   128, 0,   0,
                                            128, 128, 128, 128, 0, 128, 128, 0,   128, 128};

float x3_xglPointLengthXZ(Vector4 *startPoint, Vector4 *endPoint);

typedef union RoboAttackWeightsBlock {
    int entries[4];
    u64 words[2];
} RoboAttackWeightsBlock;

typedef union RoboAttackMaskBlock {
    int entries[20];
    u64 words[10];
} RoboAttackMaskBlock;

/* The move script position and target position, copied as one block. */
typedef struct RoboAttackEndpoints {
    DoublewordAlignedVector4 start;
    DoublewordAlignedVector4 end;
} RoboAttackEndpoints;

/* Scratch block of the attack sequence's position step: two positions, the weight block copied from the state
 * table, the scaled offset, the base vector and the sum. */
typedef struct RoboAttackStepScratch {
    DoublewordAlignedVector4
        unk_00[2]; /* 0x00: not read by this function (the original's frame keeps 32 bytes below the block) */
    RoboAttackEndpoints endpoints;         /* 0x00: the attack actor's move script position and target position */
    RoboAttackWeightsBlock fullWeights;    /* 0x20: gRoboAttackSeqFullWeights */
    RoboAttackMaskBlock maskTable;         /* 0x30: gRoboAttackSeqMaskTable */
    DoublewordAlignedVector4 offsetVector; /* 0x80: start - end, scaled */
    DoublewordAlignedVector4 baseVector;   /* 0x90: the end vector with height 0.1 */
    DoublewordAlignedVector4 sumVector;    /* 0xA0: base + offset */
} RoboAttackStepScratch;

/* Computes the attack move vectors of the active attack sequence when its callback is set and the attacker move script
 * is enabled: the offset toward the end point scaled to 30 units, and the base and sum vectors lifted in six steps
 * of 10. */
void x3_roboAttackSeqUpdateMoveVectors(void) {
    BattleActor *attackActor;
    RoboAttackStepScratch stepScratch;
    f32 endpointDistance;
    s32 i;

    attackActor = (BattleActor *)x3_roboAttackSeqGetState();
    if (((RoboAttackSeq *)attackActor)->handler.callback != 0) {
        attackActor = ((RoboAttackSeq *)attackActor)->attackActor;
        if (attackActor->moveScript.enabled != 0) {
            memset(&stepScratch.endpoints.start, 0, 16);
            stepScratch.endpoints.start.w = 1.0f;
            memset(&stepScratch.endpoints.end, 0, 16);
            stepScratch.endpoints.end.w = 1.0f;
            attackActor = (BattleActor *)&attackActor->moveScript;
            stepScratch.endpoints = *(const RoboAttackEndpoints *)attackActor;
            endpointDistance = x3_xglPointLengthXZ(&stepScratch.endpoints.start, &stepScratch.endpoints.end);
            if (!(0.0f < endpointDistance)) {
                return;
            }
            stepScratch.fullWeights = *(const RoboAttackWeightsBlock *)x3_gRoboAttackSeqFullWeights;
            stepScratch.maskTable = *(const RoboAttackMaskBlock *)x3_gRoboAttackSeqMaskTable;
            zgs_vec_store(&stepScratch.offsetVector, zgs_vec_sub_xyz(zgs_vec_load(&stepScratch.endpoints.start),
                                                                     zgs_vec_load(&stepScratch.endpoints.end)));
            x3_xglVectorScaleXYZ(&stepScratch.offsetVector, &stepScratch.offsetVector,
                                 zgs_console_div(30.0f, endpointDistance));
            stepScratch.offsetVector.y = 0.0f;
            stepScratch.baseVector = stepScratch.endpoints.end;
            stepScratch.baseVector.y = 0.1f;
            zgs_vec_store(&stepScratch.sumVector, zgs_vec_add_xyz(zgs_vec_load(&stepScratch.baseVector),
                                                                  zgs_vec_load(&stepScratch.offsetVector)));
            for (i = 0; i < 6; i++) {
                stepScratch.baseVector.y += 10.0f;
                stepScratch.sumVector.y += 10.0f;
            }
        }
    }
}

/* Nonzero while the attack sequence is in the callback phase. */
s32 x3_roboAttackSeqIsActive(void) {
    return x3_roboAttackSeqGetState()->attackPhase == ROBO_ATTACK_PHASE_CALLBACK;
}

/* Saves BattleStats.evadeRate and hitRate of every unit. */
void x3_roboAttackSeqSaveStats(void) {
    RoboAttackSeq *attackSeq;
    s32 index;
    BattleActor *slotActor;

    attackSeq = x3_roboAttackSeqGetState();
    attackSeq->hasSavedStats = 1;
    for (index = 0; index < ROBO_BATTLE_UNIT_COUNT; index++) {
        slotActor = x3_roboBattleUnitGet(index, "robo_attackseq.euc.c", 0x103);
        if (x3_battleActorHasUnitHandle(slotActor) != 0) {
            attackSeq->savedStats[index].evadeRate = ROBO_ACTOR_STATS(slotActor)->evadeRate;
            attackSeq->savedStats[index].hitRate = ROBO_ACTOR_STATS(slotActor)->hitRate;
        }
    }
}

/* Writes the values saved by roboAttackSeqSaveStats back, once. */
void x3_roboAttackSeqRestoreStats(void) {
    RoboAttackSeq *attackSeq;
    s32 index;
    BattleActor *slotActor;

    attackSeq = x3_roboAttackSeqGetState();
    if (attackSeq->hasSavedStats != 0) {
        for (index = 0; index < ROBO_BATTLE_UNIT_COUNT; index++) {
            slotActor = x3_roboBattleUnitGet(index, "robo_attackseq.euc.c", 0x116);
            if (x3_battleActorHasUnitHandle(slotActor) != 0) {
                ROBO_ACTOR_STATS(slotActor)->evadeRate = attackSeq->savedStats[index].evadeRate;
                ROBO_ACTOR_STATS(slotActor)->hitRate = attackSeq->savedStats[index].hitRate;
            }
        }
        attackSeq->hasSavedStats = 0;
    }
}
