#include "common.h"
#include "main/fontWidth.h"

extern char *x3_gFontEscapeBuffer;
s32 x3_xglFontGetStringWidth(const char *text);

/* Pixel width of text measured behind the style escape 0x19 0x03 (proportional, wide ASCII), which is put in
 * gFontEscapeBuffer in front of a copy of text. */
s32 x3_xglFontGetFormattedWidth(const char *text) {
    x3_gFontEscapeBuffer[0] = 0x19;
    x3_gFontEscapeBuffer[1] = 3;
    x3_gFontEscapeBuffer[2] = 0;
    strcat(x3_gFontEscapeBuffer, text);
    return x3_xglFontGetStringWidth(x3_gFontEscapeBuffer);
}

/* Number of lines in text: each newline counts once. A byte with the high bit set is a lead byte, so the byte after it
 * is skipped. */
s32 x3_xglFontCountLines(const char *text) {
    s32 lines = 0;
    s32 result = 0;

    if (text != 0) {
        while (*text != 0) {
            if (*text & 0x80) {
                text++;
            } else {
                if (*text == '\n') {
                    lines++;
                }
            }
            text++;
        }
        result = lines;
    }
    return result;
}

s32 x3_xglFontGetSPcodeSize(s32 code, const char *text);

/* Widest line of text in pixels, times 15/16. A line ends at a CR LF pair. A literal backslash and n (two characters)
 * does not end a line: it is copied into the measured line as a space followed by the code 7. Each line is measured
 * with xglFontGetStringWidth on a copy in gFontEscapeBuffer that starts with the style escape 0x19 0x03. */
s32 x3_xglFontGetMultilineWidth(const char *text) {
    s32 maxWidth = 0;
    s32 lineWidth;
    s32 spCodeBytes;
    char *lineCursor;

    x3_gFontEscapeBuffer[0] = 0x19;
    x3_gFontEscapeBuffer[1] = 3;
    lineCursor = x3_gFontEscapeBuffer + 2;
    while (text != 0 && *text != 0) {
        if (*text == '\r' && text[1] == '\n') {
            *lineCursor = 0;
            text++;
            lineWidth = x3_xglFontGetStringWidth(x3_gFontEscapeBuffer);
            text++;
            if (maxWidth < lineWidth) {
                maxWidth = lineWidth;
            }
            lineCursor = x3_gFontEscapeBuffer + 2;
            continue;
        }
        if ((unsigned char)*text < 0x20) {
            spCodeBytes = x3_xglFontGetSPcodeSize((unsigned char)*text, text);
            for (; spCodeBytes > 0; spCodeBytes--) {
                *lineCursor++ = *text++;
            }
        } else if (*text == '\\' && text[1] == 'n') {
            *lineCursor++ = ' ';
            *lineCursor++ = 7;
            text += 2;
            continue;
        }
        *lineCursor++ = *text++;
    }
    *lineCursor = 0;
    lineWidth = x3_xglFontGetStringWidth(x3_gFontEscapeBuffer);
    if (maxWidth < lineWidth) {
        maxWidth = lineWidth;
    }
    return (maxWidth * 15) >> 4;
}
