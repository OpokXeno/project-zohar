/* header_harvest: hand-maintained (the functions of ov02/battle_sef). */
#ifndef INCLUDE_OV02_BATTLE_SEF_H
#define INCLUDE_OV02_BATTLE_SEF_H

#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/calc_hit.h"

s32 x3_battleAttackCodeFromFlags(s32 attackFlags);
void x3_unitSpawnSef(BattleUnit *battleUnit, s32 category, s32 event);
void x3_unitSendAttackSefs(BattleUnit *battleUnit);
void x3_unitRestartAttackSefs(BattleUnit *battleUnit);
void x3_battleUnitRefreshActionCode(BattleUnit *battleUnit);
void x3_unitUpdateStatSefs(BattleUnit *battleUnit);
void x3_combatSessionSpawnSef(CombatSession *session);

#endif /* INCLUDE_OV02_BATTLE_SEF_H */
