/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PACKET_H
#define INCLUDE_MAIN_PACKET_H

/* Types owned by main/tu032 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"

/* The VIF1 packet builder of the xgl renderer, owned by Packet.c (xglPacketInitDoubleBuffer sets up the two
 * halves of the packet buffer). */
typedef struct XglPacket XglPacket;

/*
 * The VIF1 direct-mode packet builder object. xglPacketInitDoubleBuffer constructs two
 * of them back to back (sPacketHalves in Packet.c), 0x30 bytes apart (main
 * 0x0022c458-0x0022c4b4 writes both entries' +0x20 and +0x24 at that
 * stride), so sizeof(XglPacket) is 0x30 (buffer and bufferSize sit at +0x28 and +0x2C). Only the members the functions
 * of this TU touch are named; everything the sceVif1Pk* library alone reads or writes stays unmodeled.
 */
struct XglPacket {
    /* xglFontReloadTexture decrements this forward cursor by four words. */
    u32 *write_cursor;
    /*
     * +0x04: the address xglPacketSend hands to xglDmaDirectSrcChain as the
     * DMA source-chain start whenever a packet is pending (main
     * 0x0022c520-0x0022c548). No function of this TU writes it -- neither
     * xglPacketInitDoubleBuffer nor xglPacketMove touches +0x04 -- so it is set by the
     * sceVif1Pk* library: sceVif1PkInit (main 0x0020ac68, xglPacketHalfInit in Packet.c) stores its base
     * argument at +0x00 and +0x04, and xglPacketInitDoubleBuffer passes it each entry's
     * buffer base (0x00c00000 and 0x00e00000).
     */
    u32 start;
    /*
     * +0x08 and +0x0c: xglPrimAddGifTagDirect (main 0x00222c00 lw v0,8(s0);
     * main 0x00222c0c lw v0,0xc(s0)) tests both for non-zero to decide
     * whether a direct-mode block the sceVif1Pk* library opened is still
     * open, so it appends to that block instead of resetting/opening/
     * closing a new one (compare SGsSendPacket, src/main/sv_get_image_
     * item.c, which always resets/opens/closes without this check).
     * Neither word is written by any function of this TU, so both are set
     * by the sceVif1Pk* library.
     */
    u32 directCode;
    u32 *directState;
    unsigned char unmodeled_10[0x10];
    /*
     * +0x20: the packet's fixed top-of-buffer address. xglPacketInitDoubleBuffer sets it
     * once per entry after both sceVif1PkInit calls (main 0x0022c49c for the
     * first entry, value 0x00e00000; main 0x0022c4a0 for the second, value
     * 0x01000000): the end of the buffer whose base went to sceVif1PkInit.
     */
    u32 limit;
    /*
     * +0x24: the write cursor. xglPacketInitDoubleBuffer seeds it equal to `limit` (main
     * 0x0022c48c/0x0022c490) and xglPacketMove reloads `limit` into it at
     * the start of every frame (main 0x0022c4e4/0x0022c4f0), so writers that
     * fill the packet backward from the top always restart from the same
     * address. main/pxy_packet_state.c's nmlPacketSetAttributeData and
     * nmlPacketSetAttributeAlloc16N read it, decrement it by the size being
     * requested and store it back, then use the new value as the memcpy
     * destination or return it as the allocation (main 0x00238e28-0x00238e3c
     * and 0x00238fe0-0x00238ff4),
     * which is why the member is byte-addressed instead of scaled.
     */
    u8 *cursor;
    /* +0x28, +0x2C: the packet's half of the buffer, set by xglPacketInitDoubleBuffer. */
    u32 buffer;
    u32 bufferSize;
};

/* Makes the texture set in textureSet (a set file as read) the uploaded one for the 2D draws (x3_picture.h). */
void x3_xglPacketTextureTrans(void *textureSet);

/* Sets the send mode (see xglPacketSendMode). */
void x3_xglPacketSetSendMode(s32 sendMode);

#endif
