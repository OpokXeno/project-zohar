#ifndef INCLUDE_OV02_ROBO_HISTORY_H
#define INCLUDE_OV02_ROBO_HISTORY_H

#include "ov02/robo.h"

/* Functions of ov02/robo_history. */
s32 x3_roboCursorMemoryOn(void);
s32 x3_unitCommandSlotActive(BattleActor *actor);
void x3_unitCommandSlotsReset(void);
void x3_unitSetLinkedIndex(BattleActor *actor, s32 linkedIndex);
void x3_unitSetCommandUnitIndex(BattleActor *actor, s32 commandArg);
void x3_unitSetCommandIndex(BattleActor *actor, s32 commandIndex);
void x3_unitSetCommandTarget(BattleActor *actor, s32 commandIndex, s32 commandArg);
s32 x3_unitGetLinkedIndex(BattleActor *actor, s32 commandArg);
s32 x3_unitGetCommandUnitIndex(BattleActor *actor);
s32 x3_unitGetCommandIndex(BattleActor *actor);
s32 x3_roboSideFirstSlot(BattleActor *actor, s32 side);
s32 x3_unitGetCommandTarget(BattleActor *actor, s32 commandIndex);

#endif
