/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_FONTQUEUE_H
#define INCLUDE_MAIN_FONTQUEUE_H

#include "shared.h"

/* Screen rectangle in GS coordinates: left/top corner and right/bottom corner. */
typedef struct FontRect {
    u16 left;
    u16 top;
    u16 right;
    u16 bottom;
} FontRect;

/* Screen position in GS coordinates. */
typedef struct ScreenPoint {
    u16 x;
    u16 y;
} ScreenPoint;

/* GS coordinate of a screen cell: 16 sub-pixel units per cell, origin offset 0x6FF8 / 0x71F8. The snapped variants
   clear the low 3 bits (the 8-unit grid xglFontDrawStringScaled and xglFontDrawDigits position text on). */
#define GS_PIXEL_MASK 0xFFF8
#define CELL_GS_X(cellX) (((cellX) << 4) + 0x6FF8)
#define CELL_GS_Y(cellY) (((cellY) << 4) + 0x71F8)
#define CELL_GS_X_SNAPPED(cellX) (CELL_GS_X(cellX) & GS_PIXEL_MASK)
#define CELL_GS_Y_SNAPPED(cellY) (CELL_GS_Y(cellY) & GS_PIXEL_MASK)
/* The screen cell of a GS coordinate. */
#define GS_CELL_X(gsX) (((gsX) - 0x6FF8) >> 4)
#define GS_CELL_Y(gsY) (((gsY) - 0x71F8) >> 4)

/* Draws the tinted box of rect, then either its inner rect (blendMode set) or a sprite fill of the same rect.
   inset packs the x inset (high bits) and the y inset (low nibble). */
void x3_xglFontDrawBoxBlend(FontRect *rect, int inset, u32 colour, u32 blendMode);

/* Draws rect as a framed rectangle at overlay level `level` with the default overlay colour. */
void x3_xglFontDrawDefault(FontRect *rect, s32 level);

/* Queues the test, Z buffer, ALPHA and RGBAQ state and one sprite, then resets the font depth index to 1. */
void x3_fontQueueSpriteReset(void);
/* Same queue as fontQueueSpriteReset with another TEST record (ZTST 1, ALPHA 2 blend), an RGBAQ of 0 and one sprite. */
void x3_fontQueueSpriteBlack(void);

/* Queues a filled rect with four colours: colours[] indexed by the nibbles of colourNibbles (top-left corner from
   the highest nibble). */
void x3_fontQueueRectFourColors(FontRect *rect, u32 *colours, u32 colourNibbles);

/* Draws the framed font box of rect: two corner-bevel strips in two colours and a triangle in front, then an
   overlay pass when overlayLevel is set. */
void x3_xglFontDrawFramedRect(FontRect *rect, s32 overlayLevel, s32 overlayColour);

/* The scale (0x80 = 1) the red, green and blue bytes of every queued colour are multiplied by. */
void x3_xglFontSetColorScale(u8 colorScale);
u8 x3_xglFontGetColorScale(void);
/* The packed RGBA colour state set by fontQueueColorState. */
s32 x3_xglFontGetStateMask(void);
/* The font depth index (the Z of every 2D primitive) and its setter. */
s32 x3_xglFontGetDepthIndex(void);
void x3_xglFontSetDepthIndex(s32 depthIndex);
/* alpha multiplied by the alpha scale (0x80 = 1). */
s32 x3_xglFontScaleAlpha(s32 alpha);
/* Adds delta to the font depth index (gFontDepthIndex), the Z of every 2D primitive. */
void x3_xglFontDepthIndexAdd(s32 delta);

/* The title escape string printed at the origin before a titled text. */
extern const char x3_xglFontTitleString[];
/* Prints text at (x, y) at the current depth index + 2 (xglFontPrint takes a depth, not a colour). */
void x3_xglFontPrintIndexed(s32 x, s32 y, const char *text);
/* Prints the title at the origin, then text at (x, y) with its escapes, then the pending button glyph when one is
   set. */
void x3_xglFontPrintTitledText(s32 x, s32 y, char *text, s32 labelValue);
/* Rewrites each "%button<digit>" in text, in place, into the escape that draws the button glyph. */
void x3_xglFontExpandButtonEscapes(char *text);
/* Copies text into the number buffer; a literal backslash-n becomes a space followed by the code 7. */
char *x3_xglFontCopyWithSpaceBreaks(const char *text);

void x3_xglFontSetAlphaScale(s32 alphaScale);
/* The font alpha scale (0 to 255, 128 for full alpha). */
s32 x3_xglFontGetAlphaScale(void);

void x3_fontQueueColorState(int mask);
void x3_fontQueueDepthTest(int depthTest);

/* Queues a SCISSOR record for the given GS pixel bounds. */
void x3_fontQueueScissor(int scissorLeft, int scissorTop, int scissorRight, int scissorBottom);
/* Queues the scissor of the whole screen. */
void x3_fontQueueFullScissor(void);

/* Queue one line or one sprite between two GS points, with the current depth index as Z. */
void x3_fontQueueLine(u16 startX, u16 startY, u16 endX, u16 endY);
void x3_fontQueueSprite(u16 startX, u16 startY, u16 endX, u16 endY);

/* Queues rect as a sprite shaded with two colours: one bit per corner of colourNibbles picks secondColour. */
void x3_fontQueueRectTwoColors(FontRect *rect, u32 firstColour, u32 secondColour, u32 colourNibbles);

/* Draws a framed rect: the two-colour bevel frame, then the inner rect filled with colour (blend set) or as a sprite.
 */
void x3_fontDrawFramedRect(FontRect *rect, int inset, u32 colour, u32 blend);

void x3_fontQueueColorStateRaw(int mask);
void x3_fontQueueAlphaBlend(int alphaBlendMode);
/* The picture drawn into: a page of picture memory, or the page the frame is drawn into. */
void x3_fontQueueFrameBuffer(u16 page, s32 psm);
void x3_fontQueueDisplayFrameBuffer(void);
void x3_fontQueuePoints(u16 *points, int pointCount);
void x3_fontQueueColoredPoints(ScreenPoint *points, u32 *colourTable, u32 nibbles, int pointCount);
void x3_fontQueueFanPoints(ScreenPoint *points, u32 *colourTable, u32 colourIndexes, int pointCount);
void x3_fontQueueOutline(u16 startX, u16 startY, u16 endX, u16 endY);
void x3_fontQueueBevelFrame(FontRect *rect, int inset, int firstColor, int secondColor);
void x3_fontQueueBevelFrameReversed(FontRect *rect, int inset, int firstColor, int secondColor);

#endif /* INCLUDE_MAIN_FONTQUEUE_H */
