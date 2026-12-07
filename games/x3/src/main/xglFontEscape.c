#include "common.h"
#include "main/xglFontEscape.h"

typedef unsigned char u8;

typedef unsigned int u32;

extern u8 x3_gFontColorScale;
extern u8 x3_gFontAlphaScale;
extern int x3_gFontDepthIndex;

/* Scales the red, green and blue bytes of a packed RGBA32 color by gFontColorScale (1/128 units, saturated to 0xFF)
 * and keeps its alpha byte. */
int x3_fontColorModulateRgb(unsigned int color) {
    int red;
    int green;
    int blue;
    unsigned long long packedColor;

    red = ((int)(color & 0xFF) * x3_gFontColorScale) >> 7;
    green = ((int)((color >> 8) & 0xFF) * x3_gFontColorScale) >> 7;
    blue = ((int)((color >> 0x10) & 0xFF) * x3_gFontColorScale) >> 7;
    if (red >= 0x100) {
        red = 0xFF;
    }
    if (green >= 0x100) {
        green = 0xFF;
    }
    if (blue >= 0x100) {
        blue = 0xFF;
    }
    packedColor = (unsigned long long)(color & 0xFF000000) | (red & 0xFF);
    packedColor |= ((unsigned long long)(blue & 0xFF) << 0x10) | ((unsigned long long)(green & 0xFF) << 8);
    return (int)packedColor;
}

/* Scales the red, green and blue bytes by gFontColorScale and the alpha byte by gFontAlphaScale (1/128 units,
 * saturated to 0xFF). */
int x3_fontColorModulateRgba(unsigned int color) {
    int red;
    int green;
    int blue;
    int alpha;
    unsigned long long packedColor;

    red = ((int)(color & 0xFF) * x3_gFontColorScale) >> 7;
    green = ((int)((color >> 8) & 0xFF) * x3_gFontColorScale) >> 7;
    blue = ((int)((color >> 0x10) & 0xFF) * x3_gFontColorScale) >> 7;
    alpha = ((int)(color >> 0x18) * x3_gFontAlphaScale) >> 7;
    if (red >= 0x100) {
        red = 0xFF;
    }
    if (green >= 0x100) {
        green = 0xFF;
    }
    if (blue >= 0x100) {
        blue = 0xFF;
    }
    if (alpha >= 0x100) {
        alpha = 0xFF;
    }
    packedColor = (unsigned long long)(alpha << 0x18);
    packedColor |= (red & 0xFF);
    packedColor |= ((unsigned long long)(blue & 0xFF) << 0x10) | ((unsigned long long)(green & 0xFF) << 8);
    return (int)packedColor;
}

/* Halves two packed RGBA32 colors and adds them per channel (alpha included). */
u32 x3_colorBlendAverage(u32 colorA, u32 colorB) {
    return (((colorA & 0xFEFEFE) >> 1) + ((colorB & 0xFEFEFE) >> 1)) |
           ((((colorA >> 0x18) + (colorB >> 0x18)) >> 1) << 0x18);
}

/* Averages the RGB of two packed colors and sets their alpha byte to alpha. */
u32 x3_colorBlendAverageAlpha(u32 colorA, u32 colorB, int alpha) {
    return (((colorA & 0xFEFEFE) >> 1) + ((colorB & 0xFEFEFE) >> 1)) | (alpha << 0x18);
}

/* Adds two packed colors channel by channel with saturation to 0xFF, then sets the alpha byte to alpha. */
u32 x3_colorAddSaturated(u32 colorA, u32 colorB, int alpha) {
    u32 channelSum;
    u32 blended;
    u32 overflowMask;

    channelSum = (colorA & 0xFF) + (colorB & 0xFF);
    overflowMask = ((channelSum & 0x100) - (channelSum >> 8));
    blended = channelSum | overflowMask;
    channelSum = ((colorA >> 8) & 0xFF) + ((colorB >> 8) & 0xFF);
    overflowMask = ((channelSum & 0x100) - (channelSum >> 8));
    blended |= (channelSum | overflowMask) << 8;
    channelSum = ((colorA >> 0x10) & 0xFF) + ((colorB >> 0x10) & 0xFF);
    overflowMask = ((channelSum & 0x100) - (channelSum >> 8));
    blended |= (channelSum | overflowMask) << 0x10;
    return blended | (alpha << 0x18);
}

