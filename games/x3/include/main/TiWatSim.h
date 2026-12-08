/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_TIWATSIM_H
#define INCLUDE_MAIN_TIWATSIM_H

/* Types owned by main/tu207 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include <stddef.h>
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
    /* +0x68, +0x6C: the two height buffers, as offsets from this item. The item is part of the file's data, made of
     * 32-bit words: the original kept two addresses here. tiWatSimUpdate swaps the two words. */
    int height_from_item_a;
    int height_from_item_b;
    u32 height_offset_a; /* +0x70: height_buffer_a as an offset from the table (tiWaterRegisterSub) */
    u32 height_offset_b; /* +0x74 */
    u32 mask_offset;
    u32 normals_offset;
    u8 unmodeled_80[0x04];
    int block_from_item; /* +0x84: the water table the item belongs to, as an offset from this item */
    u8 unmodeled_88[0x08];
    Matrix transform; /* +0x90: translate, rotate Y, scale (tiWaterRegisterSub) */
    Matrix matrix;    /* +0xD0: the inverse of transform */
} TiWatSimItem;

_Static_assert(sizeof(TiWatSimItem) == 0x110, "water item of the file");
_Static_assert(offsetof(TiWatSimItem, block_from_item) == 0x84, "water item block slot");

/* The two height buffers of an item and the table it belongs to. */
#define TI_WAT_HEIGHT_A(item) ((float *)((char *)(item) + (item)->height_from_item_a))
#define TI_WAT_HEIGHT_B(item) ((float *)((char *)(item) + (item)->height_from_item_b))
#define TI_WAT_BLOCK(item) ((u8 *)(item) + (item)->block_from_item)

/* A water table (the sub-object of a TiWaterObject): magic "WAT ", the number of items and the items. */
typedef struct TiWaterSub {
    int magic; /* +0x00: "WAT " */
    unsigned char unmodeled_04[4];
    unsigned int active; /* +0x08: number of items */
    unsigned char unmodeled_0c[4];
    TiWatSimItem items[1]; /* +0x10: `active` items */
} TiWaterSub;

#endif
