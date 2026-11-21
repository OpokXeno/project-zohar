#ifndef INCLUDE_MAIN_XGL_DMA_HANDLER_H
#define INCLUDE_MAIN_XGL_DMA_HANDLER_H

/* Functions of src/main/xgl_dma_handler.c that other files call: the registry of the original's
 * interrupt and transfer-channel handlers, which the port does not have. No handler is ever
 * registered, so the counts are -1 and enabling or disabling a line or channel does nothing. */

void x2_xglIntrInit(void);
int x2_xglIntcGetEventCount(int cause);
int x2_xglIntcEnable(unsigned int cause);
int x2_xglIntcDisable(unsigned int cause);
int x2_xglDmaGetEventCount(int channel);
int x2_xglDmaEnable(unsigned int channel);
int x2_xglDmaDisable(unsigned int channel);

#endif /* INCLUDE_MAIN_XGL_DMA_HANDLER_H */
