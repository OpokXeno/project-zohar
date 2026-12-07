/* header_harvest: hand-maintained (the functions of ov02/item_pool_bonus). */
#ifndef INCLUDE_OV02_ITEM_POOL_BONUS_H
#define INCLUDE_OV02_ITEM_POOL_BONUS_H

#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"

s32 x3_unitPoolBonusGet(BattleUnit *unit, s32 kind, s32 subKind, s32 *out);
s32 x3_poolItemMatch(BattleUnit *unit, s32 index, s32 kind, s32 mask, s32 *out);
s32 x3_poolValueAccumulate(s32 arg0, s32 arg1, s32 unused, s32 arg3);

#endif /* INCLUDE_OV02_ITEM_POOL_BONUS_H */
