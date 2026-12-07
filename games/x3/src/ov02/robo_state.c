/*
 * Original TU 95: 0x00ab4ab8..0x00ab6298 (28 functions)
 */
#include "common.h"
#include "main/assert_fail.h"
#include "main/xgl_pad.h"
#include "ov02/kaogura.h"
#include "ov02/robo.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_state.h"
#include "ov02/robo_attackseq.h"

typedef signed char s8;

typedef int s32;

typedef unsigned char u8;

typedef struct RoboBattleFlowState {
    s32 stateFrames;           /* 0x00 */
    s32 isStartState;          /* 0x04 */
    s32 isStartStateCopy;      /* 0x08 */
    const void *enterCallback; /* 0x0C */
    const void *leaveCallback; /* 0x10 */
    s32 flowPhase;             /* 0x14 */
    s32 flowSlots[3];          /* 0x18 */
    s32 active;                /* 0x24 */
    u8 unk_28[0x88];
} RoboBattleFlowState;

static RoboBattleFlowState gRoboBattleFlowState;

const s32 x3_gRoboBonusLevelThresholds[4] = {80, 95, 100, 0};

const char x3_gRoboBattleFlowSourceFile[24] = "robo_state.euc.c";

const char x3_gRoboBonusLevelAssertMessage[24] = "1 <= nBonusLevel";

const char x3_gRoboAnimaBonusFormat[24] = "%s ANIMA BONUS point:%d";

/* JP: 演出スキップ
 * EN: Effect skip */
const char x3_gRoboEffectSkipText[16] = "\261\351\275\320\245\271\245\255\245\303\245\327";

/* Clears the battle flow block, activates it and sets the state to 0. */
void x3_roboBattleFlowInit(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);

    memset(&gRoboBattleFlowState, 0, sizeof(RoboBattleFlowState));
    gRoboBattleFlowState.active = 1;
    x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x78);
    gRoboBattleFlowState.flowPhase = 0;
}

#include "ov02/robo_res.h"
#include "quadword.h"
#include "main/battle_shared.h"

/* Flow step: runs the enter callback, dispatches on the flow phase, then runs the leave callback and the
 * per-unit update for the flow. */
void x3_roboBattleFlowStep(s32 voiceFlags) {
    extern s32 x3_roboFlowPhaseGet(void);
    extern void x3_roboBattleFlowResetSlots(void);
    extern void x3_roboBattleFlowDeadWaitStart(void);
    extern void x3_roboBattleFlowDeadWaitTick(void);
    extern void x3_roboBattleFlowSelectEndState(void);
    extern void x3_roboBattleFlowReserveUnits(void);
    extern void x3_roboBattleFlowFinishAllUnits(void);
    extern s32 x3_roboOrderAdvanceDefault(void);
    extern void x3_roboBattleFlowEndTurnUnits(void);
    extern void x3_roboBattleTurnBegin(void);
    extern void x3_roboScriptRunThreads(void);
    extern void x3_battleSourceCallbacksRun(void *slot);
    extern void x3_battleMessageUpdateFlags(s32 flags);
    extern s32 x3_roboOrderCursorKey(void);
    extern void x3_queueExecuteCurrent(BattleActor * unit);
    extern void *x3_roboBattleUnitGet(u32 unitId, const char *file, s32 line);
    RoboBattleFlowState *flow = &gRoboBattleFlowState;

    ((void (*)(void *))flow->enterCallback)(flow);
    if (x3_roboFlowPhaseGet() == 1) {
        x3_roboBattleFlowResetSlots();
    }
    if (x3_roboFlowPhaseGet() == 2) {
        x3_roboBattleFlowDeadWaitStart();
    }
    if (x3_roboFlowPhaseGet() == 3) {
        x3_roboBattleFlowDeadWaitTick();
    }
    if (x3_roboFlowPhaseGet() == 4) {
        x3_roboBattleFlowSelectEndState();
    }
    ((void (*)(void *))flow->leaveCallback)(flow);
    if (x3_roboFlowPhaseGet() == 5) {
        x3_roboBattleFlowReserveUnits();
    }
    if (x3_roboFlowPhaseGet() == 6) {
        x3_roboBattleFlowFinishAllUnits();
    }
    if (x3_roboFlowPhaseGet() == 7) {
        if (flow->isStartState != 0) {
            if (x3_roboOrderAdvanceDefault() != 0) {
                x3_roboBattleFlowEndTurnUnits();
            }
            flow->flowPhase = 0;
            x3_roboBattleTurnBegin();
        }
    }
    x3_roboScriptRunThreads();
    if (x3_roboFlowPhaseGet() == 0) {
        if (flow->isStartState != 0 && flow->active != 0) {
            x3_battleSourceCallbacksRun(voiceFlags);
        } else {
            x3_battleSourceCallbacksRun(flow->unk_28 + 8);
        }
    }
    x3_battleMessageUpdateFlags(voiceFlags);
    if (flow->isStartStateCopy != 0) {
        x3_queueExecuteCurrent(x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 193));
    }
}

/* Resets the music slots 0 and 1 and the sound playback when resetSound is set and leaves input inactive; otherwise
 * arms camera mode 1 for the current unit and makes the flow active, which enables pad input. */
