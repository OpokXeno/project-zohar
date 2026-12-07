/* header_harvest: hand-maintained (the functions of ov02/unit_cmd). */
#ifndef INCLUDE_OV02_UNIT_CMD_H
#define INCLUDE_OV02_UNIT_CMD_H

#include "ov02/unit_tbl.h"
#include "ov02/command_queue.h"
#include "main/saveScreen.h"
#include "shared.h"

void x3_unitReleaseResources(BattleUnit *battleUnit);
int x3_unitCommandQueueDone(BattleUnit *battleUnit);
void x3_unitCommandQueueReset(BattleUnit *battleUnit);
void x3_unitCommandQueuePush(BattleUnit *battleUnit, BattleUnitCommand *command);
void x3_unitClearDrawFlagTree(BattleUnit *battleUnit);
BattleUnit *x3_unitEnemyCreate(int id);
BattleUnit *x3_unitPlayerCreate(int id);
void x3_unitSetChildFlags(BattleUnit *battleUnit);
void x3_unitSetDrawFlagTree(BattleUnit *battleUnit);
void x3_unitSetFacing(BattleUnit *battleUnit, f32 rotationY);
void x3_unitSetPositionPercent(BattleUnit *battleUnit, s32 xPercent, s32 zPercent);
void x3_unitSetTargetPercent(BattleUnit *battleUnit, s32 targetXPercent, s32 targetZPercent);
void x3_unitSnapActorToTarget(BattleUnit *battleUnit);

#endif /* INCLUDE_OV02_UNIT_CMD_H */
