#include "common.h"

#include "main/textStep.h"
#include "main/textPacketList.h"
#include "main/textPacketWrite.h"

/* The tags of a text step that need a picture: the keyword labels and the button tags that textScanTags listed while
 * the text was revealed (textPacketWrite.c). Changes for the port: the positions in the text and the text step are
 * pointers (the original passed them as 32-bit integers). */

typedef struct {
    unsigned char bytes[8];
} Doubleword;

s32 x3_textRectDivideBySize(f32 *position, char *windowStart, char *textPosition, TextStep *textStep);
s32 x3_buttonPicturePositionGet(f32 *position, char *windowStart, char *textPosition, s8 buttonNumber,
                                TextStep *textStep);
void x3_rectCentre(f32 *center, const f32 *rect);
void x3_keywordLabelActivate(const char *key, Doubleword *anchorOffset, Doubleword *source);
void x3_buttonPictureAdd(const char *textPosition, s32 buttonNumber, TextStep *key, const f32 *placementOffset);

/* Walks the tag list until kind 0. A keyword label (kind 1) centres its rectangle and activates its follow slot. A
 * button tag adds a button picture at the tag's place. stepStateAdvanceText (textStep.c) passes the list the reveal
 * filled (x3_textPacketListArea). */
void x3_textPacketListProcess(TextPacketEntry *packetEntry, TextStep *textStep) {
    f32 textRect[4];
    f32 textRectCenter[4];

    while (packetEntry->packetKind != 0) {
        if (packetEntry->packetKind == 1) {
            x3_textRectDivideBySize(textRect, textStep->windowStart, (char *)packetEntry->textPosition, textStep);
            x3_rectCentre(textRectCenter, textRect);
            x3_keywordLabelActivate(packetEntry->textPosition, (Doubleword *)textRectCenter, (Doubleword *)textRect);
        } else {
            x3_buttonPicturePositionGet(textRect, textStep->windowStart, (char *)packetEntry->textPosition,
                                        packetEntry->buttonNumber, textStep);
            x3_buttonPictureAdd(packetEntry->textPosition, packetEntry->buttonNumber, textStep, textRect);
        }
        packetEntry++;
    }
}

/* Divides the text rect by the window size (offsetX, offsetY) when the text rect is found. Returns 1 when it was
 * found. */
s32 x3_textRectDivideBySize(f32 *position, char *windowStart, char *textPosition, TextStep *textStep) {
    s32 hasTextRect;
    char *tagEnd;

    tagEnd = x3_textFindCloseAngle(textPosition);
    hasTextRect = x3_textStepMeasureRect(position, windowStart, textPosition, tagEnd, textStep);
    if (hasTextRect != 0) {
        hasTextRect = 1;
        position[0] = zgs_console_div(position[0], textStep->offsetX);
        position[1] = zgs_console_div(position[1], textStep->offsetY);
        position[2] = zgs_console_div(position[2], textStep->offsetX);
        position[3] = zgs_console_div(position[3], textStep->offsetY);
    }
    return hasTextRect;
}

/* Button picture position: the text rect found at the close angle, offset by (1, 5) on a balloon (textFlags bit 0) or
 * (0, 7) on a screen window, divided by the window size. Returns 1 when the rect was found. */
s32 x3_buttonPicturePositionGet(f32 *position, char *windowStart, char *textPosition, s8 buttonNumber,
                                TextStep *textStep) {
    f32 textRect[4];
    s32 hasTextRect;
    char *tagEnd;

    (void)buttonNumber;
    tagEnd = x3_textFindCloseAngle(textPosition);
    hasTextRect = x3_textStepMeasureRect(textRect, windowStart, textPosition, tagEnd, textStep);
    if (hasTextRect != 0) {
        if (textStep->textFlags & 1) {
            position[0] = textRect[0] + 1.0f;
            position[1] = textRect[1] + 5.0f;
        } else {
            position[0] = textRect[0] + 0.0f;
            position[1] = textRect[1] + 7.0f;
        }
        position[0] = zgs_console_div(position[0], textStep->offsetX);
        position[1] = zgs_console_div(position[1], textStep->offsetY);
        hasTextRect = 1;
    }
    return hasTextRect;
}
