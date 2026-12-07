#ifndef INCLUDE_OV02_ROBO_ATTACKSEQ_STATE_H
#define INCLUDE_OV02_ROBO_ATTACKSEQ_STATE_H

#include "ov02/robo.h"
#include "ov02/calc_hit.h"

/* Functions of ov02/robo_attackseq_state. */
void x3_roboCommandSubmitFromHome(BattleActor *actor);
void x3_roboCommandSubmitQueued(BattleActor *commandUnit);
void x3_roboCommandSubmitLookup(BattleActor *commandUnit, s32 paramIndex);
void x3_roboCommandSubmitSlot(BattleActor *commandUnit);
void x3_roboEmptyCallback(void);
s32 x3_roboStatusNone(void);
void x3_combatSessionBeginCommand(BattleActor *actor, CombatCommand *tech, s32 commandId);
void x3_roboRecordAddActor(BattleActor *actor);
s32 x3_roboSessionTargetEvades(void);
s32 x3_roboSessionCanCounter(void);
void x3_roboRecordApplyActors(void);
void x3_roboAttackSeqUpdateCombination(void);
s32 x3_roboActorsHaveHeightGap(BattleActor *lowActor, BattleActor *highActor);
void x3_roboAttackSeqBeginEvasion(void);
void x3_roboAttackSeqApplyParams(void);
void x3_roboAttackSeqStartSwappedFlagsOne(void);
void x3_roboAttackSeqBeginCounter(void);
void x3_roboAttackSeqStartSwappedFlagsTwo(void);
void x3_roboAttackSpawnEffect(BattleActor *actor, BattleActor *targetActor, CombatCommand *tech, CombatTarget *targetSlot);
void x3_roboAttackSeqApplyHit(BattleActor *actor, CombatTarget *tgt);
void x3_roboAttackSeqDamageHit(BattleActor *actor, BattleActor *other, BattleActor *partner, BattleCombatant *attackerRecord, CombatTarget *target);
void x3_roboTargetStartVectorRows(BattleActor *attacker, BattleActor *targetActor, f32 scale);
void x3_roboBattleClearMode(void);
s32 x3_roboActorsAreNear(BattleActor *firstActor, BattleActor *secondActor);
void x3_roboAttackSeqResetPending(void);
void x3_roboAttackSeqPlaceActors(s32 fixedDistance);
s32 x3_roboActorTableRelease(void);
void x3_roboAttackSeqPoll(void);
void x3_roboAttackSeqPlayActionEntry(void);
void x3_roboAttackSeqStartEffects(void);
void x3_roboAttackSeqUpdateMotion(void);
void x3_roboAttackSeqUpdateTargets(void);
s32 x3_roboAttackSeqIsStartReady(void);
void x3_roboAttackSeqUpdateAnalyze(void);
void x3_roboAttackSeqStartNextRound(void);
void x3_roboAttackSeqSelectState(s32 stateIndex, s32 idleFrameValue, const char *file, s32 line);
void x3_roboCommandSubmit(s32 attackKind, BattleActor *actor, BattleActor *target, CombatCommand *tech, const char *name, s32 commandId, s32 actionEntryNumber, s32 queueAtStart, s32 moveSelectBit3);
void x3_roboRecordShowActors(void);
void x3_roboAttackSeqStartAttackerScript(void);
void x3_roboAttackSeqStartMoveScript(BattleActor *targetActor, s32 category);
void x3_roboAttackSeqStart(BattleActor *targetActor);
void x3_roboAttackSeqSetupFlags(BattleActor *firstActor, BattleActor *secondActor, CombatCommand *slotCommand);
s32 x3_roboAttackSeqRetargetPlayer(BattleActor *actor);

#endif
