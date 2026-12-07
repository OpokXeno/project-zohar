/* header_harvest: hand-maintained (the functions of ov02/unit_side_table). */
#ifndef INCLUDE_OV02_UNIT_SIDE_TABLE_H
#define INCLUDE_OV02_UNIT_SIDE_TABLE_H

#include "shared.h"
#include "ov02/unit_tbl.h"

struct BattleMapRecord;
void x3_battleMapRecordRelease(struct BattleMapRecord *mapRecord);
void x3_battleClearTaskAndSlotTables(void);
void x3_battleResetCallbacksAndTables(void);
void x3_battleRunUpdateAll(void);
void x3_unitSideRelease(struct BattleUnit *battleUnit);
BattleUnit *x3_unitSideClaim(void);

#endif /* INCLUDE_OV02_UNIT_SIDE_TABLE_H */
