#include "common.h"
#include "main/xgl_dma_handler.h"
#include "main/xgl_intc.h"

/*
 * The original kept two tables of handlers, one for the console's interrupt lines
 * (main/xgl_intc.c) and one for its transfer channels. xglIntrInit registered them with the
 * system, each handler counted its events, and the other functions of this file read a count
 * or enabled or disabled a line or a channel, each only when a handler was registered for it.
 *
 * The port has neither lines nor channels, so no handler is ever registered. Each function
 * does what the original did for a line or channel without a handler. No file of the port
 * calls them.
 */

/* The original registered the handlers and cleared the timer accumulator. Here only the
 * accumulator is cleared. */
void x2_xglIntrInit(void) {
    x2_intrTimerReset();
}

/* The event count of an interrupt line: -1, no handler is registered for it. */
int x2_xglIntcGetEventCount(int cause) {
    (void)cause;
    return -1;
}

/* Enabling a line needed a registered handler: none, so nothing is enabled. */
int x2_xglIntcEnable(unsigned int cause) {
    (void)cause;
    return 0;
}

/* Disabling a line needed a registered handler: none, so nothing is disabled. */
int x2_xglIntcDisable(unsigned int cause) {
    (void)cause;
    return 0;
}

/* The event count of a transfer channel: -1, no handler is registered for it. */
int x2_xglDmaGetEventCount(int channel) {
    (void)channel;
    return -1;
}

/* Enabling a channel needed a registered handler: none, so nothing is enabled. */
int x2_xglDmaEnable(unsigned int channel) {
    (void)channel;
    return 0;
}

/* Disabling a channel needed a registered handler: none, so nothing is disabled. */
int x2_xglDmaDisable(unsigned int channel) {
    (void)channel;
    return 0;
}
