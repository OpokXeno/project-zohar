/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_MAPPROBECOLLISION_H
#define INCLUDE_MAIN_MAPPROBECOLLISION_H

#include "shared.h"

/* Floor light colour of a point (defined in mapProbeCollision.c): the blend of the vertex colours of the floor light
 * mesh triangle under the point. */
struct SegmentPoint;

s32 x3_mapFloorLightColourAt(Vector4 *outColour, struct SegmentPoint *point);

#endif /* INCLUDE_MAIN_MAPPROBECOLLISION_H */
