#ifndef INCLUDE_MAIN_LISTFRAME_H
#define INCLUDE_MAIN_LISTFRAME_H

typedef unsigned char u8;

typedef int s32;

typedef signed char s8;

typedef float f32;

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

void x3_listFrameSetPosition(ListFrame *voiceHeader, f32 x, f32 y);

/* Sets the origin Y from slotStride * slotLast + 2 * slotBase, then places the plane at
 * (originX, origin Y) and offset, and calls njPlaneSetTintWord with 0x73221E1D. */
void x3_listFrameSetPlane(ListFrame *voice);

#endif /* INCLUDE_MAIN_LISTFRAME_H */
