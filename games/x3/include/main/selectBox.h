#ifndef INCLUDE_MAIN_SELECTBOX_H
#define INCLUDE_MAIN_SELECTBOX_H

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* Position block of an object: the origin (0x10/0x14) and the local and world coordinates (0x20-0x2C). */
struct ObjectPosition {
    u8 pad_00[0x10];
    f32 originX;
    f32 originY;
    u8 pad_18[0x8];
    f32 localX;
    f32 localY;
    f32 worldX;
    f32 worldY;
};

void x3_selectBoxDrawEntry(s32 value);

#endif /* INCLUDE_MAIN_SELECTBOX_H */
