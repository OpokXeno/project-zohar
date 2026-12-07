#include "common.h"

typedef int s32;

typedef long long s64;

typedef signed char s8;

typedef unsigned char u8;

typedef float f32;

int x3_balloonWorkPagePacket[8] = {32769, 268435456, 14, 0, 0, 0, 76, 0};

s32 x3_gBalloonBatchPending[1] = {0};

char x3_gCameraOffsetNativeName[4] = "Rat";

unsigned char x3_gInvNativeOwnerText[4] = "inv";

extern s32 x3_gBalloonBatchPending[];

/* Balloon record passed to balloonLoadRecord: natural size at 0x10, text margins X and Y at 0xA8 and 0xA9. */
struct BalloonSourceWindow {
    unsigned int flags0;
    u8 unk_04[0xC];
    s64 loadedValue;
    u8 unk_18[0x90];
    u8 marginX;
    u8 marginY;
};

/* Block at gBalloonHeader - 0x30 that balloonLoadRecord fills from a record. */
struct BalloonHeaderWindow {
    u8 hasTail;
    u8 unk_01[0x17];
    s64 loadedValue;
    u8 unk_20[0x28];
    s8 marginX;
    s8 marginY;
    u8 unk_4A[2];
    void *loadedFrom;
};

/* Clears the pending flag of the balloon batch (gBalloonBatchPending). */
void x3_balloonBatchPendingClear(void) {
    x3_gBalloonBatchPending[0] = 0;
}

union BalloonQuadWord {
    s64 whole;
};

enum BalloonGsReg {
    BALLOON_GS_REG_PRIM = 0x00,
    BALLOON_GS_REG_RGBAQ = 0x01,
    BALLOON_GS_REG_UV = 0x03,
    BALLOON_GS_REG_XYZF2 = 0x04,
    BALLOON_GS_REG_TEX0_1 = 0x06,
    BALLOON_GS_REG_XYZ3 = 0x0C,
    BALLOON_GS_REG_TEX1_1 = 0x14,
    BALLOON_GS_REG_SCISSOR_1 = 0x40,
    BALLOON_GS_REG_ALPHA_1 = 0x42,
    BALLOON_GS_REG_TEST_1 = 0x47,
    BALLOON_GS_REG_FRAME_1 = 0x4C,
    BALLOON_GS_REG_FOGCOL = 0x3D,
    BALLOON_GIF_AD = 0x0E
};

void x3_balloonDrawToWorkPage();
void x3_balloonPaste(void *gifQuads, s32 *gifQuadCount);

/*
 * Appends the header quads of a balloon batch to the GIF packet at *count:
 * an A+D quad, the GS_SCISSOR_1 quad, the GS_TEX1_1 quad, then either the
 * pending batch (balloonPaste) or a GS_TEST_1 quad. Then balloonDrawToWorkPage writes
 * textStep and the batch is marked pending.
 */
void x3_balloonBatchAppendHeader(void *quads, s32 *gifQuadCount, void *textStep) {
    union BalloonQuadWord *quadWords = (union BalloonQuadWord *)quads;

    quadWords[2 * *gifQuadCount + 1].whole = 0xE;
    quadWords[2 * *gifQuadCount].whole = 0x1000000000008000LL;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = 0x40; /* GS_SCISSOR_1 */
    quadWords[2 * *gifQuadCount].whole = 0x01BF000001FF0000LL;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = 0x14; /* GS_TEX1_1 */
    quadWords[2 * *gifQuadCount].whole = 0;
    *gifQuadCount = *gifQuadCount + 1;

    if (x3_gBalloonBatchPending[0]) {
        x3_balloonPaste(quads, gifQuadCount);
    } else {
        quadWords[2 * *gifQuadCount + 1].whole = 0x47; /* GS_TEST_1 */
        quadWords[2 * *gifQuadCount].whole = 0x30000;
        *gifQuadCount = *gifQuadCount + 1;
    }

    x3_balloonDrawToWorkPage(quads, gifQuadCount, textStep);
    x3_gBalloonBatchPending[0] = 1;
}

typedef struct BalloonWindow {
    u8 unk_00[0x10];
    u8 tailPoint[0x10];     /* +0x10 */
    u8 tailPointWork[0x10]; /* +0x20 */
} BalloonWindow;

