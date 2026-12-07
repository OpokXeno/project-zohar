/* header_harvest: hand-maintained (the functions of ov02/battle_target_pick). */
#ifndef INCLUDE_OV02_BATTLE_TARGET_PICK_H
#define INCLUDE_OV02_BATTLE_TARGET_PICK_H

#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_battleTargetPickLastBroken(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickLastAtQuarter(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickLowestBreak(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickHighestHp(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickHighestBreak(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickLowestHp(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickRandom(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickRandomOrHighestHp(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickRolledHighest(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_battleTargetPickRolledHighestOrLowest(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_targetPickMostSlots(BattleUnit *attacker, BattleCommand *targetChoice);
void x3_targetPickRolled(BattleUnit *attacker, BattleCommand *targetChoice);

#endif /* INCLUDE_OV02_BATTLE_TARGET_PICK_H */
