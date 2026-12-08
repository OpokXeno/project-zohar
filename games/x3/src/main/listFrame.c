#include "common.h"
typedef float f32;
typedef int s32;
typedef unsigned char u8;
typedef signed char s8;
#include "main/njPlane.h"
#include "main/listFrame.h"

#include "main/xglFontDraw.h"
void x3_fontQueueColorState(s32 colour);

/* Stores x and y in the title position pair (0xF0, 0xF4) of the list frame. */
void x3_listFrameSetPosition(ListFrame *frame, f32 x, f32 y) {
    frame->x = x;
    frame->y = y;
}

/* Sets the origin Y from rowStride * lastRow + 2 * rowBase, then places the plane at (originX, origin Y) and offset,
 * and calls njPlaneSetTintWord with 0x73221E1D. */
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

/* Draws the framed list window: a blended box, one rule per row, then the title text at (x, y) in 1/16 units when text
 * is set. */
void x3_listFrameDraw(ListFrame *frame) {
    NjLineColour colour;
    s32 rowNumber;
    s32 count;

    count = frame->lastRow + 1;
    x3_njPlaneDrawBoxBlend(&frame->plane, 0x22, 0x73312A29, 1);
    x3_njLineColourSet(&colour, 0x32, 0x37, 0x42, 0x80);
    for (rowNumber = 0; rowNumber < count; rowNumber++) {
        f32 rowY = frame->offsetY + (f32)frame->rowBase + (f32)(frame->rowStride * rowNumber);

        x3_njLineDraw(frame->offsetX + 3.0f, rowY, frame->offsetX + frame->originX - 3.0f, rowY, colour);
    }
    if (frame->text == 0) {
        return;
    }
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(-0x7FA9D1D3);
    x3_xglFontDrawStringScaled((((s32)(frame->offsetX + frame->x) << 4) + 0x6FF8) & 0xFFF8,
                               (((s32)(frame->offsetY + frame->y) << 4) + 0x71F8) & 0xFFF8, (const s8 *)frame->text, 0xD);
}
