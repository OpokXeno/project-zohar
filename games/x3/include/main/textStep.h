/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_TEXTSTEP_H
#define INCLUDE_MAIN_TEXTSTEP_H

typedef unsigned char u8;

typedef int s32;

typedef signed char s8;

typedef float f32;

/* Text step object (a message window or balloon). textStepSetRows takes the same object. Offsets are the engine's. */
typedef struct TextStep {
    s32 statusBits; /* +0x00: status bits (0x8 stopped at a page end, 0x10 started, 0x80 holdFrames, 0x800 text pending)
                     */
    s32 unk_04;     /* +0x04: cleared by stepStateResetToPending */
    u8 unk_08[0x10 - 0x08];
    f32 offsetX; /* +0x10: added to rectX0 for rectX1 */
    f32 offsetY; /* +0x14: added to rectY0 for rectY1 */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;              /* +0x20 */
    f32 rectTop;               /* +0x24 */
    f32 rectRight;             /* +0x28 */
    f32 rectBottom;            /* +0x2C */
    f32 sortKey;               /* +0x30: sort key of the draw list */
    f32 visibility;            /* +0x34: visibility, 0 to 1 */
    u8 openTimer[0x3C - 0x38]; /* +0x38: f32 open timer, 1.0 when open */
    s32 colourText;            /* +0x3C: first colour word, font colour */
    s32 colourBox;             /* +0x40: second colour word, box colour */
    s32 textFlags;             /* +0x44: bit 0: balloon (clear: screen window) */
    s32 nameText;              /* +0x48: pointer to the speaker name (not a length), 0 when none */
    s8 *textStart;             /* +0x4C: text start pointer */
    s8 *windowStart;           /* +0x50 */
    s8 *cursor;                /* +0x54 */
    s8 *windowEnd;             /* +0x58 */
    s32 auxValue;              /* +0x5C */
    u8 packetBuffer[3];        /* +0x60: buffer passed to packetSpanUpdate */
    u8 stopped;                /* +0x63: stop flag set by <f> */
    u8 requestedRows;          /* +0x64: rows asked by <l> */
    u8 text[0x3B];             /* +0x65 */
    s32 changeProgress;        /* +0xA0: page change progress */
    u8 rowsPerPage;            /* +0xA4: rows per page */
    u8 unk_A5;
    u8 holdFrames; /* +0xA6: minimum display time in frames */
    u8 heightDelta;
    s8 printOffsetX; /* +0xA8 */
    s8 printOffsetY; /* +0xA9 */
} TextStep;

void x3_stepStateSyncWindow(TextStep *textStep);

void x3_stepStateAdvanceText(TextStep *textStep, s32 advance);

#endif /* INCLUDE_MAIN_TEXTSTEP_H */
