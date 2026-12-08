#include "common.h"
#include "main/textStep.h"
#include "main/textStepMeasure.h"

#include "main/textPacketWrite.h"
char *x3_packetSlotAfterHeader(char *packetHeaderSlot);

/* Measures a text that has literal newline escapes (a backslash and n, found by textIsNewlineEscape): *maxWidth gets
 * the width of the widest line, *height and the return value get the number of lines. */
s32 x3_textMeasureLines(f32 *maxWidth, f32 *height, char *text) {
    f32 lineCount;
    f32 lineStep;
    char *cursor = text;
    char *lineStart = text;
    char savedChar;
    char *nextCursor;
    f32 lineWidth;

    *maxWidth = 0.0f;
    lineCount = 1.0f;
    lineStep = 1.0f;
    /* kept: the empty do/while(0) blocks below decide the emitted order */
    do {
        goto checkChar;
    } while (0);
    for (;;) {
        nextCursor = x3_packetSlotAfterHeader(cursor);
        do {
        } while (0);
        lineCount += lineStep;
        do {
        } while (0);
        cursor = nextCursor;
        lineStart = cursor;
        goto checkChar;
    advance:
        cursor++;
    checkChar:
        if (*cursor != 0 && x3_textIsNewlineEscape(cursor) == 0) {
            goto advance;
        }
        savedChar = *cursor;
        *cursor = 0;
        lineWidth = (f32)x3_textLineWidth(lineStart);
        if (*maxWidth < lineWidth) {
            *maxWidth = lineWidth;
        }
        *cursor = savedChar;
        if (savedChar == 0) {
            break;
        }
    }
    *height = lineCount;
    return (s32)lineCount;
}

s32 x3_xglFontGetStringWidth(const char *text);

/* Pixel width of a line of text: skips its newline escapes (textSkipNewlines), lays it out with textDrawPacket
 * into the text work area (the scratchpad of the original) and returns the width xglFontGetStringWidth reports. */
s32 x3_textLineWidth(char *text) {
    char *textEnd;

    textEnd = x3_textSkipNewlines(text, 1);
    x3_textDrawPacket(x3_gTextScratch, text, textEnd, 0);
    return x3_xglFontGetStringWidth(x3_gTextScratch);
}

/* Starts the opening animation of a text step: clears the open timer and sets status bit 0x2. */
void x3_textStepBeginOpening(TextStep *textStep) {
    textStep->openTimer = 0.0f;
    textStep->statusBits |= 2;
}
