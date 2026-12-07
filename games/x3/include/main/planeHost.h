#ifndef INCLUDE_MAIN_PLANEHOST_H
#define INCLUDE_MAIN_PLANEHOST_H

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* One struct for two different records. Lined panel (planeHost setters): offset_x/offset_y left and top edge, level the
 * width, unk_14 the height, unk_E0 the row spacing, unk_E4 the margin, channelHandle the title text, unk_FC the last
 * row. Sub host (subHostSetFrameLevel, subHostDrawFrame, subHostPlaceString): offset_x/offset_y and
 * stringWidth/stringHeight the plane box, anchorX/anchorY the text offset, flags the string style, lineSpan the string
 * zoom, planeMode the frame level. */
typedef struct PlaneHost {
    f32 offset_x;          /* 0x00 */
    f32 offset_y;          /* 0x04 */
    u8 unk_08[0x8];        /* 0x08 */
    f32 width;             /* 0x10 */
    f32 height;            /* 0x14 */
    f32 stringWidth;       /* 0x18 */
    f32 stringHeight;      /* 0x1C */
    u8 plane[0xA0];        /* 0x20, njPlane record passed to njPlaneInit (first 0xA0 bytes) */
    f32 anchorX;           /* 0xC0 */
    f32 anchorY;           /* 0xC4 */
    u8 unk_C8[0x8];        /* 0xC8 */
    u8 stringRecord[0x10]; /* 0xD0, string record passed to njStringSetPosition */
    s32 rowSpacing;        /* 0xE0 */
    s32 margin;            /* 0xE4 */
    s32 flags;             /* 0xE8 */
    u8 unk_EC[0xC];        /* 0xEC */
    s32 titleText;         /* 0xF8 */
    s32 lastRow;           /* 0xFC */
    u8 unk_100[0xCA];      /* 0x100 */
    u8 stringZoom;         /* 0x1CA */
    u8 unk_1CB[0x5];       /* 0x1CB */
    u8 frameLevel;         /* 0x1D0 */
} PlaneHost;

void x3_linedPanelSetTitle(PlaneHost *host, s32 channelHandle);

#endif /* INCLUDE_MAIN_PLANEHOST_H */
