#include "common.h"
#include "main/xglFontDraw.h"

#include "main/Packet.h"
#include "main/xgl_render.h"
#include "x3_ui2d.h"
#include "main/xgl_font.h"

#include "main/fontQueue.h"
/* The drawers of the menu atlas (the 1024 x 256 picture of 8-bit texels the menu letters, digits, gauges and frame
 * pieces are cut from). The original wrote the texture, palette, clamp and sprite registers into the direct queue. The
 * port sets the same values on the 2D state (x3_ui2d.h) and draws the sprite there. */

extern unsigned char x3_gMenuAtlasBuffer[];
extern XglRenderStateBlock x3_gRenderStateBlock;
s32 x3_xglFontGetDepthIndex(void);

/* The block of texture memory the atlas is sent to (the render state's texture page, in blocks): the atlas texels lie
 * there, and its palettes at the offsets the drawers add. */
#define FONT_CLUT_BASE ((unsigned int)x3_gRenderStateBlock.texture_base << 5)
/* The atlas texture: 1024 texels a row, 8-bit texels. */
#define FONT_ATLAS_BUFFER_WIDTH 16
#define FONT_ATLAS_PSMT8 0x13

/* Binds the menu atlas gMenuAtlasBuffer as the current texture when one is loaded (see xglFontQueueTextureBind);
 * otherwise does nothing. */
void x3_xglFontBindAtlas(void) {
    x3_xglFontQueueTextureBind(x3_gMenuAtlasBuffer);
}

/* Sends the menu atlas and makes it the texture (its alpha taking part, modulated by the vertex colour) with linear
 * sampling. */
void x3_xglFontQueueTextureBind(u8 *fontBuffer) {
    if (fontBuffer != 0) {
        x3_xglPacketTextureTrans(fontBuffer);
        x3_ui2d_texture(FONT_CLUT_BASE, FONT_ATLAS_BUFFER_WIDTH, FONT_ATLAS_PSMT8, FONT_CLUT_BASE, 1, 0);
        x3_ui2d_filter(1);
    }
}

/* The original's texture flush: nothing for the port, the textures are pictures of their own. */
void x3_xglFontQueueTextureFlush(void) {
}

void x3_xglFontAtlasDraw(unsigned int clutOffset, int kind, int flags, int u0, int u1, int v0, int v1,
                         const X3DrawVertex *vertices, int count) {
    x3_ui2d_palette(FONT_CLUT_BASE + clutOffset);
    x3_ui2d_clamp(2, 2, u0, u1, v0, v1);
    x3_ui2d_draw(kind, flags | X3_UI2D_TEXTURED, vertices, count);
}

/* A blended sprite of the atlas from texel (u0, v0) to (u1, v1) (sixteenths) at (x0, y0) to (x1, y1) in the palette at
 * clutOffset, the texels limited to the region clamp of texel columns cu0 to cu1 and rows cv0 to cv1. */
static void atlasSprite(unsigned int clutOffset, int cu0, int cu1, int cv0, int cv1, int u0, int v0, u32 x0, u32 y0,
                        int u1, int v1, u32 x1, u32 y1, s32 depth) {
    X3DrawVertex corners[2];

    x3_ui2d_vertex(&corners[0], x0, y0, (u32)depth, u0, v0);
    x3_ui2d_vertex(&corners[1], x1, y1, (u32)depth, u1, v1);
    x3_xglFontAtlasDraw(clutOffset, X3_DRAW_SPRITES, X3_UI2D_BLEND, cu0, cu1, cv0, cv1, corners, 2);
}


/* Resets the drawing state of the menu atlas: flushes the font queue, binds the atlas, sets the depth test off and adds
 * 2 to the depth index. */
void x3_xglFontResetState(void) {
    x3_xglFontFlush();
    x3_xglFontBindAtlas();
    x3_fontQueueDepthTest(0);
    x3_xglFontDepthIndexAdd(2);
}

/* Queues one textured sprite of the menu atlas from the rectangle record (texel position and size, screen position,
 * CLUT offset) and submits the packet. */
void x3_xglFontQueueGlyphRect(GlyphRect *rect) {
    atlasSprite(rect->clutOffset, rect->texU >> 4, ((rect->texU + rect->width) >> 4) - 1, rect->texV >> 4,
                ((rect->texV + rect->height) >> 4) - 1, rect->texU, rect->texV, rect->screenX, rect->screenY,
                rect->texU + rect->width, rect->texV + rect->height, rect->screenX + rect->width,
                rect->screenY + rect->height, x3_xglFontGetDepthIndex());
}

