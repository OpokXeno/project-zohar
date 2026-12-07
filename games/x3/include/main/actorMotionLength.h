/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_ACTORMOTIONLENGTH_H
#define INCLUDE_MAIN_ACTORMOTIONLENGTH_H

#include "shared.h"

/* Motion lengths and joint positions of an actor (src/main/actorMotionLength.c): they read its two motion sets, its
 * local matrix, its joint matrices and the speed of its motion state A. */
struct XenoActor;

void x3_actorJointPosition(Vector4 *position, struct XenoActor *actor, int index);
int x3_actorMotionLength(struct XenoActor *actor, unsigned int slotIndex);
float x3_actorMotionBlendTime(struct XenoActor *actor, unsigned int slotIndex);

#endif /* INCLUDE_MAIN_ACTORMOTIONLENGTH_H */
