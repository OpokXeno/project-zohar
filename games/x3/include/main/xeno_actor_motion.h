/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XENO_ACTOR_MOTION_H
#define INCLUDE_MAIN_XENO_ACTOR_MOTION_H

/* Motion calls of main/xenoActor and main/TiMRPackage for ov02. Not in main/xenoActor.h: main/Gtest and main/tu079
 * declare some of these with other types (Gtest uses a XenoActorSetMode result), which their code depends on. */

#include "main/TiMRPackage.h"
#include "main/xenoActor.h"

int x3_XenoActorRebuildBuffers(XenoActor *actor);
void x3_XenoActorSetBlendFrames(XenoActor *actor, float channelValue);
void x3_XenoActorRequestLocalBlend(XenoActor *actor);
void x3_XenoActorSetMode(XenoActor *actor, int motionSlot);
void x3_XenoActorSetModeInSlot(XenoActor *actor, unsigned int motionTableIndex, int motionSlot);
int x3_XenoActorGetSlotRange(XenoActor *actor, int motionSlot, unsigned int motionRangeIndex, int *motionRangeStart,
                          int *motionRangeEnd);
void x3_tiMRStateSetPosition(TiMRState *motionState, float position);

#endif