void x3_roboBattleFlowSetInputActive(s32 resetSound) {
    extern s32 x3_roboOrderCursorKey();
    extern void *x3_roboBattleUnitGet(u32 unitId, const char *file, s32 line);
    extern void x3_faceCutInRelease(s32 slot);
    extern void x3_faceCutInsReset(void);
    extern void x3_battleCameraShotSet(s32 mode, BattleActor * actor, BattleActor * target, const char *file, s32 line);
    RoboBattleFlowState *flow = &gRoboBattleFlowState;
    BattleActor *actor;
    s32 unitId;

    unitId = x3_roboOrderCursorKey();
    actor = x3_roboBattleUnitGet(unitId, x3_gRoboBattleFlowSourceFile, 201);
    if (resetSound != 0) {
        x3_faceCutInRelease(0);
        x3_faceCutInRelease(1);
        x3_faceCutInsReset();
        flow->active = 0;
    } else {
        x3_battleCameraShotSet(1, actor, x3_roboBattleUnitGet(actor->targetSlot, x3_gRoboBattleFlowSourceFile, 215),
                            x3_gRoboBattleFlowSourceFile, 215);
        flow->active = 1;
    }
}

/* Does nothing. */
void x3_roboBattleFlowStubEnter(void) {}

/* Battle phase step 4D98: phase 0 releases the sound, phase 15 spends the Anima bonus of the units, then the phase
 * counts up (phase 20 on a skip request, phase 50 turns the battle begin, every call adds one). */
void x3_roboBattleFlowAnimaBonusStep(s32 *flowStep) {
    extern unsigned short x3_xglSRand(void);
    extern s32 x3_roboStartModeGet(void);
    extern void x3_roboBattleTurnBegin(void);
    extern void x3_esBonusBannerShow(s32 bonusLevel);
    extern int x3_roboParamCanStartMode(BattleActor * actor, s32 startActionMode);
    extern s32 x3_roboModeCostGet(BattleActor * actor, s32 startActionMode);
    extern void x3_roboParamAdjustCurrent(BattleActor * actor, s32 delta);
    extern void x3_seReleaseIfReady(void);
    extern void x3_publishEntryRecordsAndSync(void);
    extern s32 x3_battleActorHasUnitHandle(BattleActor * actor);
    extern void *x3_roboBattleUnitGet(u32 unitId, const char *file, s32 line);
    extern void x3_battleCameraShotSet(s32 startActionMode, BattleActor * actor, BattleActor * targetActor,
                                    const char *file, s32 line);
    extern s32 x3_roboBattleFlowSkipRequested(void);
    BattleActor *actor;
    BattleActor *targetActor;
    BattleUnit *battle;
    unsigned short roll;
    s32 maxModeNumber;
    s32 bonusLevel;
    s32 startActionMode;
    s32 cost;
    u32 secondaryCounter;
    s32 i;

    if (*flowStep == 0) {
        x3_battleCameraShotSet(24, 0, 0, x3_gRoboBattleFlowSourceFile, 232);
        x3_seReleaseIfReady();
    }
    if (*flowStep == 15) {
        if ((x3_gBattleRequest.battleFlags & 8) != 0) {
            maxModeNumber = 0;
            for (i = 0; i < 4; i++) {
                actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 245);
                if (x3_battleActorHasUnitHandle(actor) != 0) {
                    battle = actor->battleUnit;
                    if (maxModeNumber < (battle != 0 ? battle->stats : 0)->modeNumber) {
                        maxModeNumber = (battle != 0 ? battle->stats : 0)->modeNumber;
                    }
                }
            }
            if (maxModeNumber > 0) {
                roll = x3_xglSRand() % 100;
                bonusLevel = 1;
                if (roll >= x3_gRoboBonusLevelThresholds[0]) {
                    bonusLevel = roll < x3_gRoboBonusLevelThresholds[1] ? 2 : 3;
                }
                if (maxModeNumber < bonusLevel) {
                    bonusLevel = maxModeNumber;
                }
                if (bonusLevel <= 0) {
                    x3_assertFailed(x3_gRoboBonusLevelAssertMessage, x3_gRoboBattleFlowSourceFile, 263);
                }
                x3_esBonusBannerShow(bonusLevel);
                for (i = 0; i < 4; i++) {
                    targetActor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 269);
                    if (x3_battleActorHasUnitHandle(targetActor) != 0) {
                        startActionMode = 3;
                        if (!x3_roboParamCanStartMode(targetActor, 3)) {
                            startActionMode = 2;
                            if (!x3_roboParamCanStartMode(targetActor, 2)) {
                                startActionMode = x3_roboParamCanStartMode(targetActor, 1) != 0;
                            }
                        }
                        cost = x3_roboModeCostGet(targetActor,
                                               (startActionMode + bonusLevel) < 4 ? (startActionMode + bonusLevel) : 3);
                        cost -= x3_roboModeCostGet(targetActor, startActionMode);
                        x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 286, x3_gRoboAnimaBonusFormat, targetActor->name,
                                               cost);
                        x3_roboParamAdjustCurrent(targetActor, cost);
                    }
                }
            }
        }
        secondaryCounter = x3_roboStartModeGet();
        switch (secondaryCounter) {
        case 3: x3_battleEntryStartDefault(x3_stringTableEntryGet(58)); break;
        case 1: x3_battleEntryStartDefault(x3_stringTableEntryGet(59)); break;
        case 2: x3_battleEntryStartDefault(x3_stringTableEntryGet(60)); break;
        }
        x3_publishEntryRecordsAndSync();
    }
    if (*flowStep < 50) {
        if (*flowStep >= 20) {
            if (x3_roboBattleFlowSkipRequested() != 0) {
                x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 315, x3_gRoboEffectSkipText);
                *flowStep = 50;
            }
        }
    } else {
        x3_roboBattleTurnBegin();
    }
    (*flowStep)++;
}

