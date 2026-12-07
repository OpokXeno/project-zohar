#include "common.h"
#include "main/portraitCell.h"

#include "gs.h"
#include "main/fontSprite.h"
#include "main/xgl_direct_queue.h"
typedef signed char s8;

typedef unsigned char u8;

typedef unsigned int u32;

typedef int s32;

const s8 x3_gPortraitCellIndexTable[24] = {
    -1, 0, 6, 3, 4, 1, 5, 2, 8, 9, 7, -1, -1, 10, 11, 12, 13, -1, 0, 0, 0, 0, 0, 0,
};

/* Maps a character number (0..0x15) to its portrait cell index in the atlas, or -1 when the character has no portrait.
 */
s8 x3_portraitCellIndexGet(u32 characterNumber) {
    if (!(characterNumber < 0x16U)) {
        return -1;
    }
    return x3_gPortraitCellIndexTable[characterNumber];
}

const u8 x3_gPortraitPaletteOffsetTable[16] = {
    40, 44, 56, 60, 72, 76, 88, 92, 84, 80, 0, 0, 0, 0, 0, 0,
};

/* Palette offset of a portrait cell: the entry of its pair (cells 2n and 2n+1 share a palette) plus 0x320. */
s32 x3_portraitPaletteOffsetGet(s32 cellIndex) {
    return x3_gPortraitPaletteOffsetTable[cellIndex >> 1] + 0x320;
}

const u8 x3_gPortraitCropRowTable[24] = {
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 0, 0, 0, 0, 0, 0,
};

/* Row base of the 48-row crop of a portrait cell: 8 for the cells 0 to 17. */
u8 x3_portraitCropRowGet(s32 cellIndex) {
    return x3_gPortraitCropRowTable[cellIndex];
}

