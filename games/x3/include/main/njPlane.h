/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_NJPLANE_H
#define INCLUDE_MAIN_NJPLANE_H

/* Plane record: the 0x80-byte block this TU initialises; xglMatrixUnit takes the sub-record at +0x80. */
typedef struct NjPlane {
    f32 offset_x;  /* 0x00 */
    f32 offset_y;  /* 0x04 */
    f32 tint[3];   /* 0x08, passed as a vector to njPlaneTintVectorSet */
    f32 level;     /* 0x14, clamped to 0..127 */
    f32 width;     /* 0x18 plane width in pixels */
    f32 height;    /* 0x1C plane height in pixels */
    s32 depth;     /* 0x20 GS Z value (depth) of the plane, not a colour */
    s32 mode;      /* 0x24 */
    s32 bounds[4]; /* 0x28..0x37 */
    u8 unk_38[0x48];
} NjPlane;

void x3_njPlaneSetTint(NjPlane *plane, f32 r, f32 g, f32 b);

#endif /* INCLUDE_MAIN_NJPLANE_H */
