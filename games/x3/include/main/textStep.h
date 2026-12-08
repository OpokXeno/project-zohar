/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_TEXTSTEP_H
#define INCLUDE_MAIN_TEXTSTEP_H

#include <stddef.h>

#include "shared.h"

/* The reveal state of a text step: the first bytes of the record that the text reader (packetSpanUpdate,
 * textAgeWindow) works on. budget counts the characters left to show in this frame, speed is the reveal speed, stopped
 * is set by a <f> tag and requestedRows by a <l> tag. fade holds the fade window of the last revealed characters. */
typedef struct TextReveal {
    s16 budget;        /* +0x00 */
    u8 speed;          /* +0x02: default 4, from x3_gTextDefaults */
    u8 stopped;        /* +0x03: stop flag set by <f> */
    u8 requestedRows;  /* +0x04: rows asked by <l>, cleared by every reveal step */
    u8 fade[7];        /* +0x05: fade window of the last revealed characters */
} TextReveal;

/* Text step object: a message window, a balloon, an event window, the item notice. The original's record was 0xB0 bytes
 * with 4-byte pointers. Here the pointers are real, so the record is larger and every use takes its size from sizeof.
 * The members before nameText keep their original offsets, which the draw list relies on (statusBits, drawKind and
 * sortKey are read through TextStepHead). */
typedef struct TextStep {
    s32 statusBits;  /* +0x00: status bits (0x1 active, 0x2 opening, 0x4 closing, 0x8 stopped by <f>, 0x10 page change,
                      * 0x20 and 0x40 opening style, 0x80 hold, 0x100 waiting, 0x200 flash, 0x400 finished, 0x800 done) */
    s32 drawKind;    /* +0x04: draw list kind, 1 for a text step. Cleared by stepStateResetToPending */
    u8 unk_08[0x10 - 0x08];
    f32 offsetX;     /* +0x10: width of the window */
    f32 offsetY;     /* +0x14: height of the window */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;    /* +0x20 */
    f32 rectTop;     /* +0x24 */
    f32 rectRight;   /* +0x28 */
    f32 rectBottom;  /* +0x2C */
    f32 sortKey;     /* +0x30: sort key of the draw list, largest first */
    f32 visibility;  /* +0x34: 0 to 1, a window at 0 is not drawn */
    f32 openTimer;   /* +0x38: open timer, 1.0 when open */
    s32 colourText;  /* +0x3C: first colour word, font colour */
    s32 colourBox;   /* +0x40: second colour word, box colour */
    s32 textFlags;   /* +0x44: kind of window, bit 0: balloon (clear: screen window) */
    char *nameText;  /* speaker name inside the text, null when none */
    char *textStart; /* text start pointer */
    char *windowStart;
    char *cursor;
    char *windowEnd;
    s32 auxValue;    /* a caller value, the speaker of a balloon */
    TextReveal reveal;
    Vector4 anchor;     /* the world point of a balloon over a person */
    f32 planeOffset[2]; /* the offset of the balloon from that point, in the plane of the camera */
    Vector4 position;   /* the point the balloon tail aims at */
    f32 changeProgress; /* page or row change progress, 0 to 1 */
    u8 rowsPerPage;
    u8 unk_A5;
    u8 holdFrames;      /* minimum display time in frames */
    s8 heightDelta;     /* height difference of a row change */
    s8 printOffsetX;
    s8 printOffsetY;
    s8 frameCount;      /* frames of the flash after a balloon opened, 12 at most */
} TextStep;

/* Starts the closing animation of a text step (facePicture.c). */
void x3_textStepBeginClosing(TextStep *step);

/* The first words of every draw list entry (a text step or a selection box). */
typedef struct TextStepHead {
    s32 flags;     /* +0x00: bit 0 active */
    s32 drawKind;  /* +0x04: 1 text step, 2 selection box */
    u8 unk_08[0x30 - 0x08];
    f32 sortKey;   /* +0x30 */
} TextStepHead;

