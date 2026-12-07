/* header_harvest: hand-maintained (the functions of ov02/battle_task). */
#ifndef INCLUDE_OV02_BATTLE_TASK_H
#define INCLUDE_OV02_BATTLE_TASK_H

#include "shared.h"

void *x3_battleTaskClaim(void);
void x3_battleTaskClearAll(void);
void x3_battleTaskRunDraw(void);
void x3_battleTaskRunUpdate(void);

#endif /* INCLUDE_OV02_BATTLE_TASK_H */
