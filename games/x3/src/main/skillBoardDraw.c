#include "common.h"

#include "shared.h"
#include "vu0_macro.h"
#include "gs.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/menuStatusWindows.h"
#include "main/equipSkill.h"
typedef struct DirectQueueQuad {
    unsigned long long lo;
    unsigned long long hi;
} DirectQueueQuad;

typedef int s32;

typedef struct SkillBoardCellsView {
    unsigned char unmodeled_00[0x40];
    s32 slotSource;
    s32 passMode;
    s32 passCell;
    unsigned char unmodeled_4c[4];
    s32 flags50;
} SkillBoardCellsView;

/* The video mode page words the font code reads; one object, gRenderStateBlock. */
typedef struct VideoModePages {
    u16 unmodeled_00[4];
    u16 zBufferPage;
    u16 unmodeled_0A[2];
    u16 texturePage;
    unsigned char unmodeled_10[2];
    u16 unmodeled_12;
} VideoModePages;

extern VideoModePages x3_gRenderStateBlock;
extern int x3_xglDirectQueueCount;
extern DirectQueueQuad *x3_xglDirectQueueBuffer;
void x3_fontQueueFrameBuffer(s32 value, s32 zero);
void x3_fontQueueSpriteReset(void);
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
s32 x3_slotKindFromMode(s32 slotSource, s32 mode);
s32 x3_fontQueueDisplayFrameBuffer(void);
s32 x3_skillBoardCellsRender(s32 boardHandle, s32 pass);

/* Pass drawPass (0: pages 0 and 1, 1: pages 2 and 3) of the skill board: renders the skill cells of two pages into the
 * offscreen page gRenderStateBlock.texturePage (FRAME_1 is switched to it and back), one cell per slot cell of the two
 * slot modes. */
