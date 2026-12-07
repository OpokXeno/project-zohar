/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_TEXTSTEPSTATE_H
#define INCLUDE_MAIN_TEXTSTEPSTATE_H

typedef unsigned char u8;

typedef int s32;

typedef short s16;

typedef signed char s8;

typedef float f32;

/* A second view of the TextStep record (the text step of a window or balloon): the record stepStateAdvanceText and the
 * text step state update work on. Offsets are the ones this file reads and writes; the gaps are not modelled. */
typedef struct TextTag {
    s32 statusBits; /* 0x00: status word of the text step (TextStep.statusBits) */
    u8 unk_04[0x34];
    f32 openTimer; /* 0x38: open/close openTimer, steps by textStepAdvanceRate() per frame */
    u8 unk_3C[0x8];
    s32 textFlags; /* 0x44: text flags (TextStep.textFlags); bit 4, bit 8 and bit 0x10 select the input handling */
    u8 unk_48[0x4];
    s32 unk_4C; /* 0x4C: argument of stringFindSubstring */
    u8 unk_50[0x4];
    s8 *cursor;    /* 0x54: byte cursor into the text of the step (TextStep.cursor) */
    s8 *windowEnd; /* 0x58: end of the page (TextStep.windowEnd) */
    u8 unk_5C[0x4];
    s16 bufferHead; /* 0x60: first halfword of the buffer at 0x60 */
    s8 unk_62;
    u8 unk_63[0x3D];
    f32 progress; /* 0xA0: page change progress, 0..1 */
    u8 unk_A4[0x2];
    u8 ticksLeft; /* 0xA6: frames left before flag 0x80 clears */
    u8 unk_A7[0x3];
    s8 frameCount; /* 0xAA: frames of the flash after a balloon opened, 12 at most */
} TextTag;

#endif /* INCLUDE_MAIN_TEXTSTEPSTATE_H */
