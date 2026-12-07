#include "common.h"
#include "main/xgl_dma.h"
#include "shared.h"

#include "main/Packet.h"
#include "main/xgl_render.h"

XglPacket *x3_xglPacketGetCurrent(void);
static XglPacket *pCurrentPacket;

/* One texture of a transfer set: its size and VRAM place, and where its image data sits. */
typedef struct XglTextureTransEntry {
    u32 widthAndBlocks; /* low 16 bits: width in pixels; high 16 bits: width in 64-pixel blocks when it does not fit */
    u32 height;
    u32 vramOffset;      /* added to the texture buffer base << 11, then >> 6 for the GS block address */
    u32 quadwordCount;   /* +0x0C: quadword count for sceVif1PkRef */
    u32 pixelDataOffset; /* +0x10: from the set base */
} XglTextureTransEntry;

/* Texture transfer set (a script/package block): the entry table sits textureTableOffset bytes from the set base. */
typedef struct XglTextureTransSet {
    u8 unk_00[8];
    int textureCount;       /* +0x08 */
    u32 textureTableOffset; /* +0x0C */
} XglTextureTransSet;

/* The GIF setup the transfer sends before each image (28 words): BITBLTBUF and TRXREG are filled in. */
#define TEXTURE_TRANS_SETUP_WORDS 28
#define TEXTURE_TRANS_BITBLT_AD 6  /* +0x30: BITBLTBUF data */
#define TEXTURE_TRANS_REGION_AD 10 /* +0x50: TRXREG data */
/* The 14 quadwords the transfer sends; the object is 16 quadwords (the last 2 are zero). */
extern u64 x3_xglPacketTextureTransSetup[16];

/* The render state; the texture transfer reads its texture buffer base page. */
extern XglRenderStateBlock x3_gRenderStateBlock;

void sceVif1PkCnt(XglPacket *packet, u32 flag);
void sceVif1PkAddDataN(XglPacket *packet, void *data, u32 count);
void sceVif1PkRef(XglPacket *packet, void *data, u32 count, u32 opt1, u32 opt2, u32 flag);

/* Queues one BITBLTBUF/TRXREG setup and the image data of every texture of textureSet. */
void x3_xglPacketTextureTrans(XglTextureTransSet *textureSet) {
    XglTextureTransEntry *transEntry;
    int i;
    int blockWidth;
    int width;

    transEntry = (XglTextureTransEntry *)((u8 *)textureSet + textureSet->textureTableOffset);
    for (i = 0; i < textureSet->textureCount; i++) {
        width = transEntry->widthAndBlocks & 0xFFFF;
        if (transEntry->widthAndBlocks == width) {
            blockWidth = (width + 63) / 64;
        } else {
            blockWidth = transEntry->widthAndBlocks >> 16;
        }
        x3_xglPacketTextureTransSetup[TEXTURE_TRANS_BITBLT_AD] =
            ((u64)(((x3_gRenderStateBlock.texture_base << 11) + transEntry->vramOffset) >> 6) << 32) |
            ((u64)blockWidth << 48);
        x3_xglPacketTextureTransSetup[TEXTURE_TRANS_REGION_AD] = width | ((u64)transEntry->height << 32);
        sceVif1PkCnt(pCurrentPacket, 0);
        sceVif1PkAddDataN(pCurrentPacket, x3_xglPacketTextureTransSetup, TEXTURE_TRANS_SETUP_WORDS);
        sceVif1PkRef(pCurrentPacket, (u8 *)textureSet + transEntry->pixelDataOffset, transEntry->quadwordCount, 0, 0,
                     0);
        transEntry++;
    }
}

/* The packet the renderer is filling now: the half that xglPacketMove switched to last. */
XglPacket *x3_xglPacketGetCurrent(void) {
    return pCurrentPacket;
}

/* Sony's sceVif1PkInit (stores packetBase in the first two words of the record). */
void xglPacketHalfInit(XglPacket *packet, u32 packetBase);
static XglPacket sPacketHalves[2];
static XglPacket *pSendPacket;

/* Sets up the two halves of the packet buffer at packetBase (packetHalfSize bytes each): the top reservePercent
 * of each half (clamped to 1..99 %) is kept back, the cursors start at the reserve limit, and half 0 becomes the
 * current packet. */
void x3_xglPacketInitDoubleBuffer(u32 packetBase, u32 packetHalfSize, float reservePercent) {
    int reserveSize;
    XglPacket **currentPacket = &pCurrentPacket;
    XglPacket **sendPacket = &pSendPacket;

    if (reservePercent < 1.0f) {
        reservePercent = 1.0f;
    }
    if (reservePercent > 99.0f) {
        reservePercent = 99.0f;
    }
    reserveSize = packetHalfSize * reservePercent / 100.0f;
    if (reserveSize & 0xF) {
        reserveSize = reserveSize - (reserveSize & 0xF) + 0x10;
    }
    xglPacketHalfInit(&sPacketHalves[0], packetBase);
    xglPacketHalfInit(&sPacketHalves[1], packetBase + packetHalfSize);
    sPacketHalves[0].bufferSize = packetHalfSize;
    sPacketHalves[1].bufferSize = packetHalfSize;
    sPacketHalves[0].buffer = packetBase;
    sPacketHalves[1].buffer = packetBase + packetHalfSize;
    *sendPacket = 0;
    sPacketHalves[0].limit = packetBase + packetHalfSize - reserveSize;
    sPacketHalves[0].cursor = (u8 *)sPacketHalves[0].limit;
    sPacketHalves[1].limit = packetBase + packetHalfSize + packetHalfSize - reserveSize;
    sPacketHalves[1].cursor = (u8 *)sPacketHalves[1].limit;
    *currentPacket = &sPacketHalves[0];
}

