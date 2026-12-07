/*
 * OV02 original TU 72: 0x00aa4a50..0x00aa52f8 (14 functions)
 */
#include "common.h"
#include "ov02/robo.h"
#include "ov02/battle_drops.h"
#include "ov02/kmisc.h"
#include "ov02/kaogura.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_script.h"
#include "ov02/robo_param.h"
#include "ov02/robo_menu.h"
#include "ov02/sound_effect.h"
#include "main/battleCamShotLists.h"

#include "ov02/robo_battle.h"
#include "ov02/robo_battle_table.h"
/* Enemy death sequence timer thresholds: the voice and effect at 15, the last motion and the finish at 50. */
#define ROBO_DEADSEQ_ENEMY_EFFECT_TIME 15.0f
#define ROBO_DEADSEQ_ENEMY_FINISH_TIME 50.0f

/* The type of its definition in main/xgl_2.c; not declared in xgl_2.h: that header redefines the struct XglCamera of
 * main/battleMode.h, and main/filter.c needs a u32 declaration (1 byte differs with this one). */
unsigned short x3_xglSRand(void);
void x3_roboDeadseqSetMotion(BattleActor *robo, s32 motionIndex);

/* Sets the actor's callback to entry 0 of gRoboDeadseqCallbacks (the table of defeat callbacks). */
void x3_roboDeadseqSetFirstMotion(BattleActor *robo) {
    x3_roboDeadseqSetMotion(robo, 0);
}

/* Starts the death sequence: motion 3 when the unit's stats have bit 0x80, else motion 1 for a battle key below 0x12,
 * else motion 2; then the unit rolls its drops. */
void x3_roboDeadseqStart(BattleActor *robo) {
    BattleUnitSide *unitSide;
    BattleStats *actorStats;

    x3_roboActorModeEnd(robo);
    unitSide = robo->battleUnit;
    robo->sequencePhase = ROBO_DEADSEQ_PHASE_STARTED;
    actorStats = 0;
    if (unitSide != 0) {
        actorStats = unitSide->stats;
    }
    if (actorStats->motionFlags & 0x80) {
        x3_roboDeadseqSetMotion(robo, 3);
        /* kept: the empty do/while is a codegen spacer; without it STRICT fails (the store to deadSeqState moves). */
        do {
        } while (0);
    } else if (robo->battleKey < 0x12U) {
        x3_roboDeadseqSetMotion(robo, 1);
    } else {
        x3_roboDeadseqSetMotion(robo, 2);
    }
    x3_unitRollDrops(robo->battleUnit);
    robo->deadSeqState = 0;
    robo->deadSeqTimer = 0;
}

/* True while the death sequence is phase 1 to 3. */
s32 x3_roboDeadseqIsActive(BattleActor *robo) {
    return robo->sequencePhase - 1 < 3U;
}

/* True when the death sequence is done (phase 3). */
s32 x3_roboDeadseqIsDone(BattleActor *robo) {
    return robo->sequencePhase == ROBO_DEADSEQ_PHASE_DONE;
}

/* Puts the actor back to phase 0 (idle). */
void x3_roboDeadseqReset(BattleActor *robo) {
    robo->sequencePhase = 0;
}

s32 x3_roboRemainingEnemiesGet();
s32 x3_roboRemainingEnemiesSet(s32);
s32 x3_roboOrderClearKey(s32);
void x3_publishEntryRecords(void);

/* Releases the actor's battle slot: an enemy leaves the remaining count, then its order key is cleared and its source
 * record released. */
void x3_roboDeadseqReleaseSlot(BattleActor *robo) {
    s32 enemyCount;
    s32 orderKey;
    if (x3_roboCurrentIsEnemy(robo) != 0) {
        enemyCount = x3_roboRemainingEnemiesGet();
        x3_roboRemainingEnemiesSet(enemyCount - 1);
    }
    orderKey = x3_roboBattleUnitSlot(robo);
    x3_roboOrderClearKey(orderKey);
    x3_battleSourceRecordRelease((BattleSourceRecord *)robo);
    x3_publishEntryRecords();
}

extern const char x3_gRoboDeadseqThinkName[];
extern const char x3_gRoboDeadseqSourceFile[];
s32 x3_battleCameraShotSet(s32, void *, void *, const char *, s32);
s32 x3_sefEffectIsAlive(s32 effectHandle);
s32 x3_xglWithinTolerance(float value, float reference, float tolerance);
void x3_roboFaceCutInStart(BattleActor *actor, s32 motionIndex);
void x3_roboDeadseqFinish(BattleActor *robo);

