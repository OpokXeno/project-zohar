#include "common.h"

typedef signed char s8;
typedef unsigned short u16;
typedef int s32;
typedef float f32;

/* A partial view of PadRecord (xgl_pad.h): +0x28 held, +0x34 directionRepeated, +0x36 directionReleased, +0x66 leftX,
 * +0x67 leftY. */
typedef struct PadPortRecord {
    unsigned char unk00[0x28];
    unsigned short heldButtons;
    unsigned char unk2A[0xA];
    unsigned short directionRepeated;
    unsigned short directionReleased;
    unsigned char unk38[0x2E];
    signed char leftX;
    signed char leftY;
} PadPortRecord;

/* Nonzero when every bit of mask is set in directionReleased (PadRecord +0x36): the direction buttons released this
 * frame. */
s32 x3_padDirectionReleasedAll(PadPortRecord *pad, s32 mask) {
    return (~pad->directionReleased & mask) == 0;
}

/* Nonzero when every bit of mask is set in directionRepeated (PadRecord +0x34): the direction buttons repeating this
 * frame. */
s32 x3_padDirectionRepeatedAll(PadPortRecord *pad, s32 mask) {
    return (~pad->directionRepeated & mask) == 0;
}

/* Reads the left stick as floats in -1..1 (raw byte / 128); with useDpad set, a held D-pad direction forces its axis to
 * -1 or 1. */
void x3_xglPadGetAnalog(PadPortRecord *pad, f32 *axisX, f32 *axisY, s32 useDpad) {
    s32 heldButtons;

    *axisX = pad->leftX * 0.0078125f;
    *axisY = pad->leftY * 0.0078125f;
    if (useDpad != 0) {
        heldButtons = pad->heldButtons;
        if (heldButtons & 0x8000) {
            *axisX = -1.0f;
        }
        if (heldButtons & 0x2000) {
            *axisX = 1.0f;
        }
        if (heldButtons & 0x1000) {
            *axisY = -1.0f;
        }
        if (heldButtons & 0x4000) {
            *axisY = 1.0f;
        }
    }
}