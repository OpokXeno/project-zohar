#include "common.h"
#include "main/xgl_font_codes.h"
#include "main/njString.h"
#include "main/assert_fail.h"

/* styleFlags bits the drawing functions test; each name is what the bit selects (see the font code tables). */
#define NJ_STRING_STYLE_EFFECT_MODE_1 0x002 /* FONT_OP_EFFECT_MODE 1 */
#define NJ_STRING_STYLE_EFFECT_MODE_2 0x004 /* FONT_OP_EFFECT_MODE 2 */
#define NJ_STRING_STYLE_PROPORTIONAL 0x008  /* gNjStringProportionalStyle, else gNjStringFixedStyle */
#define NJ_STRING_STYLE_FIXED_COLOR 0x010   /* the built-in colour template, else the RGB colour */
#define NJ_STRING_STYLE_COMPACT_LINES 0x040 /* line height 22, else 27 */
#define NJ_STRING_STYLE_CENTER_X 0x080      /* each line centred on x */
#define NJ_STRING_STYLE_CENTER 0x100        /* lines centred on x, the block centred on y */
#define NJ_STRING_STYLE_ALIGN_RIGHT 0x200   /* each line ends at x */
/* GS coordinate offsets: a position is shifted left 4 bits (1/16 pixel) and then offset by these. */
#define NJ_STRING_GS_OFFSET_X 0x7018
#define NJ_STRING_GS_OFFSET_Y 0x71F8

/* Resets a string record for the line API: no text, depth 0x00FFFFF0, line step 24, zoom 16 x 16, style flag 1,
 * channels at 127, no icons. */
void x3_njStringReset(NjString *string) {
    f32 origin = 0.0f;

    string->layoutCount = 0;
    string->lineText = 0;
    string->y = origin;
    string->zoomY = 16;
    string->alpha = 127.0f;
    string->blue = 127.0f;
    string->green = 127.0f;
    string->iconCount = 0;
    string->zoomX = 16;
    string->lineStep = 24;
    string->styleFlags = 1;
    string->red = 127.0f;
    string->depth = 0x00FFFFF0;
    string->x = origin;
}

/* Line API "set text" call: clears layoutCount and stores the markup text pointer. */
void x3_njStringSetLineText(NjString *string, const char *text) {
    string->layoutCount = 0;
    string->lineText = (const unsigned char *)text;
}

/* Sets the pen position (x, y) of the string. */
void x3_njStringSetPosition(NjString *string, f32 x, f32 y) {
    string->x = x;
    string->y = y;
}

/* Sets the glyph zoom of the string on each axis (16 is 1.0). */
void x3_njStringSetZoom(NjString *string, s8 zoomX, s8 zoomY) {
    string->zoomX = zoomX;
    string->zoomY = zoomY;
}

/* Line API: stores the depth (GS Z value) njStringDrawLine passes to xglFontPrint. In the window API the same field is
 * the markup text pointer, set by njStringSetText. */
void x3_njStringSetDepth(NjString *string, u32 depth) {
    string->depth = depth;
}

/* Sets word20, the line step in pixels that njStringDraw adds to y after each drawn line (line API). */
void x3_njStringSetWord20(NjString *string, s32 newWord20) {
    string->lineStep = newWord20;
}

/* Sets the colour channels, each clamped to 0..255 and stored as a float. */
void x3_njStringSetColor(NjString *string, s32 red, s32 green, s32 blue) {
    s32 redByte;
    s32 greenByte;
    s32 blueByte;

    redByte = red;
    if (red < 0) {
        redByte = 0;
    }
    greenByte = green;
    if (green < 0) {
        greenByte = 0;
    }
    blueByte = blue;
    if (blue < 0) {
        blueByte = 0;
    }
    if (redByte >= 0x100) {
        redByte = 0xFF;
    }
    string->red = (f32)redByte;
    if (greenByte >= 0x100) {
        greenByte = 0xFF;
    }
    string->green = (f32)greenByte;
    if (blueByte >= 0x100) {
        blueByte = 0xFF;
    }
    string->blue = (f32)blueByte;
}

/* Sets the alpha, clamped to 0..127 and stored as a float. */
void x3_njStringSetAlpha(NjString *string, s32 alpha) {
    s32 alphaValue;

    alphaValue = alpha;
    if (alpha < 0) {
        alphaValue = 0;
    }
    if (alphaValue >= 0x80) {
        alphaValue = 0x7F;
    }
    string->alpha = (f32)alphaValue;
}

#include "shared.h"
#include "main/fontSprite.h"
#include "main/xglFontDraw.h"

void x3_njPlaneTintVectorSetRgba(f32 *tint, s32 red, s32 green, s32 blue, s32 alpha);

/* Sets the tint of a string from packed RGBA (one byte per channel); alpha is clamped to 128. */
void x3_njStringSetTint(NjString *string, u64 rgba) {
    s32 red = rgba & 0xFF;
    s32 green = (rgba >> 8) & 0xFF;
    s32 blue = (rgba >> 16) & 0xFF;
    s32 alpha = (rgba >> 24) & 0xFF;

    if ((f32)alpha > 128.0f) {
        alpha = 128;
    }
    x3_njPlaneTintVectorSetRgba(&string->red, red, green, blue, alpha);
}

/* Sets styleFlags, the NJ_STRING_STYLE_* bits the layout and draw code test. */
void x3_njStringSetFlags(NjString *string, s32 styleFlags) {
    string->styleFlags = styleFlags;
}

/* Counts the lines of a markup text: a literal backslash-n, a CR LF pair or an LF each end one. */
s32 x3_njStringCountLines(unsigned char *text) {
    s32 lines;
    unsigned char currentChar;
    unsigned char nextChar;

    if (text == 0) {
        return 0;
    }
    currentChar = *text;
    lines = 1;
    nextChar = currentChar;
    while (nextChar != 0) {
        if (nextChar == '\\' && text[1] == 'n') {
            text += 2;
            lines++;
        } else if (currentChar == '\r' && text[1] == '\n') {
            text += 2;
            lines++;
        } else if (currentChar == '\n') {
            text++;
            lines++;
        } else {
            text++;
        }
        nextChar = *text;
        currentChar = nextChar;
    }
    return lines;
}

s32 x3_njStringLayoutLine(NjString *string, char *markupLine, char *display);

/* Lays out every line of the layoutLimit text into a scratch buffer and returns layoutCount. */
s32 x3_njStringLayoutAll(NjString *string) {
    char display[0x800];
    s32 line = 0;
    const unsigned char *lineText;
    const unsigned char *nextLine;

    if (string->lineText != 0) {
        string->lineCount = x3_njStringCountLines((unsigned char *)string->lineText);
        lineText = (unsigned char *)string->lineText;
        while (line < string->lineCount) {
            line++;
            x3_njStringLayoutLine(string, (char *)lineText, display);
            nextLine = string->nextText;
            lineText = nextLine;
            if (nextLine == 0) {
                break;
            }
        }
    }
    return string->layoutCount;
}

/* FONT_OP_SCALE 16 16; njStringTextTooWide replaces the scale. */
extern NjStringScaleCode x3_gNjStringMeasureScale[];
int x3_xglFontGetStringWidth(const char *text);

/* Measures `text` drawn at `scale` (FONT_OP_SCALE, both axes; 16 is 1.0) and returns whether it is wider than
 * maxWidth. A null text measures an uninitialized buffer, as the original does. */
s32 x3_njStringTextTooWide(const char *text, s32 maxWidth, s32 scale) {
    char measured[0x400];
    NjStringScaleCode scaleCode;
    /* The original measured an uninitialised buffer for a null text: the buffer is empty here. */
    measured[0] = '\0';
    if (text != 0) {
        scaleCode = x3_gNjStringMeasureScale[0];
        scaleCode.bytes[1] = scale;
        scaleCode.bytes[2] = scale;
        memset(&measured[0], 0, 0x400);
        strcpy(&measured[0], scaleCode.bytes);
        strcat(&measured[0], text);
    }
    return maxWidth < x3_xglFontGetStringWidth(&measured[0]);
}

const char *x3_xglFontCopyTextUnit(char *textUnitBuffer, const char *text, int *length);

/*
 * The font codes the layout writes. Each is copied by value from its template, and each template has
 * its own type: struct copies of one type are serialized by the scheduler, distinct types are not, and
 * the original orders them as distinct types.
 */
/* FONT_OP_STYLE, FONT_STYLE_PROPORTIONAL | FONT_STYLE_WIDE_ASCII: one-byte text. */
typedef struct NjStringProportionalStyle {
    char bytes[3];
} NjStringProportionalStyle;

/* FONT_OP_STYLE, FONT_STYLE_WIDE_ASCII: two-byte (EUC-JP) text, fixed pitch. */
typedef struct NjStringFixedStyle {
    char bytes[3];
} NjStringFixedStyle;

/* FONT_OP_POS_X_0 <x>, or FONT_OP_POS_X_1 <x - 255>: the pen x at the start of each line. */
typedef struct NjStringLineStartX {
    char bytes[3];
} NjStringLineStartX;

/* FONT_OP_CONFIG 2 FONT_CONFIG_DEFAULT_WIDTH <width>: the character width that follows. */
typedef struct NjStringWidthCode {
    char bytes[5];
} NjStringWidthCode;

extern NjStringProportionalStyle x3_gNjStringProportionalStyle[];
extern NjStringFixedStyle x3_gNjStringFixedStyle[];
extern NjStringLineStartX x3_gNjStringLineStartX[];
extern NjStringScaleCode x3_gNjStringDefaultScale[];

/* FONT_OP_SCALE 15 15 */
/* The character width of text; icons and the long dash change it and put it back. */
#define NJ_TEXT_WIDTH 4
/* Lengths of the codes and "$...;" commands written to the display text. */
#define NJ_STYLE_CODE_LENGTH 2 /* FONT_OP_STYLE <bits> */

#define NJ_ZOOM_COMMAND_LENGTH 11 /* "$zoomXX,YY;" */

