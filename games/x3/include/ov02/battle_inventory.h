/* header_harvest: hand-maintained (the functions of ov02/battle_inventory). */
#ifndef INCLUDE_OV02_BATTLE_INVENTORY_H
#define INCLUDE_OV02_BATTLE_INVENTORY_H

#include "shared.h"

u16 x3_battleCharacterMaskGet(s32 tableRow);
s32 x3_battleItemCountGet(s32 itemId);
void x3_battleInventoryTakeOne(s32 category, s32 itemId);
void x3_battleInventoryAddOne(s32 category, s32 itemId);

#endif /* INCLUDE_OV02_BATTLE_INVENTORY_H */