extern s32 x3_xglPacketSendMode;

/* The sceVif1Pk calls and helpers of xglPacketMove. */
void sceVif1PkEnd(XglPacket *packet, u32 flag);
void sceVif1PkTerminate(XglPacket *packet);
u32 sceVif1PkSize(XglPacket *packet);
void sceVif1PkReset(XglPacket *packet);
void FlushCache(int mode);
void x3_assertFailedWithFormat(const char *condition, const char *file, int line, const char *format, ...);

/* The assertion of xglPacketMove: "fPacket<0.99f", "Packet.euc.c" and its EUC-JP message (the packet overflowed). */
extern const char x3_packetFullMessage[];

#define PACKET_FULL_RATIO 0.99f
#define PACKET_MOVE_ASSERT_LINE 132

/* Closes the current packet, checks (while sending is on) that it used less than 99 %
 * of its half, makes it the packet to send and resets the other half for the next frame. */
void x3_xglPacketMove(void) {
    float fPacket;

    sceVif1PkEnd(pCurrentPacket, 0);
    sceVif1PkTerminate(pCurrentPacket);
    FlushCache(0);
    if (x3_xglPacketSendMode != 0) {
        fPacket = (float)(sceVif1PkSize(pCurrentPacket) << 4) / (float)(pCurrentPacket->limit - pCurrentPacket->buffer);
        if (!(fPacket < PACKET_FULL_RATIO)) {
            x3_assertFailedWithFormat("fPacket<0.99f", "Packet.euc.c", PACKET_MOVE_ASSERT_LINE, x3_packetFullMessage);
        }
    }
    pSendPacket = pCurrentPacket;
    pCurrentPacket->cursor = (u8 *)pCurrentPacket->limit;
    if (pCurrentPacket == &sPacketHalves[1]) {
        pCurrentPacket = &sPacketHalves[0];
    } else {
        pCurrentPacket = &sPacketHalves[1];
    }
    sceVif1PkReset(pCurrentPacket);
}

/* Sends the packet closed by the last xglPacketMove, when one is pending, through the VIF1 DMA source chain. */
void x3_xglPacketSend(void) {
    if (pSendPacket != 0) {
        x3_xglDmaDirectSrcChain(1, pSendPacket->start);
    }
}

/* Sets xglPacketSendMode; while it is nonzero, xglPacketMove checks that each closed packet used less than 99 % of its
 * half. */
void x3_xglPacketSetSendMode(s32 sendMode) {
    x3_xglPacketSendMode = sendMode;
}

/* .bss/.sbss, autobss: the uninitialized data of this file, in address order. */
static XglPacket *pCurrentPacket;
static XglPacket *pSendPacket;
static XglPacket sPacketHalves[2];

u64 x3_xglPacketTextureTransSetup[16] = {
    0, 0x5100000600000000UL, 0x5000000000008001UL, 0xEEEEEUL, 0, 63, 0, 80, 0, 81, 0, 82, 0, 83, 0, 0};
s32 x3_xglPacketSendMode = 0;
/* JP: パケットがオーバーしたので落としました
 * EN: The packet overflowed, so it was dropped */
const char x3_packetFullMessage[48] = "\xa5"
                                   "\xd1"
                                   "\xa5"
                                   "\xb1"
                                   "\xa5"
                                   "\xc3"
                                   "\xa5"
                                   "\xc8"
                                   "\xa4"
                                   "\xac"
                                   "\xa5"
                                   "\xaa"
                                   "\xa1"
                                   "\xbc"
                                   "\xa5"
                                   "\xd0"
                                   "\xa1"
                                   "\xbc"
                                   "\xa4"
                                   "\xb7"
                                   "\xa4"
                                   "\xbf"
                                   "\xa4"
                                   "\xce"
                                   "\xa4"
                                   "\xc7"
                                   "\xcd"
                                   "\xee"
                                   "\xa4"
                                   "\xc8"
                                   "\xa4"
                                   "\xb7"
                                   "\xa4"
                                   "\xde"
                                   "\xa4"
                                   "\xb7"
                                   "\xa4"
                                   "\xbf"
                                   "\n";
/* Float table with no reader in this TU or in any other function (position and angle records, 384 floats); unrelated to
 * the packet code. */
