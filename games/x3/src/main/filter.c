#include "common.h"
#include "main/Packet.h"
#include "gs.h"
#include "main/xgl_pad.h"
#include "main/xgl_2.h"

#include "quadword.h"
#include "vu0_macro.h"
typedef int s32;

typedef long long s64;

typedef struct DrawEnvRecord {
    s32 workBase;
    s32 frameBase;
    s32 red;
    s32 green;
    s32 blue;
    s32 blendFix;  /* +0x14: FIX value of GS ALPHA */
    s32 blendMode; /* +0x18: 0 to 7, picks the GS ALPHA equation */
    s32 sourceRect[4];
    s32 destinationRect[4];
    s32 textureBlockWidth; /* +0x3C: TEX0 TBW of the source page */
    s32 frameBlockWidth;   /* +0x40: FRAME FBW of the target page */
    s32 texturePsm;        /* +0x44: TEX0 pixel format of the source */
    s32 framePsm;          /* +0x48: FRAME pixel format of the target */
    s32 unk4C;
    s64 zbuf;  /* GS ZBUF_1 value */
    s64 test;  /* GS TEST_1 value */
    s64 clamp; /* GS CLAMP_1 value */
    union {
        u64 all;
        s32 pageOffset;
        struct {
            s32 z;
            s32 bits;
        } word;
    } flags; /* +0x68 */
} DrawEnvRecord;

/* The single draw environment record every filter and area sender fills before sending it (struct completed below with
 * the xgl filter code). */
static struct DrawEnvRecord gDrawArea;
void x3_drawAreaSetWindow(s32, s32, s32, s32, s32, s32, s32, s32, s32, s32);

/* Returns the draw environment record gDrawArea. */
struct DrawEnvRecord *x3_drawEnvGetRecord(void) {
    return &gDrawArea;
}

#define DRAW_FLAG_EDGES (0xFULL << 32) /* bits 32..35: redraw an edge line */
#define DRAW_FLAG_EDGE(edge) (1ULL << (32 + (edge)))
#define DRAW_FLAG_INSETS (0xFULL << 40) /* bits 40..43: shrink the source rectangle */
#define DRAW_FLAG_INSET(edge) (1ULL << (40 + (edge)))
#define DRAW_FLAG_COLOR (1ULL << 48) /* use the record's own colour */
/* Origin added to every 12.4 vertex coordinate (X2 uses the same values for its gauge origin; a lead, not X3 proof). */
#define DRAW_VERTEX_ORIGIN_X 0x6FF8
#define DRAW_VERTEX_ORIGIN_Y 0x71F7

void x3_xglPacketBufferInit(s32 spr_address);
void x3_xglPacketAppendEntry(s32 word0, s32 word1, s32 word2, s32 word3);
void x3_xglPacketAppendQuad(s64 highDoubleword, s64 lowDoubleword);
void x3_xglPacketFinishTag(void);
void x3_xglPacketSendDirect(s32 address, s32 qwordCount);
DrawEnvRecord *x3_drawEnvGetRecord(void);
void x3_drawEnvSendRecordPacket(void);

/* Sends the draw environment packet of drawRecord: GS state, the work texture sprite and, when flagged,
 * its edge rectangles (DRAW_FLAG_EDGES) or inset source rectangle (DRAW_FLAG_INSETS). */
void x3_drawEnvSendRecordPacket(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_TEXFLUSH, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, drawRecord->zbuf);
    x3_xglPacketAppendQuad(GS_TEST_1, drawRecord->test);
    x3_xglPacketAppendQuad(GS_CLAMP_1, drawRecord->clamp);
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)drawRecord->frameBase | ((s64)drawRecord->frameBlockWidth << 16) |
                                        ((s64)drawRecord->framePsm << 24) | ((s64)0xFF000000U << 32));
    switch (drawRecord->blendMode) {
    case 5: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x58 | ((s64)drawRecord->blendFix << 32)); break;
    case 6: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x52 | ((s64)drawRecord->blendFix << 32)); break;
    case 7: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x98 | ((s64)drawRecord->blendFix << 32)); break;
    case 4: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x54 | ((s64)drawRecord->blendFix << 32)); break;
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x68 | ((s64)drawRecord->blendFix << 32)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x62 | ((s64)drawRecord->blendFix << 32)); break;
    case 3: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0xA8 | ((s64)drawRecord->blendFix << 32)); break;
    case 0:
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x64 | ((s64)drawRecord->blendFix << 32)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(drawRecord->workBase * 32) | ((s64)drawRecord->textureBlockWidth << 14) |
                                       ((s64)drawRecord->texturePsm << 20) | ((s64)10 << 26) | ((s64)9 << 30) |
                                       ((s64)1 << 34));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    if (drawRecord->flags.all & DRAW_FLAG_COLOR) {
        x3_xglPacketAppendQuad(GS_RGBAQ, (s64)drawRecord->red | ((s64)drawRecord->green << 8) |
                                          ((s64)drawRecord->blue << 16) | ((s64)0x80 << 24) | ((s64)0x3F800000 << 32));
    } else {
        x3_xglPacketAppendQuad(GS_RGBAQ, (s64)0x80 | ((s64)0x80 << 8) | ((s64)0x80 << 16) | ((s64)0x80 << 24) |
                                          ((s64)0x3F800000 << 32));
    }
    if (drawRecord->flags.all & DRAW_FLAG_EDGES) {
        DrawEnvRecord original = *drawRecord;

        if (drawRecord->flags.all & DRAW_FLAG_EDGE(0)) {
            drawRecord->destinationRect[1]++;
            x3_xglPacketAppendQuad(GS_PRIM, 0x152);
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[0] * 16) | ((s64)(original.sourceRect[1] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[0] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[1] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[2] * 16) | ((s64)(original.sourceRect[1] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[2] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[1] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
        }
        if (drawRecord->flags.all & DRAW_FLAG_EDGE(1)) {
            drawRecord->destinationRect[3]--;
            x3_xglPacketAppendQuad(GS_PRIM, 0x152);
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[0] * 16) | ((s64)(original.sourceRect[3] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[0] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[3] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[2] * 16) | ((s64)(original.sourceRect[3] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[2] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[3] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
        }
        if (drawRecord->flags.all & DRAW_FLAG_EDGE(2)) {
            drawRecord->destinationRect[0]++;
            x3_xglPacketAppendQuad(GS_PRIM, 0x152);
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[0] * 16) | ((s64)(original.sourceRect[1] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[0] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[1] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[0] * 16) | ((s64)(original.sourceRect[3] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[0] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[3] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
        }
        if (drawRecord->flags.all & DRAW_FLAG_EDGE(3)) {
            drawRecord->destinationRect[2]--;
            x3_xglPacketAppendQuad(GS_PRIM, 0x152);
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[2] * 16) | ((s64)(original.sourceRect[1] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[2] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[1] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
            x3_xglPacketAppendQuad(GS_UV, (s64)(original.sourceRect[2] * 16) | ((s64)(original.sourceRect[3] * 16) << 16));
            x3_xglPacketAppendQuad(GS_XYZF2, (s64)(original.destinationRect[2] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                              ((s64)(original.destinationRect[3] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                              ((s64)original.flags.word.z << 32));
        }
    } else if (drawRecord->flags.all & DRAW_FLAG_INSETS) {
        if (drawRecord->flags.all & DRAW_FLAG_INSET(0)) {
            drawRecord->sourceRect[1]++;
        }
        if (drawRecord->flags.all & DRAW_FLAG_INSET(1)) {
            drawRecord->sourceRect[3]--;
        }
        if (drawRecord->flags.all & DRAW_FLAG_INSET(2)) {
            drawRecord->sourceRect[0]++;
        }
        if (drawRecord->flags.all & DRAW_FLAG_INSET(3)) {
            drawRecord->sourceRect[2]--;
        }
    }
    x3_xglPacketAppendQuad(GS_PRIM, 0x156);
    x3_xglPacketAppendQuad(GS_UV, (s64)(drawRecord->sourceRect[0] * 16) | ((s64)(drawRecord->sourceRect[1] * 16) << 16));
    x3_xglPacketAppendQuad(GS_XYZF2, (s64)(drawRecord->destinationRect[0] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                      ((s64)(drawRecord->destinationRect[1] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                      ((s64)drawRecord->flags.word.z << 32));
    x3_xglPacketAppendQuad(GS_UV, (s64)(drawRecord->sourceRect[2] * 16) | ((s64)(drawRecord->sourceRect[3] * 16) << 16));
    x3_xglPacketAppendQuad(GS_XYZF2, (s64)(drawRecord->destinationRect[2] * 16 + DRAW_VERTEX_ORIGIN_X) |
                                      ((s64)(drawRecord->destinationRect[3] * 16 + DRAW_VERTEX_ORIGIN_Y) << 16) |
                                      ((s64)drawRecord->flags.word.z << 32));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
    drawRecord->flags.word.bits = 0;
}

/* Local view of the render state block: the pages the filters draw into. spareBase and drawBase are the filters' own
 * names; the work page is a full-size spare page, spareBase a second one used at half size, drawBase the page the
 * frame is drawn into. */
typedef struct XglDrawBuffers {
    u8 unk00[8];
    u16 depthBase;   /* +0x08: ZBUF page */
    u16 displayPage; /* +0x0A: page the display circuit reads (the 640-wide 16-bit display buffer in the scaled mode) */
    u16 unk0C;
    u16 workBase;  /* +0x0E: page of the work texture */
    u16 unk10;     /* +0x10 */
    u16 spareBase; /* +0x12: spare half-size work page of the filters */
    u16 unk14;     /* +0x14 */
    u16 drawBase;  /* +0x16: page the frame is drawn into; the filters read and write it back */
    u16 largeBase; /* +0x18 */
    u8 unmodeled_1A[0x1C - 0x1A];
    void (*finalPacketCallbacks[19])(s32); /* +0x1C: [7] = slotSendFrame, [18] = slotSetFixedValue (see xgl_render.h) */
} XglDrawBuffers;

extern XglDrawBuffers x3_gRenderStateBlock;
void x3_drawEnvSendLargeArea();

/* Draw area: work page = display page, frame page = work page, 8x8 blocks, no edge or inset flags. */
void x3_drawEnvSendLargeArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.drawBase;
    drawRecord->frameBase = x3_gRenderStateBlock.workBase;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    x3_drawEnvSendRecordPacket();
}

void x3_drawEnvSendHalfDrawArea();

/* Draw area for the half draw: work = display, frame = unk10 page, 8x4 blocks, edge flags. */
void x3_drawEnvSendHalfDrawArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.drawBase;
    drawRecord->frameBase = x3_gRenderStateBlock.unk10;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_EDGES;
    x3_drawEnvSendRecordPacket();
}

s32 x3_xglRenderScaledModeIsOn();
void x3_drawEnvSetFieldArea(void);

/* Draw area for the field: in the scaled display mode the 640-wide display page (10 blocks wide), otherwise the large
 * page. */
void x3_drawEnvSetFieldArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    if (x3_xglRenderScaledModeIsOn()) {
        drawRecord->textureBlockWidth = 10;
        drawRecord->texturePsm = 2;
        drawRecord->workBase = x3_gRenderStateBlock.displayPage;
    } else {
        drawRecord->textureBlockWidth = 8;
        drawRecord->texturePsm = 0;
        drawRecord->workBase = x3_gRenderStateBlock.largeBase;
    }
    drawRecord->frameBlockWidth = 8;
    drawRecord->framePsm = 0;
    drawRecord->frameBase = x3_gRenderStateBlock.workBase;
    x3_drawEnvSendRecordPacket();
}

void x3_drawEnvSendWorkFrameArea();

/* Draw area: work = work page, frame = frame page, 8x4 blocks, edge flags. */
void x3_drawEnvSendWorkFrameArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.workBase;
    drawRecord->frameBase = x3_gRenderStateBlock.spareBase;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_EDGES;
    x3_drawEnvSendRecordPacket();
}

void x3_drawEnvSendHalfDrawLastArea();

/* Draw area for the last half draw: work = work, frame = unk14 page, 8x4, edge flags. */
void x3_drawEnvSendHalfDrawLastArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.workBase;
    drawRecord->frameBase = x3_gRenderStateBlock.unk14;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_EDGES;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = work page, frame = unk10 page, 8x4 blocks, edge flags. */
void x3_drawEnvSendWorkFrameEdges(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.workBase;
    drawRecord->frameBase = x3_gRenderStateBlock.unk10;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_EDGES;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = work page, frame = display page, 8x8 blocks, no flags. */
void x3_drawEnvSendWorkDisplayArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.workBase;
    drawRecord->frameBase = x3_gRenderStateBlock.drawBase;
    drawRecord->textureBlockWidth = 8;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = unk14 page, frame = frame page, 4x4 blocks, no flags. */
void x3_drawEnvSendSecondaryFrameArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.unk14;
    drawRecord->frameBase = x3_gRenderStateBlock.spareBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = unk14 page, frame = display page, 4x8 blocks, inset flags. */
void x3_drawEnvSendSecondaryDisplayInsets(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.unk14;
    drawRecord->frameBase = x3_gRenderStateBlock.drawBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_INSETS;
    x3_drawEnvSendRecordPacket();
}

void x3_drawEnvSendHalfDisplayArea();

/* Draw area: work = unk10 page, frame = display page, 4x8 blocks, inset flags. */
void x3_drawEnvSendHalfDisplayArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.unk10;
    drawRecord->frameBase = x3_gRenderStateBlock.drawBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_INSETS;
    x3_drawEnvSendRecordPacket();
}

void x3_drawEnvSendHalfDisplayNextArea();

/* Draw area: work = unk10 page, frame = work page, 4x8 blocks, inset flags. */
void x3_drawEnvSendHalfDisplayNextArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.unk10;
    drawRecord->frameBase = x3_gRenderStateBlock.workBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_INSETS;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = unk10 page, frame = frame page, 4x4 blocks, no flags. */
void x3_drawEnvSendPrimaryFrameArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.unk10;
    drawRecord->frameBase = x3_gRenderStateBlock.spareBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 4;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = frame page, frame = work page, 4x8 blocks, inset flags. */
void x3_drawEnvSendFrameWorkInsetArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.spareBase;
    drawRecord->frameBase = x3_gRenderStateBlock.workBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_INSETS;
    x3_drawEnvSendRecordPacket();
}

/* Draw area: work = frame page, frame = display page, 4x8 blocks, inset flags. */
void x3_drawEnvSendFrameDisplayInsetArea(void) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = x3_gRenderStateBlock.spareBase;
    drawRecord->frameBase = x3_gRenderStateBlock.drawBase;
    drawRecord->textureBlockWidth = 4;
    drawRecord->frameBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->flags.all |= DRAW_FLAG_INSETS;
    x3_drawEnvSendRecordPacket();
}

/* Large window (512x448) and the default draw area drawEnvSendLargeArea. */
void x3_drawEnvSetLarge(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x200, 0x1C0);
    x3_drawEnvSendLargeArea();
}

/* Half-draw window (256x224) and the half-draw area drawEnvSendHalfDrawArea. */
void x3_drawEnvSetHalfDraw(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
    x3_drawEnvSendHalfDrawArea();
}

/* Field window: 640 wide in the scaled display mode, else 512; 447 high. Then drawEnvSetFieldArea(). */
void x3_drawEnvSetField(void) {
    if (x3_xglRenderScaledModeIsOn() != 0) {
        x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x280, 0x1BF, 0, 0, 0x200, 0x1BF);
    } else {
        x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1BF, 0, 0, 0x200, 0x1BF);
    }
    x3_drawEnvSetFieldArea();
}

/* Half-display window (256x224) and the area drawEnvSendHalfDisplayArea. */
void x3_drawEnvSetHalfDisplay(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
    x3_drawEnvSendHalfDisplayArea();
}

/* Half-display window (256x224) and the area drawEnvSendHalfDisplayNextArea. */
void x3_drawEnvSetHalfDisplayNext(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
    x3_drawEnvSendHalfDisplayNextArea();
}

/* Window pair 512x448 / 256x224, then the area drawEnvSendWorkFrameArea. */
void x3_drawEnvSetHalfDrawNext(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
    x3_drawEnvSendWorkFrameArea();
}

/* Window pair 512x448 / 256x224, then the area drawEnvSendHalfDrawLastArea (last half draw). */
void x3_drawEnvSetHalfDrawLast(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
    x3_drawEnvSendHalfDrawLastArea();
}

/* Same window pair and area drawEnvSendHalfDrawLastArea as drawEnvSetHalfDrawLast, for a repeated half draw. */
void x3_drawEnvSetHalfDrawRepeat(void) {
    x3_drawAreaSetWindow(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
    x3_drawEnvSendHalfDrawLastArea();
}

/* Draws a flat-coloured rectangle (startX,startY)-(endX,endY) on a draw page with the given alpha. */
void x3_drawRectOnPage(s32 pageId, s32 alpha, s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 width;

    width = 0x200;
    if (pageId == x3_gRenderStateBlock.spareBase || pageId == x3_gRenderStateBlock.unk14 ||
        pageId == x3_gRenderStateBlock.unk10) {
        width = 0x100;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x30000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, x3_gRenderStateBlock.depthBase | (0x9880LL << 17));
    x3_xglPacketAppendQuad(GS_FRAME_1, pageId | ((s64)width << 10) | 0x00FFFFFF00000000ULL);
    x3_xglPacketAppendQuad(GS_RGBAQ, ((s64)alpha << 24) | 0x3F80000000000000ULL);
    x3_xglPacketAppendQuad(GS_PRIM, 6);
    {
        s32 xFixed = (startX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (startY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16));
    }
    {
        s32 xFixed = (endX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (endY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16));
    }
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)(0x80000 | pageId) | 0xFF00000000000000ULL);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Draws the rectangle (startX,startY)-(endX,endY) on a draw page; the frame word is the page with its width. */
void x3_drawRectOnPageNoFba(s32 pageId, s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 width;

    width = 0x200;
    if (pageId == x3_gRenderStateBlock.spareBase || pageId == x3_gRenderStateBlock.unk14 ||
        pageId == x3_gRenderStateBlock.unk10) {
        width = 0x100;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x30000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, x3_gRenderStateBlock.depthBase | (0x9880ULL << 17));
    x3_xglPacketAppendQuad(GS_FRAME_1, pageId | ((s64)width << 10) | 0x00FFFFFF00000000ULL);
    x3_xglPacketAppendQuad(GS_RGBAQ, 0xFE00ULL << 46);
    x3_xglPacketAppendQuad(GS_PRIM, 6);
    x3_xglPacketAppendQuad(GS_XYZF2,
                        ((startX << 4) + DRAW_VERTEX_ORIGIN_X) | ((s64)((startY << 4) + DRAW_VERTEX_ORIGIN_Y) << 16));
    x3_xglPacketAppendQuad(GS_XYZF2,
                        ((endX << 4) + DRAW_VERTEX_ORIGIN_X) | ((s64)((endY << 4) + DRAW_VERTEX_ORIGIN_Y) << 16));
    x3_xglPacketAppendQuad(GS_FRAME_1, (pageId | 0x80000) | (0xFF00ULL << 48));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Same packet as drawRectOnPageNoFba with the FBA register set to 1 before the rectangle and 0 after it. */
void x3_drawRectOnPageFba(s32 pageId, s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 width;

    width = 0x200;
    if (pageId == x3_gRenderStateBlock.spareBase || pageId == x3_gRenderStateBlock.unk14 ||
        pageId == x3_gRenderStateBlock.unk10) {
        width = 0x100;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 1);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x30000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, x3_gRenderStateBlock.depthBase | (0x9880ULL << 17));
    x3_xglPacketAppendQuad(GS_FRAME_1, pageId | ((s64)width << 10) | 0x00FFFFFF00000000ULL);
    x3_xglPacketAppendQuad(GS_RGBAQ, 0xFE00ULL << 46);
    x3_xglPacketAppendQuad(GS_PRIM, 6);
    x3_xglPacketAppendQuad(GS_XYZF2,
                        ((startX << 4) + DRAW_VERTEX_ORIGIN_X) | ((s64)((startY << 4) + DRAW_VERTEX_ORIGIN_Y) << 16));
    x3_xglPacketAppendQuad(GS_XYZF2,
                        ((endX << 4) + DRAW_VERTEX_ORIGIN_X) | ((s64)((endY << 4) + DRAW_VERTEX_ORIGIN_Y) << 16));
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, (pageId | 0x80000) | (0xFF00ULL << 48));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Draws the rectangle (startX,startY)-(endX,endY) at depth z on a draw page. */
void x3_drawRectOnPageDepth(s32 pageId, s32 depth, s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 width;
    s64 depthBits;

    width = 0x200;
    if (pageId == x3_gRenderStateBlock.spareBase || pageId == x3_gRenderStateBlock.unk14 ||
        pageId == x3_gRenderStateBlock.unk10) {
        width = 0x100;
    }
    depthBits = (s64)depth << 32;
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 1);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x70000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, x3_gRenderStateBlock.depthBase | (0x9880LL << 17));
    x3_xglPacketAppendQuad(GS_FRAME_1, pageId | ((s64)width << 10) | 0x00FFFFFF00000000ULL);
    x3_xglPacketAppendQuad(GS_RGBAQ, 0x3F80000000000000ULL);
    x3_xglPacketAppendQuad(GS_PRIM, 6);
    {
        s32 xFixed = (startX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (startY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16) | depthBits);
    }
    {
        s32 xFixed = (endX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (endY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16) | depthBits);
    }
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)(0x80000 | pageId) | 0xFF00000000000000ULL);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Draws the rectangle (startX,startY)-(endX,endY) filled with colour (0xRRGGBB) on a draw page. */
void x3_drawRectOnPageColour(s32 pageId, u32 color, s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 width;
    s32 red;
    s32 green;
    s32 blue;

    red = (color >> 16) & 0xFF;
    green = (color >> 8) & 0xFF;
    blue = color & 0xFF;
    width = 0x200;
    if (pageId == x3_gRenderStateBlock.spareBase || pageId == x3_gRenderStateBlock.unk14 ||
        pageId == x3_gRenderStateBlock.unk10) {
        width = 0x100;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x30000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, x3_gRenderStateBlock.depthBase | (0x9880LL << 17));
    x3_xglPacketAppendQuad(GS_FRAME_1, pageId | ((s64)width << 10) | 0xFF00000000000000ULL);
    x3_xglPacketAppendQuad(GS_RGBAQ, ((s64)blue << 16) | ((s64)green << 8) | red | 0x3F80000000000000ULL);
    x3_xglPacketAppendQuad(GS_PRIM, 6);
    {
        s32 xFixed = (startX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (startY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16));
    }
    {
        s32 xFixed = (endX << 4) + DRAW_VERTEX_ORIGIN_X;
        s32 yFixed = (endY << 4) + DRAW_VERTEX_ORIGIN_Y;

        x3_xglPacketAppendQuad(GS_XYZF2, (s64)xFixed | ((s64)yFixed << 16));
    }
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)(0x80000 | pageId) | 0xFF00000000000000ULL);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

extern s32 x3_gPacketBufferBase;
extern s32 x3_gPacketEntryCount;
extern s32 x3_gTagQuadCount;

typedef struct PacketEntry {
    s32 word0;
    s32 word1;
    s32 word2;
    s32 word3;
} PacketEntry;

typedef struct XglObject {
    s32 unk00;
    s32 depth;       /* +0x04: z of every vertex */
    s32 centerX;     /* +0x08 */
    s32 centerY;     /* +0x0C */
    s32 wavelength;  /* +0x10 */
    s32 amplitude;   /* +0x14 */
    s32 extentX;     /* +0x18 */
    s32 extentY;     /* +0x1C */
    s32 phaseStep;   /* +0x20 */
    s32 blendAmount; /* +0x24: fixed alpha */
    s32 blendMode;   /* +0x28 */
    s32 halfHeight;  /* +0x2C: draws to the half-height page */
    u8 unk30[0x0C];
    s32 modeId; /* +0x3C: 1 displaces along the radius, 2 along both axes */
    s32 phaseX; /* +0x40 */
    s32 phaseY; /* +0x44 */
    u8 unk48[0x08];
    s32 flags; /* +0x50: either of bits 3 and 4 stops the phase */
} XglObject;

/* Starts an empty packet at spr_address (the scratchpad buffer). */
void x3_xglPacketBufferInit(s32 spr_address) {
    extern s32 x3_gPacketCursor;

    x3_gPacketCursor = spr_address;
    x3_gPacketEntryCount = 0;
    x3_gPacketBufferBase = spr_address;
}

/* Appends one entry of four words and starts a new tag with zero quadwords. */
void x3_xglPacketAppendEntry(s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    extern void *x3_gPacketCursor;
    extern void *x3_gPacketLastTag;
    s32 *packetCursor;

    packetCursor = x3_gPacketCursor;
    packetCursor[0] = firstWord;
    packetCursor[1] = secondWord;
    packetCursor[2] = thirdWord;
    packetCursor[3] = fourthWord;
    x3_gPacketCursor = packetCursor + 4;
    x3_gPacketLastTag = packetCursor;
    x3_gTagQuadCount = 0;
    x3_gPacketEntryCount += 1;
}

/* Appends one quadword of four integer words to the packet and counts it in the open tag. */
void x3_xglPacketAppendWordQuad(s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    extern s32 *x3_gPacketCursor;
    s32 *packetCursor;

    packetCursor = x3_gPacketCursor;
    packetCursor[0] = firstWord;
    packetCursor[1] = secondWord;
    packetCursor[2] = thirdWord;
    packetCursor[3] = fourthWord;
    x3_gPacketCursor = packetCursor + 4;
    x3_gPacketEntryCount += 1;
    x3_gTagQuadCount += 1;
}

/* Appends one quadword of four floats to the packet and counts it in the open tag. */
void x3_xglPacketAppendFloatQuad(f32 x, f32 y, f32 z, f32 w) {
    extern f32 *x3_gPacketCursor;
    f32 *packetCursor;
    s32 entryCountAfter;
    s32 nextTagQuadCount;

    packetCursor = x3_gPacketCursor;
    entryCountAfter = x3_gPacketEntryCount + 1;
    nextTagQuadCount = x3_gTagQuadCount + 1;
    packetCursor[0] = x;
    packetCursor[1] = y;
    packetCursor[2] = z;
    packetCursor[3] = w;
    x3_gPacketCursor = packetCursor + 4;
    x3_gPacketEntryCount = entryCountAfter;
    x3_gTagQuadCount = nextTagQuadCount;
}

/* Appends one GIF A+D quadword: the data in the low doubleword, the register in the high one. */
void x3_xglPacketAppendQuad(s64 highDoubleword, s64 lowDoubleword) {
    extern void *x3_gPacketCursor;
    s64 *packetCursor = x3_gPacketCursor;
    s32 oldPacketEntryCount;
    s32 nextPacketEntryCount;
    s32 nextTagQuadCount;
    s32 tagQuadCountStore;
    s64 *nextPacketCursor;

    oldPacketEntryCount = x3_gPacketEntryCount;
    nextTagQuadCount = x3_gTagQuadCount + 1;
    nextPacketCursor = packetCursor + 2;
    nextPacketEntryCount = oldPacketEntryCount + 1;
    packetCursor[0] = lowDoubleword;
    tagQuadCountStore = nextTagQuadCount;
    /* kept: the do-while(0) block decides the emitted order of the tail stores. */
    do {
        packetCursor[1] = highDoubleword;
        x3_gPacketCursor = nextPacketCursor;
        x3_gPacketEntryCount = nextPacketEntryCount;
        x3_gTagQuadCount = tagQuadCountStore;
    } while (0);
}

/* ORs the quadword count of the open tag into the tag word. */
void x3_xglPacketFinishTag(void) {
    extern s32 *x3_gPacketLastTag;
    *x3_gPacketLastTag |= x3_gTagQuadCount;
}

void sceVif1PkAddDirectDataN(XglPacket *packet, s32 address, s32 qwordCount);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
XglPacket *x3_xglPacketGetCurrent();

/* Sends the current packet through the VIF direct path (or the given address and count). */
void x3_xglPacketSendDirect(s32 dataAddress, s32 qwordCount) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, (dataAddress != 0) ? dataAddress : x3_gPacketBufferBase,
                            (qwordCount != 0) ? qwordCount : x3_gPacketEntryCount);
    sceVif1PkCloseDirectHLCode(packet);
}

/* Number of entries in the current packet. */
s32 x3_xglPacketGetEntryCount(void) {
    return x3_gPacketEntryCount;
}

/* Number of quadwords in the open tag. */
s32 x3_xglPacketGetQuadCount(void) {
    return x3_gTagQuadCount;
}

/* Stores four words into a packet entry. */
void x3_xglPacketSetEntryWords(PacketEntry *packetEntry, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    packetEntry->word0 = firstWord;
    packetEntry->word1 = secondWord;
    packetEntry->word2 = thirdWord;
    packetEntry->word3 = fourthWord;
}

/* Stores a GIF A+D quadword into a packet entry, low doubleword first. */
void x3_xglPacketSetEntryQuad(s64 *packetEntry, s64 highDoubleword, s64 lowDoubleword) {
    packetEntry[0] = lowDoubleword;
    packetEntry[1] = highDoubleword;
}

/* Converts hue (degrees), saturation and value (0-255) to RGB (0-255): the standard HSV sector formula. */
void x3_colorHsvToRgb(s32 hue, u8 saturation, u8 maxChannel, s32 *red, s32 *green, s32 *blue) {
    s32 angle;
    s32 sector;
    f32 fraction;
    s32 minChannel;
    s32 fallingChannel;
    s32 risingChannel;

    angle = hue % 360;
    sector = angle / 60;
    fraction = (f32)angle / 60.0f - (f32)sector;
    minChannel = maxChannel * (255 - saturation);
    minChannel >>= 8;
    fallingChannel = maxChannel * (255.0f - saturation * fraction);
    fallingChannel >>= 8;
    risingChannel = maxChannel * (255.0f - saturation * (1.0f - fraction));
    risingChannel >>= 8;
    switch (sector) {
    case 0:
        *red = maxChannel;
        *green = risingChannel;
        *blue = minChannel;
        break;
    case 1:
        *red = fallingChannel;
        *green = maxChannel;
        *blue = minChannel;
        break;
    case 2:
        *red = minChannel;
        *green = maxChannel;
        *blue = risingChannel;
        break;
    case 3:
        *red = minChannel;
        *green = fallingChannel;
        *blue = maxChannel;
        break;
    case 4:
        *red = risingChannel;
        *green = minChannel;
        *blue = maxChannel;
        break;
    case 5:
        *red = maxChannel;
        *green = minChannel;
        *blue = fallingChannel;
        break;
    }
}

/* Sends an empty packet whose entry sets GS_SCISSOR_1 to x 0..511, y 0..447. */
void x3_xglPacketSendFixedHeader(void) {
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 0xE, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, (((0x01BF0000L << 0x10) | 0x1FF) << 0x10));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

XglCamera *x3_xglStudioSelectGetActiveCamera(int studioIndex);

/* Sends GS_SCISSOR_1 for the active camera window: startX = left, startY = top, endX = right - 1, endY = bottom - 1. */
void x3_drawEnvSetCameraScissor(void) {
    XglCamera *camera;
    s32 bottom;
    s32 right;
    s32 top;
    s32 left;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    bottom = camera->screen.window.component[3];
    left = camera->screen.window.component[0];
    right = camera->screen.window.component[2];
    top = camera->screen.window.component[1];
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, ((s64)(bottom - 1) << 48) | ((s64)(right - 1) << 16) | ((s64)top << 32) | left);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

extern f32 x3_gXglPacketBudgetMargin;

/* Stores the safety margin of the packet budget in gXglPacketBudgetMargin (checked by xglFilterPacketBudgetExceeded).
 */
void x3_xglSetPacketBudgetMargin(f32 offsetAmount) {
    x3_gXglPacketBudgetMargin = offsetAmount;
}

f32 x3_xglPacketUsedPercentBySize();
f32 x3_xglPacketUsedPercentByCursor();

/* Nonzero when the packet buffer is nearly full: 85 minus the stored margin is below either packet fill percentage
 * (xglPacketUsedPercentBySize or xglPacketUsedPercentByCursor). */
s32 x3_xglFilterPacketBudgetExceeded(void) {
    f32 xLimit;
    f32 yLimit;
    f32 remaining;
    s32 xInRange;
    s32 yInRange;

    xLimit = x3_xglPacketUsedPercentBySize();
    yLimit = x3_xglPacketUsedPercentByCursor();
    yInRange = 1;
    remaining = 85.0f - x3_gXglPacketBudgetMargin;
    xInRange = 1;
    if (!(remaining < xLimit)) {
        xInRange = 0;
    }
    if (!(remaining < yLimit)) {
        yInRange = 0;
    }
    return xInRange | yInRange;
}

/* Head of the studio block: the flags word at +0x00 and the counter at +0x18. */
typedef struct StudioBlockHead {
    long long studioFlags;
    unsigned char unmodeled_08[0x10];
    s32 unmodeled_18;
} StudioBlockHead;

extern s64 x3_gSbStudioBlock[];
#define STUDIO_BLOCK_HEAD (*(StudioBlockHead *)x3_gSbStudioBlock)

/* True when the filter passes must be skipped: the studio block has flag 1 set with its word at +0x18 clear, or the
 * packet buffer is nearly full (xglFilterPacketBudgetExceeded). */
s32 x3_xglFilterShouldSkip(void) {
    s32 skipFilter;

    skipFilter = 0;
    if (((s32)(STUDIO_BLOCK_HEAD.studioFlags & 1) && STUDIO_BLOCK_HEAD.unmodeled_18 == 0) ||
        x3_xglFilterPacketBudgetExceeded()) {
        skipFilter = 1;
    }
    return skipFilter;
}

/* Like interpolateLinear, with the result in 12.4 fixed point (times 16). */
s32 x3_interpolateLinearFixed16(s32 mapInput, s32 mapMin, s32 mapMax, s32 scaledMin, s32 scaledMax) {
    f32 mapOffset;
    f32 scaledSpan;
    f32 mapSpan;

    mapOffset = mapInput - mapMin;
    scaledSpan = scaledMax - scaledMin;
    mapSpan = mapMax - mapMin;
    return ((mapOffset * (scaledSpan / mapSpan)) + scaledMin) * 16.0f;
}

/* Maps mapInput from [mapMin, mapMax] linearly onto [scaledMin, scaledMax]. */
s32 x3_interpolateLinear(s32 mapInput, s32 mapMin, s32 mapMax, s32 scaledMin, s32 scaledMax) {
    f32 mapOffset;
    f32 scaledSpan;
    f32 mapSpan;

    mapOffset = mapInput - mapMin;
    scaledSpan = scaledMax - scaledMin;
    mapSpan = mapMax - mapMin;
    return (mapOffset * (scaledSpan / mapSpan)) + scaledMin;
}

typedef struct WindowCopy {
    s32 unmodeled_00;
    s32 alpha;       /* +0x04 */
    s32 blendMode;   /* +0x08 */
    s32 insetLeft;   /* +0x0C */
    s32 insetRight;  /* +0x10 */
    s32 insetTop;    /* +0x14 */
    s32 insetBottom; /* +0x18 */
    s32 offsetX;     /* +0x1C */
    s32 offsetY;     /* +0x20 */
    s32 unmodeled_24[6];
    s32 source; /* +0x3C: 0 copies the shown frame */
    s32 unmodeled_40[4];
    u32 unmodeled_50 : 2;
    u32 large : 1;
    u32 unmodeled_bits : 29;
} WindowCopy;

void x3_drawEnvSetLarge(void);
s32 x3_xglFilterShouldSkip(void);

/* Screen filter 4, BLUR in the game's filter name list.
 * Draws the studio copy window: the source is the display page (copy->source == 0) or the work page,
 * with insets, offset, alpha and blend mode; skipped when xglFilterShouldSkip(). */
void x3_filterBlurDraw(WindowCopy *copy) {
    XglCamera *camera;
    u32 insetLeft;
    u32 insetRight;
    u32 insetTop;
    u32 insetBottom;
    s32 offsetX;
    s32 offsetY;
    s32 alpha;
    s32 blendMode;
    s32 fromDisplay;
    s32 textureLeft;
    s32 textureTop;
    s32 textureRight;
    s32 textureBottom;
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;

    fromDisplay = copy->source == 0;
    alpha = (u8)copy->alpha;
    blendMode = copy->blendMode;
    insetLeft = (u8)copy->insetLeft;
    insetRight = (u8)copy->insetRight;
    insetTop = (u8)copy->insetTop;
    insetBottom = (u8)copy->insetBottom;
    offsetX = copy->offsetX;
    offsetY = copy->offsetY;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (copy->large || !fromDisplay) {
        x3_drawEnvSetLarge();
    }
    if (x3_xglRenderScaledModeIsOn()) {
        if (fromDisplay) {
            textureLeft = (u32)camera->screen.window.vector.x * 1.25 * 16.0 + (insetLeft << 4);
            textureRight = (u32)camera->screen.window.vector.z * 1.25 * 16.0 - (insetRight << 4);
        } else {
            textureLeft = ((u32)camera->screen.window.vector.x + insetLeft) << 4;
            textureRight = ((u32)camera->screen.window.vector.z - insetRight) << 4;
        }
    } else {
        textureLeft = ((u32)camera->screen.window.vector.x + insetLeft) << 4;
        textureRight = ((u32)camera->screen.window.vector.z - insetRight) << 4;
    }
    textureTop = ((u32)camera->screen.window.vector.y + insetTop) << 4;
    textureBottom = ((u32)camera->screen.window.vector.w - insetBottom) << 4;
    left = ((u32)camera->screen.window.vector.x << 4) + (offsetX << 4) + DRAW_VERTEX_ORIGIN_X;
    right = ((u32)camera->screen.window.vector.z << 4) + (offsetX << 4) + DRAW_VERTEX_ORIGIN_X;
    top = ((u32)camera->screen.window.vector.y << 4) + (offsetY << 4) + DRAW_VERTEX_ORIGIN_Y;
    bottom = ((u32)camera->screen.window.vector.w << 4) + (offsetY << 4) + DRAW_VERTEX_ORIGIN_Y;
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(GS_TEXFLUSH, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, (s64)x3_gRenderStateBlock.depthBase | ((s64)GS_PSMZ24 << 24) | ((s64)1 << 32));
    x3_xglPacketAppendQuad(GS_TEST_1, 0x30000);
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    if (copy->large) {
        x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.workBase | ((s64)8 << 16) | ((s64)0xFF000000U << 32));
    } else {
        x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.drawBase | ((s64)8 << 16) | ((s64)0xFF000000U << 32));
    }
    switch (blendMode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x68 | ((s64)alpha << 32)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x62 | ((s64)alpha << 32)); break;
    case 3: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0xA8 | ((s64)alpha << 32)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, (s64)0x64 | ((s64)alpha << 32)); break;
    }
    if (x3_xglRenderScaledModeIsOn()) {
        if (fromDisplay) {
            x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.displayPage * 32) | ((s64)10 << 14) |
                                               ((s64)2 << 20) | ((s64)10 << 26) | ((s64)9 << 30) | ((s64)1 << 34));
        } else {
            x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.workBase * 32) | ((s64)8 << 14) | ((s64)0 << 20) |
                                               ((s64)9 << 26) | ((s64)9 << 30) | ((s64)1 << 34));
        }
    } else {
        if (fromDisplay) {
            x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.largeBase * 32) | ((s64)8 << 14) | ((s64)0 << 20) |
                                               ((s64)9 << 26) | ((s64)9 << 30) | ((s64)1 << 34));
        } else {
            x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.workBase * 32) | ((s64)8 << 14) | ((s64)0 << 20) |
                                               ((s64)9 << 26) | ((s64)9 << 30) | ((s64)1 << 34));
        }
    }
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_RGBAQ,
                        (s64)0x80 | ((s64)0x80 << 8) | ((s64)0x80 << 16) | ((s64)0x80 << 24) | ((s64)0x3F800000 << 32));
    x3_xglPacketAppendQuad(GS_PRIM, 0x156);
    x3_xglPacketAppendQuad(GS_UV, (s64)textureLeft | ((s64)textureTop << 16));
    x3_xglPacketAppendQuad(GS_XYZF2, (s64)left | ((s64)top << 16));
    x3_xglPacketAppendQuad(GS_UV, (s64)textureRight | ((s64)textureBottom << 16));
    x3_xglPacketAppendQuad(GS_XYZF2, (s64)right | ((s64)bottom << 16));
    if (copy->large) {
        x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.workBase * 32) | ((s64)8 << 14) | ((s64)0 << 20) |
                                           ((s64)9 << 26) | ((s64)9 << 30) | ((s64)1 << 34));
        x3_xglPacketAppendQuad(GS_ALPHA_1, 0x54);
        x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.drawBase | ((s64)8 << 16) | ((s64)0xFF000000U << 32));
        x3_xglPacketAppendQuad(GS_PRIM, 0x156);
        x3_xglPacketAppendQuad(GS_UV, 0);
        x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
        x3_xglPacketAppendQuad(GS_UV, 0x1C002000);
        x3_xglPacketAppendQuad(GS_XYZF2, (s64)0x8FF8 | ((s64)0x8DF7 << 16));
    }
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.drawBase | ((s64)8 << 16) | ((s64)0xFF000000U << 32));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

typedef struct MosaicParams {
    u8 unmodeled_00[4];
    s32 depth;
    s32 centerX;
    s32 centerY;
    s32 width;
    s32 height;
    s32 tagBits;
    s32 red;
    s32 green;
    s32 blue;
    s32 alpha;
    s32 type;
} MosaicParams;

extern s64 x3_gFilterQuadPacketTemplate[];
extern u16 gRenderDisplayBufferBase[];
void sceVif1PkAddDataN(s32 packet, s32 address, s32 qwordCount);

typedef struct GsWords {
    s32 w0;
    s32 w1;
    s32 w2;
    s32 w3;
} GsWords;

/* Stores four words into a GS word block. */
static inline void setWords(GsWords *dst, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    dst->w0 = firstWord;
    dst->w1 = secondWord;
    dst->w2 = thirdWord;
    dst->w3 = fourthWord;
}

/* Scratchpad view of the packet words written by the mosaic filter. */
#define SCRATCHPAD_DOUBLEWORDS ((u64 *)XGL_SCRATCHPAD)
#define SCRATCHPAD_WORDS ((GsWords *)0x70000000)

/* Screen filter 5, MOSAIC in the game's filter name list.
 * Draws one sprite centred on (centerX, centerY) whose texture is clamped with a region-repeat mask (tagBits), so the
 * picture shows as square blocks; the packet is built in the scratchpad and sent through VIF1. */
void x3_filterMosaicDraw(MosaicParams *params, s32 packet) {
    s32 depth = params->depth;
    s32 centerX = params->centerX;
    s32 centerY = params->centerY;
    s32 width = params->width;
    s32 height = params->height;
    s32 tagBits = params->tagBits;
    s32 red = params->red;
    s32 green = params->green;
    s32 blue = params->blue;
    s32 alpha = params->alpha;
    s32 type = params->type;
    s32 halfWidth;
    s32 halfHeight;

    switch (type) {
    case 1: x3_gFilterQuadPacketTemplate[10] = 0x48; break;
    case 2: x3_gFilterQuadPacketTemplate[10] = 0x42; break;
    default: x3_gFilterQuadPacketTemplate[10] = 0x44; break;
    }
    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }
    x3_gFilterQuadPacketTemplate[8] = (s64)(gRenderDisplayBufferBase[0] << 5) | 0x24020000 | ((s64)0x9000 << 18);
    x3_gFilterQuadPacketTemplate[12] = ((s64)(tagBits ^ 0x3FF) << 4) | ((s64)(tagBits ^ 0x3FF) << 24) | 0xF;
    halfWidth = width >> 1;
    halfHeight = height >> 1;
    setWords(SCRATCHPAD_WORDS + 0, 0, 0, 0, 0x51000006);
    setWords(SCRATCHPAD_WORDS + 1, 0x8001, 0x50AB4000, 0x53531, 0);
    setWords(SCRATCHPAD_WORDS + 2, red, green, blue, alpha);
    setWords(SCRATCHPAD_WORDS + 3, (centerX - halfWidth) << 4, (centerY - halfHeight) << 4, 0, 0);
    setWords(SCRATCHPAD_WORDS + 4, ((centerX - halfWidth) << 4) + 0x6FF8, ((centerY - halfHeight) << 4) + 0x71F7, depth,
             0);
    setWords(SCRATCHPAD_WORDS + 5, (centerX + halfWidth) << 4, (centerY + halfHeight) << 4, 0, 0);
    setWords(SCRATCHPAD_WORDS + 6, ((centerX + halfWidth) << 4) + 0x6FF8, ((centerY + halfHeight) << 4) + 0x71F7, depth,
             0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, (s32)x3_gFilterQuadPacketTemplate, 0x1C);
    sceVif1PkAddDataN(packet, SCRATCHPAD_WORDS, 0x1C);
}

/* Screen quad of the filter passes: the rectangle and its colour, read from the caller's record. */
typedef struct ScreenQuad {
    u8 unmodeled_00[4];
    s32 depth;
    s32 centerX;
    s32 centerY;
    s32 width;
    s32 height;
    s32 red;
    s32 green;
    s32 blue;
    u8 unmodeled_24[0x2C];
    u32 flags;
} ScreenQuad;

/* Appends the two corners of a sprite centred on (x, y), at depth z, in 12.4 fixed point. */
static inline void drawSprite(s32 x, s32 y, s32 width, s32 height, s32 depth) {
    s32 halfWidth;
    s32 halfHeight;

    halfWidth = width >> 1;
    halfHeight = height >> 1;
    x3_xglPacketAppendQuad(4, (s64)(((x - halfWidth) << 4) + 0x6FF8) | ((s64)(((y - halfHeight) << 4) + 0x71F7) << 16) |
                               ((s64)depth << 32));
    x3_xglPacketAppendQuad(4, (s64)(((x + halfWidth) << 4) + 0x6FF8) | ((s64)(((y + halfHeight) << 4) + 0x71F7) << 16) |
                               ((s64)depth << 32));
}

/* Sets the RGBAQ colour of the following sprite (alpha 0x80, Q = 1.0). */
static inline void setColor(s32 red, s32 green, s32 blue) {
    x3_xglPacketAppendQuad(1,
                        (s64)red | ((s64)green << 8) | ((s64)blue << 16) | ((s64)0x80 << 24) | ((s64)0x3F800000 << 32));
}

/* Screen filter 6, NEGAPOSI in the game's filter name list.
 * Draws the screen quad into the frame buffer page chosen by quad->flags bit 2 (set: work page). */
void x3_filterNegaposiDraw(ScreenQuad *quad) {
    s32 red;
    s32 blue;
    s32 green;
    s32 x;
    s32 y;
    s32 depth;
    s32 width;
    s32 height;

    x = quad->centerX;
    y = quad->centerY;
    depth = quad->depth;
    width = quad->width;
    height = quad->height;
    red = quad->red;
    green = quad->green;
    blue = quad->blue;
    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
    x3_xglPacketAppendQuad(76, ((quad->flags >> 2) & 1) ? ((s64)x3_gRenderStateBlock.workBase | 0xFF00000000080000ULL)
                                                     : ((s64)x3_gRenderStateBlock.drawBase | 0xFF00000000080000ULL));
    x3_xglPacketAppendQuad(66, 0x80000000A4ULL);
    setColor(red, green, blue);
    x3_xglPacketAppendQuad(0, 70);
    drawSprite(x, y, width, height, depth);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* The screen filter settings passed to the filter passes. */
typedef struct ScreenFilter {
    u8 unk00[4];
    s32 hue;        /* +0x04: degrees */
    s32 saturation; /* +0x08 */
    s32 value;      /* +0x0C */
    s32 blendFix;   /* +0x10: FIX value of GS ALPHA */
    s32 blendMode;  /* +0x14 */
    u8 unk18[0x50 - 0x18];
    u32 unk50_0 : 2;
    u32 additiveBlend : 1; /* +0x50 bit 2 */
} ScreenFilter;

/* VIF MSCAL: start the VU1 microprogram at the given address (in 8-byte units). */
#define XGL_VIF_MSCAL(address) (0x14000000 | ((u32)(address) >> 3))
/* VIF FLUSHA. */
#define XGL_VIF_FLUSHA 0x11000000
/* IEEE-754 bits of 1.0f, the Q (perspective) word of RGBAQ. */
#define XGL_FLOAT_ONE_BITS 0x3F800000
/* Scratchpad start of the packet buffer. */
#define XGL_SCRATCHPAD 0x70000000
/* One word of the packet being built in the scratchpad. */
#define SCRATCHPAD_WORD(index) (((u32 *)XGL_SCRATCHPAD)[index])

extern s32 gFilterHsvPacketQwc[];
extern u8 gFilterHsvPacketData[];
extern u8 gFilterVuMicrocodeStart[];
extern u8 D_40[];
void sceVif1PkRef(XglPacket *packet, void *data, s32 qwordCount, s32 opt1, s32 opt2, s32 irq);
void sceVif1PkOpenUpkCode(XglPacket *packet, s32 vuAddress, s32 unpackCommand, s32 cycleLength, s32 writeLength);
void sceVif1PkAddUpkData128N(XglPacket *packet, s32 address, s32 qwordCount);
void sceVif1PkCloseUpkCode(XglPacket *packet);
void sceVif1PkAddCode(XglPacket *packet, s32 code);

/* Queues one frame copy drawRecord: the work and frame pages, the blend, and the source and destination
 * rectangles of the copy in blocks of textureBlockWidth x frameBlockWidth. */
static inline void xglFilterQueueCopy(s32 workBase, s32 frameBase, s32 blendFix, s32 blendMode, s32 textureBlockWidth,
                                      s32 frameBlockWidth, s32 sourceX0, s32 sourceY0, s32 sourceY1, s32 destinationX0,
                                      s32 destinationY0, s32 destinationX1, s32 destinationY1) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = workBase;
    drawRecord->frameBase = frameBase;
    drawRecord->textureBlockWidth = textureBlockWidth;
    drawRecord->frameBlockWidth = frameBlockWidth;
    drawRecord->texturePsm = 0;
    drawRecord->framePsm = 0;
    drawRecord->blendFix = blendFix;
    drawRecord->blendMode = blendMode;
    drawRecord->sourceRect[0] = sourceX0;
    drawRecord->sourceRect[1] = sourceY0;
    drawRecord->sourceRect[2] = 0x200;
    drawRecord->sourceRect[3] = sourceY1;
    drawRecord->destinationRect[0] = destinationX0;
    drawRecord->destinationRect[1] = destinationY0;
    drawRecord->destinationRect[2] = destinationX1;
    drawRecord->destinationRect[3] = destinationY1;
    x3_drawEnvSendRecordPacket();
}

/* Draws the filtered half of the frame back onto the displayed page: one sprite from screen row top to row
 * bottom (GS XYZ, 1/16 pixel), clipped to the active camera window. */
static inline void xglFilterDrawSprite(ScreenFilter *filter, s32 top, s32 bottom) {
    XglCamera *camera;
    s32 scissorLeft;
    s32 scissorTop;
    s32 scissorRight;
    s32 scissorBottom;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    scissorBottom = camera->screen.window.vector.w;
    scissorRight = camera->screen.window.vector.z;
    scissorTop = camera->screen.window.vector.y;
    scissorLeft = camera->screen.window.vector.x;
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(scissorLeft, scissorRight - 1, scissorTop, scissorBottom - 1));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.spareBase * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    if (filter->additiveBlend) {
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 1, 1, 0));
    } else {
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, 0x80));
    }
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_PRIM, 0x156);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x6FF8, top, 0));
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0xE00));
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x8FF8, bottom, 0));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Screen filter 9, MONOTONE in the game's filter name list.
 * Uploads the colour filter: a hue-tinted gray ramp CLUT, then draws the frame through it with the VU1 sprite program.
 */
void x3_filterMonotoneDraw(ScreenFilter *filter, XglPacket *vifPacket) {
    s32 hue;
    u8 saturation;
    u8 brightness;
    u8 blendFix;
    s32 blendMode;
    s32 red;
    s32 green;
    s32 blue;
    s32 clutIndex;

    hue = filter->hue % 360;
    saturation = filter->saturation;
    brightness = filter->value;
    blendFix = filter->blendFix;
    blendMode = filter->blendMode;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_colorHsvToRgb(hue, saturation, brightness, &red, &green, &blue);
    x3_drawEnvSetLarge();
    sceVif1PkRef(vifPacket, gFilterHsvPacketData, gFilterHsvPacketQwc[0], 0, 0, 0);
    sceVif1PkCnt(vifPacket, 0);

    sceVif1PkOpenUpkCode(vifPacket, 0x40, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendFloatQuad(256.0f, 64.0f, 0.0f, 0.0f);
    x3_xglPacketAppendWordQuad(0x20, 0x38, 0, 0);
    x3_xglPacketAppendWordQuad(0x000201F3, 0x000A01F3, 0x001201F3, 0x001A01F3);
    x3_xglPacketAppendWordQuad(0x002201F3, 0x002A01F3, 0x003201F3, 0x003A01F3);
    x3_xglPacketAppendWordQuad(0x004201F3, 0x004A01F3, 0x005201F3, 0x005A01F3);
    x3_xglPacketAppendWordQuad(0x006201F3, 0x006A01F3, 0x007201F3, 0x007A01F3);
    x3_xglPacketAppendWordQuad(0x008201F3, 0x008A01F3, 0x009201F3, 0x009A01F3);
    x3_xglPacketAppendWordQuad(0x00A201F3, 0x00AA01F3, 0x00B201F3, 0x00BA01F3);
    x3_xglPacketAppendWordQuad(0x00C201F3, 0x00CA01F3, 0x00D201F3, 0x00DA01F3);
    x3_xglPacketAppendWordQuad(0x00E201F3, 0x00EA01F3, 0x00F201F3, 0x00FA01F3);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);

    /* The gray ramp CLUT, in the GS CSM1 order (entries 8-15 and 16-23 of each block of 32 swapped). */
    sceVif1PkOpenUpkCode(vifPacket, 0x60, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(4, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_BITBLTBUF, GS_SET_BITBLTBUF(0, 0, 0, x3_gRenderStateBlock.spareBase * 32, 4, 0));
    x3_xglPacketAppendQuad(GS_TRXPOS, 0);
    x3_xglPacketAppendQuad(GS_TRXREG, GS_SET_TRXREG(16, 16));
    x3_xglPacketAppendQuad(GS_TRXDIR, 0);
    x3_xglPacketAppendEntry(0x40, 0x08000000, 0, 0);
    for (clutIndex = 0; clutIndex < 256; clutIndex += 8) {
        switch (clutIndex & 0x18) {
        case 0:
        case 0x18:
            x3_xglPacketAppendWordQuad(clutIndex * 0x01010101, (clutIndex + 1) * 0x01010101, (clutIndex + 2) * 0x01010101,
                                    (clutIndex + 3) * 0x01010101);
            x3_xglPacketAppendWordQuad((clutIndex + 4) * 0x01010101, (clutIndex + 5) * 0x01010101,
                                    (clutIndex + 6) * 0x01010101, (clutIndex + 7) * 0x01010101);
            break;
        case 0x10:
            x3_xglPacketAppendWordQuad((clutIndex - 8) * 0x01010101, (clutIndex - 7) * 0x01010101,
                                    (clutIndex - 6) * 0x01010101, (clutIndex - 5) * 0x01010101);
            x3_xglPacketAppendWordQuad((clutIndex - 4) * 0x01010101, (clutIndex - 3) * 0x01010101,
                                    (clutIndex - 2) * 0x01010101, (clutIndex - 1) * 0x01010101);
            break;
        case 0x08:
            x3_xglPacketAppendWordQuad((clutIndex + 8) * 0x01010101, (clutIndex + 9) * 0x01010101,
                                    (clutIndex + 10) * 0x01010101, (clutIndex + 11) * 0x01010101);
            x3_xglPacketAppendWordQuad((clutIndex + 12) * 0x01010101, (clutIndex + 13) * 0x01010101,
                                    (clutIndex + 14) * 0x01010101, (clutIndex + 15) * 0x01010101);
            break;
        }
    }
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 2, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_TEXFLUSH, 0);
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.drawBase * 32, 8, 0x1B, 9, 9, 1, 1,
                                               x3_gRenderStateBlock.spareBase * 32, 0, 0, 0, 1));
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);
    sceVif1PkAddCode(vifPacket, XGL_VIF_MSCAL(gFilterVuMicrocodeStart));
    sceVif1PkAddCode(vifPacket, XGL_VIF_FLUSHA);

    /* Pass 1: the frame through the CLUT into the work page. */
    sceVif1PkOpenUpkCode(vifPacket, 0xC0, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 0x12, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, 511, 0, 895));
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(1, 0, 0, 1, 0, 0, 1, 1));
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.spareBase, 8, 0, 0));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, 0x80));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 10, 1, 1, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0);
    x3_xglPacketAppendQuad(GS_TEXA, GS_SET_RGBAQ(0, 0, 0, 0, 0x80));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_xglPacketAppendQuad(GS_PRIM, 0x116);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.spareBase, 8, 2, 0));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 2, 9, 10, 1, 1, 0, 0, 0, 0, 0));
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 1, 0x408B4000, 0x5353, 0);
    x3_xglPacketAppendFloatQuad(0.0f, 0.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28664.0f, 29175.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(0.0f, 0.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28664.0f, 29175.0f, 0.0f, 0.0f);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);

    /* Pass 2: the tint, blended over the frame. */
    sceVif1PkOpenUpkCode(vifPacket, 0xE0, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 9, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.spareBase, 8, 0, 0xFF00FFFF));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(1, 2, 2, 0, 0x26));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x0F, 0x80, XGL_FLOAT_ONE_BITS));
    x3_xglPacketAppendQuad(GS_PRIM, 0x156);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);

    sceVif1PkOpenUpkCode(vifPacket, 0xF0, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 0xA, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_TEXFLUSH, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.spareBase, 8, 0, 0xFF00FFFF));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.spareBase * 32, 8, 0x1B, 9, 9, 1, 1, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x4B));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_xglPacketAppendQuad(GS_PRIM, 0x156);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0xE00));
    x3_xglPacketAppendQuad(GS_XYZF2, 0x7FF78FF8);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);

    /* Pass 3: the filter colour through the VU1 sprite program. */
    sceVif1PkOpenUpkCode(vifPacket, 0x100, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 3, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.spareBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_TEX0_1,
                        GS_SET_TEX0(x3_gRenderStateBlock.spareBase * 32, 16, 0x13, 10, 10, 1, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, 0x80, XGL_FLOAT_ONE_BITS));
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 1, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    x3_xglPacketAppendEntry(GIF_TAG_EOP | 1, 0xC08B4000, 0x53535353, 0x5353);
    x3_xglPacketAppendFloatQuad(128.0f, 0.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28664.0f, 29175.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(384.0f, 32.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28920.0f, 29207.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(64.0f, 64.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28664.0f, 29207.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(192.0f, 96.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28792.0f, 29239.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(320.0f, 64.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28792.0f, 29207.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(448.0f, 96.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28920.0f, 29239.0f, 0.0f, 0.0f);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);

    /* The top half of the frame. */
    sceVif1PkOpenUpkCode(vifPacket, 0x50, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0xE00));
    x3_xglPacketAppendQuad(GS_XYZF2, 0x7FF78FF8);
    x3_xglPacketAppendFloatQuad(0.0f, 0.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28792.0f, 29175.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(128.0f, 7168.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28920.0f, 36343.0f, 0.0f, 0.0f);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);
    sceVif1PkAddCode(vifPacket, XGL_VIF_MSCAL(D_40));
    sceVif1PkAddCode(vifPacket, XGL_VIF_FLUSHA);
    xglFilterQueueCopy(x3_gRenderStateBlock.workBase, x3_gRenderStateBlock.spareBase, blendFix, blendMode, 8, 8, 0, 0, 0xE0,
                       0, 0, 0x200, 0xE0);
    xglFilterDrawSprite(filter, 0x71F7, 0x7FF7);

    /* The bottom half of the frame. */
    sceVif1PkOpenUpkCode(vifPacket, 0x50, 0x6C, 1, 1);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0, 0xE00));
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0x1C00));
    x3_xglPacketAppendQuad(GS_XYZF2, 0x7FF78FF8);
    x3_xglPacketAppendFloatQuad(0.0f, 7168.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28792.0f, 29175.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(128.0f, 14336.0f, 0.0f, 0.0f);
    x3_xglPacketAppendFloatQuad(28920.0f, 36343.0f, 0.0f, 0.0f);
    sceVif1PkAddUpkData128N(vifPacket, XGL_SCRATCHPAD, x3_xglPacketGetEntryCount());
    sceVif1PkCloseUpkCode(vifPacket);
    sceVif1PkAddCode(vifPacket, XGL_VIF_MSCAL(D_40));
    sceVif1PkAddCode(vifPacket, XGL_VIF_FLUSHA);
    xglFilterQueueCopy(x3_gRenderStateBlock.workBase, x3_gRenderStateBlock.spareBase, blendFix, blendMode, 8, 8, 0, 0xE0,
                       0x1C0, 0, 0, 0x200, 0xE0);
    xglFilterDrawSprite(filter, 0x7FF7, 0x8DF7);
}

struct DrawEnvRecord *x3_drawEnvGetRecord(void);

/* Parameters of CROSS FADE (filter 10): the old picture is captured (state 0) and then drawn fading out over `duration`
 * frames (state 1) with the window layout chosen by `kind`. unmodeled_XX fields are not yet read by the code. */
typedef struct CrossFadeParams {
    u8 unk00;
    u8 state;
    u8 unk02;
    u8 unk03;
    u32 duration;
    s32 kind;
    s32 nextPass;
    u8 unmodeled_10[0x30];
    s32 elapsed;
    u8 unmodeled_44[0xC];
    u32 unk50_0 : 1;
    u32 done : 1;
    u32 unk50_2 : 2;
    u32 paused : 1;
    u32 unk50_6 : 27;
} CrossFadeParams;

/* Sets the blend and the source and destination rectangles of the draw environment record. */
static inline void setWin(s32 blendFix, s32 blendMode, s32 sourceX, s32 sourceY, s32 sourceW, s32 sourceH,
                          s32 destinationX, s32 destinationY, s32 destinationW, s32 destinationH) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = sourceX;
    record->sourceRect[1] = sourceY;
    record->sourceRect[2] = sourceW;
    record->sourceRect[3] = sourceH;
    record->destinationRect[0] = destinationX;
    record->destinationRect[1] = destinationY;
    record->destinationRect[2] = destinationW;
    record->destinationRect[3] = destinationH;
}

/* Sets the work and frame pages, the block size, the blend and the rectangles of the draw environment record. */
static inline void setWindowPages(s32 workBase, s32 frameBase, s32 textureBlockWidth, s32 frameBlockWidth,
                                  s32 texturePsm, s32 framePsm, s32 blendFix, s32 blendMode, s32 sourceX, s32 sourceY,
                                  s32 sourceW, s32 sourceH, s32 destinationX, s32 destinationY, s32 destinationW,
                                  s32 destinationH) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->workBase = workBase;
    record->textureBlockWidth = textureBlockWidth;
    record->texturePsm = texturePsm;
    record->frameBase = frameBase;
    record->frameBlockWidth = frameBlockWidth;
    record->framePsm = framePsm;
    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = sourceX;
    record->sourceRect[1] = sourceY;
    record->sourceRect[2] = sourceW;
    record->sourceRect[3] = sourceH;
    record->destinationRect[0] = destinationX;
    record->destinationRect[1] = destinationY;
    record->destinationRect[2] = destinationW;
    record->destinationRect[3] = destinationH;
}

/* Screen filter 10, CROSS FADE in the game's filter name list. */
void x3_filterCrossFadeDraw(CrossFadeParams *crossFade) {
    s32 elapsed;
    u32 duration;
    u32 kind;
    s32 alpha;
    s32 done;
    s32 paused;
    s32 *elapsedPtr;
    s32 *nextPtr;
    nextPtr = &crossFade->nextPass;
    elapsedPtr = &crossFade->elapsed;
again:
    elapsed = *elapsedPtr;
    duration = crossFade->duration;
    kind = crossFade->kind;
    alpha = 128.0f - (f32)elapsed / (f32)duration * 128.0f;
    done = elapsed == duration;
    paused = crossFade->paused;
    switch (crossFade->state) {
    case 0:
        x3_xglPacketSendFixedHeader();
        switch (kind) {
        case 0:
        default: x3_drawEnvSetLarge(); break;
        case 1: x3_drawEnvSetHalfDraw(); break;
        case 2:
            setWindowPages(x3_gRenderStateBlock.drawBase, x3_gRenderStateBlock.unk10, 8, 8, 0, 2, 128, 3, 0, 0, 0x200, 0x1C0,
                           0, 0, 0x200, 0xE0);
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 32;
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 33;
            x3_drawEnvSendRecordPacket();
            break;
        case 3:
            setWindowPages(x3_gRenderStateBlock.drawBase, x3_gRenderStateBlock.unk10, 8, 4, 0, 2, 128, 3, 0, 0, 0x200, 0x1C0,
                           0, 0, 0x100, 0x1C0);
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 34;
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 35;
            x3_drawEnvSendRecordPacket();
            break;
        }
        x3_drawEnvSetCameraScissor();
    case 1:
        if (done) {
            if (*nextPtr == 0) {
                crossFade->done = 1;
            }
            break;
        }
        if (!paused) {
            (*elapsedPtr)++;
        }
        if (x3_xglFilterShouldSkip()) {
            break;
        }
        switch (kind) {
        case 0:
        default:
            setWin(alpha, 0, 0, 0, 0x200, 0x1C0, 0, 0, 0x200, 0x1C0);
            x3_drawEnvSendWorkDisplayArea();
            break;
        case 1:
            setWin(alpha, 0, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
            x3_drawEnvSendHalfDisplayArea();
            break;
        case 2:
            setWindowPages(x3_gRenderStateBlock.unk10, x3_gRenderStateBlock.drawBase, 8, 8, 2, 0, alpha, 0, 0, 0, 0x200, 0xE0,
                           0, 0, 0x200, 0x1C0);
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 40;
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 41;
            x3_drawEnvSendRecordPacket();
            break;
        case 3:
            setWindowPages(x3_gRenderStateBlock.unk10, x3_gRenderStateBlock.drawBase, 4, 8, 2, 0, alpha, 0, 0, 0, 0x100,
                           0x1C0, 0, 0, 0x200, 0x1C0);
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 42;
            x3_drawEnvGetRecord()->flags.all |= (u64)1 << 43;
            x3_drawEnvSendRecordPacket();
            break;
        }
        break;
    }
    if (*nextPtr != 0) {
        crossFade->state = 0;
        *elapsedPtr = 0;
        *nextPtr = 0;
        goto again;
    }
}

typedef struct WaveFilter {
    u8 unmodeled_00[4];
    s32 depth;       /* +0x04: z of every sprite */
    s32 amplitudeX;  /* +0x08 */
    s32 phaseStepX;  /* +0x0C */
    s32 offsetStepX; /* +0x10 */
    s32 amplitudeY;  /* +0x14 */
    s32 phaseStepY;  /* +0x18 */
    s32 offsetStepY; /* +0x1C */
    s32 blendAmount; /* +0x20: fixed alpha */
    s32 mode;        /* +0x24 */
    u8 unmodeled_28[0x40 - 0x28];
    s32 offsetX; /* +0x40: 12-bit phase of the x wave */
    s32 offsetY; /* +0x44: 12-bit phase of the y wave */
    u8 unmodeled_48[0x50 - 0x48];
    u32 unmodeled_50 : 3;
    u32 frozen : 1; /* either bit stops the wave's phase */
    u32 stopped : 1;
    u32 unmodeled_50_5 : 27;
} WaveFilter;

typedef struct WaveSprite {
    PacketEntry firstTexel;
    PacketEntry firstPoint;
    PacketEntry secondTexel;
    PacketEntry secondPoint;
} WaveSprite;

#define WAVE_COLUMNS 16
#define WAVE_ROWS 14
#define WAVE_CELL 512 /* 32 pixels in 12.4 fixed point */
#define WAVE_ORIGIN_X 0x6FF8
#define WAVE_ORIGIN_Y 0x71F7
#define WAVE_PIXEL_FIXED(pixels) ((pixels) << 4)

/* Clamps value into [low, high]. */
static inline u32 waveClamp(u32 coord, u32 lowBound, u32 highBound) {
    u32 result;

    if (coord < lowBound) {
        result = lowBound;
    } else {
        result = (highBound < coord) ? highBound : coord;
    }
    return result;
}

/* Writes the four words of a wave packet tag. */
static inline void waveSetTag(PacketEntry *tag, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    tag->word0 = firstWord;
    tag->word1 = secondWord;
    tag->word2 = thirdWord;
    tag->word3 = fourthWord;
}

float x3_xglSin(float angle);

/* Screen filter 11, SWELL2 in the game's filter name list.
 * Wave pass: advances the two 12-bit wave phases and sends a 16 x 14 grid of sprites whose corners
 * are displaced by the wave, clamped to the window. */
void x3_filterSwell2Draw(WaveFilter *filter, s32 packet) {
    s32 depth = filter->depth;
    s32 amplitudeX = filter->amplitudeX;
    s32 phaseStepX = filter->phaseStepX;
    s32 offsetStepX = filter->offsetStepX;
    s32 amplitudeY = filter->amplitudeY;
    s32 phaseStepY = filter->phaseStepY;
    s32 offsetStepY = filter->offsetStepY;
    s32 blendAmount = filter->blendAmount;
    s32 mode = filter->mode;
    s32 *offsetX = &filter->offsetX;
    s32 *offsetY = &filter->offsetY;
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;
    s32 column;
    s32 row;
    f32 phaseX;
    f32 phaseY;
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    XglCamera *camera;
    u32 *columnOffsets = (u32 *)XGL_SCRATCHPAD;       /* 17 column offsets */
    u32 *rowOffsets = (u32 *)(XGL_SCRATCHPAD + 0x44); /* 17 row offsets */
    WaveSprite *sprite = (WaveSprite *)(XGL_SCRATCHPAD + 0x80);
    s32 nextColumn;
    s32 i;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowLeft = camera->screen.window.vector.x;
    windowTop = camera->screen.window.vector.y;
    windowRight = camera->screen.window.vector.z;
    windowBottom = camera->screen.window.vector.w;
    if (!(filter->frozen || filter->stopped)) {
        *offsetX = (*offsetX + offsetStepX) & 0xFFF;
        *offsetY = (*offsetY + offsetStepY) & 0xFFF;
    }
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_drawEnvSetLarge();
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x70000);
    switch (mode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x68); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x62); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x64); break;
    }
    x3_xglPacketAppendQuad(GS_TEX0_1, (x3_gRenderStateBlock.workBase << 5) | 0x24020000 | ((s64)0xC800 << 19));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);

    waveSetTag((PacketEntry *)XGL_SCRATCHPAD, 0x80E0, 0x40AF4000, 0x5353, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, 1);

    phaseX = (f32)*offsetX * 0.0015343555f;
    phaseY = (f32)*offsetY * 0.0015343555f;
    for (i = 0; i < 17; i++) {
        columnOffsets[i] = (u32)((f32)amplitudeX * x3_xglSin(phaseX));
        rowOffsets[i] = (u32)((f32)amplitudeY * x3_xglSin(phaseY));
        phaseX += (f32)(255 - phaseStepX) * 3.1415927f / 255.0f;
        phaseY += (f32)(255 - phaseStepY) * 3.1415927f / 255.0f;
    }
    /* The edges of the screen do not move. */
    columnOffsets[WAVE_COLUMNS] = 0;
    columnOffsets[0] = 0;
    rowOffsets[WAVE_ROWS] = 0;
    rowOffsets[0] = 0;

    left = WAVE_PIXEL_FIXED(windowLeft);
    top = WAVE_PIXEL_FIXED(windowTop);
    right = WAVE_PIXEL_FIXED(windowRight);
    bottom = WAVE_PIXEL_FIXED(windowBottom);
    for (column = 0; column < WAVE_COLUMNS; column++) {
        for (row = 0; row < WAVE_ROWS; row++) {
            nextColumn = column * WAVE_CELL + WAVE_CELL;
            sprite->firstTexel.word0 = waveClamp(column * WAVE_CELL + columnOffsets[column], left, right);
            sprite->firstTexel.word1 = waveClamp(WAVE_PIXEL_FIXED(row * 32) + rowOffsets[row], top, bottom);
            sprite->firstTexel.word2 = 0;
            sprite->firstTexel.word3 = 0;
            sprite->firstPoint.word0 = column * WAVE_CELL + WAVE_ORIGIN_X;
            sprite->firstPoint.word1 = WAVE_PIXEL_FIXED(row * 32) + WAVE_ORIGIN_Y;
            sprite->firstPoint.word2 = depth;
            sprite->firstPoint.word3 = 0;
            sprite->secondTexel.word0 = waveClamp(nextColumn + columnOffsets[column + 1], left, right);
            sprite->secondTexel.word1 = waveClamp(WAVE_PIXEL_FIXED((row + 1) * 32) + rowOffsets[row + 1], top, bottom);
            sprite->secondTexel.word2 = 0;
            sprite->secondTexel.word3 = 0;
            sprite->secondPoint.word0 = WAVE_PIXEL_FIXED((column + 1) * 32) + WAVE_ORIGIN_X;
            sprite->secondPoint.word1 = (row + 1) * WAVE_CELL + WAVE_ORIGIN_Y;
            sprite->secondPoint.word2 = depth;
            sprite->secondPoint.word3 = 0;
            sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD + 0x80, 4);
        }
    }
    sceVif1PkCloseDirectHLCode(packet);
}

u32 x3_xglSRand(void);

typedef struct WavyBlurParams {
    u8 unmodeled_00[4];
    s32 alpha;         /* +0x04: copied into every tile */
    s32 originX;       /* +0x08 */
    s32 originY;       /* +0x0C */
    s32 step;          /* +0x10: tile spacing, at least 4 */
    s32 enabled;       /* +0x14: zero skips the warp */
    s32 mode;          /* +0x18: selects the GS alpha word of the header */
    s32 useFieldAreas; /* +0x1C: nonzero when the field draw areas are used (display-sized in the scaled mode), else the
                          large areas */
} WavyBlurParams;

static f32 gXglWarpRandomScales[512];
extern s32 x3_gXglWarpGifTag[];

typedef struct WarpVertex {
    s32 u;
    s32 v;
    s32 unmodeled_08;
    s32 unmodeled_0C;
    s32 x;
    s32 y;
    s32 alpha;
    s32 unmodeled_1C;
} WarpVertex;

#define DRAW_ENV_SET_BLOCK(record, destX, destY, destW, destH, srcW, srcH)                                             \
    (record) = x3_drawEnvGetRecord();                                                                                     \
    (record)->blendFix = 0x80;                                                                                         \
    (record)->blendMode = 3;                                                                                           \
    (record)->sourceRect[0] = 0;                                                                                       \
    (record)->sourceRect[1] = 0;                                                                                       \
    (record)->sourceRect[2] = (srcW);                                                                                  \
    (record)->sourceRect[3] = (srcH);                                                                                  \
    (record)->destinationRect[0] = (destX);                                                                            \
    (record)->destinationRect[1] = (destY);                                                                            \
    (record)->destinationRect[2] = (destW);                                                                            \
    (record)->destinationRect[3] = (destH)

#define WARP_SCREEN_WIDTH 0x200
#define WARP_SCREEN_HEIGHT 0x1C0

/* Screen filter 12, WAVY BLUR in the game's filter name list.
 * Radial zoom blur: four GS draw passes over the 512x448 screen, then a triangle fan from the zoom centre with one
 * vertex per step along the screen edges (each edge texel pulled towards the centre by a random scale), sent as
 * one VIF direct packet. */
void x3_filterWavyBlurDraw(WavyBlurParams *params, s32 packet) {
    s32 alpha;
    s32 originX;
    s32 originY;
    s32 step;
    s32 enabled;
    s32 mode;
    s32 useFieldAreas;
    XglCamera *camera;
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;
    s32 mirrorShiftX;
    s32 mirrorShiftY;
    DrawEnvRecord *record;
    WarpVertex *vertex;
    WarpVertex *firstVertex;
    s32 *packetWords;
    u32 randomRange;
    f32 *scaleCursor;
    s32 vertexCount;
    s32 scaleIndex;
    s32 i;
    s32 j;

    mirrorShiftX = 0;
    mirrorShiftY = 0;
    alpha = params->alpha;
    step = params->step;
    originX = params->originX;
    originY = params->originY;
    enabled = params->enabled;
    mode = params->mode;
    useFieldAreas = params->useFieldAreas;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowLeft = camera->screen.window.vector.x;
    windowTop = camera->screen.window.vector.y;
    windowRight = camera->screen.window.vector.z;
    windowBottom = camera->screen.window.vector.w;
    if (step < 4) {
        step = 4;
    }
    if (enabled == 0) {
        return;
    }
    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }
    randomRange = 11U;
    scaleCursor = gXglWarpRandomScales;
    for (scaleIndex = 511; scaleIndex >= 0; scaleIndex--) {
        *scaleCursor = ((s32)(x3_xglSRand() % randomRange)) * 0.01f + 0.9;
        scaleCursor++;
    }
    scaleIndex = 0;

    /* The origin is pulled back inside the window, mirrored across its edge. */
    if (originX < windowLeft) {
        s32 mirroredOriginX = windowLeft - (windowRight - windowLeft);

        mirrorShiftX = 0x100;
        if (originX < mirroredOriginX) {
            originX = mirroredOriginX;
        }
    }
    if (windowRight < originX) {
        s32 mirroredOriginX = windowRight + (windowRight - windowLeft);

        mirrorShiftX = 0;
        if (mirroredOriginX < originX) {
            originX = mirroredOriginX;
        }
    }
    if (originY < windowTop) {
        s32 mirroredOriginY = windowTop - (windowBottom - windowTop);

        mirrorShiftY = 0xE0;
        if (originY < mirroredOriginY) {
            originY = mirroredOriginY;
        }
    }
    if (windowBottom < originY) {
        s32 mirroredOriginY = windowBottom + (windowBottom - windowTop);

        mirrorShiftY = 0;
        if (mirroredOriginY < originY) {
            originY = mirroredOriginY;
        }
    }

    x3_xglPacketSendFixedHeader();
    if (useFieldAreas != 0) {
        if (x3_xglRenderScaledModeIsOn() != 0) {
            DRAW_ENV_SET_BLOCK(record, 0, 0, 0x100, 0xE0, 0x100, 0xE0);
            x3_drawEnvSendHalfDisplayNextArea();
            DRAW_ENV_SET_BLOCK(record, 0x100, 0, 0x200, 0xE0, 0x100, 0xE0);
            x3_drawEnvSendHalfDisplayNextArea();
            DRAW_ENV_SET_BLOCK(record, 0, 0xE0, 0x100, 0x1C0, 0x100, 0xE0);
            x3_drawEnvSendHalfDisplayNextArea();
            DRAW_ENV_SET_BLOCK(record, 0x100, 0xE0, 0x200, 0x1C0, 0x100, 0xE0);
            x3_drawEnvSendHalfDisplayNextArea();
        } else {
            DRAW_ENV_SET_BLOCK(record, 0, 0, 0x100, 0xE0, 0x200, 0x1C0);
            x3_drawEnvSetFieldArea();
            DRAW_ENV_SET_BLOCK(record, 0x100, 0, 0x200, 0xE0, 0x200, 0x1C0);
            x3_drawEnvSetFieldArea();
            DRAW_ENV_SET_BLOCK(record, 0, 0xE0, 0x100, 0x1C0, 0x200, 0x1C0);
            x3_drawEnvSetFieldArea();
            DRAW_ENV_SET_BLOCK(record, 0x100, 0xE0, 0x200, 0x1C0, 0x200, 0x1C0);
            x3_drawEnvSetFieldArea();
        }
    } else {
        DRAW_ENV_SET_BLOCK(record, 0, 0, 0x100, 0xE0, 0x200, 0x1C0);
        x3_drawEnvSendLargeArea();
        DRAW_ENV_SET_BLOCK(record, 0x100, 0, 0x200, 0xE0, 0x200, 0x1C0);
        x3_drawEnvSendLargeArea();
        DRAW_ENV_SET_BLOCK(record, 0, 0xE0, 0x100, 0x1C0, 0x200, 0x1C0);
        x3_drawEnvSendLargeArea();
        DRAW_ENV_SET_BLOCK(record, 0x100, 0xE0, 0x200, 0x1C0, 0x200, 0x1C0);
        x3_drawEnvSendLargeArea();
    }

    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(windowLeft, windowRight - 1, windowTop, windowBottom - 1));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    switch (mode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, enabled)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, enabled)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, enabled)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x50000);
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);

    /* Vertex 0 is the centre; the packet tag takes the first 16 bytes of scratchpad. */
    vertex = (WarpVertex *)(XGL_SCRATCHPAD + 0x10);
    vertexCount = 1;
    vertex->u = (mirrorShiftX * 2 + originX) * 8;
    vertex->v = (mirrorShiftY * 2 + originY) * 8;
    vertex->unmodeled_08 = 0;
    vertex->unmodeled_0C = 0;
    vertex->x = originX * 16 + 0x6FF8;
    vertex->y = originY * 16 + 0x71F7;
    vertex->alpha = alpha;
    vertex->unmodeled_1C = 0;
    vertex++;

    /* Top edge, left to right. */
    for (i = 0; i < WARP_SCREEN_WIDTH; i += step) {
        f32 scale = gXglWarpRandomScales[scaleIndex];
        u32 vertexU;
        u32 vertexV;

        scaleIndex++;
        vertexU = (u32)(((f32)originX + (f32)(i - originX) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftX * 16));
        vertex->u = vertexU;
        vertexV = (u32)(((f32)originY + (f32)(-originY) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftY * 16));
        vertex->v = vertexV;
        vertex->unmodeled_08 = 0;
        vertex->unmodeled_0C = 0;
        vertex->x = i * 16 + 0x6FF8;
        vertex->y = 0x71F7;
        vertex->alpha = alpha;
        vertex->unmodeled_1C = 0;
        vertex++;
        vertexCount++;
    }

    /* Right edge, top to bottom. */
    for (j = 0; j < WARP_SCREEN_HEIGHT; j += step) {
        f32 scale = gXglWarpRandomScales[scaleIndex];
        u32 vertexU;
        u32 vertexV;

        scaleIndex++;
        vertexU = (u32)(((f32)originX + (f32)(WARP_SCREEN_WIDTH - originX) * scale) * 16.0f * 0.5f +
                        (f32)(mirrorShiftX * 16));
        vertex->u = vertexU;
        vertexV = (u32)(((f32)originY + (f32)(j - originY) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftY * 16));
        vertex->v = vertexV;
        vertex->unmodeled_08 = 0;
        vertex->unmodeled_0C = 0;
        vertex->x = 0x8FF8;
        vertex->y = j * 16 + 0x71F7;
        vertex->alpha = alpha;
        vertex->unmodeled_1C = 0;
        vertex++;
        vertexCount++;
    }

    /* Bottom edge, right to left. */
    for (i = WARP_SCREEN_WIDTH; i > 0; i -= step) {
        f32 scale = gXglWarpRandomScales[scaleIndex];
        u32 vertexU;
        u32 vertexV;

        scaleIndex++;
        vertexU = (u32)(((f32)originX + (f32)(i - originX) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftX * 16));
        vertex->u = vertexU;
        vertexV = (u32)(((f32)originY + (f32)(WARP_SCREEN_HEIGHT - originY) * scale) * 16.0f * 0.5f +
                        (f32)(mirrorShiftY * 16));
        vertex->v = vertexV;
        vertex->unmodeled_08 = 0;
        vertex->unmodeled_0C = 0;
        vertex->x = i * 16 + 0x6FF8;
        vertex->y = 0x8DF7;
        vertex->alpha = alpha;
        vertex->unmodeled_1C = 0;
        vertex++;
        vertexCount++;
    }

    /* Left edge, bottom to top. */
    for (j = WARP_SCREEN_HEIGHT - step; j > 0; j -= step) {
        f32 scale = gXglWarpRandomScales[scaleIndex];
        u32 vertexU;
        u32 vertexV;

        scaleIndex++;
        vertexU = (u32)(((f32)originX + (f32)(-originX) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftX * 16));
        vertex->u = vertexU;
        vertexV = (u32)(((f32)originY + (f32)(j - originY) * scale) * 16.0f * 0.5f + (f32)(mirrorShiftY * 16));
        vertex->v = vertexV;
        vertex->unmodeled_08 = 0;
        vertex->unmodeled_0C = 0;
        vertex->x = 0x6FF8;
        vertex->y = j * 16 + 0x71F7;
        vertex->alpha = alpha;
        vertex->unmodeled_1C = 0;
        vertex++;
        vertexCount++;
    }

    /* The strip closes on the first edge vertex (vertex 1). */
    vertexCount++;
    packetWords = (s32 *)XGL_SCRATCHPAD;
    packetWords[0] = x3_gXglWarpGifTag[0] | vertexCount;
    packetWords[1] = x3_gXglWarpGifTag[1];
    packetWords[2] = x3_gXglWarpGifTag[2];
    packetWords[3] = x3_gXglWarpGifTag[3];
    packetWords += 4;
    /* The closing vertex repeats vertex 1, read as words. */
    vertex->u = packetWords[8];
    vertex->v = packetWords[9];
    vertex->unmodeled_08 = packetWords[10];
    vertex->unmodeled_0C = packetWords[11];
    vertex->x = packetWords[12];
    vertex->y = packetWords[13];
    vertex->alpha = packetWords[14];
    vertex->unmodeled_1C = packetWords[15];

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, vertexCount * 2 + 1);
    sceVif1PkCloseDirectHLCode(packet);
}

typedef struct RadialBlur {
    s32 unmodeled_00;
    s32 depth;       /* +0x04 */
    s32 centerX;     /* +0x08 */
    s32 centerY;     /* +0x0C */
    s32 radius;      /* +0x10 */
    s32 sectorCount; /* +0x14 */
    s32 stretch;     /* +0x18: rim stretch range, in 1/10000 */
    u8 red;          /* +0x1C */
    u8 unmodeled_1D[3];
    u8 green; /* +0x20 */
    u8 unmodeled_21[3];
    u8 blue; /* +0x24 */
    u8 unmodeled_25[3];
    u8 alpha; /* +0x28 */
    u8 unmodeled_29[3];
    s32 blendMode; /* +0x2C */
    s32 field;     /* +0x30: nonzero copies through the field buffers */
} RadialBlur;

/* A packet quadword moved as one 128-bit value. */
typedef unsigned int PacketQuadword __attribute__((mode(TI)));

#define RADIAL_BLUR_PACKET ((PacketEntry *)XGL_SCRATCHPAD)
#define RADIAL_BLUR_ENTRY(index) ((s64 *)(RADIAL_BLUR_PACKET + (index)))

float x3_xglCos(float angle);

/* Sets the draw record of a radial blur copy: the given source rectangle and the destination (256,0)-(512,256). */
static inline void radialBlurCopySet(s32 blendFix, s32 blendMode, s32 left, s32 top, s32 right, s32 bottom) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = left;
    record->sourceRect[1] = top;
    record->sourceRect[2] = right;
    record->sourceRect[3] = bottom;
    record->destinationRect[0] = 0x100;
    record->destinationRect[1] = 0;
    record->destinationRect[2] = 0x200;
    record->destinationRect[3] = 0x100;
}

/* Screen filter 38, WAVY BLUR2 in the game's filter name list.
 * Radial blur: copies the current frame into the work buffer under a blended
 * quad, then builds a fan of rim vertices around the blur centre and sends it
 * as one GS packet. */
void x3_filterWavyBlur2Draw(RadialBlur *blur) {
    s32 depth;
    s32 centerX;
    s32 centerY;
    s32 radius;
    s32 sectorCount;
    s32 stretch;
    s32 red;
    s32 green;
    s32 blue;
    s32 alpha;
    s32 blendMode;
    s32 field;
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;
    s32 texelU;
    s32 texelV;
    s32 clampedSectorCount;
    s32 sectorIndex;
    s32 texelOrigin;
    PacketEntry *packet;
    PacketEntry *firstRimEntry;
    PacketEntry *entry;
    s32 fixedCenterX;
    s32 fixedCenterY;
    XglCamera *camera;
    f32 stretchScale;
    u32 packetSize;

    depth = blur->depth;
    centerX = blur->centerX;
    centerY = blur->centerY;
    radius = blur->radius;
    sectorCount = blur->sectorCount;
    stretch = blur->stretch;
    red = blur->red;
    green = blur->green;
    blue = blur->blue;
    alpha = blur->alpha;
    blendMode = blur->blendMode;
    field = blur->field;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowLeft = camera->screen.window.vector.x;
    windowTop = camera->screen.window.vector.y;
    windowRight = camera->screen.window.vector.z;
    windowBottom = camera->screen.window.vector.w;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_xglPacketSendFixedHeader();
    if (field) {
        if (x3_xglRenderScaledModeIsOn()) {
            radialBlurCopySet(0x80, 3, windowLeft / 2, windowTop / 2, windowRight / 2, windowBottom / 2);
            x3_drawEnvSendHalfDisplayNextArea();
        } else {
            radialBlurCopySet(0x80, 3, windowLeft, windowTop, windowRight, windowBottom);
            x3_drawEnvSetFieldArea();
        }
    } else {
        radialBlurCopySet(0x80, 3, windowLeft, windowTop, windowRight, windowBottom);
        x3_drawEnvSendLargeArea();
    }

    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(windowLeft, windowRight - 1, windowTop, windowBottom - 1));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0x101, 0x1FF, 0x101, 0x1FF));
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    switch (blendMode) {
    case 3: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, (s64)alpha)); break;
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 0, 1, 0x80)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 0, 1, 0x80)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0x80)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX0_1,
                        GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32 - 0x800, 8, 0, 8, 8, 0, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x50000);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);

    fixedCenterX = centerX << 4;
    fixedCenterY = centerY << 4;
    /* kept: both field arms store 0x1000; the branch decides the emitted code. */
    if (field) {
        texelOrigin = 0x1000;
    } else {
        texelOrigin = 0x1000;
    }
    packet = RADIAL_BLUR_PACKET;
    texelU = x3_interpolateLinearFixed16(centerX, windowLeft, windowRight, 0, 0x100) + texelOrigin;
    texelV = x3_interpolateLinearFixed16(centerY, windowTop, windowBottom, 0, 0x100) + texelOrigin;
    x3_xglPacketSetEntryWords(RADIAL_BLUR_PACKET, GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketSetEntryQuad(RADIAL_BLUR_ENTRY(1), GS_PRIM, 0x15D);
    x3_xglPacketSetEntryQuad(RADIAL_BLUR_ENTRY(2), GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, alpha, XGL_FLOAT_ONE_BITS));
    x3_xglPacketSetEntryQuad(RADIAL_BLUR_ENTRY(3), GS_UV, GS_SET_UV((s64)texelU, (s64)texelV));
    x3_xglPacketSetEntryQuad(RADIAL_BLUR_ENTRY(4), GS_XYZF2,
                          GS_SET_XYZ(fixedCenterX + 0x6FF8, fixedCenterY + 0x71F7, depth));
    x3_xglPacketSetEntryQuad(RADIAL_BLUR_ENTRY(5), GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, 0, XGL_FLOAT_ONE_BITS));
    entry = RADIAL_BLUR_PACKET + 6;
    firstRimEntry = entry;

    stretchScale = stretch ? (f32)stretch / 10000.0f : 0.0f;
    if (sectorCount <= 500) {
        clampedSectorCount = sectorCount;
        if (clampedSectorCount < 3) {
            clampedSectorCount = 3;
        }
    } else {
        clampedSectorCount = 500;
    }
    radius <<= 4;
    windowLeft <<= 4;
    windowRight <<= 4;
    windowTop <<= 4;
    windowBottom <<= 4;
    for (sectorIndex = 0; sectorIndex < clampedSectorCount; sectorIndex++) {
        f32 angle;
        f32 cosine;
        f32 sine;
        f32 rimScale;
        s32 rimX;
        s32 rimY;
        s32 rimU;
        s32 rimV;
        s32 randomStretch;

        angle = 6.283184f / (f32)clampedSectorCount * (f32)sectorIndex;
        sine = x3_xglSin(angle);
        cosine = x3_xglCos(angle);
        randomStretch = (s32)x3_xglSRand() % (__builtin_abs(stretch) + 1);
        rimScale = (f32)randomStretch * stretchScale + 1.0f;
        rimX = (f32)radius * cosine;
        rimY = (f32)radius * sine;
        texelU = (f32)rimX * rimScale;
        texelV = (f32)rimY * rimScale;
        texelV += fixedCenterY;
        rimX += fixedCenterX;
        rimY += fixedCenterY;
        rimU = x3_interpolateLinear(texelU + fixedCenterX, windowLeft, windowRight, 0, 0x1000);
        rimV = x3_interpolateLinear(texelV, windowTop, windowBottom, 0, 0x1000);
        x3_xglPacketSetEntryQuad((s64 *)entry, GS_UV, GS_SET_UV((s64)(rimU + 0x1000), (s64)(rimV + 0x1000)));
        entry++;
        x3_xglPacketSetEntryQuad((s64 *)entry, GS_XYZF2, GS_SET_XYZ(rimX + 0x6FF8, rimY + 0x71F7, depth));
        entry++;
    }

    /* Close the fan with the first rim vertex. */
    *(PacketQuadword *)entry = *(PacketQuadword *)firstRimEntry;
    entry++;
    firstRimEntry++;
    *(PacketQuadword *)entry = *(PacketQuadword *)firstRimEntry;
    entry++;
    packetSize = (u8 *)entry - (u8 *)packet;
    packet->word0 = (packet->word0 & 0x8000) | ((packetSize - 0x10) >> 4);
    x3_xglPacketSendDirect((s32)packet, packetSize >> 4);
}

#define SLOT_SIZE 0x54

typedef struct SlotControlBlock {
    u8 filterNumber; /* +0x00: filter number, the index into gSlotHandlers and gSlotReleaseHooks */
    u8 unk01;
    u8 allocIndex; /* +0x02 */
    u8 slotId;     /* +0x03: key compared by slotFindById, 0 when the record is free */
    s32 issuedCount;
    u8 unmodeled_08[0x40 - 0x08];
    s32 doneCount;
    u8 unmodeled_44[0x50 - 0x44];
    u32 controlFlags; /* +0x50 */
} SlotControlBlock;

static SlotControlBlock gFixedSlots[5];

typedef struct {
    u8 p[0x60];
    f32 win[4];
} CAM;

typedef struct {
    s32 unmodeled_00;
    s32 depth;
    s32 offsetX;
    s32 offsetY;
    s32 unmodeled_10[2];
    s32 alpha;
    s32 mode;
    s32 field;
} ScreenQuadRecord;

/* One VIF direct vertex: window corner in fixed point, depth in the z word. */
typedef struct {
    s32 u;
    s32 v;
    s32 unmodeled_08;
    s32 unmodeled_0C;
    s32 x;
    s32 y;
    s32 depth;
    s32 unmodeled_1C;
} QuadVertex;

void x3_drawEnvSetHalfDisplayNext(void);
void x3_drawEnvSetField(void);

/* Starts an empty packet in the scratchpad with a GIF tag entry. */
static inline void xglPacketBeginGif(void) {
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
}

/* Closes the open tag and sends the packet. */
static inline void xglPacketFinishAndSend(void) {
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

#define SET4(p, a, b, c, d)                                                                                            \
    ((s32 *)(p))[0] = (a);                                                                                             \
    ((s32 *)(p))[1] = (b);                                                                                             \
    ((s32 *)(p))[2] = (c);                                                                                             \
    ((s32 *)(p))[3] = (d);

/* Quad vertex slots follow the 16-byte tag, 0x20 bytes apart. */
#define QUAD_VERTEX_SLOT(slot) ((QuadVertex *)(XGL_SCRATCHPAD + 0x10 + (slot) * 0x20))

/* Screen filter 14, DIR BLUR in the game's filter name list.
 * Screen quad: draws the frame through a blended quad covering the window,
 * shifted by the record's offset and placed at its depth. */
void x3_filterDirBlurDraw(ScreenQuadRecord *quad, s32 packet) {
    s32 depth = quad->depth;
    s32 offsetX = quad->offsetX;
    s32 offsetY = quad->offsetY;
    s32 alpha = quad->alpha;
    s32 mode = quad->mode;
    s32 field = quad->field;
    CAM *camera = x3_xglStudioSelectGetActiveCamera(0);
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;
    s32 offsetXY[2];
    QuadVertex *vertex;

    windowLeft = camera->win[0];
    windowTop = camera->win[1];
    windowRight = camera->win[2];
    windowBottom = camera->win[3];
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (((u8 *)gFixedSlots)[3 * SLOT_SIZE + 1] == 0) {
        if (x3_xglRenderScaledModeIsOn()) {
            if (field) {
                x3_drawEnvSetHalfDisplayNext();
            } else {
                x3_drawEnvSetLarge();
            }
        } else {
            if (field) {
                x3_drawEnvSetField();
            } else {
                x3_drawEnvSetLarge();
            }
        }
    } else {
        if (field) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }
    offsetXY[0] = offsetX;
    offsetXY[1] = -offsetY;
    xglPacketBeginGif();
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_CLAMP_1, 1);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    switch (mode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, alpha)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alpha)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX0_1, (x3_gRenderStateBlock.workBase * 32) | 0x24020000 | ((s64)0xC800 << 19));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEST_1, 0x50000);
    xglPacketFinishAndSend();
    vertex = (QuadVertex *)XGL_SCRATCHPAD;
    SET4(vertex, 0x8000, 0x20AE4000, 0x53, 0)
    vertex = QUAD_VERTEX_SLOT(0);
    vertex->u = windowLeft * 16;
    vertex->v = windowTop * 16;
    vertex->unmodeled_08 = 0;
    vertex->unmodeled_0C = 0;
    vertex->x = (windowLeft + offsetXY[0]) * 16 + 0x6FF8;
    vertex->y = (windowTop + offsetXY[1]) * 16 + 0x71F7;
    vertex->depth = depth;
    vertex->unmodeled_1C = 0;
    vertex = QUAD_VERTEX_SLOT(1);
    vertex->u = windowRight * 16;
    vertex->v = windowTop * 16;
    vertex->unmodeled_08 = 0;
    vertex->unmodeled_0C = 0;
    vertex->x = (windowRight + offsetXY[0]) * 16 + 0x6FF8;
    vertex->y = (windowTop + offsetXY[1]) * 16 + 0x71F7;
    vertex->depth = depth;
    vertex->unmodeled_1C = 0;
    vertex = QUAD_VERTEX_SLOT(2);
    vertex->u = windowLeft * 16;
    vertex->v = windowBottom * 16;
    vertex->unmodeled_08 = 0;
    vertex->unmodeled_0C = 0;
    vertex->x = (windowLeft + offsetXY[0]) * 16 + 0x6FF8;
    vertex->y = (windowBottom + offsetXY[1]) * 16 + 0x71F7;
    vertex->depth = depth;
    vertex->unmodeled_1C = 0;
    vertex = QUAD_VERTEX_SLOT(3);
    vertex->u = windowRight * 16;
    vertex->v = windowBottom * 16;
    vertex->unmodeled_08 = 0;
    vertex->unmodeled_0C = 0;
    vertex->x = (windowRight + offsetXY[0]) * 16 + 0x6FF8;
    vertex->y = (windowBottom + offsetXY[1]) * 16 + 0x71F7;
    vertex->depth = depth;
    vertex->unmodeled_1C = 0;
    SCRATCHPAD_WORD(0) = (SCRATCHPAD_WORD(0) & 0x8000) | 4;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, 9);
    sceVif1PkCloseDirectHLCode(packet);
}

typedef struct TwistRingFilter {
    s32 unk00;
    s32 depth;      /* +0x04: z of every vertex */
    s32 centerX;    /* +0x08 */
    s32 centerY;    /* +0x0C */
    s32 radiusX;    /* +0x10: inner radius */
    s32 radiusY;    /* +0x14 */
    s32 width;      /* +0x18: width of the ring */
    s32 twist;      /* +0x1C: largest twist, in degrees */
    s32 noise;      /* +0x20: range of the random radius offset */
    s32 red;        /* +0x24 */
    s32 green;      /* +0x28 */
    s32 blue;       /* +0x2C */
    s32 alpha;      /* +0x30 */
    s32 blendMode;  /* +0x34 */
    s32 halfHeight; /* +0x38: draws to the half-height page */
} TwistRingFilter;

typedef struct TwistRingVertex {
    s32 red;
    s32 green;
    s32 blue;
    s32 alpha;
    s32 texelX;
    s32 texelY;
    s32 unk18;
    s32 unk1C;
    s32 gsX;
    s32 gsY;
    s32 depth;
    s32 unk2C;
} TwistRingVertex;

#define TWIST_RING_SLICES 36
#define TWIST_RING_SLICE_ANGLE 0.17453289f /* 10 degrees */
#define TWIST_RING_PI 3.1415927f
#define TWIST_RING_TWIST(phase, twist) (x3_xglSin(phase) * (f32)(twist) / 180.0f * TWIST_RING_PI)

/* Writes the four words of a twist-ring packet tag. */
static inline void twistRingSetTag(PacketEntry *tag, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    tag->word0 = firstWord;
    tag->word1 = secondWord;
    tag->word2 = thirdWord;
    tag->word3 = fourthWord;
}

/* Sets the quadword count of a twist-ring tag, keeping flag bit 0x8000. */
static inline void twistRingSetCount(PacketEntry *tag, s32 count) {
    tag->word0 &= 0x8000;
    tag->word0 |= count;
}

/* Clamps a 12.4 texel coordinate into [low, high], keeping 16 units (one texel) of margin at each end. */
static inline s32 twistRingTexel(s32 coord, s32 lowBound, s32 highBound) {
    s32 minimum = (lowBound << 4) + 16;
    s32 result;

    if (coord < minimum) {
        result = minimum;
    } else {
        s32 maximum = (highBound << 4) - 16;

        result = coord;
        if (maximum < result) {
            result = maximum;
        }
    }
    return result;
}

/* Converts a pixel coordinate clamped to [low, high] to 12.4 fixed point, plus bias. */
static inline s32 twistRingGsCoordinate(s32 coord, s32 lowBound, s32 highBound, s32 bias) {
    if (lowBound <= coord) {
        return (((highBound < coord) ? highBound : coord) << 4) + bias;
    }
    return (lowBound << 4) + bias;
}

/* Sets the draw record of a twist-ring copy: blend fields, source and destination rectangles. */
static inline void twistRingSetCopy(s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                                    s32 sourceBottom, s32 left, s32 top, s32 right, s32 bottom) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = sourceLeft;
    record->sourceRect[1] = sourceTop;
    record->sourceRect[2] = sourceRight;
    record->sourceRect[3] = sourceBottom;
    record->destinationRect[0] = left;
    record->destinationRect[1] = top;
    record->destinationRect[2] = right;
    record->destinationRect[3] = bottom;
}

/* Screen filter 13, TORUS in the game's filter name list. */
void x3_filterTorusDraw(TwistRingFilter *filter, s32 vifPacket) {
    s32 depth;
    s32 centerX;
    s32 centerY;
    s32 radiusX;
    s32 radiusY;
    s32 width;
    s32 twist;
    s32 noise;
    s32 red;
    s32 green;
    s32 blue;
    s32 filterAlpha;
    s32 blendMode;
    s32 halfHeight;
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    s32 radiusNoise[TWIST_RING_SLICES + 2];
    s32 slice;
    s32 blurPass;

    depth = filter->depth;
    centerX = filter->centerX;
    centerY = filter->centerY;
    radiusX = filter->radiusX;
    radiusY = filter->radiusY;
    width = filter->width;
    twist = filter->twist;
    noise = filter->noise;
    red = filter->red;
    green = filter->green;
    blue = filter->blue;
    filterAlpha = filter->alpha;
    blendMode = filter->blendMode;
    halfHeight = filter->halfHeight;

    {
        XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);

        left = (s32)camera->screen.window.vector.x;
        top = (s32)camera->screen.window.vector.y;
        right = (s32)camera->screen.window.vector.z;
        bottom = (s32)camera->screen.window.vector.w;
    }
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (noise < 0) {
        return;
    }
    x3_xglPacketSendFixedHeader();
    if (x3_xglRenderScaledModeIsOn()) {
        if (halfHeight != 0) {
            x3_drawEnvSetHalfDisplayNext();
        } else {
            x3_drawEnvSetLarge();
        }
    } else {
        if (halfHeight != 0) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }

    for (blurPass = 0; blurPass < 3; blurPass++) {
        twistRingSetCopy(0x81, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
        x3_drawEnvSendWorkFrameArea();
        gDrawArea.test = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2);
        gDrawArea.flags.pageOffset = depth;
        twistRingSetCopy(0x80, 3, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
        x3_drawEnvSendFrameWorkInsetArea();
        gDrawArea.test = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1);
    }

    {
        TwistRingVertex *vertex;
        s32 vertexCount;
        f32 bandWidth;
        s32 bandCount = 3;
        s32 band;

        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        switch (blendMode) {
        case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 0, 1, 0)); break;
        case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 0, 1, 0)); break;
        default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0)); break;
        }
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        vertex = (TwistRingVertex *)XGL_SCRATCHPAD;
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
        x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, 511, 0, 447));
        x3_xglPacketFinishTag();
        x3_xglPacketSendDirect(0, 0);
        x3_drawEnvSetCameraScissor();

        bandWidth = (f32)width / (f32)bandCount;
        twistRingSetTag((PacketEntry *)vertex, 0x8000, 0x30AE4000, 0x531, 0);
        for (slice = 0; slice < TWIST_RING_SLICES; slice++) {
            if (noise != 0) {
                radiusNoise[slice] = ((s32 (*)(void))x3_xglSRand)() % noise;
            } else {
                radiusNoise[slice] = 0;
            }
        }
        radiusNoise[TWIST_RING_SLICES] = radiusNoise[0];
        radiusNoise[TWIST_RING_SLICES + 1] = radiusNoise[1];

        for (slice = 0; slice < TWIST_RING_SLICES; slice++) {
            f32 sine = x3_xglSin((f32)slice * TWIST_RING_SLICE_ANGLE);
            f32 cosine = x3_xglCos((f32)slice * TWIST_RING_SLICE_ANGLE);
            f32 nextSine = x3_xglSin((f32)(slice + 1) * TWIST_RING_SLICE_ANGLE);
            f32 nextCosine = x3_xglCos((f32)(slice + 1) * TWIST_RING_SLICE_ANGLE);

            vertexCount = 0;
            vertex = (TwistRingVertex *)(XGL_SCRATCHPAD + 0x10);
            for (band = 0; band <= bandCount; band++) {
                s32 alpha = filterAlpha;
                f32 bandRadiusX = (f32)(radiusX + width / 2) - (f32)(bandCount - band) * bandWidth;
                f32 bandRadiusY = (f32)(radiusY + width / 2) - (f32)(bandCount - band) * bandWidth;
                f32 phase = TWIST_RING_PI / (f32)bandCount * (f32)band;
                s32 x = (s32)((bandRadiusX + (f32)radiusNoise[slice]) * cosine);
                s32 y = (s32)((bandRadiusY + (f32)radiusNoise[slice]) * sine);
                s32 nextX = (s32)((bandRadiusX + (f32)radiusNoise[slice + 1]) * nextCosine);
                s32 nextY = (s32)((bandRadiusY + (f32)radiusNoise[slice + 1]) * nextSine);
                f32 twistSine = x3_xglSin((f32)slice * TWIST_RING_SLICE_ANGLE + TWIST_RING_TWIST(phase, twist));
                f32 twistCosine = x3_xglCos((f32)slice * TWIST_RING_SLICE_ANGLE + TWIST_RING_TWIST(phase, twist));
                f32 nextTwistSine = x3_xglSin((f32)(slice + 1) * TWIST_RING_SLICE_ANGLE + TWIST_RING_TWIST(phase, twist));
                f32 nextTwistCosine =
                    x3_xglCos((f32)(slice + 1) * TWIST_RING_SLICE_ANGLE + TWIST_RING_TWIST(phase, twist));
                s32 offsetX = (s32)(bandRadiusX * twistCosine) << 4;
                s32 offsetY = (s32)(bandRadiusY * twistSine) << 4;
                s32 nextOffsetX = (s32)(bandRadiusX * nextTwistCosine) << 4;
                s32 nextOffsetY = (s32)(bandRadiusY * nextTwistSine) << 4;

                x += centerX;
                y += centerY;
                nextX += centerX;
                nextY += centerY;
                if (band == 0 || band == bandCount) {
                    alpha = 0;
                }

                vertex->red = red;
                vertex->green = green;
                vertex->blue = blue;
                vertex->alpha = alpha;
                vertex->texelX = twistRingTexel((centerX << 4) + offsetX, left, right);
                vertex->texelY = twistRingTexel((centerY << 4) + offsetY, top, bottom);
                vertex->unk18 = 0;
                vertex->unk1C = 0;
                vertex->gsX = twistRingGsCoordinate(x, left, right, 0x6FF8);
                vertex->gsY = twistRingGsCoordinate(y, top, bottom, 0x71F7);
                vertex->depth = depth;
                vertex->unk2C = 0;
                vertex++;
                vertexCount++;
                vertex->red = red;
                vertex->green = green;
                vertex->blue = blue;
                vertex->alpha = alpha;
                vertex->texelX = twistRingTexel((centerX << 4) + nextOffsetX, left, right);
                vertex->texelY = twistRingTexel((centerY << 4) + nextOffsetY, top, bottom);
                vertex->unk18 = 0;
                vertex->unk1C = 0;
                vertex->gsX = twistRingGsCoordinate(nextX, left, right, 0x6FF8);
                vertex->gsY = twistRingGsCoordinate(nextY, top, bottom, 0x71F7);
                vertex->depth = depth;
                vertex->unk2C = 0;
                vertex++;
                vertexCount++;
            }

            twistRingSetCount((PacketEntry *)XGL_SCRATCHPAD, vertexCount);
            sceVif1PkCnt(vifPacket, 0);
            sceVif1PkOpenDirectHLCode(vifPacket, 0);
            sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 3 + 1);
            sceVif1PkCloseDirectHLCode(vifPacket);
        }
    }
}

void x3_xglObjectRippleDraw(XglObject *object, s32 vifPacket);

/* Screen filter 17, RIPPLE in the game's filter name list. */
void x3_filterRippleDraw(XglObject *object, s32 vifPacket) {
    object->modeId = 1;
    x3_xglObjectRippleDraw(object, vifPacket);
}

/* Screen filter 18, RIPPLE2 in the game's filter name list. */
void x3_filterRipple2Draw(XglObject *object, s32 vifPacket) {
    object->modeId = 2;
    x3_xglObjectRippleDraw(object, vifPacket);
}

typedef struct RingRecord {
    s32 texelX;
    s32 texelY;
    s32 color0;
    s32 color1;
    s32 gsX;
    s32 gsY;
    s32 depth;
    s32 zero;
} RingRecord;

#define RING_SLICES 18
#define RING_SLICE_ANGLE 0.34906578f /* 20 degrees */
#define RING_TWO_PI 6.283184f
#define RING_HALF_PI 1.5707964f
#define RING_FAR 1024.0f

/* Writes the four words of a ring record: texel X and Y, then the two colour words. */
static inline void ringSetTag(RingRecord *tag, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    tag->texelX = firstWord;
    tag->texelY = secondWord;
    tag->color0 = thirdWord;
    tag->color1 = fourthWord;
}

/* Sets the count of a ring record, keeping flag bit 0x8000 of texelX. */
static inline void ringSetCount(RingRecord *tag, s32 count) {
    tag->texelX = (tag->texelX & 0x8000) | count;
}

/* Clamps value into [low, high]. */
static inline s32 ringClamp(s32 coord, s32 lowBound, s32 highBound) {
    s32 result;

    if (coord < lowBound) {
        result = lowBound;
    } else {
        result = coord;
        if (highBound < result) {
            result = highBound;
        }
    }
    return result;
}

/* Converts a pixel coordinate clamped to [low, high] to 12.4 fixed point, plus bias. */
static inline s32 ringGsCoordinate(s32 coord, s32 lowBound, s32 highBound, s32 bias) {
    if (lowBound <= coord) {
        return (((highBound < coord) ? highBound : coord) << 4) + bias;
    }
    return (lowBound << 4) + bias;
}

/* Draws the ripple of an XglObject: a ring mesh of RING_SLICES radial slices whose vertices are displaced by damped
 * sines of the x and y phases (modeId 1 along the radius, 2 along both axes), then sent through vifPacket. */
void x3_xglObjectRippleDraw(XglObject *object, s32 vifPacket) {
    s32 depth;
    s32 centerX;
    s32 centerY;
    s32 wavelength;
    s32 amplitude;
    s32 extentX;
    s32 extentY;
    s32 phaseStep;
    s32 blendAmount;
    s32 blendMode;
    s32 halfHeight;
    s32 modeId;
    s32 ringStep;
    s32 ringCount;

    depth = object->depth;
    centerX = object->centerX;
    centerY = object->centerY;
    wavelength = object->wavelength;
    amplitude = object->amplitude;
    extentX = object->extentX;
    extentY = object->extentY;
    phaseStep = object->phaseStep;
    blendAmount = object->blendAmount;
    blendMode = object->blendMode;
    halfHeight = object->halfHeight;
    modeId = object->modeId;
    ringStep = wavelength / 8;
    if (ringStep < 6) {
        ringStep = 6;
    }
    if (wavelength < ringStep + 1) {
        return;
    }
    ringCount = ((extentX < extentY) ? extentY : extentX) / ringStep;

    {
        s32 left;
        s32 right;
        s32 top;
        s32 bottom;
        float scaleX;
        float scaleY;
        s32 periodX;
        s32 periodY;
        s32 amplitudeX;
        s32 amplitudeY;
        s32 phaseStepX;
        s32 phaseStepY;
        s32 *phaseX;
        s32 *phaseY;
        s32 ring;
        float ringStepX;
        float ringStepY;
        s32 slice;
        RingRecord *cursor;
        s32 vertexCount;
        float angle;
        float nextAngle;
        float sine;
        float cosine;
        float nextSine;
        float nextCosine;

        {
            XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);

            left = (s32)camera->screen.window.vector.x;
            top = (s32)camera->screen.window.vector.y;
            right = (s32)camera->screen.window.vector.z;
            bottom = (s32)camera->screen.window.vector.w;
        }
        scaleX = (extentX < extentY) ? (float)extentX / (float)extentY : 1.0f;
        scaleY = (extentY < extentX) ? (float)extentY / (float)extentX : 1.0f;
        periodX = (s32)((float)wavelength * scaleX) << 5;
        periodY = (s32)((float)wavelength * scaleY) << 5;
        phaseStepX = (s32)((float)phaseStep * scaleX);
        phaseStepY = (s32)((float)phaseStep * scaleY);
        amplitudeX = (s32)((float)amplitude * scaleX);
        amplitudeY = (s32)((float)amplitude * scaleY);

        phaseX = &object->phaseX;
        phaseY = &object->phaseY;
        if ((object->flags & 0x18) == 0) {
            *phaseX += phaseStepX;
            *phaseY += phaseStepY;
            if (*phaseX >= periodX) {
                *phaseX -= periodX;
            }
            if (*phaseX <= -periodX) {
                *phaseX += periodX;
            }
            if (*phaseY >= periodY) {
                *phaseY -= periodY;
            }
            if (*phaseY <= -periodY) {
                *phaseY += periodY;
            }
        }

        if (x3_xglFilterShouldSkip()) {
            return;
        }
        x3_xglPacketSendFixedHeader();
        if (x3_xglRenderScaledModeIsOn() != 0) {
            if (halfHeight != 0) {
                x3_drawEnvSetHalfDisplayNext();
            } else {
                x3_drawEnvSetLarge();
            }
        } else {
            if (halfHeight != 0) {
                x3_drawEnvSetField();
            } else {
                x3_drawEnvSetLarge();
            }
        }

        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
        x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(left, right - 1, top, bottom - 1));
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
        switch (blendMode) {
        case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, blendAmount)); break;
        case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, blendAmount)); break;
        default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, blendAmount)); break;
        }
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        cursor = (RingRecord *)XGL_SCRATCHPAD;
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglPacketFinishTag();
        x3_xglPacketSendDirect(0, 0);

        ringStepX = (float)ringStep * scaleX;
        ringStepY = (float)ringStep * scaleY;
        ringSetTag(cursor, 0x8000, 0x20AE4000, 0x53, 0);

        for (slice = 0; slice < RING_SLICES; slice++) {
            angle = (float)slice * RING_SLICE_ANGLE;
            sine = x3_xglSin(angle);
            cosine = x3_xglCos(angle);
            nextAngle = (float)(slice + 1) * RING_SLICE_ANGLE;
            nextSine = x3_xglSin(nextAngle);
            nextCosine = x3_xglCos(nextAngle);

            vertexCount = 0;
            cursor = (RingRecord *)(XGL_SCRATCHPAD + 0x10);
            for (ring = 0; ring <= ringCount; ring++) {
                s32 nextOffsetY;
                s32 offsetX;
                s32 offsetY;
                s32 nextOffsetX;
                s32 ringX;
                s32 nextRingX;
                s32 ringY;
                s32 nextRingY;
                float ringIndex;
                float radiusX;
                float radiusY;
                float sineX;
                float damping;
                float waveX;
                float sineY;
                float waveY;
                s32 maxTexelX;
                s32 maxTexelY;

                maxTexelX = (right << 4) - 16;
                maxTexelY = (bottom << 4) - 16;
                ringIndex = (float)ring;
                nextOffsetY = 0;
                nextOffsetX = 0;
                offsetY = 0;
                offsetX = 0;
                radiusX = ringIndex * ringStepX;
                radiusY = ringIndex * ringStepY;
                if (RING_FAR < radiusX) {
                    continue;
                }
                if (RING_FAR < radiusY) {
                    continue;
                }

                sineX = x3_xglSin((RING_TWO_PI / (float)periodX) * ((float)(-*phaseX) + radiusX * 16.0f + (float)periodX));
                damping = (RING_HALF_PI / (float)ringCount) * ringIndex;
                waveX = ((float)(amplitudeX << 4) * sineX) * x3_xglCos(damping);
                sineY = x3_xglSin((RING_TWO_PI / (float)periodY) * ((float)(-*phaseY) + radiusY * 16.0f + (float)periodY));
                waveY = ((float)(amplitudeY << 4) * sineY) * x3_xglCos(damping);

                switch (modeId) {
                case 1:
                default:
                    if (ring != 0) {
                        offsetX = (s32)(cosine * waveX);
                        offsetY = (s32)(sine * waveY);
                        nextOffsetX = (s32)(nextCosine * waveX);
                        nextOffsetY = (s32)(nextSine * waveY);
                    }
                    break;
                case 2:
                    nextOffsetY = (s32)waveY;
                    nextOffsetX = (s32)waveX;
                    offsetX = nextOffsetX;
                    offsetY = nextOffsetY;
                    break;
                }

                ringX = (s32)(radiusX * cosine);
                ringY = (s32)(radiusY * sine);
                nextRingX = (s32)(radiusX * nextCosine);
                nextRingY = (s32)(radiusY * nextSine);
                ringX += centerX;
                ringY += centerY;
                nextRingX += centerX;
                nextRingY += centerY;
                if (ringX < -ringStep || ringStep + 0x200 < ringX) {
                    if (nextRingX < -ringStep || ringStep + 0x200 < nextRingX) {
                        continue;
                    }
                }
                if (ringY < -ringStep || ringStep + 0x1C0 < ringY) {
                    if (nextRingY < -ringStep || ringStep + 0x1C0 < nextRingY) {
                        continue;
                    }
                }

                cursor->texelX = ringClamp((ringX << 4) + offsetX, (left << 4) + 16, maxTexelX);
                cursor->texelY = ringClamp((ringY << 4) + offsetY, (top << 4) + 16, maxTexelY);
                cursor->color0 = 0xFF;
                cursor->color1 = 0xFF;
                cursor->gsX = ringGsCoordinate(ringX, left, right, 0x6FF8);
                cursor->gsY = ringGsCoordinate(ringY, top, bottom, 0x71F7);
                cursor->depth = depth;
                cursor->zero = 0;
                cursor++;
                vertexCount++;
                cursor->texelX = ringClamp((nextRingX << 4) + nextOffsetX, (left << 4) + 16, maxTexelX);
                cursor->texelY = ringClamp((nextRingY << 4) + nextOffsetY, (top << 4) + 16, maxTexelY);
                cursor->color0 = 0xFF;
                cursor->color1 = 0xFF;
                cursor->gsX = ringGsCoordinate(nextRingX, left, right, 0x6FF8);
                cursor->gsY = ringGsCoordinate(nextRingY, top, bottom, 0x71F7);
                cursor->depth = depth;
                cursor->zero = 0;
                cursor++;
                vertexCount++;
            }

            if (vertexCount != 0) {
                ringSetCount((RingRecord *)XGL_SCRATCHPAD, vertexCount);
                sceVif1PkCnt(vifPacket, 0);
                sceVif1PkOpenDirectHLCode(vifPacket, 0);
                sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 2 + 1);
                sceVif1PkCloseDirectHLCode(vifPacket);
            }
        }
    }
}

/* vertex words start after the 16-byte tag quadword at the scratchpad base */
#define SCRATCHPAD_VERTICES (XGL_SCRATCHPAD + 0x10)

typedef struct ScrollWaveFilter {
    u8 unmodeled_00[4];
    s32 vertexZ;   /* +0x04 */
    s32 size;      /* +0x08: wave period and amplitude scale */
    s32 speedX;    /* +0x0C */
    s32 speedY;    /* +0x10 */
    s32 alpha;     /* +0x14 */
    s32 blendMode; /* +0x18 */
    s32 field;     /* +0x1C */
    u8 unmodeled_20[0x20];
    s32 scrollX; /* +0x40 */
    s32 scrollY; /* +0x44 */
    u8 unmodeled_48[8];
    u32 flags; /* +0x50 */
} ScrollWaveFilter;

typedef struct WaveVertex {
    s32 s;
    s32 t;
    s32 u;
    s32 v;
    s32 x;
    s32 y;
    s32 z;
    s32 w;
} WaveVertex;

/* Converts value to 12.4 fixed point and folds it into [low, high]: reflects below low, wraps above high. */
static inline s32 waveWrap(s32 coord, s32 lowBound, s32 highBound) {
    s32 scaled;

    if (coord < lowBound) {
        scaled = ((lowBound - coord) + lowBound) * 16;
    } else {
        scaled = coord * 16;
        if (highBound < coord) {
            scaled = (highBound - coord % highBound) * 16;
        }
    }
    return scaled;
}

/* As waveWrap, for the next cell (value + 8). */
static inline s32 waveWrapNext(s32 coord, s32 lowBound, s32 highBound) {
    if (coord + 8 < lowBound) {
        return ((lowBound - (coord + 8)) + lowBound) * 16;
    }
    if (coord + 8 <= highBound) {
        return (coord + 8) * 16;
    }
    return (highBound - (coord + 8) % highBound) * 16;
}

/* Screen filter 19, DISTORT in the game's filter name list.
 * Scrolling wave filter: advances the scroll unless flags bits 3 and 4 freeze it, then draws the
 * screen as strips whose texture coordinates follow two sine tables. */
void x3_filterDistortDraw(ScrollWaveFilter *filter, s32 packet) {
    s32 vertexZ;
    s32 waveSize;
    s32 period;
    s32 speedX;
    s32 speedY;
    s32 alpha;
    s32 blendMode;
    s32 field;
    s32 *scrollX;
    s32 *scrollY;
    XglCamera *camera;
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    s32 columnWave[65 * 8];
    s32 rowWave[57 * 8];
    WaveVertex *vertex;
    s32 vertexCount;
    s32 x;
    s32 y;
    s32 nextY;

    waveSize = filter->size;
    vertexZ = filter->vertexZ;
    period = waveSize * 32;
    scrollX = &filter->scrollX;
    scrollY = &filter->scrollY;
    speedX = filter->speedX;
    speedY = filter->speedY;
    alpha = filter->alpha;
    blendMode = filter->blendMode;
    field = filter->field;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    left = camera->screen.window.vector.x;
    top = camera->screen.window.vector.y;
    right = camera->screen.window.vector.z;
    bottom = camera->screen.window.vector.w;
    if ((filter->flags & 0x18) == 0) { /* bits 3 and 4: frozen */
        *scrollX += speedX;
        *scrollY += speedY;
        if (*scrollX >= period) {
            *scrollX -= period;
        }
        if (*scrollY >= period) {
            *scrollY -= period;
        }
    }
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (x3_xglRenderScaledModeIsOn()) {
        if (field) {
            x3_drawEnvSetHalfDisplayNext();
        } else {
            x3_drawEnvSetLarge();
        }
    } else {
        if (field) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    switch (blendMode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, alpha)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alpha)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_TEST_1, 0x50000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
    for (x = 0; x < 513; x += 8) {
        columnWave[x] = (s32)((f32)(waveSize / 2) * x3_xglSin((f32)(x + (*scrollX >> 5)) * 6.283184f / (f32)waveSize));
    }
    for (y = 0; y < 449; y += 8) {
        rowWave[y] = (s32)((f32)(waveSize / 2) * x3_xglSin((f32)(y + (*scrollY >> 5)) * 6.283184f / (f32)waveSize));
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    ((s32 *)XGL_SCRATCHPAD)[0] = 0x8000;
    ((s32 *)XGL_SCRATCHPAD)[1] = 0x20AE4000;
    ((s32 *)XGL_SCRATCHPAD)[2] = 0x53;
    ((s32 *)XGL_SCRATCHPAD)[3] = 0;
    for (y = 0; y < 448; y = nextY) {
        nextY = y + 8;
        vertex = (WaveVertex *)SCRATCHPAD_VERTICES;
        vertexCount = 0;
        for (x = 0; x < 513; x += 8) {
            vertex->s = waveWrap(x + columnWave[x], left, right);
            vertex->t = waveWrap(y + rowWave[y], top, bottom);
            vertex->u = 255;
            vertex->v = 255;
            vertex->x = x;
            vertex->x <<= 4;
            vertex->x += 0x6FF8;
            vertex->y = y * 16 + 0x71F7;
            vertex->z = vertexZ;
            vertex->w = 0;
            vertex++;
            vertexCount++;
            vertex->s = waveWrap(x + columnWave[x], left, right);
            vertex->t = waveWrapNext(y + rowWave[y + 8], top, bottom);
            vertex->u = 255;
            vertex->v = 255;
            vertex->x = x;
            vertex->x <<= 4;
            vertex->x += 0x6FF8;
            vertex->y = nextY * 16 + 0x71F7;
            vertex->z = vertexZ;
            vertex->w = 0;
            vertex++;
            vertexCount++;
        }
        SCRATCHPAD_WORD(0) |= vertexCount;
        sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, vertexCount * 2 + 1);
    }
    sceVif1PkCloseDirectHLCode(packet);
}

typedef struct GlobalScrollWaveFilter {
    u8 unmodeled_00[4];
    s32 depth;      /* +0x04: the z word of each vertex */
    s32 wavelength; /* +0x08: in pixels; the scroll wraps at wavelength * 32 */
    s32 amplitude;  /* +0x0C: in pixels */
    s32 speedX;     /* +0x10: scroll step, 1/32 pixel */
    s32 speedY;     /* +0x14 */
    s32 alpha;      /* +0x18: the high word of the alpha register */
    s32 blendMode;  /* +0x1C: 1 and 2 select their own blend codes */
    s32 field;      /* +0x20: nonzero draws the half-height variant */
    u8 unmodeled_24[0x50 - 0x24];
    u32 unk50_0 : 3;
    u32 stopped : 1; /* +0x50: bits 3 and 4 freeze the scroll */
    u32 paused : 1;
    u32 unk50_5 : 27;
} GlobalScrollWaveFilter;

#define WAVE_PACKET ((GsWords *)XGL_SCRATCHPAD)

/* Stores four words into a GS word block. */
static inline void packetWordsSet(GsWords *words, s32 w0, s32 w1, s32 w2, s32 w3) {
    words->w0 = w0;
    words->w1 = w1;
    words->w2 = w2;
    words->w3 = w3;
}

extern s32 x3_gXglWaveScrollX;
extern s32 x3_gXglWaveScrollY;

#define WAVE_COORDINATE(coordinate, near, far)                                                                         \
    (((coordinate) < (near)   ? (near) - (coordinate) + (near)                                                         \
      : (coordinate) <= (far) ? (coordinate)                                                                           \
                              : (far) - (coordinate) % (far)) *                                                        \
     16)

/* Screen filter 20, SWELL in the game's filter name list.
 * Wave filter like filterDistortDraw, but its scroll is kept in the globals gXglWaveScrollX (x) and gXglWaveScrollY (y)
 * and the wavelength is the scroll period. */
void x3_filterSwellDraw(GlobalScrollWaveFilter *filter, s32 packet) {
    s32 shiftByColumn[520];
    s32 shiftByRow[456];
    XglCamera *camera;
    s32 depth;
    s32 wavelength;
    s32 amplitude;
    s32 speedX;
    s32 speedY;
    s32 alpha;
    s32 blendMode;
    s32 field;
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    s32 scrollLimit;
    s32 x;
    s32 y;
    s32 vertexCount;
    GsWords *entry;

    depth = filter->depth;
    wavelength = filter->wavelength;
    scrollLimit = wavelength << 5;
    amplitude = filter->amplitude;
    speedX = filter->speedX;
    speedY = filter->speedY;
    alpha = filter->alpha;
    blendMode = filter->blendMode;
    field = filter->field;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    left = camera->screen.window.vector.x;
    top = camera->screen.window.vector.y;
    right = camera->screen.window.vector.z;
    bottom = camera->screen.window.vector.w;

    if (!(filter->stopped || filter->paused)) {
        x3_gXglWaveScrollX += speedX;
        x3_gXglWaveScrollY += speedY;
        if (x3_gXglWaveScrollX >= scrollLimit) {
            x3_gXglWaveScrollX -= scrollLimit;
        }
        if (x3_gXglWaveScrollY >= scrollLimit) {
            x3_gXglWaveScrollY -= scrollLimit;
        }
    }
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (x3_xglRenderScaledModeIsOn()) {
        if (field) {
            x3_drawEnvSetHalfDisplayNext();
        } else {
            x3_drawEnvSetLarge();
        }
    } else {
        if (field) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }

    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    switch (blendMode) {
    case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha)); break;
    case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, alpha)); break;
    default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alpha)); break;
    }
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_TEST_1, 0x50000);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);

    for (x = 0; x <= 512; x += 8) {
        shiftByColumn[x] = (f32)amplitude * x3_xglSin((f32)(x + (x3_gXglWaveScrollX >> 5)) * 6.283184f / (f32)wavelength);
    }
    for (y = 0; y <= 448; y += 8) {
        shiftByRow[y] = (f32)amplitude * x3_xglSin((f32)(y + (x3_gXglWaveScrollY >> 5)) * 6.283184f / (f32)wavelength);
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    packetWordsSet(WAVE_PACKET, GIF_TAG_EOP, 0x20AE4000, 0x53, 0);
    for (y = 0; y < 448; y += 8) {
        entry = WAVE_PACKET + 1;
        vertexCount = 0;
        for (x = 0; x <= 512; x += 8) {
            entry->w0 = WAVE_COORDINATE(x + shiftByRow[y], left, right);
            entry->w1 = WAVE_COORDINATE(y + shiftByColumn[x], top, bottom);
            entry->w2 = 0xFF;
            entry->w3 = 0xFF;
            entry[1].w0 = (x << 4) + 0x6FF8;
            entry[1].w1 = (y << 4) + 0x71F7;
            entry[1].w2 = depth;
            entry[1].w3 = 0;
            entry += 2;
            vertexCount++;
            entry->w0 = WAVE_COORDINATE(x + shiftByRow[y + 8], left, right);
            entry->w1 = WAVE_COORDINATE(y + shiftByColumn[x] + 8, top, bottom);
            entry->w2 = 0xFF;
            entry->w3 = 0xFF;
            entry[1].w0 = (x << 4) + 0x6FF8;
            entry[1].w1 = ((y + 8) << 4) + 0x71F7;
            entry[1].w2 = depth;
            entry[1].w3 = 0;
            entry += 2;
            vertexCount++;
        }
        WAVE_PACKET->w0 |= vertexCount;
        sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, vertexCount * 2 + 1);
    }
    sceVif1PkCloseDirectHLCode(packet);
}

typedef struct FrameDrawParams {
    u8 unk00[4];
    s32 focusDepth;
    s32 count;
    s32 alpha;
    s32 enabled;
} FrameDrawParams;

/* Fills a draw record for a copy: blend fields, source (0,0)-(srcW,srcH) and destination (0,0)-(dstW,dstH). */
static inline void drawRecordFill(DrawEnvRecord *record, s32 blendFix, s32 blendMode, s32 srcW, s32 srcH, s32 dstW,
                                  s32 dstH) {
    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = 0;
    record->sourceRect[1] = 0;
    record->sourceRect[2] = srcW;
    record->sourceRect[3] = srcH;
    record->destinationRect[0] = 0;
    record->destinationRect[1] = 0;
    record->destinationRect[2] = dstW;
    record->destinationRect[3] = dstH;
}

/* Screen filter 21, DOF in the game's filter name list.
 * Frame pass: `count` (at most 10) rounds of a half-size fill and a blended copy back to full size;
 * `enabled` selects the variant that first prepares the work page. */
void x3_filterDofDraw(FrameDrawParams *frameParams) {
    DrawEnvRecord *enabledShrinkRecord;
    DrawEnvRecord *enabledExpandRecord;
    DrawEnvRecord *shrinkRecord;
    DrawEnvRecord *expandRecord;
    DrawEnvRecord *fullSizeRecord;
    s32 enabled;
    s32 focusDepth;
    s32 count;
    s32 alpha;
    s32 i;

    focusDepth = frameParams->focusDepth;
    count = frameParams->count;
    alpha = frameParams->alpha;
    enabled = frameParams->enabled;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (count < 0) {
        return;
    }
    count = (count > 10) ? 10 : count;
    x3_xglPacketSendFixedHeader();
    x3_drawEnvSetLarge();
    if (enabled != 0) {
        x3_drawRectOnPageNoFba(x3_gRenderStateBlock.workBase, 0, 0, 0x200, 0x1C0);
        x3_drawRectOnPageDepth(x3_gRenderStateBlock.workBase, focusDepth, 0, 0, 0x200, 0x1C0);
        for (i = 0; i < count; i++) {
            enabledShrinkRecord = x3_drawEnvGetRecord();
            drawRecordFill(enabledShrinkRecord, 0x80, 3, 0x200, 0x1C0, 0x100, 0xE0);
            x3_drawEnvSendWorkFrameArea();
            gDrawArea.test = 0x34000;
            enabledExpandRecord = x3_drawEnvGetRecord();
            drawRecordFill(enabledExpandRecord, alpha, 0, 0x100, 0xE0, 0x200, 0x1C0);
            x3_drawEnvSendFrameWorkInsetArea();
            gDrawArea.test = 0x30000;
        }
    } else if (count > 0) {
        for (i = count; i != 0; i--) {
            shrinkRecord = x3_drawEnvGetRecord();
            drawRecordFill(shrinkRecord, 0x81, 3, 0x200, 0x1C0, 0x100, 0xE0);
            x3_drawEnvSendWorkFrameArea();
            gDrawArea.test = 0x50000;
            gDrawArea.flags.pageOffset = focusDepth;
            expandRecord = x3_drawEnvGetRecord();
            drawRecordFill(expandRecord, alpha, 0, 0x100, 0xE0, 0x200, 0x1C0);
            x3_drawEnvSendFrameWorkInsetArea();
            gDrawArea.test = 0x30000;
        }
    }
    x3_drawEnvSetCameraScissor();
    fullSizeRecord = x3_drawEnvGetRecord();
    drawRecordFill(fullSizeRecord, 0x80, 3, 0x200, 0x1C0, 0x200, 0x1C0);
    /* kept: the do/while(0) around the last call decides the emitted order */
    do {
        x3_drawEnvSendWorkDisplayArea();
    } while (0);
}

typedef struct NoiseFilter {
    u8 unmodeled_00[4];
    s32 drawFlags;   /* +0x04: copied to the draw area's +0x68 word */
    s32 count;       /* +0x08: points drawn, low 14 bits */
    s32 red;         /* +0x0C: the colour 1, 2, 3 asks for a random colour per point */
    s32 green;       /* +0x10 */
    s32 blue;        /* +0x14 */
    s32 blendAmount; /* +0x18: fixed alpha */
    s32 blendMode;   /* +0x1C */
    s32 shape;       /* +0x20: 0 whole screen, 1 rectangle, 2 ellipse */
    s32 centerX;     /* +0x24 */
    s32 centerY;     /* +0x28 */
    s32 radiusX;     /* +0x2C */
    s32 radiusY;     /* +0x30 */
} NoiseFilter;

#define NOISE_TILE_SIZE 128
#define NOISE_BATCH 500 /* points of one packet, two quadwords each */
#define NOISE_CELL 64   /* side of one screen tile, in pixels */
#define NOISE_ELLIPSE_POINTS 37
#define NOISE_CELL_LOW(cell) ((cell) * NOISE_CELL)
#define NOISE_CELL_HIGH(cell) (((cell) + 1) * NOISE_CELL)
#define NOISE_POINT(x, y) ((s64)(((x) << 4) + 0x6FF8) | ((s64)(((y) << 4) + 0x71F7) << 16))
#define NOISE_SCISSOR(x0, x1, y0, y1) ((s64)(x0) | ((s64)(x1) << 16) | ((s64)(y0) << 32) | ((s64)(y1) << 48))
#define NOISE_TILE(firstUv, secondUv)                                                                                  \
    x3_xglPacketAppendQuad(GS_UV, firstUv);                                                                               \
    x3_xglPacketAppendQuad(GS_XYZF2, NOISE_POINT(NOISE_CELL_LOW(column), NOISE_CELL_LOW(row)));                           \
    x3_xglPacketAppendQuad(GS_UV, secondUv);                                                                              \
    x3_xglPacketAppendQuad(GS_XYZF2, NOISE_POINT(NOISE_CELL_HIGH(column), NOISE_CELL_HIGH(row)))

/* Random value in [0, limit) from xglSRand. */
static inline s32 noiseRandomBelow(s32 limit) {
    u32 value;

    value = x3_xglSRand();
    value %= limit;
    return (u16)value;
}

/* Writes the four words of a noise packet entry. */
static inline void noiseSetEntry(PacketEntry *entry, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    entry->word0 = firstWord;
    entry->word1 = secondWord;
    entry->word2 = thirdWord;
    entry->word3 = fourthWord;
}

/* Starts a noise packet in the scratchpad with an end-of-packet GIF tag. */
static inline void noisePacketBegin(void) {
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
}

/* Closes the noise packet and sends it. */
static inline void noisePacketEnd(void) {
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Sets the draw record of a noise copy: blend fields, source and destination rectangles. */
static inline void noiseQueueCopy(s32 blendAmount, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                                  s32 sourceBottom, s32 left, s32 top, s32 right, s32 bottom) {
    DrawEnvRecord *drawRecord = x3_drawEnvGetRecord();

    drawRecord->blendFix = blendAmount;
    drawRecord->blendMode = blendMode;
    drawRecord->sourceRect[0] = sourceLeft;
    drawRecord->sourceRect[1] = sourceTop;
    drawRecord->sourceRect[2] = sourceRight;
    drawRecord->sourceRect[3] = sourceBottom;
    drawRecord->destinationRect[0] = left;
    drawRecord->destinationRect[1] = top;
    drawRecord->destinationRect[2] = right;
    drawRecord->destinationRect[3] = bottom;
}

/* Screen filter 22, NOISE in the game's filter name list.
 * Noise filter: queues random points (or random colours when red, green and blue are 1, 2, 3) and
 * copies the frame back through one of three shapes: 0 whole screen, 1 rectangle, 2 ellipse. */
void x3_filterNoiseDraw(NoiseFilter *filter, s32 packet) {
    s32 drawFlags;
    s32 pointCount;
    s32 red;
    s32 green;
    s32 blue;
    s32 blendAmount;
    s32 blendMode;
    s32 shape;
    s32 centerX;
    s32 centerY;
    s32 radiusX;
    s32 radiusY;
    u32 pointsLeft;
    s32 queuedPoints = 0;
    PacketEntry *entry;
    s32 row;
    s32 column;
    s32 ellipseSegment;
    s32 x;
    s32 y;
    XglCamera *camera;
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;

    drawFlags = filter->drawFlags;
    pointCount = filter->count & 0x3FFF;
    red = filter->red;
    green = filter->green;
    blue = filter->blue;
    blendAmount = filter->blendAmount;
    blendMode = filter->blendMode;
    shape = filter->shape;
    centerX = filter->centerX;
    centerY = filter->centerY;
    radiusX = filter->radiusX;
    radiusY = filter->radiusY;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (pointCount <= 0) {
        return;
    }
    if (shape != 0) {
        if (radiusX <= 0) {
            return;
        }
        if (radiusY <= 0) {
            return;
        }
    }

    noisePacketBegin();
    x3_xglPacketAppendQuad(GS_SCISSOR_1, NOISE_SCISSOR(0, 511, 0, 447));
    noisePacketEnd();
    x3_drawRectOnPageColour(x3_gRenderStateBlock.spareBase, 0, 0, 0, 0x100, 0x100);
    x3_drawRectOnPageNoFba(x3_gRenderStateBlock.spareBase, 0, 0, 0x100, 0x100);
    noisePacketBegin();
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, (s64)x3_gRenderStateBlock.depthBase | ((s64)GS_PSMZ24 << 24) | ((s64)1 << 32));
    x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.spareBase | ((s64)4 << 16));
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    noisePacketEnd();

    entry = (PacketEntry *)XGL_SCRATCHPAD + 1;
    noiseSetEntry((PacketEntry *)XGL_SCRATCHPAD, 0x8000, 0x20004000, 0x51, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    pointsLeft = pointCount;
    do {
        x = noiseRandomBelow(NOISE_TILE_SIZE + 1);
        y = noiseRandomBelow(NOISE_TILE_SIZE + 1);
        if (red == 1 && green == 2 && blue == 3) {
            entry->word0 = x3_xglSRand() & 0xFF;
            entry->word1 = x3_xglSRand() & 0xFF;
            entry->word2 = x3_xglSRand() & 0xFF;
        } else {
            entry->word0 = red;
            entry->word1 = green;
            entry->word2 = blue;
        }
        entry[0].word3 = 0x80;
        entry[1].word0 = (x << 4) + 0x6FF8;
        entry[1].word1 = (y << 4) + 0x71F7;
        entry[1].word2 = 0;
        entry[1].word3 = 0;
        queuedPoints++;
        entry += 2;
        if ((u32)queuedPoints >= NOISE_BATCH) {
            ((PacketEntry *)XGL_SCRATCHPAD)->word0 |= NOISE_BATCH;
            sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, NOISE_BATCH * 2 + 1);
            queuedPoints = 0;
            entry = (PacketEntry *)XGL_SCRATCHPAD + 1;
        }
    } while (--pointsLeft);
    if (queuedPoints) {
        ((PacketEntry *)XGL_SCRATCHPAD)->word0 = (((PacketEntry *)XGL_SCRATCHPAD)->word0 & 0x8000) | queuedPoints;
        sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, queuedPoints * 2 + 1);
    }
    sceVif1PkCloseDirectHLCode(packet);

    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowLeft = camera->screen.window.vector.x;
    windowTop = camera->screen.window.vector.y;
    windowRight = camera->screen.window.vector.z;
    windowBottom = camera->screen.window.vector.w;
    noisePacketBegin();
    x3_xglPacketAppendQuad(GS_SCISSOR_1, NOISE_SCISSOR(windowLeft, windowRight - 1, windowTop, windowBottom - 1));
    x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.workBase | ((s64)8 << 16));
    x3_xglPacketAppendQuad(GS_ALPHA_1, 0xA8 | ((s64)0x80 << 32));
    x3_xglPacketAppendQuad(GS_TEX0_1, (s64)(x3_gRenderStateBlock.spareBase * 32) | ((s64)4 << 14) | ((s64)8 << 26) |
                                       ((s64)8 << 30) | ((s64)1 << 34));
    x3_xglPacketAppendQuad(GS_TEX1_1, 0x60);
    x3_xglPacketAppendQuad(GS_RGBAQ, 0x3F80000080808080LL);
    x3_xglPacketAppendQuad(GS_PRIM, GS_PRIM_TEXTURED_SPRITE);
    for (row = 0; row < 7; row++) {
        for (column = 0; column < 8; column++) {
            switch ((s32)x3_xglSRand() & 3) {
            case 0: NOISE_TILE(0, 0x04000400); break;
            case 1: NOISE_TILE(0x00000400, 0x04000800); break;
            case 2: NOISE_TILE(0x04000000, 0x08000400); break;
            case 3: NOISE_TILE(0x04000400, 0x08000800); break;
            }
        }
    }
    noisePacketEnd();

    switch (shape) {
    case 0:
        gDrawArea.test = 0x5000D;
        gDrawArea.flags.pageOffset = drawFlags;
        noiseQueueCopy(blendAmount, blendMode, 0, 0, 512, 448, 0, 0, 512, 448);
        x3_drawEnvSendWorkDisplayArea();
        gDrawArea.test = GS_TEST_ZTE_ALWAYS;
        break;
    case 1: {
        s32 left = centerX - radiusX;
        s32 top = centerY - radiusY;
        s32 right = centerX + radiusX;
        s32 bottom = centerY + radiusY;

        if (left < 0) {
            left = 0;
        }
        if (right > 512) {
            right = 512;
        }
        if (top < 0) {
            top = 0;
        }
        if (bottom > 448) {
            bottom = 448;
        }
        x3_drawRectOnPageFba(x3_gRenderStateBlock.drawBase, 0, 0, 512, 448);
        x3_drawRectOnPageNoFba(x3_gRenderStateBlock.drawBase, left, top, right, bottom);
        gDrawArea.test = 0x5400D;
        gDrawArea.flags.pageOffset = drawFlags;
        noiseQueueCopy(blendAmount, blendMode, 0, 0, 512, 448, 0, 0, 512, 448);
        x3_drawEnvSendWorkDisplayArea();
        gDrawArea.test = GS_TEST_ZTE_ALWAYS;
        break;
    }
    case 2: {
        f32 angle;
        f32 sine;
        f32 cosine;

        x3_drawRectOnPageFba(x3_gRenderStateBlock.drawBase, 0, 0, 512, 448);
        noisePacketBegin();
        x3_xglPacketAppendQuad(GS_FBA_1, 0);
        x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
        x3_xglPacketAppendQuad(GS_FRAME_1, (s64)x3_gRenderStateBlock.drawBase | ((s64)8 << 16) | ((s64)0xFFFFFF << 32));
        switch (blendMode) {
        case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x68); break;
        case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x62); break;
        default: x3_xglPacketAppendQuad(GS_ALPHA_1, ((s64)blendAmount << 32) | 0x64); break;
        }
        x3_xglPacketAppendQuad(GS_RGBAQ, (s64)XGL_FLOAT_ONE_BITS << 32);
        x3_xglPacketAppendQuad(GS_PRIM, 0x45);
        x3_xglPacketAppendQuad(GS_XYZF2, NOISE_POINT(centerX, centerY));
        for (ellipseSegment = 0; ellipseSegment < NOISE_ELLIPSE_POINTS; ellipseSegment++) {
            angle = (f32)ellipseSegment * 0.17453289f; /* 10 degrees per segment */
            sine = x3_xglSin(angle);
            cosine = x3_xglCos(angle);
            x = (s32)((f32)radiusX * cosine);
            y = (s32)((f32)radiusY * sine);
            x += centerX;
            y += centerY;
            x3_xglPacketAppendQuad(GS_XYZF2, NOISE_POINT(x, y));
        }
        noisePacketEnd();
        gDrawArea.test = 0x5400D;
        gDrawArea.flags.pageOffset = drawFlags;
        noiseQueueCopy(blendAmount, blendMode, 0, 0, 512, 448, 0, 0, 512, 448);
        x3_drawEnvSendWorkDisplayArea();
        gDrawArea.test = GS_TEST_ZTE_ALWAYS;
        break;
    }
    }
}

typedef struct LineJitterFilter {
    s32 unk00;
    s32 depth;      /* +0x04: z of every vertex */
    s32 vertical;   /* +0x08: 1 = columns shifted vertically, otherwise rows shifted horizontally */
    s32 range;      /* +0x0C: range of the random shift, in pixels */
    s32 chance;     /* +0x10: percentage of shifted lines */
    s32 fixedAlpha; /* +0x14: fixed alpha of the blend */
    s32 blendMode;  /* +0x18 */
    s32 halfHeight; /* +0x1C: draws to the half-height page */
} LineJitterFilter;

typedef struct LineJitterVertex {
    s32 texelX;
    s32 texelY;
    s32 unk08;
    s32 unk0C;
    s32 gsX;
    s32 gsY;
    s32 depth;
    s32 unk1C;
} LineJitterVertex;

#define LINE_JITTER_WIDTH 0x200
#define LINE_JITTER_HEIGHT 0x1C0
#define LINE_JITTER_COLUMNS (LINE_JITTER_WIDTH / 2)
#define LINE_JITTER_ROWS (LINE_JITTER_HEIGHT / 2)
#define LINE_JITTER_GS_X(x) (((x) << 4) + 0x6FF8)
#define LINE_JITTER_GS_Y(y) (((y) << 4) + 0x71F7)
#define LINE_JITTER_ADD_VERTEX(texX, texY, screenX, screenY)                                                           \
    vertex->texelX = (texX) << 4;                                                                                      \
    vertex->texelY = (texY) << 4;                                                                                      \
    vertex->unk08 = 0;                                                                                                 \
    vertex->unk0C = 0;                                                                                                 \
    vertex->gsX = LINE_JITTER_GS_X(screenX);                                                                           \
    vertex->gsY = LINE_JITTER_GS_Y(screenY);                                                                           \
    vertex->depth = depth;                                                                                             \
    vertex->unk1C = 0;                                                                                                 \
    vertex++;                                                                                                          \
    vertexCount++
/* kept: the do/while(0) wrapper decides the emitted order */
#define LINE_JITTER_CLOSE(packet)                                                                                      \
    do {                                                                                                               \
        sceVif1PkCloseDirectHLCode(packet);                                                                            \
    } while (0)

/* Writes the four words of a line jitter tag. */
static inline void lineJitterSetTag(PacketEntry *tag, s32 firstWord, s32 secondWord, s32 thirdWord, s32 fourthWord) {
    tag->word0 = firstWord;
    tag->word1 = secondWord;
    tag->word2 = thirdWord;
    tag->word3 = fourthWord;
}

/* Sets the count of a line jitter tag, keeping flag bit 0x8000. */
static inline void lineJitterSetCount(PacketEntry *tag, s32 count) {
    tag->word0 &= 0x8000;
    tag->word0 |= count;
}

/* Screen filter 23, NOISE2 in the game's filter name list. */
void x3_filterNoise2Draw(LineJitterFilter *filter, s32 vifPacket) {
    s32 depth = filter->depth;
    s32 vertical = filter->vertical;
    s32 shiftRange = filter->range;
    s32 chance = filter->chance;
    s32 fixedAlpha = filter->fixedAlpha;
    s32 blendMode = filter->blendMode;
    s32 halfHeight = filter->halfHeight;
    s32 line;

    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (chance <= 0) {
        return;
    }
    if (shiftRange <= 0) {
        return;
    }
    if (x3_xglRenderScaledModeIsOn()) {
        if (halfHeight) {
            x3_drawEnvSetHalfDisplayNext();
        } else {
            x3_drawEnvSetLarge();
        }
    } else {
        if (halfHeight) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }

    {
        LineJitterVertex *vertex;
        s32 vertexCount;

        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
        x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, 0x31, 1));
        x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        switch (blendMode) {
        case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, fixedAlpha)); break;
        case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, fixedAlpha)); break;
        default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, fixedAlpha)); break;
        }
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
        x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        vertex = (LineJitterVertex *)XGL_SCRATCHPAD;
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketFinishTag();
        x3_xglPacketSendDirect(0, 0);

        vertexCount = 0;
        sceVif1PkCnt(vifPacket, 0);
        sceVif1PkOpenDirectHLCode(vifPacket, 0);
        lineJitterSetTag((PacketEntry *)vertex, 0x8000, 0x20AE4000, 0x53, 0);

        if (vertical == 1) {
            for (line = 0; line < LINE_JITTER_COLUMNS; line++) {
                s32 shift = 0;
                s32 split;
                s32 rest;
                s32 left;
                s32 right;
                s32 height;

                if ((s32)(x3_xglSRand() % 100U) + 1 <= chance) {
                    shift = (s32)x3_xglSRand() % (shiftRange * 2) - shiftRange;
                }
                left = line * 2;
                right = left + 2;
                height = LINE_JITTER_HEIGHT;
                split = 0;
                rest = 0;

                /* The piece that stays on the screen. */
                vertex = (LineJitterVertex *)SCRATCHPAD_VERTICES;
                if (shift > 0) {
                    rest = height - shift;
                    split = shift;
                    LINE_JITTER_ADD_VERTEX(left, split, left, 0);
                    LINE_JITTER_ADD_VERTEX(right, 0, right, 0);
                    LINE_JITTER_ADD_VERTEX(left, LINE_JITTER_HEIGHT, left, rest);
                    LINE_JITTER_ADD_VERTEX(right, LINE_JITTER_HEIGHT, right, LINE_JITTER_HEIGHT);
                } else if (shift < 0) {
                    rest = -shift;
                    split = height + shift;
                    LINE_JITTER_ADD_VERTEX(left, 0, left, rest);
                    LINE_JITTER_ADD_VERTEX(right, 0, right, 0);
                    LINE_JITTER_ADD_VERTEX(left, split, left, LINE_JITTER_HEIGHT);
                    LINE_JITTER_ADD_VERTEX(right, LINE_JITTER_HEIGHT, right, LINE_JITTER_HEIGHT);
                }
                lineJitterSetCount((PacketEntry *)XGL_SCRATCHPAD, vertexCount);
                sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 2 + 1);
                vertexCount = 0;

                /* The piece that comes back at the other end. */
                vertex = (LineJitterVertex *)SCRATCHPAD_VERTICES;
                if (shift > 0) {
                    LINE_JITTER_ADD_VERTEX(left, 0, left, rest);
                    LINE_JITTER_ADD_VERTEX(right, 0, right, LINE_JITTER_HEIGHT);
                    LINE_JITTER_ADD_VERTEX(left, split, left, LINE_JITTER_HEIGHT);
                } else if (shift < 0) {
                    LINE_JITTER_ADD_VERTEX(left, split, left, 0);
                    LINE_JITTER_ADD_VERTEX(right, LINE_JITTER_HEIGHT, right, 0);
                    LINE_JITTER_ADD_VERTEX(left, LINE_JITTER_HEIGHT, left, rest);
                }
                lineJitterSetCount((PacketEntry *)XGL_SCRATCHPAD, vertexCount);
                sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 2 + 1);
                vertexCount = 0;
            }
        } else {
            for (line = 0; line < LINE_JITTER_ROWS; line++) {
                s32 shift = 0;
                s32 split;
                s32 rest;
                s32 top;
                s32 bottom;
                s32 width;

                if ((s32)(x3_xglSRand() % 100U) < chance) {
                    shift = (s32)x3_xglSRand() % shiftRange - (shiftRange >> 1);
                }
                top = line * 2;
                bottom = top + 2;
                width = LINE_JITTER_WIDTH;
                split = 0;
                rest = 0;

                /* The piece that stays on the screen. */
                vertex = (LineJitterVertex *)SCRATCHPAD_VERTICES;
                if (shift > 0) {
                    rest = width - shift;
                    split = shift;
                    LINE_JITTER_ADD_VERTEX(split, top, 0, top);
                    LINE_JITTER_ADD_VERTEX(0, bottom, 0, bottom);
                    LINE_JITTER_ADD_VERTEX(LINE_JITTER_WIDTH, top, rest, top);
                    LINE_JITTER_ADD_VERTEX(LINE_JITTER_WIDTH, bottom, LINE_JITTER_WIDTH, bottom);
                } else if (shift < 0) {
                    rest = -shift;
                    split = width + shift;
                    LINE_JITTER_ADD_VERTEX(0, top, rest, top);
                    LINE_JITTER_ADD_VERTEX(0, bottom, 0, bottom);
                    LINE_JITTER_ADD_VERTEX(split, top, LINE_JITTER_WIDTH, top);
                    LINE_JITTER_ADD_VERTEX(LINE_JITTER_WIDTH, bottom, LINE_JITTER_WIDTH, bottom);
                }
                lineJitterSetCount((PacketEntry *)XGL_SCRATCHPAD, vertexCount);
                sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 2 + 1);
                vertexCount = 0;

                /* The piece that comes back at the other end. */
                vertex = (LineJitterVertex *)SCRATCHPAD_VERTICES;
                if (shift > 0) {
                    LINE_JITTER_ADD_VERTEX(0, top, rest, top);
                    LINE_JITTER_ADD_VERTEX(0, bottom, LINE_JITTER_WIDTH, bottom);
                    LINE_JITTER_ADD_VERTEX(split, top, LINE_JITTER_WIDTH, top);
                } else if (shift < 0) {
                    LINE_JITTER_ADD_VERTEX(split, top, 0, top);
                    LINE_JITTER_ADD_VERTEX(LINE_JITTER_WIDTH, bottom, 0, bottom);
                    LINE_JITTER_ADD_VERTEX(LINE_JITTER_WIDTH, top, rest, top);
                }
                lineJitterSetCount((PacketEntry *)XGL_SCRATCHPAD, vertexCount);
                sceVif1PkAddDirectDataN(vifPacket, XGL_SCRATCHPAD, vertexCount * 2 + 1);
                vertexCount = 0;
            }
        }
        LINE_JITTER_CLOSE(vifPacket);
    }
}

/* Blit parameters written through drawEnvGetRecord(); unk00 holds the leading words. */
typedef struct BlitRecord {
    s32 unk00[5];
    s32 blitA;
    s32 blitB;
    s32 sourceX;
    s32 sourceY;
    s32 sourceWidth;
    s32 sourceHeight;
    s32 destX;
    s32 destY;
    s32 destWidth;
    s32 destHeight;
} BlitRecord;

/* Parameters of SPECULER (filter 24), read by filterSpeculerDraw. */
typedef struct SpecularParams {
    s32 unk00;
    s32 pageRow;
    s32 blitCount;
    s32 copyPages;
    s32 red;
    s32 green;
    s32 blue;
    s32 argA;
    s32 argB;
    s32 halfField;
    s32 unk28[10];
    u32 unk50Bit0 : 1;
    u32 unk50Bit1 : 1;
    u32 composite : 1;
    u32 unk50High : 29;
} SpecularParams;

/* Fills the blit record of the draw record: the two blit words, source and destination rectangles. */
static inline void SetBlitRecord(s32 blitA, s32 blitB, s32 sourceX, s32 sourceY, s32 sourceWidth, s32 sourceHeight,
                                 s32 destX, s32 destY, s32 destWidth, s32 destHeight) {
    BlitRecord *record = (BlitRecord *)x3_drawEnvGetRecord();
    record->blitA = blitA;
    record->blitB = blitB;
    record->sourceX = sourceX;
    record->sourceY = sourceY;
    record->sourceWidth = sourceWidth;
    record->sourceHeight = sourceHeight;
    record->destX = destX;
    record->destY = destY;
    record->destWidth = destWidth;
    record->destHeight = destHeight;
}

/* Screen filter 24, SPECULER in the game's filter name list.
 * Colour pass of repeated blits: fills and copies the pages to keep and spread the bright parts of the picture, and
   sends the composite packet when specular->composite is set. */
void x3_filterSpeculerDraw(SpecularParams *specular) {
    s32 pageRow = specular->pageRow;
    s32 blitCount = specular->blitCount;
    s32 copyPages = specular->copyPages;
    s32 argA = specular->argA;
    s32 argB = specular->argB;
    s32 halfField = specular->halfField;
    s32 invertedColour = ((255 - specular->red) << 16) | ((255 - specular->green) << 8) | (255 - specular->blue);
    s32 i;
    s32 page;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (blitCount < 0) {
        return;
    }
    if (blitCount >= 11) {
        blitCount = 10;
    }
    x3_xglPacketSendFixedHeader();
    if (x3_xglRenderScaledModeIsOn()) {
        if (halfField) {
            x3_drawEnvSetHalfDisplayNext();
        } else {
            x3_drawEnvSetLarge();
        }
    } else {
        if (halfField) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }
    }
    x3_drawRectOnPageColour(x3_gRenderStateBlock.spareBase, invertedColour, 0, 0, 0x100, 0xE0);
    SetBlitRecord(0x80, 2, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
    x3_drawEnvSendFrameWorkInsetArea();
    SetBlitRecord(0x80, 3, 0, 0, 0x200, 0x1C0, 0, 0, 0x100, 0xE0);
    x3_drawEnvSendWorkFrameArea();
    if (specular->composite) {
        x3_drawEnvSetLarge();
    }
    if (copyPages) {
        if (specular->composite) {
            page = x3_gRenderStateBlock.workBase;
        } else {
            page = x3_gRenderStateBlock.drawBase;
        }
        x3_drawRectOnPageNoFba(page, 0, 0, 0x200, 0x1C0);
        if (specular->composite) {
            page = x3_gRenderStateBlock.workBase;
        } else {
            page = x3_gRenderStateBlock.drawBase;
        }
        x3_drawRectOnPageDepth(page, pageRow, 0, 0, 0x200, 0x1C0);
        x3_drawEnvSetCameraScissor();
        gDrawArea.test = 0x34000;
        for (i = 0; i < blitCount; i++) {
            SetBlitRecord(argA, argB, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
            if (specular->composite) {
                x3_drawEnvSendFrameWorkInsetArea();
            } else {
                x3_drawEnvSendFrameDisplayInsetArea();
            }
        }
        gDrawArea.test = 0x30000;
    } else {
        x3_drawEnvSetCameraScissor();
        gDrawArea.test = 0x50000;
        gDrawArea.flags.pageOffset = pageRow;
        for (i = 0; i < blitCount; i++) {
            SetBlitRecord(argA, argB, 0, 0, 0x100, 0xE0, 0, 0, 0x200, 0x1C0);
            if (specular->composite) {
                x3_drawEnvSendFrameWorkInsetArea();
            } else {
                x3_drawEnvSendFrameDisplayInsetArea();
            }
        }
        gDrawArea.test = 0x30000;
    }
    if (specular->composite) {
        xglPacketBeginGif();
        x3_xglPacketAppendQuad(0x3F, 0);
        x3_xglPacketAppendQuad(0x47, 0x30000);
        x3_xglPacketAppendQuad(6, (x3_gRenderStateBlock.workBase * 32) | 0x24020000 | ((s64)0xC800 << 19));
        x3_xglPacketAppendQuad(0x42, 0x54);
        x3_xglPacketAppendQuad(0x4C, x3_gRenderStateBlock.drawBase | 0xFF00000000080000ULL);
        x3_xglPacketAppendQuad(0, 0x156);
        x3_xglPacketAppendQuad(3, 0);
        x3_xglPacketAppendQuad(4, 0x71F76FF8);
        x3_xglPacketAppendQuad(3, 0x1C002000);
        x3_xglPacketAppendQuad(4, 0x8DF78FF8ULL);
        xglPacketFinishAndSend();
    }
}

static signed char gXglEffectSlotMask;

/* Claims the lowest free bit of the effect-slot mask gXglEffectSlotMask. Returns the 1-based slot id, or 0 when all
 * eight are used. */
s32 x3_xglEffectSlotAlloc(void) {
    s32 bit;

    for (bit = 0; bit < 8; bit++) {
        if ((gXglEffectSlotMask & (1 << bit)) == 0) {
            gXglEffectSlotMask |= 1 << bit;
            return bit + 1;
        }
    }
    return 0;
}

#define EFFECT_SLOT_BYTES 0x1800

typedef struct EffectSlotOwner {
    u8 unk00[0x40];
    s32 slotId; /* +0x40: 1..8 while the owner holds a slot, 0 when empty */
} EffectSlotOwner;

static u8 gXglEffectSlots[16400];

/* Releases the effect slot held by owner: clears its particle block and its bit in gXglEffectSlotMask. */
void x3_xglEffectSlotRelease(EffectSlotOwner *owner) {
    s32 *slotIdPtr;
    s32 slotId;
    s32 bit;
    u8 flags;
    u8 *slot;

    slotIdPtr = &owner->slotId;
    slotId = *slotIdPtr;
    if (slotId != 0) {
        slot = gXglEffectSlots + slotId * EFFECT_SLOT_BYTES - EFFECT_SLOT_BYTES;
        if (slot != 0) {
            memset(slot, 0, EFFECT_SLOT_BYTES);
            bit = *slotIdPtr - 1;
            flags = gXglEffectSlotMask;
            *slotIdPtr = 0;
            gXglEffectSlotMask = flags & ~(1 << bit);
        }
    }
}

#define EFFECT_DEGREE 0.017453292f
#define EFFECT_PI_OVER_4 0.785398f
#define EFFECT_EMITTER_STATE_MASK 0x18

enum EffectParticleMode {
    PARTICLE_MODE_SPAWN = 0,
    PARTICLE_MODE_FALL = 1,
    PARTICLE_MODE_HOLD = 2,
    PARTICLE_MODE_TURN = 3
};

typedef struct EffectParticle {
    s32 x;    /* +0x00 */
    s32 y;    /* +0x04 */
    s32 z;    /* +0x08 */
    s32 time; /* +0x0C: y << 4 at spawn, then += step */
    unsigned char unk10[0x20 - 0x10];
    signed char angleX; /* +0x20: degrees */
    signed char angleY; /* +0x21: degrees */
    signed char life;   /* +0x22 */
    signed char mode;   /* +0x23: enum EffectParticleMode */
    s16 step;           /* +0x24 */
    unsigned char unk26[0x30 - 0x26];
} EffectParticle;

typedef struct EffectSlot {
    EffectParticle particles[128];
} EffectSlot;

typedef struct EmitterMotion {
    unsigned char unk00[0x58];
    s32 motion[6]; /* +0x58..+0x6C: arguments of sefFillRequestKeyBlock */
} EmitterMotion;

typedef struct ParticleEmitter {
    unsigned char unk00;
    unsigned char staggered; /* +0x01: nonzero = lives are not reseeded */
    unsigned char unk02[2];
    s32 originX;             /* +0x04 */
    s32 originY;             /* +0x08 */
    s32 originZ;             /* +0x0C */
    s32 spreadBase;          /* +0x10 */
    s32 spreadRange;         /* +0x14 */
    u32 extentX;             /* +0x18 */
    u32 count;               /* +0x1C */
    u32 amplitude;           /* +0x20 */
    u32 extentY;             /* +0x24 */
    u32 lifeMax;             /* +0x28 */
    unsigned char colour[4]; /* +0x2C: r, g, b, a */
    u32 pattern;             /* +0x30: high half style, low half segments */
    EmitterMotion *motion;   /* +0x34 */
    unsigned char unk38[4];
    s32 shape; /* +0x3C */
    s32 slot;  /* +0x40: 1..8 from xglEffectSlotAlloc */
    unsigned char unk44[0x50 - 0x44];
    u32 flags; /* +0x50: bits 3 and 4 select the stored state */
} ParticleEmitter;

f32 x3_sefNoiseNext(void);
void x3_sefFillRequestKeyBlock(s32, s32, s32, s32, s32, s32);
void x3_sdvProjectEffectPoint(s32 *origin, EffectParticle *particle, s32 segments, s32 z, f32 *scale, s32 style, s32 zero);

/* Clamps a 12.4 window-inset coordinate into [low, high], keeping one texel of margin at each end. */
static inline s32 ClampInsetWindow(s32 coord, s32 lowBound, s32 highBound) {
    s32 result;

    if (coord < (lowBound << 4) + 16) {
        result = (lowBound << 4) + 16;
    } else {
        result = coord;
        if ((highBound << 4) - 16 < result) {
            result = (highBound << 4) - 16;
        }
    }
    return result;
}

/* Converts a pixel coordinate clamped into [low+1, high-1] to 12.4 fixed point; the low end is one texel in. */
static inline s32 ClampInsetPixel(s32 coord, s32 lowBound, s32 highBound) {
    s32 result;

    if (coord < lowBound + 1) {
        result = (lowBound << 4) + 16;
    } else {
        s32 clamped = highBound - 1 < coord ? highBound - 1 : coord;

        result = clamped << 4;
    }
    return result;
}

/* Clamps value into [low, high] and converts it to 12.4 fixed point, plus offset. */
static inline s32 ClampGsCoord(s32 coord, s32 lowBound, s32 highBound, s32 offset) {
    s32 result;

    if (coord >= lowBound) {
        s32 clamped;

        if (highBound < coord) {
            clamped = highBound;
        } else {
            clamped = coord;
        }
        result = (clamped << 4) + offset;
    } else {
        result = (lowBound << 4) + offset;
    }
    return result;
}

/* Screen filter 25, SHIMMER in the game's filter name list.
 * Emits the particle sprites of one emitter: each live particle runs its mode state machine
   (spawn, fall, hold, turn), then its star of nine spokes and its sprite packets are sent. */
void x3_filterShimmerDraw(ParticleEmitter *emitter) {
    s32 originX = emitter->originX;
    s32 originY = emitter->originY;
    s32 originZ = emitter->originZ;
    s32 spreadBase = emitter->spreadBase;
    s32 spreadRange = emitter->spreadRange;
    u32 extentX = emitter->extentX;
    u32 count = emitter->count;
    u32 amplitude = emitter->amplitude;
    u32 extentY = emitter->extentY;
    u32 lifeMax = emitter->lifeMax;
    s32 colourR = emitter->colour[0];
    s32 colourG = emitter->colour[1];
    s32 colourB = emitter->colour[2];
    u32 colourA = emitter->colour[3];
    s32 segments = emitter->pattern & 0xFFFF;
    s32 style = emitter->pattern >> 16;
    EmitterMotion *motion = emitter->motion;
    s32 shape = emitter->shape;
    XglCamera *camera;
    s32 clipLeft;
    s32 clipTop;
    s32 clipRight;
    s32 clipBottom;
    s32 origin[4];
    s32 *slotIdPtr = &emitter->slot;
    f32 scale[4];
    u32 particleIndex;
    s32 spoke;
    EffectParticle *particle;
    f32 spin;
    f32 noise;
    f32 angle;
    f32 sinAngle;
    f32 cosAngle;
    f32 stepAngle;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    clipLeft = (s32)camera->screen.window.vector.x;
    clipTop = (s32)camera->screen.window.vector.y;
    clipRight = (s32)camera->screen.window.vector.z;
    clipBottom = (s32)camera->screen.window.vector.w;
    if ((*slotIdPtr) <= 0) {
        (*slotIdPtr) = x3_xglEffectSlotAlloc();
        if ((*slotIdPtr) <= 0) {
            return;
        }
    }
    if (count - 1 < 128 && lifeMax != 0 && lifeMax <= 128 && extentX != 0) {
        if (x3_xglFilterShouldSkip() == 0) {
            x3_drawEnvSetLarge();
            x3_xglPacketBufferInit(XGL_SCRATCHPAD);
            x3_xglPacketAppendEntry(0x8000, 0x10000000, 0xE, 0);
            x3_xglPacketAppendQuad(0x4C, x3_gRenderStateBlock.drawBase | ((((u64)0xFF000000 << 0x10) | 8) << 0x10));
            switch (shape) {
            case 1: x3_xglPacketAppendQuad(0x42, 0x48); break;
            case 2: x3_xglPacketAppendQuad(0x42, 0x42); break;
            default: x3_xglPacketAppendQuad(0x42, 0x44); break;
            }
            x3_xglPacketAppendQuad(0x14, 0x60);
            x3_xglPacketAppendQuad(6, 0x24020000 | (x3_gRenderStateBlock.workBase << 5) | ((u64)0x9000 << 0x12));
            x3_xglPacketAppendQuad(0x47, 0x50000);
            x3_xglPacketAppendQuad(0x4E, x3_gRenderStateBlock.depthBase | ((u64)0x9880 << 0x11));
            x3_xglPacketFinishTag();
            x3_xglPacketSendDirect(0, 0);
        }
        if (motion != 0) {
            x3_sefFillRequestKeyBlock(motion->motion[0], motion->motion[1], motion->motion[2], motion->motion[3],
                                   motion->motion[4], motion->motion[5]);
        }
        origin[0] = originX;
        origin[1] = originY;
        origin[2] = originZ;
        origin[3] = 0;

        for (particleIndex = 0; particleIndex < count; particleIndex++) {
            s32 deltaX;
            s32 deltaY;
            s32 x;
            s32 y;
            s32 z;

            particle = &((EffectSlot *)&gXglEffectSlots)[(*slotIdPtr) - 1].particles[particleIndex];
            spin = 0.0f;
            if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                if (emitter->staggered == 0) {
                    particle->life = x3_xglSRand() % lifeMax;
                    particle->mode = PARTICLE_MODE_SPAWN;
                }
                particle->life -= 1;
            }
            switch (particle->mode) {
            case PARTICLE_MODE_SPAWN:
                if (particle->life > 0) {
                    continue;
                }
                if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                    noise = x3_sefNoiseNext();
                    particle->x = (s32)((f32)originX + (noise + noise) * (f32)amplitude);
                    noise = x3_sefNoiseNext();
                    particle->y = (s32)((f32)originY + (noise + noise) * (f32)amplitude);
                    noise = x3_sefNoiseNext();
                    z = (s32)((f32)originZ + (noise + noise) * (f32)amplitude);
                    particle->time = particle->y << 4;
                    particle->life = 9;
                    particle->z = z;
                    particle->mode = PARTICLE_MODE_FALL;
                    if (spreadBase != 0) {
                        if (spreadRange != 0) {
                            particle->step = spreadBase + ((s32)(x3_xglSRand() % (spreadRange * 2)) - spreadRange);
                        } else {
                            particle->step = spreadBase;
                        }
                    } else {
                        particle->step = 0;
                    }
                    particle->angleX = (signed char)(x3_xglSRand() % 180);
                    particle->angleY = (signed char)(x3_xglSRand() % 180);
                }
                /* fall through */
            case PARTICLE_MODE_FALL:
                if (particle->life > 0) {
                    if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                        particle->time += particle->step;
                    }
                    angle = (f32)(20 * particle->life) * EFFECT_DEGREE;
                    spin = (x3_xglCos(angle) + 1.0f) * 0.5f;
                    break;
                }
                if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                    particle->mode = PARTICLE_MODE_HOLD;
                    particle->life = lifeMax;
                }
                /* fall through */
            case PARTICLE_MODE_HOLD:
                if (particle->life >= 9) {
                    if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                        particle->time += particle->step;
                    }
                    spin = 1.0f;
                    break;
                }
                if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                    particle->mode = PARTICLE_MODE_TURN;
                }
                /* fall through */
            case PARTICLE_MODE_TURN:
                if (particle->life > 0) {
                    if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) == 0) {
                        particle->time += particle->step;
                    }
                    angle = (f32)(9 - particle->life) * EFFECT_DEGREE * 20.0f;
                    spin = (x3_xglCos(angle) + 1.0f) * 0.5f;
                    break;
                }
                if ((emitter->flags & EFFECT_EMITTER_STATE_MASK) != 0) {
                    continue;
                }
                particle->mode = PARTICLE_MODE_SPAWN;
                particle->life = x3_xglSRand() % 30;
                continue;
            default: break;
            }
            if (x3_xglFilterShouldSkip() != 0) {
                continue;
            }
            __asm__ volatile("sqc2 $vf0,0(%0)" : : "r"(scale) : "memory");
            scale[0] = (f32)((double)extentX * 0.01);
            scale[1] = (f32)((double)extentY * 0.01);
            if (segments == 8) {
                particle->y = particle->time >> 4;
                x3_sdvProjectEffectPoint(origin, particle, 8, originZ, scale, style, 0);
                particle->z = originZ;
                scale[0] = (f32)extentX;
                scale[1] = (f32)extentY;
            } else {
                particle->y = particle->time >> 4;
                x3_sdvProjectEffectPoint(origin, particle, segments, 0, scale, style, 0);
            }
            x = origin[0];
            y = origin[1];
            cosAngle = x3_xglCos((f32)particle->angleX * EFFECT_DEGREE);
            deltaX = (s32)(scale[1] * cosAngle);
            deltaY = (s32)(scale[1] * x3_xglCos((f32)particle->angleY * EFFECT_DEGREE));

            x3_xglPacketBufferInit(XGL_SCRATCHPAD);
            x3_xglPacketAppendEntry(2, 0x10000000, 0xE, 0);
            x3_xglPacketAppendQuad(0x4C, x3_gRenderStateBlock.workBase | ((((u64)0xFF000000 << 0x10) | 8) << 0x10));
            x3_xglPacketAppendQuad(6, 0x24020000 | (x3_gRenderStateBlock.drawBase << 5) | ((u64)0x9000 << 0x12));
            x3_xglPacketAppendEntry(0x8000, 0x308EC000, 1329, 0);
            x3_xglPacketAppendWordQuad(colourR, colourG, colourB, (u32)((f32)colourA * spin));

            x3_xglPacketAppendWordQuad(ClampInsetWindow((x << 4) + deltaX, clipLeft, clipRight),
                                    ClampInsetWindow((y << 4) + deltaY, clipTop, clipBottom), 0, 0);
            x3_xglPacketAppendWordQuad(ClampGsCoord(x, clipLeft, clipRight, 0x6FF8),
                                    ClampGsCoord(y, clipTop, clipBottom, 0x71F7), origin[2], 0);

            for (spoke = 0; spoke < 9; spoke++) {
                stepAngle = (f32)spoke * EFFECT_PI_OVER_4;
                sinAngle = x3_xglSin(stepAngle);
                x = (s32)((f32)origin[0] + scale[0] * sinAngle);
                cosAngle = x3_xglCos(stepAngle);
                y = (s32)((f32)origin[1] + scale[0] * cosAngle);
                x3_xglPacketAppendWordQuad(colourR, colourG, colourB, 0);
                x3_xglPacketAppendWordQuad(ClampInsetPixel(x, clipLeft, clipRight),
                                        ClampInsetPixel(y, clipTop, clipBottom), 0, 0);
                x3_xglPacketAppendWordQuad(ClampGsCoord(x, clipLeft, clipRight, 0x6FF8),
                                        ClampGsCoord(y, clipTop, clipBottom, 0x71F7), origin[2], 0);
            }

            SCRATCHPAD_WORD(12) |= 0xA;
            x3_xglPacketSendDirect(0, 0);
            SCRATCHPAD_WORD(13) = 0x30AEC000;
            SCRATCHPAD_DOUBLEWORDS[2] = x3_gRenderStateBlock.drawBase | ((((u64)0xFF000000 << 0x10) | 8) << 0x10);
            SCRATCHPAD_DOUBLEWORDS[4] = 0x24020000 | (x3_gRenderStateBlock.workBase << 5) | ((u64)0x9000 << 0x12);
            x3_xglPacketSendDirect(0, 0);
        }
    }
}

typedef union EffectVector {
    Vector4 vector;
    s32 words[4];
} EffectVector __attribute__((aligned(16)));

typedef union EffectScreenVector {
    struct {
        s32 x;
        s32 y;
        s32 z;
        s32 w;
    } vector;
    s32 words[4];
} EffectScreenVector __attribute__((aligned(16)));

typedef struct EffectMatrix {
    Vector4 row[4];
} EffectMatrix;

enum MistParticleMode { MIST_MODE_SPAWN = 0, MIST_MODE_APPEAR = 1, MIST_MODE_HOLD = 2, MIST_MODE_VANISH = 3 };

typedef struct MistParticle {
    union {
        Vector4 vector;
        f32 component[4];
        s32 words[4];
    } position;         /* +0x00 */
    Vector4 velocity;   /* +0x10 */
    signed char angleX; /* +0x20: degrees */
    signed char angleY; /* +0x21: degrees */
    signed char life;   /* +0x22 */
    signed char mode;   /* +0x23: enum MistParticleMode */
    s16 unk24;
    s16 size; /* +0x26: radius, in hundredths */
    unsigned char unk28[0x30 - 0x28];
} MistParticle;

typedef struct MistSlot {
    MistParticle particles[128];
} MistSlot;

typedef struct MistEmitter {
    unsigned char unk00;
    unsigned char staggered; /* +0x01: nonzero = lives are not reseeded */
    unsigned char unk02[2];
    s32 originX;           /* +0x04 */
    s32 originY;           /* +0x08 */
    s32 originZ;           /* +0x0C */
    s32 velocityX;         /* +0x10 */
    s32 velocityY;         /* +0x14 */
    s32 velocityZ;         /* +0x18 */
    u32 sizeBase;          /* +0x1C */
    u32 sizeRange;         /* +0x20 */
    u32 count;             /* +0x24 */
    u32 amplitude;         /* +0x28: spread of the spawn points */
    u32 extentY;           /* +0x2C */
    u32 lives;             /* +0x30: low half total life, high half fade time */
    u32 alpha;             /* +0x34 */
    u32 pattern;           /* +0x38: low half shape, high half style */
    EmitterMotion *motion; /* +0x3C */
    s32 slot;              /* +0x40: 1..8 from xglEffectSlotAlloc */
    unsigned char unk44[0x50 - 0x44];
    union {
        u32 word;
        struct {
            u32 spawning : 1;
            u32 finished : 1;
            u32 unk2 : 1;
            u32 frozen : 2;
            u32 drawn : 1;
        } bits;
    } flags; /* +0x50 */
} MistEmitter;

#define MIST_FLAG_FINISHED 0x02
#define MIST_FLAG_FROZEN 0x18
#define MIST_FLAG_DRAWN 0x20
#define MIST_PI 3.1415927f

/* Adds the XYZ parts of two vectors (Vu0SefAddVectorXYZ). */
static inline void MistAddVector(Vector4 *destination, Vector4 *first, Vector4 *second) {
    Vu0SefAddVectorXYZ(destination, first, second);
}

/* Scales the XYZ part of a vector by scale (Vu0SefScaleVectorXYZNI). */
static inline void MistScaleVector(Vector4 *destination, Vector4 *vector, f32 scale) {
    Vu0SefScaleVectorXYZNI(destination, vector, scale);
}

Vector4 *x3_MMathApplyMatrix(Vector4 *destination, EffectMatrix *matrix, Vector4 *source);
void x3_sefGetSourceMatrix(EffectMatrix *matrix, s32 shape);

/* Draws the mist of one emitter: particles spawn in a cloud around the origin, rise with
   their velocity, hold and vanish, and each one is sent as a nine-spoke sprite. */
static inline s32 MistClampTexel(s32 value, s32 low, s32 high) {
    s32 result;

    if (value < (low << 4) + 16) {
        result = (low << 4) + 16;
    } else {
        result = value;
        if ((high << 4) - 16 < result) {
            result = (high << 4) - 16;
        }
    }
    return result;
}

/* Same as ClampInsetPixel: pixel coordinate clamped into [low+1, high-1], in 12.4 fixed point. */
static inline s32 MistClampPixel(s32 coord, s32 lowBound, s32 highBound) {
    s32 result;

    if (coord < lowBound + 1) {
        result = (lowBound << 4) + 16;
    } else {
        s32 clamped = highBound - 1 < coord ? highBound - 1 : coord;

        result = clamped << 4;
    }
    return result;
}

/* Same as ClampGsCoord: value clamped into [low, high], in 12.4 fixed point, plus offset. */
static inline s32 MistClampGsCoord(s32 coord, s32 lowBound, s32 highBound, s32 offset) {
    s32 result;

    if (coord >= lowBound) {
        s32 clamped;

        if (highBound < coord) {
            clamped = highBound;
        } else {
            clamped = coord;
        }
        result = (clamped << 4) + offset;
    } else {
        result = (lowBound << 4) + offset;
    }
    return result;
}

/* Draws a mist emitter: its particles are integrated (MistAddVector, MistScaleVector) and emitted as sprite quads,
 * clamped to the studio window with the Mist clamps. */
void x3_xglMistEmitterDraw(MistEmitter *emitter) {
    s32 originX = emitter->originX;
    s32 originY = emitter->originY;
    s32 originZ = emitter->originZ;
    EffectVector velocity = {{(f32)emitter->velocityX, (f32)emitter->velocityY, (f32)emitter->velocityZ, 1.0f}};
    EffectVector offset;
    EffectMatrix matrix;
    AlignedVector4 center;
    f32 scale[4];
    s32 screen[4];
    u32 sizeBase = emitter->sizeBase;
    u32 sizeRange = emitter->sizeRange;
    u32 count = emitter->count;
    u32 amplitude = emitter->amplitude;
    u32 extentY = emitter->extentY;
    u32 totalLife = emitter->lives & 0xFFFF;
    u32 fadeTime = emitter->lives >> 16;
    u32 alpha = emitter->alpha;
    s32 shape = emitter->pattern & 0xFFFF;
    s32 style = emitter->pattern >> 16;
    EmitterMotion *motion = emitter->motion;
    s32 *slotIdPtr = &emitter->slot;
    s32 stopped = !emitter->flags.bits.spawning;
    XglCamera *camera;
    s32 clipLeft;
    s32 clipTop;
    s32 clipRight;
    s32 clipBottom;
    s32 drawCount = 0;
    u32 particleIndex;
    s32 sector;
    MistParticle *particle;
    f32 fade;
    f32 noise;
    f32 angle;
    f32 sine;
    f32 cosine;
    f32 sectorAngle;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    clipLeft = (s32)camera->screen.window.vector.x;
    clipTop = (s32)camera->screen.window.vector.y;
    clipRight = (s32)camera->screen.window.vector.z;
    clipBottom = (s32)camera->screen.window.vector.w;
    emitter->flags.word |= MIST_FLAG_DRAWN;
    if (*slotIdPtr <= 0) {
        *slotIdPtr = x3_xglEffectSlotAlloc();
        if (*slotIdPtr <= 0) {
            return;
        }
    }
    if (count - 1 >= 128) {
        return;
    }
    if (totalLife == 0) {
        return;
    }
    if (totalLife >= 129) {
        return;
    }
    if (sizeBase == 0) {
        return;
    }

    if (x3_xglFilterShouldSkip() == 0) {
        x3_drawEnvSetLarge();
        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(0x8000, 0x10000000, 14, 0);
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0));
        x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, 0x31, 1));
        x3_xglPacketFinishTag();
        x3_xglPacketSendDirect(0, 0);
    }

    if (motion != 0) {
        x3_sefFillRequestKeyBlock(motion->motion[0], motion->motion[1], motion->motion[2], motion->motion[3],
                               motion->motion[4], motion->motion[5]);
        x3_sefGetSourceMatrix(&matrix, shape);
        offset.vector = matrix.row[3];
        matrix.row[3].x = matrix.row[3].y = matrix.row[3].z = 0.0f;
        matrix.row[3].w = 1.0f;
        MistScaleVector(&offset.vector, &offset.vector, 100.0f);
    }
    center.x = (f32)originX;
    center.y = (f32)originY;
    center.z = (f32)originZ;
    center.w = 0.0f;
    x3_MMathApplyMatrix(&center, &matrix, &center);

    for (particleIndex = 0; particleIndex < count; particleIndex++) {
        s32 texelOffsetX;
        s32 texelOffsetY;
        s32 x;
        s32 y;

        particle = &((MistSlot *)&gXglEffectSlots)[(*slotIdPtr) - 1].particles[particleIndex];
        fade = 0.0f;
        if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
            if (emitter->staggered == 0) {
                particle->life = x3_xglSRand() % (totalLife + fadeTime);
                particle->mode = MIST_MODE_SPAWN;
            }
            particle->life -= 1;
        }
        switch (particle->mode) {
        case MIST_MODE_SPAWN:
            if (particle->life > 0 || stopped) {
                continue;
            }
            if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                noise = x3_sefNoiseNext();
                particle->position.component[0] = center.x + (noise + noise) * (f32)amplitude;
                noise = x3_sefNoiseNext();
                particle->position.component[1] = center.y + (noise + noise) * (f32)amplitude;
                noise = x3_sefNoiseNext();
                particle->position.component[2] = center.z + (noise + noise) * (f32)amplitude;
                particle->life = fadeTime;
                particle->mode = MIST_MODE_APPEAR;
                if (sizeRange != 0) {
                    particle->size = sizeBase + x3_xglSRand() % (sizeRange * 2) - sizeRange;
                } else {
                    particle->size = sizeBase;
                }
                particle->angleX = x3_xglSRand() % 180;
                particle->angleY = x3_xglSRand() % 180;
                x3_MMathApplyMatrix(&particle->velocity, &matrix, &velocity.vector);
                MistAddVector(&particle->position.vector, &particle->position.vector, &offset.vector);
            }
            /* fall through */
        case MIST_MODE_APPEAR:
            if (particle->life > 0) {
                if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                    MistAddVector(&particle->position.vector, &particle->position.vector, &particle->velocity);
                }
                angle = MIST_PI / (f32)fadeTime * (f32)particle->life;
                fade = (x3_xglCos(angle) + 1.0f) * 0.5f;
                break;
            }
            if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                particle->mode = MIST_MODE_HOLD;
                particle->life = totalLife;
            }
            /* fall through */
        case MIST_MODE_HOLD:
            if (particle->life >= fadeTime) {
                if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                    MistAddVector(&particle->position.vector, &particle->position.vector, &particle->velocity);
                }
                fade = 1.0f;
                break;
            }
            if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                particle->mode = MIST_MODE_VANISH;
            }
            /* fall through */
        case MIST_MODE_VANISH:
            if (particle->life > 0) {
                if ((emitter->flags.word & MIST_FLAG_FROZEN) == 0) {
                    MistAddVector(&particle->position.vector, &particle->position.vector, &particle->velocity);
                }
                angle = MIST_PI / (f32)fadeTime * (f32)(fadeTime - particle->life);
                fade = (x3_xglCos(angle) + 1.0f) * 0.5f;
                break;
            }
            if ((emitter->flags.word & MIST_FLAG_FROZEN) != 0) {
                continue;
            }
            particle->mode = MIST_MODE_SPAWN;
            particle->life = x3_xglSRand() % 30;
            continue;
        default: break;
        }
        drawCount++;
        if (x3_xglFilterShouldSkip() != 0) {
            continue;
        }
        memset(screen, 0, 16);
        {
            EffectScreenVector position = {{(s32)particle->position.component[0], (s32)particle->position.component[1],
                                            (s32)particle->position.component[2], 0}};

            __asm__ volatile("sqc2 $vf0,0(%0)" : : "r"(scale) : "memory");
            scale[0] = (f32)((double)particle->size * 0.01);
            scale[1] = (f32)((double)extentY * 0.01);
            if (shape == 8) {
                x3_sdvProjectEffectPoint(screen, position.words, 8, originZ, scale, style, 0);
                scale[0] = (f32)particle->size;
                particle->position.words[2] = originZ;
                scale[1] = (f32)extentY;
            } else {
                x3_sdvProjectEffectPoint(screen, position.words, 0, 0, scale, style, 0);
            }
        }

        x = screen[0];
        y = screen[1];
        cosine = x3_xglCos((f32)particle->angleX * EFFECT_DEGREE);
        texelOffsetX = (s32)(scale[1] * cosine);
        texelOffsetY = (s32)(scale[1] * x3_xglCos((f32)particle->angleY * EFFECT_DEGREE));

        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(2, 0x10000000, 14, 0);
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.workBase, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.drawBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendEntry(0x8000, 0x308EC000, 0x531, 0);
        x3_xglPacketAppendWordQuad(0x80, 0x80, 0x80, (u32)((f32)alpha * fade));
        x3_xglPacketAppendWordQuad(MistClampTexel((x << 4) + texelOffsetX, clipLeft, clipRight),
                                MistClampTexel((y << 4) + texelOffsetY, clipTop, clipBottom), 0, 0);
        x3_xglPacketAppendWordQuad(MistClampGsCoord(x, clipLeft, clipRight, 0x6FF8),
                                MistClampGsCoord(y, clipTop, clipBottom, 0x71F7), screen[2], 0);
        for (sector = 0; sector < 9; sector++) {
            sectorAngle = (f32)sector * EFFECT_PI_OVER_4;
            sine = x3_xglSin(sectorAngle);
            x = (s32)((f32)screen[0] + scale[0] * sine);
            cosine = x3_xglCos(sectorAngle);
            y = (s32)((f32)screen[1] + scale[0] * cosine);
            x3_xglPacketAppendWordQuad(0x80, 0x80, 0x80, 0);
            x3_xglPacketAppendWordQuad(MistClampPixel(x, clipLeft, clipRight), MistClampPixel(y, clipTop, clipBottom), 0,
                                    0);
            x3_xglPacketAppendWordQuad(MistClampGsCoord(x, clipLeft, clipRight, 0x6FF8),
                                    MistClampGsCoord(y, clipTop, clipBottom, 0x71F7), screen[2], 0);
        }

        /* Draw it to the work page, then the same packet from the work page to the displayed one. */
        SCRATCHPAD_WORD(12) |= 0xA;
        x3_xglPacketSendDirect(0, 0);
        SCRATCHPAD_WORD(13) = 0x30AEC000;
        SCRATCHPAD_DOUBLEWORDS[2] = GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000);
        SCRATCHPAD_DOUBLEWORDS[4] = GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0);
        x3_xglPacketSendDirect(0, 0);
    }
    if (stopped && drawCount == 0) {
        emitter->flags.word |= MIST_FLAG_FINISHED;
    }
}

typedef struct RefractParams {
    s32 header;    /* +0x00: not read by this function */
    s32 depth;     /* +0x04: copied into each vertex record */
    s32 offsetX;   /* +0x08 */
    s32 offsetY;   /* +0x0C */
    s32 ratioX;    /* +0x10 */
    s32 ratioY;    /* +0x14 */
    s32 phase;     /* +0x18: angle multiplier of the fade */
    s32 alphaFix;  /* +0x1C: high word of the blend quad */
    s32 blendMode; /* +0x20: 1 -> 0x68, 2 -> 0x62, else 0x64 */
    s32 useField;  /* +0x24 */
} RefractParams;

/* Converts a pixel coordinate clamped to [low, high] to 12.4 fixed point, plus bias. */
static inline s32 ringCoord(s32 coord, s32 lowBound, s32 highBound, s32 bias) {
    s32 result;

    if (coord >= lowBound) {
        result = ((coord > highBound) ? highBound : coord) * 16 + bias;
    } else {
        result = lowBound * 16 + bias;
    }
    return result;
}

#define CLAMP(v, lo, hi) (((v) < (lo)) ? (lo) : (((v) > (hi)) ? (hi) : (v)))
#define SCRATCH ((s32 *)XGL_SCRATCHPAD)

/* Screen filter 26, REFRACT in the game's filter name list.
 * Lens bulge: a GS state packet, then 36 angle steps of vertex strips over the camera window, with each texel pushed
 * outwards by a pulsing amount that grows to the rim; one VIF direct transfer per step. */
void x3_filterRefractDraw(RefractParams *params, s32 packet) {
    s32 depth = params->depth;
    s32 offsetX = params->offsetX;
    s32 offsetY = params->offsetY;
    s32 ratioX = params->ratioX;
    s32 ratioY = params->ratioY;
    s32 phase = params->phase;
    s32 alphaFix = params->alphaFix;
    s32 blendMode = params->blendMode;
    s32 useField = params->useField;
    f32 scaleX;
    f32 scaleY;
    f32 angleStep;
    f32 sinA;
    f32 cosA;
    f32 sinB;
    f32 cosB;
    f32 alpha;
    s32 alphaOn = 1;
    f32 stepX;
    f32 stepY;
    s32 ringSteps;
    s32 camLeft;
    s32 camTop;
    s32 camRight;
    s32 camBottom;
    s32 vertexCount;
    s32 *vertex;
    s32 i;
    s32 j;
    XglCamera *camera;

    if (ratioX < ratioY) {
        scaleX = (f32)ratioX / (f32)ratioY;
    } else {
        scaleX = 1.0f;
    }
    if (ratioY < ratioX) {
        scaleY = (f32)ratioY / (f32)ratioX;
    } else {
        scaleY = 1.0f;
    }
    ringSteps = ((ratioX < ratioY) ? ratioY : ratioX) / 16;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    camLeft = camera->screen.window.vector.x;
    camTop = camera->screen.window.vector.y;
    camRight = camera->screen.window.vector.z;
    camBottom = camera->screen.window.vector.w;

    if (x3_xglFilterShouldSkip() == 0) {
        if (x3_xglRenderScaledModeIsOn() != 0) {
            if (useField != 0) {
                x3_drawEnvSetHalfDisplayNext();
            } else {
                x3_drawEnvSetLarge();
            }
        } else if (useField != 0) {
            x3_drawEnvSetField();
        } else {
            x3_drawEnvSetLarge();
        }

        x3_xglPacketBufferInit(XGL_SCRATCHPAD);
        x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        switch (blendMode) {
        case 1: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alphaFix)); break;
        case 2: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, alphaFix)); break;
        default: x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alphaFix)); break;
        }
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        vertex = (s32 *)XGL_SCRATCHPAD;
        angleStep = 0.17453289f;
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase << 5, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
        x3_xglPacketAppendQuad(GS_SCISSOR_1, GS_SET_SCISSOR(0, 0x1FF, 0, 0x1BF));
        x3_xglPacketFinishTag();
        x3_xglPacketSendDirect(0, 0);

        stepX = scaleX * 16.0f;
        stepY = scaleY * 16.0f;
        vertex[0] = 0x8000;
        vertex[1] = 0x20AE4000;
        vertex[2] = 0x53;
        vertex[3] = 0;

        for (i = 0; i < 36; i++) {
            vertex = SCRATCH + 4;
            vertexCount = 0;
            sinA = x3_xglSin((f32)i * angleStep);
            cosA = x3_xglCos((f32)i * angleStep);
            sinB = x3_xglSin((f32)(i + 1) * angleStep);
            cosB = x3_xglCos((f32)(i + 1) * angleStep);
            {
                for (j = 0; j <= ringSteps; j++) {
                    s32 ringAX;
                    s32 ringAY;
                    s32 ringBX;
                    s32 ringBY;
                    s32 fadedAX;
                    s32 fadedAY;
                    s32 fadedBX;
                    s32 fadedBY;

                    ringAX = (s32)((f32)(ringSteps - j) * stepX * cosA);
                    ringAY = (s32)((f32)(ringSteps - j) * stepY * sinA);
                    ringBX = (s32)((f32)(ringSteps - j) * stepX * cosB);
                    ringBY = (s32)((f32)(ringSteps - j) * stepY * sinB);
                    alpha = 0.0f;
                    if (alphaOn == 1) {
                        alpha =
                            x3_xglCos((f32)phase * 0.012319972f) * (1.0f - x3_xglCos((1.5707964f / (f32)ringSteps) * (f32)j));
                    }
                    fadedAX = (s32)((f32)(ringAX << 4) + (f32)(ratioX << 4) * cosA * alpha);
                    fadedAY = (s32)((f32)(ringAY << 4) + (f32)(ratioY << 4) * sinA * alpha);
                    fadedBX = (s32)((f32)(ringBX << 4) + (f32)(ratioX << 4) * cosB * alpha);
                    fadedBY = (s32)((f32)(ringBY << 4) + (f32)(ratioY << 4) * sinB * alpha);
                    ringAX += offsetX;
                    ringBX += offsetX;
                    ringBY += offsetY;
                    ringAY += offsetY;

                    if ((((u32)(ringAX + 0x10) < 0x221U) || ((u32)(ringBX + 0x10) < 0x221U)) &&
                        (((u32)(ringAY + 0x10) < 0x1E1U) || ((u32)(ringBY + 0x10) < 0x1E1U))) {
                        vertex[0] = CLAMP(offsetX * 16 + fadedAX, camLeft * 16 + 16, camRight * 16 - 16);
                        vertex[1] = CLAMP(offsetY * 16 + fadedAY, camTop * 16 + 16, camBottom * 16 - 16);
                        vertex[2] = 0;
                        vertex[3] = 0;
                        vertex[4] = ringCoord(ringAX, camLeft, camRight, 0x6FF8);
                        vertex[5] = ringCoord(ringAY, camTop, camBottom, 0x71F7);
                        vertex[6] = depth;
                        vertex[7] = 0;
                        vertex += 8;
                        vertexCount++;
                        vertex[0] = CLAMP(offsetX * 16 + fadedBX, camLeft * 16 + 16, camRight * 16 - 16);
                        vertex[1] = CLAMP(offsetY * 16 + fadedBY, camTop * 16 + 16, camBottom * 16 - 16);
                        vertex[2] = 0;
                        vertex[3] = 0;
                        vertex[4] = ringCoord(ringBX, camLeft, camRight, 0x6FF8);
                        vertex[5] = ringCoord(ringBY, camTop, camBottom, 0x71F7);
                        vertex[6] = depth;
                        vertex[7] = 0;
                        vertex += 8;
                        vertexCount++;
                    }
                }
            }
            SCRATCH[0] = (SCRATCH[0] & 0x8000) | vertexCount;
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            sceVif1PkAddDirectDataN(packet, XGL_SCRATCHPAD, (vertexCount * 2) + 1);
            sceVif1PkCloseDirectHLCode(packet);
        }
    }
}

typedef struct FilterRing {
    u8 unk00[0x4];
    s32 frameTag;
    s32 count;
    s32 radiusX;
    s32 radiusY;
} FilterRing;

/* Sets the draw record of a filter pass: blend fields, source and destination rectangles. */
static inline void queueFilterDraw(s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                                   s32 sourceBottom, s32 destinationLeft, s32 destinationTop, s32 destinationRight,
                                   s32 destinationBottom) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->blendFix = blendFix;
    drawRecord->blendMode = blendMode;
    drawRecord->sourceRect[0] = sourceLeft;
    drawRecord->sourceRect[1] = sourceTop;
    drawRecord->sourceRect[2] = sourceRight;
    drawRecord->sourceRect[3] = sourceBottom;
    drawRecord->destinationRect[0] = destinationLeft;
    drawRecord->destinationRect[1] = destinationTop;
    drawRecord->destinationRect[2] = destinationRight;
    drawRecord->destinationRect[3] = destinationBottom;
}

/* Draws the filter ring: a 37-point circle packet over the work page, then count passes of two queued draws. */
void x3_filterRingDraw(FilterRing *ring) {
    s32 frameTag;
    s32 count;
    s32 radiusX;
    s32 radiusY;
    s32 i;
    s32 remaining;
    f32 angle;
    f32 sinAngle;
    f32 cosAngle;
    s32 pointX;
    s32 pointY;

    frameTag = ring->frameTag;
    count = ring->count;
    radiusX = ring->radiusX;
    radiusY = ring->radiusY;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_drawEnvSetLarge();
    x3_drawRectOnPage(x3_gRenderStateBlock.workBase, 192, 0, 0, 512, 448);
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.workBase, 8, 0, 0xFFFFFF));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, 128));
    x3_xglPacketAppendQuad(GS_PRIM, GS_SET_PRIM(5, 1, 0, 0, 1, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, 0x3F800000));
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x7FF8, 0x7FF7, 0));
    for (i = 0; i < 37; i++) {
        angle = (f32)i * 0.17453289f;
        sinAngle = x3_xglSin(angle);
        cosAngle = x3_xglCos(angle);
        pointX = (s32)(radiusX * cosAngle);
        pointY = (s32)(radiusY * sinAngle);
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0xC0, 0x3F800000));
        pointY += 224;
        pointY <<= 4;
        pointY += 0x71F7;
        pointX += 256;
        pointX <<= 4;
        pointX += 0x6FF8;
        {
            s64 vertexX = pointX;
            s64 vertexY = pointY;

            vertexY <<= 16;
            x3_xglPacketAppendQuad(GS_XYZF2, vertexX | vertexY);
        }
    }
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
    if (count > 0) {
        remaining = count;
        do {
            remaining--;
            queueFilterDraw(0x81, 3, 0, 0, 512, 448, 0, 0, 256, 224);
            x3_drawEnvSendWorkFrameArea();
            gDrawArea.test = 0x50000;
            gDrawArea.flags.pageOffset = frameTag;
            queueFilterDraw(0x80, 3, 0, 0, 256, 224, 0, 0, 512, 448);
            x3_drawEnvSendFrameWorkInsetArea();
            gDrawArea.test = 0x30000;
        } while (remaining != 0);
    }
    queueFilterDraw(0x80, 3, 0, 0, 512, 448, 0, 0, 512, 448);
    do {
        x3_drawEnvSendWorkDisplayArea();
    } while (0);
}

/* The color filter settings: brightness, contrast and a tint color. */
typedef struct ColorFilter {
    u8 unk00[4];
    s32 brightness; /* +0x04: added to the 0x80 (1.0) blend factor */
    s32 contrast;   /* +0x08: > 0 raises, < 0 lowers the contrast */
    s32 red;        /* +0x0C: the hue in degrees when alpha is 0 */
    s32 green;      /* +0x10: the saturation when alpha is 0 */
    s32 blue;       /* +0x14: the value - 0x80 when alpha is 0 */
    s32 alpha;      /* +0x18: 0 = the tint is hue, saturation and value with alpha 0x80 */
    u8 unk1C[0x50 - 0x1C];
    u32 unk50_0 : 2;
    u32 composite : 1; /* +0x50 bit 2: filter the work page, then blend it onto the displayed page */
} ColorFilter;

/* Queues the copy of one column of the source page, rows top to bottom, to the top half of the frame page. */
static inline void xglFilterQueueColumnCopy(s32 workBase, s32 frameBase, s32 left, s32 top, s32 right, s32 bottom) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = workBase;
    drawRecord->frameBase = frameBase;
    drawRecord->textureBlockWidth = 8;
    drawRecord->texturePsm = 0;
    drawRecord->frameBlockWidth = 8;
    drawRecord->framePsm = 0;
    drawRecord->blendFix = 0x80;
    drawRecord->blendMode = 3;
    drawRecord->sourceRect[0] = left;
    drawRecord->sourceRect[1] = top;
    drawRecord->sourceRect[2] = right;
    drawRecord->sourceRect[3] = bottom;
    drawRecord->destinationRect[0] = left;
    drawRecord->destinationRect[1] = 0;
    drawRecord->destinationRect[2] = right;
    drawRecord->destinationRect[3] = 0xE0;
    x3_drawEnvSendRecordPacket();
}

/* Opens a direct GS packet of A+D register writes in the scratchpad. */
static inline void xglFilterBegin(void) {
    x3_xglPacketBufferInit(XGL_SCRATCHPAD);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
}

/* Closes the packet and sends it to the GS. */
static inline void xglFilterEnd(void) {
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* One untextured sprite from column left to column right (pixels) and from row top to row bottom (GS, 1/16 pixel). */
#define XGL_FILTER_FILL_SPRITE(left, top, right, bottom)                                                               \
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ((left) * 16 + 0x6FF8, top, 0));                                           \
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ((right) * 16 + 0x6FF8, bottom, 0))
/* One textured sprite 64 pixels wide: columns left to right (pixels), rows top to bottom (GS, 1/16 pixel); the
 * texture spans the same columns and rows 0 to textureBottom. */
#define XGL_FILTER_TEXTURE_SPRITE(left, top, right, bottom, textureBottom)                                             \
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV((left) * 16, 0));                                                             \
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ((left) * 16 + 0x6FF8, top, 0));                                           \
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(((left) + 0x40) * 16, textureBottom));                                        \
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ((right) * 16 + 0x6FF8, bottom, 0))
/* Untextured sprites over the screen width, in strips 64 pixels wide, from row top to row bottom; x is the caller's
 * column counter. */
#define XGL_FILTER_FILL_STRIPS(top, bottom)                                                                            \
    for (x = 0; x < 0x200; x += 0x40) {                                                                                \
        s32 right = x + 0x40;                                                                                          \
        XGL_FILTER_FILL_SPRITE(x, top, right, bottom);                                                                 \
    }
/* Textured sprites over the screen width in strips 64 pixels wide; the texture spans rows 0 to textureBottom. */
#define XGL_FILTER_TEXTURE_STRIPS(top, textureBottom, bottom)                                                          \
    for (x = 0; x < 0x200; x += 0x40) {                                                                                \
        s32 right = x + 0x40;                                                                                          \
        XGL_FILTER_TEXTURE_SPRITE(x, top, right, bottom, textureBottom);                                               \
    }
/* Inverts the page: white minus the frame. */
#define XGL_FILTER_INVERT(page)                                                                                        \
    {                                                                                                                  \
        xglFilterBegin();                                                                                              \
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(page, 8, 0, 0xFF000000));                                         \
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 2, 0x80));                                               \
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x3F800000));                               \
        x3_xglPacketAppendQuad(GS_PRIM, 0x46);                                                                            \
        XGL_FILTER_FILL_STRIPS(0x71F7, 0x8DF7);                                                                        \
        xglFilterEnd();                                                                                                \
    }
/* Keeps the part of the page above mid gray: the frame minus 0x80, from row top to row bottom. */
#define XGL_FILTER_THRESHOLD(page, top, bottom)                                                                        \
    {                                                                                                                  \
        xglFilterBegin();                                                                                              \
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(page, 8, 0, 0xFF000000));                                         \
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(1, 0, 2, 2, 0x80));                                               \
        x3_xglPacketAppendQuad(GS_PRIM, 0x146);                                                                           \
        XGL_FILTER_FILL_STRIPS(top, bottom);                                                                           \
        xglFilterEnd();                                                                                                \
    }
/* Adds (contrast > 0) or subtracts the thresholded texture page, times the contrast, to the destination page. */
#define XGL_FILTER_ADD_SCALED(destinationPage, texturePage, contrast, top, textureBottom, bottom)                      \
    {                                                                                                                  \
        xglFilterBegin();                                                                                              \
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(destinationPage, 8, 0, 0xFF000000));                              \
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0((texturePage) * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));              \
        x3_xglPacketAppendQuad(GS_TEX1_1, 1);                                                                             \
        if ((contrast) > 0) {                                                                                          \
            x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, contrast));                                       \
        } else {                                                                                                       \
            x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(2, 0, 2, 1, -(contrast)));                                    \
        }                                                                                                              \
        x3_xglPacketAppendQuad(GS_PRIM, 0x156);                                                                           \
        XGL_FILTER_TEXTURE_STRIPS(top, textureBottom, bottom);                                                         \
        xglFilterEnd();                                                                                                \
    }
/* The contrast step on the work page: each half of sourcePage is copied to the frame page, thresholded there and
 * added back onto its half of the work page. */
#define XGL_FILTER_CONTRAST_HALVES(sourcePage, contrast)                                                               \
    {                                                                                                                  \
        s32 half;                                                                                                      \
        s32 top;                                                                                                       \
        s32 bottom;                                                                                                    \
                                                                                                                       \
        for (half = 0, top = 0; half < 2; half++) {                                                                    \
            for (x = 0, bottom = top + 0xE0; x < 0x200; x += 0x40) {                                                   \
                xglFilterQueueColumnCopy(sourcePage, x3_gRenderStateBlock.spareBase, x, top, x + 0x40, bottom);           \
            }                                                                                                          \
            XGL_FILTER_THRESHOLD(x3_gRenderStateBlock.spareBase, 0x71F7, 0x7FF7);                                         \
            XGL_FILTER_ADD_SCALED(x3_gRenderStateBlock.workBase, x3_gRenderStateBlock.spareBase, contrast,                   \
                                  top * 16 + 0x71F7, 0xE00, bottom * 16 + 0x71F7);                                     \
            top = bottom;                                                                                              \
        }                                                                                                              \
    }
/* The contrast step on the displayed page itself. */
#define XGL_FILTER_CONTRAST_DIRECT(contrast)                                                                           \
    {                                                                                                                  \
        x3_drawEnvSetLarge();                                                                                             \
        XGL_FILTER_THRESHOLD(x3_gRenderStateBlock.workBase, 0x71F7, 0x8DF7);                                              \
        XGL_FILTER_ADD_SCALED(x3_gRenderStateBlock.drawBase, x3_gRenderStateBlock.workBase, contrast, 0x71F7, 0x1C00,        \
                              0x8DF7);                                                                                 \
    }

/* Screen filter 29, CORRECT in the game's filter name list.
 * Applies the colour filter (brightness, contrast, tint) to the frame with GS direct packets; with the composite flag
 * it works on the work page and blends the result onto the displayed page. */
void x3_filterCorrectDraw(ColorFilter *filter) {
    s32 hue = filter->red % 360;
    s32 saturation = filter->green & 0xFF;
    s32 maxChannel = (filter->blue + 0x80) & 0xFF;
    s32 alpha = 0x80;
    s32 tintAlpha = filter->alpha;
    s32 red;
    s32 green;
    s32 blue;
    s32 brightness = filter->brightness;
    s32 contrast = filter->contrast;
    s32 page;
    s32 x;

    green = saturation;
    if (tintAlpha != 0) {
        alpha = tintAlpha & 0xFF;
    }
    red = filter->red & 0xFF;
    blue = filter->blue & 0xFF;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (filter->composite) {
        x3_drawEnvSetLarge();
    }

    xglFilterBegin();
    x3_xglPacketAppendQuad(GS_TEXFLUSH, 0);
    x3_xglPacketAppendQuad(GS_COLCLAMP, 1);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_xglPacketAppendQuad(GS_TEX1_1, 1);
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    xglFilterEnd();

    if (brightness != 0) {
        page = filter->composite ? x3_gRenderStateBlock.workBase : x3_gRenderStateBlock.drawBase;
        xglFilterBegin();
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(page, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, brightness + 0x80));
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(page * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_PRIM, 0x156);
        XGL_FILTER_TEXTURE_STRIPS(0x71F7, 0x1C00, 0x8DF7);
        xglFilterEnd();
    }

    if (contrast != 0) {
        if (filter->composite) {
            XGL_FILTER_CONTRAST_HALVES(x3_gRenderStateBlock.drawBase, contrast);
        } else {
            XGL_FILTER_CONTRAST_DIRECT(contrast);
        }
        if (filter->composite) {
            XGL_FILTER_INVERT(x3_gRenderStateBlock.workBase);
            XGL_FILTER_CONTRAST_HALVES(x3_gRenderStateBlock.workBase, contrast);
            XGL_FILTER_INVERT(x3_gRenderStateBlock.workBase);
        } else {
            XGL_FILTER_INVERT(x3_gRenderStateBlock.drawBase);
            XGL_FILTER_CONTRAST_DIRECT(contrast);
            XGL_FILTER_INVERT(x3_gRenderStateBlock.drawBase);
        }
    }

    if (tintAlpha != 0 ? (red != 0x80 || green != 0x80 || blue != 0x80)
                       : (hue != 0 || saturation != 0 || maxChannel != 0x80)) {
        page = filter->composite ? x3_gRenderStateBlock.workBase : x3_gRenderStateBlock.drawBase;
        if (tintAlpha == 0) {
            x3_colorHsvToRgb(hue, saturation, maxChannel, &red, &green, &blue);
        }
        xglFilterBegin();
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(page, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, alpha));
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(page * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_TEX1_1, 1);
        x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, 0x80, XGL_FLOAT_ONE_BITS));
        x3_xglPacketAppendQuad(GS_PRIM, 0x156);
        XGL_FILTER_TEXTURE_STRIPS(0x71F7, 0x1C00, 0x8DF7);
        xglFilterEnd();
    }

    if (filter->composite) {
        xglFilterBegin();
        x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.workBase * 32, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
        x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 1, 1, 0));
        x3_xglPacketAppendQuad(GS_PRIM, 0x156);
        XGL_FILTER_TEXTURE_STRIPS(0x71F7, 0x1C00, 0x8DF7);
        xglFilterEnd();
    }
}

void x3_gifStateFlush(void);
void x3_gifStateReset(void);
void x3_gifStateAddReg(int gifAddress, u64 gifData);
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

/* The pages of gRenderStateBlock the blur passes use (xgl_render's depth, work, spare and draw bases). */
#define BLUR_DEPTH_PAGE x3_gRenderStateBlock.depthBase
#define BLUR_WORK_PAGE x3_gRenderStateBlock.workBase
#define BLUR_SPARE_PAGE x3_gRenderStateBlock.spareBase
#define BLUR_DRAW_PAGE x3_gRenderStateBlock.drawBase
/* The 512x448 frame buffer in pixels, centred on the 2048 GS origin. */
#define BLUR_HEIGHT 448
/* The shrunk copy: a quarter of the frame in each direction, never smaller than the minimum. */
#define BLUR_SHRUNK_WIDTH 128
#define BLUR_SHRUNK_HEIGHT 112
#define BLUR_MIN_SHRUNK_WIDTH 64
#define BLUR_MIN_SHRUNK_HEIGHT 56
#define BLUR_X(x) (((2048 - WAVE_CELL / 2 + (x)) << 4) - 8)
/* Camera window corners in GS coordinates. */
#define BLUR_WINDOW_LEFT_X(camera) BLUR_X((int)(camera)->screen.window.vector.x)
#define BLUR_Y(y) (((2048 - BLUR_HEIGHT / 2 + (y)) << 4) - 9)
#define BLUR_WINDOW_TOP_Y(camera) BLUR_Y((int)(camera)->screen.window.vector.y)
#define BLUR_WINDOW_RIGHT_X(camera) BLUR_X((int)(camera)->screen.window.vector.z)
#define BLUR_WINDOW_BOTTOM_Y(camera) BLUR_Y((int)(camera)->screen.window.vector.w)

/* Opens a packet that blends into page BLUR_WORK_PAGE from page BLUR_SPARE_PAGE at alpha. */
void x3_blurBeginBlendPass(XglPacket *packet, int alpha) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_WORK_PAGE, 8, GS_PSMCT32, 0));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_SPARE_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
}

/* Flushes the GIF state and closes the direct VIF packet. */
void x3_gifStateFlushAndCloseDirect(XglPacket *packet) {
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Queues one textured sprite of width x height texels drawn at (offsetX, offsetY) into the open packet. */
void x3_blurQueueSprite(XglPacket *packet, unsigned int width, unsigned int height, int offsetX, int offsetY, int alpha) {
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(offsetX), BLUR_Y(offsetY), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(width * 16, height * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(offsetX + BLUR_SHRUNK_WIDTH), BLUR_Y(offsetY + BLUR_SHRUNK_HEIGHT), 0));
}

/* Where the pass copies are offset: radial = eight neighbours, diagonal = four corners, horizontal/vertical = sides. */
typedef enum BlurOffsetPattern {
    BLUR_PATTERN_RADIAL,
    BLUR_PATTERN_DIAGONAL,
    BLUR_PATTERN_HORIZONTAL,
    BLUR_PATTERN_VERTICAL
} BlurOffsetPattern;

/* Parameter block of filterSoftFocusDraw. */
typedef struct BlurParams {
    s32 unusedWord00;
    s32 alpha;         /* +0x04 */
    s32 offsetPattern; /* +0x08: BlurOffsetPattern */
    s32 passCount;     /* +0x0C */
} BlurParams;

/* One blur pass tail: the copy size is the full size divided by the pass number (not below the minimum), then the
 * work page is drawn into the frame page at that size, blended at alpha. */
#define BLUR_SHRINK_PASS(packet, fullWidth, fullHeight, passIndex, alpha, width, height)                               \
    {                                                                                                                  \
        width = fullWidth / passIndex;                                                                                 \
        if (width < BLUR_MIN_SHRUNK_WIDTH) {                                                                           \
            width = BLUR_MIN_SHRUNK_WIDTH;                                                                             \
        }                                                                                                              \
        height = fullHeight / passIndex;                                                                               \
        if (height < BLUR_MIN_SHRUNK_HEIGHT) {                                                                         \
            height = BLUR_MIN_SHRUNK_HEIGHT;                                                                           \
        }                                                                                                              \
        sceVif1PkCnt(packet, 0);                                                                                       \
        sceVif1PkOpenDirectHLCode(packet, 0);                                                                          \
        x3_gifStateReset();                                                                                               \
        x3_gifStateAddReg(GS_TEXFLUSH, 0);                                                                                \
        x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));                                                    \
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0xFF000000));                          \
        x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_WORK_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));         \
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));                            \
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));                                               \
        x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));                                                                        \
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));                                                 \
        x3_gifStateAddReg(GS_UV, GS_SET_UV(BLUR_SHRUNK_WIDTH * 16, BLUR_SHRUNK_HEIGHT * 16));                             \
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(width), BLUR_Y(height), 0));                                        \
        x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha));                                                   \
        x3_gifStateFlush();                                                                                               \
        sceVif1PkCloseDirectHLCode(packet);                                                                            \
    }

/* Screen filter 30, SOFTFOCUS in the game's filter name list.
 * Shrinks the camera window into the corner of page BLUR_SPARE_PAGE, darkens page BLUR_WORK_PAGE, then blends the
 * shrunk copy back passCount - 1 times with offsets of the pass number (the pattern picked by offsetPattern), shrinking
 * it again after every pass, and finally stretches the result back over the camera window. */
void x3_filterSoftFocusDraw(BlurParams *blurParams, XglPacket *packet) {
    int offsetPattern;
    int passCount;
    int alpha;
    XglCamera *camera;
    int fullWidth;
    int fullHeight;
    int width;
    int height;
    int passIndex;

    alpha = blurParams->alpha;
    offsetPattern = blurParams->offsetPattern;
    passCount = blurParams->passCount;
    camera = x3_xglStudioSelectGetActiveCamera(0);

    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }
    fullWidth = (camera->screen.window.vector.z - camera->screen.window.vector.x) / WAVE_CELL * 256.0f;
    fullHeight = (camera->screen.window.vector.w - camera->screen.window.vector.y) * (1.0f / BLUR_HEIGHT) * 224.0f;

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_FBA_1, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(BLUR_DEPTH_PAGE, GS_PSMZ24, 1));
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL - 1, 0, BLUR_HEIGHT - 1));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_DRAW_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.x * 16.0f, camera->screen.window.vector.y * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(camera->screen.window.vector.z * 16.0f, camera->screen.window.vector.w * 16.0f));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(fullWidth), BLUR_Y(fullHeight), 0));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, alpha));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 13));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_WORK_PAGE, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_SPARE_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(148), BLUR_Y(132), 0));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    width = fullWidth;
    height = fullHeight;
    switch (offsetPattern) {
    case BLUR_PATTERN_RADIAL:
        for (passIndex = 1; passIndex < passCount; passIndex++) {
            x3_blurBeginBlendPass(packet, alpha);
            if (passIndex >= 3) {
                x3_blurQueueSprite(packet, width, height, passIndex, 0, alpha);
                x3_blurQueueSprite(packet, width, height, -passIndex, 0, alpha);
                x3_blurQueueSprite(packet, width, height, 0, passIndex, alpha);
                x3_blurQueueSprite(packet, width, height, 0, -passIndex, alpha);
            }
            x3_blurQueueSprite(packet, width, height, passIndex, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, passIndex, -passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, -passIndex, alpha);
            x3_gifStateFlushAndCloseDirect(packet);
            BLUR_SHRINK_PASS(packet, fullWidth, fullHeight, passIndex, alpha, width, height);
        }
        break;
    case BLUR_PATTERN_DIAGONAL:
        for (passIndex = 1; passIndex < passCount; passIndex++) {
            x3_blurBeginBlendPass(packet, alpha);
            x3_blurQueueSprite(packet, width, height, passIndex, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, passIndex, -passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, -passIndex, alpha);
            x3_gifStateFlushAndCloseDirect(packet);
            BLUR_SHRINK_PASS(packet, fullWidth, fullHeight, passIndex, alpha, width, height);
        }
        break;
    case BLUR_PATTERN_HORIZONTAL:
        for (passIndex = 1; passIndex < passCount; passIndex++) {
            x3_blurBeginBlendPass(packet, alpha);
            x3_blurQueueSprite(packet, width, height, passIndex, 0, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, 0, alpha);
            x3_blurQueueSprite(packet, width, height, passIndex, 0, alpha);
            x3_blurQueueSprite(packet, width, height, -passIndex, 0, alpha);
            x3_gifStateFlushAndCloseDirect(packet);
            BLUR_SHRINK_PASS(packet, fullWidth, fullHeight, passIndex, alpha, width, height);
        }
        break;
    case BLUR_PATTERN_VERTICAL:
        for (passIndex = 1; passIndex < passCount; passIndex++) {
            x3_blurBeginBlendPass(packet, alpha);
            x3_blurQueueSprite(packet, width, height, 0, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, 0, -passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, 0, passIndex, alpha);
            x3_blurQueueSprite(packet, width, height, 0, -passIndex, alpha);
            x3_gifStateFlushAndCloseDirect(packet);
            BLUR_SHRINK_PASS(packet, fullWidth, fullHeight, passIndex, alpha, width, height);
        }
        break;
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(camera->screen.window.vector.x, camera->screen.window.vector.z,
                                                camera->screen.window.vector.y, camera->screen.window.vector.w));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, BLUR_SHRUNK_WIDTH, 0, BLUR_SHRUNK_HEIGHT));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_WORK_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(BLUR_SHRUNK_WIDTH * 16, BLUR_SHRUNK_HEIGHT * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), 0));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* Parameter block of filterScreenBlurDraw. */
typedef struct FocusBlurParams {
    s32 unusedWord00;
    u32 depth;     /* +0x04: Z of the sharp plane */
    u32 passCount; /* +0x08 */
    s32 alpha;     /* +0x0C: FIX of the final blend */
    s32 depthTest; /* +0x10: nonzero tests the destination alpha instead of the depth */
    u32 blendMode; /* +0x14 */
} FocusBlurParams;

/* Screen filter 33, SCR BLUR in the game's filter name list.
 * Marks the pixels behind the sharp plane in the alpha channel of page BLUR_DRAW_PAGE, shrinks the frame into
 * page BLUR_SPARE_PAGE, blurs it there passCount + 1 times through page BLUR_WORK_PAGE, and blends the result
 * back over the camera window where the alpha (or the depth) allows it. */
void x3_filterScreenBlurDraw(FocusBlurParams *blurParams, XglPacket *packet) {
    u32 depth;
    u32 passCount;
    int alpha;
    int depthTest;
    u32 blendMode;
    XglCamera *camera;
    u32 blurPass;
    int width;
    int height;
    int alphaSourceFix;

    depth = blurParams->depth;
    passCount = blurParams->passCount;
    alpha = blurParams->alpha;
    depthTest = blurParams->depthTest;
    blendMode = blurParams->blendMode;
    camera = x3_xglStudioSelectGetActiveCamera(0);

    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }

    if (depthTest) {
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
        x3_gifStateAddReg(GS_FBA_1, 0);
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0xFFFFFF));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), 0xFFFFFF));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), 0xFFFFFF));
        x3_gifStateAddReg(GS_FBA_1, 1);
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0xFFFFFF));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), depth));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), depth));
        x3_gifStateAddReg(GS_FBA_1, 0);
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(1, 3, 1, 0, 0, 0, 1, 1));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), 0xFFFFFF));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), 0xFFFFFF));
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_FBA_1, 0);
        x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
        x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0));
        x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_DRAW_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(266), BLUR_Y(234), 0));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
        x3_gifStateAddReg(GS_UV,
                       GS_SET_UV(camera->screen.window.vector.x * 16.0f, camera->screen.window.vector.y * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
        x3_gifStateAddReg(GS_UV,
                       GS_SET_UV(camera->screen.window.vector.z * 16.0f, camera->screen.window.vector.w * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(256), BLUR_Y(224), 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
    } else {
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        x3_gifStateReset();
        x3_gifStateAddReg(GS_TEXFLUSH, 0);
        x3_gifStateAddReg(GS_FBA_1, 0);
        x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
        x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
        x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
        x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0));
        x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_DRAW_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(266), BLUR_Y(234), 0));
        x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
        x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
        x3_gifStateAddReg(GS_UV,
                       GS_SET_UV(camera->screen.window.vector.x * 16.0f, camera->screen.window.vector.y * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
        x3_gifStateAddReg(GS_UV,
                       GS_SET_UV(camera->screen.window.vector.z * 16.0f, camera->screen.window.vector.w * 16.0f));
        x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(256), BLUR_Y(224), 0));
        x3_gifStateFlush();
        sceVif1PkCloseDirectHLCode(packet);
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_WORK_PAGE, 8, GS_PSMCT32, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(266), BLUR_Y(234), 0));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(2, 2, 0, 319, 0, 279));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);

    for (blurPass = 0; blurPass <= passCount; blurPass++) {
        if (depthTest) {
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_WORK_PAGE, 8, GS_PSMCT32, 0));
            x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_SPARE_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(330), BLUR_Y(290), 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(256 * 16, 224 * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(320), BLUR_Y(280), 0));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);

            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0));
            x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_WORK_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(320 * 16, 280 * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(256), BLUR_Y(224), 0));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        } else {
            height = 560 / (int)(blurPass + 2);
            width = 640 / (int)(blurPass + 2);
            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_WORK_PAGE, 8, GS_PSMCT32, 0));
            x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_SPARE_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 0, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(width + 10), BLUR_Y(height + 10), 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(256 * 16, 224 * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0) + width * 16, BLUR_Y(0) + height * 16, 0));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);

            sceVif1PkCnt(packet, 0);
            sceVif1PkOpenDirectHLCode(packet, 0);
            x3_gifStateReset();
            x3_gifStateAddReg(GS_TEXFLUSH, 0);
            x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_SPARE_PAGE, 8, GS_PSMCT32, 0));
            x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_WORK_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
            x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
            x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(0), BLUR_Y(0), 0));
            x3_gifStateAddReg(GS_UV, GS_SET_UV(width * 16, height * 16));
            x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_X(256), BLUR_Y(224), 0));
            x3_gifStateFlush();
            sceVif1PkCloseDirectHLCode(packet);
        }
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(camera->screen.window.vector.x, camera->screen.window.vector.z,
                                                camera->screen.window.vector.y, camera->screen.window.vector.w));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    if (depthTest) {
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 1, 0, 1, 1));
    } else {
        x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    }
    alphaSourceFix = 2;
    switch (blendMode) {
    case 0: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, alphaSourceFix, 1, alpha)); break;
    case 1: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 2, alphaSourceFix, 1, alpha)); break;
    case 2: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(2, 0, alphaSourceFix, 1, alpha)); break;
    default: x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, alphaSourceFix, 1, alpha)); break;
    }
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_SPARE_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), depth));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(256 * 16, 224 * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), depth));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

typedef struct ColorTintParams {
    u8 unmodeled_00[4];
    u8 red; /* +0x04 */
    u8 unmodeled_05[3];
    u8 green; /* +0x08 */
    u8 unmodeled_09[3];
    u8 blue; /* +0x0C */
    u8 unmodeled_0D[3];
    u8 fix; /* +0x10: FIX of ALPHA_1 */
    u8 unmodeled_11[3];
    u8 blendMode; /* +0x14 */
} ColorTintParams;

u64 __fixunssfdi(f32 value);

/* Screen filter 34, COLOR in the game's filter name list.
 * Draws a copy of the camera window tinted with the red, green and blue fields of tint into the display page. The
 * blend is picked by blendMode (0, 1, 2; other values behave as 0) and uses the fix field as its alpha. */
void x3_filterColorDraw(ColorTintParams *tint, XglPacket *packet) {
    u8 green;
    s32 blendMode;
    u8 red;
    u8 blue;
    u8 fix;
    u64 scissorLow;
    u64 scissorHigh;
    XglCamera *camera;
    XglDrawBuffers *drawBuffers;

    red = tint->red;
    green = tint->green;
    blue = tint->blue;
    fix = tint->fix;
    blendMode = tint->blendMode;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    if (x3_xglFilterShouldSkip() != 0) {
        return;
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    drawBuffers = &x3_gRenderStateBlock;
    scissorLow = __fixunssfdi(camera->screen.window.vector.x);
    scissorLow |= __fixunssfdi(camera->screen.window.vector.w) << 48;
    scissorHigh = __fixunssfdi(camera->screen.window.vector.y) << 32;
    scissorHigh |= __fixunssfdi(camera->screen.window.vector.z) << 16;
    x3_gifStateAddReg(GS_SCISSOR_1, scissorLow | scissorHigh);
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_FBA_1, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(drawBuffers->depthBase, GS_PSMZ24, 1));
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_CLAMP_1, 0);
    x3_gifStateAddReg(GS_ALPHA_1, 0);
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(drawBuffers->workBase, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(drawBuffers->drawBase << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV,
                   GS_SET_UV((int)camera->screen.window.vector.x * 16, (int)camera->screen.window.vector.y * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), 0));
    x3_gifStateAddReg(GS_UV,
                   GS_SET_UV((int)camera->screen.window.vector.z * 16, (int)camera->screen.window.vector.w * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), 0));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 0, 1));

    switch (blendMode) {
    case 0: x3_gifStateAddReg(GS_ALPHA_1, ((u64)fix << 32) | 0x64); break;
    case 1: x3_gifStateAddReg(GS_ALPHA_1, ((u64)fix << 32) | 0x68); break;
    case 2: x3_gifStateAddReg(GS_ALPHA_1, ((u64)fix << 32) | 0x62); break;
    default: x3_gifStateAddReg(GS_ALPHA_1, ((u64)fix << 32) | 0x64); break;
    }

    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(BLUR_WORK_PAGE << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(BLUR_DRAW_PAGE, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, 0x80, XGL_FLOAT_ONE_BITS));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV,
                   GS_SET_UV((int)camera->screen.window.vector.x * 16, (int)camera->screen.window.vector.y * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_LEFT_X(camera), BLUR_WINDOW_TOP_Y(camera), 0));
    x3_gifStateAddReg(GS_UV,
                   GS_SET_UV((int)camera->screen.window.vector.z * 16, (int)camera->screen.window.vector.w * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(BLUR_WINDOW_RIGHT_X(camera), BLUR_WINDOW_BOTTOM_Y(camera), 0));
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, WAVE_CELL, 0, BLUR_HEIGHT));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

#define DRAW_BUFFERS (&x3_gRenderStateBlock)

/* Parameters of WIPE (filter 31): step counts the steps taken towards phaseLimit. */
typedef struct WipeParams {
    u8 unmodeled_00;
    u8 state;
    u8 unmodeled_02[2];
    u32 phaseLimit;
    s32 drawMode;
    s32 wipeKind;
    s32 restartRequested;
    u8 unmodeled_14[44];
    s32 step;
    u8 unmodeled_44[12];
    u32 flags;
} WipeParams;

/* Sets the blend fields and the source and destination rectangles of the draw record. */
static inline void drawAreaSetWindowRect(s32 blendFix, s32 blendMode, s32 sourceX, s32 sourceY, s32 sourceW,
                                         s32 sourceH, s32 destinationX, s32 destinationY, s32 destinationW,
                                         s32 destinationH) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->blendFix = blendFix;
    drawRecord->blendMode = blendMode;
    drawRecord->sourceRect[0] = sourceX;
    drawRecord->sourceRect[1] = sourceY;
    drawRecord->sourceRect[2] = sourceW;
    drawRecord->sourceRect[3] = sourceH;
    drawRecord->destinationRect[0] = destinationX;
    drawRecord->destinationRect[1] = destinationY;
    drawRecord->destinationRect[2] = destinationW;
    drawRecord->destinationRect[3] = destinationH;
}

/* Sets the draw record of a frame: work and frame pages, block size, texturePsm/framePsm, blend fields and both
 * rectangles. */
static inline void drawAreaQueueFrame(s32 workBase, s32 frameBase, s32 textureBlockWidth, s32 frameBlockWidth,
                                      s32 texturePsm, s32 framePsm, s32 blendFix, s32 blendMode, s32 sourceX,
                                      s32 sourceY, s32 sourceW, s32 sourceH, s32 destinationX, s32 destinationY,
                                      s32 destinationW, s32 destinationH) {
    DrawEnvRecord *drawRecord;

    drawRecord = x3_drawEnvGetRecord();
    drawRecord->workBase = workBase;
    drawRecord->textureBlockWidth = textureBlockWidth;
    drawRecord->texturePsm = texturePsm;
    drawRecord->frameBase = frameBase;
    drawRecord->frameBlockWidth = frameBlockWidth;
    drawRecord->framePsm = framePsm;
    drawRecord->blendFix = blendFix;
    drawRecord->blendMode = blendMode;
    drawRecord->sourceRect[0] = sourceX;
    drawRecord->sourceRect[1] = sourceY;
    drawRecord->sourceRect[2] = sourceW;
    drawRecord->sourceRect[3] = sourceH;
    drawRecord->destinationRect[0] = destinationX;
    drawRecord->destinationRect[1] = destinationY;
    drawRecord->destinationRect[2] = destinationW;
    drawRecord->destinationRect[3] = destinationH;
}

/* Screen filter 31, WIPE in the game's filter name list.
 * One frame of a wipe transition over the draw page. State 0 sets the draw mode and moves to state 1; state 1
 * draws the wipe rectangle of wipeKind for the current step, then advances the step. A pending restart resets the
 * wipe to state 0. */
void x3_filterWipeDraw(WipeParams *wipe, s32 flag) {
    s32 *wipeStep;
    s32 *restartRequest;
    u32 drawMode;
    u32 wipeKind;
    f32 progress;
    s32 reachedEnd;

    wipeStep = &wipe->step;
    restartRequest = &wipe->restartRequested;
    drawMode = wipe->drawMode;
    wipeKind = wipe->wipeKind;
    progress = (f32)*wipeStep / (f32)wipe->phaseLimit;
    reachedEnd = *wipeStep == (s32)wipe->phaseLimit;
    x3_drawRectOnPageNoFba(DRAW_BUFFERS->drawBase, 0, 0, 512, 448);

    switch (wipe->state) {
    case 0:
        switch (drawMode) {
        case 0:
        default: x3_drawEnvSetLarge(); break;
        case 1: x3_drawEnvSetHalfDraw(); break;
        case 2:
            drawAreaQueueFrame(DRAW_BUFFERS->drawBase, DRAW_BUFFERS->unk10, 8, 8, 0, drawMode, 128, 3, 0, 0, 512, 448,
                               0, 0, 512, 224);
            x3_drawEnvGetRecord()->flags.all |= 0x8000ULL << 17;
            x3_drawEnvGetRecord()->flags.all |= 0x8000ULL << 18;
            x3_drawEnvSendRecordPacket();
            break;
        }
        wipe->state = 1;
        /* fall through */
    case 1:
        if (reachedEnd) {
            if (*restartRequest == 0) {
                wipe->flags |= 2;
            }
            break;
        }
        (*wipeStep)++;
        if (x3_xglFilterShouldSkip()) {
            break;
        }
        switch (wipeKind) {
        case 0: x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, 0, (s32)(progress * 512.0f), 448); break;
        case 1: x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, (s32)((1.0f - progress) * 512.0f), 0, 512, 448); break;
        case 2: x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, 0, 512, (s32)(progress * 448.0f)); break;
        case 3: x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, (s32)((1.0f - progress) * 448.0f), 512, 448); break;
        case 4:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, 0, (s32)(progress * 512.0f), (s32)(progress * 448.0f));
            break;
        case 5:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, (s32)((1.0f - progress) * 512.0f), 0, 512,
                              (s32)(progress * 448.0f));
            break;
        case 6:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, (s32)((1.0f - progress) * 448.0f), (s32)(progress * 512.0f),
                              448);
            break;
        case 7:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, (s32)((1.0f - progress) * 512.0f),
                              (s32)((1.0f - progress) * 448.0f), 512, 448);
            break;
        case 8:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 256 - (s32)(progress * 256.0f), 224 - (s32)(progress * 224.0f),
                              (s32)(progress * 256.0f) + 256, (s32)(progress * 224.0f) + 224);
            break;
        case 9:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 256 - (s32)(progress * 256.0f), 0, (s32)(progress * 256.0f) + 256,
                              448);
            break;
        case 10:
            x3_drawRectOnPageFba(DRAW_BUFFERS->drawBase, 0, 224 - (s32)(progress * 224.0f), 512,
                              (s32)(progress * 224.0f) + 224);
            break;
        default: wipe->flags |= 2; return;
        }

        gDrawArea.test = 0x34000ULL;
        switch (drawMode) {
        case 0:
        default:
            drawAreaSetWindowRect(128, 3, 0, 0, 512, 448, 0, 0, 512, 448);
            x3_drawEnvSendWorkDisplayArea();
            break;
        case 1:
            drawAreaSetWindowRect(128, 3, 0, 0, 256, 224, 0, 0, 512, 448);
            x3_drawEnvSendHalfDisplayArea();
            break;
        case 2:
            drawAreaQueueFrame(DRAW_BUFFERS->unk10, DRAW_BUFFERS->drawBase, 8, 8, drawMode, 0, 128, 3, 0, 0, 512, 224,
                               0, 0, 512, 448);
            x3_drawEnvGetRecord()->flags.all |= 0x8000ULL << 25;
            x3_drawEnvGetRecord()->flags.all |= 0x8000ULL << 26;
            x3_drawEnvSendRecordPacket();
            break;
        }
        gDrawArea.test = 0x30000ULL;
        break;
    }

    if (*restartRequest != 0) {
        wipe->state = 0;
        *wipeStep = 0;
        *restartRequest = 0;
        x3_filterWipeDraw(wipe, flag);
    }
}

typedef struct GradationParams {
    u8 unmodeled_00[4];
    u8 red; /* +0x04 */
    u8 unmodeled_05[3];
    u8 green; /* +0x08 */
    u8 unmodeled_09[3];
    u8 blue; /* +0x0C */
    u8 unmodeled_0d[3];
    u8 alpha; /* +0x10 */
    u8 unmodeled_11[3];
    unsigned int kind; /* +0x14: GradationKind */
    int position;      /* +0x18: progress in pixels, or the centre's x */
    int centerY;       /* +0x1C */
    int width;         /* +0x20 */
    int height;        /* +0x24 */
} GradationParams;

typedef enum GradationKind {
    GRADATION_FROM_BOTTOM,
    GRADATION_FROM_TOP,
    GRADATION_FROM_RIGHT,
    GRADATION_FROM_LEFT,
    GRADATION_CORNER_BOTTOM_LEFT,
    GRADATION_CORNER_TOP_LEFT,
    GRADATION_CORNER_BOTTOM_RIGHT,
    GRADATION_CORNER_TOP_RIGHT,
    GRADATION_ELLIPSE,
    GRADATION_RECTANGLE,
    GRADATION_KIND_COUNT
} GradationKind;

#define GRADATION_PROGRESS_MAX 0x200
#define GRADATION_ELLIPSE_STEPS 41
#define GRADATION_SIDE_STEPS 10
#define GRADATION_PRIM_GOURAUD_STRIP 0x4C

/* Starts a wipe packet in the scratchpad with an end-of-packet GIF tag. */
static inline void gradationPacketBegin(void) {
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(GIF_TAG_EOP, 0x10000000, GIF_AD, 0);
}

/* Closes the wipe packet and sends it. */
static inline void gradationPacketSend(void) {
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

#define GRADATION_VERTEX(alpha, x, y)                                                                                  \
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, alpha, XGL_FLOAT_ONE_BITS));                          \
    x3_xglPacketAppendQuad(GS_XYZF2, (long long)(((x) << 4) + 0x6FF8) | ((long long)(((y) << 4) + 0x71F7) << 16))

/* Screen filter 32, GRADATION in the game's filter name list.
 * Draws a gouraud-shaded colour gradient over the studio camera's screen: a band from an edge, a corner triangle, or
 * the colour everywhere except an ellipse or rectangle hole. */
void x3_filterGradationDraw(GradationParams *gradation) {
    int red;
    int green;
    int blue;
    int alpha;
    unsigned int kind;
    int position;
    int centerY;
    unsigned int halfWidth;
    unsigned int halfHeight;
    XglCamera *camera;
    float angle;
    float sine;
    float cosine;
    int boxLeft;
    int boxTop;
    int boxRight;
    int boxBottom;
    int screenLeft;
    int screenTop;
    int screenRight;
    int screenBottom;

    red = gradation->red;
    green = gradation->green;
    blue = gradation->blue;
    alpha = gradation->alpha;
    kind = gradation->kind;
    position = gradation->position;
    centerY = gradation->centerY;
    halfWidth = gradation->width >> 1;
    halfHeight = gradation->height >> 1;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    screenLeft = camera->screen.window.component[0];
    screenTop = camera->screen.window.component[1];
    screenRight = camera->screen.window.component[2];
    screenBottom = camera->screen.window.component[3];
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    if (alpha == 0) {
        return;
    }
    if (kind >= GRADATION_KIND_COUNT) {
        return;
    }
    if ((unsigned int)position > GRADATION_PROGRESS_MAX) {
        return;
    }

    gradationPacketBegin();
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0));
    gradationPacketSend();

    switch (kind) {
    case GRADATION_FROM_BOTTOM:
    case GRADATION_FROM_TOP:
    case GRADATION_FROM_RIGHT:
    case GRADATION_FROM_LEFT: {
        int left;
        int top;
        int right;
        int bottom;
        int alphaTopLeft;
        int alphaBottomLeft;
        int alphaTopRight;
        int alphaBottomRight;

        switch (kind) {
        case GRADATION_FROM_BOTTOM:
            left = screenLeft;
            top = screenTop + position;
            right = screenRight;
            bottom = screenBottom;
            alphaTopLeft = alphaTopRight = 0;
            alphaBottomLeft = alphaBottomRight = alpha;
            break;
        case GRADATION_FROM_TOP:
            left = screenLeft;
            top = screenTop;
            right = screenRight;
            bottom = screenBottom - position;
            alphaTopLeft = alphaTopRight = alpha;
            alphaBottomLeft = alphaBottomRight = 0;
            break;
        case GRADATION_FROM_RIGHT:
            left = screenLeft + position;
            top = screenTop;
            right = screenRight;
            bottom = screenBottom;
            alphaTopLeft = alphaBottomLeft = 0;
            alphaTopRight = alphaBottomRight = alpha;
            break;
        case GRADATION_FROM_LEFT:
            left = screenLeft;
            top = screenTop;
            right = screenRight - position;
            bottom = screenBottom;
            alphaTopLeft = alphaBottomLeft = alpha;
            alphaTopRight = alphaBottomRight = 0;
            break;
        default:
            left = top = right = bottom = alphaTopLeft = alphaBottomLeft = alphaTopRight = alphaBottomRight = 0;
            break;
        }
        gradationPacketBegin();
        x3_xglPacketAppendQuad(GS_PRIM, GRADATION_PRIM_GOURAUD_STRIP);
        GRADATION_VERTEX(alphaTopLeft, left, top);
        GRADATION_VERTEX(alphaTopRight, right, top);
        GRADATION_VERTEX(alphaBottomLeft, left, bottom);
        GRADATION_VERTEX(alphaBottomRight, right, bottom);
        gradationPacketSend();
        break;
    }
    case GRADATION_CORNER_BOTTOM_LEFT:
    case GRADATION_CORNER_TOP_LEFT:
    case GRADATION_CORNER_BOTTOM_RIGHT:
    case GRADATION_CORNER_TOP_RIGHT: {
        int cornerX;
        int cornerY;
        int secondX;
        int secondY;
        int thirdX;
        int thirdY;
        int cornerAlpha;
        int farAlpha;
        int sideWidth;
        int sideHeight;

        sideWidth = (position - 0x100) << 1;
        sideHeight = (float)sideWidth * 0.875f;
        cornerAlpha = alpha;
        farAlpha = 0;
        switch (kind) {
        case GRADATION_CORNER_BOTTOM_LEFT:
            cornerX = screenLeft;
            cornerY = screenBottom;
            secondX = screenLeft;
            secondY = screenTop + sideHeight;
            thirdX = screenRight - sideWidth;
            thirdY = screenBottom;
            break;
        case GRADATION_CORNER_TOP_LEFT:
            cornerX = screenLeft;
            cornerY = screenTop;
            secondX = screenRight - sideWidth;
            secondY = screenTop;
            thirdX = screenLeft;
            thirdY = screenBottom - sideHeight;
            break;
        case GRADATION_CORNER_BOTTOM_RIGHT:
            cornerX = screenRight;
            cornerY = screenBottom;
            secondX = screenLeft + sideWidth;
            secondY = screenBottom;
            thirdX = screenRight;
            thirdY = screenTop + sideHeight;
            break;
        case GRADATION_CORNER_TOP_RIGHT:
            cornerX = screenRight;
            cornerY = screenTop;
            secondX = screenRight;
            secondY = screenBottom - sideHeight;
            thirdX = screenLeft + sideWidth;
            thirdY = screenTop;
            break;
        default: cornerX = cornerY = secondX = secondY = thirdX = thirdY = cornerAlpha = 0; break;
        }
        gradationPacketBegin();
        x3_xglPacketAppendQuad(GS_PRIM, GRADATION_PRIM_GOURAUD_STRIP);
        GRADATION_VERTEX(cornerAlpha, cornerX, cornerY);
        GRADATION_VERTEX(farAlpha, secondX, secondY);
        GRADATION_VERTEX(farAlpha, thirdX, thirdY);
        gradationPacketSend();
        break;
    }
    case GRADATION_ELLIPSE: {
        int ellipseX;
        int ellipseY;
        int side;
        int step;
        int sideStep;
        int edgeX;
        int edgeY;
        int screenWidth;
        int screenHeight;

        gradationPacketBegin();
        x3_xglPacketAppendQuad(GS_PRIM, GRADATION_PRIM_GOURAUD_STRIP);
        sideStep = GRADATION_SIDE_STEPS / 2;
        side = 0;
        for (step = 0; step < GRADATION_ELLIPSE_STEPS; step++) {
            screenWidth = screenRight - screenLeft;
            screenHeight = screenBottom - screenTop;
            angle = (float)step * 0.1570796f;
            sine = x3_xglSin(angle);
            cosine = x3_xglCos(angle);
            ellipseX = (int)((float)halfWidth * cosine) + position;
            ellipseY = (int)((float)halfHeight * -sine) + centerY;
            if (sideStep >= GRADATION_SIDE_STEPS) {
                sideStep = 0;
                side++;
            }
            /* The outer vertex walks the screen's edge: right side up, top, left side down, bottom, right side again.
             */
            switch (side) {
            case 0:
            case 4:
                edgeX = screenRight;
                edgeY = (float)screenBottom - (float)screenHeight * ((float)sideStep / 10.0f);
                break;
            case 1:
                edgeX = (float)screenRight - (float)screenWidth * ((float)sideStep / 10.0f);
                edgeY = screenTop;
                break;
            case 2:
                edgeX = screenLeft;
                edgeY = (float)screenTop + (float)screenHeight * ((float)sideStep / 10.0f);
                break;
            case 3:
                edgeX = (float)screenLeft + (float)screenWidth * ((float)sideStep / 10.0f);
                edgeY = screenBottom;
                break;
            default: edgeX = edgeY = 0; break;
            }
            sideStep++;
            GRADATION_VERTEX(0, ellipseX, ellipseY);
            GRADATION_VERTEX(alpha, edgeX, edgeY);
        }
        gradationPacketSend();
        break;
    }
    case GRADATION_RECTANGLE:
        boxLeft = position - halfWidth;
        boxTop = centerY - halfHeight;
        boxRight = position + halfWidth;
        boxBottom = centerY + halfHeight;
        gradationPacketBegin();
        x3_xglPacketAppendQuad(GS_PRIM, GRADATION_PRIM_GOURAUD_STRIP);
        GRADATION_VERTEX(alpha, screenLeft, screenTop);
        GRADATION_VERTEX(0, boxLeft, boxTop);
        GRADATION_VERTEX(alpha, screenRight, screenTop);
        GRADATION_VERTEX(0, boxRight, boxTop);
        GRADATION_VERTEX(alpha, screenRight, screenBottom);
        GRADATION_VERTEX(0, boxRight, boxBottom);
        GRADATION_VERTEX(alpha, screenLeft, screenBottom);
        GRADATION_VERTEX(0, boxLeft, boxBottom);
        GRADATION_VERTEX(alpha, screenLeft, screenTop);
        GRADATION_VERTEX(0, boxLeft, boxTop);
        gradationPacketSend();
        break;
    }
}

typedef struct FadeColor {
    u8 unmodeled_00[4];
    int red;   /* +0x04 */
    int green; /* +0x08 */
    int blue;  /* +0x0C */
    int alpha; /* +0x10 */
    int unmodeled_14[16];
} FadeColor;

/* Screen filter 36, PLANE in the game's filter name list.
 * Draws one full-screen sprite of colour (red, green, blue, alpha) for the fade. */
void x3_filterPlaneDraw(FadeColor *color, int packet) {
    u8 red = (u8)color->red;
    u8 green = (u8)color->green;
    u8 blue = (u8)color->blue;
    u8 alpha = (u8)color->alpha;
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, GS_PSMZ24, 1));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alpha));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(red, green, blue, 0, XGL_FLOAT_ONE_BITS));
    x3_xglPacketAppendQuad(GS_PRIM, GS_PRIM_SPRITE_ABE);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x71F76FF8);
    x3_xglPacketAppendQuad(GS_XYZF2, 0x8DF78FF8);
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

typedef struct FadeClock {
    int frame; /* +0x00 */
    int unmodeled_04[3];
    union {
        unsigned int word; /* +0x10 */
        struct {
            unsigned int state : 4;
            unsigned int paused : 1;
            unsigned int unmodeled_bits : 27;
        } bits;
    } flags;
} FadeClock;

typedef struct FadeRecord {
    int unmodeled_00;
    unsigned int length; /* +0x04 */
    int red;             /* +0x08 */
    int green;           /* +0x0C */
    int blue;            /* +0x10 */
    int alpha;           /* +0x14 */
    int mode;            /* +0x18 */
    int unmodeled_1C[9];
    FadeClock clock; /* +0x40 */
} FadeRecord;

void x3_xglRenderGlobalFadeValueSet(unsigned int color);

/* Screen filter 35, GLOBAL FADE (also 39 PREV FADE and 40 POST FADE) in the game's filter name list.
 * Advances a fade: modes 0 and 1 set the global fade colour; modes 2 to 5 draw a full-screen sprite. */
void x3_filterFadeDraw(FadeRecord *fade, int packet) {
    FadeClock *clock = &fade->clock;
    int frame = clock->frame;
    unsigned int length = fade->length;
    int paused = fade->clock.flags.bits.paused;
    int finished = frame == length;
    int mode = fade->mode;
    int red = (u8)fade->red;
    int green = (u8)fade->green;
    int blue = (u8)fade->blue;
    int alpha = (u8)fade->alpha;
    FadeColor sprite;
    unsigned int color;

    switch (mode) {
    case 0:
    case 1: {
        unsigned int alphaRed;
        unsigned int greenBlue;

        if (mode == 1) {
            alpha = alpha * ((float)frame / length);
        } else {
            alpha = alpha * (1.0f - (float)frame / length);
        }
        alphaRed = (alpha << 24) | red;
        greenBlue = (green << 8) | (blue << 16);
        color = alphaRed | greenBlue;
        if (finished) {
            x3_xglRenderGlobalFadeValueSet(color);
            fade->clock.flags.word |= 2;
        } else {
            x3_xglRenderGlobalFadeValueSet(color);
            if (!paused) {
                clock->frame++;
            }
        }
        break;
    }
    case 2:
    case 3:
    case 4:
    case 5:
        if (mode == 3 || mode == 5) {
            alpha = alpha * ((float)frame / length);
        } else {
            alpha = alpha * (1.0f - (float)frame / length);
        }
        sprite.red = red;
        sprite.green = green;
        sprite.blue = blue;
        sprite.alpha = alpha;
        x3_filterPlaneDraw(&sprite, packet);
        if (finished) {
            if (mode == 2 || mode == 4) {
                fade->clock.flags.word |= 2;
            }
        } else {
            if (!paused) {
                clock->frame++;
            }
        }
        break;
    }
}

typedef struct ScreenEffectArgs {
    u8 unmodeled_00[4];
    int pageOffset;  /* +0x04 */
    int blendSource; /* +0x08 */
    int wholeFrame;  /* +0x0C */
} ScreenEffectArgs;

typedef struct DrawOffset {
    s32 x;
    s32 y;
} DrawOffset;

#define DRAW_TEST_ZALWAYS 0x30000
#define DRAW_TEST_ZGEQUAL 0x50000

#define SCREEN_HEIGHT 448
#define HALF_WIDTH 256
#define HALF_HEIGHT 224
#define BLUR_COPIES 4
#define BLUR_STEP 3

/* Sets the blend fields and the source and destination rectangles of the draw record. */
static inline void drawEnvPush(s32 blendFix, s32 blendMode, s32 sourceX, s32 sourceY, s32 sourceW, s32 sourceH,
                               s32 destX, s32 destY, s32 destW, s32 destH) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->blendFix = blendFix;
    record->blendMode = blendMode;
    record->sourceRect[0] = sourceX;
    record->sourceRect[1] = sourceY;
    record->sourceRect[2] = sourceW;
    record->sourceRect[3] = sourceH;
    record->destinationRect[0] = destX;
    record->destinationRect[1] = destY;
    record->destinationRect[2] = destW;
    record->destinationRect[3] = destH;
}

/* Pushes a half-size destination window and then sends the area drawEnvSendWorkFrameArea. */
static inline void drawEnvShrink(void) {
    drawEnvPush(128, 3, 0, 0, WAVE_CELL, SCREEN_HEIGHT, 0, 0, HALF_WIDTH, HALF_HEIGHT);
    x3_drawEnvSendWorkFrameArea();
}

/* Screen filter 37, DOF2 in the game's filter name list.
 * Blurs the large page: four offset copies blended on top, then one full-frame blend. */
void x3_filterDof2Draw(ScreenEffectArgs *effect) {
    s32 pageOffset = effect->pageOffset;
    s32 blurAlpha = effect->blendSource >> 2;
    s32 wholeFrame = effect->wholeFrame;
    s32 i;
    s32 offsetX;
    s32 offsetY;

    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_xglPacketSendFixedHeader();
    x3_drawEnvSetLarge();
    if (wholeFrame) {
        x3_drawRectOnPageNoFba(x3_gRenderStateBlock.drawBase, 0, 0, WAVE_CELL, SCREEN_HEIGHT);
        x3_drawRectOnPageDepth(x3_gRenderStateBlock.drawBase, pageOffset, 0, 0, WAVE_CELL, SCREEN_HEIGHT);
    }
    drawEnvShrink();
    {
        DrawOffset offsets[BLUR_COPIES] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

        for (i = 0; i < BLUR_COPIES; i++) {
            offsetX = offsets[i].x * BLUR_STEP;
            offsetY = offsets[i].y * BLUR_STEP;
            drawEnvPush(blurAlpha, 0, 0, 0, HALF_WIDTH, HALF_HEIGHT, offsetX, offsetY, offsetX + WAVE_CELL,
                        offsetY + SCREEN_HEIGHT);
            x3_drawEnvSendFrameWorkInsetArea();
            drawEnvShrink();
        }
    }
    x3_drawEnvSetCameraScissor();
    if (wholeFrame) {
        gDrawArea.test = DRAW_TEST_ZALWAYS;
    } else {
        gDrawArea.test = DRAW_TEST_ZGEQUAL;
        gDrawArea.flags.pageOffset = pageOffset;
    }
    drawEnvPush(128, 3, 0, 0, WAVE_CELL, SCREEN_HEIGHT, 0, 0, WAVE_CELL, SCREEN_HEIGHT);
    x3_drawEnvSendWorkDisplayArea();
    gDrawArea.test = DRAW_TEST_ZALWAYS;
}

typedef signed char s8;

#define DRAW_ENV_FLAG(bit) ((u64)1 << (bit))

typedef struct DissolveCell {
    s8 speed; /* 0: no bubble */
    s8 alpha;
} DissolveCell;

#define DISSOLVE_ROWS 36
#define DISSOLVE_COLUMNS 19
#define DISSOLVE_ROW_STEP 31
#define DISSOLVE_COLUMN_STEP 27

#define DISSOLVE_TOP (-304)
#define DISSOLVE_RADIUS 17.0f
#define DISSOLVE_CORNERS 7
#define DISSOLVE_CORNER_ANGLE 1.0471973f /* 60 degrees */
#define DISSOLVE_FADE_FRAMES 5

static DissolveCell gXglDissolveCells[DISSOLVE_ROWS * DISSOLVE_COLUMNS];

typedef enum DissolvePhase { DISSOLVE_START = 1, DISSOLVE_CAPTURE, DISSOLVE_RUN, DISSOLVE_DONE } DissolvePhase;

typedef struct DissolveEffect {
    u8 unmodeled_00;
    u8 phase; /* +0x01: DissolvePhase */
    u8 unmodeled_02[0x3E];
    f32 row;         /* +0x40: the row the edge has reached */
    f32 previousRow; /* +0x44 */
    s32 fadeCounter; /* +0x48 */
    s32 isCapturing; /* +0x4C */
    union {
        u32 word;
        struct {
            u32 unmodeled0 : 1;
            u32 isFinished : 1;
            u32 unmodeled2 : 2;
            u32 isPaused : 1;
        } bits;
    } flags; /* +0x50 */
} DissolveEffect;

#define DISSOLVE_FLAG_FINISHED 2

s32 xglRandomNext(void);

/* Sets the draw record for a page copy: work and frame pages with widths and formats, blend fields and rectangles. */
static inline void drawEnvCopyPage(s32 workBase, s32 workWidth, s32 workFormat, s32 frameBase, s32 frameWidth,
                                   s32 frameFormat, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                                   s32 sourceBottom, s32 left, s32 top, s32 right, s32 bottom, s32 blendFix) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->workBase = workBase;
    record->textureBlockWidth = workWidth;
    record->texturePsm = workFormat;
    record->frameBase = frameBase;
    record->frameBlockWidth = frameWidth;
    record->framePsm = frameFormat;
    record->blendMode = blendMode;
    record->blendFix = blendFix;
    record->sourceRect[0] = sourceLeft;
    record->sourceRect[1] = sourceTop;
    record->sourceRect[2] = sourceRight;
    record->sourceRect[3] = sourceBottom;
    record->destinationRect[0] = left;
    record->destinationRect[1] = top;
    record->destinationRect[2] = right;
    record->destinationRect[3] = bottom;
}

/* As drawEnvCopyPage, plus the colour (red, green, blue) and draw flag 48. */
static inline void drawEnvCopyPageTinted(s32 workBase, s32 workWidth, s32 workFormat, s32 frameBase, s32 frameWidth,
                                         s32 frameFormat, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                                         s32 sourceBottom, s32 left, s32 top, s32 right, s32 bottom, s32 red, s32 green,
                                         s32 blue, s32 blendFix) {
    DrawEnvRecord *record = x3_drawEnvGetRecord();

    record->workBase = workBase;
    record->textureBlockWidth = workWidth;
    record->texturePsm = workFormat;
    record->frameBase = frameBase;
    record->frameBlockWidth = frameWidth;
    record->framePsm = frameFormat;
    record->blendMode = blendMode;
    record->red = red;
    record->green = green;
    record->blue = blue;
    record->blendFix = blendFix;
    record->sourceRect[0] = sourceLeft;
    record->sourceRect[1] = sourceTop;
    record->sourceRect[2] = sourceRight;
    record->sourceRect[3] = sourceBottom;
    record->destinationRect[0] = left;
    record->destinationRect[1] = top;
    record->destinationRect[2] = right;
    record->destinationRect[3] = bottom;
    record->flags.all |= DRAW_ENV_FLAG(48);
}

/* Sets flag bit "bit" (DRAW_ENV_FLAG) of the draw record. */
static inline void drawEnvSetFlag(s32 bit) {
    x3_drawEnvGetRecord()->flags.all |= DRAW_ENV_FLAG(bit);
}

/* Starts a dissolve packet in the scratchpad with a GIF tag. */
static inline void dissolvePacketBegin(void) {
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, GIF_AD, 0);
}

/* Closes the dissolve packet and sends it. */
static inline void dissolvePacketSend(void) {
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

#define DISSOLVE_GREY(alpha) GS_SET_RGBAQ(0x80, 0x80, 0x80, alpha, XGL_FLOAT_ONE_BITS)
#define DISSOLVE_X(x) (((x) << 4) + 0x6FF8)
#define DISSOLVE_Y(y) (((y) << 4) + 0x71F7)
#define DISSOLVE_XYZ(x, y) GS_SET_XYZ(DISSOLVE_X(x), DISSOLVE_Y(y), 0)
#define DISSOLVE_EDGE_VERTEX(alpha, x, y)                                                                              \
    x3_xglPacketAppendQuad(1, DISSOLVE_GREY(alpha));                                                                      \
    x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(x, y));
#define DISSOLVE_MAP_POINT                                                                                             \
    if (pointX < 0) {                                                                                                  \
        texU = (-pointX) << 4;                                                                                         \
    } else if (pointX > WAVE_CELL) {                                                                                   \
        texU = (WAVE_CELL - pointX % WAVE_CELL) << 4;                                                                  \
    } else {                                                                                                           \
        texU = pointX << 4;                                                                                            \
    }                                                                                                                  \
    vertexX = pointX << 4;                                                                                             \
    if (pointY < 0) {                                                                                                  \
        texV = (s32)((f32)((-pointY) << 4) * 0.5f);                                                                    \
        vertexY = pointY << 4;                                                                                         \
    } else if (pointY > SCREEN_HEIGHT) {                                                                               \
        texV = (s32)((f32)((SCREEN_HEIGHT - pointY % SCREEN_HEIGHT) << 4) * 0.5f);                                     \
        vertexY = pointY << 4;                                                                                         \
    } else {                                                                                                           \
        vertexY = pointY << 4;                                                                                         \
        texV = (s32)((f32)vertexY * 0.5f);                                                                             \
    }

/* Screen filter 41, CUT IN in the game's filter name list.
 * Advances the dissolve: captures the frame, sweeps the edge row down and draws the bubble cells. */
void x3_filterCutInDraw(DissolveEffect *effect) {
    s32 tintRed = 0x80;
    s32 tintGreen = 0xC8;
    s32 tintBlue = 0xC2;
    s32 isPaused;
    f32 *rowPos;
    f32 *previousRowPos;
    s32 *fadeFrames;
    s32 *capturing;
    s32 cellX;
    s32 j;
    s32 k;
    s32 cellAlpha;
    s32 cellY;
    s32 edge;
    s32 rowCount;
    s32 i;
    s32 shade;
    s32 texU;
    s32 texV;
    s32 vertexX;
    s32 vertexY;
    s32 pointX;
    s32 pointY;
    f32 angle;

    rowPos = &effect->row;
    isPaused = effect->flags.bits.isPaused;
    previousRowPos = &effect->previousRow;
    fadeFrames = &effect->fadeCounter;
    capturing = &effect->isCapturing;

    switch (effect->phase) {
    case DISSOLVE_START:
        *rowPos = 0.0f;
        memset(gXglDissolveCells, 0, sizeof(gXglDissolveCells));
        *fadeFrames = DISSOLVE_FADE_FRAMES;
        *capturing = 1;
        effect->phase = DISSOLVE_CAPTURE;
        drawEnvCopyPage(x3_gRenderStateBlock.drawBase, 8, 0, x3_gRenderStateBlock.unk10, 8, 2, 3, 0, 0, WAVE_CELL,
                        SCREEN_HEIGHT, 0, 0, WAVE_CELL, HALF_HEIGHT, 0x80);
        drawEnvSetFlag(32);
        drawEnvSetFlag(33);
        x3_drawEnvSendRecordPacket();
        break;
    case DISSOLVE_CAPTURE:
        if (!isPaused) {
            if (--*fadeFrames == 0) {
                *capturing = 0;
                effect->phase = DISSOLVE_RUN;
            }
        }
        break;
    case DISSOLVE_RUN: break;
    case DISSOLVE_DONE: effect->flags.word |= DISSOLVE_FLAG_FINISHED; return;
    }
    if (x3_xglFilterShouldSkip()) {
        return;
    }
    x3_drawRectOnPageFba(x3_gRenderStateBlock.drawBase, 0, 0, WAVE_CELL, SCREEN_HEIGHT);
    if (*capturing) {
        edge = (s32)*previousRowPos * DISSOLVE_ROW_STEP + 16;
    } else {
        edge = (s32)*rowPos * DISSOLVE_ROW_STEP + 16;
    }
    {
        s32 upperLeft = edge - 397;
        s32 upperRight = edge - 304;
        s32 lowerLeft = edge - 93;

        dissolvePacketBegin();
        x3_xglPacketAppendQuad(0x3F, 0);
        x3_xglPacketAppendQuad(0x4A, 0);
        x3_xglPacketAppendQuad(8, 0);
        x3_xglPacketAppendQuad(0x4E, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, 0x31, 1));
        x3_xglPacketAppendQuad(0x47, 0x30000);
        x3_xglPacketAppendQuad(6, GS_SET_TEX0(x3_gRenderStateBlock.unk10 * 32, 8, 2, 9, 9, 0, 0, 0, 0, 0, 0, 0));
        x3_xglPacketAppendQuad(0x14, 0x60);
        x3_xglPacketAppendQuad(0x4C, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFFFFFF));
        x3_xglPacketAppendQuad(0x42, GS_SET_ALPHA(0, 2, 0, 2, 0x80));
        x3_xglPacketAppendQuad(0, 0x14C);
        DISSOLVE_EDGE_VERTEX(0, upperLeft, 0)
        DISSOLVE_EDGE_VERTEX(0x80, upperRight, 0)
        DISSOLVE_EDGE_VERTEX(0, lowerLeft, 513)
        DISSOLVE_EDGE_VERTEX(0x80, edge, 513)
        if (lowerLeft > 0) {
            x3_xglPacketAppendQuad(0, 0x14C);
            x3_xglPacketAppendQuad(1, DISSOLVE_GREY(0));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(upperLeft, 0));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(0, SCREEN_HEIGHT));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(lowerLeft, 513));
        }
        if (upperLeft > 0) {
            x3_xglPacketAppendQuad(0, 0x14C);
            x3_xglPacketAppendQuad(1, DISSOLVE_GREY(0));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(0, 0));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(upperLeft, 0));
            x3_xglPacketAppendQuad(4, DISSOLVE_XYZ(0, 513));
        }
        dissolvePacketSend();
    }
    shade = 128 - (DISSOLVE_FADE_FRAMES - *fadeFrames) * 10;
    drawEnvCopyPageTinted(x3_gRenderStateBlock.unk10, 8, 2, x3_gRenderStateBlock.drawBase, 8, 0, 4, 0, 0, WAVE_CELL,
                          HALF_HEIGHT, 0, 0, WAVE_CELL, SCREEN_HEIGHT, shade, shade, shade, 0);
    drawEnvSetFlag(40);
    drawEnvSetFlag(41);
    x3_drawEnvSendRecordPacket();

    if (*capturing == 0 && !isPaused) {
        rowCount = (s32)*rowPos - (s32)*previousRowPos;
        for (j = 0; j < DISSOLVE_COLUMNS; j++) {
            s32 step;

            gXglDissolveCells[(s32)*rowPos * DISSOLVE_COLUMNS + j].alpha = 127;
            gXglDissolveCells[(s32)*rowPos * DISSOLVE_COLUMNS + j].speed = xglRandomNext() % 56 + 32;
            for (step = 1; step < rowCount; step++) {
                gXglDissolveCells[((s32)*previousRowPos + step) * DISSOLVE_COLUMNS + j].alpha = 95;
                gXglDissolveCells[((s32)*previousRowPos + step) * DISSOLVE_COLUMNS + j].speed =
                    xglRandomNext() % 56 + 32;
            }
        }
    }
    for (j = 0; j < DISSOLVE_ROWS; j++) {
        cellX = j * DISSOLVE_ROW_STEP + DISSOLVE_TOP;
        dissolvePacketBegin();
        for (k = 0; k < DISSOLVE_COLUMNS; k++) {
            cellX += WAVE_COLUMNS;
            cellY = k * DISSOLVE_COLUMN_STEP;
            cellAlpha = gXglDissolveCells[j * DISSOLVE_COLUMNS + k].alpha;
            if (gXglDissolveCells[j * DISSOLVE_COLUMNS + k].speed != 0) {
                if (*capturing != 0 || isPaused) {
                    cellAlpha += gXglDissolveCells[j * DISSOLVE_COLUMNS + k].speed;
                }
                if (cellAlpha <= 0) {
                    gXglDissolveCells[j * DISSOLVE_COLUMNS + k].alpha -=
                        gXglDissolveCells[j * DISSOLVE_COLUMNS + k].speed;
                    gXglDissolveCells[j * DISSOLVE_COLUMNS + k].speed = 0;
                } else {
                    pointX = cellX;
                    pointY = cellY;
                    DISSOLVE_MAP_POINT(
                        (void (*)(long long highDoubleword, long long lowDoubleword))x3_xglPacketAppendQuad)(
                        0x42, GS_SET_ALPHA(0, 1, 2, 1, cellAlpha));
                    x3_xglPacketAppendQuad(1, DISSOLVE_GREY(0x80));
                    x3_xglPacketAppendQuad(0, 0x15D);
                    x3_xglPacketAppendQuad(3, GS_SET_UV(texU, texV));
                    x3_xglPacketAppendQuad(4, GS_SET_XYZ(vertexX + 0x6FF8, vertexY + 0x71F7, 0xFFFFFF));
                    for (i = 0; i < DISSOLVE_CORNERS; i++) {
                        angle = (f32)i;
                        angle *= DISSOLVE_CORNER_ANGLE;
                        pointX = (s32)(x3_xglSin(angle) * DISSOLVE_RADIUS);
                        pointY = (s32)(x3_xglCos(angle) * DISSOLVE_RADIUS);
                        pointX += cellX;
                        pointY += cellY;
                        DISSOLVE_MAP_POINT(
                            (void (*)(long long highDoubleword, long long lowDoubleword))x3_xglPacketAppendQuad)(
                            3, GS_SET_UV(texU, texV));
                        x3_xglPacketAppendQuad(4, GS_SET_XYZ(vertexX + 0x6FF8, vertexY + 0x71F7, 0xFFFFFF));
                    }
                    pointX = cellX;
                    pointY = cellY;
                    x3_xglPacketAppendQuad(0x42, GS_SET_ALPHA(0, 1, 2, 1, cellAlpha / 2));
                    x3_xglPacketAppendQuad(1, GS_SET_RGBAQ(tintRed, tintGreen, tintBlue, 0x80, XGL_FLOAT_ONE_BITS));
                    x3_xglPacketAppendQuad(0, 0x14D);
                    x3_xglPacketAppendQuad(4, GS_SET_XYZ(DISSOLVE_X(pointX), DISSOLVE_Y(pointY), 0xFFFFFF));
                    for (i = 0; i < DISSOLVE_CORNERS; i++) {
                        angle = (f32)i;
                        angle *= DISSOLVE_CORNER_ANGLE;
                        pointX = (s32)(x3_xglSin(angle) * DISSOLVE_RADIUS);
                        pointY = (s32)(x3_xglCos(angle) * DISSOLVE_RADIUS);
                        pointX += cellX;
                        pointY += cellY;
                        x3_xglPacketAppendQuad(4, GS_SET_XYZ(DISSOLVE_X(pointX), DISSOLVE_Y(pointY), 0xFFFFFF));
                    }
                    if (*capturing == 0 && !isPaused) {
                        gXglDissolveCells[j * DISSOLVE_COLUMNS + k].alpha -=
                            gXglDissolveCells[j * DISSOLVE_COLUMNS + k].speed;
                    }
                }
            }
        }
        dissolvePacketSend();
    }
    if (*capturing == 0 && !isPaused) {
        *previousRowPos = *rowPos;
        *rowPos += 4.0f;
    }
    if (*rowPos >= 36.0f) {
        effect->phase = DISSOLVE_DONE;
    }
}

/* Screen filter 42, TEST in the game's filter name list. */
void x3_filterTestDraw(void) {}

/* Screen filter 43, TEST2 in the game's filter name list. */
void x3_filterTest2Draw(void) {}

extern PadRecord x3_PadData[];

void x3_slotPauseCrossFade(s32 enableFlag);
void x3_filterCrossFadeStart(s32 sendParams);

/* The packet words are copied to the scratchpad. The empty do/while is a scheduling barrier between the copies and
   the sends: without it the emitted order changes (kept: it decides the emitted order). */
#define SCRATCHPAD_ORDER_BARRIER()                                                                                     \
    do {                                                                                                               \
    } while (0)

/* Screen filter 44, TEST3 in the game's filter name list.
 * Copies the 14 words of sendParams to the scratchpad, then sends the stored command 0x0A pairs by pad button:
   held 0x10 calls slotPauseCrossFade (pause the cross fade); pressed 4 starts a CROSS FADE with (30, 2), pressed 1 with
 (30, 3). */
void x3_filterTest3Draw(u32 *sendParams) {
    u32 packetWord1;
    u32 packetWord2;
    u32 packetWord3;
    u32 packetWord4;
    u32 packetWord5;
    u32 packetWord6;
    u32 packetWord7;
    u32 packetWord8;
    u32 packetWord9;
    u32 packetWord10;
    u32 packetWord11;
    u32 packetWord12;
    u32 packetWord13;
    u32 packetWord14;
    u16 held;
    u16 pressed;
    packetWord1 = sendParams[1];
    packetWord2 = sendParams[2];
    packetWord3 = sendParams[3];
    packetWord4 = sendParams[4];
    packetWord5 = sendParams[5];
    packetWord6 = sendParams[6];
    packetWord7 = sendParams[7];
    packetWord8 = sendParams[8];
    packetWord9 = sendParams[9];
    packetWord10 = sendParams[10];
    packetWord11 = sendParams[11];
    packetWord12 = sendParams[12];
    packetWord13 = sendParams[13];
    packetWord14 = sendParams[14];
    SCRATCHPAD_ORDER_BARRIER();
    SCRATCHPAD_WORD(0) = packetWord1;
    SCRATCHPAD_WORD(1) = packetWord2;
    SCRATCHPAD_WORD(2) = packetWord3;
    SCRATCHPAD_WORD(3) = packetWord4;
    SCRATCHPAD_WORD(4) = packetWord5;
    SCRATCHPAD_WORD(5) = packetWord6;
    SCRATCHPAD_WORD(6) = packetWord7;
    SCRATCHPAD_WORD(7) = packetWord8;
    SCRATCHPAD_WORD(8) = packetWord9;
    SCRATCHPAD_WORD(9) = packetWord10;
    SCRATCHPAD_WORD(10) = packetWord11;
    SCRATCHPAD_WORD(11) = packetWord12;
    SCRATCHPAD_WORD(12) = packetWord13;
    SCRATCHPAD_WORD(13) = packetWord14;

    held = x3_PadData[0].held;
    x3_slotPauseCrossFade(held & 0x10);
    pressed = x3_PadData[0].pressed;
    if (pressed & 4) {
        s32 firstCommand[2] = {30, 2};

        x3_filterCrossFadeStart((s32)firstCommand);
    }
    pressed = x3_PadData[0].pressed;
    if (pressed & 1) {
        s32 secondCommand[2] = {30, 3};

        x3_filterCrossFadeStart((s32)secondCommand);
    }
}

void x3_filterCutInStart(void);
s32 x3_filterCutInIdle(void);

/* Screen filter 45, TEST4 in the game's filter name list.
 * Copies the 9 words of sendParams to the scratchpad; pressed 0x80 starts CUT IN (filterCutInStart) and held 0x10 tests
   whether CUT IN is outside its capture state (filterCutInIdle). */
void x3_filterTest4Draw(u32 *sendParams) {
    u32 packetWord1;
    u32 packetWord2;
    u32 packetWord3;
    u32 packetWord4;
    u32 packetWord5;
    u32 packetWord6;
    u32 packetWord7;
    u32 packetWord8;
    u32 packetWord9;
    packetWord1 = sendParams[1];
    packetWord2 = sendParams[2];
    packetWord3 = sendParams[3];
    packetWord4 = sendParams[4];
    packetWord5 = sendParams[5];
    packetWord6 = sendParams[6];
    packetWord7 = sendParams[7];
    packetWord8 = sendParams[8];
    packetWord9 = sendParams[9];
    SCRATCHPAD_ORDER_BARRIER();
    SCRATCHPAD_WORD(0) = packetWord1;
    SCRATCHPAD_WORD(1) = packetWord2;
    SCRATCHPAD_WORD(2) = packetWord3;
    SCRATCHPAD_WORD(3) = packetWord4;
    SCRATCHPAD_WORD(4) = packetWord5;
    SCRATCHPAD_WORD(5) = packetWord6;
    SCRATCHPAD_WORD(6) = packetWord7;
    SCRATCHPAD_WORD(7) = packetWord8;
    SCRATCHPAD_WORD(8) = packetWord9;

    if (x3_PadData[0].pressed & 0x80) {
        x3_filterCutInStart();
    }

    if (x3_PadData[0].held & 0x10) {
        x3_filterCutInIdle();
    }
}

/* Screen filter 46, TEST5 in the game's filter name list.
 * Sets the draw environment to a 256x224 window at the origin with a 256x224 clip and a 512x448 draw size, then
   calls drawEnvSendHalfDisplayArea. */
void x3_filterTest5Draw(void) {
    DrawEnvRecord *drawArea;

    drawArea = x3_drawEnvGetRecord();
    drawArea->sourceRect[1] = drawArea->sourceRect[0] = 0;
    drawArea->sourceRect[2] = 0x100;
    drawArea->sourceRect[3] = 0xE0;
    drawArea->blendFix = 0x80;
    drawArea->blendMode = 3;
    drawArea->destinationRect[0] = 0x100;
    drawArea->destinationRect[1] = 0xE0;
    drawArea->destinationRect[2] = 0x200;
    drawArea->destinationRect[3] = 0x1C0;
    x3_drawEnvSendHalfDisplayArea();
}

/* Screen filter 47, TEST6 in the game's filter name list.
 * Builds one GS packet list at the scratchpad: a direct-mode GIF tag, the state registers (test, z, texture, alpha,
   colour, frame, primitive) and two textured quads that copy the screen page into the copy page and back, then sends
   it. */
void x3_filterTest6Draw(void) {
    x3_xglPacketBufferInit(0x70000000);
    x3_xglPacketAppendEntry(0x8000, 0x10000000, GIF_AD, 0);
    x3_xglPacketAppendQuad(GS_FBA_1, 0);
    x3_xglPacketAppendQuad(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_xglPacketAppendQuad(GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.depthBase, 0x31, 1));
    x3_xglPacketAppendQuad(GS_CLAMP_1, 0);
    x3_xglPacketAppendQuad(GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 2, 0x80));
    x3_xglPacketAppendQuad(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0, 0x3F800000));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.drawBase << 5, 8, 0, 9, 9, 0, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.unk10, 4, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_xglPacketAppendQuad(GS_UV, 0);
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x6FF8, 0x71F7, 0));
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0x1C00));
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x7FF8, 0x81F7, 0));
    x3_xglPacketAppendQuad(GS_TEX0_1, GS_SET_TEX0(x3_gRenderStateBlock.unk10 << 5, 4, 0, 8, 8, 0, 0, 0, 0, 0, 0, 0));
    x3_xglPacketAppendQuad(GS_FRAME_1, GS_SET_FRAME(x3_gRenderStateBlock.drawBase, 8, 0, 0xFF000000));
    x3_xglPacketAppendQuad(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x1000, 0x1000));
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x7FF8, 0x7FF7, 0));
    x3_xglPacketAppendQuad(GS_UV, GS_SET_UV(0x2000, 0x2000));
    x3_xglPacketAppendQuad(GS_XYZF2, GS_SET_XYZ(0x8FF8, 0x8DF7, 0));
    x3_xglPacketFinishTag();
    x3_xglPacketSendDirect(0, 0);
}

/* Screen filter 48, TEST7 in the game's filter name list.
 * Empty step: no body in the original. */
void x3_filterTest7Draw(void) {}

void x3_slotSetFixedValue(s32 fixedValue);
void x3_slotSendFrame(s32 packet);

static SlotControlBlock gFixedRecordSlot[1];
static SlotControlBlock gSlotDirectory[32];
static SlotControlBlock *gSlotActiveList[32];
static SlotControlBlock *gSlotPoolActiveList[8];
static SlotControlBlock gSlotPoolDirectory[8];

/* Clears the slot tables and the draw-area record, then installs the two callbacks of gRenderStateBlock. */
void x3_slotSystemInit(void) {
    x3_gXglPacketBudgetMargin = 0;
    memset(gSlotDirectory, 0, SLOT_SIZE * 32);
    memset(gSlotActiveList, 0, sizeof(SlotControlBlock *) * 32);
    memset(gSlotPoolDirectory, 0, SLOT_SIZE * 8);
    memset(gSlotPoolActiveList, 0, sizeof(SlotControlBlock *) * 8);
    memset(gFixedSlots, 0, SLOT_SIZE * 5);
    memset(gFixedRecordSlot, 0, SLOT_SIZE);
    memset(&gDrawArea, 0, sizeof(gDrawArea));
    gDrawArea.test = 0x30000;
    gDrawArea.clamp = 0;
    gDrawArea.zbuf = ((unsigned long long)0x9880 << 17) | x3_gRenderStateBlock.depthBase;
    x3_gRenderStateBlock.finalPacketCallbacks[7] = x3_slotSendFrame;
    x3_gRenderStateBlock.finalPacketCallbacks[18] = x3_slotSetFixedValue;
}

typedef void (*SlotHandler)(SlotControlBlock *slotControl, s32 fixedValue);

extern SlotHandler x3_gSlotHandlers[];

void x3_slotInvokeHandler(SlotControlBlock *slotControl, s32 fixedValue);

/* Runs the handler of one slot record (filterNumber 1..48 in gSlotHandlers) and updates its control flags. */
void x3_slotInvokeHandler(SlotControlBlock *slotControl, s32 fixedValue) {
    u32 controlFlags;

    if (slotControl == 0) {
        return;
    }
    if (slotControl->filterNumber == 0) {
        return;
    }
    if (slotControl->filterNumber >= 49) {
        return;
    }
    if (x3_gSlotHandlers[slotControl->filterNumber] == 0) {
        return;
    }
    x3_drawEnvSetCameraScissor();
    x3_gSlotHandlers[slotControl->filterNumber](slotControl, fixedValue);
    if (slotControl->unk01 == 0) {
        slotControl->unk01++;
    }
    controlFlags = slotControl->controlFlags & ~1;
    slotControl->controlFlags = controlFlags;
    if ((STUDIO_BLOCK_HEAD.studioFlags & 1) != 0 && STUDIO_BLOCK_HEAD.unmodeled_18 != 0 &&
        slotControl->filterNumber != 27) {
        slotControl->controlFlags = controlFlags | 1;
    }
    slotControl->controlFlags &= ~8;
}

#define SCRATCHPAD_BASE 0x70000000
#define SCRATCHPAD_PARAMS ((s32 *)SCRATCHPAD_BASE)
/* Word 5 of the scratchpad parameter block: the sendMode of the send. */
#define SCRATCHPAD_MODE SCRATCHPAD_PARAMS[5]

/* Release hook called for a record before the record is cleared; gSlotReleaseHooks[filterNumber]. */
typedef void (*SlotHook)(void);

extern SlotHook x3_gSlotReleaseHooks[];
void x3_slotSendCommand(s32 command, s32 sendParams);
void x3_slotCallReleaseHookAndClear(SlotControlBlock *slotControl);
void x3_slotRelease(s32 slotIndex);

/* Calls the release hook of a slot control block (gSlotReleaseHooks[filterNumber]) when set, then clears the block. */
void x3_slotCallReleaseHookAndClear(SlotControlBlock *slotControl) {
    SlotHook releaseHook;

    if (slotControl != 0) {
        releaseHook = x3_gSlotReleaseHooks[slotControl->filterNumber];
        if (releaseHook != 0) {
            releaseHook();
        }
        memset(slotControl, 0, SLOT_SIZE);
    }
}

/* Stores fixedValue in fixed slot 4 (slotInvokeHandler) and releases that slot when its flag bit 1 is set. */
void x3_slotSetFixedValue(s32 fixedValue) {
    u32 controlFlags;

    x3_slotInvokeHandler(&gFixedSlots[4], fixedValue);
    controlFlags = gFixedSlots[4].controlFlags;
    if ((controlFlags >> 1) & 1) {
        x3_slotRelease(4);
    }
}

void x3_slotReleaseChecked(s32 slotIndex, s32 forceRelease);
void x3_slotReleaseKind8Checked(s32 slotIndex);

s32 x3_shatterTransitionDone(void);
extern unsigned long long x3_gSlotScissorPacket[];
extern unsigned long long x3_gStudioCameraWindowPacket[];

/* Builds the active studio camera window packet and sends the slot records of the frame through VIF1. */
void x3_slotSendFrame(s32 packet) {
    u8 *packetWords;
    const XglCamera *camera;
    unsigned long long packed;
    s32 windowLeft;
    s32 windowTop;
    s32 windowRight;
    s32 windowBottom;
    s32 i;
    s32 j;
    s32 busy;
    s32 notReady;
    SlotControlBlock *slotRecord;

    packetWords = x3_gSlotScissorPacket;
    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowLeft = camera->screen.window.component[0];
    windowTop = camera->screen.window.component[1];
    windowRight = camera->screen.window.component[2];
    windowBottom = camera->screen.window.component[3];
    packed = ((unsigned long long)(long long)(windowLeft) | ((unsigned long long)(long long)(windowRight - 1) << 16) |
              ((unsigned long long)(long long)(windowTop) << 32) |
              ((unsigned long long)(long long)(windowBottom - 1) << 48));
    {
        unsigned long long *pkt = (unsigned long long *)x3_gSlotScissorPacket;
        pkt[10] = packed;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, pkt, 24);
    }

    for (i = 0; i < 32; i++) {
        if (gSlotActiveList[i] == 0) {
            break;
        }
        if (gSlotActiveList[i]->filterNumber == 27 || (gSlotActiveList[i]->controlFlags & 1)) {
            x3_slotInvokeHandler(gSlotActiveList[i], packet);
        }
    }
    for (i = 0; i < 8; i++) {
        if (gSlotPoolActiveList[i] == 0) {
            break;
        }
        x3_slotInvokeHandler(gSlotPoolActiveList[i], packet);
    }
    for (i = 0; i < 5; i++) {
        if (i != 4) {
            x3_slotInvokeHandler(&gFixedSlots[i], packet);
        }
    }
    x3_slotInvokeHandler(&gFixedRecordSlot[0], packet);

    for (i = 0; i < 32; i++) {
        if ((gSlotDirectory[i].controlFlags >> 1) & 1) {
            x3_slotReleaseChecked(gSlotDirectory[i].slotId, 0);
        }
    }
    for (i = 0; i < 8; i++) {
        if ((gSlotPoolDirectory[i].controlFlags >> 1) & 1) {
            x3_slotReleaseKind8Checked(gSlotPoolDirectory[i].slotId);
        }
    }
    for (i = 0; i < 5; i++) {
        if (((gFixedSlots[i].controlFlags >> 1) & 1) && i != 4) {
            x3_slotRelease(i);
        }
    }
    if ((gFixedRecordSlot[0].controlFlags >> 1) & 1) {
        x3_slotReleaseChecked(gFixedRecordSlot[0].slotId, 0);
    }

    if (x3_xglRenderScaledModeIsOn() != 0) {
        busy = 0;
        for (j = 0; j < 5; j++) {
            if (gFixedSlots[j].filterNumber != 0) {
                busy = 1;
                break;
            }
        }
        busy |= x3_shatterTransitionDone() == 0;
        if (!busy) {
            x3_xglPacketSendFixedHeader();
            x3_drawEnvSetHalfDraw();
            x3_drawEnvSetCameraScissor();
        }
    }

    {
        unsigned long long *pkt = (unsigned long long *)x3_gStudioCameraWindowPacket;
        pkt[8] = ((unsigned long long)0xFF << 56) | ((unsigned long long)0x8 << 16) | gRenderDisplayBufferBase[0];
        pkt[10] = ((unsigned long long)0x1BF << 48) | ((unsigned long long)0x1FF << 16);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, pkt, 24);
    }
}

SlotControlBlock *x3_slotFindById(s32 slotIndex, s32 entryCount, u8 *slotTable);

/* Returns the record in a table of 0x54-byte blocks whose slotId equals slotIndex, or 0. */
SlotControlBlock *x3_slotFindById(s32 slotIndex, s32 entryCount, u8 *slotTable) {
    SlotControlBlock *tableEntry;
    s32 i;

    if (slotIndex == 0) {
        return 0;
    }
    i = 0;
    if (entryCount > 0) {
        tableEntry = (SlotControlBlock *)slotTable;
        slotTable += 3;
        do {
            if (*slotTable == slotIndex) {
                return tableEntry;
            }
            tableEntry++;
            slotTable += SLOT_SIZE;
            i++;
        } while (i < entryCount);
    }
    return 0;
}

/* Claims a free block of blocks for kind, registers it in table, and returns it (0 when none is free). */
SlotControlBlock *x3_slotClaimRecord(s32 slotKind, s32 blockCount, SlotControlBlock *blocks,
                                  SlotControlBlock **slotTable) {
    s32 blockIndex;
    s32 tableIndex;

    if (slotKind == 0) {
        return 0;
    }
    blockIndex = 0;
    if (blockCount > 0) {
        for (; blockIndex < blockCount; blockIndex++) {
            if (blocks[blockIndex].slotId == 0) {
                for (tableIndex = 0; tableIndex < blockCount; tableIndex++) {
                    if (slotTable[tableIndex] == 0) {
                        slotTable[tableIndex] = &blocks[blockIndex];
                        blocks[blockIndex].slotId = slotKind;
                        blocks[blockIndex].allocIndex = blockIndex;
                        return &blocks[blockIndex];
                    }
                }
            }
        }
    }
    return 0;
}

void x3_slotTableDelete(s32 slotKind, SlotControlBlock *slotControl, SlotControlBlock **slotTable);

/* Removes slotControl from the pointer table slotTable (up to slotKind entries), compacting the rest and
 * zero-terminating it. */
void x3_slotTableDelete(s32 slotKind, SlotControlBlock *slotControl, SlotControlBlock **slotTable) {
    SlotControlBlock **tableEntry;
    s32 readIndex;
    s32 skipIndex;
    s32 writeIndex;

    if (slotControl == 0) {
        return;
    }
    tableEntry = slotTable;
    writeIndex = 0;
    if (slotKind > 0 && slotTable[0] != 0) {
        readIndex = (slotTable[0] == slotControl);
        slotTable[0] = slotTable[readIndex];
    loop:
        readIndex++;
        skipIndex = readIndex + 1;
        tableEntry++;
        writeIndex++;
        if (readIndex >= slotKind || slotTable[readIndex] == 0) {
            goto done;
        }
        if (*tableEntry == slotControl) {
            readIndex++;
        }
        *tableEntry = slotTable[readIndex];
        goto loop;
    }
done:
    slotTable[writeIndex] = 0;
}

/* First slot id in 1..31 that no entry of the table at gSlotDirectory uses; 0 when every id is used. */
s32 x3_slotFindFreeId(void) {
    SlotControlBlock *slotTable;
    s32 slotId;
    s32 entryIndex;

    slotTable = gSlotDirectory;
    for (slotId = 1; slotId < 32; slotId++) {
        for (entryIndex = 0; entryIndex < 32; entryIndex++) {
            if (slotTable[entryIndex].slotId == slotId) {
                goto found;
            }
        }
        return slotId;
    found:;
    }
    return 0;
}

typedef struct SlotSendBlock {
    s32 words[15];
} SlotSendBlock;

/* The 0x54-byte slot block viewed as a send record: sendBlock at +0x04 is kept apart from SlotControlBlock.issuedCount
   because the field types decide the emitted order. */
typedef struct SlotSendRecord {
    u8 filterNumber; /* +0x00: filter number, the index into gSlotHandlers and gSlotReleaseHooks */
    u8 unk01;
    u8 allocIndex;           /* +0x02 */
    u8 slotId;               /* +0x03: 0 when the record is free */
    SlotSendBlock sendBlock; /* +0x04: 60-byte send block */
    s32 doneCount;
    u8 unmodeled_44[0x50 - 0x44];
    u32 controlFlags; /* +0x50 */
} SlotSendRecord;

typedef struct SlotGlobalFlags {
    u32 enabled : 1;
    u32 rest : 31;
    s32 unmodeled_04[7];
} SlotGlobalFlags;

extern SlotGlobalFlags gSlotDelayEnabled;

/* Bitfield view of a slot record (controlFlags at +0x50); the same layout as SlotSendRecord up to +0x40. */
typedef struct SlotControlBits {
    u8 filterNumber;
    u8 unk01;
    u8 allocIndex;
    u8 slotId;
    SlotSendBlock sendBlock;
    s32 unmodeled_40[4];
    u32 active : 1;
    u32 sendMode : 1;
    u32 bit2 : 1;
    u32 delayed : 1;
    u32 bit4 : 1;
    u32 bit5 : 1;
    u32 rest : 26;
} SlotControlBits;

s32 x3_slotSetupRecord(s32 id, s32 subId, SlotSendBlock *sendParams, s32 sendMode);

/* Stores a send for subId in the gSlotDirectory record of id (claiming one when absent); returns the slot id. */
s32 x3_slotSetupRecord(s32 id, s32 subId, SlotSendBlock *sendParams, s32 sendMode) {
    SlotControlBits *slotControl = (SlotControlBits *)x3_slotFindById(id, 32, (u8 *)gSlotDirectory);

    if (subId == 0) {
        return 0;
    }
    if (slotControl == 0) {
        if (id == 0) {
            id = x3_slotFindFreeId();
        }
        slotControl = (SlotControlBits *)x3_slotClaimRecord(id, 32, gSlotDirectory, gSlotActiveList);
        if (slotControl == 0) {
            return 0;
        }
    }
    if (sendParams == 0) {
        x3_slotReleaseChecked(id, 0);
    }
    slotControl->filterNumber = subId;
    slotControl->sendMode = sendMode;
    slotControl->active = 1;
    slotControl->delayed = gSlotDelayEnabled.enabled;
    if (subId == 41) {
        slotControl->bit5 = 1;
    }
    slotControl->sendBlock = *sendParams;
    return id;
}

/* Sets up a slot record in mode 0 (slotSetupRecord). */
s32 x3_slotSetupMode0(s32 slotIndex, s32 setupValue, s32 valueCount) {
    return x3_slotSetupRecord(slotIndex, setupValue, valueCount, 0);
}

/* Sets up a slot record in mode 1 (slotSetupRecord). */
void x3_slotSetupMode1(s32 slotIndex, s32 setupValue, s32 valueCount) {
    x3_slotSetupRecord(slotIndex, setupValue, valueCount, 1);
}

s32 x3_slotRecordClaimUpdate(s32 id, s32 hook, SlotSendBlock *sendParams, s32 sendMode);

/* Finds the record of slotRecord id (or claims a free one when id is 0 or new), stores hook, sendParams and sendMode,
   then runs its update. Returns the slotRecord id, or 0 when no record is free. */
s32 x3_slotRecordClaimUpdate(s32 id, s32 hook, SlotSendBlock *sendParams, s32 sendMode) {
    SlotControlBits *record;
    SlotControlBits *freeRecord;
    s32 recordIndex;
    s32 i;
    s32 packet;

    packet = x3_xglPacketGetCurrent();
    if (hook) {
        record = 0;
        freeRecord = 0;
        recordIndex = 0;
        if (id == 0) {
            id = x3_slotFindFreeId();
        }
        for (i = 0; i < 32; i++) {
            record = (SlotControlBits *)&gSlotDirectory[i];
            if (record->slotId == id) {
                recordIndex = i;
                break;
            }
            if (record->slotId == 0) {
                freeRecord = record;
                recordIndex = i;
            }
        }
        if (i == 32) {
            record = freeRecord;
        }
        if (record == 0) {
            return 0;
        }
        record->filterNumber = hook;
        record->allocIndex = recordIndex;
        record->slotId = id;
        record->bit2 = sendMode;
        record->active = 1;
        if (sendParams) {
            record->sendBlock = *sendParams;
        } else {
            memset(&record->sendBlock, 0, sizeof(SlotSendBlock));
        }
        x3_slotInvokeHandler((SlotControlBlock *)record, packet);
    }
    return id;
}

/* Updates a slot record in mode 0 (slotRecordClaimUpdate). */
void x3_slotUpdateMode0(s32 slotIndex, s32 updateValue, s32 valueCount) {
    x3_slotRecordClaimUpdate(slotIndex, updateValue, valueCount, 0);
}

/* Updates a slot record in mode 1 (slotRecordClaimUpdate). */
void x3_slotUpdateMode1(s32 slotIndex, s32 updateValue, s32 valueCount) {
    x3_slotRecordClaimUpdate(slotIndex, updateValue, valueCount, 1);
}

/* Releases the record of slot slotIndex in gSlotDirectory when forced or when its flags are not the ready state 0x20
 * (slotTableDelete and the release hook). */
void x3_slotReleaseChecked(s32 slotIndex, s32 forceRelease) {
    SlotControlBlock **slotControlPtr;
    SlotControlBlock *slotControl;

    slotControlPtr = &slotControl;
    slotControl = x3_slotFindById(slotIndex, 0x20, gSlotDirectory);
    if (*slotControlPtr != 0 && (forceRelease != 0 || ((*slotControlPtr)->controlFlags & 0x22) != 0x20)) {
        x3_slotTableDelete(0x20, *slotControlPtr, gSlotActiveList);
        x3_slotCallReleaseHookAndClear(slotControl);
    }
}

void x3_slotReleasePoolHooks(void);

/* Releases the gSlotActiveList records unless one is pinned (flag 5 set, flag 1 clear), clears both pools, then runs
 * slotReleasePoolHooks. */
void x3_slotReleaseAllPools(void) {
    s32 i;
    SlotControlBlock *slotControl;
    u32 controlFlags;

    for (i = 0; i < 32; i++) {
        slotControl = gSlotActiveList[i];
        if (slotControl != 0) {
            controlFlags = slotControl->controlFlags;
            if (((controlFlags >> 1) & 1) == 0 && ((controlFlags >> 5) & 1) != 0) {
                return;
            }
            x3_slotCallReleaseHookAndClear(slotControl);
        }
    }
    memset(gSlotDirectory, 0, SLOT_SIZE * 32);
    memset(gSlotActiveList, 0, sizeof(SlotControlBlock *) * 32);
    x3_slotReleasePoolHooks();
}

void x3_slotSendPoolRecord(s32 id, s32 subId, SlotSendBlock *sendParams, s32 sendMode);

/* Stores a send for subId in the gSlotPoolDirectory pool record of id (claiming one when absent). */
void x3_slotSendPoolRecord(s32 id, s32 subId, SlotSendBlock *sendParams, s32 sendMode) {
    SlotSendRecord *slotControl;
    u32 controlFlags;

    slotControl = (SlotSendRecord *)x3_slotFindById(id, 8, (u8 *)gSlotPoolDirectory);
    if (subId == 0) {
        return;
    }
    if (slotControl == 0) {
        slotControl = (SlotSendRecord *)x3_slotClaimRecord(id, 32, gSlotPoolDirectory, gSlotPoolActiveList);
        if (slotControl == 0) {
            return;
        }
    }
    controlFlags = slotControl->controlFlags;
    slotControl->filterNumber = subId;
    controlFlags &= ~2;
    controlFlags |= (sendMode & 1) << 1;
    controlFlags |= 1;
    slotControl->controlFlags = controlFlags;
    if (sendParams != 0) {
        slotControl->sendBlock = *sendParams;
    } else {
        memset(&slotControl->sendBlock, 0, 60);
    }
}

/* Stores a pool record that keeps running (send mode 0, slotSendPoolRecord). */
void x3_slotPoolSendKeep(s32 id, s32 subId, s32 sendParams) {
    x3_slotSendPoolRecord(id, subId, sendParams, 0);
}

/* Stores a pool record that is released at the end of the frame (send mode 1, slotSendPoolRecord). */
void x3_slotPoolSendOnce(s32 id, s32 subId, s32 sendParams) {
    x3_slotSendPoolRecord(id, subId, sendParams, 1);
}

s32 x3_slotTransitionFramesLeft(void);

/* Pauses (enableFlag > 0) or resumes bit 4 of the controlFlags of gFixedSlots[1] while that slot runs filter 10 (CROSS
 * FADE) with frames left. */
void x3_slotPauseCrossFade(s32 enableFlag) {
    u32 bit;

    if (gFixedSlots[1].filterNumber == 10 && x3_slotTransitionFramesLeft()) {
        bit = (u32)enableFlag > 0;
        gFixedSlots[1].controlFlags = (gFixedSlots[1].controlFlags & ~0x10) | (bit << 4);
    }
}

/* Starts CROSS FADE (command 0x0A) with the given parameters. */
void x3_filterCrossFadeStart(s32 sendParams) {
    x3_slotSendCommand(0xA, sendParams);
}

/* Starts WIPE (command 0x1F) with the given parameters. */
void x3_filterWipeStart(s32 sendParams) {
    x3_slotSendCommand(0x1F, sendParams);
}

/* Copies five words of sendParams into the scratchpad parameter block. */
void x3_scratchpadLoadParams(s32 *sendParams) {
    SCRATCHPAD_PARAMS[0] = sendParams[0];
    SCRATCHPAD_PARAMS[1] = sendParams[1];
    SCRATCHPAD_PARAMS[2] = sendParams[2];
    SCRATCHPAD_PARAMS[3] = sendParams[3];
    SCRATCHPAD_PARAMS[4] = sendParams[4];
}

/* Starts GLOBAL FADE (command 0x23) in mode 0: loads the parameters and sets the scratchpad mode to 0. */
void x3_filterGlobalFadeAwayStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 0;
    x3_slotSendCommand(0x23, SCRATCHPAD_BASE);
}

/* Starts GLOBAL FADE (command 0x23) in mode 1: loads the parameters and sets the scratchpad mode to 1. */
void x3_filterGlobalFadeInStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 1;
    x3_slotSendCommand(0x23, SCRATCHPAD_BASE);
}

/* Starts PREV FADE (command 0x27) in mode 2: loads the parameters and sets the scratchpad mode to 2. */
void x3_filterPrevFadeAwayStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 2;
    x3_slotSendCommand(0x27, SCRATCHPAD_BASE);
}

/* Starts PREV FADE (command 0x27) in mode 3: loads the parameters and sets the scratchpad mode to 3. */
void x3_filterPrevFadeStayStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 3;
    x3_slotSendCommand(0x27, SCRATCHPAD_BASE);
}

/* Starts PREV FADE (command 0x27) in mode 4: loads the parameters and sets the scratchpad mode to 4. */
void x3_filterPrevFadeInStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 4;
    x3_slotSendCommand(0x27, SCRATCHPAD_BASE);
}

/* Starts PREV FADE (command 0x27) in mode 5 with the given parameters. */
void x3_filterPrevFadeOutStart(s32 *sendParams) {
    x3_scratchpadLoadParams(sendParams);
    SCRATCHPAD_MODE = 5;
    x3_slotSendCommand(0x27, SCRATCHPAD_BASE);
}

typedef struct SlotSend2 {
    s32 w[2];
} SlotSend2;

typedef struct SlotSend3 {
    s32 w[3];
} SlotSend3;

typedef struct SlotSend6 {
    s32 w[6];
} SlotSend6;

typedef struct SlotSendView {
    u8 filterNumber;
    u8 busy;
    u8 unmodeled_02[2];
    union {
        SlotSend6 six;
        struct {
            SlotSend3 three;
            s32 wasBusy;
        } withThree;
        struct {
            SlotSend2 two;
            s32 wasBusy;
        } withTwo;
        s32 words[15];
    } send;
    s32 doneCount;
    s32 unmodeled_44[4];
} SlotSendView;

/* Copies a send payload into the slot view that matches command: 0x27/0x28 the fixed slots, 0x1F/0x0A gFixedSlots[1],
 * 0x23 gFixedSlots[2], 0x29 marks gFixedSlots[3] busy. */
void x3_slotSendCommand(s32 command, s32 sendParams) {
    SlotSendView *slotRecord;

    if (sendParams == 0) {
        return;
    }
    switch (command) {
    case 0x27: slotRecord = (SlotSendView *)&gFixedSlots[0]; goto tail;
    case 0x28: slotRecord = (SlotSendView *)&gFixedSlots[4]; goto tail;
    case 0x1F:
        slotRecord = (SlotSendView *)&gFixedSlots[1];
        slotRecord->filterNumber = command;
        slotRecord->send.withThree.three = *(SlotSend3 *)sendParams;
        slotRecord->send.withThree.wasBusy = slotRecord->busy != 0;
        break;
    case 0x0A:
        slotRecord = (SlotSendView *)&gFixedSlots[1];
        slotRecord->filterNumber = command;
        slotRecord->send.withTwo.two = *(SlotSend2 *)sendParams;
        slotRecord->send.withTwo.wasBusy = slotRecord->busy != 0;
        break;
    case 0x23:
        slotRecord = (SlotSendView *)&gFixedSlots[2];
    tail:
        slotRecord->filterNumber = command;
        slotRecord->doneCount = 0;
        slotRecord->send.six = *(SlotSend6 *)sendParams;
        break;
    case 0x29:
        slotRecord = (SlotSendView *)&gFixedSlots[3];
        slotRecord->filterNumber = command;
        slotRecord->busy = 1;
        break;
    default: break;
    }
}

/* Releases fixed slot 1. */
void x3_slotReleaseSlot1(void) {
    x3_slotRelease(1);
}

/* Clears fixed slot slotIndex, calling its release hook first. */
void x3_slotRelease(s32 slotIndex) {
    SlotControlBlock *slotControl;

    slotControl = &gFixedSlots[slotIndex];
    if (slotControl != 0) {
        x3_slotCallReleaseHookAndClear(slotControl);
    }
}

/* Releases the five fixed slots gFixedSlots[0..4]. */
void x3_slotReleaseFixedSlots(void) {
    s32 slotIndex;

    for (slotIndex = 0; slotIndex < 5; slotIndex++) {
        x3_slotRelease(slotIndex);
    }
}

/* Releases the 8-entry pool record of slot slotIndex when its flag bit 5 is clear or its release request bit 1 is set.
 */
void x3_slotReleaseKind8Checked(s32 slotIndex) {
    u32 controlFlags;
    SlotControlBlock **slotControlPtr;
    SlotControlBlock *slotControl;

    slotControlPtr = &slotControl;
    slotControl = x3_slotFindById(slotIndex, 8, gSlotPoolDirectory);
    if (*slotControlPtr != 0) {
        controlFlags = (*slotControlPtr)->controlFlags;
        if ((((controlFlags >> 5) & 1) == 0) || ((controlFlags >> 1) & 1)) {
            x3_slotTableDelete(8, *slotControlPtr, gSlotPoolActiveList);
            x3_slotCallReleaseHookAndClear(slotControl);
        }
    }
}

/* Releases the gSlotPoolActiveList records unless one is pinned (flag 5 set, flag 1 clear), then clears the
 * gSlotPoolDirectory pool. */
void x3_slotReleasePoolHooks(void) {
    s32 i;
    SlotControlBlock *slotControl;
    u32 controlFlags;

    for (i = 0; i < 8; i++) {
        slotControl = gSlotPoolActiveList[i];
        if (slotControl != 0) {
            controlFlags = slotControl->controlFlags;
            if (((controlFlags >> 5) & 1) != 0 && ((controlFlags >> 1) & 1) == 0) {
                return;
            }
            x3_slotCallReleaseHookAndClear(slotControl);
        }
    }
    memset(gSlotPoolDirectory, 0, SLOT_SIZE * 8);
    memset(gSlotPoolActiveList, 0, sizeof(SlotControlBlock *) * 8);
}

typedef union RecordWord {
    s32 word;
    u8 byte;
} RecordWord;

typedef struct RecordWords5 {
    RecordWord words[5];
} RecordWords5;

typedef struct RecordWords6 {
    RecordWords5 head;
    s32 extra;
} RecordWords6;

typedef struct FixedRecord {
    u8 slotKind;        /* +0x00 */
    RecordWords6 block; /* +0x04 */
    s32 tail;           /* +0x1C */
    u8 unmodeled_20[0x50 - 0x20];
    s32 flags; /* +0x50 */
} FixedRecord;

/* Typed view of the fixed slotRecord record gFixedRecordSlot (the slotRecord-control block of the fixed record). */
#define gFixedRecord (*(FixedRecord *)gFixedRecordSlot)

/* Fills the fixed record gFixedRecord: slot kind 29, flags |= 3, head copied from src, and its word 2 byte scaled
 * by 1.412. */
void x3_slotFixedRecordSetHead(const RecordWords5 *src) {
    u8 byte;

    gFixedRecord.slotKind = 29;
    gFixedRecord.flags |= 3;
    gFixedRecord.block.head = *src;
    gFixedRecord.tail = 0;
    byte = gFixedRecord.block.head.words[2].byte;
    gFixedRecord.block.extra = 0;
    gFixedRecord.block.head.words[2].word = (s32)(byte * 1.412f);
}

typedef struct SlotPayload {
    s32 words[6];
} SlotPayload;

/* Second view of the fixed record, kept apart from FixedRecord: the field types decide the emitted order
   (six plain words here, a union of bytes and words in FixedRecord.block). */
typedef struct FixedRecordPayload {
    u8 slotKind;         /* +0x00 */
    SlotPayload payload; /* +0x04 */
    s32 tail;            /* +0x1C */
    u8 unmodeled_20[0x50 - 0x20];
    s32 flags; /* +0x50 */
} FixedRecordPayload;

#define gFixedRecordPayload (*(FixedRecordPayload *)gFixedRecordSlot)

/* Stores a 6-word payload into the fixed record and marks it with slotKind 29 and flags 3. */
void x3_slotFixedRecordSetPayload(const SlotPayload *src) {
    gFixedRecordPayload.slotKind = 29;
    gFixedRecordPayload.flags |= 3;
    gFixedRecordPayload.payload = *src;
    gFixedRecordPayload.tail = 0;
}

/* Frames left in the CROSS FADE or WIPE of fixed slot 1: issued minus done count. */
s32 x3_slotTransitionFramesLeft(void) {
    return gFixedSlots[1].issuedCount - gFixedSlots[1].doneCount;
}

/* Frames left in the GLOBAL FADE of fixed slot 2: issued minus done count. */
s32 x3_slotGlobalFadeFramesLeft(void) {
    return gFixedSlots[2].issuedCount - gFixedSlots[2].doneCount;
}

/* Starts CUT IN (filter 41): zeroes the 0x38-byte scratchpad parameter block and sends command 0x29. */
void x3_filterCutInStart(void) {
    memset(SCRATCHPAD_PARAMS, 0, 0x38);

    x3_slotSendCommand(0x29, SCRATCHPAD_BASE);
}

/* True when the state of fixed slot 3 (CUT IN) is 1 or 2: the old picture is still being captured. */
s32 x3_filterCutInCapturing(void) {
    u32 stateMinusOne;

    stateMinusOne = (((SlotSendView *)&gFixedSlots[3])->busy + 0xFF) & 0xFF;
    return stateMinusOne < 2U;
}

/* True when the state of fixed slot 3 (CUT IN) is 0 or 3 and above: not capturing (the opposite of
 * filterCutInCapturing). */
s32 x3_filterCutInIdle(void) {
    u32 stateMinusOne;

    stateMinusOne = (((SlotSendView *)&gFixedSlots[3])->busy + 0xFF) & 0xFF;
    return stateMinusOne >= 2U;
}

/* Pauses or resumes the directory record of slotIndex: sets or clears the pause bit 0x10 of its control flags. */
void x3_slotSetPaused(s32 slotIndex, s32 isEnabled) {
    s32 controlFlags;
    s32 flagBit;
    SlotControlBlock *slotControl;

    flagBit = isEnabled;
    slotControl = x3_slotFindById(slotIndex, 0x20, gSlotDirectory);
    flagBit = flagBit != 0;
    flagBit *= 0x10;
    if (slotControl != 0) {
        controlFlags = (slotControl->controlFlags & ~0x10) | flagBit;
        slotControl->controlFlags = controlFlags;
    }
}

/* Pauses or resumes every directory record in use and every fixed slot: sets or clears bit 4 (pause) of the
 * controlFlags from isEnabled. */
void x3_slotSetAllPaused(s32 isEnabled) {
    SlotControlBlock *slotRecord;
    s32 busy;
    s32 flagBits;
    s32 clearMask;
    s32 keepMask;
    s32 i;

    busy = isEnabled != 0;
    flagBits = busy << 4;
    clearMask = ~0x10;
    slotRecord = gSlotDirectory;
    for (i = 31; i >= 0; i--, slotRecord++) {
        if (slotRecord->slotId != 0) {
            slotRecord->controlFlags = (slotRecord->controlFlags & clearMask) | flagBits;
        }
    }
    slotRecord = gFixedSlots;
    keepMask = ~0x10;
    for (i = 4; i >= 0; i--, slotRecord++) {
        slotRecord->controlFlags = (slotRecord->controlFlags & keepMask) | ((u8)busy << 4);
    }
}

/* Empty release hook. */
void x3_slotHookNoop(void) {}

/* Initialized data of the TU (.data and .sdata), in address order. */
s64 x3_gFilterQuadPacketTemplate[14] = {
    0, 0x5100000600000000LL, 0x5000000000008001LL, 0xEEEEELL, 0, 20, 0x70000LL, 71, 0, 6, 0, 66, 0, 8,
};

s32 x3_gXglWarpGifTag[4] = {
    32768,
    548323328,
    83,
    0,
};

SlotHandler x3_gSlotHandlers[50] = {
    0,
    0,
    0,
    0,
    x3_filterBlurDraw,
    x3_filterMosaicDraw,
    x3_filterNegaposiDraw,
    0,
    0,
    x3_filterMonotoneDraw,
    x3_filterCrossFadeDraw,
    x3_filterSwell2Draw,
    x3_filterWavyBlurDraw,
    x3_filterTorusDraw,
    x3_filterDirBlurDraw,
    0,
    0,
    x3_filterRippleDraw,
    x3_filterRipple2Draw,
    x3_filterDistortDraw,
    x3_filterSwellDraw,
    x3_filterDofDraw,
    x3_filterNoiseDraw,
    x3_filterNoise2Draw,
    x3_filterSpeculerDraw,
    x3_filterShimmerDraw,
    x3_filterRefractDraw,
    x3_xglMistEmitterDraw,
    x3_filterRingDraw,
    x3_filterCorrectDraw,
    x3_filterSoftFocusDraw,
    x3_filterWipeDraw,
    x3_filterGradationDraw,
    x3_filterScreenBlurDraw,
    x3_filterColorDraw,
    x3_filterFadeDraw,
    x3_filterPlaneDraw,
    x3_filterDof2Draw,
    x3_filterWavyBlur2Draw,
    x3_filterFadeDraw,
    x3_filterFadeDraw,
    x3_filterCutInDraw,
    x3_filterTestDraw,
    x3_filterTest2Draw,
    x3_filterTest3Draw,
    x3_filterTest4Draw,
    x3_filterTest5Draw,
    x3_filterTest6Draw,
    x3_filterTest7Draw,
    0,
};

SlotHook x3_gSlotReleaseHooks[50] = {
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, x3_xglEffectSlotRelease,
    0, x3_xglEffectSlotRelease,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
    0, 0,
};

unsigned long long x3_gSlotScissorPacket[12] = {
    0x0000000000000000ULL, 0x5100000500000000ULL, 0x4000000000008001ULL, 0x000000000000EEEEULL,
    0x0000000000000000ULL, 0x000000000000003FULL, 0x0000000131000000ULL, 0x000000000000004EULL,
    0x000006FC007FC005ULL, 0x0000000000000008ULL, 0x0000000000000000ULL, 0x0000000000000040ULL,
};

unsigned long long x3_gStudioCameraWindowPacket[12] = {
    0x0000000000000000ULL, 0x5100000500000000ULL, 0x4000000000008001ULL, 0x000000000000EEEEULL,
    0x0000000000000000ULL, 0x000000000000003FULL, 0x0000000031000000ULL, 0x000000000000004EULL,
    0x0000000000000000ULL, 0x000000000000004CULL, 0x0000000000000000ULL, 0x0000000000000040ULL,
};

s32 x3_gPacketBufferBase = 0;
void *x3_gPacketCursor = 0;
s32 *x3_gPacketLastTag = 0;
s32 x3_gPacketEntryCount = 0;
s32 x3_gTagQuadCount = 0;
s32 x3_gXglWaveScrollX = 0;
s32 x3_gXglWaveScrollY = 0;

const char x3_gDebugIndexedValueFormat[40] = "\x1b"
                                          "[31m\x1b"
                                          "[47m\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "[%d]=%d \x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x00"
                                          "\x1b"
                                          "[0m\n";

static u8 sFilterScratchBuffer[32752];
