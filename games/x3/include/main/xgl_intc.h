#ifndef INCLUDE_MAIN_XGL_INTC_H
#define INCLUDE_MAIN_XGL_INTC_H

/* Functions of src/main/xgl_intc.c that other files call. */

/* The ticks the original's graphics interrupt handler accumulated while it timed a transfer. */
void x3_intrTimerReset(void);
int x3_intrTimerGetAccum(void);

#endif /* INCLUDE_MAIN_XGL_INTC_H */
