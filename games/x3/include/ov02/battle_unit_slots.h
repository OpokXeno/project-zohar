/* header_harvest: hand-maintained (the functions of ov02/battle_unit_slots). */
#ifndef INCLUDE_OV02_BATTLE_UNIT_SLOTS_H
#define INCLUDE_OV02_BATTLE_UNIT_SLOTS_H

#include "main/xenoActor.h"
#include "ov02/robo.h"
#include "shared.h"

XenoActor **x3_unitActorTableBuild(void);
BattleStats *x3_unitGetValueById(s32 unitId);
void x3_battleEntryEquip(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
void x3_unitUseEtherOnTargets(s32 unitId, s32 targetId, s32 slotId);
void x3_unitUseItemOnTargets(s32 unused, s32 value, s32 slotNumber);

s32 x3_unitEtherCostGet(s32 unitId, s32 entryId);

#endif /* INCLUDE_OV02_BATTLE_UNIT_SLOTS_H */
