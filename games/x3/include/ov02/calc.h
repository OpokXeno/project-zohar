/* header_harvest: hand-maintained (the functions of ov02/calc). */
#ifndef INCLUDE_OV02_CALC_H
#define INCLUDE_OV02_CALC_H

#include "main/battle_shared.h"
#include "shared.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"

void x3_battleEntryClearPools(void);
void x3_calcPara2Org(void);

void x3_battleEntryCopy(BattleStats *keySlot, BattleStats *ownerPoolEntry);
BattleStats *x3_battleEntryAcquire(void *unused, int key);
int x3_battleEntryRelease(BattleUnit *owner);
void x3_calcPara2OrgSub(BattleUnit *owner);
void x3_unitSideInitEntry(BattleUnit *owner, s32 key);
BattleStats *x3_battleEntryFindByKey(int key);
void x3_battleEntryLoadBase(BattleStats *poolRow, s32 key);
BattleStats *x3_battleEntrySlot(int key);
BattleUnit *x3_unitSideGet(s32 unitId);
BattleUnit *x3_unitSideTouch(s32 unitId);

#endif /* INCLUDE_OV02_CALC_H */
