#ifndef INCLUDE_MAIN_XGLPOINTSEGMENT_H
#define INCLUDE_MAIN_XGLPOINTSEGMENT_H

#include "shared.h"

/*
 * Writes into resultPoint basePoint plus the offset (0, 0, offsetZ) turned by angles[1] about Y and then by angles[0]
 * about X.
 */
void x3_xglPointAddRotatedOffset(void *resultPoint, void *basePoint, f32 *angles, f32 offsetZ);

#endif /* INCLUDE_MAIN_XGLPOINTSEGMENT_H */
