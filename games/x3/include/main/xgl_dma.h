/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_XGL_DMA_H
#define INCLUDE_MAIN_XGL_DMA_H

void x3_xglDmaDirectNormal(unsigned int channel, unsigned int memoryAddress, unsigned int quadwordCount);
/* Starts a source-chain DMA on the channel from the DMA tag at tagAddress. */
void x3_xglDmaDirectSrcChain(unsigned int channel, unsigned int tagAddress);

#endif /* INCLUDE_MAIN_XGL_DMA_H */
