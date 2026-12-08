/* header_harvest: hand-maintained (the functions of ov02/battle_action_pick). */
#ifndef INCLUDE_OV02_BATTLE_ACTION_PICK_H
#define INCLUDE_OV02_BATTLE_ACTION_PICK_H

#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"

s32 x3_unitPickHealSlot(BattleUnit *unit, BattleCommand *result);
void x3_listOwnerPickState(BattleUnit *owner, BattleCommand *pickedState);
void x3_targetPickLinked(BattleUnit *unit, BattleCommand *choice);
void x3_unitPickActionAscending(BattleUnit *unit, BattleCommand *pickedCommand);
void x3_unitPickActionDescending(BattleUnit *unit, BattleCommand *result);

#endif /* INCLUDE_OV02_BATTLE_ACTION_PICK_H */
