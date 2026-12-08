#ifndef INCLUDE_OV02_ROBOFACING_H
#define INCLUDE_OV02_ROBOFACING_H

#include "ov02/robo.h"
#include "ov02/robo_map.h"

/* Loads the current battle light set into the model render state. */
void x3_pxyLoadCurrentLight(void);

/* Functions of ov02/roboFacing. */
void x3_roboFacingOffsetClear(RoboBattleState *monsterRecord);
void x3_roboFacingOffsetSet(RoboBattleState *monsterRecord, BattleActor *sourceActor, BattleActor *targetActor);

#endif /* INCLUDE_OV02_ROBOFACING_H */
