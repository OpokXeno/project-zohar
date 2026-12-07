#include "common.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef int s32;

/* The part of PadRecord (xgl_pad.h) read by these tests: +0x2C repeated, +0x2E released, +0x30 directionHeld,
   +0x32 directionPressed. */
typedef struct FlagBlock {
    u8 unk_00[0x2C];
    u16 repeated;
    u16 released;
    u16 directionHeld;
    u16 directionPressed;
} FlagBlock;

/* Nonzero when every bit of mask is set in the released halfword (PadRecord +0x2E) of a pad record. */
s32 x3_padReleasedAll(FlagBlock *pad, s32 mask) {
    return (~pad->released & mask) == 0;
}

/* Nonzero when every bit of mask is set in the repeated halfword (PadRecord +0x2C) of a pad record. */
s32 x3_padRepeatedAll(FlagBlock *pad, s32 mask) {
    return (~pad->repeated & mask) == 0;
}

/* Nonzero when every bit of mask is set in the directionPressed halfword (PadRecord +0x32) of a pad record. */
s32 x3_padDirectionPressedAll(FlagBlock *pad, s32 mask) {
    return (~pad->directionPressed & mask) == 0;
}

/* Nonzero when every bit of mask is set in the directionHeld halfword (PadRecord +0x30) of a pad record. */
s32 x3_padDirectionHeldAll(FlagBlock *pad, s32 mask) {
    return (~pad->directionHeld & mask) == 0;
}