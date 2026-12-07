/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_MAPPROBETRANSFORM_H
#define INCLUDE_MAIN_MAPPROBETRANSFORM_H

#include "shared.h"

/* The floor kind view of the collision object, the kind code at +0x24 and unitWeight at +0x28 (defined in
 * mapProbeTransform.c); the two functions turn the floor kind into a change of the movement, with the slope push always
 * applied (On, the player) or only for slopes that act on stream actors (Off). */
struct FloorKindView;

void x3_floorKindMoveAlways(Vector4 *dst, Vector4 *src, struct FloorKindView *probe);
void x3_floorKindMoveStream(Vector4 *dst, Vector4 *src, struct FloorKindView *probe);

#endif /* INCLUDE_MAIN_MAPPROBETRANSFORM_H */
