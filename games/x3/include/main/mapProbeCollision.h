/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_MAPPROBECOLLISION_H
#define INCLUDE_MAIN_MAPPROBECOLLISION_H

#include "shared.h"

/* Floor light colour of a point (defined in mapProbeCollision.c): the blend of the vertex colours of the floor light
 * mesh triangle under the point. */
s32 x3_mapFloorLightColourAt(Vector4 *outColour, Vector4 *point);

#endif /* INCLUDE_MAIN_MAPPROBECOLLISION_H */
