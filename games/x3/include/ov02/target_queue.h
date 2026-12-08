/* header_harvest: hand-maintained (the functions of ov02/target_queue). */
#ifndef INCLUDE_OV02_TARGET_QUEUE_H
#define INCLUDE_OV02_TARGET_QUEUE_H

#include "ov02/robo.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/calc_hit.h"

void x3_targetQueueClear(void);
void x3_targetQueueShow(BattleUnit *unit);
BattleUnit *x3_targetQueuePeekNext(BattleUnit *unit);
void x3_targetQueueNoOp(void);
BattleUnit *x3_targetQueueCursorTarget(BattleUnit *unit);
void x3_targetQueueBuild(BattleUnit *unit, CombatCommand *entry);

#endif /* INCLUDE_OV02_TARGET_QUEUE_H */
