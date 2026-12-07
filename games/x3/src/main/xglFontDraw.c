#include "common.h"
#include "main/xglFontDraw.h"

#include "gs.h"

extern unsigned char x3_gMenuAtlasBuffer[];

/* Binds the menu atlas gMenuAtlasBuffer as the current texture when one is loaded (see xglFontQueueTextureBind);
 * otherwise does nothing. */
void x3_xglFontBindAtlas(void) {
    if (x3_gMenuAtlasBuffer != 0) {
        x3_xglFontQueueTextureBind(x3_gMenuAtlasBuffer);
    }
}

/* One GIF packet entry: the 64-bit register value and the GS register address it is written to. */
typedef struct QueueRecord {
    x3_u64 registerValue;
    x3_u64 registerAddress;
} QueueRecord;

/* One-member view of xglDirectQueueCount (see QUEUE_COUNT). */
typedef struct QueueCountView {
    int queueEntryCount;
} QueueCountView;

extern QueueRecord *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;

/* One-member views: these functions read the buffer pointer and the count as a structure member. */
typedef struct QueueBufferView {
    QueueRecord *queueEntries;
} QueueBufferView;

#define QUEUE_BUFFER (((QueueBufferView *)&x3_xglDirectQueueBuffer)->queueEntries)

#define QUEUE_COUNT (((QueueCountView *)&x3_xglDirectQueueCount)->queueEntryCount)

/* Font CLUT base page, in units of 32 words: TEX0 CBP of every font sprite is this value shifted by 5. */
#define FONT_CLUT_BASE (gFontClutBase[0] << 5)

void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
extern u16 gFontClutBase[];
void x3_xglPacketTextureTrans(void);

/* Queues the bind of the menu atlas (TEX0 with the font CLUT, then TEX1), then submits the packet. */
void x3_xglFontQueueTextureBind(u8 *fontBuffer) {
    QueueRecord *cursor;
    QueueRecord *queueWriteStart;

    if (fontBuffer != 0) {
        x3_xglPacketTextureTrans();
        x3_nmlPacketGsInit();
        queueWriteStart = cursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        cursor->registerAddress = GS_TEXFLUSH;
        cursor->registerValue = 0;
        cursor++;
        cursor->registerValue = ((x3_u64)0x20000006 << 32) | (0x29340000 | (FONT_CLUT_BASE)) |
                                ((x3_u64)(FONT_CLUT_BASE) << 37);
        cursor->registerAddress = GS_TEX0_1;
        cursor++;
        cursor->registerValue = 96;
        cursor->registerAddress = GS_TEX1_1;
        cursor++;
        QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)cursor - (unsigned int)queueWriteStart) >> 4);
        x3_xglDirectQueueSubmitRef();
    }
}

/* Queues a texture flush (GS_TEXFLUSH) and submits the packet. */
void x3_xglFontQueueTextureFlush(void) {
    QueueRecord *cursor;
    QueueRecord *queueWriteStart;

    x3_nmlPacketGsInit();
    queueWriteStart = cursor = &x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    cursor->registerAddress = GS_TEXFLUSH;
    cursor->registerValue = 0;
    cursor++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)cursor - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

s32 x3_xglFontFlush();
s32 x3_fontQueueDepthTest(s32);
s32 x3_xglFontDepthIndexAdd(s32);

/* Resets the drawing state of the menu atlas: flushes the font queue, binds the atlas, sets the depth test off and adds
 * 2 to the depth index. */
void x3_xglFontResetState(void) {
    x3_xglFontFlush();
    x3_xglFontBindAtlas();
    x3_fontQueueDepthTest(0);
    x3_xglFontDepthIndexAdd(2);
}

#define GS_TEX2_1 0x16

s32 x3_xglFontGetDepthIndex(void);

/* Queues one textured sprite of the menu atlas from the rectangle record (texel position and size, screen position,
 * CLUT offset) and submits the packet. */
