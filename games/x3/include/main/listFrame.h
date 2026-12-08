#ifndef INCLUDE_MAIN_LISTFRAME_H
#define INCLUDE_MAIN_LISTFRAME_H

#include "main/njPlane.h"

/* The framed list (the "lined panel" of the plane hosts): a box with ruled rows and a title. The record starts
 * with the box position and size, then holds the frame plane with the tail every plane object has. */
typedef struct ListFrame {
    f32 offsetX; /* 0x00, plane offset */
    f32 offsetY; /* 0x04 */
    u8 unk_08[0x8];
    f32 originX; /* 0x10 width in pixels */
    f32 originY; /* 0x14 height: row stride * last row + 2 * margin */
    u8 unk_18[0x8];
    NjPlane plane;      /* 0x20 the frame */
    u8 planeTail[0x40]; /* 0xA0 the tail of the plane object */
    s32 rowStride;      /* 0xE0 distance between two rows */
    s32 rowBase;        /* 0xE4 margin above the first row and below the last */
    u8 unk_E8[0x8];
    f32 x;             /* 0xF0 title position */
    f32 y;             /* 0xF4 */
    const char *text;  /* the title text, null for none */
    s32 lastRow;       /* index of the last row */
} ListFrame;

_Static_assert(offsetof(ListFrame, rowStride) == 0xE0, "the row stride lies at +0xE0");

void x3_listFrameSetPosition(ListFrame *frame, f32 x, f32 y);

/* Sets the origin Y from rowStride * lastRow + 2 * rowBase, then places the plane at the size (originX, origin Y) and
 * offset, and sets its tint word 0x73221E1D. */
void x3_listFrameSetPlane(ListFrame *frame);
void x3_listFrameDraw(ListFrame *frame);

#endif /* INCLUDE_MAIN_LISTFRAME_H */
