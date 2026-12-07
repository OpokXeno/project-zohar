#include "common.h"

#include "main/planeHost.h"
#include "main/subHost.h"

/* String style flags of SubHost.subString that place the string in the box. */
#define SUB_HOST_STYLE_CENTRE 0x80
#define SUB_HOST_STYLE_RIGHT 0x200

/* Sets the offset of the plane to (x, y) and its size to (width, height) converted to float. */
void x3_njPlaneSetPlacement(NjPlane *plane, s32 width, s32 height, f32 x, f32 y) {
    x3_njPlaneSetOffset(plane, x, y);
    x3_njPlaneSetSize(plane, (f32)width, (f32)height);
}

/* Passes x, y, z to njPlaneSetTint as floats. */
void x3_njPlaneSetTintInt(NjPlane *plane, s32 x, s32 y, s32 z) {
    x3_njPlaneSetTint(plane, (f32)x, (f32)y, (f32)z);
}

/* Passes level to njPlaneSetLevel as a float. */
void x3_njPlaneSetLevelInt(NjPlane *plane, s32 level) {
    x3_njPlaneSetLevel(plane, (f32)level);
}

/* Stores frameLevel in the sub host, the level that subHostDrawFrame draws the frame with. */
void x3_subHostSetFrameLevel(SubHost *host, u8 frameLevel) {
    host->frameLevel = frameLevel;
}

/* Draws the sub host frame through njPlaneDrawDefault with the level stored in host->frameLevel. */
void x3_subHostDrawFrame(SubHost *host) {
    x3_njPlaneDrawDefault(&host->plane, host->frameLevel);
}

/* Places the string of a sub host inside its box: style 0x200 right-aligns it, 0x80 centres it horizontally,
 * otherwise it is drawn at the text offset. The vertical centre uses the string zoom. */
void x3_subHostPlaceString(SubHost *host) {
    NjString *string = &host->subString;
    s32 styleFlags = string->styleFlags;
    s32 boxWidth = (s32)host->plane.width;
    s32 boxHeight = (s32)host->plane.height;
    f32 textOffsetY = host->pointY;
    f32 boxLeft = host->plane.offset_x;
    f32 boxTop = host->plane.offset_y;
    f32 textOffsetX = host->pointX;
    s32 zoom = string->zoomY;
    f32 x;
    f32 y;

    if ((styleFlags & SUB_HOST_STYLE_RIGHT) != 0) {
        x = (boxLeft + (f32)boxWidth) - textOffsetX;
        y = ((boxTop + (f32)((boxHeight - zoom) / 2)) - 2.0f) + textOffsetY;
        x3_njStringSetPosition(string, x, y);
    } else if ((styleFlags & SUB_HOST_STYLE_CENTRE) != 0) {
        x = boxLeft + (f32)(boxWidth / 2);
        y = ((boxTop + (f32)((boxHeight - zoom) / 2)) - 2.0f) + textOffsetY;
        x3_njStringSetPosition(string, x, y);
    } else {
        x3_njStringSetPosition(string, boxLeft + textOffsetX, boxTop + textOffsetY);
    }
    x3_njStringDraw(string);
}

/* Returns the panel width (0x10) as an integer (no caller). */
s32 x3_linedPanelGetWidth(LinedPanel *host) {
    return (s32)host->originX;
}

/* Returns the panel height (0x14) as an integer. */
s32 x3_linedPanelGetHeight(LinedPanel *host) {
    return (s32)host->originY;
}

/* Clears the position, width, height, row spacing, margin and last row of a lined panel, then initialises its plane. */
void x3_linedPanelInit(LinedPanel *host) {
    host->offsetX = 0;
    host->offsetY = 0;
    host->originX = 0;
    host->originY = 0;
    host->rowBase = 0;
    host->rowStride = 0;
    x3_njPlaneInit(&host->plane);
    host->lastRow = 0;
}

/* Stores the title text when it is set; a null pointer keeps the current title. */
void x3_linedPanelSetTitle(LinedPanel *host, const char *titleText) {
    if (titleText != 0) {
        host->text = titleText;
    }
}

/* Stores the index of the last row. */
void x3_linedPanelSetLastRow(LinedPanel *host, s32 lastRow) {
    host->lastRow = lastRow;
}

/* Stores the panel width in pixels (0x10). */
void x3_linedPanelSetWidth(LinedPanel *host, f32 width) {
    host->originX = width;
}

/* Stores the margin above the first row and below the last. */
void x3_linedPanelSetMargin(LinedPanel *host, s32 margin) {
    host->rowBase = margin;
}

/* Stores the distance between two rows. */
void x3_linedPanelSetRowSpacing(LinedPanel *host, s32 rowSpacing) {
    host->rowStride = rowSpacing;
}

/* Stores the left and top edge of the panel (0x00, 0x04). */
void x3_linedPanelSetOffset(LinedPanel *host, f32 x, f32 y) {
    host->offsetX = x;
    host->offsetY = y;
}
