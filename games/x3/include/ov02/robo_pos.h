#ifndef INCLUDE_OV02_ROBO_POS_H
#define INCLUDE_OV02_ROBO_POS_H

#include "ov02/robo.h"

/* Functions of ov02/robo_pos. */
void x3_roboPosPlaceRow(BattleActor **actors, s32 count, f32 z, f32 spread, f32 scale, f32 rotY);
s32 x3_roboPosRollHeight(const s32 *weights);
f32 x3_roboPosActorHeight(BattleActor *actor);
s32 x3_roboPosNearestEnemySlot(void);
const RoboPosRecord *x3_roboPosRecordFor(s32 unitCount);
s32 x3_roboPosBaseDistance(s32 unitCount);
void x3_shuffleWordTable(void **shuffledWords, s32 shuffleWordCount);
s32 x3_roboPosCollectUnits(s32 firstSlot, s32 endSlot, void **unitList, s32 listCapacity, s32 *listCount);
void x3_roboPosLayoutBattle(void);

#endif
