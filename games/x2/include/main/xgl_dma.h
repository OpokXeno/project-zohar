#ifndef INCLUDE_MAIN_XGL_DMA_H
#define INCLUDE_MAIN_XGL_DMA_H

/* Functions of src/main/xgl_dma.c that other files call. */

/* The channel argument of the two starters below: the destination of a transfer of packet data. */
#define XGL_DMA_CHANNEL_VIF1 1
#define XGL_DMA_CHANNEL_GIF 2

/* Both report that the caller ran the original's packet path, which the port does not have. */
void x2_xglDmaDirectNormal(unsigned int channel, unsigned int address, unsigned int count);
void x2_xglDmaDirectSrcChain(unsigned int channel, unsigned int address);
void x2_xglDmaInitial(void);

#endif /* INCLUDE_MAIN_XGL_DMA_H */
