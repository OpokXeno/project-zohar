/* header_harvest: hand-maintained (owner header of the menu atlas font drawing; tools/header_harvest.py leaves it
 * alone). */
#ifndef INCLUDE_MAIN_XGLFONTDRAW_H
#define INCLUDE_MAIN_XGLFONTDRAW_H

/* Functions of xglFontDraw.c used by other TUs. */

#include "shared.h"
#include "x3_draw.h"

/* PORT: draws vertices (register values) with the menu atlas as the texture in the palette at clutOffset blocks from
 * the atlas, the texels limited to texel columns u0 to u1 and rows v0 to v1 (the region clamp). flags as for
 * x3_ui2d_draw. */
void x3_xglFontAtlasDraw(unsigned int clutOffset, int kind, int flags, int u0, int u1, int v0, int v1,
                         const X3DrawVertex *vertices, int count);

void x3_xglFontQueueTextureBind(u8 *atlasBuffer);

/* Screen rectangle of one glyph run: screen origin, texel origin, size and the CLUT offset. */
typedef struct GlyphRect {
    u16 screenX;
    u16 screenY;
    u16 texU;
    u16 texV;
    u16 width;
    u16 height;
    u16 clutOffset;
    u16 unmodeled_E;
} GlyphRect;

/* Binds the menu atlas (gMenuAtlasBuffer) as the texture when it is loaded. */
void x3_xglFontBindAtlas(void);
/* Resets the font draw state. */
void x3_xglFontResetState(void);
/* Queues one textured sprite of the menu atlas (two sprite vertices) and submits the packet. */
void x3_xglFontQueueGlyphRect(GlyphRect *rect);
/* Draws a row of the menu frame: the first of the 8 flag entries of the row flag table that matches the mask. */
void x3_xglFontQueueFlaggedRow(u16 x, u16 y, s32 rowFlagMask);
/* Width in pixels of a string at the given scale (sum of the glyph advances). */
s32 x3_xglFontTextWidth(const s8 *text, s32 scale);

/* Draws one character at GS position (x, y): a digit as a scaled digit, any other glyph as a textured sprite.
   Returns the advance in pixels. */
s32 x3_xglFontDrawCharScaled(u16 x, u16 y, s8 character, s32 scale);
/* Draws text from GS position (x, y) at the given scale and returns its width in pixels. */
s32 x3_xglFontDrawStringScaled(u16 x, u16 y, const s8 *text, s32 scale);
/* Draws text right-aligned at x (it starts 16 times its width to the left) and returns its width in pixels. */
s32 x3_xglFontDrawRightAligned16(u16 x, u16 y, const s8 *text, s32 scale);
/* Draws text right-aligned at x (it starts 8 times its width to the left, half the shift of xglFontDrawRightAligned16)
   and returns its width in pixels. */
s32 x3_xglFontDrawRightAlignedHalfCell(u16 x, u16 y, const s8 *text, s32 scale);
/* Draws the digits of number leftwards from GS position (x, y), least significant first; returns the total
   advance in pixels. */
s32 x3_xglFontDrawDigits(u16 x, u16 y, u32 number, s32 scale);
/* Like xglFontDrawDigits, but always draws at least two digit positions (a leading zero is drawn). */
s32 x3_xglFontDrawDigitsMinTwo(u16 x, u16 y, u32 number, s32 scale);
/* Draws an unsigned number right-aligned at baseX; the width of its digits is subtracted first. */
s32 x3_xglFontDrawUnsignedNumber(u16 x, u16 y, s32 number, s32 scale);
/* The same two drawers with the second digit set. */
s32 x3_xglFontDrawDigitsLower(u16 x, u16 y, u32 number, s32 scale);
void x3_xglFontDrawUnsignedNumberLower(u16 x, u16 y, s32 number, s32 scale);

/* Sets the horizontal step of one digit at scale 1, in 1/16 pixel units. */
void x3_xglFontSetDigitStep(s16 digitStep);

#endif /* INCLUDE_MAIN_XGLFONTDRAW_H */