void x3_xglFontQueueGlyphRect(GlyphRect *rect) {
    QueueRecord *cursor;
    QueueRecord *queueWriteStart;
    QueueRecord *queueBase;
    s32 queueCount;
    u64 texState;

    x3_nmlPacketGsInit();
    queueCount = x3_xglDirectQueueCount;
    texState = GS_SET_TEX0(0, 0, GS_PSMT8, 0, 0, 0, 0, FONT_CLUT_BASE + rect->clutOffset, 0, 0, 0, 1);
    queueBase = QUEUE_BUFFER;
    queueWriteStart = cursor = &queueBase[queueCount];
    cursor->registerValue = texState;
    cursor->registerAddress = GS_TEX2_1;
    cursor++;
    cursor->registerValue = GS_PRIM_TEXTURED_SPRITE;
    cursor->registerAddress = GS_PRIM;
    cursor++;
    cursor->registerValue =
        GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, rect->texU >> 4, ((rect->texU + rect->width) >> 4) - 1,
                     rect->texV >> 4, ((rect->texV + rect->height) >> 4) - 1);
    cursor->registerAddress = GS_CLAMP_1;
    cursor++;
    cursor->registerValue = GS_SET_UV(rect->texU, rect->texV);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue = GS_SET_XYZ(rect->screenX, rect->screenY, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    cursor->registerValue = GS_SET_UV(rect->texU + rect->width, rect->texV + rect->height);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue =
        GS_SET_XYZ(rect->screenX + rect->width, rect->screenY + rect->height, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    QUEUE_COUNT = x3_xglDirectQueueCount + (((unsigned int)cursor - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

const unsigned short x3_gFontRowFlagTable[8] = {32, 64, 16, 128, 4, 1, 8, 2};

/* Draws a row of the menu frame: the row is the first of the 8 flag entries of gFontRowFlagTable that matches the mask.
 */
void x3_xglFontQueueFlaggedRow(u16 x, u16 y, s32 rowFlagMask) {
    s32 rowIndex;
    u16 *rowFlagEntry;
    s32 rowHeight;
    s32 rowTop;
    s32 rowBottom;
    s32 colorIndex;
    s32 queueCount;
    QueueRecord *queueBase;
    QueueRecord *queueWriteStart;
    QueueRecord *cursor;
    s32 *queueCountPtr;
    u64 texState;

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
    x3_nmlPacketGsInit();
    rowBottom = rowTop + rowHeight;
    queueCountPtr = &x3_xglDirectQueueCount;
    queueCount = *queueCountPtr;
    queueBase = QUEUE_BUFFER;
    cursor = &queueBase[queueCount];
    queueWriteStart = cursor;
    texState = GS_SET_TEX0(0, 0, GS_PSMT8, 0, 0, 0, 0, FONT_CLUT_BASE + 820, 0, 0, 0, 1);
    cursor->registerValue = texState;
    cursor->registerAddress = GS_TEX2_1;
    cursor++;
    cursor->registerValue = GS_PRIM_TEXTURED_SPRITE;
    cursor->registerAddress = GS_PRIM;
    cursor++;
    cursor->registerValue = GS_SET_CLAMP(GS_REGION_CLAMP, GS_REGION_CLAMP, rowTop >> 4, (rowBottom >> 4) - 1, 151, 167);
    cursor->registerAddress = GS_CLAMP_1;
    cursor++;
    cursor->registerValue = GS_SET_UV(rowTop, 0x970);
    cursor->registerAddress = GS_UV;
    cursor++;
    colorIndex = x3_xglFontGetDepthIndex();
    cursor->registerValue = GS_SET_XYZ(x, y, colorIndex);
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    cursor->registerValue = GS_SET_UV(rowBottom, 0xa80);
    cursor->registerAddress = GS_UV;
    cursor++;
    colorIndex = x3_xglFontGetDepthIndex();
    cursor->registerValue = GS_SET_XYZ(x + rowHeight, y + 272, colorIndex);
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    x3_xglDirectQueueCount += ((unsigned int)cursor - (unsigned int)queueWriteStart) >> 4;
    x3_xglDirectQueueSubmitRef();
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

    totalWidth = 0;
    cursor = text;
    while (*cursor != 0) {
        glyphWidth = x3_xglFontGlyphWidth(*cursor++);
        totalWidth += ((glyphWidth * scale) - scale) >> 4;
    }
    return totalWidth;
}

/* Same layout as QueueRecord, kept apart: the field types decide the emitted order. */
typedef struct SpriteRecord {
    u64 registerValue;
    u64 registerAddress;
} SpriteRecord;

s32 x3_xglFontDrawDigitScaled(s32 x, s32 y, u32 digit, s32 scale);

#define GIF_PUT(cursor, gsValue, gsRegister)                                                                           \
    (cursor)->registerValue = (gsValue);                                                                               \
    (cursor)->registerAddress = (gsRegister);                                                                          \
    (cursor)++
#define GS_XYZ(x, y, z) GS_SET_XYZ(x, y, (u32)(z))
#define FONT_TEX0(clutOffset)                                                                                          \
    GS_SET_TEX0(0, 0, GS_PSMT8, 0, 0, 0, 0, FONT_CLUT_BASE + (clutOffset), GS_PSMCT32, 0, 0, 1)

/* Draws one character: a digit goes to xglFontDrawDigitScaled, any other glyph is a textured sprite. Returns the
 * advance. */
s32 x3_xglFontDrawCharScaled(u16 x, u16 y, s8 character, s32 scale) {
    s32 glyphWidth;
    s32 advance;
    s32 glyphIndex;
    s32 texU;
    s32 texV;
    s32 glyphHeight;
    SpriteRecord *packetStart;
    SpriteRecord *cursor;

    if ((u8)(character - '0') < 10) {
        return ((s32 (*)(u16 x, u16 y, s8 digit, s32 scale))x3_xglFontDrawDigitScaled)(x, y - 0x10, character - '0',
                                                                                    scale);
    }
    glyphHeight = scale << 4;
    glyphWidth = x3_xglFontGlyphWidth(character) << 4;
    advance = (glyphWidth * scale) >> 4;
    glyphIndex = x3_xglFontGlyphIndex(character);
    if (glyphIndex < 0x40) {
        x3_nmlPacketGsInit();
        packetStart = cursor = &((SpriteRecord *)x3_xglDirectQueueBuffer)[x3_xglDirectQueueCount];
        if (glyphIndex >= 0x20) {
            glyphIndex &= 0x1F;
            texU = ((glyphIndex & 0xF) << 8) | 0x3000;
            texV = (glyphIndex >> 4) << 8;
            GIF_PUT(cursor, FONT_TEX0(968), GS_TEX2_1);
        } else {
            texU = (glyphIndex & 0xF) << 8;
            if (glyphIndex == 0x1F) {
                texU += 0x40;
            }
            texV = (glyphIndex >> 4) << 8;
            GIF_PUT(cursor, FONT_TEX0(776), GS_TEX2_1);
        }
        GIF_PUT(cursor, GS_PRIM_TEXTURED_SPRITE, GS_PRIM);
        GIF_PUT(cursor,
                GS_SET_CLAMP(2, 2, texU >> 4, ((texU + glyphWidth) >> 4) - 1, texV >> 4, ((texV + 0x100) >> 4) - 1),
                GS_CLAMP_1);
        GIF_PUT(cursor, GS_SET_UV(texU, texV), GS_UV);
        GIF_PUT(cursor, GS_XYZ(x, y, x3_xglFontGetDepthIndex()), GS_XYZ2);
        GIF_PUT(cursor, GS_SET_UV(texU + glyphWidth, texV + 0x100), GS_UV);
        GIF_PUT(cursor, GS_XYZ(x + advance, y + glyphHeight, x3_xglFontGetDepthIndex()), GS_XYZ2);
        x3_xglDirectQueueCount += ((u32)cursor - (u32)packetStart) >> 4;
        x3_xglDirectQueueSubmitRef();
    }
    return (advance - scale) >> 4;
}

/* Draws a string from (x, y) at the given scale and returns its width in pixels. */
s32 x3_xglFontDrawStringScaled(u16 x, u16 y, const s8 *text, s32 scale) {
    s32 advanceTotal;
    const s8 *cursor;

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
    SpriteRecord *cursor;
    SpriteRecord *packetStart;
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
    x3_nmlPacketGsInit();
    cursor = ((SpriteRecord *)x3_xglDirectQueueBuffer) + x3_xglDirectQueueCount;
    packetStart = cursor;
    cursor->registerValue = ((u64)((gFontClutBase[0] << 5) + 780) << 37) | 0x2000000001300000ULL;
    cursor->registerAddress = GS_TEX2_1;
    cursor++;
    cursor->registerValue = GS_PRIM_TEXTURED_SPRITE;
    cursor->registerAddress = GS_PRIM;
    cursor++;
    cursor->registerValue = GS_SET_CLAMP(2, 2, texU >> 4, (texU >> 4) + 12, 32, 48);
    cursor->registerAddress = GS_CLAMP_1;
    cursor++;
    cursor->registerValue = GS_SET_UV(texU, 512);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue = GS_SET_XYZ(glyphX, glyphY, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    cursor->registerValue = GS_SET_UV(texU + 208, 784);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue = GS_SET_XYZ(glyphX + glyphW, glyphY + glyphH, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    x3_xglDirectQueueCount += ((u32)cursor - (u32)packetStart) >> 4;
    x3_xglDirectQueueSubmitRef();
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
    SpriteRecord *cursor;
    SpriteRecord *packetStart;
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
    x3_nmlPacketGsInit();
    cursor = ((SpriteRecord *)x3_xglDirectQueueBuffer) + x3_xglDirectQueueCount;
    packetStart = cursor;
    cursor->registerValue = ((u64)((gFontClutBase[0] << 5) + 804) << 37) | 0x2000000001300000ULL;
    cursor->registerAddress = GS_TEX2_1;
    cursor++;
    cursor->registerValue = GS_PRIM_TEXTURED_SPRITE;
    cursor->registerAddress = GS_PRIM;
    cursor++;
    cursor->registerValue = GS_SET_CLAMP(2, 2, texU >> 4, (texU >> 4) + 12, 169, 186);
    cursor->registerAddress = GS_CLAMP_1;
    cursor++;
    cursor->registerValue = GS_SET_UV(texU, 0xA90);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue = GS_SET_XYZ(glyphX, glyphY, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    cursor->registerValue = GS_SET_UV(texU + 208, 0xBB0);
    cursor->registerAddress = GS_UV;
    cursor++;
    cursor->registerValue = GS_SET_XYZ(glyphX + glyphW, glyphY + glyphH, x3_xglFontGetDepthIndex());
    cursor->registerAddress = GS_XYZ2;
    cursor++;
    x3_xglDirectQueueCount += ((u32)cursor - (u32)packetStart) >> 4;
    x3_xglDirectQueueSubmitRef();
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