const unsigned short x3_gFontRowFlagTable[8] = {32, 64, 16, 128, 4, 1, 8, 2};

/* Draws a row of the menu frame: the row is the first of the 8 flag entries of gFontRowFlagTable that matches the mask.
 */
void x3_xglFontQueueFlaggedRow(u16 x, u16 y, s32 rowFlagMask) {
    s32 rowIndex;
    const u16 *rowFlagEntry;
    s32 rowHeight;
    s32 rowTop;
    s32 rowBottom;

    rowFlagEntry = x3_gFontRowFlagTable;
    for (rowIndex = 0; rowIndex < 8; rowIndex++) {
        if ((rowFlagMask & *rowFlagEntry) != 0) {
            break;
        }
        rowFlagEntry++;
    }
    if (rowIndex == 8) {
        return;
    }
    rowHeight = 352;
    if (rowIndex < 4) {
        rowHeight = 272;
    }
    rowTop = rowIndex * 288 + (rowHeight - 272) * (rowIndex - 4) + 16;
    rowBottom = rowTop + rowHeight;
    atlasSprite(820, rowTop >> 4, (rowBottom >> 4) - 1, 151, 167, rowTop, 0x970, x, y, rowBottom, 0xA80, x + rowHeight,
                y + 272, x3_xglFontGetDepthIndex());
}

typedef signed char s8;

/* Maps a character to its glyph index in the atlas: A-Z are 0x00-0x19 (W is 0x1E), a-z are 0x20-0x39, the symbols
 * * / - : . ! are 0x16, 0x1A, 0x1B, 0x1C, 0x1D, 0x1F, and any other character is 0x40 (no letter). */
s32 x3_xglFontGlyphIndex(s8 character) {
    s32 upperOffset;
    s32 glyphIndex;

    upperOffset = character - 0x41;
    if ((u32)(upperOffset & 0xFF) < 0x1AU) {
        glyphIndex = (character != 0x57) ? upperOffset : 0x1E;
    } else if ((u32)(character - 0x61) < 0x1AU) {
        glyphIndex = upperOffset;
    } else {
        switch (character) {
        case 0x2A: glyphIndex = 0x16; break;
        case 0x2F: glyphIndex = 0x1A; break;
        case 0x2D: glyphIndex = 0x1B; break;
        case 0x3A: glyphIndex = 0x1C; break;
        case 0x2E: glyphIndex = 0x1D; break;
        case 0x21: glyphIndex = 0x1F; break;
        default: glyphIndex = 0x40; break;
        }
    }
    return glyphIndex;
}

/* Advance width of each letter glyph of the atlas, indexed by the glyph index of xglFontGlyphIndex (entry 0x40 is the
 * width of any other character, a digit included). */
const signed char x3_gFontGlyphWidthTable[72] = {15, 13, 13, 14, 12, 12, 14, 13, 8,  14, 13, 12, 15, 13, 14, 13, 15, 14,
                                              13, 14, 13, 14, 14, 14, 14, 13, 11, 10, 8,  8,  17, 8,  14, 13, 13, 13,
                                              14, 12, 13, 14, 8,  13, 12, 9,  14, 13, 13, 13, 13, 13, 13, 11, 14, 13,
                                              14, 13, 13, 13, 0,  0,  0,  0,  0,  0,  8,  0,  0,  0,  0,  0,  0,  0};

/* Advance width of a character: its entry in gFontGlyphWidthTable. */
s8 x3_xglFontGlyphWidth(s8 character) {
    return x3_gFontGlyphWidthTable[x3_xglFontGlyphIndex(character)];
}

/* Width in pixels of a string at the given scale: the sum of the glyph widths, each reduced by one scale step. A digit
 * counts the table width 8 here, although xglFontDrawDigitScaled advances it by gFontDigitStep (10). */
s32 x3_xglFontTextWidth(const s8 *text, s32 scale) {
    s32 totalWidth;
    s32 glyphWidth;
    const s8 *cursor;

    if (text == 0) {
        return 0;
    }
    totalWidth = 0;
    cursor = text;
    while (*cursor != 0) {
        glyphWidth = x3_xglFontGlyphWidth(*cursor++);
        totalWidth += ((glyphWidth * scale) - scale) >> 4;
    }
    return totalWidth;
}

s32 x3_xglFontDrawDigitScaled(s32 x, s32 y, u32 digit, s32 scale);

/* Draws one character: a digit goes to xglFontDrawDigitScaled, any other glyph is a textured sprite. Returns the
 * advance. */