s32 x3_skillBoardCellsRender(s32 boardHandle, s32 drawPass) {
    SkillBoardCellsView *cellsView = (SkillBoardCellsView *)boardHandle;
    ScreenPoint cursor;
    unsigned long long *gifWrite;
    unsigned long long *gifStart;
    s32 queueIndex;
    s32 slotMode;
    s32 passIndex;
    s32 cellIndex;
    s32 cellsDrawn;
    s32 slotCellCount;
    s32 isPassCell;
    s32 slotSource;
    s32 slotCellIndex;
    s32 gifOriginX;

    slotMode = drawPass != 0 ? 2 : 0;
    x3_fontQueueFrameBuffer(x3_gRenderStateBlock.texturePage, 0);
    x3_fontQueueSpriteReset();
    x3_xglFontSetAlphaScale(128);
    x3_fontQueueColorState(0x80808080);
    x3_nmlPacketGsInit();
    gifOriginX = x3_gRenderStateBlock.unmodeled_12 << 5;
    queueIndex = x3_xglDirectQueueCount;
    gifWrite = (unsigned long long *)&x3_xglDirectQueueBuffer[queueIndex];
    gifStart = gifWrite;
    gifWrite[1] = 6;
    gifWrite[0] =
        0x29340000 | gifOriginX | ((unsigned long long)gifOriginX << 37) | ((unsigned long long)0x20000006 << 32);
    gifWrite += 2;
    x3_xglDirectQueueCount = queueIndex + (((unsigned int)gifWrite - (unsigned int)gifStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    cursor.x = 0x73F8;
    cursor.y = 0x7478;
    cellsDrawn = 0;
    for (passIndex = 0; passIndex < 2; passIndex++, slotMode++) {
        slotCellCount = x3_slotKindFromMode(cellsView->slotSource, slotMode);
        for (cellIndex = 0; cellIndex < slotCellCount; cellIndex++) {
            if (drawPass == 0 || cellIndex != 0) {
                slotSource = cellsView->slotSource;
                slotCellIndex = slotMode * 8 + cellIndex;
                isPassCell = 0;
                if (cellsView->passMode == slotMode) {
                    isPassCell = cellsView->passCell == cellIndex;
                }
                x3_skillBoardCellDraw(&cursor, slotSource, slotCellIndex, isPassCell | (cellsView->flags50 * 2));
            }
            cellsDrawn++;
            cursor.x += 0x800;
            if ((cellsDrawn & 3) == 0) {
                cursor.x = 0x73F8;
                cursor.y += 0x500;
            }
        }
    }
    return x3_fontQueueDisplayFrameBuffer();
}

s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);
s32 x3_xglFontScaleColorAlpha(unsigned int color);

typedef union GifRecord {
    struct {
        x3_u64 value;
        x3_u64 reg;
    } fields;
    x3_u64 words[2];
} GifRecord;

#define GIF_PUT(record, registerValue, registerAddress)                                                                \
    (record)->words[0] = (registerValue);                                                                              \
    (record)->words[1] = (registerAddress);                                                                            \
    (record)++
#define FLOAT_WORD(value) (*(s32 *)&(value))
#define GS_STView(st) ((x3_u64)FLOAT_WORD((st).x) | (x3_u64)FLOAT_WORD((st).y) << 32)
#define GS_XYZ(vertex) ((x3_u64)(vertex).x | (x3_u64)(vertex).y << 16 | (x3_u64)(vertex).z << 32)
#define GS_RGBAQView(rgba, vertex) ((x3_u64)(rgba) | (x3_u64)FLOAT_WORD((vertex).w) << 32)

/* Draws one skill cell as a perspective quad: the 128x80 texels at (texelU, texelV) of the offscreen cell page, grey
 * level as its colour; the whole quad is dropped when any corner is clipped. */
void x3_skillBoardCellQuadDraw(const Vector4 *position, s32 texelU, s32 texelV, s32 grayLevel) {
    Vector4 corner[4];
    ScreenVector4 screen[4];
    Vector4 st[4];
    GifRecord *record;
    GifRecord *gifRecordsFrom;
    float *stWord;
    float *screenW;
    s32 i;
    s32 queueCount;
    unsigned int rgba;

    corner[0].x = position->x - 1.6f;
    corner[0].y = position->y + 1.0f;
    corner[0].z = position->z;
    corner[0].w = position->w;
    corner[1].x = position->x + 1.6f;
    corner[1].y = position->y + 1.0f;
    corner[1].z = position->z;
    corner[1].w = position->w;
    corner[2].x = position->x + 1.6f;
    corner[2].y = position->y - 1.0f;
    corner[2].z = position->z;
    corner[2].w = position->w;
    corner[3].x = position->x - 1.6f;
    corner[3].y = position->y - 1.0f;
    corner[3].z = position->z;
    corner[3].w = position->w;
    if (x3__CurRotTransPersClipScreen(&screen[0], &corner[0]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[1], &corner[1]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[2], &corner[2]) != 0) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[3], &corner[3]) != 0) {
        return;
    }
    st[0].x = st[3].x = (float)texelU / 512.0f;
    st[1].x = st[2].x = ((float)texelU + 128.0f) / 512.0f;
    st[0].y = st[1].y = (float)texelV / 512.0f;
    st[2].y = st[3].y = ((float)texelV + 80.0f) / 512.0f;
    stWord = &st[0].y;
    screenW = &screen[0].w;
    for (i = 3; i >= 0; i--) {
        stWord[-1] *= *screenW;
        stWord[0] *= *screenW;
        stWord += 4;
        screenW += 4;
    }
    rgba = x3_xglFontScaleColorAlpha((x3_s64)grayLevel | ((x3_s64)grayLevel << 16 | (x3_s64)grayLevel << 8) | 0x80000000L);
    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    record = (GifRecord *)&x3_xglDirectQueueBuffer[queueCount];
    gifRecordsFrom = record;
    GIF_PUT(record,
            10UL | (x3_u64)texelU << 4 | (x3_u64)(texelU + 127) << 14 | (x3_u64)texelV << 24 |
                (x3_u64)(texelV + 79) << 34,
            8);
    GIF_PUT(record, 0x5D, 0);
    GIF_PUT(record, GS_RGBAQView(rgba, screen[0]), 1);
    GIF_PUT(record, GS_STView(st[0]), 2);
    GIF_PUT(record, GS_XYZ(screen[0]), 5);
    GIF_PUT(record, GS_RGBAQView(rgba, screen[1]), 1);
    GIF_PUT(record, GS_STView(st[1]), 2);
    GIF_PUT(record, GS_XYZ(screen[1]), 5);
    GIF_PUT(record, GS_RGBAQView(rgba, screen[2]), 1);
    GIF_PUT(record, GS_STView(st[2]), 2);
    GIF_PUT(record, GS_XYZ(screen[2]), 5);
    GIF_PUT(record, GS_RGBAQView(rgba, screen[3]), 1);
    GIF_PUT(record, GS_STView(st[3]), 2);
    GIF_PUT(record, GS_XYZ(screen[3]), 5);
    x3_xglDirectQueueCount = queueCount + (((unsigned int)record - (unsigned int)gifRecordsFrom) >> 4);
    x3_xglDirectQueueSubmitRef();
}