/* The death sequence of a player, a state machine: deadSeqState is the state (0 start, 1 wait, 2 motion watch).
 * deadSeqTimer is the sequence timer, advanced by the camera default scale every call. */
void x3_roboDeadseqUpdatePlayer(BattleActor *robo) {
    if (robo->deadSeqState == 0) {
        if (x3_sefEffectIsAlive(robo->unk_230[1]) == 0) {
            x3_roboScriptEnqueueRequest(x3_gRoboDeadseqThinkName, 5, robo, 0, 0);
            x3_battleActorSoundStart(robo, 8);
            robo->sequencePhase = 2;
            if (x3_faceCutInsAllFree() != 0) {
                x3_battleCameraShotSet(0x17, robo, x3_roboBattleUnitGet(robo->targetSlot, x3_gRoboDeadseqSourceFile, 0x81),
                                    x3_gRoboDeadseqSourceFile, 0x81);
                x3_battleActorApplyPendingHalfTurn(robo);
                x3_battleActorFaceHome(robo, 1);
                x3_battleActorRequestSlotState(robo);
                x3_roboFaceCutInStart(robo, (x3_xglSRand() & 1) + 2);
            }
            robo->deadSeqState = 1;
        }
    } else if (robo->deadSeqState == 1) {
        if (x3_faceCutInsAllFree() != 0) {
            x3_battleActorReset(robo);
            x3_roboDeadseqReleaseSlot(robo);
            robo->deadSeqState = 2;
        }
    } else if (robo->deadSeqState == 2) {
        if (x3_xglWithinTolerance(robo->targetAlpha, robo->alpha, 0.05f) != 0) {
            x3_roboDeadseqSetMotion(robo, 4);
            x3_roboDeadseqFinish(robo);
        }
    }
    robo->deadSeqTimer += x3_xglCameraGetFrameStep();
}

/* The death sequence of an enemy, by BattleActor.deadSeqState: start the think script, after 15 time units play the
 * voice and effect for the unit's motion flags and release its slot, after 50 set the last motion and finish. */
void x3_roboDeadseqUpdateEnemy(BattleActor *robo) {
    if (robo->deadSeqState == 0) {
        robo->sequencePhase = ROBO_DEADSEQ_PHASE_RUNNING;
        x3_roboScriptEnqueueRequest(x3_gRoboDeadseqThinkName, 5, robo, 0, 0);
        robo->deadSeqState = 1;
    } else if (robo->deadSeqState == 1) {
        if (robo->deadSeqTimer >= ROBO_DEADSEQ_ENEMY_EFFECT_TIME) {
            x3_roboBattleUnitSlot(robo);
            if (ROBO_ACTOR_STATS(robo)->motionFlags & 0x01) {
                x3_seStartDefaultVoice(0x2A);
                x3_battleActorSpawnEvent(robo, robo, ROBO_EFFECT_CATEGORY, 0x0E);
            } else if (ROBO_ACTOR_STATS(robo)->motionFlags & 0x02) {
                x3_seStartDefaultVoice(0x29);
                x3_battleActorSpawnEvent(robo, robo, ROBO_EFFECT_CATEGORY, 0x0D);
            } else {
                x3_seStartDefaultVoice(0x28);
                x3_battleActorSpawnEvent(robo, robo, ROBO_EFFECT_CATEGORY, 0x0F);
            }
            x3_vectorRowsZero(&robo->vectorRows);
            x3_battleActorReset(robo);
            x3_camShotIdle();
            x3_roboDeadseqReleaseSlot(robo);
            robo->deadSeqState = 2;
        }
    } else if (robo->deadSeqState == 2) {
        if (robo->deadSeqTimer >= ROBO_DEADSEQ_ENEMY_FINISH_TIME) {
            x3_roboDeadseqSetMotion(robo, 4);
            x3_roboDeadseqFinish(robo);
            robo->deadSeqState = 3;
        }
    }
    robo->deadSeqTimer += x3_xglCameraGetFrameStep();
}

extern const char x3_gRoboDeadseqSkipFormat[48];
extern const float x3_gRoboDeadseqKeyAFPosition[4];
extern const AlignedVector4 x3_gDefaultSpringOffset;
/* Prototypes of the callees of roboDeadseqUpdateUnit that no header of this TU declares (declared from their asm). */
s32 x3_roboKeyEntryValue(BattleActor *robo, s32 mode);
void x3_roboFacingOffsetClear(void *state);
s32 x3_entryStopWait(s32 mode);
void x3_entryTeardown(void);
void x3_roboEffectsCleanup(s32 active);
s32 x3_roboAttackSeqIsStartReady(void);
s32 x3_roboDeadseqAnyMotionFlagged(void);

