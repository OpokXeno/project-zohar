/* header_harvest: hand-maintained (the functions of ov02/battle_unit_equip). */
#ifndef INCLUDE_OV02_BATTLE_UNIT_EQUIP_H
#define INCLUDE_OV02_BATTLE_UNIT_EQUIP_H

#include "ov02/battle_data_records.h"

#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_battleEntryWeaponEquip(s32 key, s32 value, s32 index);
void x3_battleUnitApplyStatDeltas(BattleUnit *unit, StatDelta *deltas);
int x3_saveProgressIsLate(void);
void x3_battleUnitApplyEquipment(BattleUnit *unit);

#endif /* INCLUDE_OV02_BATTLE_UNIT_EQUIP_H */