typedef struct FontGifRecord {
    u64 value;
    u64 address;
} FontGifRecord;

typedef union LineGifRecord {
    u64 words[2];
} LineGifRecord;

#define GS_POINT(x, y, z) ((u64)(x) | (u64)(y) << 16 | (u64)(z) << 32)
#define DRAW_LINE(points, offsetX, offsetY, rgba)                                                                      \
    {                                                                                                                  \
        LineGifRecord *record;                                                                                         \
        LineGifRecord *gifRecordsFrom;                                                                                 \
        int queueCount;                                                                                                \
                                                                                                                       \
        x3_nmlPacketGsInit();                                                                                             \
        queueCount = x3_xglDirectQueueCount;                                                                              \
        gifRecordsFrom = record = (LineGifRecord *)&((FontGifRecord *)x3_xglDirectQueueBuffer)[queueCount];               \
        GIF_PUT(record, (u64)(u32)(rgba), 1);                                                                          \
        GIF_PUT(record, 0x41, 0);                                                                                      \
        GIF_PUT(record, GS_POINT((points)[0].x offsetX, (points)[0].y offsetY, (points)[0].z), 5);                     \
        GIF_PUT(record, GS_POINT((points)[1].x offsetX, (points)[1].y offsetY, (points)[1].z), 5);                     \
        x3_xglDirectQueueCount = queueCount + (((u32)record - (u32)gifRecordsFrom) >> 4);                                 \
        x3_xglDirectQueueSubmitRef();                                                                                     \
    }

typedef union LineStep {
    int value;
    float unknownFloat;
} LineStep;

/* Draws a line between two projected ends, with fading copies every 8 units on horizontal and vertical lines (the glow
 * of the board lines); slanted lines get none. */
void x3_skillBoardLineSegmentDraw(Vector4 *ends, u32 rgba, int stepDirMask) {
    ScreenVector4 screen[2];
    LineStep stepX[2];
    LineStep stepY[2];
    int i;
    int distance;
    int alpha;

    stepX[0].value = stepX[1].value = stepY[0].value = stepY[1].value = 0;
    if (ends[0].x > ends[1].x) {
        if (stepDirMask & 2) {
            stepX[0].value = -1;
        }
        if (stepDirMask & 1) {
            stepX[1].value = 1;
        }
    }
    if (ends[0].x < ends[1].x) {
        if (stepDirMask & 1) {
            stepX[0].value = 1;
        }
        if (stepDirMask & 2) {
            stepX[1].value = -1;
        }
    }
    if (ends[0].y > ends[1].y) {
        if (stepDirMask & 8) {
            stepY[0].value = -1;
        }
        if (stepDirMask & 4) {
            stepY[1].value = 1;
        }
    }
    if (ends[0].y < ends[1].y) {
        if (stepDirMask & 4) {
            stepY[0].value = 1;
        }
        if (stepDirMask & 8) {
            stepY[1].value = -1;
        }
    }
    for (i = 0; i < 2; i++) {
        ends[i].x += stepX[i].value * 0.8f;
        ends[i].y += stepY[i].value * 0.8f;
    }
    if (x3__CurRotTransPersClipScreen(&screen[0], &ends[0])) {
        return;
    }
    if (x3__CurRotTransPersClipScreen(&screen[1], &ends[1])) {
        return;
    }
    alpha = rgba >> 24;
    DRAW_LINE(screen, , , rgba);
    rgba &= 0xFFFFFF;
    distance = 8;
    for (i = 0; i < 7; i++) {
        alpha >>= 1;
        if (ends[0].y == ends[1].y) {
            DRAW_LINE(screen, , +distance, rgba | (alpha << 24));
            DRAW_LINE(screen, , -distance, rgba | (alpha << 24));
        }
        if (ends[0].x == ends[1].x) {
            DRAW_LINE(screen, +distance, , rgba | (alpha << 24));
            DRAW_LINE(screen, -distance, , rgba | (alpha << 24));
        }
        distance += 8;
    }
}