/* Death sequence update of a unit (motion callback 3 of gRoboDeadseqCallbacks). State 0 starts the sequence, or skips
 * it to state 2 while another unit is in the 0x80 death; state 1 waits for the motion to end and releases the slot;
 * state 2 holds. The timer advances on every update that does not return. */
void x3_roboDeadseqUpdateUnit(BattleActor *robo) {
    AlignedVector4 fixedPosition;
    BattleActor *otherRobo;
    DoublewordAlignedVector4 *motionPosition;
    s32 battleSlotIndex;
    s32 currentState = robo->deadSeqState;
    s32 nextState;
    const DoublewordVector4 *fixedPositionTable;
    u64 positionLowWord;
    u64 positionHighWord;

    if (currentState == 0) {
        if (x3_roboAttackSeqIsStartReady() == 0) {
            return;
        }
        if (x3_sefEffectIsAlive(robo->unk_230[1]) != 0) {
            return;
        }
        if (x3_roboDeadseqAnyMotionFlagged() != 0) {
            x3_debugLogSourcePosition(x3_gRoboDeadseqSourceFile, 0xEF, x3_gRoboDeadseqSkipFormat, robo->name);
            x3_roboDeadseqReleaseSlot(robo);
            x3_roboDeadseqSetMotion(robo, 4);
            x3_roboDeadseqFinish(robo);
            robo->deadSeqState = 2;
            return;
        }
        robo->sequencePhase = 2;
        x3_roboEffectsCleanup(0);
        x3_entryTeardown();
        x3_letterboxOn();
        x3_entryStopWait(0);
        x3_battleActorFaceHome(robo, 1);
        if (robo->battleKey == 0xAF) {
            /* battleKey 0xAF: the position is set from gRoboDeadseqKeyAFPosition. */
            fixedPositionTable = (const DoublewordVector4 *)x3_gRoboDeadseqKeyAFPosition;
            positionLowWord = fixedPositionTable->words[0];
            positionHighWord = fixedPositionTable->words[1];
            robo->actorFlags |= 8;
            ((u64 *)&fixedPosition)[0] = positionLowWord;
            ((u64 *)&fixedPosition)[1] = positionHighWord;
            x3_battleActorSetPosition(robo, &fixedPosition);
            x3_battleActorSetRotation(robo, &x3_gDefaultSpringOffset);
            x3_roboFacingOffsetClear(x3_roboBattleStateBlockGet());
            motionPosition = &(robo->battleUnit != 0 ? robo->battleUnit->motionActor : 0)->position;
            motionPosition->x = fixedPosition.x;
            motionPosition->y = fixedPosition.y;
            motionPosition->z = fixedPosition.z;
        }
        for (battleSlotIndex = 0; battleSlotIndex < ROBO_BATTLE_UNIT_COUNT; battleSlotIndex++) {
            otherRobo = x3_roboBattleUnitGet(battleSlotIndex, x3_gRoboDeadseqSourceFile, 0x125);
            if (x3_battleActorHasUnitHandle(otherRobo) != 0 && robo != otherRobo) {
                x3_battleActorReset(otherRobo);
            }
        }
        x3_roboScriptEnqueueRequest(x3_gRoboDeadseqThinkName, 5, robo, 0, 0);
        if (x3_xglWithinTolerance(robo->targetAlpha, 0.0f, 0.1f) != 0) {
            x3_battleActorApplyModeFlags(robo, 3);
        }
        x3_vectorRowsZero(&robo->vectorRows);
        x3_battleActorSpawnEvent(robo, 0, x3_roboKeyEntryValue(robo, 0), 10);
        x3_battleActorSoundStart(robo, 8);
        x3_battleActorStateSet(robo, 32, 0, 0);
        nextState = 1;
    } else if (currentState == 1 && robo->motionEnded != 0 && x3_faceCutInsAllFree() != 0) {
        x3_roboDeadseqReleaseSlot(robo);
        x3_entryStopWait(1);
        x3_letterboxOff();
        x3_roboDeadseqSetMotion(robo, 4);
        x3_roboDeadseqFinish(robo);
        nextState = 2;
    } else {
        robo->deadSeqTimer += x3_xglCameraGetFrameStep();
        return;
    }
    robo->deadSeqState = nextState;
    robo->deadSeqTimer += x3_xglCameraGetFrameStep();
}

