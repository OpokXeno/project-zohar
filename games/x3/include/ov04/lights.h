/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_LIGHTS_H
#define INCLUDE_OV04_LIGHTS_H

#include "ov04/board.h"

/* Functions of ov04/lights.c that other OV04 files call. */
void x3_lightSetApproachTarget(void);
void x3_lightSetShown(XglLightSet *out, f32 r);
void x3_lightSetTargetColor(s16 index, f32 x, f32 y, f32 z);
void x3_backgroundLightsLoad(s16 edgeTripleIndex);
void x3_lightSetTargetDirection(s16 index, f32 x, f32 y, f32 z);

#endif
