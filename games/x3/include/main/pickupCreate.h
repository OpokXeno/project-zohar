#ifndef INCLUDE_MAIN_PICKUPCREATE_H
#define INCLUDE_MAIN_PICKUPCREATE_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Ground binder of kind 0x400 (pickups, bits 0, class 3): stores the id and, when the pickup has an actor, resets its
 * collision object, sets class 3 and binds the ground mesh with the owner radius. */
void x3_pickupBindGround(RgDispModel *actor, s32 id);

#endif /* INCLUDE_MAIN_PICKUPCREATE_H */