/* Multiplies the low bytes of sourceChannel and scaleByte, divides by 128 and saturates the result to a byte. */
int x3_colorModulateByte(int sourceChannel, int scaleByte) {
    int product;

    product = ((sourceChannel & 0xFF) * (scaleByte & 0xFF)) >> 7;
    if (product >= 0x100) {
        product = 0xFF;
    }
    return product & 0xFF;
}

extern char *x3_gFontEscapeBuffer;
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);

/* Writes a color escape (0xC) with the scaled red, green and blue into the text buffer at
 * gFontEscapeBuffer and prints it through xglFontPrint at the origin. */
void x3_xglFontSetColor(int red, int green, int blue) {
    int redProduct;
    int redScaled;
    int blueProduct;
    int blueScaled;
    int greenProduct;
    int greenScaled;

    x3_gFontEscapeBuffer[0] = 0xC;
    redProduct = (red & 0xFF) * x3_gFontColorScale;
    redScaled = redProduct >> 7;
    if (redScaled >= 0x100) {
        redScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[1] = redScaled;
    greenProduct = (green & 0xFF) * x3_gFontColorScale;
    greenScaled = greenProduct >> 7;
    if (greenScaled >= 0x100) {
        greenScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[2] = greenScaled;
    blueProduct = (blue & 0xFF) * x3_gFontColorScale;
    blueScaled = blueProduct >> 7;
    if (blueScaled >= 0x100) {
        blueScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[3] = blueScaled;
    x3_gFontEscapeBuffer[4] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

/* Writes the SCALE escape (code 0x12) with the byte in both operands into the text buffer and prints it through
 * xglFontPrint at the origin. */
void x3_xglFontPrintScaleEscape(int escapeArgument) {
    int escapeByte;

    x3_gFontEscapeBuffer[0] = 0x12;
    escapeByte = escapeArgument & 0xFF;
    x3_gFontEscapeBuffer[1] = x3_gFontEscapeBuffer[2] = escapeByte;
    x3_gFontEscapeBuffer[3] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

/* Writes the shadow effect (EFFECT_MODE 0xD 2, then EFFECT_PARAMS 0xE with the offsets 2, 2 and the scaled red,
 * green, blue) into the text buffer and prints it through xglFontPrint at the origin. */
void x3_xglFontPrintShadowEffect(int red, int green, int blue) {
    int blueProduct;
    int blueScaled;
    int redProduct;
    int redScaled;
    int greenProduct;
    int greenScaled;

    x3_gFontEscapeBuffer[0] = 0xD;
    x3_gFontEscapeBuffer[1] = 2;
    x3_gFontEscapeBuffer[2] = 0xE;
    x3_gFontEscapeBuffer[3] = 2;
    x3_gFontEscapeBuffer[4] = 2;
    redProduct = (red & 0xFF) * x3_gFontColorScale;
    redScaled = redProduct >> 7;
    if (redScaled >= 0x100) {
        redScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[5] = redScaled;
    greenProduct = (green & 0xFF) * x3_gFontColorScale;
    greenScaled = greenProduct >> 7;
    if (greenScaled >= 0x100) {
        greenScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[6] = greenScaled;
    blueProduct = (blue & 0xFF) * x3_gFontColorScale;
    blueScaled = blueProduct >> 7;
    if (blueScaled >= 0x100) {
        blueScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[7] = blueScaled;
    x3_gFontEscapeBuffer[8] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

/* Writes the outline effect (EFFECT_MODE 0xD 3, then EFFECT_PARAMS 0xE with the offsets escapeByte, escapeByte and
 * the scaled red, green, blue) into the text buffer and prints it through xglFontPrint at the origin. */
void x3_xglFontPrintOutlineEffect(int red, int green, int blue, int escapeByte) {
    int escapeValue;
    int redScaled;
    int greenScaled;
    int blueScaled;

    x3_gFontEscapeBuffer[0] = 0xD;
    x3_gFontEscapeBuffer[1] = 3;
    x3_gFontEscapeBuffer[2] = 0xE;
    escapeValue = escapeByte & 0xFF;
    x3_gFontEscapeBuffer[3] = escapeValue;
    x3_gFontEscapeBuffer[4] = escapeValue;
    redScaled = ((red & 0xFF) * x3_gFontColorScale) >> 7;
    if (redScaled >= 0x100) {
        redScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[5] = redScaled;
    greenScaled = ((green & 0xFF) * x3_gFontColorScale) >> 7;
    if (greenScaled >= 0x100) {
        greenScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[6] = greenScaled;
    blueScaled = ((blue & 0xFF) * x3_gFontColorScale) >> 7;
    if (blueScaled >= 0x100) {
        blueScaled = 0xFF;
    }
    x3_gFontEscapeBuffer[7] = blueScaled;
    x3_gFontEscapeBuffer[8] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

/* Writes EFFECT_MODE 0 (code 0xD 0, no effect) into the text buffer and prints it through xglFontPrint at the origin.
 */
void x3_xglFontPrintEffectOff(void) {
    x3_gFontEscapeBuffer[0] = 0xD;
    x3_gFontEscapeBuffer[1] = 0;
    x3_gFontEscapeBuffer[2] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

/* Writes the BLEND escape (code 0xF) with alphaMode, alphaIndex and the alpha scaled by gFontAlphaScale into the text
 * buffer and prints it through xglFontPrint at the origin. */
void x3_xglFontPrintAlphaCommand(int alphaMode, int alphaIndex, int alpha) {
    int product;
    int scaledAlpha;

    x3_gFontEscapeBuffer[0] = 0xF;
    x3_gFontEscapeBuffer[1] = alphaMode;
    x3_gFontEscapeBuffer[2] = alphaIndex;
    product = (alpha & 0xFF) * x3_gFontAlphaScale;
    scaledAlpha = product >> 7;
    if (scaledAlpha >= 0x100) {
        scaledAlpha = 0xFF;
    }
    x3_gFontEscapeBuffer[3] = scaledAlpha;
    x3_gFontEscapeBuffer[4] = 0;
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontEscapeBuffer);
}

extern const unsigned char x3_gFontTitleText[];

/* Prints the title escapes gFontTitleText at the origin, then the alpha command (0x44, 0, 0x80). */
void x3_xglFontPrintTitle(void) {
    x3_xglFontPrint(0, 0, x3_gFontDepthIndex, x3_gFontTitleText);
    x3_xglFontPrintAlphaCommand(0x44, 0, 0x80);
}

extern const unsigned char x3_gFontFormatString[];

/* Formats gFontFormatString (with no argument) into gFontEscapeBuffer and prints it at (x, y) at depth gFontDepthIndex
 * + 2. Nothing calls it. */
void x3_xglFontPrintLabel(int x, int y) {
    sprintf(x3_gFontEscapeBuffer, x3_gFontFormatString);
    x3_xglFontPrint(x, y, x3_gFontDepthIndex + 2, x3_gFontEscapeBuffer);
}

extern char *x3_gFontNumberBuffer;
int x3_unsignedDecimalDigits();

/* Formats unsignedValue with gFontFormatString into gFontNumberBuffer and prints it at depth gFontDepthIndex + 2, right
 * aligned at x: the start is x minus charWidth for each digit (unsignedDecimalDigits). Nothing calls it. */
void x3_xglFontPrintUnsignedRight(int x, int y, int charWidth, int unsignedValue) {
    int advance;

    sprintf(x3_gFontNumberBuffer, x3_gFontFormatString, unsignedValue);
    advance = x3_unsignedDecimalDigits(unsignedValue);
    x3_xglFontPrint(x - (charWidth * advance), y, x3_gFontDepthIndex + 2, x3_gFontNumberBuffer);
}

/* Font command bytes and the format string (a 0 ends each), read-only. */
const unsigned char x3_gFontTitleText[16] = {
    0x0B, 0x0D, 0x00, 0x19, 0x03, 0x0C, 0x62, 0x62, 0x62, 0x15, 0x02, 0x01, 0x18, 0x00, 0x00, 0x00,
};
const unsigned char x3_gFontFormatString[8] = {0x15, 0x02, 0x04, 0x01, 0x25, 0x75, 0x00, 0x00};

/* Alpha and color scales (1/128 units) and the depth index (gFontDepthIndex) the escape helpers print at. */
u8 x3_gFontAlphaScale = 0x80;
u8 x3_gFontColorScale = 0x80;
int x3_gFontDepthIndex = 1;
