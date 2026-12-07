/* header_harvest: hand-maintained (the functions of ov02/battle_target). */
#ifndef INCLUDE_OV02_BATTLE_TARGET_H
#define INCLUDE_OV02_BATTLE_TARGET_H

#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"

s32 x3_combatSessionCollectTargets(BattleCombatant *combatant, BattleUnit *pickedUnit);
s32 x3_unitCanBeTargeted(BattleCombatant *combatant, BattleUnit *unit);
s32 x3_combatSessionPickTargets(BattleCombatant *record, BattleUnit *pickedUnit);

#endif /* INCLUDE_OV02_BATTLE_TARGET_H */
