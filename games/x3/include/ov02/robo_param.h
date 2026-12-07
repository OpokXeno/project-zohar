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

#endif /* INCLUDE_OV02_ROBO_PARAM_H */
