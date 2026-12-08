/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_DEADSEQ_H
#define INCLUDE_OV02_ROBO_DEADSEQ_H

/* The death sequence of ov02/robo_deadseq. */

#include "ov02/robo.h"

void x3_roboDeadseqSetFirstMotion(BattleActor *robo);

/* Functions of ov02/robo_deadseq. */
void x3_roboDeadseqStart(BattleActor *robo);
s32 x3_roboDeadseqIsActive(BattleActor *robo);
s32 x3_roboDeadseqIsDone(BattleActor *robo);
void x3_roboDeadseqReset(BattleActor *robo);
void x3_roboDeadseqReleaseSlot(BattleActor *robo);
void x3_roboDeadseqUpdatePlayer(BattleActor *robo);
void x3_roboDeadseqUpdateEnemy(BattleActor *robo);
void x3_roboDeadseqUpdateUnit(BattleActor *robo);
void x3_roboDeadseqNoop(BattleActor *robo);
void x3_roboDeadseqFinish(BattleActor *robo);
s32 x3_roboDeadseqNoneInProgress(void);
s32 x3_roboDeadseqAnyMotionFlagged(void);
void x3_roboDeadseqSetMotion(BattleActor *robo, s32 motionIndex);

#endif
