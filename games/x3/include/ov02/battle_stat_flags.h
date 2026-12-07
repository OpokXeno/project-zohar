/* header_harvest: hand-maintained (the functions of ov02/battle_stat_flags). */
#ifndef INCLUDE_OV02_BATTLE_STAT_FLAGS_H
#define INCLUDE_OV02_BATTLE_STAT_FLAGS_H

#include "ov02/unit_tbl.h"
#include "shared.h"
#include "ov02/calc_hit.h"

s32 x3_statCodeFromIndex(s32 statNumber);
s32 x3_statFlagBitIndex(u32 mask);
void x3_calcStatSetBit(BattleUnit *battleUnit, s32 row, s32 statMask, s32 bitIndex);
void x3_calcStatClearBit(BattleUnit *battleUnit, s32 row, s32 statMaskUnused, s32 bitIndex);
/* Auto-revive of the defeated units that carry a revive status (row 1, bits 1 and 2). */
void x3_battleUnitsAutoRevive(void);

void x3_unitTurnEndDrains(BattleUnit *battleUnit, CombatTarget *target);
int x3_calcStatGet(BattleUnit *battleUnit, int row, int statMask);
void x3_calcStatReset(BattleUnit *battleUnit, int row, int statMask);
s32 x3_calcStatRowMask(BattleUnit *battleUnit, s32 row);
void x3_calcStatSet(BattleUnit *unit, s32 row, s32 statMask);
void x3_calcStatTurn(BattleUnit *battleUnit);

#endif /* INCLUDE_OV02_BATTLE_STAT_FLAGS_H */
