/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_ORDER_H
#define INCLUDE_OV02_ROBO_ORDER_H

/* The turn order of ov02/robo_order. */

int x3_roboOrderStart(int mode);
int x3_roboOrderGetCounter(void);
int x3_roboOrderGetCursor(void);
int x3_roboSpecialFlagsGet(void);
void x3_roboOrderAppend(int slot);

#endif