#define NJ_RUBY_COMMAND_LENGTH 7 /* "$rubys;", "$rubye;", "$rubyb;" */
#define NJ_ICON_BLANK_LENGTH 9   /* width code, ' ', width code */
/* Length of a markup tag, without the terminator. */
#define TAG_LENGTH(tag) ((int)sizeof(tag) - 1)
/* The line being laid out lies inside the window of shown lines. */
#define NJ_STRING_LINE_VISIBLE(string)                                                                                 \
    ((string)->firstVisibleLine <= (string)->currentLine &&                                                            \
     (string)->firstVisibleLine + (string)->visibleLineSpan >= (string)->currentLine)
/* Byte writers for the command macros below: to the display text, to the measured line, or to both. */
#define PUT_DISPLAY(k, value) displayOut[k] = (value)
#define PUT_LINE(k, value) lineText[lineLength + (k)] = (value)
#define PUT_BOTH(k, value) displayOut[k] = lineText[lineLength + (k)] = (value)
#define PUT_COLOR_SPAN(k, value) colorSpanTag[k] = (value)
/* "$zoomXX,YY;": the glyph zoom, two decimal digits per axis. */
#define NJ_ZOOM_COMMAND(PUT, x1, x0, y1, y0)                                                                           \
    PUT(0, '$');                                                                                                       \
    PUT(1, 'z');                                                                                                       \
    PUT(2, 'o');                                                                                                       \
    PUT(3, 'o');                                                                                                       \
    PUT(4, 'm');                                                                                                       \
    PUT(5, x1);                                                                                                        \
    PUT(6, x0);                                                                                                        \
    PUT(7, ',');                                                                                                       \
    PUT(8, y1);                                                                                                        \
    PUT(9, y0);                                                                                                        \
    PUT(10, ';')
/* "$colBBGGRR;": the text color, hexadecimal. */
#define NJ_COLOR_COMMAND(PUT, b1, b0, g1, g0, r1, r0)                                                                  \
    PUT(0, '$');                                                                                                       \
    PUT(1, 'c');                                                                                                       \
    PUT(2, 'o');                                                                                                       \
    PUT(3, 'l');                                                                                                       \
    PUT(4, b1);                                                                                                        \
    PUT(5, b0);                                                                                                        \
    PUT(6, g1);                                                                                                        \
    PUT(7, g0);                                                                                                        \
    PUT(8, r1);                                                                                                        \
    PUT(9, r0);                                                                                                        \
    PUT(10, ';')
/* "$ruby<kind>;": ruby (furigana) base start 'b', annotation start 's', end 'e'. */
#define NJ_RUBY_COMMAND(PUT, kind)                                                                                     \
    PUT(0, '$');                                                                                                       \
    PUT(1, 'r');                                                                                                       \
    PUT(2, 'u');                                                                                                       \
    PUT(3, 'b');                                                                                                       \
    PUT(4, 'y');                                                                                                       \
    PUT(5, kind);                                                                                                      \
    PUT(6, ';')
/* FONT_OP_CONFIG 2 FONT_CONFIG_DEFAULT_WIDTH <width> at offset `at`. */
#define NJ_WIDTH_CODE(PUT, at, width)                                                                                  \
    PUT(at, FONT_OP_CONFIG);                                                                                           \
    PUT((at) + 1, 2);                                                                                                  \
    PUT((at) + 2, FONT_CONFIG_DEFAULT_WIDTH);                                                                          \
    PUT((at) + 3, width)
/* A blank of width `width` for an icon, then the text width again. */
#define NJ_ICON_BLANK(PUT, width)                                                                                      \
    NJ_WIDTH_CODE(PUT, 0, width);                                                                                      \
    PUT(4, ' ');                                                                                                       \
    NJ_WIDTH_CODE(PUT, 5, NJ_TEXT_WIDTH)
/* Records a button icon at the pen position, then leaves a blank of width `blankWidth` for it and skips
 * its 4-byte tag ("<L1>", or '<' + a two-byte EUC-JP button symbol + '>'). */
#define NJ_STRING_PUT_ICON(icon, blankWidth)                                                                           \
    {                                                                                                                  \
        if (string->iconCount < NJ_STRING_MAX_ICONS) {                                                                 \
            lineText[lineLength] = '\0';                                                                               \
            iconX = x3_xglFontGetStringWidth(lineText) + penOffsetX;                                                   \
            string->icons[string->iconCount].line = lineIndex;                                                         \
            string->icons[string->iconCount].button = (icon);                                                          \
            string->icons[string->iconCount].x = iconX;                                                                \
            string->iconCount++;                                                                                       \
        }                                                                                                              \
        if (NJ_STRING_LINE_VISIBLE(string)) {                                                                          \
            displayLength += NJ_ICON_BLANK_LENGTH;                                                                     \
            NJ_ICON_BLANK(PUT_DISPLAY, blankWidth);                                                                    \
            displayOut += NJ_ICON_BLANK_LENGTH;                                                                        \
        }                                                                                                              \
        NJ_ICON_BLANK(PUT_LINE, blankWidth);                                                                           \
        lineLength += NJ_ICON_BLANK_LENGTH;                                                                            \
        text += TAG_LENGTH("<L1>");                                                                                    \
    }
/* Byte writers of njStringLayoutLine: at the end of the display text, or of the measured line. */
#define DISPLAY_PUT(k, value) display[displayLength + (k)] = (value)

/* Records a button icon at the measured pen x of line 0 (njStringLayoutLine). */
#define NJ_STRING_MEASURE_ICON_RECORD(icon)                                                                            \
    if (string->iconCount < NJ_STRING_MAX_ICONS) {                                                                     \
        lineText[lineLength] = '\0';                                                                                   \
        iconX = x3_xglFontGetStringWidth(lineText) + penOffsetX;                                                       \
        string->icons[string->iconCount].line = 0;                                                                     \
        string->icons[string->iconCount].button = (icon);                                                              \
        string->icons[string->iconCount].x = iconX;                                                                    \
        string->iconCount++;                                                                                           \
    }
/* Reads the decimal digits before a tag's '>' into `number`, with `text` left on the first character that is not one.
 */
#define NJ_STRING_READ_NUMBER(number)                                                                                  \
    do {                                                                                                               \
        int tens;                                                                                                      \
                                                                                                                       \
        while ((digit = *scan++) != '>' && (unsigned char)(digit - '0') < 10) {                                        \
            tens = number * 10;                                                                                        \
            number = tens + digit - '0';                                                                               \
            text++;                                                                                                    \
        }                                                                                                              \
    } while (0)
/* Records a button icon, leaves a blank of width `blankWidth` for it and skips its 4-byte tag. */
#define NJ_STRING_MEASURE_ICON(icon, blankWidth)                                                                       \
    {                                                                                                                  \
        NJ_STRING_MEASURE_ICON_RECORD(icon);                                                                           \
        NJ_ICON_BLANK(DISPLAY_PUT, blankWidth);                                                                        \
        displayLength += NJ_ICON_BLANK_LENGTH;                                                                         \
        NJ_ICON_BLANK(PUT_LINE, blankWidth);                                                                           \
        lineLength += NJ_ICON_BLANK_LENGTH;                                                                            \
        text += TAG_LENGTH("<L1>");                                                                                    \
    }

/*
 * Lays out one line of markup text (the text up to and including its "\n", CR LF or LF) into `display`, like
 * njStringLayoutText without the visible-line window, and measures it: returns the line's width, keeps the widest
 * in string->layoutCount and leaves the text after each line break in string->nextText. A <xN> pen move restarts
 * the measured line.
 */
/* True when the two bytes before text are a line break, the escape \n or a carriage return and a line feed. The
 * original looked two bytes back after the first byte of the line too, which is one byte before the text
 * (B42: njStringLayoutLine reads the byte before its text). Here a line has no break before its second
 * byte. */
static int njLineBreakBefore(const unsigned char *text, const unsigned char *lineStart) {
    if (text - lineStart < 2) {
        return 0;
    }
    return (text[-2] == '\\' && text[-1] == 'n') || (text[-2] == '\r' && text[-1] == '\n');
}