typedef struct SkillBoardCameraView {
    Vector4 previousPosition; /* +0x00 */
    Vector4 anchor;           /* +0x10 */
    Vector4 previousRotation; /* +0x20 */
    Vector4 offset;           /* +0x30 */
    int character;
    int unmodeled_44;
    int unmodeled_48;
    int fixedAnchor; /* +0x4C: nonzero takes the fixed anchor (14, -16, 31) */
} SkillBoardCameraView;

void x3_skillBoardCellPosition(float *destination, int first, int second);
int x3_colorModulateByte(int value, u8 alpha);

/* Draws one connecting line (or its mirrored pair) between two cells of the skill board, with the alpha of the row.
   fromPageRow and toPageRow are { page, row } pairs. */
void x3_skillBoardGridSegmentDraw(SkillBoardCameraView *board, int *fromPageRow, int *toPageRow, int rowAlpha) {
    Vector4 corners[2];
    Vector4 mirror[2];
    int stepDirMask;
    int highlight;
    int modulateLevel;
    u32 rgbaAlpha;
    int rgbaq;
    float midY;
    Vector4 *secondCorner;
    int isLastRow;

    stepDirMask = 3;
    x3_skillBoardCellPosition(&corners[0].x, fromPageRow[0], toPageRow[0]);
    secondCorner = &corners[1];
    x3_skillBoardCellPosition(&secondCorner->x, fromPageRow[1], toPageRow[1]);
    isLastRow = (toPageRow[1] == 7);
    highlight = x3_skillBoardRowAvailable(board->character, fromPageRow[1], toPageRow[1]);
    if (!isLastRow) {
        if (toPageRow[0] == 0) {
            stepDirMask = 1;
            corners[1].y = corners[0].y;
        }
    }
    modulateLevel = (highlight != 0) ? 160 : 32;
    rgbaAlpha = (u32)x3_xglFontScaleAlpha(x3_colorModulateByte(modulateLevel, rowAlpha));
    if (fromPageRow[0] != 0) {
        rgbaq = (int)(((u64)rgbaAlpha << 24) | 0x7F285D);
    } else {
        rgbaq = (int)(((u64)rgbaAlpha << 24) | 0x5D317F);
    }
    if (toPageRow[1] == 7) {
        rgbaq = (int)(((u64)rgbaAlpha << 24) | 0x73665C);
    }
    if (toPageRow[0] == toPageRow[1]) {
        mirror[0] = corners[0];
        mirror[1] = *secondCorner;
        midY = (mirror[0].y + mirror[1].y) * 0.5f;
        mirror[1].y = midY;
        if (midY < mirror[0].y) {
            stepDirMask |= 8;
        } else {
            stepDirMask |= 4;
        }
        x3_skillBoardLineSegmentDraw(mirror, rgbaq, stepDirMask);
    } else {
        x3_skillBoardLineSegmentDraw(corners, rgbaq, stepDirMask);
    }
}

typedef struct SkillBoardGridView {
    Vector4 previousPosition; /* +0x00 */
    Vector4 anchor;           /* +0x10 */
    Vector4 previousRotation; /* +0x20 */
    Vector4 offset;           /* +0x30 */
    int character;
    int unmodeled_44;
    int unmodeled_48;
    int fixedAnchor; /* +0x4C: nonzero takes the fixed anchor (14, -16, 31) */
    unsigned char unmodeled_50[8];
    short unmodeled_58; /* +0x58: halfword compared against 1024 and 3072 */
} SkillBoardGridView;

void x3__CurMatrixSet(void *matrix);
void x3__CurSetViewScaleTrans(void *scale, void *trans);
s32 x3_xglFontGetAlphaScale();
int x3_skillBoardLastRowNodeTest(int character, int page);

#define GIF_PUTView(record, registerValue, registerAddress)                                                            \
    (record)->value = (registerValue);                                                                                 \
    (record)->address = (registerAddress);                                                                             \
    (record)++

