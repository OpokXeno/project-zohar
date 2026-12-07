#include "common.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

/* Height of one text line in pixels; the row count counts lines. */
#define TEXT_LINE_HEIGHT 27
/* Extra vertical offset of a balloon with a name (nameText set): the name line. */
#define TEXT_EXTRA_OFFSET 25.0f
/* Bit 0 of TextStepView.textFlags: balloon (the interpolated path). */
#define TEXT_STEP_FLAG_INTERPOLATED 1

typedef int s32;

typedef float f32;

typedef signed char s8;

typedef unsigned char u8;

typedef struct TextStepView {
    u8 unk_00[0x14];
    f32 height; /* +0x14: window height (offsetY of TextStep); the divisor that turns a position into a ratio */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;   /* +0x20 */
    f32 rectTop;    /* +0x24 */
    f32 rectRight;  /* +0x28 */
    f32 rectBottom; /* +0x2C */
    u8 unk_30[0x44 - 0x30];
    s32 textFlags; /* +0x44: bit 0: balloon (the interpolated path) */
    s32 nameText;  /* +0x48: speaker name pointer; adds 25.0 to the position when set */
    u8 unk_4C[0xA4 - 0x4C];
    u8 rowsPerPage; /* +0xA4: rows per page */
    u8 unk_A5[0xA7 - 0xA5];
    s8 heightDelta; /* +0xA7: height difference: position minus the previous position, written on each row change */
    u8 unk_A8;
    s8 topMargin; /* +0xA9: top margin of the text; twice its value is added to the position */
} TextStepView;

s32 x3_textIsNewlineEscape(s8 *text);
s32 x3_packetSlotAfterHeader(s32 packetHeaderSlot);
void x3_textDrawPacket(s32, s8 *, s8 *, u8 *);
int x3_xglFontGetStringWidth(s8 *text);

/* Measures the last line of the text into rectOut: rectOut[0] is its width up to textEnd, rectOut[2] the
   width up to extraTextEnd (when set), rectOut[1] and rectOut[3] the top and bottom of the line.
   Returns 0 when the scan meets a NUL byte first. */
s32 x3_textStepMeasureLine(f32 *rectOut, s8 *textStart, s8 *textEnd, s8 *extraTextEnd, TextStepView *textStep) {
    s32 lineCount;
    s8 *lastLineStart;
    s8 *scanPos;
    s32 width;
    f32 top;

    scanPos = textStart;
    lineCount = 0;
    lastLineStart = scanPos;
    if (scanPos < textEnd) {
        do {
            if (*scanPos == 0) {
                return 0;
            }
            if (x3_textIsNewlineEscape(scanPos) != 0) {
                lastLineStart = scanPos;
                lineCount++;
                scanPos = (s8 *)x3_packetSlotAfterHeader((s32)scanPos);
            } else {
                scanPos++;
            }
        } while (scanPos < textEnd);
    }
    x3_textDrawPacket(0x70000000, lastLineStart, textEnd, 0);
    width = x3_xglFontGetStringWidth(&SEF_SCRATCHPAD(s8, 0x0));
    rectOut[0] = width;
    if (extraTextEnd != 0) {
        x3_textDrawPacket(0x70000000, lastLineStart, extraTextEnd, 0);
        width = x3_xglFontGetStringWidth(&SEF_SCRATCHPAD(s8, 0x0));
        rectOut[2] = width;
    }
    top = lineCount * TEXT_LINE_HEIGHT;
    rectOut[1] = top;
    rectOut[3] = top + TEXT_LINE_HEIGHT;
    if (textStep->textFlags & TEXT_STEP_FLAG_INTERPOLATED) {
        if (textStep->nameText != 0) {
            rectOut[1] = top + TEXT_EXTRA_OFFSET;
            rectOut[3] = top + TEXT_LINE_HEIGHT + TEXT_EXTRA_OFFSET;
        }
    }
    return 1;
}

/* rect holds x, y, z, w floats: the midpoint of the (x, y) and (z, w) corners. */
void x3_rectCentre(f32 *center, const f32 *rect) {
    center[0] = (rect[0] + rect[2]) * 0.5f;
    center[1] = (rect[1] + rect[3]) * 0.5f;
}

s32 x3_stepStateSetOrigin(void *, f32, f32);
s32 x3_stepStateSetRectFixed(void *, f32, f32, f32, f32);

/* Moves the text step to row newRows. The same index only clears heightDelta. Otherwise the new position
 * (index * line height, plus twice topMargin, plus 25 for an interpolated textStep with nameText) is compared
 * with the previous position kept in textStep->height: heightDelta records the difference, the rect is moved
 * (interpolated) or the origin is set, and height stores the new position. */
void x3_textStepSetRows(TextStepView *textStep, s32 newRows) {
    f32 previousPosition;
    f32 rectBottom;
    f32 stepPosition;
    s32 interpolatedBit;

    if (newRows == textStep->rowsPerPage) {
        textStep->heightDelta = 0;
        textStep->rowsPerPage = newRows;
        return;
    }
    interpolatedBit = textStep->textFlags & TEXT_STEP_FLAG_INTERPOLATED;
    stepPosition = (newRows * TEXT_LINE_HEIGHT) + (textStep->topMargin * 2);
    if (interpolatedBit != 0) {
        if (textStep->nameText != 0) {
            stepPosition += TEXT_EXTRA_OFFSET;
        }
        previousPosition = textStep->height;
        rectBottom = textStep->rectBottom;
        textStep->heightDelta = stepPosition - previousPosition;
        x3_stepStateSetRectFixed(textStep, textStep->rectLeft,
                              rectBottom - ((rectBottom - textStep->rectTop) * (stepPosition / previousPosition)),
                              textStep->rectRight, rectBottom);
    } else {
        x3_stepStateSetOrigin(textStep, textStep->rectLeft, textStep->rectTop);
    }
    textStep->height = stepPosition;
    textStep->rowsPerPage = newRows;
}
