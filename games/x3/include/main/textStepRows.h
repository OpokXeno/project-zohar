#ifndef INCLUDE_MAIN_TEXTSTEPROWS_H
#define INCLUDE_MAIN_TEXTSTEPROWS_H

typedef unsigned char u8;

typedef int s32;

typedef signed char s8;

typedef float f32;

typedef struct TextStepCursor {
    u8 unk_00[0x14];
    f32 scale; /* +0x14: window height (TextStep.offsetY); divisor that turns a position into a ratio */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;   /* +0x20 */
    f32 rectTop;    /* +0x24 */
    f32 rectRight;  /* +0x28 */
    f32 rectBottom; /* +0x2C */
    u8 unk_30[0x44 - 0x30];
    s32 textFlags;          /* +0x44: bit 0: balloon (the interpolated path) */
    s32 extraOffsetEnabled; /* +0x48: speaker name pointer (TextStep.labelLength); adds 25.0 to the position when set */
    u8 unk_4C[0xA4 - 0x4C];
    u8 activeStepIndex; /* +0xA4: rows per page */
    u8 unk_A5[0xA7 - 0xA5];
    s8 stepDelta; /* +0xA7: height difference: position minus the previous position, written on each row change */
    u8 unk_A8;
    s8 positionBias; /* +0xA9: top margin of the text (TextStep.printOffsetY); twice its value is added to the position
                      */
} TextStepCursor;

#endif /* INCLUDE_MAIN_TEXTSTEPROWS_H */