s32 x3_roboAttackSeqIsActive();

/* Sets the state to 0 while no attack sequence is active. */
void x3_roboBattleFlowTraceAttackIdle(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);

    if (x3_roboAttackSeqIsActive() == 0) {
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x14D);
    }
}

#include "ov02/robo_battle.h"

s32 x3_roboOrderCursorKey();
s32 x3_battleActorIsStateActive(BattleActor *actor);
s32 x3_roboActorStartEntry(BattleActor *currentBattleUnit);

/* Finishes the current unit: clears its commands, runs roboActorStartEntry and sets the state to 0. */
void x3_roboBattleFlowFinishUnit(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);
    BattleActor *currentBattleUnit;
    s32 currentUnitId;

    currentUnitId = x3_roboOrderCursorKey();
    currentBattleUnit = x3_roboBattleUnitGet(currentUnitId, x3_gRoboBattleFlowSourceFile, 0x155);
    if (x3_battleActorHasUnitHandle(currentBattleUnit) == 0) {
        x3_assertFailed("RoboIsEnable(pRobo)", x3_gRoboBattleFlowSourceFile, 0x157);
    }
    if (x3_battleActorIsStateActive(currentBattleUnit) == 0) {
        return;
    }
    x3_queueClearCommands(currentBattleUnit);
    x3_roboActorStartEntry(currentBattleUnit);
    x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x15F);
}

/* Does nothing. */
void x3_roboBattleFlowStubLeave(void) {}

void x3_roboBattleFlowAnimaBonusStep(s32 *phase);
void x3_roboBattleFlowChargeNext(void);
void x3_roboBattleFlowPlayerWin(s32 *phase);
void x3_roboBattleFlowPlayerLose(s32 *phase);
void x3_roboBattleFlowPlayerEscape(s32 *phase);
void x3_roboBattleFlowSetScriptIfActive(void);
void x3_roboBattleFlowSetScriptOnIdle(void);
void x3_roboBattleFlowRunSeqSetScript(void);
void x3_roboBattleFlowSetScriptOnFlag(void);
extern const char x3_gRoboStateNameInput[];
extern const char x3_gRoboStateNameBattleStart[];
extern const char x3_gRoboStateNameAttackWait[];
extern const char x3_gRoboStateNameMotionStandWait[];
extern const char x3_gRoboStateNameWait[];
extern const char x3_gRoboStateNameMotionStandNext[];
extern const char x3_gRoboStateNameChargeNext[];
extern const char x3_gRoboStateNameFadeCompleteNext[];
extern const char x3_gRoboStateNameAttackFinalNext[];
extern const char x3_gRoboStateNameKaoguraCompleteNext[];
extern const char x3_gRoboStateNamePlayerWin[];
extern const char x3_gRoboStateNamePlayerLose[];
extern const char x3_gRoboStateNamePlayerEscape[];

/* JP: イベントにつなぐため演出スキップ
 * EN: Effect skip to connect to the next event */
const char x3_gRoboEventEffectSkipText[40] = "\245\244\245\331\245\363\245\310\244\313\244\304\244\312\244\260\244\277\244"
                                          "\341\261\351\275\320\245\271\245\255\245\303\245\327";

/* JP: ユーザー入力による演出スキップ
 * EN: Effect skip by user input */
const char x3_gRoboUserEffectSkipText[32] = "\245\346\241\274\245\266\241\274\306\376\316\317\244\313\244\350\244\353\261"
                                         "\351\275\320\245\271\245\255\245\303\245\327";

const float x3_gRoboFlowEscapeKeys[4] = {0.0f, 0.0f, 50.0f, -75.0f};

const float x3_gRoboFlowAdvanceKeys[4] = {0.0f, 0.0f, 75.0f, 75.0f};

const void *const x3_gRoboBattleFlowStateTable[40] = {x3_roboBattleFlowStubEnter,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameInput,
                                                   x3_roboBattleFlowAnimaBonusStep,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameBattleStart,
                                                   x3_roboBattleFlowTraceAttackIdle,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameAttackWait,
                                                   x3_roboBattleFlowFinishUnit,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameMotionStandWait,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameWait,
                                                   x3_roboBattleFlowSetScriptIfActive,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameMotionStandNext,
                                                   x3_roboBattleFlowChargeNext,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameChargeNext,
                                                   x3_roboBattleFlowSetScriptOnIdle,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameFadeCompleteNext,
                                                   x3_roboBattleFlowRunSeqSetScript,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameAttackFinalNext,
                                                   x3_roboBattleFlowSetScriptOnFlag,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_gRoboStateNameKaoguraCompleteNext,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_roboBattleFlowPlayerWin,
                                                   x3_gRoboStateNamePlayerWin,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_roboBattleFlowPlayerLose,
                                                   x3_gRoboStateNamePlayerLose,
                                                   x3_roboBattleFlowStubLeave,
                                                   x3_roboBattleFlowPlayerEscape,
                                                   x3_gRoboStateNamePlayerEscape,
                                                   0};

