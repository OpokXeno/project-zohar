/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_TIWATSIM_H
#define INCLUDE_MAIN_TIWATSIM_H

/* Types owned by main/tu207 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"
#include "main/xgl_2.h"

/* One water simulation item (0x110 bytes) of a TiWaterSub table (src/main/TiWatSim.c, TiWater.c). */
typedef struct TiWatSimItem {
    u32 flags; /* +0x00: 0x2 and 0x4 select the two draw passes (tiWaterDrawItem), 0x100 set up */
    int cell_count;
    int cols;
    int rows;
    Vector4 translate; /* +0x10: the item transform is translate, rotate Y, scale */
    u8 unmodeled_20[0x04];
    float rotateY; /* +0x24 */
    u8 unmodeled_28[0x08];
    Vector4 scale; /* +0x30 */
    float grid_origin_x;
    u8 unmodeled_44[0x04];
    float grid_origin_z;
    u8 unmodeled_4C[0x04];
    float cell_spacing;
    float wave_speed; /* +0x54 (tiWatSimAdvance) */
    float drop_amount;
    u8 unmodeled_5C[0x04];
    float drawPair[2]; /* +0x60: sent by tiWaterDrawItem (tiWaterSendItemPair) */
    float *height_buffer_a;
    float *height_buffer_b;
    u32 height_offset_a; /* +0x70: height_buffer_a as an offset from the table (tiWaterRegisterSub) */
    u32 height_offset_b; /* +0x74 */
    u32 mask_offset;
    u32 normals_offset;
    u8 unmodeled_80[0x04];
    u8 *block;
    u8 unmodeled_88[0x08];
    Matrix transform; /* +0x90: translate, rotate Y, scale (tiWaterRegisterSub) */
    Matrix matrix;    /* +0xD0: the inverse of transform */
} TiWatSimItem;

/* A water table (the sub-object of a TiWaterObject): magic "WAT ", the number of items and the items. */
typedef struct TiWaterSub {
    int magic; /* +0x00: "WAT " */
    unsigned char unmodeled_04[4];
    unsigned int active; /* +0x08: number of items */
    unsigned char unmodeled_0c[4];
    TiWatSimItem items[1]; /* +0x10: `active` items */
} TiWaterSub;

#endif
