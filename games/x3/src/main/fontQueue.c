#include "common.h"

#include "gs.h"
#include "main/xgl_direct_queue.h"
#include "main/fontQueue.h"

extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;

typedef int s32;

extern s32 x3_gFontStateMask;
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
int x3_fontColorModulateRgba(int mask);

typedef unsigned int u32;

/* Font colour setup: stores the font state mask, queues ALPHA and RGBAQ (the converted colour) and submits the queue.
 */
void x3_fontQueueColorState(int mask) {
    int queueCount;
    u64 *cursor;
    u64 *queueStart;
    int fontColor;

    x3_gFontStateMask = mask;
    fontColor = x3_fontColorModulateRgba(mask);
    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueCount];
    queueStart = cursor;
    cursor[0] = GS_SET_ALPHA(0, 1, 0, 1, 0x80);
    cursor[1] = GS_ALPHA_1;
    cursor += 2;
    cursor[1] = GS_RGBAQ;
    cursor[0] = (u32)fontColor;
    cursor += 2;
    x3_xglDirectQueueCount = queueCount + (((u32)cursor - (u32)queueStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* The same ALPHA and RGBAQ queue as fontQueueColorState, with the mask itself as the colour. Sets gFontStateMask last.
 */
void x3_fontQueueColorStateRaw(int mask) {
    int queueCount;
    u64 *cursor;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueCount];
    queueStart = cursor;
    cursor[0] = GS_SET_ALPHA(0, 1, 0, 1, 0x80);
    cursor[1] = GS_ALPHA_1;
    cursor += 2;
    cursor[1] = GS_RGBAQ;
    cursor[0] = (u32)mask;
    cursor += 2;
    x3_xglDirectQueueCount = queueCount + (((u32)cursor - (u32)queueStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    x3_gFontStateMask = mask;
}

extern u16 gRenderDepthBase[];

typedef struct QueueRecord {
    u64 value;
    u64 reg;
} QueueRecord;

/* A one-int view: reads the int global through a struct so the access keeps its own alias set. */
typedef struct SmallInt {
    int value;
} SmallInt;

/* The direct queue entry count (xglDirectQueueCount) through the SmallInt view. */
#define QUEUE_COUNT (((SmallInt *)&x3_xglDirectQueueCount)->value)

/* The next free record of the direct queue. */
static inline QueueRecord *queueBegin(void) {
    return (QueueRecord *)x3_xglDirectQueueBuffer + QUEUE_COUNT;
}

/* Adds the records between queueWriteStart and point to the queue count, then submits the queue. */
static inline void queueCommit(QueueRecord *point, QueueRecord *queueWriteStart) {
    QUEUE_COUNT += ((u32)point - (u32)queueWriteStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

/* Queues the depth test and Z buffer pair: depthTest set selects the depth compare (ZTST 3) with Z writes enabled;
 * otherwise the test always passes and the Z write is masked. */
void x3_fontQueueDepthTest(int depthTest) {
    QueueRecord *record;
    QueueRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    record = queueBegin();
    queueWriteStart = record;
    if (depthTest) {
        record->value = GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 3);
        record->reg = GS_TEST_1;
        record++;
        record->value = GS_SET_ZBUF(gRenderDepthBase[0], GS_PSMCT24, 0);
        record->reg = GS_ZBUF_1;
        record++;
    } else {
        record->value = GS_TEST_ZTE_ALWAYS;
        record->reg = GS_TEST_1;
        record++;
        record->value = GS_SET_ZBUF(gRenderDepthBase[0], GS_PSMCT24, 1);
        record->reg = GS_ZBUF_1;
        record++;
    }
    queueCommit(record, queueWriteStart);
}

/* Writes one record (data, register address) and advances the cursor. */
#define GS_RECORD_PUT(record, registerValue, registerAddress)                                                          \
    (record)->value = (registerValue);                                                                                 \
    (record)->reg = (registerAddress);                                                                                 \
    (record)++

/* Queues one ALPHA_1 record: blend mode 2 when alphaBlendMode is set, mode 1 otherwise; then submits. */
void x3_fontQueueAlphaBlend(int alphaBlendMode) {
    QueueRecord *record;
    QueueRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    queueWriteStart = record = (QueueRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    if (alphaBlendMode) {
        GS_RECORD_PUT(record, GS_SET_ALPHA(0, 2, 0, 1, 0x80), GS_ALPHA_1);
    } else {
        GS_RECORD_PUT(record, GS_SET_ALPHA(0, 1, 0, 1, 0x80), GS_ALPHA_1);
    }
    x3_xglDirectQueueCount += ((u32)record - (u32)queueWriteStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

extern s32 x3_gFontDepthIndex;

/* Queues the test, Z buffer, ALPHA and RGBAQ state and one sprite (two XYZ2 corners), then resets gFontDepthIndex to 1.
 */
void x3_fontQueueSpriteReset(void) {
    int queueCount;
    u64 *cursor;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueCount];
    queueStart = cursor;
    cursor[0] = GS_TEST_ZTE_ALWAYS;
    cursor[1] = GS_TEST_1;
    cursor += 2;
    cursor[0] = GS_SET_ZBUF(gRenderDepthBase[0], GS_PSMCT24, 0);
    cursor[1] = GS_ZBUF_1;
    cursor += 2;
    cursor[0] = GS_SET_ALPHA(0, 1, 0, 1, 0x80);
    cursor[1] = GS_ALPHA_1;
    cursor += 2;
    cursor[0] = (u64)0x8000 << 16;
    cursor[1] = GS_RGBAQ;
    cursor += 2;
    cursor[0] = GS_PRIM_SPRITE;
    cursor[1] = GS_PRIM;
    cursor += 2;
    cursor[0] = GS_SET_XYZ(0x6FF8, 0x71F8, 0);
    cursor[1] = GS_XYZ2;
    cursor += 2;
    cursor[0] = GS_SET_XYZ(0x8FF8, 0x8DF8, 0);
    cursor[1] = GS_XYZ2;
    cursor += 2;
    x3_xglDirectQueueCount = queueCount + (((u32)cursor - (u32)queueStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    x3_fontQueueDepthTest(0);
    x3_gFontDepthIndex = 1;
}

/* Same queue as fontQueueSpriteReset with another TEST record (ZTST 1, ALPHA 2 blend), an RGBAQ of 0 and one sprite. */
void x3_fontQueueSpriteBlack(void) {
    int queueCount;
    u64 *cursor;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueCount];
    queueStart = cursor;
    cursor[0] = GS_SET_TEST(1, 0, 0, 2, 0, 0, 1, 1);
    cursor[1] = GS_TEST_1;
    cursor += 2;
    cursor[0] = GS_SET_ZBUF(gRenderDepthBase[0], GS_PSMCT24, 0);
    cursor[1] = GS_ZBUF_1;
    cursor += 2;
    cursor[0] = GS_SET_ALPHA(0, 1, 0, 1, 0x80);
    cursor[1] = GS_ALPHA_1;
    cursor += 2;
    cursor[0] = 0;
    cursor[1] = GS_RGBAQ;
    cursor += 2;
    cursor[1] = GS_PRIM;
    cursor[0] = GS_PRIM_SPRITE;
    cursor += 2;
    cursor[0] = GS_SET_XYZ(0x6FF8, 0x71F8, 0);
    cursor[1] = GS_XYZ2;
    cursor += 2;
    cursor[0] = GS_SET_XYZ(0x8FF8, 0x8DF8, 0);
    cursor[1] = GS_XYZ2;
    cursor += 2;
    x3_xglDirectQueueCount = queueCount + (((u32)cursor - (u32)queueStart) >> 4);
    x3_xglDirectQueueSubmitRef();
    x3_fontQueueDepthTest(0);
}

typedef struct FontGifRecord {
    x3_u64 value;
    x3_u64 address;
} FontGifRecord;

/* Queues one FRAME_1 record: the page as FBP, psm at bit 24 and FBW 8 (0x80000); then submits. */
void x3_fontQueueFrameBuffer(unsigned short page, unsigned char psm) {
    FontGifRecord *record;
    FontGifRecord *queueWriteStart;
    int queueCount;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    record = (FontGifRecord *)&x3_xglDirectQueueBuffer[queueCount];
    queueWriteStart = record;
    record->value = (x3_u64)page | (x3_u64)psm << 24 | 0x80000;
    record->address = GS_FRAME_1;
    record++;
    x3_xglDirectQueueCount = queueCount + (((unsigned int)record - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

typedef union DisplayBufferBase {
    unsigned short value;
    int words[2];
} DisplayBufferBase;

extern DisplayBufferBase gRenderDisplayBufferBase;

/* Queues a FRAME_1 record for the page the render state draws into (gRenderDisplayBufferBase, the display buffer base;
 * FBW 8), then submits. */
void x3_fontQueueDisplayFrameBuffer(void) {
    FontGifRecord *record;
    FontGifRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    queueWriteStart = record = (FontGifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    record->value = (x3_u64)gRenderDisplayBufferBase.value | 0x80000;
    record->address = GS_FRAME_1;
    record++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)record - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

typedef struct DirectQueueBuffer {
    QueueRecord *records;
} DirectQueueBuffer;

#define DIRECT_QUEUE_RECORDS (((DirectQueueBuffer *)&x3_xglDirectQueueBuffer)->records)
#define SCISSOR_MAX(a, b) ((a) > (b) ? (a) : (b))
#define SCISSOR_MIN(a, b) ((a) < (b) ? (a) : (b))

/* Queues SCISSOR_1 for the rectangle (left, top) to (right, bottom): an empty or inverted rectangle becomes 0,0,0,0 and
 * the corners clamp to the frame (right at most 511, bottom at most 447). */
void x3_fontQueueScissor(int scissorLeft, int scissorTop, int scissorRight, int scissorBottom) {
    QueueRecord *record;
    QueueRecord *queueWriteStart;

    if (scissorLeft >= scissorRight || scissorTop >= scissorBottom) {
        scissorLeft = 0;
        scissorTop = 0;
        scissorRight = 0;
        scissorBottom = 0;
    }
    scissorLeft = SCISSOR_MAX(scissorLeft, 0);
    scissorTop = SCISSOR_MAX(scissorTop, 0);
    scissorRight = SCISSOR_MIN(scissorRight, 0x1FF);
    scissorBottom = SCISSOR_MIN(scissorBottom, 0x1BF);
    x3_nmlPacketGsInit();
    queueWriteStart = record = DIRECT_QUEUE_RECORDS + x3_xglDirectQueueCount;
    record->value = (u64)scissorLeft | (u64)scissorRight << 16 | (u64)scissorTop << 32 | (u64)scissorBottom << 48;
    record->reg = GS_SCISSOR_1;
    record++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)record - (u32)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* Queues SCISSOR_1 for the whole 512x448 frame (maximum corner 511, 447), then submits. */
void x3_fontQueueFullScissor(void) {
    FontGifRecord *record;
    FontGifRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    queueWriteStart = record = (FontGifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    record->value = (x3_u64)(512 - 1) << 16 | (x3_u64)(448 - 1) << 48;
    record->address = GS_SCISSOR_1;
    record++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)record - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

/* Queues a PRIM record (value 0x41) and two XYZ2 corners, (startX, startY) and (endX, endY), with gFontDepthIndex as
 * the Z value; then submits. */
void x3_fontQueueLine(u16 startX, u16 startY, u16 endX, u16 endY) {
    int queueCount;
    u64 *cursor;
    u64 *queueStart;
    u64 startCorner;
    u64 endCorner;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    cursor = (u64 *)&x3_xglDirectQueueBuffer[queueCount];
    queueStart = cursor;
    startCorner = GS_SET_XYZ(startX, startY, (u32)x3_gFontDepthIndex);
    endCorner = GS_SET_XYZ(endX, endY, (u32)x3_gFontDepthIndex);
    cursor[0] = 0x41;
    cursor[1] = GS_PRIM;
    cursor += 2;
    cursor[0] = startCorner;
    cursor[1] = GS_XYZ2;
    cursor += 2;
    cursor[0] = endCorner;
    cursor[1] = GS_XYZ2;
    cursor += 2;
    x3_xglDirectQueueCount = queueCount + (((u32)cursor - (u32)queueStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

#define FONT_DEPTH_INDEX (((SmallInt *)&x3_gFontDepthIndex)->value)

/* Queues a PRIM record (value 0x42) and one XYZ2 vertex per (x, y) pair in points, with the font colour as Z; then
 * commits. */
void x3_fontQueuePoints(u16 *points, int pointCount) {
    QueueRecord *record;
    QueueRecord *queueWriteStart;
    int remaining;
    u16 *point;
    u64 fontDepth;

    x3_nmlPacketGsInit();
    record = queueBegin();
    queueWriteStart = record;
    record->value = 0x42;
    record->reg = GS_PRIM;
    record++;
    if (pointCount > 0) {
        point = points;
        remaining = pointCount;
        fontDepth = (u32)FONT_DEPTH_INDEX;
        do {
            record->value = (u64)point[0] | ((u64)point[1] << 16) | (fontDepth << 32);
            record->reg = GS_XYZ2;
            record++;
            point += 2;
        } while (--remaining != 0);
    }
    queueCommit(record, queueWriteStart);
}

/* Queues a 0x4A header, then for each point from the last to the first: the colour of the next 4-bit index of nibbles
 * (looked up in colourTable and converted by fontColorModulateRgba), an RGBAQ record and the XYZ2 vertex of the point.
 * Then submits and restores the font state mask. */
void x3_fontQueueColoredPoints(ScreenPoint *points, u32 *colourTable, u32 nibbles, int pointCount) {
    int i;
    int savedFontMask = x3_gFontStateMask;
    QueueRecord *record;
    QueueRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    record = queueBegin();
    queueWriteStart = record;
    record->value = 0x4A;
    record->reg = GS_PRIM;
    record++;
    for (i = pointCount - 1; i >= 0; i--) {
        record->value = (u32)x3_fontColorModulateRgba(colourTable[nibbles & 0xF]);
        nibbles >>= 4;
        record->reg = GS_RGBAQ;
        record++;
        record->value = (u64)points[i].x | ((u64)points[i].y << 16) | ((u64)(u32)FONT_DEPTH_INDEX << 32);
        record->reg = GS_XYZ2;
        record++;
    }
    queueCommit(record, queueWriteStart);
    x3_fontQueueColorState(savedFontMask);
}

typedef unsigned char u8;

/* Queues a PRIM record (sprite with alpha blend) and two XYZ2 corners, (startX, startY) and (endX, endY), with the font
 * colour as Z; then submits. */
void x3_fontQueueSprite(u16 startX, u16 startY, u16 endX, u16 endY) {
    XglDirectQueueEntry *record;
    XglDirectQueueEntry *firstRecord;
    u64 fontDepth;

    x3_nmlPacketGsInit();
    record = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    firstRecord = record;
    fontDepth = (u32)x3_gFontDepthIndex;
    record->registerValue = GS_PRIM_SPRITE_ABE;
    record->registerAddress = GS_PRIM;
    record++;
    record->registerValue = (u64)startX | ((u64)startY << 16) | ((u64)fontDepth << 32);
    record->registerAddress = GS_XYZ2;
    record++;
    record->registerValue = (u64)endX | ((u64)endY << 16) | ((u64)fontDepth << 32);
    record->registerAddress = GS_XYZ2;
    record++;
    x3_xglDirectQueueCount += (u32)((u8 *)record - (u8 *)firstRecord) >> 4;
    x3_xglDirectQueueSubmitRef();
}

/* Depth (z) of the font vertices: the value of gFontDepthIndex through its SmallInt view. */
static inline int fontDepthIndexGet(void) {
    return ((SmallInt *)&x3_gFontDepthIndex)->value;
}

typedef struct GifRecord {
    u64 value;
    u64 address;
} GifRecord;

/* PRIM values of the packets below: the PRIM type in bits 0-2, IIP (gouraud) in bit 3, ABE (alpha blend) in bit 6. */
#define FONT_PRIM_LINE_ABE 0x41
#define FONT_PRIM_TRISTRIP_ABE 0x44
#define FONT_PRIM_TRISTRIP_GOURAUD_ABE 0x4C
#define FONT_PRIM_TRIFAN_GOURAUD_ABE 0x4D

#define GIF_PUT(gifCursor, registerValue, registerAddress)                                                             \
    (gifCursor)->value = (registerValue);                                                                              \
    (gifCursor)->address = (registerAddress);                                                                          \
    (gifCursor)++
#define GS_XYZ(x, y, z) GS_SET_XYZ(x, y, (u32)(z))

/* Queues a filled rect with four colours: colours[] indexed by the nibbles of colourNibbles (top-left
 * corner from the highest nibble), then restores the saved font state mask. */
void x3_fontQueueRectFourColors(FontRect *rect, u32 *colours, u32 colourNibbles) {
    GifRecord *gifCursor;
    GifRecord *gifStart;
    u32 savedStateMask;

    savedStateMask = x3_gFontStateMask;
    x3_nmlPacketGsInit();
    gifStart = gifCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_GOURAUD_ABE, GS_PRIM);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 12) & 0xF]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->top, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 8) & 0xF]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->top, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 4) & 0xF]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[colourNibbles & 0xF]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
    x3_xglDirectQueueCount += ((u32)gifCursor - (u32)gifStart) >> 4;
    x3_xglDirectQueueSubmitRef();
    x3_fontQueueColorState(savedStateMask);
}

/* As fontQueueRectFourColors with two colours (firstColour, secondColour) picked by one bit per corner of
 * colourNibbles. */
void x3_fontQueueRectTwoColors(FontRect *rect, u32 firstColour, u32 secondColour, u32 colourNibbles) {
    GifRecord *gifCursor;
    GifRecord *gifStart;
    u32 colours[2];
    int savedStateMask;

    savedStateMask = x3_gFontStateMask;
    colours[0] = firstColour;
    colours[1] = secondColour;
    x3_nmlPacketGsInit();
    gifStart = gifCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_GOURAUD_ABE, GS_PRIM);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 12) & 1]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->top, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 8) & 1]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->top, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[(colourNibbles >> 4) & 1]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(colours[colourNibbles & 1]), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
    x3_xglDirectQueueCount += ((u32)gifCursor - (u32)gifStart) >> 4;
    x3_xglDirectQueueSubmitRef();
    x3_fontQueueColorState(savedStateMask);
}

/* Queues one triangle-fan packet (PRIM 0x4D) of count points: each point takes the colour
 * colourTable[index] for the 4-bit index in colourIndexes (low nibble first), then the font depth.
 * The points are emitted from the last to the first. Restores the saved font state mask. */
void x3_fontQueueFanPoints(ScreenPoint *points, u32 *colourTable, u32 colourIndexes, int pointCount) {
    int i;
    int savedStateMask = x3_gFontStateMask;
    QueueRecord *cursor;
    QueueRecord *packetStart;

    x3_nmlPacketGsInit();
    cursor = queueBegin();
    packetStart = cursor;
    cursor->value = FONT_PRIM_TRIFAN_GOURAUD_ABE;
    cursor->reg = GS_PRIM;
    cursor++;
    for (i = pointCount - 1; i >= 0; i--) {
        cursor->value = (u32)x3_fontColorModulateRgba(colourTable[colourIndexes & 0xF]);
        colourIndexes >>= 4;
        cursor->reg = GS_RGBAQ;
        cursor++;
        cursor->value = (u64)points[i].x | ((u64)points[i].y << 16) | ((u64)(u32)FONT_DEPTH_INDEX << 32);
        cursor->reg = GS_XYZ2;
        cursor++;
    }
    queueCommit(cursor, packetStart);
    x3_fontQueueColorState(savedStateMask);
}

/* Queues the outline of a rect: its points offset by 16 in the four directions as a line primitive
 * (PRIM 0x41) in the outline colour, then the rect itself in the state colour one depth step further. */
void x3_fontQueueOutline(u16 startX, u16 startY, u16 endX, u16 endY) {
    GifRecord *gifCursor;
    GifRecord *gifStart;
    u32 color = x3_gFontStateMask;
    u32 outlineColor = (color & 0xFFFFFF) | ((color >> 26) << 24);

    x3_nmlPacketGsInit();
    gifStart = gifCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(gifCursor, FONT_PRIM_LINE_ABE, GS_PRIM);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(outlineColor), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(endX + 16, endY, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(startX + 16, startY, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(startX, startY + 16, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(endX, endY + 16, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(endX - 16, endY, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(startX - 16, startY, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(startX, startY - 16, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(endX, endY - 16, fontDepthIndexGet()), GS_XYZ2);
    GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(color), GS_RGBAQ);
    GIF_PUT(gifCursor, GS_XYZ(startX, startY, fontDepthIndexGet() + 1), GS_XYZ2);
    GIF_PUT(gifCursor, GS_XYZ(endX, endY, fontDepthIndexGet() + 1), GS_XYZ2);
    x3_xglDirectQueueCount += ((u32)gifCursor - (u32)gifStart) >> 4;
    x3_xglDirectQueueSubmitRef();
}

/* Queues a two-colour frame of rect: the top and right edges of the ring between rect and the inner
 * rect (inset packs the inner rect's x and y steps in its nibbles) in firstColor, the left and bottom edges in
 * secondColor. Then restores the saved font state mask. */
void x3_fontQueueBevelFrame(FontRect *rect, int inset, int firstColor, int secondColor) {
    GifRecord *gifCursor;
    GifRecord *gifStart;
    FontRect inner;
    int savedStateMask;
    int insetX;
    int insetY;

    if (inset != 0) {
        insetX = inset >> 4;
        insetY = (inset & 0xF) << 4;
        if (insetX == 0) {
            insetX = inset;
        }
        insetX <<= 4;
        inner.left = rect->left + insetX;
        inner.top = rect->top + insetY;
        inner.right = rect->right - insetX;
        inner.bottom = rect->bottom - insetY;
        savedStateMask = x3_gFontStateMask;
        x3_nmlPacketGsInit();
        gifStart = gifCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_ABE, GS_PRIM);
        GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(firstColor), GS_RGBAQ);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_ABE, GS_PRIM);
        GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(secondColor), GS_RGBAQ);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)gifCursor - (u32)gifStart) >> 4);
        x3_xglDirectQueueSubmitRef();
        x3_fontQueueColorState(savedStateMask);
    }
}

u32 x3_colorBlendAverageAlpha(u32 colourA, u32 colourB, u32 alpha);
u32 x3_colorAddSaturated(u32 mask, u32 tint, u32 alpha, u32 blend);

/* Draws a framed rect: the two-colour frame of fontQueueBevelFrame, then the inner rect, filled with
 * colour through fontQueueRectTwoColors when blend is set and through fontQueueSprite otherwise. */
void x3_fontDrawFramedRect(FontRect *rect, int inset, u32 colour, u32 blend) {
    FontRect inner;
    u32 mask;
    u32 tint;
    u32 blended;
    int stepX;
    int dy;
    int dyCopy;

    mask = x3_gFontStateMask;
    stepX = inset >> 4;
    tint = x3_colorAddSaturated(mask, 0x202020, mask >> 24, blend);
    if (stepX == 0) {
        stepX = inset;
    }
    if (blend != 0) {
        blended = x3_colorBlendAverageAlpha(colour, 0, colour >> 24);
    } else {
        blended = x3_colorBlendAverageAlpha(mask, 0, mask >> 24);
    }
    x3_fontQueueBevelFrame(rect, inset, tint, blended);

    if (blend != 0) {
        dy = (inset & 0xF) * 16;
        dyCopy = dy + ((dy & 0xFF) >> 8);
        inner.left = rect->left + stepX * 16;
        inner.top = rect->top + dyCopy;
        inner.right = rect->right - stepX * 16;
        inner.bottom = rect->bottom - dyCopy;
        x3_fontQueueRectTwoColors(&inner, colour, mask, 0x1100);
        x3_fontQueueColorState(mask);
    } else {
        dy = (inset & 0xF) * 16;
        x3_fontQueueSprite((u16)(rect->left + stepX * 16), (u16)(rect->top + dy), (u16)(rect->right - stepX * 16),
                        (u16)(rect->bottom - dy));
    }
}

/* As fontQueueBevelFrame, with the frame vertices in the reverse order. The vertex order decides the
 * emitted packet, so both stay. */
void x3_fontQueueBevelFrameReversed(FontRect *rect, int inset, int firstColor, int secondColor) {
    GifRecord *gifCursor;
    GifRecord *gifStart;
    FontRect inner;
    int savedStateMask;
    int insetX;
    int insetY;

    if (inset != 0) {
        insetX = inset >> 4;
        insetY = (inset & 0xF) << 4;
        if (insetX == 0) {
            insetX = inset;
        }
        insetX <<= 4;
        inner.left = rect->left + insetX;
        inner.top = rect->top + insetY;
        inner.right = rect->right - insetX;
        inner.bottom = rect->bottom - insetY;
        savedStateMask = x3_gFontStateMask;
        x3_nmlPacketGsInit();
        gifStart = gifCursor = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_ABE, GS_PRIM);
        GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(firstColor), GS_RGBAQ);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, FONT_PRIM_TRISTRIP_ABE, GS_PRIM);
        GIF_PUT(gifCursor, (u32)x3_fontColorModulateRgba(secondColor), GS_RGBAQ);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.top, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->right, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.right, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(rect->left, rect->bottom, fontDepthIndexGet()), GS_XYZ2);
        GIF_PUT(gifCursor, GS_XYZ(inner.left, inner.bottom, fontDepthIndexGet()), GS_XYZ2);
        QUEUE_COUNT = x3_xglDirectQueueCount + (((u32)gifCursor - (u32)gifStart) >> 4);
        x3_xglDirectQueueSubmitRef();
        x3_fontQueueColorState(savedStateMask);
    }
}