const char x3_gRoboStateNamePlayerEscape[24] = "state_player_escape";

const char x3_gRoboStateNamePlayerLose[24] = "state_player_lose";

const char x3_gRoboStateNamePlayerWin[24] = "state_player_win";

const char x3_gRoboStateNameKaoguraCompleteNext[32] = "state_kaogura_complete_next";

const char x3_gRoboStateNameAttackFinalNext[24] = "state_attack_final_next";

const char x3_gRoboStateNameFadeCompleteNext[32] = "state_fade_complete_next";

const char x3_gRoboStateNameChargeNext[24] = "state_charge_next";

const char x3_gRoboStateNameMotionStandNext[24] = "state_motion_stand_next";

const char x3_gRoboStateNameWait[16] = "state_wait";

const char x3_gRoboStateNameMotionStandWait[24] = "state_motion_stand_wait";

const char x3_gRoboStateNameAttackWait[24] = "state_attack_wait";

const char x3_gRoboStateNameBattleStart[24] = "state_battle_start";

const char x3_gRoboStateNameInput[16] = "state_input";

const char x3_gRoboStateAssertMessage[24] = "eState < RSTATE_NUM";

/* JP: 全員行動終了。リスト更新
 * EN: All units have finished acting. Updating the list. */
const char x3_gRoboAllUnitsDoneText[32] =
    "\301\264\260\367\271\324\306\260\275\252\316\273\241\243\245\352\245\271\245\310\271\271\277\267";

const char x3_gRoboReserveRequestFormat[16] = "reserver req %d";

extern s32 gRoboFlowPhase;

/* Sets the flow phase to 1 and the flow state to 0 while the current unit's state is active. */
void x3_roboBattleFlowSetScriptIfActive(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);
    BattleActor *currentBattleUnit;
    s32 currentUnitId;

    currentUnitId = x3_roboOrderCursorKey();
    currentBattleUnit = x3_roboBattleUnitGet(currentUnitId, x3_gRoboBattleFlowSourceFile, 0x16D);
    if (x3_battleActorHasUnitHandle(currentBattleUnit) == 0) {
        x3_assertFailed("RoboIsEnable(pRobo)", x3_gRoboBattleFlowSourceFile, 0x16F);
    }
    if (x3_battleActorIsStateActive(currentBattleUnit) != 0) {
        gRoboFlowPhase = 1;
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x173);
    }
}

/* Charge step: when the unit's effect flags (not motion flags) have bit 1, it pays the charge (EN to 0, HP restored,
 * statuses cleared); with bit 2 it clears flag 0x20000, sets the flow phase to 1 and returns to flow state 0. */
void x3_roboBattleFlowChargeNext(void) {
    extern s32 x3_roboOrderCursorKey(void);
    extern long long x3_sefActorFlagsGet(struct XenoActor * actor);
    extern s32 x3_roboParamGetScaledValue(BattleActor * actor);
    extern void x3_actorOwnerHandleRelease(BattleActor * actor, s32 scaledValue, s32 zero, s32 one);
    extern void x3_counterBlockIncrementCharge(void);
    extern void x3_battleEpAddClamped(BattleActor * actor, s32 delta);
    extern void x3_battleHpAddClamped(BattleActor * actor, s32 delta);
    extern void x3_battleActorPostResetEvents(BattleActor * actor);
    extern s32 gRoboFlowPhase;
    BattleActor *actor;
    BattleStats *battleStats;
    s32 poolBonus;
    u64 effectFlags;
    s32 scaledValue;

    actor = x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 379);
    effectFlags =
        ((u64)(x3_sefActorFlagsGet(actor->battleUnit != 0 ? actor->battleUnit->motionActor : 0) << 0x20)) >> 0x20;
    if (effectFlags & 1) {
        if ((actor->actorFlags & 0x20000) == 0) {
            scaledValue = x3_roboParamGetScaledValue(actor);
            x3_actorOwnerHandleRelease(actor, scaledValue, 0, 1);
            x3_counterBlockIncrementCharge();
            actor->battleUnit->targetingFlags |= 0x2000;
            battleStats = actor->battleUnit != 0 ? actor->battleUnit->stats : 0;
            x3_battleEpAddClamped(actor, -battleStats->maxEp);
            x3_battleHpAddClamped(actor, scaledValue);
            if (x3_unitPoolBonusGet(actor->battleUnit, 13, 4, &poolBonus) != 0) {
                x3_calcStatReset(actor->battleUnit, 0, -1);
                x3_calcStatReset(actor->battleUnit, 1, -1);
                x3_battleActorPostResetEvents(actor);
            }
            x3_publishEntryRecords();
        }
    }
    if (effectFlags & 2) {
        actor->actorFlags &= ~0x20000;
        gRoboFlowPhase = 1;
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 421);
    }
}

