/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_ORDER_H
#define INCLUDE_OV02_ROBO_ORDER_H

/* The turn order of ov02/robo_order. */

int x3_roboOrderStart(int mode);
int x3_roboOrderGetCounter(void);
int x3_roboOrderGetCursor(void);
int x3_roboSpecialFlagsGet(void);
void x3_roboOrderAppend(int slot);

/* Functions of ov02/robo_order. */
void x3_roboSpecialFlagsSet(s32 unitId);
s32 x3_roboOrderCursorKey(void);
void x3_roboOrderReset(void);
s32 x3_roboOrderCursorOutOfRange(void);
void x3_roboOrderClearKey(s32 key);
s32 x3_roboOrderAdvanceDefault(void);
void x3_roboOrderInsertBefore(s32 key, s32 newKey);
s32 x3_roboOrderEntryKey(s32 orderEntryIndex);
s32 x3_roboOrderEntryFindByKey(s32 key);
s32 x3_roboOrderAdvance(s32 orderMode);
int x3_roboOrderCompare(const void *firstUnitId, const void *secondUnitId);
void x3_roboOrderBuild(s32 orderMode);

#endif
