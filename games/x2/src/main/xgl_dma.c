#include "common.h"
#include "shared.h"
#include "main/xgl_dma.h"
#include "zohar/zlog.h"

/*
 * The original's packet transfer: it started transfers of packet lists from memory to the
 * drawing hardware through the console's transfer channels, built small transfer lists in a
 * buffer and ran a ring buffer between the fast scratch memory and the hardware. The port
 * builds no packets, so none of it remains. A frame reaches the render services through
 * x2_frame (see main/xgl_render.c).
 *
 * No file of the port calls the buffer builders or the ring buffer routines of the original
 * (xglDmaBuffer*, xglDmaMFIFO*), so they are not carried over. The two transfer starters stay
 * as entry points: a call means that a file ran the old packet path, which is reported. The
 * pad records the original defined in this file are defined in main/xgl_pad.c.
 */

/* Started a transfer of `count` quadwords of packet data at `address` to the hardware. */
void x2_xglDmaDirectNormal(unsigned int channel, unsigned int address, unsigned int count) {
    (void)channel;
    (void)address;
    (void)count;
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "xglDmaDirectNormal: packet path not ported");
}

/* Started the transfer of the packet list that begins at `address` to the hardware. */
void x2_xglDmaDirectSrcChain(unsigned int channel, unsigned int address) {
    (void)channel;
    (void)address;
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "xglDmaDirectSrcChain: packet path not ported");
}

/* The original returned at once with no effect. */
void x2_xglDmaInitial(void) {}