const float x3_gPacketUnreadFloatTable[384] = {
    18.7999992f,    11.6000004f,    -21.8999996f, 0.0f,         -0.645771861f, 0.0f,           7.5999999f,
    10.6000004f,    1.0f,           41.0999985f,  -3.79999995f, -12.0f,        0.0f,           -0.837758124f,
    0.0f,           5.9000001f,     4.69999981f,  1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f,          0.0f,
    -0.200000003f,  3.0f,           -13.1999998f, 0.0f,         -0.244346112f, 0.0f,           8.19999981f,
    6.5999999f,     1.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           -1.0f,          -1.0f,        -1.0f,        0.0f,          0.600000024f,   -1.60000002f,
    -0.959931076f,  0.0f,           0.0f,         2.0f,         2.5999999f,    1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          -10.0f,         0.600000024f, 12.1999998f,  0.0f,          0.0f,           0.0f,
    8.5f,           10.6000004f,    1.0f,         10.0f,        0.600000024f,  12.1999998f,    0.0f,
    0.0f,           0.0f,           8.5f,         10.6000004f,  1.0f,          0.0f,           0.0f,
    -10.1999998f,   0.0f,           0.0f,         0.0f,         4.5f,          7.0f,           1.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           -1.0f,
    -1.0f,          -1.0f,          8.19999981f,  0.0f,         6.0999999f,    0.0f,           -0.785398185f,
    0.0f,           15.8000002f,    6.30000019f,  1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f,          -19.8999996f,
    0.0f,           17.8999996f,    0.0f,         -1.57079637f, 0.0f,          12.1000004f,    6.80000019f,
    1.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    -1.0f,          -1.0f,          -1.0f,        0.0f,         0.0f,          0.0f,           1.57079637f,
    0.0f,           0.0f,           8.10000038f,  39.0f,        1.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         -1.0f,         -1.0f,          -1.0f,
    5.21999979f,    0.0f,           -42.9799995f, 0.0f,         0.837758124f,  0.0f,           11.1000004f,
    31.5f,          1.0f,           -8.84000015f, 0.0f,         -25.3799992f,  0.0f,           0.0f,
    0.0f,           18.7000008f,    53.0f,        1.0f,         -2.22000003f,  0.0f,           -42.3800011f,
    0.0f,           1.57079637f,    0.0f,         8.0f,         33.9000015f,   1.0f,           -13.4200001f,
    0.0f,           -41.2799988f,   0.0f,         1.57079637f,  0.0f,          8.5f,           33.9000015f,
    1.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    -1.0f,          -1.0f,          -1.0f,        0.0f,         -13.1899996f,  0.0f,           -4.26999998f,
    0.0f,           0.565486729f,   0.0f,         8.05000019f,  23.3799992f,   1.0f,           -6.88000011f,
    0.0f,           -5.23999977f,   0.0f,         1.57079637f,  0.0f,          6.53999996f,    23.3799992f,
    1.0f,           3.49000001f,    0.0f,         -20.9799995f, 0.0f,          0.0f,           0.0f,
    8.05000019f,    23.3799992f,    1.0f,         -11.9300003f, 3.25f,         -0.680000007f,  1.57079637f,
    0.0f,           0.0f,           8.05000019f,  7.63999987f,  1.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         -1.0f,         -1.0f,          -1.0f,
    0.0f,           -3.0f,          0.0f,         21.6599998f,  0.0f,          1.57079637f,    0.0f,
    20.1000004f,    35.0f,          1.0f,         -1.45000005f, 0.0f,          -4.21000004f,   0.0f,
    0.0f,           0.0f,           7.69999981f,  35.0f,        1.0f,          22.8600006f,    0.0f,
    -18.6000004f,   0.0f,           0.0f,         0.0f,         27.0f,         35.0f,          1.0f,
    29.8600006f,    0.0f,           13.0f,        0.0f,         0.0f,          0.0f,           27.0f,
    35.0f,          1.0f,           -17.8299999f, 1.46000004f,  -5.13999987f,  1.57079637f,    0.0f,
    0.0f,           9.69999981f,    12.1999998f,  1.0f,         -8.77999973f,  0.0f,           13.8900003f,
    0.0f,           1.57079637f,    0.0f,         20.1000004f,  35.0f,         1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           0.0f,         0.0f,         0.0f,          1.57079637f,    0.0f,
    0.0f,           2358.0f,        2358.0f,      1.0f,         32.9000015f,   0.0f,           -5.5f,
    0.0f,           0.0f,           0.0f,         30.0f,        54.4000015f,   1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           45.2999992f,  -13.8999996f, 30.3999996f,   -0.0884881988f, 0.0363028497f,
    -0.174532935f,  25.2999992f,    39.9000015f,  1.0f,         45.2000008f,   1.60000002f,    -11.8999996f,
    -0.0418879054f, 0.00191986223f, 0.154810712f, 15.8000002f,  31.7800007f,   1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           -6.69999981f, 0.0f,         4.0999999f,    0.0f,           -1.57079637f,
    0.0f,           5.5f,           7.9000001f,   1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f};
/* Twelve 0xFFFFFFFF words after the float table; no reader, unrelated to the packet code. */
const unsigned int x3_gPacketUnreadSentinelWords[12] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                                     0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                                     0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