s32 x3_entryQueueHasItems();

/* Sets the flow phase to 1 and the flow state to 0 when the entry queue is empty. */
void x3_roboBattleFlowSetScriptOnIdle(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);

    if (x3_entryQueueHasItems() == 0) {
        gRoboFlowPhase = 1;
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x1AF);
    }
}

/* Ends the attack sequence, sets the movie script state to 1 and the flow state to 0. */
void x3_roboBattleFlowRunSeqSetScript(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);

    x3_roboAttackSeqEnd();
    gRoboFlowPhase = 1;
    x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x1BA);
}

/* Sets the flow phase to 1 and the flow state to 0 when no sound slot is busy. */
void x3_roboBattleFlowSetScriptOnFlag(void) {
    extern void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);

    if (x3_faceCutInsAllFree() != 0) {
        gRoboFlowPhase = 1;
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x1C3);
    }
}

/* Battle phase step: the first phase either asserts on the flag word or sets up the units; the later phases skip,
 * flush the entry queue or resume once the phase reaches 60, and every call counts the phase up. */
void x3_roboBattleFlowPlayerWin(s32 *flowStep) {
    extern s32 x3_roboBattleFlowSkipRequested(void);
    extern void x3_roboEffectsCleanup(s32 active);
    extern void x3_entryDrainThenTeardown(void);
    extern s32 x3_roboOrderCursorKey(void);
    extern void *x3_roboBattleUnitGet(u32 unitId, const char *file, s32 line);
    extern int x3_roboCurrentIsPlayer(BattleActor * actor);
    extern s32 x3_battleActorHasUnitHandle(BattleActor * actor);
    extern void x3_battleCameraShotSet(s32 mode, BattleActor * actor, BattleActor * target, const char *file, s32 line);
    extern void x3_battleActorSetPosition(BattleActor * actor, const Vector4 *src);
    extern void x3_battleActorFaceHome(BattleActor * actor, s32 mode);
    extern void x3_battleActorHide(BattleActor * actor);
    extern void x3_battleActorApplyModeFlags(BattleActor * actor, s32 actionFlags);
    extern void x3_battleActorStateSet(BattleActor * actor, s32 state, const char *file, s32 line);
    extern void x3_entryQueueFlushDefault(void);
    extern void x3_roboResumeRequest(s32 request);
    BattleActor *actor;
    Vector4 pos;
    s32 i;

    if (*flowStep == 0) {
        if ((x3_gBattleRequest.battleFlags & 4) != 0) {
            x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 463, x3_gRoboEventEffectSkipText);
            *flowStep = 60;
        } else {
            x3_roboEffectsCleanup(1);
            actor = 0;
            x3_entryDrainThenTeardown();
            if (x3_roboOrderCursorKey() != -1) {
                actor = x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 473);
                if (x3_roboCurrentIsPlayer(actor) == 0) {
                    actor = 0;
                }
            }
            if (actor == 0) {
                for (i = 0; i < 13; i++) {
                    actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 482);
                    if (x3_battleActorHasUnitHandle(actor) != 0) {
                        break;
                    }
                }
            }
            x3_battleCameraShotSet(25, actor, 0, x3_gRoboBattleFlowSourceFile, 489);
            for (i = 0; i < 4; i++) {
                actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 493);
                if (x3_battleActorHasUnitHandle(actor) != 0) {
                    QuadwordCopy(&pos, &actor->homePosition);
                    pos.y = 0.0f;
                    x3_battleActorStateReset(actor, 0);
                    x3_battleActorSetPosition(actor, &pos);
                    x3_battleActorFaceHome(actor, 1);
                    x3_battleActorHide(actor);
                    x3_battleActorApplyModeFlags(actor, 0);
                    x3_battleActorStateSet(actor, 1, 0, 0);
                }
            }
        }
    } else if (*flowStep >= 30) {
        if (*flowStep < 40) {
            if (x3_roboBattleFlowSkipRequested() != 0) {
                x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 520, x3_gRoboUserEffectSkipText);
                *flowStep = 60;
            }
        } else if (*flowStep < 60) {
            if (*flowStep == 50) {
                x3_entryQueueFlushDefault();
            }
        } else {
            x3_roboResumeRequest(1);
            x3_roboBattleFlowSetState(4, x3_gRoboBattleFlowSourceFile, 532);
        }
    }
    (*flowStep)++;
}

/* Battle phase step: the first phase activates the flow, drains the entries, picks the target and resets the units;
 * later phases count up to 60 and then resume and set state 4. */
