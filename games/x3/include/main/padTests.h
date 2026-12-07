#ifndef INCLUDE_MAIN_PADTESTS_H
#define INCLUDE_MAIN_PADTESTS_H

typedef unsigned char u8;

typedef int s32;

typedef unsigned short u16;

/* The part of PadRecord (xgl_pad.h) the button tests read: +0x2C repeated, +0x2E released, +0x30 directionHeld,
   +0x32 directionPressed. */
typedef struct FlagBlock {
    u8 unk_00[0x2C];
    u16 repeated;
    u16 released;
    u16 directionHeld;
    u16 directionPressed;
} FlagBlock;

s32 x3_padDirectionPressedAll(FlagBlock *flagBlock, s32 mask);

#endif /* INCLUDE_MAIN_PADTESTS_H */