/* Draws the tinted box of a font rect, then either its inner rect (blendMode set) or
 * a sprite-box fill of the same rect. inset packs the x inset (high bits) and the y
 * inset (low nibble); both are scaled to GS units (x16). kept: the innerInsetY term
 * ((insetY & 0xFF) >> 8) is zero for every inset, but its ops decide the emitted code. */
void x3_xglFontDrawBoxBlend(FontRect *rect, int inset, u32 colour, u32 blendMode) {
    FontRect innerRect;
    u32 stateMask;
    u32 tintColour;
    u32 fillColour;
    int insetX;
    int insetY;
    int innerInsetY;

    stateMask = x3_gFontStateMask;
    insetX = inset >> 4;
    tintColour = x3_colorAddSaturated(stateMask, 0x202020, stateMask >> 24, blendMode);
    if (insetX == 0) {
        insetX = inset;
    }
    if (blendMode != 0) {
        fillColour = x3_colorBlendAverageAlpha(colour, 0, colour >> 24);
    } else {
        fillColour = x3_colorBlendAverageAlpha(stateMask, 0, stateMask >> 24);
    }
    x3_fontQueueBevelFrameReversed(rect, inset, tintColour, fillColour);

    if (blendMode != 0) {
        insetY = (inset & 0xF) * 16;
        innerInsetY = insetY + ((insetY & 0xFF) >> 8);
        innerRect.left = rect->left + insetX * 16;
        innerRect.top = rect->top + innerInsetY;
        innerRect.right = rect->right - insetX * 16;
        innerRect.bottom = rect->bottom - innerInsetY;
        x3_fontQueueRectTwoColors(&innerRect, colour, stateMask, 0x1100);
        x3_fontQueueColorState(stateMask);
    } else {
        insetY = (inset & 0xF) * 16;
        x3_fontQueueSprite((rect->left + insetX * 16), (rect->top + insetY), (rect->right - insetX * 16),
                        (rect->bottom - insetY));
    }
}