s32 x3_xglFontDrawCharScaled(u16 x, u16 y, s8 character, s32 scale) {
    s32 glyphWidth;
    s32 advance;
    s32 glyphIndex;
    s32 texU;
    s32 texV;
    s32 glyphHeight;

    if ((u8)(character - '0') < 10) {
        return x3_xglFontDrawDigitScaled(x, (u16)(y - 0x10), (u32)(character - '0'), scale);
    }
    glyphHeight = scale << 4;
    glyphWidth = x3_xglFontGlyphWidth(character) << 4;
    advance = (glyphWidth * scale) >> 4;
    glyphIndex = x3_xglFontGlyphIndex(character);
    if (glyphIndex < 0x40) {
        unsigned int clutOffset;

        if (glyphIndex >= 0x20) {
            glyphIndex &= 0x1F;
            texU = ((glyphIndex & 0xF) << 8) | 0x3000;
            texV = (glyphIndex >> 4) << 8;
            clutOffset = 968;
        } else {
            texU = (glyphIndex & 0xF) << 8;
            if (glyphIndex == 0x1F) {
                texU += 0x40;
            }
            texV = (glyphIndex >> 4) << 8;
            clutOffset = 776;
        }
        atlasSprite(clutOffset, texU >> 4, ((texU + glyphWidth) >> 4) - 1, texV >> 4, ((texV + 0x100) >> 4) - 1, texU,
                    texV, x, y, texU + glyphWidth, texV + 0x100, x + advance, y + glyphHeight,
                    x3_xglFontGetDepthIndex());
    }
    return (advance - scale) >> 4;
}

/* Draws a string from (x, y) at the given scale and returns its width in pixels. */
s32 x3_xglFontDrawStringScaled(u16 x, u16 y, const s8 *text, s32 scale) {
    s32 advanceTotal;
    const s8 *cursor;

    if (text == 0) {
        return 0;
    }
    advanceTotal = 0;
    cursor = text;
    while (*cursor != 0) {
        advanceTotal += x3_xglFontDrawCharScaled((x + advanceTotal) & 0xFFFF, y, *cursor, scale) << 4;
        cursor++;
    }
    return advanceTotal >> 4;
}

/* Draws the string right-aligned at x: it starts 16 times its width to the left. Returns its width in pixels. */
s32 x3_xglFontDrawRightAligned16(u16 x, u16 y, const s8 *text, s32 scale) {
    x -= x3_xglFontTextWidth(text, scale) * 0x10;
    return x3_xglFontDrawStringScaled(x, y, text, scale);
}

/* Same as xglFontDrawRightAligned16 but the shift is 8 per unit of width instead of 16. */
s32 x3_xglFontDrawRightAlignedHalfCell(u16 x, u16 y, const s8 *text, s32 scale) {
    x -= x3_xglFontTextWidth(text, scale) * 8;
    return x3_xglFontDrawStringScaled(x, y, text, scale);
}

/* Horizontal step of one digit at scale 1, in 1/16 pixel units. */
extern u16 x3_gFontDigitStep;

/* Sets the horizontal digit step used by xglFontDrawDigitScaled (gFontDigitStep). */
void x3_xglFontSetDigitStep(s16 digitStep) {
    x3_gFontDigitStep = digitStep;
}

/* Queues one digit sprite (font digits 0-9 sit in texture columns 9,0,1,...,8) and returns its advance. */
s32 x3_xglFontDrawDigitScaled(s32 x, s32 y, u32 digit, s32 scale) {
    s32 glyphX;
    s32 glyphY;
    s32 glyphW;
    s32 glyphH;
    s32 texU;

    texU = ((((s8)digit + 9) % 10) * 13) << 4;
    glyphX = x & 0xFFFF;
    glyphY = y & 0xFFFF;
    glyphW = 13 * scale;
    glyphH = 17 * scale;
    atlasSprite(780, texU >> 4, (texU >> 4) + 12, 32, 48, texU, 512, glyphX, glyphY, texU + 208, 784, glyphX + glyphW,
                glyphY + glyphH, x3_xglFontGetDepthIndex());
    return (x3_gFontDigitStep * scale) >> 4;
}

s32 x3_unsignedDecimalDigits(s32);

/* Draws an unsigned number from x to the right: x is the left edge and the digits are drawn from the last one leftwards
 * (xglFontDrawDigits), starting one digit-run width to the right of x. Returns the advance. */