s32 x3_njStringLayoutLine(NjString *string, char *markupLine, char *display) {
    extern const char x3_gNjStringHighlightRgb[];
    char lineText[0x400];
    char colorSpanTag[NJ_ZOOM_COMMAND_LENGTH];
    char defaultZoomDigits[4];
    char zoomSpanDigits[4];
    NjStringProportionalStyle proportionalStyle = x3_gNjStringProportionalStyle[0];
    NjStringFixedStyle fixedStyle = x3_gNjStringFixedStyle[0];
    NjStringLineStartX lineStartX = x3_gNjStringLineStartX[0];
    NjStringScaleCode defaultScale = x3_gNjStringDefaultScale[0];
    char textUnit[16];
    char penXDigits[3];
    int unitLength;
    unsigned char *text;
    int penOffsetX;
    int proportional;
    int displayLength;
    int lineLength;
    int width;
    int iconX;
    int zoomX;
    int zoomY;
    f32 x;

    zoomX = string->zoomX;
    zoomY = string->zoomY;
    defaultScale.bytes[1] = zoomX;
    defaultScale.bytes[2] = zoomY;
    text = (unsigned char *)markupLine;
    penOffsetX = 0;
    defaultZoomDigits[0] = zoomX / 10 + '0';
    defaultZoomDigits[1] = zoomX % 10 + '0';
    defaultZoomDigits[2] = zoomY / 10 + '0';
    defaultZoomDigits[3] = zoomY % 10 + '0';
    x = string->x;
    if (x <= 255.0f) {
        lineStartX.bytes[1] = (s32)x;
    } else {
        lineStartX.bytes[0] = FONT_OP_POS_X_1;
        lineStartX.bytes[1] = (s32)(x - 255.0f);
    }
    displayLength = lineLength = NJ_STYLE_CODE_LENGTH;
    proportional = 1;
    memset(lineText, 0, sizeof(lineText));
    string->iconCount = 0;
    string->nextText = 0;
    display[0] = lineText[0] = proportionalStyle.bytes[0];
    display[1] = lineText[1] = proportionalStyle.bytes[1];
    display[displayLength] = lineText[lineLength] = defaultScale.bytes[0];
    display[3] = defaultScale.bytes[1];
    display[4] = defaultScale.bytes[2];
    lineText[3] = defaultScale.bytes[1];
    lineText[4] = defaultScale.bytes[2];
    displayLength += 3;
    lineLength += 3;
    if (*text != 0) {
        do {
            x3_xglFontCopyTextUnit(textUnit, (const char *)text, &unitLength);
            switch (unitLength) {
            case 2:
                if (!(string->styleFlags & NJ_STRING_STYLE_PROPORTIONAL_ONLY) && proportional) {
                    DISPLAY_PUT(0, fixedStyle.bytes[0]);
                    DISPLAY_PUT(1, fixedStyle.bytes[1]);
                    PUT_LINE(0, fixedStyle.bytes[0]);
                    PUT_LINE(1, fixedStyle.bytes[1]);
                    displayLength += NJ_STYLE_CODE_LENGTH;
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    proportional = 0;
                }
                DISPLAY_PUT(0, text[0]);
                DISPLAY_PUT(1, text[1]);
                PUT_LINE(0, text[0]);
                PUT_LINE(1, text[1]);
                displayLength += 2;
                lineLength += 2;
                text += 2;
                break;
            case 1:
                if (!proportional) {
                    DISPLAY_PUT(0, proportionalStyle.bytes[0]);
                    DISPLAY_PUT(1, proportionalStyle.bytes[1]);
                    PUT_LINE(0, proportionalStyle.bytes[0]);
                    PUT_LINE(1, proportionalStyle.bytes[1]);
                    displayLength += NJ_STYLE_CODE_LENGTH;
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    proportional = 1;
                }
                if (text[0] == '\\' && text[1] == 'n') {
                    display[displayLength] = '\0';
                    lineText[lineLength] = '\0';
                    width = x3_xglFontGetStringWidth(lineText) + penOffsetX;
                    if (string->layoutCount < width) {
                        string->layoutCount = width;
                    }
                    text += TAG_LENGTH("\\n");
                    string->nextText = text;
                } else if (text[0] == '\n') {
                    display[displayLength] = '\0';
                    lineText[lineLength] = '\0';
                    width = x3_xglFontGetStringWidth(lineText) + penOffsetX;
                    if (string->layoutCount < width) {
                        string->layoutCount = width;
                    }
                    text++;
                    string->nextText = text;
                } else if (text[0] == '<') {
                    if (text[1] == 'c' && text[2] == 'o' && text[3] == 'l' && text[4] == 'e' && text[5] == '>') {
                        /* <cole>: back to the text color, gray c0c0c0. */
                        NJ_COLOR_COMMAND(DISPLAY_PUT, 'c', '0', 'c', '0', 'c', '0');
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        text += TAG_LENGTH("<cole>");
                    } else if (text[1] == 'c' && text[2] == 'o' && text[3] == 'l') {
                        /* <colBBGGRR> */
                        NJ_COLOR_COMMAND(DISPLAY_PUT, text[4], text[5], text[6], text[7], text[8], text[9]);
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        NJ_COLOR_COMMAND(PUT_COLOR_SPAN, text[4], text[5], text[6], text[7], text[8], text[9]);
                        text += TAG_LENGTH("<colBBGGRR>");
                    } else if (text[1] == 'x') {
                        /* <xN>: "$axNNN;" moves the pen to the string's x + N; the measured line restarts there. */
                        int penX = 0;
                        unsigned char digit;
                        unsigned char *scan;
                        int divisor;
                        int i;

                        DISPLAY_PUT(0, '$');
                        DISPLAY_PUT(1, 'a');
                        DISPLAY_PUT(2, 'x');
                        PUT_LINE(0, '$');
                        PUT_LINE(1, 'a');
                        PUT_LINE(2, 'x');
                        lineLength += 3;
                        displayLength += 3;
                        text += TAG_LENGTH("<x");
                        scan = text;
                        NJ_STRING_READ_NUMBER(penX);
                        penOffsetX = penX;
                        penX += (int)string->x;
                        divisor = 100;
                        for (i = 0; i < 3; i++) {
                            penXDigits[i] = penX / divisor;
                            penX -= penXDigits[i] * divisor;
                            divisor /= 10;
                        }
                        DISPLAY_PUT(0, penXDigits[0] + '0');
                        PUT_LINE(0, penXDigits[0] + '0');
                        DISPLAY_PUT(1, penXDigits[1] + '0');
                        PUT_LINE(1, penXDigits[1] + '0');
                        DISPLAY_PUT(2, penXDigits[2] + '0');
                        PUT_LINE(2, penXDigits[2] + '0');
                        displayLength += 3;
                        display[displayLength++] = ';';
                        PUT_LINE(3, ';');
                        text++;
                        lineLength = 5;
                        memset(lineText, 0, sizeof(lineText));
                        lineText[0] = proportionalStyle.bytes[0];
                        lineText[1] = proportionalStyle.bytes[1];
                        lineText[2] = defaultScale.bytes[0];
                        lineText[3] = defaultScale.bytes[1];
                        lineText[4] = defaultScale.bytes[2];
                        string->layoutCount = 0;
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 's' &&
                               text[6] == '>') {
                        NJ_RUBY_COMMAND(DISPLAY_PUT, 's');
                        displayLength += NJ_RUBY_COMMAND_LENGTH;
                        DISPLAY_PUT(0, defaultScale.bytes[0]);
                        DISPLAY_PUT(1, defaultScale.bytes[1]);
                        DISPLAY_PUT(2, defaultScale.bytes[2]);
                        displayLength += 3;
                        text += TAG_LENGTH("<rubys>");
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 'e' &&
                               text[6] == '>') {
                        NJ_RUBY_COMMAND(DISPLAY_PUT, 'e');
                        displayLength += NJ_RUBY_COMMAND_LENGTH;
                        DISPLAY_PUT(0, defaultScale.bytes[0]);
                        DISPLAY_PUT(1, defaultScale.bytes[1]);
                        DISPLAY_PUT(2, defaultScale.bytes[2]);
                        displayLength += 3;
                        text += TAG_LENGTH("<rubye>");
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 'b' &&
                               text[6] == '>') {
                        NJ_RUBY_COMMAND(DISPLAY_PUT, 'b');
                        displayLength += NJ_RUBY_COMMAND_LENGTH;
                        DISPLAY_PUT(0, defaultScale.bytes[0]);
                        DISPLAY_PUT(1, defaultScale.bytes[1]);
                        DISPLAY_PUT(2, defaultScale.bytes[2]);
                        displayLength += 3;
                        text += TAG_LENGTH("<rubyb>");
                    } else if (text[1] == 's' && text[2] == 'i' && text[3] == 'z' && text[4] == 'e' && text[5] == 'e' &&
                               text[6] == '>') {
                        /* <sizee>: back to the string's zoom. */
                        if (!(string->styleFlags & NJ_STRING_STYLE_NO_ZOOM)) {
                            NJ_ZOOM_COMMAND(DISPLAY_PUT, defaultZoomDigits[0], defaultZoomDigits[1],
                                            defaultZoomDigits[2], defaultZoomDigits[3]);
                            displayLength += NJ_ZOOM_COMMAND_LENGTH;
                            if (!(string->styleFlags & NJ_STRING_STYLE_NO_ZOOM)) {
                                NJ_ZOOM_COMMAND(PUT_LINE, defaultZoomDigits[0], defaultZoomDigits[1],
                                                defaultZoomDigits[2], defaultZoomDigits[3]);
                                lineLength += NJ_ZOOM_COMMAND_LENGTH;
                            }
                        }
                        text += TAG_LENGTH("<sizee>");
                    } else if (text[1] == 's' && text[2] == 'i' && text[3] == 'z' && text[4] == 'e') {
                        /* <sizeNN>: zoom NN on both axes. */
                        if (!(string->styleFlags & NJ_STRING_STYLE_NO_ZOOM)) {
                            NJ_ZOOM_COMMAND(DISPLAY_PUT, text[5], text[6], text[5], text[6]);
                            displayLength += NJ_ZOOM_COMMAND_LENGTH;
                            if (!(string->styleFlags & NJ_STRING_STYLE_NO_ZOOM)) {
                                NJ_ZOOM_COMMAND(PUT_LINE, text[5], text[6], text[5], text[6]);
                                lineLength += NJ_ZOOM_COMMAND_LENGTH;
                                zoomSpanDigits[0] = text[5];
                                zoomSpanDigits[1] = text[6];
                                zoomSpanDigits[2] = text[5];
                                zoomSpanDigits[3] = text[6];
                            }
                        }
                        text += TAG_LENGTH("<sizeNN>");
                    } else if (text[1] == 0xA1 && text[2] == 0xFB) { /* <○> */
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_CIRCLE, 20);
                    } else if (text[1] == 0xA1 && text[2] == 0xDF) { /* <×> */
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_CROSS, 20);
                    } else if (text[1] == 0xA2 && text[2] == 0xA2) { /* <□> */
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_SQUARE, 20);
                    } else if (text[1] == 0xA2 && text[2] == 0xA4) { /* <△> */
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_TRIANGLE, 20);
                    } else if (text[1] == 'L' && text[2] == '1') {
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_L1, 24);
                    } else if (text[1] == 'L' && text[2] == '2') {
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_L2, 24);
                    } else if (text[1] == 'R' && text[2] == '1') {
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_R1, 24);
                    } else if (text[1] == 'R' && text[2] == '2') {
                        NJ_STRING_MEASURE_ICON(NJ_STRING_ICON_R2, 24);
                    } else if (text[1] == 'A' && text[2] == 'T' && text[3] == 'R') {
                        /* <ATRn>: an element attribute icon. */
                        int icon;

                        if (text[4] == '0') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(0);
                        } else if (text[4] == '1') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(1);
                        } else if (text[4] == '2') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(2);
                        } else if (text[4] == '3') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(3);
                        } else if (text[4] == '4') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(4);
                        } else {
                            icon = 0;
                        }
                        NJ_STRING_MEASURE_ICON_RECORD(icon);
                        NJ_ICON_BLANK(DISPLAY_PUT, 24);
                        displayLength += NJ_ICON_BLANK_LENGTH;
                        NJ_ICON_BLANK(PUT_LINE, 24);
                        lineLength += NJ_ICON_BLANK_LENGTH;
                        text += TAG_LENGTH("<ATR0>");
                    } else {
                        /* Any other '<' opens a highlighted span, closed by '>'. */
                        NJ_COLOR_COMMAND(DISPLAY_PUT, x3_gNjStringHighlightRgb[4], x3_gNjStringHighlightRgb[5],
                                         x3_gNjStringHighlightRgb[2], x3_gNjStringHighlightRgb[3],
                                         x3_gNjStringHighlightRgb[0], x3_gNjStringHighlightRgb[1]);
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        text++;
                        NJ_COLOR_COMMAND(PUT_COLOR_SPAN, x3_gNjStringHighlightRgb[4], x3_gNjStringHighlightRgb[5],
                                         x3_gNjStringHighlightRgb[2], x3_gNjStringHighlightRgb[3],
                                         x3_gNjStringHighlightRgb[0], x3_gNjStringHighlightRgb[1]);
                    }
                } else if (text[0] == '>') {
                    /* End of a highlighted span: back to the text color. */
                    NJ_COLOR_COMMAND(DISPLAY_PUT, 'c', '0', 'c', '0', 'c', '0');
                    displayLength += NJ_ZOOM_COMMAND_LENGTH;
                    text++;
                } else {
                    display[displayLength++] = text[0];
                    lineText[lineLength++] = *text++;
                }
                break;
            default:
                if (text[0] == '\r' && text[1] == '\n') {
                    display[displayLength] = '\0';
                    lineText[lineLength] = '\0';
                    width = x3_xglFontGetStringWidth(lineText) + penOffsetX;
                    if (string->layoutCount < width) {
                        string->layoutCount = width;
                    }
                    text += TAG_LENGTH("\r\n");
                    string->nextText = text;
                } else {
                    display[displayLength++] = text[0];
                    lineText[lineLength++] = *text++;
                }
                break;
            }
        } while (!njLineBreakBefore(text, (const unsigned char *)markupLine) && *text != 0);
    }
    display[displayLength] = '\0';
    lineText[lineLength] = '\0';
    width = x3_xglFontGetStringWidth(lineText) + penOffsetX;
    if (string->layoutCount < width) {
        string->layoutCount = width;
    }
    return width;
}

