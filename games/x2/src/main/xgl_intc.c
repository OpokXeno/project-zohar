#include "common.h"
#include "main/xgl_intc.h"

/*
 * The original registered one handler for each interrupt line of the console (the drawing
 * hardware, the two vertical sync edges, the two vector interfaces, the two vector units, the
 * image unit and two timers). Nine of the ten only counted their events; the one of the
 * second vector interface also kept a timer accumulator and cancelled a stall of that
 * interface. The port has no interrupt lines: nothing raises them, no file reads the event
 * counts (main/xgl_dma_handler.c) and the frame is paced by main/xgl_render.c, so the handlers
 * are not carried over. What is left is the accumulator, which stays at zero because the
 * handler that added to it never runs.
 */

static int intrTimerAccum;

/* Clears the timer accumulator. */
void x2_intrTimerReset(void) {
    intrTimerAccum = 0;
}

/* Returns the accumulated timer ticks: always zero, nothing adds to them. */
int x2_intrTimerGetAccum(void) {
    return intrTimerAccum;
}
