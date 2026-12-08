/* header_harvest: hand-maintained (the functions of ov02/battle_boost_roll). */
#ifndef INCLUDE_OV02_BATTLE_BOOST_ROLL_H
#define INCLUDE_OV02_BATTLE_BOOST_ROLL_H

#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_unitRollBoostByEntry(BattleUnit *unit);
void x3_battleUnitBoostHookEmpty(BattleUnit *unit);
void x3_unitRollBoost(BattleUnit *owner, s32 percent);

#endif /* INCLUDE_OV02_BATTLE_BOOST_ROLL_H */