void x3_njStringDrawLine(NjString *string, const unsigned char *text, s32 x, s32 y);

/* Draws every line of the layoutLimit text at the string's x and y. With NJ_STRING_STYLE_CENTER the block is centred on
 * y. */
void x3_njStringDraw(NjString *string) {
    s32 x;
    s32 y;
    s32 lineIndex;
    const unsigned char *lineText;
    const unsigned char *nextLine;

    if (string->lineText == 0) {
        return;
    }
    x = (s32)string->x;
    y = (s32)string->y;
    string->lineCount = x3_njStringCountLines((unsigned char *)string->lineText);
    if (string->styleFlags & NJ_STRING_STYLE_CENTER) {
        y = (s32)((f32)y - 0.5f * (f32)(string->lineStep * string->lineCount));
    }
    lineText = (unsigned char *)string->lineText;
    for (lineIndex = 0; lineIndex < string->lineCount; lineIndex++) {
        x3_njStringDrawLine(string, lineText, x, y);
        nextLine = string->nextText;
        lineText = nextLine;
        if (nextLine == 0) {
            break;
        }
        y += string->lineStep;
    }
}

typedef struct NjStringFontCode {
    unsigned char bytes[5];
} NjStringFontCode;

extern const char x3_gNjStringResetCode[8];
extern const unsigned int x3_gNjStringEffectModeOneCode[4];
extern const unsigned int x3_gNjStringEffectModeTwoCode[4];
extern const unsigned int x3_gNjStringFixedColorCode[2];
extern const unsigned int x3_gNjStringRgbColorCode[2];
extern const unsigned int x3_gNjStringBlendCodeA[2];
extern const unsigned int x3_gNjStringBlendCodeB[2];
extern const unsigned int x3_gNjStringAlphaBlendCode[2];
extern const char x3_gNjStringXxSevenDisableCode[16];
extern const unsigned int x3_gNjStringLineHeightTwentyFourCode[2];
extern char x3_gNjStringFontResetOp[];
extern char x3_gNjStringEffectModeOffCode[];
void x3_xglFontPrintDirect(const void *text);
s32 x3_xglFontScaleAlpha(s32 alpha);

/* Prints the markup that sets up the string's style before its text: effect modes, font (proportional or fixed), zoom,
 * colour, alpha, and the closing reset. */
void x3_njStringDrawStyle(NjString *string) {
    NjStringScaleCode zoomCode;
    NjStringFontCode fixedColorCode;
    NjStringFontCode rgbColorCode;
    NjStringFontCode alphaCode;
    u32 alphaValue;
    s32 scaledAlpha;

    x3_xglFontPrintDirect(x3_gNjStringFontResetOp);
    x3_xglFontPrintDirect(x3_gNjStringResetCode);
    if (string->styleFlags & 0x1) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeOffCode);
    }
    if (string->styleFlags & NJ_STRING_STYLE_EFFECT_MODE_1) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeOneCode);
    }
    if (string->styleFlags & NJ_STRING_STYLE_EFFECT_MODE_2) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeTwoCode);
    }
    if (string->styleFlags & NJ_STRING_STYLE_PROPORTIONAL) {
        x3_xglFontPrintDirect(x3_gNjStringProportionalStyle);
    } else {
        x3_xglFontPrintDirect(x3_gNjStringFixedStyle);
    }
    zoomCode = x3_gNjStringMeasureScale[0];
    zoomCode.bytes[1] = string->zoomX;
    zoomCode.bytes[2] = string->zoomY;
    x3_xglFontPrintDirect(&zoomCode);
    if (string->styleFlags & NJ_STRING_STYLE_FIXED_COLOR) {
        fixedColorCode = *(NjStringFontCode *)x3_gNjStringFixedColorCode;
        x3_xglFontPrintDirect(&fixedColorCode);
    } else {
        rgbColorCode = *(NjStringFontCode *)x3_gNjStringRgbColorCode;
        rgbColorCode.bytes[1] = (u8)(s32)string->red;
        rgbColorCode.bytes[2] = (u8)(s32)string->green;
        rgbColorCode.bytes[3] = (u8)(s32)string->blue;
        x3_xglFontPrintDirect(&rgbColorCode);
    }
    if (string->styleFlags & 0x4000) {
        x3_xglFontPrintDirect(x3_gNjStringBlendCodeA);
    } else if (string->styleFlags & 0x8000) {
        x3_xglFontPrintDirect(x3_gNjStringBlendCodeB);
    } else {
        alphaCode = *(NjStringFontCode *)x3_gNjStringAlphaBlendCode;
        alphaValue = zgs_console_to_uint(string->alpha);
        scaledAlpha = x3_xglFontScaleAlpha((s32)(alphaValue & 0xFF));
        alphaCode.bytes[3] = (u8)scaledAlpha;
        x3_xglFontPrintDirect(&alphaCode);
    }
    if (string->styleFlags & 0x400) {
        x3_xglFontPrintDirect(x3_gNjStringXxSevenDisableCode);
    }
    x3_xglFontPrintDirect(x3_gNjStringLineHeightTwentyFourCode);
}

extern char x3_gNjStringEmptyText[];
extern char x3_gNjStringProportionalStyleText[];
extern char x3_gNjStringFixedStyleText[];
extern const char x3_gNjStringAssertModule[8];
extern const char x3_gNjStringAssertFile[16];
extern const char x3_gNjStringAssertMsgDraw[40];
void x3_njStringDrawStyle(NjString *string);
void x3_njStringDrawIcons(NjString *string);
void x3_xglFontPrint(s32 x, s32 y, unsigned int depth, const char *text);

/* Draws one line of text at x and y after the style markup. The line is centred on x for NJ_STRING_STYLE_CENTER_X or
 * NJ_STRING_STYLE_CENTER, and ends at x for NJ_STRING_STYLE_ALIGN_RIGHT. The pen origin of the draw is stored. */
void x3_njStringDrawLine(NjString *string, const unsigned char *text, s32 x, s32 y) {
    char laidOutLine[2048];
    NjStringScaleCode zoomCode;
    char measuredText[256];
    s32 styleFlags;
    s32 measuredWidth;

    if (string == 0) {
        /* assert(string != 0): reported through assertFailedWithFormat with the file and line. */
        x3_assertFailedWithFormat(x3_gNjStringAssertModule, x3_gNjStringAssertFile, 1409, x3_gNjStringAssertMsgDraw);
    }
    zoomCode = x3_gNjStringDefaultScale[0];
    zoomCode.bytes[1] = string->zoomX;
    zoomCode.bytes[2] = string->zoomY;
    if (string->lineText == 0) {
        string->lineText = (const unsigned char *)x3_gNjStringEmptyText;
        return;
    }
    memset(laidOutLine, 0, sizeof(laidOutLine));
    x3_njStringLayoutLine(string, (char *)text, laidOutLine);
    x3_njStringDrawStyle(string);
    memset(measuredText, 0, sizeof(measuredText));
    styleFlags = string->styleFlags;
    if (styleFlags & NJ_STRING_STYLE_CENTER_X) {
        if (styleFlags & NJ_STRING_STYLE_PROPORTIONAL) {
            strcat(measuredText, x3_gNjStringProportionalStyleText);
            strcat(measuredText, laidOutLine);
        } else {
            strcat(measuredText, x3_gNjStringFixedStyleText);
            strcat(measuredText, laidOutLine);
        }
        measuredWidth = x3_xglFontGetStringWidth(measuredText);
        x -= measuredWidth / 2;
    } else if (styleFlags & NJ_STRING_STYLE_CENTER) {
        if (styleFlags & NJ_STRING_STYLE_PROPORTIONAL) {
            strcat(measuredText, x3_gNjStringProportionalStyleText);
            strcat(measuredText, laidOutLine);
        } else {
            strcat(measuredText, x3_gNjStringFixedStyleText);
            strcat(measuredText, laidOutLine);
        }
        measuredWidth = x3_xglFontGetStringWidth(measuredText);
        x -= measuredWidth / 2;
    } else if (styleFlags & NJ_STRING_STYLE_ALIGN_RIGHT) {
        if (styleFlags & NJ_STRING_STYLE_PROPORTIONAL) {
            strcat(measuredText, x3_gNjStringProportionalStyleText);
            strcat(measuredText, laidOutLine);
        } else {
            strcat(measuredText, x3_gNjStringFixedStyleText);
            strcat(measuredText, laidOutLine);
        }
        measuredWidth = x3_xglFontGetStringWidth(measuredText);
        x -= measuredWidth;
    }
    x3_xglFontPrint(x, y, string->depth, laidOutLine);
    string->originX = (f32)x;
    string->originY = (f32)y;
    x3_njStringDrawIcons(string);
}

