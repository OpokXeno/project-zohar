/*
 * OV01 original TU 18: 0x00a32db8..0x00a32e78 (2 functions)
 *
 * The packet of an effect object's drawing pass. The original prepared a work area for
 * hardware records (by default the processor's scratchpad, or a buffer of the caller with
 * its size) and sent the records written into it to the graphics chip as one transfer. The
 * port collects the primitives with the effect drawing code of the main program and draws
 * them into the frame being built.
 */
#include "common.h"
#include "shared.h"
#include "ov01/m_ef_create.h"

/* Empties the packet. The caller's buffer and its size located the original's work area,
 * which the collection does not need. */
void x1_MGsGPInit(MEfGsPacket *packet, void *address, int size) {
    (void)address;
    (void)size;
    x1_SGsInitGifPacket(packet);
}

/* Draws what the packet collected, if anything, and empties it. */
void x1_MGsGPTerm(MEfGsPacket *packet) {
    if (packet->count != 0) {
        x1_SGsSendPacket(packet);
    }
}
