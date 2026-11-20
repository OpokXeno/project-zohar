#ifndef INCLUDE_OV01_UNIT_TBL_H
#define INCLUDE_OV01_UNIT_TBL_H

#include "ov01/unit_cmd.h"

/* Functions of src/ov01/unit_tbl.c that other files call: the table of the unit objects (players, then enemies). */

/* Side argument of unitTblGet and the count helpers: players, enemies, or anything else for both tables. */
enum { UNIT_SIDE_PLAYER = 0, UNIT_SIDE_ENEMY = 1, UNIT_SIDE_ALL = 2 };

int x2_unitTblGet(int side, BattleUnit ***table);
int x2_unitTblSet(int side, BattleUnit *object);
int x2_unitTblRemove(BattleUnit *object);
int x2_unitNumGet(int side);
int x2_unitLiveNumGet(int side);
int x2_unitLiveNumGet2(int side);
int x2_unitDownNumGet(int side);
int x2_busyUnitChk(int side);
int x2_unitNumBusyGet(int side);
int x2_unitNoGet(BattleUnit *target);
BattleUnit *x2_unitPtrGet(int index);

#endif /* INCLUDE_OV01_UNIT_TBL_H */