void x3_njStringDraw(NjString *string);
extern const char x3_gNjStringAssertMsgDrawNum[40];

/* Sets the string's text to a decimal number: the digits go into a local buffer whose pointer is stored in layoutLimit
 * (the line API text), then the text is drawn. */
void x3_njStringDrawNumber(NjString *string, s32 drawValue) {
    unsigned char digits[12];
    s32 digitCount = 0;
    s32 divisor;
    s32 remainder;
    s32 digitIndex;

    memset(digits, 0, sizeof(digits));
    if (string == 0) {
        /* assert(string != 0): reported through assertFailedWithFormat with the file and line. */
        x3_assertFailedWithFormat(x3_gNjStringAssertModule, x3_gNjStringAssertFile, 1510, x3_gNjStringAssertMsgDrawNum);
    }
    remainder = drawValue;
    divisor = 1;
    if (drawValue > 0) {
        do {
            divisor *= 10;
            digitCount++;
            remainder /= 10;
        } while (remainder > 0);
    }
    divisor /= 10;
    remainder = drawValue;
    for (digitIndex = 0; digitIndex < digitCount; digitIndex++) {
        s32 digit = remainder / divisor;

        remainder %= divisor;
        divisor /= 10;
        digits[digitIndex] = (unsigned char)(digit + '0');
    }
    if (drawValue == 0) {
        digits[0] = '0';
    }
    x3_njStringSetLineText(string, (const char *)digits);
    x3_njStringDraw(string);
}

s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetStateMask(void);
void x3_xglFontSetDepthIndex(s32 index);
void x3_xglFontBindAtlas(void);
void x3_fontQueueColorState(s32 value);

