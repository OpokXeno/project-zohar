#include "common.h"

#include "main/textStep.h"
typedef int s32;

typedef struct TextPacketEntry {
    s8 packetKind;
    s8 buttonNumber;
    u8 unk_02[2];
    s32 textPosition;
} TextPacketEntry;

typedef struct {
    unsigned char bytes[8];
} Doubleword;

typedef float f32;

s32 x3_textRectDivideBySize(f32 *position, s8 *windowStart, s32 textPosition, TextStep *textStep);
s32 x3_buttonPicturePositionGet(f32 *position, s8 *windowStart, s32 textPosition, s8 buttonNumber, TextStep *textStep);
void x3_rectCentre(f32 *center, const f32 *rect);
void x3_keywordLabelActivate(s32 key, Doubleword *anchorOffset, Doubleword *source);
void x3_buttonPictureAdd(s32 textPosition, s32 buttonNumber, s32 key, Doubleword *placementOffset);

/* Walks the text packet list in scratchpad until kind 0. Kind 1 entries (keyword labels) centre the
   label rect and activate a follow slot; the other kinds add a button picture at the tag position.
   stepStateAdvanceText (tu278) passes the list at scratchpad 0x70003000. */
void x3_textPacketListProcess(TextPacketEntry *packetEntry, TextStep *textStep) {
    f32 textRect[4];
    f32 textRectCenter[4];

    while (packetEntry->packetKind != 0) {
        if (packetEntry->packetKind == 1) {
            x3_textRectDivideBySize(textRect, textStep->windowStart, packetEntry->textPosition, textStep);
            x3_rectCentre(textRectCenter, textRect);
            x3_keywordLabelActivate(packetEntry->textPosition, (Doubleword *)textRectCenter, (Doubleword *)textRect);
        } else {
            x3_buttonPicturePositionGet(textRect, textStep->windowStart, packetEntry->textPosition,
                                     packetEntry->buttonNumber, textStep);
            x3_buttonPictureAdd(packetEntry->textPosition, packetEntry->buttonNumber, (s32)textStep,
                             (Doubleword *)textRect);
        }
        packetEntry++;
    }
}

s32 x3_textStepMeasureRect(void *, s8 *, s32, s32, void *);
s32 x3_textFindCloseAngle(s32);

/* Divides the text rect by the window size (offsetX, offsetY) when the text rect is found.
   Returns 1 when it was found. */
s32 x3_textRectDivideBySize(f32 *position, s8 *windowStart, s32 textPosition, TextStep *textStep) {
    s32 hasTextRect;
    s32 tagEnd;

    tagEnd = x3_textFindCloseAngle(textPosition);
    hasTextRect = x3_textStepMeasureRect(position, windowStart, textPosition, tagEnd, textStep);
    if (hasTextRect != 0) {
        hasTextRect = 1;
        position[0] = position[0] / textStep->offsetX;
        position[1] = position[1] / textStep->offsetY;
        position[2] = position[2] / textStep->offsetX;
        position[3] = position[3] / textStep->offsetY;
    }
    return hasTextRect;
}

/* Button picture position: the text rect found at the close angle, offset by (1, 5) on a balloon (textFlags bit 0) or
   (0, 7) on a screen window, divided by the window size. Returns 1 when the rect was found. */
s32 x3_buttonPicturePositionGet(f32 *position, s8 *windowStart, s32 textPosition, s8 buttonNumber, TextStep *textStep) {
    f32 textRect[4];
    s32 hasTextRect;
    s32 tagEnd;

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
        position[0] = position[0] / textStep->offsetX;
        position[1] = position[1] / textStep->offsetY;
        hasTextRect = 1;
    }
    return hasTextRect;
}
