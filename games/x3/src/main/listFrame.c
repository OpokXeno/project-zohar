#include "common.h"
typedef float f32;
typedef int s32;
typedef unsigned char u8;
typedef signed char s8;
typedef x3_u64 u64;
#include "main/njPlane.h"

/* List frame block: the plane and origin, slot values, the position pair at 0xF0 (x) and 0xF4 (y),
 * the label text and the last slot index. */
typedef struct ListFrame {
    f32 offsetX; /* 0x00, plane offset */
    f32 offsetY; /* 0x04 */
    u8 unk_08[0x8];
    f32 originX; /* 0x10 */
    f32 originY; /* 0x14 */
    u8 unk_18[0x8];
    NjPlane plane; /* 0x20 */
    u8 unk_A0[0x40];
    s32 rowStride; /* 0xE0 */
    s32 rowBase;   /* 0xE4 */
    u8 unk_E8[0x8];
    f32 x;       /* 0xF0 */
    f32 y;       /* 0xF4 */
    s8 *text;    /* 0xF8 */
    s32 lastRow; /* 0xFC */
} ListFrame;

/* Stores x and y in the title position pair (0xF0, 0xF4) of the list frame. */
void x3_listFrameSetPosition(ListFrame *frame, f32 x, f32 y) {
    frame->x = x;
    frame->y = y;
}

void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetSize(NjPlane *plane, f32 x, f32 y);
void x3_njPlaneSetTintWord(NjPlane *plane, u64 value);

/* Sets the origin Y from slotStride * slotLast + 2 * slotBase, then places the plane at
 * (originX, origin Y) and offset, and calls njPlaneSetTintWord with 0x73221E1D. */
void x3_listFrameSetPlane(ListFrame *frame) {
    NjPlane *plane;
    f32 originY;

    plane = &frame->plane;
    originY = (f32)(frame->rowStride * frame->lastRow + (frame->rowBase << 1));
    frame->originY = originY;
    x3_njPlaneSetSize(plane, frame->originX, originY);
    x3_njPlaneSetOffset(plane, frame->offsetX, frame->offsetY);
    x3_njPlaneSetTintWord(plane, 0x73221E1D);
}

typedef struct RowTransform {
    f32 words[4];
} RowTransform;

void x3_njPlaneDrawBoxBlend(NjPlane *plane, s32 a, unsigned int b, s32 c);
void x3_njPlaneTintVectorSetRgba(RowTransform *transform, s32 a, s32 b, s32 c, s32 d);
void x3_xglDirectQueueLineScaled(u64 start, u64 end, RowTransform *transform);
void x3_xglFontBindAtlas(void);
void x3_fontQueueColorState(s32 colour);
s32 x3_xglFontDrawStringScaled(s32 startX, s32 startY, s8 *text, s32 scale);

/* Draws the framed list window: a blended box, one rule per row through xglDirectQueueLineScaled on a fixed
 * row transform, then the title text at (x, y) in 1/16 units when text is set. */
void x3_listFrameDraw(ListFrame *frame) {
    union {
        f32 f[8];
        u64 q[4];
    } line;
    RowTransform transform;
    s32 rowNumber;
    s32 count;

    count = frame->lastRow + 1;
    x3_njPlaneDrawBoxBlend(&frame->plane, 0x22, 0x73312A29, 1);
    x3_njPlaneTintVectorSetRgba(&transform, 0x32, 0x37, 0x42, 0x80);
    for (rowNumber = 0; rowNumber < count; rowNumber++) {
        line.f[0] = frame->offsetX + 3.0f;
        line.f[4] = frame->offsetX + frame->originX - 3.0f;
        line.f[5] = frame->offsetY + (f32)frame->rowBase + (f32)(frame->rowStride * rowNumber);
        line.f[1] = line.f[5];
        x3_xglDirectQueueLineScaled(line.q[0], line.q[2], &transform);
    }
    if (frame->text == 0) {
        return;
    }
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(-0x7FA9D1D3);
    x3_xglFontDrawStringScaled((((s32)(frame->offsetX + frame->x) << 4) + 0x6FF8) & 0xFFF8,
                            (((s32)(frame->offsetY + frame->y) << 4) + 0x71F8) & 0xFFF8, frame->text, 0xD);
}