extern BalloonWindow gBalloonHeader[];
void x3_xglFontPrint(s32 x, s32 y, s32 color, const char *text);
void x3_xglFontPrintExtFunc(s32 mode, void *callback, s32 data);
void x3_balloonFontPagePacket(s32 *packetSlot);

/*
 * Prints the balloon text in white at the header position (marginX, marginY).
 * With a highlight, the text line is raised 25 and the highlight is printed on
 * the header line. balloonFontPagePacket is the font-print callback that sends the
 * backdrop packet.
 */
void x3_balloonPrintText(const char *text, const char *highlight) {
    struct BalloonHeaderWindow *headerWindow = (struct BalloonHeaderWindow *)&gBalloonHeader[-1];
    float lineY = headerWindow->marginY;

    if (highlight != 0) {
        lineY += 25.0f;
    }
    x3_xglFontPrintExtFunc(0, x3_balloonFontPagePacket, 0);
    x3_xglFontPrint(headerWindow->marginX, (s32)lineY, 0xFFFFFF, text);
    if (highlight != 0) {
        lineY -= 25.0f;
        x3_xglFontPrint(headerWindow->marginX, (s32)lineY, 0xFFFFFF, highlight);
    }
}

extern unsigned short gRenderWorkBufferBase[];
void sceVif1PkAddDirectDataN(s32 packet, void *data, unsigned int qwc);

/*
 * Font-print callback: writes the movie backdrop base page into the third
 * qword of the balloonWorkPagePacket packet template and sends two qwords as VIF direct data.
 */
void x3_balloonFontPagePacket(s32 *packetSlot) {
    s64 *packetData = (s64 *)x3_balloonWorkPagePacket;

    packetData[2] = gRenderWorkBufferBase[0] | 0xFF00000000080000LL;
    sceVif1PkAddDirectDataN(*packetSlot, packetData, 2);
}

void x3_xglPacketScratchFlush(void);
void x3_xglPacketScratchGetBatch(void **quadsOut, s32 **countOut);
void x3_xglPacketScratchAddQuad(s64 high, s64 low);
void x3_xglPacketScratchBegin(void);

/*
 * Ends a pending balloon batch: when gBalloonBatchPending is set, begins a packet, writes
 * the A+D quads for registers 0x0E and 0x14, appends the text quads
 * (balloonPaste) and flushes the packet. Clears the pending flag afterwards.
 */
void x3_balloonBatchFlushIfPending(void) {
    void *gifQuads;
    s32 *gifQuadCount;

    if (x3_gBalloonBatchPending[0] != 0) {
        x3_xglPacketScratchBegin();
        x3_xglPacketScratchGetBatch(&gifQuads, &gifQuadCount);
        x3_xglPacketScratchAddQuad(0xE, ((0x10000000LL) << 0x20) | 0x8000);
        x3_xglPacketScratchAddQuad(0x14, 0);
        x3_balloonPaste(gifQuads, gifQuadCount);
        x3_xglPacketScratchFlush();
        x3_gBalloonBatchPending[0] = 0;
    }
}

struct BalloonPoint {
    f32 x;
    f32 y;
};

union BalloonPointPair {
    s64 bits;
    struct BalloonPoint point;
};

struct BalloonTextHeader {
    u8 hasTail;
    u8 pasteAlpha;
    u8 unmodeled_02[0x16];
    s64 loadedValue;
    u8 unmodeled_20[0x10];
    union BalloonPointPair rectOutMin; /* +0x30 */
    union BalloonPointPair rectOutMax; /* +0x38 */
    union BalloonPointPair tailPoint;  /* +0x40 */
    s8 marginX;
    s8 marginY;
    u8 unk_4A[2];
    void *loadedFrom;
};

/* Texture block of the header: uv at +0x10 and the rect at +0x30 (the header's own rect pair is at +0x30 too). */
struct BalloonTexBlock {
    u8 unk_00[0x10];
    f32 uv[4]; /* +0x10 */
    u8 unk_20[0x10];
    f32 rect[4]; /* +0x30 */
};

