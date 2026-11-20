#ifndef INCLUDE_MAIN_PXY_FRAME_ALPHA_H
#define INCLUDE_MAIN_PXY_FRAME_ALPHA_H

#include "shared.h"

/* Functions of src/main/pxy_frame_alpha.c that other files call. */

void x2_pxyClearFrameAlphaMsb(u32 frameMask, u32 frameBase);
void x2_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase);
void x2_pxyModulateFrameByAlpha(int unusedFrameBase, float unusedScale);
void x2_pxyClearDepthByFrameAlpha(u32 frameMask, u32 frameBase);

#endif /* INCLUDE_MAIN_PXY_FRAME_ALPHA_H */
