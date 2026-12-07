/* header_harvest: hand-maintained (the functions of ov02/battle_action_state). */
#ifndef INCLUDE_OV02_BATTLE_ACTION_STATE_H
#define INCLUDE_OV02_BATTLE_ACTION_STATE_H

#include "ov02/calc_hit.h"
#include "shared.h"
#include "ov02/unit_tbl.h"

void x3_combatSessionSetupChain(CombatSession *state);
void x3_battleStateEnterStep2(CombatSession *session);
void x3_battleStateEnterStep3(CombatSession *session);
void x3_unitShowTurnDamage(BattleUnit *unit, s32 value, s32 mode);
void x3_unitPayCommandCost(BattleUnit *unit, BattleCommand *request);
void x3_battleActionBlockStart(CombatSession *session);

#endif /* INCLUDE_OV02_BATTLE_ACTION_STATE_H */
