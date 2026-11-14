#ifndef INCLUDE_MAIN_FACE_POINT_H
#define INCLUDE_MAIN_FACE_POINT_H

#include "shared.h"

typedef int s32;

s32 x1_nmlModelCalcClip(const Vector4 *model);
/* The test of nmlModelCalcClip with its result taken apart for the model library's per-block
 * culls: 0 kept, 1 outside the view, 1 | NML_CLIP_OCCLUDED inside the view but behind a culling
 * volume. Kept and left out exactly as with nmlModelCalcClip. */
#define NML_CLIP_OCCLUDED 0x40
s32 x1_nmlModelCalcClipParts(const Vector4 *model);

/* Functions and data used by other translation units. */
void x1_xglCullingIgnore(void);

#endif /* INCLUDE_MAIN_FACE_POINT_H */