void x3_roboBattleFlowPlayerLose(s32 *flowStep) {
    extern void x3_roboEffectsCleanup(s32 active);
    extern void x3_entryDrainThenTeardown(void);
    extern s32 x3_roboOrderCursorKey(void);
    extern void *x3_roboBattleUnitGet(u32 unitId, const char *file, s32 line);
    extern s32 x3_roboCurrentIsEnemy(BattleActor * actor);
    extern s32 x3_battleActorHasUnitHandle(BattleActor * actor);
    extern void x3_battleCameraShotSet(s32 mode, BattleActor * actor, BattleActor * target, const char *file, s32 line);
    extern void x3_battleActorSetPosition(BattleActor * actor, const Vector4 *src);
    extern void x3_battleActorFaceHome(BattleActor * actor, s32 mode);
    extern void x3_battleActorHide(BattleActor * actor);
    extern void x3_battleActorApplyModeFlags(BattleActor * actor, s32 actionFlags);
    extern void x3_battleActorStateSet(BattleActor * actor, s32 state, const char *file, s32 line);
    extern void x3_roboResumeRequest(s32 request);
    BattleActor *actor;
    Vector4 pos;
    s32 i;

    if (*flowStep == 0) {
        x3_roboEffectsCleanup(1);
        actor = 0;
        x3_entryDrainThenTeardown();
        if (x3_roboOrderCursorKey() != -1) {
            actor = x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 551);
            if (x3_roboCurrentIsEnemy(actor) == 0) {
                actor = 0;
            }
        }
        if (actor == 0) {
            for (i = 0; i < 13; i++) {
                actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 560);
                if (x3_battleActorHasUnitHandle(actor) != 0) {
                    break;
                }
            }
        }
        x3_battleCameraShotSet(26, actor, 0, x3_gRoboBattleFlowSourceFile, 567);
        for (i = 4; i < 13; i++) {
            actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 571);
            if (x3_battleActorHasUnitHandle(actor) != 0) {
                QuadwordCopy(&pos, &actor->homePosition);
                pos.y = 0.0f;
                x3_battleActorStateReset(actor, 0);
                x3_battleActorSetPosition(actor, &pos);
                x3_battleActorFaceHome(actor, 1);
                x3_battleActorHide(actor);
                x3_battleActorApplyModeFlags(actor, 0);
                x3_battleActorStateSet(actor, 1, 0, 0);
            }
        }
        (*flowStep)++;
    } else if (*flowStep < 60) {
        x3_padGetPortData(0);
        (*flowStep)++;
    } else {
        x3_roboResumeRequest(2);
        x3_roboBattleFlowSetState(4, x3_gRoboBattleFlowSourceFile, 598);
    }
}

/* Phase 0 drains the entry queue and starts the default entry, then sets up the four battle units; later phases step
 * the phase counter up to 30, then resume and set state 4. */
void x3_roboBattleFlowPlayerEscape(s32 *flowStep) {
    extern void x3_entryDrainThenTeardown(void);
    extern void x3_roboResumeRequest(s32 request);
    BattleActor *actor;
    Vector4 homeCopy;
    s32 i;

    if (*flowStep == 0) {
        x3_entryDrainThenTeardown();
        x3_battleEntryStartDefault(x3_stringTableEntryGet(40));
        for (i = 0; i < 4; i++) {
            actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 618);
            if (x3_battleActorHasUnitHandle(actor) != 0) {
                x3_battleActorApplyPendingHalfTurn(actor);
                QuadwordCopy(&homeCopy, &actor->homeRotation.vector);
                x3_vectorRowsInit(&actor->vectorRows, x3_gRoboFlowEscapeKeys, 2, &homeCopy, 1.0f);
                x3_battleActorFaceHome(actor, 1);
                x3_battleActorStateSet(actor, 34, 0, 0);
            }
        }
        *flowStep = 1;
    } else if (*flowStep < 30) {
        *flowStep = *flowStep + 1;
    } else {
        x3_roboResumeRequest(3);
        x3_roboBattleFlowSetState(4, x3_gRoboBattleFlowSourceFile, 638);
    }
}

/* Pushes the party 75 units forward and resumes action 4: phase 0 gathers the four battle units, each unit with a
 * handle gets its pending half turn applied, its vector rows initialized and its dispatch mode set. Later phases step
 * the phase counter up to 21, then resume and set state 4. */
void x3_roboBattleFlowPlayerAdvance(s32 *flowStep) {
    extern void x3_roboResumeRequest(s32 request);
    BattleActor *actor;
    Vector4 homeCopy;
    s32 i;

    if (*flowStep == 0) {
        for (i = 0; i < 4; i++) {
            actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 655);
            if (x3_battleActorHasUnitHandle(actor) != 0) {
                x3_battleActorApplyPendingHalfTurn(actor);
                QuadwordCopy(&homeCopy, &actor->homeRotation.vector);
                x3_vectorRowsInit(&actor->vectorRows, x3_gRoboFlowAdvanceKeys, 2, &homeCopy, 1.0f);
                x3_battleActorFaceHome(actor, 1);
            }
        }
        *flowStep = 1;
    } else if (*flowStep < 21) {
        *flowStep = *flowStep + 1;
    } else {
        x3_roboResumeRequest(4);
        x3_roboBattleFlowSetState(4, x3_gRoboBattleFlowSourceFile, 674);
    }
}

/* Sets the flow state: stores the table row of level (enter and leave callbacks) and clears the counter. The two
 * flags are set only for level 0. */
void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line) {
    RoboBattleFlowState *flow = &gRoboBattleFlowState;

    if ((unsigned int)level >= 13) {
        x3_assertFailed(x3_gRoboStateAssertMessage, x3_gRoboBattleFlowSourceFile, 711);
    }
    flow->stateFrames = 0;
    flow->enterCallback = x3_gRoboBattleFlowStateTable[level * 3];
    /* kept: the parenthesized [1] of the table row decides the emitted load (level * 3 + 1 is not STRICT). */
    flow->leaveCallback = (&x3_gRoboBattleFlowStateTable[level * 3])[1];
    if (level == 0) {
        flow->isStartState = 1;
        flow->isStartStateCopy = 1;
    } else {
        flow->isStartState = 0;
        flow->isStartStateCopy = 0;
    }
}

