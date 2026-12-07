#include "common.h"

typedef int s32;

typedef float f32;

typedef unsigned char u8;

void x3_njPlaneSetOffset();
void x3_njPlaneSetSize(s32 planeElement, f32 scale, f32 y);

/* The lined panel record (the first 0x100 bytes are what listFrameDraw reads as SeVoiceHeader): a framed panel with
 * ruled rows and an optional title. */
typedef struct LinedPanel {
    f32 left;        /* 0x00 */
    f32 top;         /* 0x04 */
    u8 unk_08[0x8];  /* 0x08 */
    f32 width;       /* 0x10: width in pixels */
    f32 height;      /* 0x14: computed: row spacing * last row + 2 * margin */
    u8 unk_18[0x8];  /* 0x18 */
    u8 plane[0xA0];  /* 0x20, njPlane record passed to njPlaneInit (first 0xA0 bytes): the frame */
    u8 unk_C0[0x20]; /* 0xC0 */
    s32 rowSpacing;  /* 0xE0: distance between two rows */
    s32 margin;      /* 0xE4: margin above the first row and below the last */
    u8 unk_E8[0x10]; /* 0xE8 */
    s32 titleText;   /* 0xF8: the title text, a null pointer keeps the old title */
    s32 lastRow;     /* 0xFC: index of the last row */
} LinedPanel;

/* The sub host record (SubHost of subHost.c, 0x1E0 bytes) as the string placement code reads it: a plane with a string
 * on it. */
typedef struct SubHostBox {
    f32 planeLeft;         /* 0x00 */
    f32 planeTop;          /* 0x04 */
    u8 unk_08[0x10];       /* 0x08 */
    f32 planeWidth;        /* 0x18 */
    f32 planeHeight;       /* 0x1C */
    u8 plane[0xA0];        /* 0x20, njPlane record */
    f32 textOffsetX;       /* 0xC0 */
    f32 textOffsetY;       /* 0xC4 */
    u8 unk_C8[0x8];        /* 0xC8 */
    u8 stringRecord[0x10]; /* 0xD0, string record passed to njStringSetPosition */
    u8 unk_E0[0x8];        /* 0xE0 */
    s32 styleFlags;        /* 0xE8: style flags of the string (+0x18 of the string) */
    u8 unk_EC[0xDE];       /* 0xEC */
    u8 stringZoom;         /* 0x1CA: vertical zoom of the string (+0xFA of the string) */
    u8 unk_1CB[0x5];       /* 0x1CB */
    u8 frameLevel;         /* 0x1D0: level of the frame drawn by subHostDrawFrame */
} SubHostBox;

/* String style flags of SubHostBox.styleFlags that place the string in the box. */
#define SUB_HOST_STYLE_CENTRE 0x80
#define SUB_HOST_STYLE_RIGHT 0x200

/* Calls njPlaneSetOffset, then njPlaneSetSize with (x, y) converted to float. */
void x3_njPlaneSetPlacement(s32 planeElement, s32 x, s32 y) {
    x3_njPlaneSetOffset();
    x3_njPlaneSetSize(planeElement, (f32)x, (f32)y);
}

void x3_njPlaneSetTint(f32 red, f32 green, f32 blue);

/* Passes x, y, z to njPlaneSetTint as floats; the first argument is not used. */
void x3_njPlaneSetTintInt(s32 unusedFirst, s32 x, s32 y, s32 z) {
    x3_njPlaneSetTint((f32)x, (f32)y, (f32)z);
}

void x3_njPlaneSetLevel(f32 level);

/* Passes level to njPlaneSetLevel as a float; the first argument is not used. */
void x3_njPlaneSetLevelInt(s32 unusedFirst, s32 level) {
    x3_njPlaneSetLevel((f32)level);
}

/* Stores frameLevel in the sub host byte +0x1D0, the level that subHostDrawFrame draws the frame with. */
void x3_subHostSetFrameLevel(SubHostBox *host, u8 frameLevel) {
    host->frameLevel = frameLevel;
}

