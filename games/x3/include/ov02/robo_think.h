#ifndef INCLUDE_OV02_ROBO_THINK_H
#define INCLUDE_OV02_ROBO_THINK_H

#include "ov02/robo.h"

struct SbThread;

/* Functions of ov02/robo_think. */
int x3_roboScriptNativeDamageKind(struct SbThread *thread, int *status);
void x3_sbRegisterNativeOwner(void);
void x3_roboDebugLog(const char *file, s32 line, const char *format, ...);
void x3_roboThinkActor(BattleActor *roboActor);
void x3_roboNoOp(BattleActor *actor);
s32 x3_roboCollectSideTargets(BattleActor *roboActor, s32 sameSide, s32 *targets, s32 capacity);
s32 x3_roboCollectOwnSide(BattleActor *roboActor, s32 *targets, s32 capacity);
s32 x3_roboCollectOtherSide(BattleActor *roboActor, s32 *targets, s32 capacity);
s32 x3_roboCollectAffordableWeapons(BattleActor *roboActor, RoboWeaponEntry *weaponEntries, s32 capacity);
s32 x3_roboPairStatDelta(const void *leftSlot, const void *rightSlot);
s32 x3_roboLevelDeltaChance(BattleActor *roboActor);
CombatCommand *x3_roboUnitOwnedStat(BattleActor *roboActor, s32 statId);
s32 x3_roboUnitOwnedStatMask(BattleActor *roboActor);
s32 x3_roboFindOwnedStatId(BattleActor *roboActor, s32 actionMask, s32 requireFlag);
void x3_roboStartModeAction(BattleActor *roboActor, s32 actionMode);
void x3_roboQueueWeaponCommands(BattleActor *roboActor, s32 actionMode);
void x3_roboQueueRandomWeapon(BattleActor *roboActor);
void x3_roboQueueAttackRoll(BattleActor *roboActor);
void x3_roboUnitDangerPercent(BattleActor *roboActor, const ScalarKey *keys, s32 keyCount, s32 *thresholdOut, s32 *percentOut);
s32 x3_roboAverageHitThreshold(BattleActor *roboActor, const ScalarKey *keys, s32 keyCount, s32 *thresholdOut, s32 *percentOut);
void x3_roboUnitApplyFirstOwned(BattleActor *roboActor, BattleActor *targetActor, const s32 *statIdList, s32 statIdCount);
void x3_roboThinkPartyHeal(BattleActor *roboActor, const ScalarKey *keys, s32 keyCount);
void x3_roboThinkHealMostEndangered(BattleActor *roboActor, s32 restartFlag, const ScalarKey *keys, s32 keyCount);
void x3_roboThinkCureStatus(BattleActor *roboActor, s32 chancePercent);
void x3_roboThinkAnimaOrSpecial(BattleActor *roboActor, s32 chance);
void x3_roboPickRandomTarget(BattleActor *roboActor);
void x3_roboPickActiveTarget(BattleActor *roboActor);
void x3_roboPickTargetByRank(BattleActor *roboActor, s32 useLast);
void x3_roboSelectTargetByMode(BattleActor *roboActor, u32 targetMode);

#endif
