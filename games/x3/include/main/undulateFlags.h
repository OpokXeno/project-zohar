/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_UNDULATEFLAGS_H
#define INCLUDE_MAIN_UNDULATEFLAGS_H

#include "shared.h"

/* Native camxid: sets or clears one bit of the camera area mask (defined in undulateFlags.c). */
void x3_cameraAreaMaskSetBit(u32 index, s32 value);

#endif /* INCLUDE_MAIN_UNDULATEFLAGS_H */
