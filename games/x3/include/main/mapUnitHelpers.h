#ifndef INCLUDE_MAIN_MAPUNITHELPERS_H
#define INCLUDE_MAIN_MAPUNITHELPERS_H

#include "shared.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h" /* PointSlot */

/* Starts the stun effect of a character (kind 2 or 4) once (native trapEffect when endless); returns 1 if it is started
 * (or was) and 0 for other kinds. */
int x3_characterStunStart(RgDispModel *slot, s32 endless);

/* Builds the light set of a unit each frame: copies the light set of the stage to a work set, adds the floor colour
 * under the unit (mapFloorLightColourAt, weighted by the three weights of its point slot) to light colours 0 and 1 and
 * the ambient colour, takes the nearest point light as the third light, then copies the result to the actor. The work
 * set was the global gLightSetBuffer, which nothing else reads. */
s32 x3_mapUnitLightBuild(RgDispModel *slot);

#endif /* INCLUDE_MAIN_MAPUNITHELPERS_H */