/* Clears the 0x8000 flag of each battle unit, applies its pending half turn, then ends the turn. */
void x3_roboBattleFlowEndTurnUnits(void) {
    extern void x3_battleActiveRecordsRebuild(void);
    extern void x3_roboUnitTableSerialBump(void);
    s32 i;
    BattleActor *actor;

    x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 0x2E1, x3_gRoboAllUnitsDoneText);
    for (i = 0; i < 13; i++) {
        actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 0x2E4);
        if (x3_battleActorHasUnitHandle(actor) != 0) {
            actor->actorFlags &= ~0x8000;
            x3_battleActorApplyPendingHalfTurn(actor);
        }
    }
    x3_battleActiveRecordsRebuild();
    x3_roboUnitTableSerialBump();
}

s32 x3_padPressedAll(PadRecord *padPortData, s32 mask);

/* 1 when circle, cross, select or start is pressed on pad 0 (the skip buttons), else 0. */
s32 x3_roboBattleFlowSkipRequested(void) {
    PadRecord *padPortData;
    s32 skipRequested;

    padPortData = x3_padGetPortData(0);
    if ((x3_padPressedAll(padPortData, PAD_CIRCLE) != 0) || (x3_padPressedAll(padPortData, PAD_CROSS) != 0) ||
        (x3_padPressedAll(padPortData, PAD_SELECT) != 0) ||
        (skipRequested = x3_padPressedAll(padPortData, PAD_START), (skipRequested != 0))) {
        skipRequested = 1;
    }
    return skipRequested;
}

/* Clears the three flow slots and sets the flow phase to 2. */
void x3_roboBattleFlowResetSlots(void) {
    RoboBattleFlowState *flow = &gRoboBattleFlowState;

    memset(flow->flowSlots, 0, sizeof(flow->flowSlots));
    flow->flowPhase = 2;
}

/* The battle flow block from +0x14 on, for the dead-seq wait of roboBattleFlowDeadSeqWait. */
typedef struct RoboBattleDeadWait {
    unsigned char unmodeled_00[0x14];
    s32 flowPhase;
    s32 waitPhase;
    BattleActor *waitActor;
    float waitTimer;
} RoboBattleDeadWait;

/* Starts the dead sequence wait for the current unit when no dead sequence is in progress. */
void x3_roboBattleFlowDeadWaitStart(void) {
    extern s32 x3_roboOrderCursorKey(void);
    extern s32 x3_roboDeadseqNoneInProgress(void);
    extern s32 x3_battleActorCountdownCheck(BattleActor * actor);
    extern void x3_battleActorEndAction(BattleActor * actor);
    RoboBattleDeadWait *wait;
    BattleActor *actor;

    wait = (RoboBattleDeadWait *)&gRoboBattleFlowState;
    if (x3_roboDeadseqNoneInProgress() != 0) {
        actor = x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 0x31D);
        if (x3_roboOrderCursorKey() != -1) {
            x3_battleActorEndAction(x3_roboBattleUnitGet(x3_roboOrderCursorKey(), x3_gRoboBattleFlowSourceFile, 0x321));
        }
        if (x3_battleActorCountdownCheck(actor) != 0) {
            wait->waitPhase = 1;
            wait->waitActor = actor;
            wait->waitTimer = 50.0f;
            wait->flowPhase = 3;
        } else {
            gRoboBattleFlowState.flowPhase = 4;
        }
    }
}

/* Runs the dead-seq wait of the battle flow block: the timer shrinks by the camera scale, then the dead sequence
 * starts. */
void x3_roboBattleFlowDeadWaitTick(void) {
    extern float x3_xglCameraGetFrameStep(void);
    extern s32 x3_roboDeadseqNoneInProgress(void);
    extern void x3_roboDeadseqStart(BattleActor * actor);
    RoboBattleDeadWait *wait;
    BattleActor *actor;
    float scale;
    float timer;

    wait = (RoboBattleDeadWait *)&gRoboBattleFlowState;
    if (wait->waitPhase == 1) {
        scale = x3_xglCameraGetFrameStep();
        timer = wait->waitTimer - scale;
        wait->waitTimer = timer;
        if (timer <= 0.0f) {
            actor = wait->waitActor;
            if (ROBO_ACTOR_STATS(actor)->hp == 0) {
                x3_roboDeadseqStart(actor);
            }
            wait->waitPhase = 2;
        }
    }
    if (wait->waitPhase == 2) {
        if (x3_roboDeadseqNoneInProgress() != 0) {
            gRoboBattleFlowState.flowPhase = 4;
        }
    }
}

