/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_MOTION_H
#define INCLUDE_OV02_ROBO_MOTION_H

/* The motion dispatcher of ov02/robo_motion. */

#include "ov02/robo.h"

void x3_unitSetStatusBits(BattleActor *actor, int mask);
void x3_battleActorUpdateMoveScript(BattleActor *actor);
/* Sets the actor state (actorState, +0xD8) and starts the motion that belongs to it (hold, chain or loop; the dispatch
 * is a jump table over the state). callerFile and callerLine are handed to the motion start. Declared
 * void: no caller reads a result, and with an int return roboAttackSeqStartSwappedFlagsOne (ov02/robo_attackseq_state)
 * differs by 4 words. */
void x3_battleActorStateSet(BattleActor *actor, int state, const char *callerFile, int callerLine);

#endif /* INCLUDE_OV02_ROBO_MOTION_H */