void x3_njPlaneDrawDefault(SubHostBox *host, u8 level);

/* Draws the sub host frame through njPlaneDrawDefault with the level stored in host->frameLevel. */
void x3_subHostDrawFrame(SubHostBox *host) {
    x3_njPlaneDrawDefault(host, host->frameLevel);
}

void x3_njStringSetPosition(void *string, f32 x, f32 y);
s32 x3_njStringDraw(void *string);

/* Places the string of a sub host inside its box: style 0x200 right-aligns it, 0x80 centres it horizontally,
 * otherwise it is drawn at the text offset. The vertical centre uses the string zoom. */
void x3_subHostPlaceString(SubHostBox *host) {
    void *string;
    s32 styleFlags;
    s32 boxWidth;
    s32 boxHeight;
    f32 textOffsetY;
    f32 boxLeft;
    f32 boxTop;
    f32 textOffsetX;
    s32 zoom;
    f32 x;
    f32 y;

    styleFlags = host->styleFlags;
    boxWidth = (s32)host->planeWidth;
    boxHeight = (s32)host->planeHeight;
    textOffsetY = host->textOffsetY;
    boxLeft = host->planeLeft;
    boxTop = host->planeTop;
    textOffsetX = host->textOffsetX;
    zoom = host->stringZoom;
    if ((styleFlags & SUB_HOST_STYLE_RIGHT) != 0) {
        string = host->stringRecord;
        x = (boxLeft + (f32)boxWidth) - textOffsetX;
        y = ((boxTop + (f32)((boxHeight - zoom) / 2)) - 2.0f) + textOffsetY;
        x3_njStringSetPosition(string, x, y);
    } else if ((styleFlags & SUB_HOST_STYLE_CENTRE) != 0) {
        string = host->stringRecord;
        x = boxLeft + (f32)(boxWidth / 2);
        y = ((boxTop + (f32)((boxHeight - zoom) / 2)) - 2.0f) + textOffsetY;
        x3_njStringSetPosition(string, x, y);
    } else {
        string = host->stringRecord;
        x3_njStringSetPosition(string, boxLeft + textOffsetX, boxTop + textOffsetY);
    }
    x3_njStringDraw(string);
}

/* Returns the panel width (0x10) as an integer (no caller). */
s32 x3_linedPanelGetWidth(LinedPanel *host) {
    return (s32)host->width;
}

/* Returns the panel height (0x14) as an integer. */
s32 x3_linedPanelGetHeight(LinedPanel *host) {
    return (s32)host->height;
}

void x3_njPlaneInit(u8 *plane);

/* Clears the position, width, height, row spacing, margin and last row of a lined panel, then initialises its plane. */
void x3_linedPanelInit(LinedPanel *host) {
    host->left = 0;
    host->top = 0;
    host->width = 0;
    host->height = 0;
    host->margin = 0;
    host->rowSpacing = 0;
    x3_njPlaneInit(host->plane);
    host->lastRow = 0;
}

/* Stores the title text when it is nonzero; zero keeps the current title. */
void x3_linedPanelSetTitle(LinedPanel *host, s32 titleText) {
    if (titleText != 0) {
        host->titleText = titleText;
    }
}

/* Stores the index of the last row. */
void x3_linedPanelSetLastRow(LinedPanel *host, s32 lastRow) {
    host->lastRow = lastRow;
}

/* Stores the panel width in pixels (0x10). */
void x3_linedPanelSetWidth(LinedPanel *host, f32 width) {
    host->width = width;
}

/* Stores the margin above the first row and below the last. */
void x3_linedPanelSetMargin(LinedPanel *host, s32 margin) {
    host->margin = margin;
}

/* Stores the distance between two rows. */
void x3_linedPanelSetRowSpacing(LinedPanel *host, s32 rowSpacing) {
    host->rowSpacing = rowSpacing;
}

/* Stores the left and top edge of the panel (0x00, 0x04). */
void x3_linedPanelSetOffset(LinedPanel *host, f32 x, f32 y) {
    host->left = x;
    host->top = y;
}
