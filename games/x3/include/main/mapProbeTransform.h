/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_MAPPROBETRANSFORM_H
#define INCLUDE_MAIN_MAPPROBETRANSFORM_H

#include "shared.h"

/* The two functions turn the floor kind of a collision object (kind and unitWeight) into a change of the movement, with
 * the slope push always applied (On, the player) or only for slopes that act on stream actors (Off). */
#include "main/undulate.h"

void x3_floorKindMoveAlways(Vector4 *dst, Vector4 *src, MapCollisionObject *probe);
void x3_floorKindMoveStream(Vector4 *dst, Vector4 *src, MapCollisionObject *probe);

#endif /* INCLUDE_MAIN_MAPPROBETRANSFORM_H */