s32 x3_xglFontDrawUnsignedNumber(u16 x, u16 y, s32 number, s32 scale) {
    s32 stepPerDigit;
    s32 digitCount;
    s32 digitsWidth;

    digitCount = x3_unsignedDecimalDigits(number);
    digitsWidth = 0;
    if (digitCount > 0) {
        stepPerDigit = x3_gFontDigitStep * scale;
        do {
            digitCount -= 1;
            digitsWidth += stepPerDigit >> 4;
        } while (digitCount != 0);
    }
    return x3_xglFontDrawDigits(((x + (digitsWidth * 0x10)) & 0xFFFF), y, number, scale);
}

/* Draws the digits of number from the least significant one leftwards; returns the total advance. */
s32 x3_xglFontDrawDigits(u16 x, u16 y, u32 number, s32 scale) {
    s32 digitAdvance;
    s32 totalAdvance;
    u32 remaining;

    remaining = number;
    totalAdvance = 0;
    do {
        digitAdvance = x3_xglFontDrawDigitScaled((((x & 0xFFFF) - totalAdvance) - (x3_gFontDigitStep * scale)) & 0xFFFF,
                                              y & 0xFFFF, remaining % 10U, scale) *
                       0x10;
        remaining = remaining / 10U;
        totalAdvance += digitAdvance;
    } while (remaining != 0 || totalAdvance == 0);
    return totalAdvance >> 4;
}

s32 x3_xglFontDrawSecondDigitScaled(s32 x, s32 y, u32 digit, s32 scale);

/* Same as xglFontDrawDigitScaled for the second digit row of the texture (CLUT 804, rows 0xA90-0xBB0). */
s32 x3_xglFontDrawSecondDigitScaled(s32 x, s32 y, u32 digit, s32 scale) {
    s32 glyphX;
    s32 glyphY;
    s32 glyphW;
    s32 glyphH;
    s32 texU;

    texU = ((((s8)digit + 9) % 10) * 13) << 4;
    glyphX = x & 0xFFFF;
    glyphY = y & 0xFFFF;
    glyphW = 13 * scale;
    glyphH = 17 * scale;
    atlasSprite(804, texU >> 4, (texU >> 4) + 12, 169, 186, texU, 0xA90, glyphX, glyphY, texU + 208, 0xBB0, glyphX + glyphW,
                glyphY + glyphH, x3_xglFontGetDepthIndex());
    return (x3_gFontDigitStep * scale) >> 4;
}

/* Alternate of xglFontDrawUnsignedNumber: draws the digits through xglFontDrawSecondDigitScaled. */
void x3_xglFontDrawUnsignedNumberLower(u16 x, u16 y, s32 number, s32 scale) {
    s32 stepPerDigit;
    s32 digitCount;
    s32 digitsWidth;

    digitCount = x3_unsignedDecimalDigits(number);
    digitsWidth = 0;
    if (digitCount > 0) {
        stepPerDigit = x3_gFontDigitStep * scale;
        do {
            digitCount -= 1;
            digitsWidth += stepPerDigit >> 4;
        } while (digitCount != 0);
    }
    x3_xglFontDrawDigitsLower(((x + (digitsWidth * 0x10)) & 0xFFFF), y, number, scale);
}

/* Alternate of xglFontDrawDigits: draws the digits through xglFontDrawSecondDigitScaled. */
s32 x3_xglFontDrawDigitsLower(u16 x, u16 y, u32 number, s32 scale) {
    s32 digitAdvance;
    s32 totalAdvance;
    u32 remaining;

    remaining = number;
    totalAdvance = 0;
    do {
        digitAdvance = x3_xglFontDrawSecondDigitScaled(((x - totalAdvance) - (x3_gFontDigitStep * scale)) & 0xFFFF, y,
                                                    remaining % 10U, scale) *
                       0x10;
        remaining = remaining / 10U;
        totalAdvance += digitAdvance;
    } while (remaining != 0 || totalAdvance == 0);
    return totalAdvance >> 4;
}

/* Like xglFontDrawDigits, but always draws at least two digit positions (a leading zero is drawn). */
s32 x3_xglFontDrawDigitsMinTwo(u16 x, u16 y, u32 number, s32 scale) {
    s32 digitAdvance;
    s32 totalAdvance;
    s32 passes;
    u32 remaining;

    remaining = number;
    totalAdvance = 0;
    passes = 0;
    do {
        passes += 1;

        digitAdvance = x3_xglFontDrawDigitScaled((((x & 0xFFFF) - totalAdvance) - (x3_gFontDigitStep * scale)) & 0xFFFF,
                                              y & 0xFFFF, remaining % 10U, scale) *
                       0x10;
        totalAdvance += digitAdvance;
        remaining = remaining / 10U;
    } while (remaining != 0 || passes < 2);
    return totalAdvance >> 4;
}

u16 x3_gFontDigitStep = 10;
