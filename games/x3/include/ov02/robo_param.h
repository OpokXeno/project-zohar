/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_PARAM_H
#define INCLUDE_OV02_ROBO_PARAM_H

/* The record lookups of ov02/robo_param. */

#include "ov02/battle_data_records.h"
#include "ov02/robo.h"

/* The actor's normal tech list: seven tech numbers ("pNorm"). */
short *x3_roboKeyTableEntryGet(BattleActor *actor);
CombatCommand *x3_roboTechGet(int techNumber);
/* Entries of the normal tech list. */
#define ROBO_NORMAL_TECH_COUNT 7
void x3_roboActorModeEnd(BattleActor *actor);
void x3_roboParamSetActive(BattleActor *actor, int isActive);
int x3_roboParamPointsAreFixed(BattleActor *actor);
/* The percent chance roboAttackSeqUpdateCombination rolls against (the chance of a combination attack). */
void x3_roboCombinationChanceGet(BattleActor *actor, int *chance);

/* Functions of ov02/robo_param. */
void x3_roboParamAdjustCurrent(BattleActor *actor, s32 delta);
s32 x3_roboParamCurrentModeCost(BattleActor *actor);
void x3_roboParamAddAnimaPoints(BattleActor *actor, s32 amount);
void x3_roboParamAddDelay(BattleActor *actor, s32 delta);
s16 x3_roboKeySpecialTechGet(BattleActor *actor, s32 statNumber);
s16 x3_roboKeyRecordSecondStat(BattleActor *actor, s32 statNumber);
s32 x3_roboParamGetScaledValue(BattleActor *actor);
s32 x3_roboTechEnCost(BattleActor *actor, CombatCommand *techRecord);
s32 x3_roboParamCanStartMode(BattleActor *actor, s32 modeNumber);
s32 x3_roboModeCostGet(BattleActor *unusedActor, s32 modeNumber);
void x3_roboParamApplyId(BattleActor *actor, s32 id);
s32 x3_roboModeIsActive(BattleActor *actor, s32 mode);
s32 x3_roboParamRollScore(BattleActor *actor);
void x3_roboActorModeClear(BattleActor *actor);
void x3_roboActorModeStart(BattleActor *actor, s32 modeNumber);
void x3_roboModeEffectRelease(BattleActor *actor);
s32 x3_roboKeyEntryValue(BattleActor *actor, const CombatCommand *entry);
s32 x3_roboActorIsManual(BattleActor *actor);
s32 x3_roboParamSumMatching(s32 bonusKind, s32 bonusSubKind, s32 *bonusTotal);

#endif /* INCLUDE_OV02_ROBO_PARAM_H */
