#ifndef INCLUDE_MAIN_BREAKABLEPART_H
#define INCLUDE_MAIN_BREAKABLEPART_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Ground binder of kind 0x10 (breakable parts, bits 0, class 3): stores the id and, when the part has an actor, resets
 * its collision object, sets class 3, binds the ground mesh, saves the radius of the box and probes once on the spot
 * with UnduCheck. */
void x3_breakablePartBindGround(RgDispModel *dispModel, s32 bindValue);

#endif /* INCLUDE_MAIN_BREAKABLEPART_H */