const u8 x3_gPortraitSmallCropRowTable[32] = {
    10, 10, 10, 10, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* Row base of the 43-row crop of a portrait cell: 10 for the cells 0 to 3, 8 for the cells 4 to 17. */
u8 x3_portraitSmallCropRowGet(s32 cellIndex) {
    return x3_gPortraitSmallCropRowTable[cellIndex];
}

extern u16 gFontClutBase[];

typedef struct GifRecord {
    u64 packedValue;
    u64 gsRegister;
} GifRecord;

#define GIF_PUT(cursor, registerValue, registerAddress)                                                                \
    (cursor)->packedValue = (registerValue);                                                                           \
    (cursor)->gsRegister = (registerAddress);                                                                          \
    (cursor)++

extern GifRecord *x3_xglDirectQueueBuffer;
extern s32 x3_xglDirectQueueCount;
void x3_xglDirectQueueSubmitRef(void);

#define GS_TEX2_1 0x16

/* Adds the records written since queueWriteStart to the direct queue count, then submits the queue. */
static inline void queueCommit(GifRecord *gifCursor, GifRecord *queueWriteStart) {
    QUEUE_COUNT += ((u32)gifCursor - (u32)queueWriteStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

void x3_nmlPacketGsInit(void);
int x3_xglFontGetDepthIndex(void);
/* Draws one portrait cell, 32 pixels wide and height rows high, at origin: the atlas picture (cell index 0 or more,
 * starting at row rowBase of its cell) or a black rectangle (-1). Then the dark frame: six black lines (two on the
 * top edge, left and right edges, two on the bottom edge). */
void x3_portraitDrawCell(ScreenPoint *origin, s32 cellIndex, s32 rowBase, s32 height) {
    s32 savedMask = x3_xglFontGetStateMask();
    s32 atlasU;
    s32 atlasV;
    GifRecord *gifCursor;
    GifRecord *queueWriteStart;

    if (cellIndex >= 0) {
        atlasU = (cellIndex & 7) * 32 + 256;
        atlasV = (cellIndex >> 3) * 64 + rowBase;
        x3_nmlPacketGsInit();
        queueWriteStart = gifCursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        GIF_PUT(gifCursor,
                GS_SET_TEX0(0, 0, GS_PSMT8, 0, 0, 0, 0, gFontClutBase[0] * 32 + x3_portraitPaletteOffsetGet(cellIndex), 0,
                            0, 0, 1),
                GS_TEX2_1);
        GIF_PUT(gifCursor, GS_PRIM_TEXTURED_SPRITE, GS_PRIM);
        GIF_PUT(gifCursor, GS_SET_CLAMP(2, 2, atlasU, atlasU + 31, atlasV, atlasV + height - 1), GS_CLAMP_1);
        atlasU <<= 4;
        atlasV <<= 4;
        height <<= 4;
        GIF_PUT(gifCursor, GS_SET_UV(atlasU, atlasV), GS_UV);
        GIF_PUT(gifCursor, GS_SET_XYZ(origin->x, origin->y, x3_xglFontGetDepthIndex()), GS_XYZ2);
        atlasU += 512;
        atlasV += height;
        GIF_PUT(gifCursor, GS_SET_UV(atlasU, atlasV), GS_UV);
        GIF_PUT(gifCursor, GS_SET_XYZ(origin->x + 512, origin->y + height, x3_xglFontGetDepthIndex()), GS_XYZ2);
        queueCommit(gifCursor, queueWriteStart);
    } else {
        height <<= 4;
        x3_fontQueueColorState(0x80000000);
        x3_fontQueueSprite(origin->x, origin->y, origin->x + 512, origin->y + height);
    }
    x3_fontQueueColorState(0x80000000);
    x3_fontQueueLine(origin->x, origin->y, origin->x + 512, origin->y);
    x3_fontQueueLine(origin->x, origin->y + 16, origin->x + 512, origin->y + 16);
    x3_fontQueueLine(origin->x, origin->y, origin->x, origin->y + height);
    x3_fontQueueLine(origin->x + 496, origin->y, origin->x + 496, origin->y + height);
    x3_fontQueueLine(origin->x, origin->y + height - 32, origin->x + 496, origin->y + height - 32);
    x3_fontQueueLine(origin->x, origin->y + height - 16, origin->x + 496, origin->y + height - 16);
    x3_fontQueueColorState(savedMask);
}

/* Draws the full 64-row portrait of a character number at drawTarget. */
void x3_portraitDrawFull(ScreenPoint *drawTarget, s32 characterNumber) {
    s32 cellIndex;
    cellIndex = x3_portraitCellIndexGet(characterNumber);
    x3_portraitDrawCell(drawTarget, cellIndex, 0, 0x40);
}

/* Draws a 48-row crop of the portrait of a character number; the crop starts rowBase (8) rows below the top. */
void x3_portraitDrawCrop48(ScreenPoint *drawTarget, s32 characterNumber) {
    s32 cellIndex;
    s32 rowBase;

    cellIndex = x3_portraitCellIndexGet(characterNumber);
    rowBase = x3_portraitCropRowGet(cellIndex);
    x3_portraitDrawCell(drawTarget, cellIndex, rowBase, 0x30);
}

/* Draws a 43-row crop of the portrait of a character number; the crop starts rowBase (10 or 8) rows below the top. */
void x3_portraitDrawCrop43(ScreenPoint *drawTarget, s32 characterNumber) {
    s32 cellIndex;
    s32 rowBase;

    cellIndex = x3_portraitCellIndexGet(characterNumber);
    rowBase = x3_portraitSmallCropRowGet(cellIndex);
    x3_portraitDrawCell(drawTarget, cellIndex, rowBase, 0x2B);
}

/* Draws one 32-row half of a portrait cell for the pair number n (1-based; 0 draws nothing): the cell is
 * ((n - 1) >> 1) + 14, the top half for an odd n and the bottom half for an even n. */
void x3_portraitDrawPairHalf(ScreenPoint *drawTarget, s32 pairNumber) {
    s32 zeroBasedPair;

    zeroBasedPair = pairNumber - 1;
    if (pairNumber != 0) {
        x3_portraitDrawCell(drawTarget, (zeroBasedPair >> 1) + 0xE, (~pairNumber & 1) << 5, 0x20);
    }
}
