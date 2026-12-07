#include "common.h"
#include "main/textStep.h"
#include "main/textStepRows.h"

/* Height of one text line in pixels, the row count counts lines. */
#define TEXT_LINE_HEIGHT 27
/* Extra vertical offset of a balloon with a name (nameText set): the name line. */
#define TEXT_EXTRA_OFFSET 25.0f

s32 x3_textIsNewlineEscape(char *text);
char *x3_packetSlotAfterHeader(char *packetHeaderSlot);
void x3_textDrawPacket(char *packetOut, char *textCursor, char *textEnd, char *window);
s32 x3_xglFontGetStringWidth(const char *text);

/* Measures the last line of the text into rectOut: rectOut[0] is its width up to textEnd, rectOut[2] the
   width up to extraTextEnd (when set), rectOut[1] and rectOut[3] the top and bottom of the line.
   Returns 0 when the scan meets a NUL byte first. */
s32 x3_textStepMeasureLine(f32 *rectOut, char *textStart, char *textEnd, char *extraTextEnd, TextStep *textStep) {
    s32 lineCount;
    char *lastLineStart;
    char *scanPos;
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
                scanPos = x3_packetSlotAfterHeader(scanPos);
            } else {
                scanPos++;
            }
        } while (scanPos < textEnd);
    }
    x3_textDrawPacket(x3_gTextScratch, lastLineStart, textEnd, 0);
    width = x3_xglFontGetStringWidth(x3_gTextScratch);
    rectOut[0] = width;
    if (extraTextEnd != 0) {
        x3_textDrawPacket(x3_gTextScratch, lastLineStart, extraTextEnd, 0);
        width = x3_xglFontGetStringWidth(x3_gTextScratch);
        rectOut[2] = width;
    }
    top = lineCount * TEXT_LINE_HEIGHT;
    rectOut[1] = top;
    rectOut[3] = top + TEXT_LINE_HEIGHT;
    if (textStep->textFlags & TEXT_STEP_FLAG_BALLOON) {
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

/* Moves the text step to row newRows. The same index only clears heightDelta. Otherwise the new position
 * (index * line height, plus twice the top margin, plus 25 for a balloon with nameText) is compared
 * with the previous position kept in textStep->offsetY: heightDelta records the difference, the rect is moved
 * (balloon) or the origin is set, and offsetY stores the new position. */
void x3_textStepSetRows(TextStep *textStep, s32 newRows) {
    f32 previousPosition;
    f32 rectBottom;
    f32 stepPosition;
    s32 balloonBit;

    if (newRows == textStep->rowsPerPage) {
        textStep->heightDelta = 0;
        textStep->rowsPerPage = newRows;
        return;
    }
    balloonBit = textStep->textFlags & TEXT_STEP_FLAG_BALLOON;
    stepPosition = (newRows * TEXT_LINE_HEIGHT) + (textStep->printOffsetY * 2);
    if (balloonBit != 0) {
        if (textStep->nameText != 0) {
            stepPosition += TEXT_EXTRA_OFFSET;
        }
        previousPosition = textStep->offsetY;
        rectBottom = textStep->rectBottom;
        textStep->heightDelta = stepPosition - previousPosition;
        x3_stepStateSetRectFixed(textStep, textStep->rectLeft,
                                 rectBottom - ((rectBottom - textStep->rectTop) * (stepPosition / previousPosition)),
                                 textStep->rectRight, rectBottom);
    } else {
        x3_stepStateSetOrigin(textStep, textStep->rectLeft, textStep->rectTop);
    }
    textStep->offsetY = stepPosition;
    textStep->rowsPerPage = newRows;
}