/* Alpha of one grid cell: 0x80 unless the row is 7. On row 7 it is closedAlpha, except when the last-row node test
   passes: then the halfword at +0x58 decides (below 0x400 closedAlpha, below 0xC00 (0x1400 - value) >> 4, else 0x80)
   when the page matches the board's +0x44 page, and 0x80 otherwise. */
static inline int gridCellAlpha(SkillBoardGridView *record, int page, int row, int closedAlpha) {
    int alpha = 0x80;

    if (row == 7) {
        if (x3_skillBoardLastRowNodeTest(record->character, page)) {
            alpha = record->unmodeled_58;
            if (page == record->unmodeled_44) {
                if (alpha < 0x400) {
                    alpha = closedAlpha;
                } else if (alpha < 0xC00) {
                    alpha = (0x1400 - alpha) >> 4;
                } else {
                    alpha = 0x80;
                }
            } else {
                alpha = 0x80;
            }
        } else {
            alpha = closedAlpha;
        }
    }
    return alpha;
}

void x3_skillBoardGridDraw(SkillBoardGridView *record, int pass);

/* Pass pass of the skill board on screen: sets up the camera and the GS state, draws the connecting lines (pass 0 only)
 * and then the cell quads. */
void x3_skillBoardGridDraw(SkillBoardGridView *record, int pass) {
    FontGifRecord *packet;
    FontGifRecord *packetsFrom;
    XglCamera *camera;
    int fromPageRow[2];
    int toPageRow[2];
    Vector4 position;
    int slotPairRound;
    int slot;
    int row;
    int rowCount;
    int alpha;
    int cellIndex;
    int fontAlpha;

    camera = x3_xglStudioGetCamera2(1);
    x3__CurMatrixSet((u8 *)camera + 0x470);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    x3_nmlPacketGsInit();
    packetsFrom = packet = &((FontGifRecord *)x3_xglDirectQueueBuffer)[x3_xglDirectQueueCount];
    GIF_PUTView(packet, 0x30000, 0x47);
    GIF_PUTView(packet, (u64)x3_gRenderStateBlock.zBufferPage | 0x101000000, 0x4E);
    GIF_PUTView(packet, (u64)(0x24020000 | x3_gRenderStateBlock.texturePage << 5) | (u64)0xC800 << 19, 6);
    GIF_PUTView(packet, 0x60, 0x14);
    fontAlpha = x3_xglFontGetAlphaScale() & 0xFF;
    GIF_PUTView(packet, (u64)(u32)fontAlpha << 32 | 0x48, 0x42);
    x3_xglDirectQueueCount += ((u32)packet - (u32)packetsFrom) >> 4;
    x3_xglDirectQueueSubmitRef();
    if (!pass) {
        toPageRow[0] = toPageRow[1] = 1;
        fromPageRow[0] = 0;
        fromPageRow[1] = 1;
        slot = 0;
        x3_skillBoardGridSegmentDraw(record, fromPageRow, toPageRow, 0x80);
        fromPageRow[0] = 1;
        fromPageRow[1] = 0;
        x3_skillBoardGridSegmentDraw(record, fromPageRow, toPageRow, 0x80);
        for (slotPairRound = 0; slotPairRound < 2; slotPairRound++, slot++) {
            fromPageRow[0] = fromPageRow[1] = slot;
            for (row = 2, rowCount = x3_slotKindFromMode(record->character, slot); row < rowCount; row++) {
                toPageRow[0] = row - 1;
                toPageRow[1] = row;
                alpha = gridCellAlpha(record, slot, row, 0x20);
                x3_skillBoardGridSegmentDraw(record, fromPageRow, toPageRow, alpha);
            }
            if (!(slot & 1)) {
                toPageRow[0] = 0;
                toPageRow[1] = 1;
                x3_skillBoardGridSegmentDraw(record, fromPageRow, toPageRow, 0x80);
            }
        }
    }
    {
        FontGifRecord *cellPacket;
        FontGifRecord *cellPacketsFrom;

        x3_nmlPacketGsInit();
        slot = pass ? 2 : 0;
        cellPacketsFrom = cellPacket = &((FontGifRecord *)x3_xglDirectQueueBuffer)[x3_xglDirectQueueCount];
        fontAlpha = x3_xglFontGetAlphaScale() & 0xFF;
        GIF_PUTView(cellPacket, (u64)(u32)fontAlpha << 32 | 0x68, 0x42);
        x3_xglDirectQueueCount += ((u32)cellPacket - (u32)cellPacketsFrom) >> 4;
        x3_xglDirectQueueSubmitRef();
    }
    cellIndex = 0;
    for (slotPairRound = 0; slotPairRound < 2; slotPairRound++, slot++) {
        for (row = 0, rowCount = x3_slotKindFromMode(record->character, slot); row < rowCount; row++, cellIndex++) {
            int isOuterSlot = slot < 2;

            if (row >= 7 && !isOuterSlot) {
                continue;
            }
            if (row == 0 && slot > 0) {
                continue;
            }
            x3_skillBoardCellPosition(&position.x, slot, row);
            alpha = gridCellAlpha(record, slot, row, 0x14);
            if (x3_skillBoardRowVisible(record->character, slot, row)) {
                x3_skillBoardCellQuadDraw(&position.x, (cellIndex & 3) * 128, (cellIndex >> 2) * 80, alpha);
            }
        }
    }
}

