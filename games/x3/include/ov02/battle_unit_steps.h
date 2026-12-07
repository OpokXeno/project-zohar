/* header_harvest: hand-maintained (the functions of ov02/battle_unit_steps). */
#ifndef INCLUDE_OV02_BATTLE_UNIT_STEPS_H
#define INCLUDE_OV02_BATTLE_UNIT_STEPS_H

#include "shared.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"

void x3_unitApplyPoolItem(BattleUnit *unit, s32 item);
void x3_unitApplyEquippedItems(BattleUnit *unit);

#endif /* INCLUDE_OV02_BATTLE_UNIT_STEPS_H */