static struct BalloonTextHeader sBalloonPasteHeader;
unsigned long long x3_gsMakeFrame(int framePage, int unusedFlag);
s64 x3_gsFramePageTexture(int framePage, int tex_cc);
s64 __fixunssfdi(f32 value);
void x3_balloonTailPasteDraw(void *quads, s32 *count);
struct BalloonFadeParams;
void x3_balloonPasteFlash(void *gifQuads, s32 *gifQuadCount, struct BalloonFadeParams *fadeParams);

/*
 * Appends the textured sprite quads of the loaded balloon paste header (frame,
 * texture, test/alpha, prim, rgbaq, scaled UV and rect pairs), then the
 * balloonTailPasteDraw quads, and the fade quads when the source window has flags0 bit 0x200.
 */
void x3_balloonPaste(void *gifQuads, s32 *gifQuadCount) {
    union BalloonQuadWord *quadWords = (union BalloonQuadWord *)gifQuads;
    struct BalloonTexBlock *texHeader = (struct BalloonTexBlock *)&sBalloonPasteHeader;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_TEX1_1;
    /* kept: vanishing store-back orders the quad-0 index load after the constant setup so quad-0/quad-1 keep their
     * register order */
    {
        s32 *headerPtr = (s32 *)&sBalloonPasteHeader;
        s32 headerWord = *headerPtr;
        *headerPtr = headerWord;
    }
    quadWords[2 * *gifQuadCount].whole = 0x60;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_FRAME_1;
    quadWords[2 * *gifQuadCount].whole = ((unsigned long long (*)(int framePage))x3_gsMakeFrame)(0);
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_TEX0_1;
    quadWords[2 * *gifQuadCount].whole = x3_gsFramePageTexture(2, 1);
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_TEST_1;
    quadWords[2 * *gifQuadCount].whole = 0x3000D;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_ALPHA_1;
    quadWords[2 * *gifQuadCount].whole = ((s64)sBalloonPasteHeader.pasteAlpha << 32) | 100;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_PRIM;
    quadWords[2 * *gifQuadCount].whole = 342;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_RGBAQ;
    quadWords[2 * *gifQuadCount].whole = 0x80808080;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_UV;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole = __fixunssfdi(texHeader->uv[0] * 16.0f) | (__fixunssfdi(texHeader->uv[1] * 16.0f) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_XYZ3;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole = __fixunssfdi(sBalloonPasteHeader.rectOutMin.point.x) |
                      (__fixunssfdi(sBalloonPasteHeader.rectOutMin.point.y) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_UV;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole = __fixunssfdi(texHeader->uv[2] * 16.0f) | (__fixunssfdi(texHeader->uv[3] * 16.0f) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_XYZF2;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole = __fixunssfdi(sBalloonPasteHeader.rectOutMax.point.x) |
                      (__fixunssfdi(sBalloonPasteHeader.rectOutMax.point.y) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    x3_balloonTailPasteDraw(gifQuads, gifQuadCount);

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_TEST_1;
    quadWords[2 * *gifQuadCount].whole = 0x30000;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_ALPHA_1;
    quadWords[2 * *gifQuadCount].whole = 68;
    *gifQuadCount = *gifQuadCount + 1;

    if (((struct BalloonSourceWindow *)sBalloonPasteHeader.loadedFrom)->flags0 & 0x200) {
        x3_balloonPasteFlash(gifQuads, gifQuadCount, sBalloonPasteHeader.loadedFrom);
    }
}

struct BalloonRectRecord {
    unsigned int flags0;
    u8 unmodeled_04[0xC];
    s64 loadedValue;
    u8 unk_18[0x8];
    union BalloonPointPair rectMin; /* +0x20 */
    union BalloonPointPair rectMax; /* +0x28 */
    u8 unmodeled_30[0x4];
    f32 amplitude;          /* +0x34 */
    f32 progress;           /* +0x38 */
    unsigned int phaseBits; /* +0x3C */
    u8 unmodeled_40[0x4];
    unsigned int flags44; /* +0x44 */
    u8 unmodeled_48[0x48];
    f32 f90; /* +0x90 */
    f32 f94; /* +0x94 */
    u8 unmodeled_98[0x8];
    f32 fA0; /* +0xA0 */
    u8 unmodeled_A4[0x4];
    u8 marginX;
    u8 marginY;
};

typedef struct BalloonWindowRects {
    union BalloonPointPair rectOutMin; /* +0x00 */
    union BalloonPointPair rectOutMax; /* +0x08 */
    u8 tailPoint[0x10];                /* +0x10 */
    u8 tailPointWork[0x10];            /* +0x20 */
} BalloonWindowRects;

void x3_xglStudioSetActiveCameraMatrices(void);
s32 x3_xglProjectPointToGsScreen(f32 *outX, f32 *outY, const struct Vector4 *vertex);
void x3_balloonLoadRecord(struct BalloonSourceWindow *sourceWindow);

/* Converts an integer screen x to GS primitive coordinates: x * 16 + 0x7000 (12.4 fixed point). */
static inline int gsPrimitiveX(int x) {
    x <<= 4;
    x += 0x7000;
    return x;
}

/* Converts an integer screen y to GS primitive coordinates: y * 16 + 0x7200 (12.4 fixed point). */
static inline int gsPrimitiveY(int y) {
    y <<= 4;
    y += 0x7200;
    return y;
}

struct BalloonCentre {
    s64 align8[0];
    f32 x;
    f32 y;
};

/*
 * Fills the header block sBalloonPasteHeader from a rect record. flags44 bit 0x20 sets
 * hasTail and the tail point (projected by xglProjectPointToGsScreen, or from
 * f90/f94 through gsPrimitive when flags44 bit 0x400 is set). flags0 bits 1 and
 * 2 select either the plain rect copy or the rect lerp about the centre by
 * progress. The phase amplitude byte is written in both cases, then the record
 * is loaded through balloonLoadRecord.
 */
void x3_balloonShapeGrow(struct BalloonRectRecord *rectRecord, f32 progress) {
    struct BalloonTextHeader *headerWindow;
    struct BalloonCentre centre;
    f32 phaseAmount;
    f32 pasteScale;
    s32 phaseTopBits;
    unsigned int phaseBits;

    struct BalloonTextHeader *headerRects = &sBalloonPasteHeader;

    memset(headerRects, 0, 0x50);
    if (rectRecord->flags44 & 0x20) {
        headerRects->hasTail = 1;
        if (rectRecord->flags44 & 0x400) {
            headerRects->tailPoint.point.x = (f32)gsPrimitiveX((s32)rectRecord->f90);
            headerRects->tailPoint.point.y = (f32)gsPrimitiveY((s32)rectRecord->f94);
        } else {
            x3_xglStudioSetActiveCameraMatrices();
            if (x3_xglProjectPointToGsScreen(&headerRects->tailPoint.point.x, &headerRects->tailPoint.point.y,
                                          &rectRecord->f90) == 0) {
                headerRects->hasTail = 0;
            }
        }
    }
    if (!(rectRecord->flags0 & 6)) {
        ((BalloonWindowRects *)&gBalloonHeader)[0].rectOutMin = rectRecord->rectMin;
        ((BalloonWindowRects *)&gBalloonHeader)[0].rectOutMax.bits = rectRecord->rectMax.bits;
        headerWindow = (struct BalloonTextHeader *)&gBalloonHeader[-1];
        {
            unsigned int phaseBitsValue = rectRecord->phaseBits;
            s32 phaseSignedHigh = phaseBitsValue >> 24;
            if (phaseSignedHigh >= 0) {
                phaseAmount = (f32)phaseSignedHigh;
            } else {
                phaseAmount = (f32)(s32)((phaseSignedHigh & 1) | (phaseBitsValue >> 25));
                phaseAmount = phaseAmount + phaseAmount;
            }
        }
        pasteScale = phaseAmount * rectRecord->amplitude;
        headerWindow->pasteAlpha = (unsigned int)pasteScale;
    } else {
        if (rectRecord->flags44 & 0x20) {
            {
                struct BalloonTextHeader *pendingHeader = &sBalloonPasteHeader;
                centre = *(struct BalloonCentre *)&pendingHeader->tailPoint;
            }
        } else {
            centre.x = (rectRecord->rectMax.point.x + rectRecord->rectMin.point.x) * 0.5f;
            centre.y = (rectRecord->rectMax.point.y + rectRecord->rectMin.point.y) * 0.5f;
        }
        {
            struct BalloonTextHeader *outHeaderRects = &sBalloonPasteHeader;
            phaseBits = rectRecord->phaseBits;
            phaseTopBits = phaseBits >> 24;
            outHeaderRects->rectOutMin.point.x =
                (rectRecord->rectMin.point.x - centre.x) * rectRecord->progress + centre.x;
            outHeaderRects->rectOutMin.point.y =
                (rectRecord->rectMin.point.y - centre.y) * rectRecord->progress + centre.y;
            outHeaderRects->rectOutMax.point.x =
                (rectRecord->rectMax.point.x - centre.x) * rectRecord->progress + centre.x;
            outHeaderRects->rectOutMax.point.y =
                (rectRecord->rectMax.point.y - centre.y) * rectRecord->progress + centre.y;
            if (phaseTopBits >= 0) {
                phaseAmount = (f32)phaseTopBits;
            } else {
                phaseAmount = (f32)(s32)((phaseTopBits & 1) | (phaseBits >> 25));
                phaseAmount = phaseAmount + phaseAmount;
            }
            pasteScale = phaseAmount * rectRecord->amplitude * progress;
            outHeaderRects->pasteAlpha = (unsigned int)pasteScale;
        }
    }
    x3_balloonLoadRecord(rectRecord);
}

struct BalloonSineRecord {
    u8 unk_00[0x10];
    s64 loadedValue;
    u8 unk_18[0x8];
    f32 f20;
    f32 f24;
    f32 f28;
    f32 f2C;
    u8 unk_30[0x4];
    f32 f34;
    u8 unk_38[0x4];
    unsigned int phaseBits;
    u8 unk_40[0x68];
    u8 marginX;
    u8 marginY;
};

struct BalloonTextHeaderRects {
    u8 hasTail;
    u8 pasteAlpha;
    u8 unk_02[0x16];
    s64 loadedValue;
    u8 unk_20[0x10];
    f32 h30;
    f32 h34;
    f32 h38;
    f32 h3C;
    u8 unk_40[0x8];
    s8 marginX;
    s8 marginY;
    u8 unk_4A[2];
    void *loadedFrom;
};

void x3_balloonShapeFold(struct BalloonSineRecord *sineRecord, s32 spanTrim, f32 progress);

/*
 * Sets the four header rects from the sineRecord's f20..f2C around its centre; the
 * half span is trimmed by spanTrim and scaled by sin(progress * 3.14 - 1.57). The balloon
 * amount is written only once progress reaches 0.5. Then the sineRecord is loaded.
 */
void x3_balloonShapeFold(struct BalloonSineRecord *sineRecord, s32 spanTrim, f32 progress) {
    struct BalloonTextHeaderRects *headerWindow = (struct BalloonTextHeaderRects *)&gBalloonHeader[-1];
    f32 halfSpanWidth;
    f32 sine;
    f32 center;
    f32 sineOffset;
    f32 pasteAmount;

    memset(headerWindow, 0, 0x50);
    halfSpanWidth = ((sineRecord->f2C - sineRecord->f24) - (f32)spanTrim) * 0.5f;
    sine = sinf(progress * 3.14f - 1.57f);
    center = sineRecord->f2C - halfSpanWidth;
    sineOffset = halfSpanWidth * sine;
    headerWindow->h30 = sineRecord->f20;
    headerWindow->h38 = sineRecord->f28;
    headerWindow->h34 = center - sineOffset;
    headerWindow->h3C = center + sineOffset;
    if (progress >= 0.5f) {
        pasteAmount = (f32)(sineRecord->phaseBits >> 24) * sineRecord->f34 * sine;
        headerWindow->pasteAlpha = (u8)(unsigned int)pasteAmount;
    } else {
        headerWindow->pasteAlpha = 0;
    }
    x3_balloonLoadRecord(sineRecord);
}

void x3_scratchWindowMapSet(void *dest, void *source);
void x3_scratchWindowScreenToLocal(void *first, void *second);

/*
 * Loads a source window record into the balloon header block: resets the tail point,
 * copies the loaded value and marginX/marginY into the header block, converts the tail point into work page coordinates
 * when the header has a tail, and stores the record pointer.
 */
void x3_balloonLoadRecord(struct BalloonSourceWindow *sourceWindow) {
    s64 loadedValue;
    struct BalloonHeaderWindow *headerWindow;

    x3_scratchWindowMapSet(gBalloonHeader, &sourceWindow->loadedValue);
    headerWindow = (struct BalloonHeaderWindow *)&gBalloonHeader[-1];
    memset(&gBalloonHeader[-1].tailPoint, 0, 0x10);
    loadedValue = sourceWindow->loadedValue;
    headerWindow->loadedValue = loadedValue;
    if (headerWindow->hasTail != 0) {
        x3_scratchWindowScreenToLocal(&gBalloonHeader[-1].tailPointWork, &gBalloonHeader[0].tailPoint);
    }
    headerWindow->marginX = sourceWindow->marginX;
    headerWindow->marginY = sourceWindow->marginY;
    headerWindow->loadedFrom = sourceWindow;
}

/* One GS queue qword: the data word, then the register address word. */
typedef union GifRecord {
    struct {
        unsigned long long value;
        unsigned long long reg;
    } fields;
    unsigned long long words[2];
} GifRecord;

struct BalloonQueueRecord {
    unsigned int flags0;
    u8 unmodeled_04[0x34];
    f32 progress;           /* +0x38 */
    unsigned int phaseBits; /* +0x3C */
    u8 unmodeled_40[0x60];
    f32 fA0; /* +0xA0 */
    u8 unmodeled_A4[0x3];
    u8 mode; /* +0xA7 */
};

void x3_balloonFrameDraw(void *queue, s32 *queueCount, u8 *pending, u8 *previous, unsigned int phaseBits);
void x3_balloonShapeFoldNoTrim(s32 slotNumber, f32 value);
struct BalloonExpandRecord;
void x3_balloonShapeExpand(struct BalloonExpandRecord *expandRecord, f32 progress);

/*
 * Writes one balloon record into the GIF queue: first the shape update
 * chosen by flags0 (balloonShapeFold, balloonShapeExpand, balloonShapeFoldNoTrim or balloonShapeGrow),
 * then the fixed register pairs (regs 0x14, 0x4C from gsMakeFrame(2), 0x00, 0x01,
 * 0x0C, 0x04) and balloonFrameDraw for the tail point and its work page copy.
 */
void x3_balloonDrawToWorkPage(GifRecord *packetQueue, s32 *queueCount, struct BalloonQueueRecord *queueRecord) {
    if (queueRecord->flags0 & 0x10) {
        if (queueRecord->fA0 < 0.5f) {
            x3_balloonShapeFold((struct BalloonSineRecord *)queueRecord, queueRecord->mode, 1.0f - queueRecord->fA0);
        } else {
            x3_balloonShapeFold((struct BalloonSineRecord *)queueRecord, 0, queueRecord->fA0);
        }
    } else if (queueRecord->flags0 & 6) {
        if (queueRecord->flags0 & 0x40) {
            x3_balloonShapeExpand((struct BalloonExpandRecord *)queueRecord, queueRecord->progress);
        } else if (queueRecord->flags0 & 0x20) {
            x3_balloonShapeFoldNoTrim((s32)queueRecord, queueRecord->progress);
        } else {
            x3_balloonShapeGrow((struct BalloonRectRecord *)queueRecord, queueRecord->progress);
        }
    } else {
        x3_balloonShapeGrow((struct BalloonRectRecord *)queueRecord, 1.0f);
    }

    packetQueue[*queueCount].words[1] = 20;
    packetQueue[*queueCount].words[0] = 0;
    (*queueCount)++;
    packetQueue[*queueCount].words[1] = 76;
    packetQueue[*queueCount].words[0] = ((unsigned long long (*)(int framePage))x3_gsMakeFrame)(2);
    (*queueCount)++;
    packetQueue[*queueCount].words[1] = 0;
    packetQueue[*queueCount].words[0] = 6;
    (*queueCount)++;
    packetQueue[*queueCount].words[1] = 1;
    packetQueue[*queueCount].words[0] = 0;
    (*queueCount)++;
    packetQueue[*queueCount].words[1] = 12;
    packetQueue[*queueCount].words[0] = 0x71b06fb0;
    (*queueCount)++;
    packetQueue[*queueCount].words[1] = 4;
    packetQueue[*queueCount].words[0] = 0x8e009000ULL;
    (*queueCount)++;

    {
        /* kept: +0x10 and +0x20 are the tail point and its work page copy in the same block; typed gBalloonHeader
         * fields are NOTSTRICT */
        u8 *headerRects = &sBalloonPasteHeader.hasTail;

        x3_balloonFrameDraw(packetQueue, queueCount, headerRects + 0x10, headerRects[0] ? headerRects + 0x20 : 0,
                         queueRecord->phaseBits);
    }
}

struct BalloonFadeParams {
    u8 unmodeled_00[0x34];
    f32 scale; /* +0x34 */
    u8 unmodeled_38[0x4];
    unsigned int colour; /* +0x3C: the three fog channels, one per byte */
    u8 unmodeled_40[0x6A];
    s8 fadeTime; /* +0xAA */
};

/* The texture block of the balloon paste header (sBalloonPasteHeader viewed as struct BalloonTexBlock). */
static inline struct BalloonTexBlock *balloonTexBlock(void) {
    return (struct BalloonTexBlock *)&sBalloonPasteHeader;
}

f32 x3_cameraCurveSmoothStep(s32 value);

/* One fog channel: the byte already shifted left by 8, eased and mapped to 64..255. */
static inline unsigned int balloonFogChannel(s32 channelShifted) {
    return (unsigned int)(x3_cameraCurveSmoothStep(channelShifted) * 192.0f) + 64;
}

/*
 * Appends the fade quads: the fog colour from the three channels of fadeParams->colour,
 * the alpha and the inset from the fade progress (1 - fadeTime / 12), and the four
 * UV and rect pairs of the balloon texture block.
 */
void x3_balloonPasteFlash(void *gifQuads, s32 *gifQuadCount, struct BalloonFadeParams *fadeParams) {
    union BalloonQuadWord *quadWords = (union BalloonQuadWord *)gifQuads;
    f32 fade;
    unsigned int alpha;
    unsigned int colour;
    unsigned int red;
    unsigned int green;
    unsigned int blue;

    fade = 1.0f - fadeParams->fadeTime / 12.0f;
    alpha = (unsigned int)(fade * 96.0f * fadeParams->scale);
    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_TEX0_1;
    fade = 1.0f - fade * fade;
    fade = fade * 240.0f;
    quadWords[2 * *gifQuadCount].whole = x3_gsFramePageTexture(2, 1);
    *gifQuadCount = *gifQuadCount + 1;

    colour = fadeParams->colour;
    green = colour & 0xff00;
    blue = (colour >> 8) & 0xff00;
    red = balloonFogChannel((colour & 0xff) << 8);
    green = balloonFogChannel(green);
    blue = balloonFogChannel(blue);
    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_FOGCOL;
    if (red >= 256) {
        red = 255;
    }
    if (green >= 256) {
        green = 255;
    }
    if (blue >= 256) {
        blue = 255;
    }
    quadWords[2 * *gifQuadCount].whole = (blue << 16) | (green << 8) | red;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_PRIM;
    quadWords[2 * *gifQuadCount].whole = 382;
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_RGBAQ;
    quadWords[2 * *gifQuadCount].whole = (unsigned int)(alpha << 24);
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_UV;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole =
            __fixunssfdi(balloonTexBlock()->uv[0] * 16.0f) | (__fixunssfdi(balloonTexBlock()->uv[1] * 16.0f) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_XYZ3;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole =
            __fixunssfdi(balloonTexBlock()->rect[0] - fade) | (__fixunssfdi(balloonTexBlock()->rect[1] - fade) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_UV;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole =
            __fixunssfdi(balloonTexBlock()->uv[2] * 16.0f) | (__fixunssfdi(balloonTexBlock()->uv[3] * 16.0f) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_XYZF2;
    {
        union BalloonQuadWord *slot = (union BalloonQuadWord *)((s32)(*gifQuadCount << 4) + (uintptr_t)quadWords);
        slot->whole =
            __fixunssfdi(balloonTexBlock()->rect[2] + fade) | (__fixunssfdi(balloonTexBlock()->rect[3] + fade) << 16);
    }
    *gifQuadCount = *gifQuadCount + 1;

    quadWords[2 * *gifQuadCount + 1].whole = BALLOON_GS_REG_FOGCOL;
    quadWords[2 * *gifQuadCount].whole = BALLOON_GS_REG_PRIM;
    *gifQuadCount = *gifQuadCount + 1;
}

struct BalloonExpandRecord {
    unsigned int flags0;
    u8 unk_04[0xC];
    s64 loadedValue;
    u8 unk_18[0x8];
    f32 rectX0; /* +0x20 */
    f32 rectY0;
    f32 rectX1;
    f32 rectY1; /* +0x2C */
    u8 unk_30[0x4];
    f32 amplitude;          /* +0x34 */
    f32 progress;           /* +0x38 */
    unsigned int phaseBits; /* +0x3C */
    u8 unk_40[0x4];
    unsigned int flags44; /* +0x44 */
    u8 unk_48[0x48];
    f32 f90; /* +0x90 */
    f32 f94; /* +0x94 */
    u8 unk_98[8];
    f32 f_A0;
    u8 unk_A4[3];
    u8 modeA7;
    u8 marginX;
    u8 marginY;
};

struct BalloonTextHeaderExpand {
    u8 hasTail;
    u8 pasteAlpha;
    u8 unk_02[0x16];
    s64 loadedValue;
    u8 unk_20[0x10];
    f32 rectOutX0; /* +0x30 */
    f32 rectOutY0;
    f32 rectOutX1;
    f32 rectOutY1; /* +0x3C */
    f32 h40;
    f32 h44;
    s8 marginX;
    s8 marginY;
    u8 unk_4A[2];
    void *loadedFrom;
};

/*
 * Expands the header rect outwards by an offset that shrinks as progress grows
 * ((1 - progress)^2 * 640), writes the paste alpha byte from the phase amplitude,
 * then loads the record.
 */
void x3_balloonShapeExpand(struct BalloonExpandRecord *expandRecord, f32 progress) {
    struct BalloonTextHeaderExpand *headerRects = &sBalloonPasteHeader;
    unsigned int phaseBits;
    s32 phaseLow7;
    s32 phaseTopBits;
    f32 phaseScale;
    f32 pasteAmount;
    f32 rectInflate;
    s32 phaseAmountBits;

    memset(headerRects, 0, 0x50);
    phaseBits = expandRecord->phaseBits;
    phaseTopBits = phaseBits >> 24;
    if (phaseTopBits >= 0) {
        phaseScale = (f32)phaseTopBits;
    } else {
        phaseLow7 = phaseBits >> 25;
        phaseAmountBits = phaseTopBits & 1;
        phaseAmountBits |= phaseLow7;
        phaseScale = (f32)phaseAmountBits;
        phaseScale = phaseScale * 2.0f;
    }
    pasteAmount = phaseScale * expandRecord->progress * expandRecord->progress * expandRecord->amplitude;
    headerRects->pasteAlpha = (s8)(unsigned int)pasteAmount;
    rectInflate = 1.0f - expandRecord->progress;
    rectInflate = rectInflate * rectInflate;
    rectInflate = rectInflate * 640.0f;
    /* kept: the rect stores go through the global view; a headerRects pointer changes the emitted order */
    (*(struct BalloonTextHeaderExpand *)&sBalloonPasteHeader).rectOutX0 = expandRecord->rectX0 - rectInflate;
    (*(struct BalloonTextHeaderExpand *)&sBalloonPasteHeader).rectOutY0 = expandRecord->rectY0 - rectInflate;
    (*(struct BalloonTextHeaderExpand *)&sBalloonPasteHeader).rectOutX1 = expandRecord->rectX1 + rectInflate;
    (*(struct BalloonTextHeaderExpand *)&sBalloonPasteHeader).rectOutY1 = expandRecord->rectY1 + rectInflate;
    x3_balloonLoadRecord(expandRecord);
}

/* Balloon vertical fold of the record slotNumber at progress, with no span trim (balloonShapeFold with trim 0). */
void x3_balloonShapeFoldNoTrim(s32 slotNumber, f32 progress) {
    x3_balloonShapeFold(slotNumber, 0, progress);
}

/* Empty hook: intentionally has no body. */
void x3_balloonEmptyHook(void) {}

/* .bss, autobss: the uninitialized data of this file, in address order. */
static struct BalloonTextHeader sBalloonPasteHeader;
