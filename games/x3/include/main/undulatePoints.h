/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_UNDULATEPOINTS_H
#define INCLUDE_MAIN_UNDULATEPOINTS_H

#include "shared.h"

/* Adds the push of slope record pointIndex to a movement (defined in undulatePoints.c). */
void x3_slopeApplyPush(Vector4 *outVector, Vector4 *inputVector, s32 pointIndex);

#endif /* INCLUDE_MAIN_UNDULATEPOINTS_H */