_Static_assert(offsetof(TextStep, statusBits) == 0x00, "TextStep head");
_Static_assert(offsetof(TextStep, drawKind) == 0x04, "TextStep head");
_Static_assert(offsetof(TextStep, sortKey) == 0x30, "TextStep sort key");
_Static_assert(offsetof(TextStep, textFlags) == 0x44, "TextStep flags");

/* One bit of textFlags names the balloon path. */
#define TEXT_STEP_FLAG_BALLOON 0x1

/* The default text speed (the byte the text options set) and the flag that the minigame sets. */
extern u8 x3_gTextDefaults;
extern u8 x3_gMessageMinigameFlag;

/* Text work areas that the original kept in the scratchpad: the text packet that textDrawPacket writes and the packet
 * list that packetSpanUpdate fills. */
#define TEXT_SCRATCH_SIZE 0x3000
#define PACKET_LIST_SCRATCH_SIZE 0x1000
extern char x3_gTextScratch[TEXT_SCRATCH_SIZE];
extern u8 x3_gPacketListScratch[PACKET_LIST_SCRATCH_SIZE];

/* The text step the message system advances once per frame, and its helpers. */
void x3_textStepCounterAdvance(void);
void x3_textStepInitDefaults(TextStep *textStep);
void x3_textStepUpdateActiveRow(TextStep *textStep);
void x3_stepStateResetToPending(TextStep *textStep);
void x3_stepStateSetup(TextStep *textStep, char *textSource, s32 requestedMode);
void x3_stepStateSetOrigin(TextStep *textStep, f32 x, f32 y);
void x3_stepStateSetRectFixed(TextStep *textStep, f32 left, f32 top, f32 right, f32 bottom);
void x3_stepStateFetchOffset(f32 *offsetX, f32 *offsetY, TextStep *textStep);
void x3_stepStateSetAuxValue(TextStep *textStep, s32 auxValue);
void x3_stepStateSetOffsetIfNonZero(TextStep *textStep, f32 x, f32 y);
void x3_stepStateResetWindow(TextStep *textStep);
void x3_stepStateSyncWindow(TextStep *textStep);
void x3_stepStateAdvanceText(TextStep *textStep, s32 advance);
void x3_blendStateSetModeFlag(TextStep *textStep, s32 blendMode);
void x3_textStepBeginClose(TextStep *textStep, s32 blendMode);
void x3_textStepStartPageChange(TextStep *textStep, s32 requestedStepIndex);
void x3_textStepUpdateFrame(TextStep *textStep);
void x3_textStepDrawIfVisible(TextStep *textStep);
f32 x3_textStepAdvanceRate(TextStep *textStep);
void x3_textStepSetVisibility(TextStep *textStep, f32 visibility);
void x3_textStepSetColourText(TextStep *textStep, s32 fontColour);
void x3_textStepSetColourBox(TextStep *textStep, s32 boxColour);
void x3_textStepSetSortKey(TextStep *textStep, f32 sortKey);
void x3_textStepSetPosition(TextStep *textStep, const Vector4 *position);
void x3_textStepSetHoldFrames(TextStep *textStep, s32 holdFrames);
void x3_balloonSetRectFromPoint(TextStep *balloon, const Vector4 *anchor, const f32 *planeOffset);
s32 x3_textStepMeasureRect(f32 *rectOut, char *windowStart, char *cursor, char *extraTextEnd, TextStep *textStep);
void x3_textStepStateUpdate(TextStep *textStep);

/* PORT: sub-frame interpolation of TextStep animation timers for high-FPS draw runs. */
void x3_textStepShowReset(void);
void x3_textStepShowBegin(TextStep *step, f32 r);
void x3_textStepShowEnd(void);
f32 x3_textStepShownFlashFrame(const TextStep *step);

#endif /* INCLUDE_MAIN_TEXTSTEP_H */
