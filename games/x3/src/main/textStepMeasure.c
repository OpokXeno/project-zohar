#include "common.h"

typedef unsigned char u8;

typedef signed char s8;

typedef int s32;

s32 x3_textIsNewlineEscape(s8 *text);
s8 *x3_packetSlotAfterHeader(s8 *packetHeaderSlot);
s32 x3_textLineWidth(void *text);

/* Measures a text that has literal newline escapes (a backslash and n, found by textIsNewlineEscape): *maxWidth gets
 * the width of the widest line, *height and the return value get the number of lines. */
s32 x3_textMeasureLines(float *maxWidth, float *height, s8 *text) {
    float lineCount;
    float lineStep;
    s8 *cursor = text;
    s8 *lineStart = text;
    s8 savedChar;
    s8 *nextCursor;
    float lineWidth;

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
        lineWidth = (float)x3_textLineWidth(lineStart);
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

/* Record of a text step or movie layer: redrawFlags at +0x00, pendingCount at +0x38. */
typedef struct TextStepRecord {
    s32 redrawFlags;
    u8 unk_04[0x38 - 0x04];
    s32 pendingCount;
} TextStepRecord;

s32 x3_textDrawPacket();
s32 x3_textSkipNewlines();
s32 x3_xglFontGetStringWidth();

/* Pixel width of a line of text: skips its newline escapes (textSkipNewlines), lays it out with textDrawPacket
 * into the 0x70000000 scratchpad work area and returns the width xglFontGetStringWidth reports. */
s32 x3_textLineWidth(void *text) {
    s32 textEnd;
    textEnd = x3_textSkipNewlines(text, 1);
    x3_textDrawPacket(0x70000000, text, textEnd, 0);
    return x3_xglFontGetStringWidth(0x70000000);
}

/* Starts the opening animation of a text step: clears the timer (pendingCount) and sets status bit 0x2 (redrawFlags).
 */
void x3_textStepBeginOpening(TextStepRecord *record) {
    record->pendingCount = 0;
    record->redrawFlags |= 2;
}