/* Draws every button icon of the string as a flagged row at its position, then restores the colour state. */
void x3_njStringDrawIcons(NjString *string) {
    s32 colorIndex = x3_xglFontGetDepthIndex();
    s32 stateMask = x3_xglFontGetStateMask();
    s32 iconIndex;

    if (string->iconCount != 0) {
        for (iconIndex = 0; iconIndex < string->iconCount; iconIndex++) {
            s32 iconX = string->originX + (f32)string->icons[iconIndex].x;
            s32 iconY = string->originY + 3.0f;

            iconY = (iconY << 4) + NJ_STRING_GS_OFFSET_Y;
            iconX = (iconX << 4) + NJ_STRING_GS_OFFSET_X;
            /* kept: the colour index is taken from the text field, which holds the depth in the line API, as the
             * original does. */
            x3_xglFontSetDepthIndex((s32)string->depth);
            x3_xglFontBindAtlas();
            x3_fontQueueColorState(0x80808080);
            x3_xglFontQueueFlaggedRow(iconX & 0xFFF8, iconY & 0xFFF8, string->icons[iconIndex].button);
        }
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* Resets a string record for a one-line window: no text, layout never built (255), one visible line, zoom 16 x 16,
 * style flag 1. */
void x3_njStringResetWindow(NjString *string) {
    f32 origin = 0.0f;

    string->layoutFirstVisibleLine = 255;
    string->text = 0;
    string->y = origin;
    string->x = origin;
    string->zoomY = 16;
    string->styleFlags = 1;
    string->alpha = 127.0f;
    string->blue = 127.0f;
    string->green = 127.0f;
    string->red = 127.0f;
    string->visibleLineSpan = 1;
    string->currentLine = 1;
    string->firstVisibleLine = 0;
    string->wordFC = 0;
    string->iconCount = 0;
    string->zoomX = 16;
}

/* Sets the text and resets currentLine to 1; lays the text out when NJ_STRING_STYLE_LAYOUT_ON_SET is set and text is
 * not null. */
void x3_njStringSetText(NjString *string, unsigned char *text) {
    char display[0x800];

    string->text = text;
    string->currentLine = 1;
    if ((text != 0) && (string->styleFlags & NJ_STRING_STYLE_LAYOUT_ON_SET)) {
        x3_njStringLayoutText(string, display);
    }
}

/* Same body as njStringSetPosition. */
void x3_njStringSetPositionB(NjString *string, f32 x, f32 y) {
    string->x = x;
    string->y = y;
}

/* Same body as njStringSetZoom. */
void x3_njStringSetZoomB(NjString *string, s8 zoomX, s8 zoomY) {
    string->zoomX = zoomX;
    string->zoomY = zoomY;
}

/* Same body as njStringSetColor. */
void x3_njStringSetColorB(NjString *string, s32 red, s32 green, s32 blue) {
    s32 redByte;
    s32 greenByte;
    s32 blueByte;

    redByte = red;
    if (red < 0) {
        redByte = 0;
    }
    greenByte = green;
    if (green < 0) {
        greenByte = 0;
    }
    blueByte = blue;
    if (blue < 0) {
        blueByte = 0;
    }
    if (redByte >= 0x100) {
        redByte = 0xFF;
    }
    string->red = (f32)redByte;
    if (greenByte >= 0x100) {
        greenByte = 0xFF;
    }
    string->green = (f32)greenByte;
    if (blueByte >= 0x100) {
        blueByte = 0xFF;
    }
    string->blue = (f32)blueByte;
}

/* Same body as njStringSetAlpha. */
void x3_njStringSetAlphaB(NjString *string, s32 alpha) {
    s32 alphaValue;

    alphaValue = alpha;
    if (alpha < 0) {
        alphaValue = 0;
    }
    if (alphaValue >= 0x80) {
        alphaValue = 0x7F;
    }
    string->alpha = (f32)alphaValue;
}

/* Same body as njStringSetTint (the tint from packed RGBA, alpha clamped to 128). */
void x3_njStringSetTintB(NjString *string, u64 color) {
    s32 alpha;
    s32 red;
    s32 green;
    s32 blue;

    red = color & 0xFF;
    green = (color >> 8) & 0xFF;
    blue = (color >> 16) & 0xFF;
    alpha = (color >> 24) & 0xFF;
    if ((f32)alpha > 128.0f) {
        alpha = 128;
    }
    x3_njPlaneTintVectorSetRgba(&string->red, red, green, blue, alpha);
}

/* Same body as njStringSetFlags. */
void x3_njStringSetFlagsB(NjString *string, s32 styleFlags) {
    string->styleFlags = styleFlags;
}

/* Sets the first line of the visible window (low byte). */
void x3_njStringSetFirstVisibleLine(NjString *string, s32 line) {
    string->firstVisibleLine = line & 0xFF;
}

/* Sets the number of lines in the visible window (low byte). */
void x3_njStringSetVisibleLineSpan(NjString *string, s32 visibleSpanValue) {
    string->visibleLineSpan = visibleSpanValue & 0xFF;
}

/* Stores wordFCValue in the wordFC field. */
void x3_njStringSetWordFC(NjString *string, s32 wordFCValue) {
    string->wordFC = wordFCValue;
}

/*
 * Lays out the string's markup text (string->text, EUC-JP and ASCII) into `display`: the font codes and
 * "$...;" commands xglFont draws, with only the lines from firstVisibleLine to firstVisibleLine +
 * visibleLineSpan. It also places the button icons in string->icons and leaves the line count in
 * string->currentLine. Each line is also copied to lineText, whose width (xglFontGetStringWidth) gives
 * the x of an icon.
 *
 * Markup:   "\n" (backslash, n)  new line; open color and zoom spans continue on it
 *           <colBBGGRR> ... <cole>  color span; <name> ... '>'  highlighted span
 *           <sizeNN> ... <sizee>  zoom span; <x+N> / <x-N> / <xN>  pen x
 *           <rubyb> <rubys> <ruby e>  ruby; <○> <×> <□> <△> <L1> <L2> <R1> <R2> <ATR0>..<ATR4>  icons
 *           "──" (EUC-JP A8A1 A8A1)  one long dash
 */
void x3_njStringLayoutText(NjString *string, char *display) {
    extern const char x3_gNjStringHighlightRgb[];
    extern const NjStringWidthCode x3_gNjStringWidthCode;
    char lineText[0x400];
    char colorSpanTag[NJ_ZOOM_COMMAND_LENGTH];
    char defaultZoomDigits[4];
    char zoomSpanDigits[4];
    NjStringProportionalStyle proportionalStyle = x3_gNjStringProportionalStyle[0];
    NjStringFixedStyle fixedStyle = x3_gNjStringFixedStyle[0];
    NjStringLineStartX lineStartX = x3_gNjStringLineStartX[0];
    NjStringScaleCode defaultScale = x3_gNjStringDefaultScale[0];
    char textUnit[16];
    int unitLength;
    unsigned char *text;
    char *displayOut;
    int displayLength;
    int lineLength;
    s8 lineIndex;
    int penOffsetX;
    int colorSpanOpen;
    int zoomSpanOpen;
    int proportional;
    f32 x;
    int zoomX;
    int zoomY;
    int iconX;

    penOffsetX = 0;
    zoomX = string->zoomX;
    zoomY = string->zoomY;
    text = string->text;
    defaultZoomDigits[0] = zoomX / 10 + '0';
    defaultZoomDigits[1] = zoomX % 10 + '0';
    defaultZoomDigits[2] = zoomY / 10 + '0';
    defaultZoomDigits[3] = zoomY % 10 + '0';
    x = string->x;
    if (!(x <= 255.0f)) {
        x -= 255.0f;
        lineStartX.bytes[0] = FONT_OP_POS_X_1;
        lineStartX.bytes[1] = (s32)x;
    } else {
        lineStartX.bytes[1] = (s32)x;
    }
    colorSpanOpen = 0;
    memset(lineText, 0, sizeof(lineText));
    string->currentLine = 0;
    displayLength = NJ_STYLE_CODE_LENGTH;
    zoomSpanOpen = 0;
    lineIndex = 0;
    proportional = 1;
    string->iconCount = 0;
    lineText[0] = display[0] = proportionalStyle.bytes[0];
    lineText[1] = display[1] = proportionalStyle.bytes[1];
    lineText[2] = defaultScale.bytes[0];
    lineText[3] = defaultScale.bytes[1];
    lineText[4] = defaultScale.bytes[2];
    lineLength = 5;
    if (*text != 0) {
        displayOut = display + NJ_STYLE_CODE_LENGTH;
        do {
            x3_xglFontCopyTextUnit(textUnit, (const char *)text, &unitLength);
            switch (unitLength) {
            case 2:
                if (proportional) {
                    if (NJ_STRING_LINE_VISIBLE(string)) {
                        displayLength += NJ_STYLE_CODE_LENGTH;
                        displayOut[0] = fixedStyle.bytes[0];
                        displayOut[1] = fixedStyle.bytes[1];
                        displayOut += NJ_STYLE_CODE_LENGTH;
                    }
                    lineText[lineLength] = fixedStyle.bytes[0];
                    lineText[lineLength + 1] = fixedStyle.bytes[1];
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    proportional = 0;
                }
                if (text[0] == 0xA8 && text[1] == 0xA1 && text[2] == 0xA8 && text[3] == 0xA1) {
                    /* "──": one dash at width 2 and zoom 26,15, stretched over both cells. Always shown. */
                    NjStringWidthCode widthCode = x3_gNjStringWidthCode;

                    PUT_BOTH(0, proportionalStyle.bytes[0]);
                    PUT_BOTH(1, proportionalStyle.bytes[1]);
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    displayOut += NJ_STYLE_CODE_LENGTH;
                    widthCode.bytes[3] = 2;
                    PUT_BOTH(0, widthCode.bytes[0]);
                    PUT_BOTH(1, widthCode.bytes[1]);
                    PUT_BOTH(2, widthCode.bytes[2]);
                    PUT_BOTH(3, widthCode.bytes[3]);
                    PUT_BOTH(4, ' ');
                    lineLength += NJ_TEXT_WIDTH + 1;
                    displayOut += NJ_TEXT_WIDTH + 1;
                    NJ_ZOOM_COMMAND(PUT_BOTH, '2', '6', '1', '5');
                    PUT_BOTH(11, text[0]);
                    PUT_BOTH(12, text[1]);
                    lineLength += NJ_ZOOM_COMMAND_LENGTH + 2;
                    displayOut += NJ_ZOOM_COMMAND_LENGTH + 2;
                    text += 4;
                    NJ_ZOOM_COMMAND(PUT_BOTH, defaultZoomDigits[0], defaultZoomDigits[1], defaultZoomDigits[2],
                                    defaultZoomDigits[3]);
                    lineLength += NJ_ZOOM_COMMAND_LENGTH;
                    displayOut += NJ_ZOOM_COMMAND_LENGTH;
                    PUT_BOTH(0, ' ');
                    widthCode.bytes[3] = NJ_TEXT_WIDTH;
                    PUT_BOTH(1, widthCode.bytes[0]);
                    PUT_BOTH(2, widthCode.bytes[1]);
                    PUT_BOTH(3, widthCode.bytes[2]);
                    PUT_BOTH(4, widthCode.bytes[3]);
                    lineLength += 1 + NJ_TEXT_WIDTH;
                    displayOut += 1 + NJ_TEXT_WIDTH;
                    PUT_BOTH(0, fixedStyle.bytes[0]);
                    PUT_BOTH(1, fixedStyle.bytes[1]);
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    displayOut += NJ_STYLE_CODE_LENGTH;
                    displayLength += NJ_STYLE_CODE_LENGTH + (NJ_TEXT_WIDTH + 1) + (NJ_ZOOM_COMMAND_LENGTH + 2) +
                                     NJ_ZOOM_COMMAND_LENGTH + (1 + NJ_TEXT_WIDTH) + NJ_STYLE_CODE_LENGTH;
                } else {
                    if (NJ_STRING_LINE_VISIBLE(string)) {
                        displayOut[0] = text[0];
                        displayLength += 2;
                        displayOut[1] = text[1];
                        displayOut += 2;
                    }
                    lineText[lineLength] = text[0];
                    lineText[lineLength + 1] = text[1];
                    lineLength += 2;
                    text += 2;
                }
                break;
            case 1:
                if (!proportional) {
                    displayOut[0] = proportionalStyle.bytes[0];
                    displayOut[1] = proportionalStyle.bytes[1];
                    lineText[lineLength] = proportionalStyle.bytes[0];
                    lineText[lineLength + 1] = proportionalStyle.bytes[1];
                    lineLength += NJ_STYLE_CODE_LENGTH;
                    displayLength += NJ_STYLE_CODE_LENGTH;
                    displayOut += NJ_STYLE_CODE_LENGTH;
                    proportional = 1;
                }
                if (text[0] == '\\' && text[1] == 'n') {
                    displayLength++;
                    text += TAG_LENGTH("\\n");
                    *displayOut++ = '\n';
                    if (colorSpanOpen) {
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        displayOut[0] = colorSpanTag[0];
                        displayOut[1] = colorSpanTag[1];
                        displayOut[2] = colorSpanTag[2];
                        displayOut[3] = colorSpanTag[3];
                        displayOut[4] = colorSpanTag[4];
                        displayOut[5] = colorSpanTag[5];
                        displayOut[6] = colorSpanTag[6];
                        displayOut[7] = colorSpanTag[7];
                        displayOut[8] = colorSpanTag[8];
                        displayOut[9] = colorSpanTag[9];
                        displayOut[10] = colorSpanTag[10];
                        displayOut += NJ_ZOOM_COMMAND_LENGTH;
                    }
                    if (zoomSpanOpen) {
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        NJ_ZOOM_COMMAND(PUT_DISPLAY, zoomSpanDigits[0], zoomSpanDigits[1], zoomSpanDigits[2],
                                        zoomSpanDigits[3]);
                        displayOut += NJ_ZOOM_COMMAND_LENGTH;
                    }
                    penOffsetX = 0;
                    string->currentLine++;
                    memset(lineText, 0, sizeof(lineText));
                    lineLength = 0;
                    lineIndex++;
                    if (NJ_STRING_LINE_VISIBLE(string)) {
                        displayLength += NJ_STYLE_CODE_LENGTH;
                        displayOut[0] = proportionalStyle.bytes[0];
                        displayOut[1] = proportionalStyle.bytes[1];
                        displayOut += NJ_STYLE_CODE_LENGTH;
                    }
                    lineText[lineLength] = proportionalStyle.bytes[0];
                    lineText[lineLength + 1] = proportionalStyle.bytes[1];
                    if (NJ_STRING_LINE_VISIBLE(string)) {
                        displayLength += 2;
                        displayOut[0] = lineStartX.bytes[0];
                        displayOut[1] = lineStartX.bytes[1];
                        displayOut += 2;
                    }
                    lineText[lineLength + 2] = lineStartX.bytes[0];
                    lineText[lineLength + 3] = lineStartX.bytes[1];
                    lineText[lineLength + 4] = defaultScale.bytes[0];
                    lineText[lineLength + 5] = defaultScale.bytes[1];
                    lineText[lineLength + 6] = defaultScale.bytes[2];
                    lineLength += 7;
                } else if (text[0] == '<') {
                    if (text[1] == 'c' && text[2] == 'o' && text[3] == 'l' && text[4] == 'e' && text[5] == '>') {
                        /* <cole>: back to the text color, gray c0c0c0. */
                        NJ_COLOR_COMMAND(PUT_DISPLAY, 'c', '0', 'c', '0', 'c', '0');
                        displayOut += NJ_ZOOM_COMMAND_LENGTH;
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        text += TAG_LENGTH("<cole>");
                        colorSpanOpen = 0;
                    } else if (text[1] == 'c' && text[2] == 'o' && text[3] == 'l') {
                        /* <colBBGGRR> */
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        colorSpanOpen = 1;
                        NJ_COLOR_COMMAND(PUT_DISPLAY, text[4], text[5], text[6], text[7], text[8], text[9]);
                        displayOut += NJ_ZOOM_COMMAND_LENGTH;
                        NJ_COLOR_COMMAND(PUT_COLOR_SPAN, text[4], text[5], text[6], text[7], text[8], text[9]);
                        text += TAG_LENGTH("<colBBGGRR>");
                    } else if (text[1] == 'x') {
                        /* <x+N>, <x-N>, <xN>: "$axN;" moves the pen to x N, and the line is measured from there. */
                        int negative = 0;
                        int penX = 0;
                        unsigned char digit;
                        unsigned char *scan;

                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayOut[0] = '$';
                            displayOut[1] = 'a';
                            displayOut[2] = 'x';
                            displayLength += 3;
                            displayOut += 3;
                        }
                        lineText[lineLength] = '$';
                        lineText[lineLength + 1] = 'a';
                        lineText[lineLength + 2] = 'x';
                        text += TAG_LENGTH("<x");
                        lineLength += 3;
                        if (*text == '-' || *text == '+') {
                            negative = *text == '-';
                            if (NJ_STRING_LINE_VISIBLE(string)) {
                                *displayOut++ = *text;
                                displayLength++;
                            }
                            lineText[lineLength++] = *text++;
                        }
                        scan = text;
                        if ((digit = *scan++) != '>' && (unsigned char)(digit - '0') < 10) {
                            for (;;) {
                                penX = penX * 10 + digit - '0';
                                if (NJ_STRING_LINE_VISIBLE(string)) {
                                    displayLength++;
                                    *displayOut++ = *text;
                                }
                                lineText[lineLength++] = *text++;
                                if ((digit = *scan++) == '>' || (unsigned char)(digit - '0') >= 10) {
                                    break;
                                }
                            }
                        }
                        if (negative) {
                            penX = -penX;
                        }
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            *displayOut++ = ';';
                            displayLength++;
                        }
                        lineText[lineLength] = ';';
                        lineLength = 0;
                        penOffsetX = penX - string->x;
                        text++;
                        memset(lineText, 0, sizeof(lineText));
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 's' &&
                               text[6] == '>') {
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayLength += NJ_RUBY_COMMAND_LENGTH + 3;
                            NJ_RUBY_COMMAND(PUT_DISPLAY, 's');
                            displayOut += NJ_RUBY_COMMAND_LENGTH;
                            displayOut[0] = defaultScale.bytes[0];
                            displayOut[1] = defaultScale.bytes[1];
                            displayOut[2] = defaultScale.bytes[2];
                            displayOut += 3;
                        }
                        text += TAG_LENGTH("<rubys>");
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 'e' &&
                               text[6] == '>') {
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayLength += NJ_RUBY_COMMAND_LENGTH + 3;
                            NJ_RUBY_COMMAND(PUT_DISPLAY, 'e');
                            displayOut += NJ_RUBY_COMMAND_LENGTH;
                            displayOut[0] = defaultScale.bytes[0];
                            displayOut[1] = defaultScale.bytes[1];
                            displayOut[2] = defaultScale.bytes[2];
                            displayOut += 3;
                        }
                        text += TAG_LENGTH("<rubye>");
                    } else if (text[1] == 'r' && text[2] == 'u' && text[3] == 'b' && text[4] == 'y' && text[5] == 'b' &&
                               text[6] == '>') {
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayLength += NJ_RUBY_COMMAND_LENGTH + 3;
                            NJ_RUBY_COMMAND(PUT_DISPLAY, 'b');
                            displayOut += NJ_RUBY_COMMAND_LENGTH;
                            displayOut[0] = defaultScale.bytes[0];
                            displayOut[1] = defaultScale.bytes[1];
                            displayOut[2] = defaultScale.bytes[2];
                            displayOut += 3;
                        }
                        text += TAG_LENGTH("<rubyb>");
                    } else if (text[1] == 's' && text[2] == 'i' && text[3] == 'z' && text[4] == 'e' && text[5] == 'e' &&
                               text[6] == '>') {
                        /* <sizee>: back to the string's zoom. */
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayLength += NJ_ZOOM_COMMAND_LENGTH;
                            NJ_ZOOM_COMMAND(PUT_DISPLAY, defaultZoomDigits[0], defaultZoomDigits[1],
                                            defaultZoomDigits[2], defaultZoomDigits[3]);
                            displayOut += NJ_ZOOM_COMMAND_LENGTH;
                        }
                        text += TAG_LENGTH("<sizee>");
                        zoomSpanOpen = 0;
                    } else if (text[1] == 's' && text[2] == 'i' && text[3] == 'z' && text[4] == 'e') {
                        /* <sizeNN>: zoom NN on both axes. */
                        if (NJ_STRING_LINE_VISIBLE(string)) {
                            displayLength += NJ_ZOOM_COMMAND_LENGTH;
                            NJ_ZOOM_COMMAND(PUT_DISPLAY, text[5], text[6], text[5], text[6]);
                            displayOut += NJ_ZOOM_COMMAND_LENGTH;
                        }
                        NJ_ZOOM_COMMAND(PUT_LINE, text[5], text[6], text[5], text[6]);
                        lineLength += NJ_ZOOM_COMMAND_LENGTH;
                        zoomSpanOpen = 1;
                        zoomSpanDigits[0] = text[5];
                        zoomSpanDigits[1] = text[6];
                        zoomSpanDigits[2] = text[5];
                        zoomSpanDigits[3] = text[6];
                        text += TAG_LENGTH("<sizeNN>");
                    } else if (text[1] == 0xA1 && text[2] == 0xFB) { /* <○> */
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_CIRCLE, 20);
                    } else if (text[1] == 0xA1 && text[2] == 0xDF) { /* <×> */
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_CROSS, 20);
                    } else if (text[1] == 0xA2 && text[2] == 0xA2) { /* <□> */
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_SQUARE, 20);
                    } else if (text[1] == 0xA2 && text[2] == 0xA4) { /* <△> */
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_TRIANGLE, 20);
                    } else if (text[1] == 'L' && text[2] == '1') {
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_L1, 24);
                    } else if (text[1] == 'L' && text[2] == '2') {
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_L2, 24);
                    } else if (text[1] == 'R' && text[2] == '1') {
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_R1, 24);
                    } else if (text[1] == 'R' && text[2] == '2') {
                        NJ_STRING_PUT_ICON(NJ_STRING_ICON_R2, 24);
                    } else if (text[1] == 'A' && text[2] == 'T' && text[3] == 'R') {
                        /* <ATRn>: an element attribute icon, 2 pixels right of the pen; always shown. */
                        int icon;

                        if (text[4] == '0') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(0);
                        } else if (text[4] == '1') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(1);
                        } else if (text[4] == '2') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(2);
                        } else if (text[4] == '3') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(3);
                        } else if (text[4] == '4') {
                            icon = NJ_STRING_ICON_ATTRIBUTE(4);
                        } else {
                            icon = 0;
                        }
                        if (string->iconCount < NJ_STRING_MAX_ICONS) {
                            lineText[lineLength] = '\0';
                            iconX = x3_xglFontGetStringWidth(lineText) + penOffsetX;
                            string->icons[string->iconCount].line = lineIndex;
                            string->icons[string->iconCount].button = icon;
                            string->icons[string->iconCount].x = iconX + 2;
                            string->iconCount++;
                        }
                        displayLength += NJ_ICON_BLANK_LENGTH;
                        NJ_ICON_BLANK(PUT_DISPLAY, 16);
                        displayOut += NJ_ICON_BLANK_LENGTH;
                        NJ_ICON_BLANK(PUT_LINE, 16);
                        lineLength += NJ_ICON_BLANK_LENGTH;
                        text += TAG_LENGTH("<ATR0>");
                    } else {
                        /* Any other '<' opens a highlighted span, closed by '>'. */
                        displayLength += NJ_ZOOM_COMMAND_LENGTH;
                        text++;
                        NJ_COLOR_COMMAND(PUT_DISPLAY, x3_gNjStringHighlightRgb[4], x3_gNjStringHighlightRgb[5],
                                         x3_gNjStringHighlightRgb[2], x3_gNjStringHighlightRgb[3],
                                         x3_gNjStringHighlightRgb[0], x3_gNjStringHighlightRgb[1]);
                        displayOut += NJ_ZOOM_COMMAND_LENGTH;
                        colorSpanOpen = 1;
                        NJ_COLOR_COMMAND(PUT_COLOR_SPAN, x3_gNjStringHighlightRgb[4], x3_gNjStringHighlightRgb[5],
                                         x3_gNjStringHighlightRgb[2], x3_gNjStringHighlightRgb[3],
                                         x3_gNjStringHighlightRgb[0], x3_gNjStringHighlightRgb[1]);
                    }
                } else if (text[0] == '>') {
                    /* End of a highlighted span: back to the text color. */
                    displayLength += NJ_ZOOM_COMMAND_LENGTH;
                    NJ_COLOR_COMMAND(PUT_DISPLAY, 'c', '0', 'c', '0', 'c', '0');
                    text++;
                    colorSpanOpen = 0;
                    displayOut += NJ_ZOOM_COMMAND_LENGTH;
                } else {
                    if (NJ_STRING_LINE_VISIBLE(string)) {
                        *displayOut++ = text[0];
                        displayLength++;
                    }
                    lineText[lineLength++] = *text++;
                }
                break;
            }
        } while (*text != 0);
    }
    display[displayLength] = '\0';
    string->currentLine++;
}