/* Starts the dead-seq wait for the units that have no pending record; the flagged units pick the next flow state. */
void x3_roboBattleFlowSelectEndState(void) {
    extern void x3_battleActorRetireDeadSeq(BattleActor * actor);
    extern void *x3_roboBattleUnitGet(u32 battleSlotIndex, const char *callerFile, s32 callerLine);
    extern s32 gRoboFlowPhase;
    s32 i;
    s32 flaggedFront;
    s32 flaggedBack;
    BattleActor *actor;

    flaggedFront = 0;
    flaggedBack = 0;
    for (i = 0; i < 13; i++) {
        x3_battleActorRetireDeadSeq(x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 0x359));
    }
    for (i = 0; i < 13; i++) {
        actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 0x35D);
        if ((*(u64 *)&actor->name & 0x40100000000ULL) == 0x100000000ULL) {
            if (i < 4) {
                flaggedFront = 1;
            } else {
                flaggedBack = 1;
            }
        }
    }
    if (flaggedFront == 0) {
        gRoboFlowPhase = 8;
        x3_roboBattleFlowSetState(11, x3_gRoboBattleFlowSourceFile, 0x371);
    } else if (flaggedBack == 0) {
        gRoboFlowPhase = 8;
        x3_roboBattleFlowSetState(10, x3_gRoboBattleFlowSourceFile, 0x37A);
    } else {
        gRoboFlowPhase = 5;
        x3_roboBattleFlowSetState(0, x3_gRoboBattleFlowSourceFile, 0x383);
    }
}

/* The battle unit's motion actor, at +0x2B4 of the BattleUnit the actor points to. */
typedef struct RoboBattleUnitMotion {
    unsigned char unmodeled_00[0x2B4];
    void *motionActor;
} RoboBattleUnitMotion;

/* Sorts the battle units with a motion actor into the front and back counters, then records the flagged units. */
void x3_roboBattleFlowReserveUnits(void) {
    extern void x3_roboSoftResetAllowClear(void);
    extern void x3_battleSourceIdListClear(void);
    extern void *x3_roboBattleUnitGet(u32 battleSlotIndex, const char *callerFile, s32 callerLine);
    extern void x3_roboActorBindGameOverEntry(BattleActor * actor);
    extern void x3_appendEntryRecord(void *record);
    extern void x3_flushRecordList(void);
    extern void x3_debugLogSourcePosition(const char *file, s32 line, const char *format, ...);
    extern const char x3_gRoboReserveRequestFormat[];
    extern s32 gRoboFlowPhase;
    s32 i;
    s32 battleSlot;
    s32 remainingFront;
    s32 remainingBack;
    BattleActor *actor;

    x3_roboSoftResetAllowClear();
    remainingFront = 3;
    remainingBack = 5;
    for (i = 0; i < 13; i++) {
        BattleActor *scanned;

        scanned = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 915);
        if (scanned != 0 && scanned->battleUnit != 0 &&
            ((RoboBattleUnitMotion *)scanned->battleUnit)->motionActor != 0) {
            if (i < 4) {
                remainingFront--;
            } else {
                remainingBack--;
            }
        }
    }
    x3_battleSourceIdListClear();
    i = 0;
    for (;;) {
        if (i >= 4) {
            break;
        }
        actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 931);
        battleSlot = i;
        i++;
        if (remainingFront <= 0) {
            break;
        }
        if ((*(unsigned long long *)&actor->name & 0x40300000000ULL) == 0x100000000ULL) {
            remainingFront--;
            x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 938, x3_gRoboReserveRequestFormat, battleSlot);
            x3_roboActorBindGameOverEntry(actor);
            x3_appendEntryRecord(actor);
        }
    }
    i = 4;
    while (i < 13) {
        actor = x3_roboBattleUnitGet(i, x3_gRoboBattleFlowSourceFile, 948);
        battleSlot = i;
        i++;
        if (remainingBack <= 0) {
            break;
        }
        if ((*(unsigned long long *)&actor->name & 0x40300000000ULL) == 0x100000000ULL) {
            remainingBack--;
            x3_debugLogSourcePosition(x3_gRoboBattleFlowSourceFile, 955, x3_gRoboReserveRequestFormat, battleSlot);
            x3_roboActorBindGameOverEntry(actor);
            x3_appendEntryRecord(actor);
        }
    }
    x3_flushRecordList();
    gRoboFlowPhase = 6;
}

void x3_roboSoftResetAllowSet();
s32 x3_RgDispModelIsBusy();

/* Once the display model is idle, reserves every battle unit, marks the battle ended and sets the flow
 * phase to 7 (kept: the state value is the original's). */
void x3_roboBattleFlowFinishAllUnits(void) {
    s32 unitId;
    BattleActor *battleUnit;

    if (x3_RgDispModelIsBusy() == 0) {
        for (unitId = 0; unitId < ROBO_BATTLE_UNIT_COUNT; unitId++) {
            battleUnit = x3_roboBattleUnitGet(unitId, x3_gRoboBattleFlowSourceFile, 0x3D2);
            x3_roboBattleReserveReplace(battleUnit);
        }
        x3_roboSoftResetAllowSet();
        gRoboFlowPhase = 7;
    }
}

/* The flow phase: the after-action phase of the flow record. */
s32 x3_roboFlowPhaseGet(void) {
    return gRoboFlowPhase;
}

s32 x3_roboFlowPhaseGet(void);

/* 1 when the flow phase is 0 (no after-action phase is running). */
s32 x3_roboFlowPhaseIsIdle(void) {
    return x3_roboFlowPhaseGet() == 0;
}
