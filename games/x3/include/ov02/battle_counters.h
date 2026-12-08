/* header_harvest: hand-maintained (the functions of ov02/battle_counters). */
#ifndef INCLUDE_OV02_BATTLE_COUNTERS_H
#define INCLUDE_OV02_BATTLE_COUNTERS_H

#include "main/battle_shared.h"
#include "shared.h"
#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"

void x3_battleCountersClear(void);
BattleCounterBlock *x3_battleCountersGet(void);
void x3_counterBlockIncrementBoost(void);
void x3_counterBlockIncrementById(s32 counterId);
void x3_battleCountersAddAction(BattleUnit *actorUnit, CombatCommand *command, s32 id);

#endif /* INCLUDE_OV02_BATTLE_COUNTERS_H */