extern unsigned char x3_gNjStringWindowBuffer[];
extern const unsigned int x3_gNjStringEffectModeThreeCode[];
extern const unsigned int x3_gNjStringLineHeightTwentyTwoCode[];
extern const unsigned int x3_gNjStringLineHeightTwentySevenCode[];
extern const char x3_gNjStringPropStyleCode[];
extern const char x3_gNjStringRubyResetCode[];
void x3_njStringDrawWindowIcons(NjString *string);

/* Draws the visible window of the text: visibleLineSpan lines from firstVisibleLine, with the style markup before them.
 * The line that cuts the window is closed while it is drawn, then restored. */
void x3_njStringDrawWindow(NjString *string) {
    char *cursor;
    char *windowStart;
    char *lineEnd = 0;
    s32 cutKind = 0;
    s32 lineCount;

    if (string->text == 0) {
        string->text = (unsigned char *)x3_gNjStringEmptyText;
        return;
    }
    if (string->firstVisibleLine != string->layoutFirstVisibleLine) {
        memset(x3_gNjStringWindowBuffer, 0, 0x800);
        x3_njStringLayoutText(string, (char *)x3_gNjStringWindowBuffer);
    }
    if (string->currentLine <= string->visibleLineSpan) {
        string->firstVisibleLine = 0;
    } else if (string->currentLine - string->visibleLineSpan < string->firstVisibleLine) {
        string->firstVisibleLine = string->currentLine - string->visibleLineSpan;
    }
    cursor = (char *)x3_gNjStringWindowBuffer;
    lineCount = 0;
    while (lineCount != string->firstVisibleLine) {
        if (*cursor == '\n') {
            lineCount++;
        } else if (*cursor == '\\') {
            cursor++;
            if (*cursor == 'n') {
                lineCount++;
            }
        }
        cursor++;
    }
    windowStart = cursor;
    lineCount = string->firstVisibleLine;
    while (lineCount < string->visibleLineSpan + string->firstVisibleLine) {
        if (*cursor == '\n') {
            lineCount++;
            if (lineCount == string->visibleLineSpan + string->firstVisibleLine) {
                lineEnd = cursor;
                cutKind = 1;
            }
        } else if (*cursor == '\\') {
            cursor++;
            if (*cursor == 'n') {
                lineCount++;
                if (lineCount == string->visibleLineSpan + string->firstVisibleLine) {
                    lineEnd = cursor;
                    cutKind = 2;
                }
            }
        } else if (*cursor == 0) {
            cutKind = 0;
            break;
        }
        cursor++;
    }
    if (lineEnd != 0) {
        if (cutKind == 1) {
            *lineEnd = 0;
        }
        if (cutKind == 2) {
            *lineEnd = '0';
        }
    }
    x3_xglFontPrintDirect(x3_gNjStringFontResetOp);
    x3_xglFontPrintDirect(x3_gNjStringResetCode);
    if (string->styleFlags & 1) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeOffCode);
    }
    if (string->styleFlags & 2) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeOneCode);
    }
    if (string->styleFlags & 4) {
        x3_xglFontPrintDirect(x3_gNjStringEffectModeThreeCode);
    }
    {
        NjStringScaleCode zoomCode = x3_gNjStringMeasureScale[0];
        zoomCode.bytes[1] = string->zoomX;
        zoomCode.bytes[2] = string->zoomY;
        x3_xglFontPrintDirect(zoomCode.bytes);
    }
    {
        NjStringFontCode colorCode = *(NjStringFontCode *)x3_gNjStringRgbColorCode;
        colorCode.bytes[1] = (s32)string->red;
        colorCode.bytes[2] = (s32)string->green;
        colorCode.bytes[3] = (s32)string->blue;
        x3_xglFontPrintDirect(colorCode.bytes);
    }
    if (string->styleFlags & 0x4000) {
        x3_xglFontPrintDirect(x3_gNjStringBlendCodeA);
    } else if (string->styleFlags & 0x8000) {
        x3_xglFontPrintDirect(x3_gNjStringBlendCodeB);
    } else {
        NjStringFontCode alphaCode = *(NjStringFontCode *)x3_gNjStringAlphaBlendCode;
        alphaCode.bytes[3] = x3_xglFontScaleAlpha(zgs_console_to_uint(string->alpha) & 0xFF);
        x3_xglFontPrintDirect(alphaCode.bytes);
    }
    if (string->styleFlags & NJ_STRING_STYLE_COMPACT_LINES) {
        x3_xglFontPrintDirect(x3_gNjStringLineHeightTwentyTwoCode);
    } else {
        x3_xglFontPrintDirect(x3_gNjStringLineHeightTwentySevenCode);
    }
    x3_xglFontPrintDirect(x3_gNjStringProportionalStyle);
    if (string->styleFlags & 0x400) {
        x3_xglFontPrintDirect(x3_gNjStringPropStyleCode);
        x3_xglFontPrintDirect(x3_gNjStringXxSevenDisableCode);
    }
    x3_xglFontPrintDirect(x3_gNjStringRubyResetCode);
    {
        s32 penX = (s32)string->x;
        s32 penY = (s32)string->y;
        x3_xglFontPrint(penX, penY, 0x00FFFFF0, windowStart);
        string->originX = (f32)penX;
        string->originY = (f32)penY;
    }
    x3_njStringDrawWindowIcons(string);
    if (cutKind == 1) {
        *lineEnd = '\n';
    }
    if (cutKind == 2) {
        *lineEnd = 'n';
    }
    string->layoutFirstVisibleLine = string->firstVisibleLine;
}

