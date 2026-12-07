/* header_harvest: hand-maintained (the functions of ov02/mons_slot_run). */
#ifndef INCLUDE_OV02_BATTLEMAPRECORDS_H
#define INCLUDE_OV02_BATTLEMAPRECORDS_H

#include "ov02/battle_slot.h"

#include "shared.h"

void x3_battleTaskRelease(void *task);
void x3_battleMapRecordsClear(void);
void x3_battleMapRecordsDraw(void);
void x3_battleMapRecordsUpdate(void);
CallbackSlot *x3_battleMapRecordClaim(void);

#endif /* INCLUDE_OV02_BATTLEMAPRECORDS_H */
