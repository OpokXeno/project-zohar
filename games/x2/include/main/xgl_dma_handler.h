#ifndef INCLUDE_MAIN_XGL_DMA_HANDLER_H
#define INCLUDE_MAIN_XGL_DMA_HANDLER_H

/* Functions of src/main/xgl_dma_handler.c that other files call. */

/* The INTC and DMAC handler registry of src/main/xgl_dma_handler.c; the INTC handlers are in xgl_intc.c. */

/* One record of the INTC or DMAC table: the handler id AddIntcHandler or
 * AddDmacHandler returned, the event count the handler bumps, the INTC
 * cause or DMAC channel (a negative id ends the table) and the handler. */
typedef struct XglIntrRecord {
    int handle;
    int count;
    int id;
    int (*handler)(int cause);
} XglIntrRecord;

/* The INTC causes and DMAC channels the slot maps cover. */
#define XGL_INTC_CAUSES 11
#define XGL_DMAC_CHANNELS 16

extern XglIntrRecord x2_xglIntcRecords[];
extern XglIntrRecord x2_xglDmaRecords[];
/* INTC cause / DMAC channel -> slot of its record in the table; -1 when none is registered.
 * Both slot maps are volatile: the interrupt handlers read them asynchronously while the
 * main thread (xglIntrInit and the enable/disable calls) writes and tests them. */
extern volatile int x2_xglIntcSlotMap[];
extern volatile int x2_xglDmaSlotMap[];

/* Timer accumulator of the VIF1 handler (xgl_intc.c): active flag, start count, ticks total. */
extern int x2_intrTimerActive;
extern int x2_intrTimerStart;
extern int x2_intrTimerAccum;

void x2_xglIntrInit(void);
int x2_xglIntcGetEventCount(int cause);
int x2_xglIntcEnable(unsigned int cause);
int x2_xglIntcDisable(unsigned int cause);
int x2_xglDmaGetEventCount(int channel);
int x2_xglDmaEnable(unsigned int channel);
int x2_xglDmaDisable(unsigned int channel);

#endif /* INCLUDE_MAIN_XGL_DMA_HANDLER_H */
