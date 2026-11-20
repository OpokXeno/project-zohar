#ifndef INCLUDE_MAIN_XGL_INTC_H
#define INCLUDE_MAIN_XGL_INTC_H

/* The INTC handlers of src/main/xgl_intc.c, one per cause, registered through xglIntcRecords
 * (main/xgl_dma_handler.h). */

int x2_xglIntcHandlerGs(int cause);
int x2_xglIntcHandlerVblankStart(int cause);
int x2_xglIntcHandlerVblankEnd(int cause);
int x2_xglIntcHandlerVif0(int cause);
int x2_xglIntcHandlerVif1(int cause);
int x2_xglIntcHandlerVu0(int cause);
int x2_xglIntcHandlerVu1(int cause);
int x2_xglIntcHandlerIpu(int cause);
int x2_xglIntcHandlerTimer0(int cause);
int x2_xglIntcHandlerTimer1(int cause);

#endif /* INCLUDE_MAIN_XGL_INTC_H */
