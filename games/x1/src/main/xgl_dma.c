#include "common.h"
#include "shared.h"
#include "main/xgl_dma.h"
#include "zohar/zlog.h"

/*
 * The original's packet transfer: it started transfers of packet lists from memory to the
 * drawing hardware, built small transfer lists and ran a ring buffer between the fast
 * scratch memory and the hardware. The port builds no packets, so none of it remains. A
 * frame reaches the render services through x1_frame_flip, see main/xgl_render.c.
 *
 * The two transfer starters stay as entry points because files that are not ported yet
 * call them. A call means that such a file ran its old packet path, which is reported.
 *
 * The pad records are defined in port/x1_data.c.
 */

/* Started a transfer of `count` units of packet data at `address` to the hardware. */
void x1_xglDmaDirectNormal(u32 channel, u32 address, u32 count) {
    (void)channel;
    (void)address;
    (void)count;
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "xglDmaDirectNormal: packet path not ported");
}

/* Started the transfer of the packet list that begins at `address` to the hardware. */
void x1_xglDmaDirectSrcChain(u32 channel, u32 address) {
    (void)channel;
    (void)address;
    zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "xglDmaDirectSrcChain: packet path not ported");
}

void x1_xglDmaInitial(void) {}