/* Draws the icons that fall in the visible window of lines; icons outside it are skipped. Lines are 27 units apart. */
void x3_njStringDrawWindowIcons(NjString *string) {
    s32 colorIndex;
    s32 stateMask;
    s32 iconIndex;
    s32 relativeLine;
    s32 iconX;
    s32 iconY;

    colorIndex = x3_xglFontGetDepthIndex();
    stateMask = x3_xglFontGetStateMask();
    if (string->iconCount != 0) {
        for (iconIndex = 0; iconIndex < string->iconCount; iconIndex++) {
            if (string->icons[iconIndex].line < string->firstVisibleLine) {
                continue;
            }
            if (string->icons[iconIndex].line >= string->firstVisibleLine + string->visibleLineSpan) {
                continue;
            }
            relativeLine = string->icons[iconIndex].line - string->firstVisibleLine;
            iconX = (s32)(string->originX + (f32)string->icons[iconIndex].x);
            iconY = (s32)((f32)(relativeLine * 27) + string->originY + 3.0f);
            iconX = (iconX << 4) + NJ_STRING_GS_OFFSET_X;
            iconY = (iconY << 4) + NJ_STRING_GS_OFFSET_Y;
            x3_xglFontBindAtlas();
            x3_fontQueueColorState(0x80808080);
            if (string->icons[iconIndex].button <= 0xFFFF) {
                x3_xglFontQueueFlaggedRow(iconX & 0xFFF8, iconY & 0xFFF8, string->icons[iconIndex].button);
            } else {
                /* NJ_STRING_ICON_ATTRIBUTE(n): the attribute number n selects an atlas cell. */
                iconX = iconX & 0xFFFF;
                iconY = iconY & 0xFFFF;
                x3_fontDrawAtlasCell(iconX, iconY, string->icons[iconIndex].button - 0x10000);
            }
        }
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* .rodata: the highlight color, the font code templates and the labels the layout and the asm read. */
const char x3_gNjStringHighlightRgb[8] = "f24040";

/* highlight color, RRGGBB hex */
const char x3_gNjStringResetCode[8] = "$init;";

const unsigned int x3_gNjStringEffectModeOneCode[4] = {0x10E030Du, 1, 0, 0};

const unsigned int x3_gNjStringEffectModeTwoCode[4] = {0x20E020Du, 2, 0, 0};

const unsigned int x3_gNjStringFixedColorCode[2] = {0x4848480Cu, 0};

const unsigned int x3_gNjStringRgbColorCode[2] = {0xC0C0C00Cu, 0};

const unsigned int x3_gNjStringBlendCodeA[2] = {0x8000480Fu, 0};

const unsigned int x3_gNjStringBlendCodeB[2] = {0x8000420Fu, 0};

const unsigned int x3_gNjStringAlphaBlendCode[2] = {0x8000440Fu, 0};

const char x3_gNjStringXxSevenDisableCode[16] = "$xx7,-1;";

const unsigned int x3_gNjStringLineHeightTwentyFourCode[2] = {0x18010215u, 0};

const char x3_gNjStringAssertModule[8] = "string";

const char x3_gNjStringAssertFile[16] = "njString.euc.c";

/* JP: >> StrPrint 文字データがありません
 * EN: >> StrPrint: no character data */
const char x3_gNjStringAssertMsgDraw[40] = ">> StrPrint \xca"
                                           "\xb8"
                                           "\xbb"
                                           "\xfa"
                                           "\xa5"
                                           "\xc7"
                                           "\xa1"
                                           "\xbc"
                                           "\xa5"
                                           "\xbf"
                                           "\xa4"
                                           "\xac"
                                           "\xa4"
                                           "\xa2"
                                           "\xa4"
                                           "\xea"
                                           "\xa4"
                                           "\xde"
                                           "\xa4"
                                           "\xbb"
                                           "\xa4"
                                           "\xf3"
                                           "";

/* JP: >> StrPrintNum 文字データがありません
 * EN: >> StrPrintNum: no character data */
const char x3_gNjStringAssertMsgDrawNum[40] = ">> StrPrintNum \xca"
                                              "\xb8"
                                              "\xbb"
                                              "\xfa"
                                              "\xa5"
                                              "\xc7"
                                              "\xa1"
                                              "\xbc"
                                              "\xa5"
                                              "\xbf"
                                              "\xa4"
                                              "\xac"
                                              "\xa4"
                                              "\xa2"
                                              "\xa4"
                                              "\xea"
                                              "\xa4"
                                              "\xde"
                                              "\xa4"
                                              "\xbb"
                                              "\xa4"
                                              "\xf3"
                                              "";

const NjStringWidthCode x3_gNjStringWidthCode = {{0x15, 0x02, 0x02, 0x04, 0x00}};

const unsigned int x3_gNjStringEffectModeThreeCode[4] = {0x20E020Du, 3, 0, 0};

const unsigned int x3_gNjStringLineHeightTwentyTwoCode[2] = {0x16010215u, 0};

const unsigned int x3_gNjStringLineHeightTwentySevenCode[2] = {0x1B010215u, 0};

const char x3_gNjStringPropStyleCode[8] = "$prop1;";

const char x3_gNjStringRubyResetCode[16] = "$rubyy-5;";

/* Lays out the markup `text` in a scratch line-API string at (x, y) with zoom 15,15 and style 8, and returns its
 * layoutCount (the width of the widest line). */
s32 x3_njStringLayoutCount(const char *text, s32 x, s32 y) {
    char display[0x800];
    NjString layoutStringRecord;
    NjString *layoutString = &layoutStringRecord;

    /* The original's record was stack memory that only the fields set below had written: the rest is zero here. */
    memset(layoutString, 0, sizeof(*layoutString));

    x3_njStringSetZoom(layoutString, 0xF, 0xF);
    x3_njStringSetFlags(layoutString, 8);
    x3_njStringSetLineText(layoutString, text);
    x3_njStringSetPosition(layoutString, x, y);
    x3_njStringLayoutLine(layoutString, (char *)text, display);
    return layoutString->layoutCount;
}

/* .sdata: the font control codes. A sized one-element array keeps each in .sdata (8-aligned, so 4 bytes of fill
 * follow). */
NjStringScaleCode x3_gNjStringMeasureScale[1] = {{{0x12, 0x10, 0x10, 0x00}}};

/* FONT_OP_SCALE 16 16 */
NjStringProportionalStyle x3_gNjStringProportionalStyle[1] = {{{0x19, 0x03, 0x00}}};

NjStringFixedStyle x3_gNjStringFixedStyle[1] = {{{0x19, 0x02, 0x00}}};

NjStringLineStartX x3_gNjStringLineStartX[1] = {{{0x01, 0x00, 0x00}}};

NjStringScaleCode x3_gNjStringDefaultScale[1] = {{{0x12, 0x0F, 0x0F, 0x00}}};

/* FONT_OP_SCALE 15 15 */
/* .sdata: four-byte words the asm reads. A string initializer keeps each one in .sdata; a brace list would go to .data.
 */
char x3_gNjStringFontResetOp[] = "\x0b\x00\x00";

char x3_gNjStringEffectModeOffCode[] = "\x0d\x00\x00";

char x3_gNjStringEmptyText[] = "\x00\x00\x00";

char x3_gNjStringProportionalStyleText[] = "\x19\x03\x00";

char x3_gNjStringFixedStyleText[] = "\x19\x02\x00";

/* .bss: the buffer the asm reads, zero at start. */
unsigned char x3_gNjStringWindowBuffer[0x800];
