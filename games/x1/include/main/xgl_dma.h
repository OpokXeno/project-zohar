#ifndef INCLUDE_MAIN_XGL_DMA_H
#define INCLUDE_MAIN_XGL_DMA_H

#include "shared.h"

extern PadPrefix x1_PadData;

/* Destinations of a packet transfer, the `channel` argument below. */
#define XGL_DMA_CHANNEL_VIF1 1
#define XGL_DMA_CHANNEL_GIF 2

/* Functions and data used by other translation units. Both only report that the caller's
 * packet path is not ported. */
void x1_xglDmaDirectNormal(u32 channel, u32 address, u32 count);
void x1_xglDmaDirectSrcChain(u32 channel, u32 address);
void x1_xglDmaInitial(void);

#endif /* INCLUDE_MAIN_XGL_DMA_H */