/* Does nothing. */
void x3_roboDeadseqNoop(void) {}

/* Sets phase 3 (done) and flags the actor for removal (ROBO_ACTOR_FLAG_DEAD_SEQ_DONE). */
void x3_roboDeadseqFinish(BattleActor *robo) {
    robo->sequencePhase = ROBO_DEADSEQ_PHASE_DONE;
    robo->actorFlags |= ROBO_ACTOR_FLAG_DEAD_SEQ_DONE;
}

/* True when no unit with a handle is in death sequence phase 1 or 2. */
s32 x3_roboDeadseqNoneInProgress(void) {
    s32 battleSlotIndex;
    s32 noneInProgress;
    BattleActor *robo;

    noneInProgress = 1;
    for (battleSlotIndex = 0; battleSlotIndex < ROBO_BATTLE_UNIT_COUNT; battleSlotIndex++) {
        robo = x3_roboBattleUnitGet(battleSlotIndex, x3_gRoboDeadseqSourceFile, 0x173);
        if (x3_battleActorHasUnitHandle(robo) != 0 && (u32)(robo->sequencePhase - ROBO_DEADSEQ_PHASE_STARTED) < 2) {
            noneInProgress = 0;
            break;
        }
    }
    return noneInProgress;
}

/* True when a unit with a handle is in phase 2 and its stats have motion flag 0x80. Called by roboDeadseqUpdateUnit to
 * skip a second special death. */
s32 x3_roboDeadseqAnyMotionFlagged(void) {
    s32 battleSlotIndex;
    s32 found;
    BattleActor *robo;
    BattleStats *actorStats;

    found = 0;
    for (battleSlotIndex = 0; battleSlotIndex < ROBO_BATTLE_UNIT_COUNT; battleSlotIndex++) {
        robo = x3_roboBattleUnitGet(battleSlotIndex, x3_gRoboDeadseqSourceFile, 0x185);
        if (x3_battleActorHasUnitHandle(robo) != 0 && robo->sequencePhase == ROBO_DEADSEQ_PHASE_RUNNING) {
            actorStats = ROBO_ACTOR_STATS(robo);
            if (actorStats->motionFlags & 0x80) {
                found = 1;
                break;
            }
        }
    }
    return found;
}

extern void (*const x3_gRoboDeadseqCallbacks[])(BattleActor *);

/* Sets the actor's callback to the motion gRoboDeadseqCallbacks[motionIndex]. */
void x3_roboDeadseqSetMotion(BattleActor *robo, s32 motionIndex) {
    void (*callback)(BattleActor *);

    callback = x3_gRoboDeadseqCallbacks[motionIndex];
    robo->callback = callback;
}

/* The death sequence update of a unit (the motion callback 3 of gRoboDeadseqCallbacks): deadSeqState 0 starts the
 * sequence, * 1 waits for the motion to end and releases the slot, 2 holds; the timer advances on every update that
 * does not return. */ void x3_roboDeadseqUpdateUnit(BattleActor *robo);

const char x3_gRoboDeadseqThinkName[8] = "think";

const char x3_gRoboDeadseqSourceFile[24] = "robo_deadseq.euc.c";

/* JP: 同時発生のため特殊死亡をスキップ %s
 * EN: Skipping the special death because of a simultaneous occurrence %s */
const char x3_gRoboDeadseqSkipFormat[48] = "\xc6"
                                        "\xb1"
                                        "\xbb"
                                        "\xfe"
                                        "\xc8"
                                        "\xaf"
                                        "\xc0"
                                        "\xb8"
                                        "\xa4"
                                        "\xce"
                                        "\xa4"
                                        "\xbf"
                                        "\xa4"
                                        "\xe1"
                                        "\xc6"
                                        "\xc3"
                                        "\xbc"
                                        "\xec"
                                        "\xbb"
                                        "\xe0"
                                        "\xcb"
                                        "\xb4"
                                        "\xa4"
                                        "\xf2"
                                        "\xa5"
                                        "\xb9"
                                        "\xa5"
                                        "\xad"
                                        "\xa5"
                                        "\xc3"
                                        "\xa5"
                                        "\xd7"
                                        " %s";

const float x3_gRoboDeadseqKeyAFPosition[4] = {0.0f, -15.0f, -90.0f, 0.0f};

void (*const x3_gRoboDeadseqCallbacks[8])(BattleActor *) = {
    x3_roboDeadseqReset, x3_roboDeadseqUpdatePlayer, x3_roboDeadseqUpdateEnemy, x3_roboDeadseqUpdateUnit, x3_roboDeadseqNoop};