void x3_xglVectorLength(float *destination, const Vector4 *vector);

/* One spring step of a point toward its anchor: the scaled offset to the anchor, then a 0.998 Verlet update from
 * previous. */
void x3_skillBoardSpringStep(Vector4 *point, Vector4 *previous, const Vector4 *anchor, float scale) {
    DoublewordAlignedVector4 toAnchor;
    float length;

    Vu0SubVectorXYZ(&toAnchor, anchor, point);
    x3_xglVectorLength(&length, &toAnchor);
    if (length > 0.002f) {
        toAnchor.x *= scale;
        toAnchor.y *= scale;
        toAnchor.z *= scale;
    } else {
        toAnchor = x3_gDefaultSpringOffset;
    }
    point->x += toAnchor.x;
    point->y += toAnchor.y;
    point->z += toAnchor.z;
    point->x += (point->x - previous->x) * 0.998f;
    point->y += (point->y - previous->y) * 0.998f;
    point->z += (point->z - previous->z) * 0.998f;
    *previous = *point;
}

void x3_skillBoardAnchorUpdate(SkillBoardCameraView *record);

/* Sets the anchor of the skill board camera (the fixed overview point, or the position of the selected cell) and steps
 * the studio camera travel position and rotation toward it. */
void x3_skillBoardAnchorUpdate(SkillBoardCameraView *record) {
    XglCamera *camera;
    float sample[2];
    float scale;

    camera = x3_xglStudioGetCamera2(1);
    if (record->fixedAnchor != 0) {
        record->anchor.x = 14.0f;
        record->anchor.y = -16.0f;
        do { /* kept: this empty do/while(0) decides the emitted store order */
        } while (0);
        record->anchor.z = 31.0f;
        record->offset.x = 0.5f;
    } else {
        x3_skillBoardCellPosition(sample, record->unmodeled_44, record->unmodeled_48);
        record->anchor.x = sample[0];
        record->anchor.y = sample[1] - 1.0f;
        record->anchor.z = 16.0f;
        record->offset.x = 0.0f;
    }
    record->offset.y = 0.0f;
    record->offset.z = 0.0f;
    do { /* kept: this empty do/while(0) decides the emitted store order */
    } while (0);
    scale = 0.03f;
    x3_skillBoardSpringStep(&camera->travel.position, &record->previousPosition, &record->anchor, scale);
    x3_skillBoardSpringStep(&camera->travel.rotation, &record->previousRotation, &record->offset, scale);
}

/* Draws the skill board of the main menu: both passes (cells into the offscreen page, then the lines and quads),
 * keeping the alpha scale saved around the cell renders. */
void x3_skillBoardDrawPasses(s32 boardHandle) {
    s32 savedAlphaScale;

    savedAlphaScale = x3_xglFontGetAlphaScale();
    x3_skillBoardAnchorUpdate(boardHandle);
    x3_skillBoardCellsRender(boardHandle, 0);
    x3_xglFontSetAlphaScale(savedAlphaScale);
    x3_skillBoardGridDraw(boardHandle, 0);
    x3_skillBoardCellsRender(boardHandle, 1);
    x3_xglFontSetAlphaScale(savedAlphaScale);
    x3_skillBoardGridDraw(boardHandle, 1);
    x3_fontQueueSpriteBlack();
}