/* Depth (z) of the font vertices: the current font colour index. */
static inline s32 fontVertexDepth(void) {
    return ((SmallInt *)&x3_gFontDepthIndex)->value;
}

/* Draws the framed font box of rect: two corner-bevel strips in two colours and a
 * triangle in front (depth + 1), then an overlay pass when overlayLevel is set. */
void x3_xglFontDrawFramedRect(FontRect *rect, s32 overlayLevel, s32 overlayColour) {
    GifRecord *record;
    GifRecord *firstRecord;

    x3_fontQueueDepthTest(1);
    x3_nmlPacketGsInit();
    firstRecord = record = (GifRecord *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    GIF_PUT(record, 0x44, GS_PRIM);
    GIF_PUT(record, (u32)x3_fontColorModulateRgba(0x73443C3A), GS_RGBAQ);
    GIF_PUT(record, GS_XYZ(rect->right, rect->top, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x20, rect->top + 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left, rect->top, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left + 0x20, rect->top + 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left, rect->bottom, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left + 0x20, rect->bottom - 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, 0x44, GS_PRIM);
    GIF_PUT(record, (u32)x3_fontColorModulateRgba(0x73181514), GS_RGBAQ);
    GIF_PUT(record, GS_XYZ(rect->right, rect->top, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x20, rect->top + 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right, rect->bottom - 0x80, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x20, rect->bottom - 0x90, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x80, rect->bottom, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x90, rect->bottom - 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left, rect->bottom, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->left + 0x20, rect->bottom - 0x20, fontVertexDepth()), GS_XYZ2);
    GIF_PUT(record, 0x43, GS_PRIM);
    GIF_PUT(record, 0, GS_RGBAQ);
    GIF_PUT(record, GS_XYZ(rect->right, rect->bottom, fontVertexDepth() + 1), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right - 0x80, rect->bottom, fontVertexDepth() + 1), GS_XYZ2);
    GIF_PUT(record, GS_XYZ(rect->right, rect->bottom - 0x80, fontVertexDepth() + 1), GS_XYZ2);
    x3_xglDirectQueueCount += ((u32)record - (u32)firstRecord) >> 4;
    x3_xglDirectQueueSubmitRef();
    x3_fontQueueRectTwoColors(rect, 0x73221E1D, 0x73312A29, 0x11);
    if (overlayLevel != 0) {
        x3_gFontDepthIndex += 1;
        x3_fontQueueRectTwoColors(rect, (overlayColour & 0xFFFFFF) | (overlayLevel << 24), overlayColour & 0xFFFFFF,
                               0x101);
        x3_gFontDepthIndex -= 1;
    }
    x3_fontQueueDepthTest(0);
}

typedef signed char s8;

/* Draws rect as a framed rect (xglFontDrawFramedRect) at level with the default colour 0xA8B234. */
void x3_xglFontDrawDefault(FontRect *rect, s32 level) {
    x3_xglFontDrawFramedRect(rect, level, 0xA8B234);
}

extern u8 x3_gFontAlphaScale;

/* Sets the font alpha scale gFontAlphaScale. */
void x3_xglFontSetAlphaScale(s32 alphaScale) {
    x3_gFontAlphaScale = alphaScale;
}

/* Returns the font alpha scale gFontAlphaScale. */
u8 x3_xglFontGetAlphaScale(void) {
    return x3_gFontAlphaScale;
}

/* Scales the low byte of alpha by gFontAlphaScale (>> 7), clamped to 0xFF, and returns that byte. */
s32 x3_xglFontScaleAlpha(s32 alpha) {
    s32 scaled;

    scaled = ((alpha & 0xFF) * x3_gFontAlphaScale) >> 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return scaled & 0xFF;
}

/* Scales the top byte (alpha) of color by gFontAlphaScale (>> 7), clamped to 0xFF; the RGB bits are kept. */
s32 x3_xglFontScaleColorAlpha(u32 color) {
    s32 scaled;

    scaled = (color >> 0x18) * x3_gFontAlphaScale;
    scaled >>= 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return (color & 0xFFFFFF) | (scaled << 0x18);
}

extern u8 x3_gFontColorScale;

/* Sets the font colour scale gFontColorScale. */
void x3_xglFontSetColorScale(u8 colorScale) {
    x3_gFontColorScale = colorScale;
}

/* Returns the font colour scale gFontColorScale. */
u8 x3_xglFontGetColorScale(void) {
    return x3_gFontColorScale;
}

/* Scales the low byte of channelValue by gFontColorScale (>> 7), clamped to 0xFF, and returns that byte. */
s32 x3_xglFontScaleColorChannel(s32 channelValue) {
    s32 scaled;

    scaled = ((channelValue & 0xFF) * x3_gFontColorScale) >> 7;
    if (scaled >= 0x100) {
        scaled = 0xFF;
    }
    return scaled & 0xFF;
}

/* Sets the font depth index gFontDepthIndex. */
void x3_xglFontSetDepthIndex(s32 depthIndex) {
    x3_gFontDepthIndex = depthIndex;
}

/* Increments the font depth index gFontDepthIndex by one. */
void x3_xglFontDepthIndexInc(void) {
    x3_gFontDepthIndex += 1;
}

/* Decrements the font depth index gFontDepthIndex by one. */
void x3_xglFontDepthIndexDec(void) {
    x3_gFontDepthIndex -= 1;
}

/* Adds delta to the font depth index gFontDepthIndex. */
void x3_xglFontDepthIndexAdd(s32 delta) {
    x3_gFontDepthIndex += delta;
}

/* Returns the font depth index gFontDepthIndex. */
s32 x3_xglFontGetDepthIndex(void) {
    return x3_gFontDepthIndex;
}

void x3_xglFontPrint(s32 x, s32 y, s32 color, const char *text);

/* Prints text at x, y at depth gFontDepthIndex + 2 (through xglFontPrint). */
void x3_xglFontPrintIndexed(s32 x, s32 y, const char *text) {
    x3_xglFontPrint(x, y, x3_gFontDepthIndex + 2, text);
}

/* Returns the font state mask gFontStateMask. */
s32 x3_xglFontGetStateMask(void) {
    return x3_gFontStateMask;
}

/* A text cursor: the pen position in GS units (x and y) and the fields the text
 * escapes do not touch. */
typedef struct TextCursor {
    unsigned char unmodeled_00[0x8];
    unsigned short positionX;
    unsigned short positionY;
    unsigned char unmodeled_0C[0x2A - 0xC];
    unsigned char unk_2A;
} TextCursor;

/* kept apart: a whole one-byte struct store has its own alias set (gcc 2.96), so
 * the pending-glyph bytes are stored through this type, not as plain unsigned char. */
typedef struct ByteCell {
    unsigned char value;
} ByteCell;

extern unsigned char x3_gPendingGlyphRequest;
extern unsigned char x3_gPendingGlyphButton;
extern unsigned char x3_gPendingGlyphShade;
extern unsigned short x3_gPendingGlyphX;
extern unsigned short x3_gPendingGlyphY;

/* Escape handler for "%button<digit>": records a pending button glyph of kind buttonKind at the
 * cursor (its x and y+4, the cursor byte at 0x2A), then advances the cursor past the glyph
 * (15 units for kinds 4 and up, 20 otherwise). */
void x3_xglFontQueueButtonGlyph(TextCursor *cursor, int buttonKind) {
    ByteCell glyphKind;
    ByteCell glyphPending;
    unsigned short positionX;
    unsigned short positionY;
    int cursorTrailerByte;

    glyphKind.value = buttonKind;
    *(ByteCell *)&x3_gPendingGlyphButton = glyphKind;
    positionY = cursor->positionY;
    positionX = cursor->positionX;
    cursorTrailerByte = cursor->unk_2A;
    x3_gPendingGlyphY = positionY + 4;
    x3_gPendingGlyphShade = cursorTrailerByte;
    x3_gPendingGlyphX = positionX;
    if ((unsigned char)buttonKind >= 4u) {
        cursor->positionX = positionX + 0xF;
    } else {
        cursor->positionX = positionX + 0x14;
    }
    glyphPending.value = 1;
    *(ByteCell *)&x3_gPendingGlyphRequest = glyphPending;
}

/* Escape byte that makes the text printer call a handler: it is followed by the
 * 24-bit handler address (3 bytes), three zero bytes and the handler argument. */
#define FONT_ESCAPE_CALL 23

/* Rewrites each "%button<digit>" in text into a FONT_ESCAPE_CALL escape that calls
 * xglFontQueueButtonGlyph; an escape already in place is skipped whole. */
void x3_xglFontExpandButtonEscapes(char *text) {
    if (text == 0) {
        return;
    }
    while (*text != 0) {
        if (*text & 0x80) {
            text++;
        } else if (*text == '%' && text[1] == 'b' && text[2] == 'u' && text[3] == 't' && text[4] == 't' &&
                   text[5] == 'o' && text[6] == 'n' && text[7] != 0) {
            u32 callTarget = (u32)x3_xglFontQueueButtonGlyph;
            u8 buttonDigit = text[7] - '0';

            text[0] = FONT_ESCAPE_CALL;
            text[1] = callTarget >> 16;
            text[2] = callTarget >> 8;
            text[3] = callTarget;
            text[4] = 0;
            text[5] = 0;
            text[6] = 0;
            text[7] = buttonDigit;
            text += 7;
        } else if (*text == FONT_ESCAPE_CALL) {
            text += 7;
        }
        text++;
    }
}

extern char *x3_gFontNumberBuffer;
int x3_xglFontGetSPcodeSize(int opcode, const unsigned char *text);

/* Copies text into gFontNumberBuffer: a control code (below 32) is copied whole, and a literal backslash-n becomes a
 * line feed followed by the code 7. Used by xglFontPrintTitledText. */
char *x3_xglFontCopyWithLineBreaks(char *text) {
    char *cursor = x3_gFontNumberBuffer;

    if (text != 0) {
        while (*text != 0) {
            if ((u8)*text < 32) {
                int remainingParamBytes = x3_xglFontGetSPcodeSize((u8)text[0], text);

                while (remainingParamBytes > 0) {
                    *cursor++ = *text++;
                    remainingParamBytes--;
                }
            } else if (*text == '\\' && text[1] == 'n') {
                *cursor++ = '\n';
                *cursor++ = 7;
                text += 2;
                continue;
            }
            *cursor++ = *text++;
        }
    }
    *cursor = 0;
    return x3_gFontNumberBuffer;
}

/* Same as xglFontCopyWithLineBreaks, but a literal backslash-n becomes a space followed by the code 7. */
char *x3_xglFontCopyWithSpaceBreaks(const char *text) {
    char *cursor = x3_gFontNumberBuffer;

    if (text != 0) {
        while (*text != 0) {
            if ((u8)*text < 32) {
                int remainingParamBytes = x3_xglFontGetSPcodeSize((u8)text[0], text);

                while (remainingParamBytes > 0) {
                    *cursor++ = *text++;
                    remainingParamBytes--;
                }
            } else if (*text == '\\' && text[1] == 'n') {
                *cursor++ = ' ';
                *cursor++ = 7;
                text += 2;
                continue;
            }
            *cursor++ = *text++;
        }
    }
    *cursor = 0;
    return x3_gFontNumberBuffer;
}

typedef struct LabelBlob {
    u8 prefix[3];
    u8 labelHi;
    u8 labelLo;
    u8 suffix;
} LabelBlob;

extern const LabelBlob x3_gFontLabelPrefixBlob;
void x3_xglFontPrintTitle(void);
void x3_xglFontPrintScaleEscape(s32 code);
void x3_xglFontPrintShadowEffect(s32 a, s32 b, s32 c);
void x3_xglFontSetColor(s32 r, s32 g, s32 b);
void x3_xglFontPrintAlphaCommand(s32 a, s32 b, s32 c);
void x3_xglFontResetState(void);
void x3_xglFontQueueFlaggedRow(s32 x, s32 y, s32 shift);

/* Prints a text with the button tags expanded: first sets up the title state (xglFontPrintTitle, the shadow effect, the
 * RGB of gFontStateMask at colour scale 0x80 and the old colour scale as alpha, then xglFontTitleString, line height
 * 22), then prints text (backslash-n turned into a line feed and the code 7) at (x, y) at depth index + 2. Then it
 * draws the pending button glyph (gPendingGlyphRequest) when one is set and clears the flag. labelValue only feeds
 * a local label record that is never read. */
void x3_xglFontPrintTitledText(s32 x, s32 y, char *text, s32 labelValue) {
    LabelBlob labelBlob;
    u8 colorScale;
    s32 stateMask;
    char *escapedText;
    u8 fadeLevel;

    if (text != 0) {
        labelBlob = x3_gFontLabelPrefixBlob;
        colorScale = x3_xglFontGetColorScale();
        stateMask = x3_xglFontGetStateMask();
        x3_xglFontExpandButtonEscapes(text);
        x3_xglFontPrintTitle();
        x3_xglFontPrintScaleEscape(14);
        x3_xglFontPrintShadowEffect(0, 0, 0);
        x3_xglFontSetColorScale(128);
        x3_xglFontSetColor(stateMask & 0xff, (stateMask & 0xff00) >> 8, ((u32)stateMask >> 16) & 0xff);
        x3_xglFontPrintAlphaCommand(68, 0, colorScale);
        x3_xglFontSetColorScale(colorScale);
        x3_xglFontPrintIndexed(0, 0, x3_xglFontTitleString);
        labelValue -= 10;
        labelBlob.labelHi = labelValue >> 8;
        labelBlob.labelLo = labelValue;
        escapedText = x3_xglFontCopyWithLineBreaks(text);
        x3_xglFontPrintIndexed(x, y, escapedText);
        x3_xglFontResetState();
        fadeLevel = x3_gPendingGlyphShade;
        if (x3_gPendingGlyphRequest != 0) {
            x3_fontQueueColorState((x3_u64)fadeLevel << 24 | 0x808080);
            x3_xglFontQueueFlaggedRow(((x3_gPendingGlyphX * 16) + 0x6FF8) & 0xFFF8, ((x3_gPendingGlyphY * 16) + 0x71F8) & 0xFFF8,
                                   1 << x3_gPendingGlyphButton);
            x3_gPendingGlyphRequest = 0;
        }
    }
}

/* Label prefix and the title string (read-only), and the font state mask (sdata). */
const LabelBlob x3_gFontLabelPrefixBlob = {{0x15, 0x03, 0x03}, 0, 0, 0};
const char x3_xglFontTitleString[8] = {0x15, 0x02, 0x01, 0x16, 0x00, 0x00, 0x00, 0x00};
s32 x3_gFontStateMask = 0;
