#include "common.h"
#include "shared.h"
#include "main/sefEffectRuntime.h"
#include "main/textStepState.h"
#include "gs.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

typedef unsigned char u8;

typedef signed char s8;

typedef int s32;

typedef float f32;

typedef unsigned int u32;

extern u8 x3_gTextStepCounter;
extern f32 x3_gWindowParams[];
extern s32 x3_gTextLabelBox[8];
extern u8 x3_gTextLineBuffer[16];

/* Text step object (a message window or balloon). textStepSetRows takes the same object. Offsets are the engine's. */
typedef struct TextStep {
    s32 statusBits; /* +0x00: status bits (0x8 stopped at a page end, 0x10 started, 0x80 hold, 0x800 text pending) */
    s32 unk_04;     /* +0x04: cleared by stepStateResetToPending */
    u8 unk_08[0x10 - 0x08];
    f32 offsetX; /* +0x10: added to rectX0 for rectX1 */
    f32 offsetY; /* +0x14: added to rectY0 for rectY1 */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;       /* +0x20 */
    f32 rectTop;        /* +0x24 */
    f32 rectRight;      /* +0x28 */
    f32 rectBottom;     /* +0x2C */
    f32 sortKey;        /* +0x30: sort key of the draw list, largest first */
    f32 visibility;     /* +0x34: 0 to 1, a window at 0 is not drawn */
    f32 openTimer;      /* +0x38: open timer, 1.0 when open; multiplies visibility in textStepDrawPath */
    s32 colourText;     /* +0x3C: first colour word, font colour of the window */
    s32 colourBox;      /* +0x40: second colour word, box colour */
    s32 textFlags;      /* +0x44: bit 0: balloon (clear: screen window) */
    s32 nameText;       /* +0x48: pointer to the speaker name, 0 when none */
    s8 *textStart;      /* +0x4C: text start pointer */
    s8 *windowStart;    /* +0x50 */
    s8 *cursor;         /* +0x54 */
    s8 *windowEnd;      /* +0x58 */
    s32 auxValue;       /* +0x5C */
    u8 packetBuffer[3]; /* +0x60: buffer passed to packetSpanUpdate */
    u8 stopped;         /* +0x63: stop flag set by <f> */
    u8 requestedRows;   /* +0x64: rows asked by <l> */
    u8 text[0x3B];      /* +0x65 */
    s32 changeProgress; /* +0xA0: page change progress */
    u8 rowsPerPage;     /* +0xA4: rows per page */
    u8 unk_A5;
    u8 holdFrames;   /* +0xA6: minimum display time in frames */
    u8 heightDelta;  /* +0xA7: height difference of a row change */
    s8 printOffsetX; /* +0xA8 */
    s8 printOffsetY; /* +0xA9 */
} TextStep;

void x3_buttonPictureAppendGifPackets(union GifRecord *gifPackets, s32 *gifPacketCount, struct TextTagOwner *owner);
void x3_textStepBeginOpening();
void x3_keywordLabelRelease();
void x3_textStepUpdateActiveRow(TextStep *textStep);
void x3_nameplateDraw();
void x3_textSetBalloonMode(s32 mode);
void x3_textSetInactiveTint();
void x3_nameplateSetInactive();
void x3_nameplateSetActive();
void x3_scratchBatchRunCallbacks();
void x3_balloonBatchAppendHeader();
void x3_textGsQueueTexReset();
struct TextPacketEntry;
void x3_textPacketListProcess(struct TextPacketEntry *packetEntry, TextStep *textStep);
void x3_packetBufferSetCurrent(s32 key);
s8 *x3_packetSpanUpdate(s8 *cursor, s8 *windowEnd, void *buffer, s32 advance);
s32 x3_scratchBatchQueueCallback();
s32 x3_xglFontGetStringWidth();
s32 x3_xglFontPrint();
void x3_buttonPictureClearWindow(void *key);
void x3_textStepBeginClosing(TextStep *textStep);
void x3_textStepSetRows(TextStep *textStep, s32 index);
void x3_messageParamsSet(s32 mode, f32 x, f32 y);

/* Advances gTextStepCounter by one. */
void x3_textStepCounterAdvance(void) {
    x3_gTextStepCounter += 1;
}

extern const u8 x3_gTextDefaults;

typedef struct ByteCell {
    u8 value;
} ByteCell;

/* Resets a text step to its defaults: flags, rect, scales and print offsets, then sets the active row. */
void x3_textStepInitDefaults(TextStep *textStep) {
    memset(textStep, 0, 176);
    textStep->unk_04 = 1;
    textStep->statusBits |= 1;
    textStep->offsetX = 488.0f;
    textStep->offsetY = 93.0f;
    textStep->rectLeft = 11.0f;
    textStep->rectTop = 340.0f;
    textStep->rectRight = 499.0f;
    textStep->rectBottom = 433.0f;
    textStep->colourText = 0x6e2f2f2f;
    textStep->colourBox = 0x786c6448;
    textStep->visibility = 1.0f;
    textStep->sortKey = 0.0f;
    /* kept: a plain read of gTextDefaults does not match the byte view */
    textStep->packetBuffer[2] = ((const ByteCell *)&x3_gTextDefaults)->value;
    textStep->openTimer = 1.0f;
    textStep->printOffsetX = 16;
    textStep->printOffsetY = 6;
    x3_textStepUpdateActiveRow(textStep);
}

extern f32 x3_gTextRowScale;

/* Sets rowsPerPage from the vertical position: (offsetY - 2 * printOffsetY + 0.1) / 27; a balloon with a name subtracts
 * 25 first. */
void x3_textStepUpdateActiveRow(TextStep *textStep) {
    f32 stepRow;

    if (textStep->textFlags & 1) {
        if (textStep->nameText != 0) {
            stepRow = ((textStep->offsetY - (textStep->printOffsetY * 2)) - 25.0f + 0.1f) * x3_gTextRowScale;
            textStep->rowsPerPage = stepRow;
            return;
        }
    }
    stepRow = ((textStep->offsetY - (textStep->printOffsetY * 2)) + 0.1f) * x3_gTextRowScale;
    textStep->rowsPerPage = stepRow;
}

/* Releases the owner, clears the tag key and unk_04, and marks the step text pending (status bit 0x800, bit 0x1
 * cleared). */
void x3_stepStateResetToPending(TextStep *textStep) {
    x3_keywordLabelRelease();
    x3_buttonPictureClearWindow(textStep);
    textStep->unk_04 = 0;
    textStep->statusBits = (textStep->statusBits & ~1) | 0x800;
}

s8 *x3_textSkipBracketGroup();
s32 x3_textSkipOpenBracket();
void x3_stepStateResetWindow(TextStep *textStep);
void x3_textStepSetColourText(TextStep *textStep, s32 fontColour);
void x3_textStepSetColourBox(TextStep *textStep, s32 boxColour);
void x3_textStepBindTags();
void x3_textStepLayout(TextStep *textStep, s32 mode);
void x3_textStepPeekMode();
void x3_textSetBalloonMode();
s8 *x3_textSkipNewlines(s8 *windowStart, s8 index);

/* Sets the draw mode and both tags from textFlags bit 0, stores the text start and the name pointer, resolves the mode
 * and lays the step out. */
void x3_stepStateSetup(TextStep *textStep, s32 textSource, s32 requestedMode) {
    u8 resolvedMode;
    s8 *textStart;
    s32 nameText;

    resolvedMode = requestedMode;
    if (textStep->textFlags & 1) {
        x3_textSetBalloonMode(1);
        x3_textStepSetColourText(textStep, 0x6E3E3030);
        x3_textStepSetColourBox(textStep, 0x6E3E3030);
    } else {
        x3_textSetBalloonMode(0);
        x3_textStepSetColourText(textStep, 0x6E2F2F2F);
        x3_textStepSetColourBox(textStep, 0x786C6448);
    }
    textStart = x3_textSkipBracketGroup(textSource);
    textStep->textStart = textStart;
    nameText = x3_textSkipOpenBracket(textSource);
    textStep->nameText = nameText;
    if (resolvedMode == 0) {
        x3_textStepPeekMode(&resolvedMode, textStep, textStep->textStart);
    }
    x3_textStepLayout(textStep, resolvedMode);
    x3_textStepBindTags(textStep, textStep->textStart);
    x3_textStepUpdateActiveRow(textStep);
    x3_stepStateResetWindow(textStep);
}

void x3_stepStateUpdateWindowEnd(TextStep *textStep);

/* Sets windowEnd from windowStart and rowsPerPage through textSkipNewlines, when windowStart is set. */
void x3_stepStateUpdateWindowEnd(TextStep *textStep) {
    s8 *windowStart;

    windowStart = textStep->windowStart;
    if (windowStart != 0) {
        textStep->windowEnd = x3_textSkipNewlines(windowStart, textStep->rowsPerPage);
    }
}

/* Sets the top-left corner to (x, y) and the bottom-right corner to (x + offsetX, y + offsetY). */
void x3_stepStateSetOrigin(TextStep *textStep, f32 x, f32 y) {
    textStep->rectLeft = x;
    textStep->rectTop = y;
    textStep->rectRight = x + textStep->offsetX;
    textStep->rectBottom = y + textStep->offsetY;
}

/* Sets the four rect edges from the arguments, each converted with * 0x10 and the 0x7000 / 0x7200 base. */
void x3_stepStateSetRectFixed(TextStep *textStep, f32 left, f32 top, f32 right, f32 bottom) {
    textStep->rectLeft = ((s32)left * 0x10) + 0x7000;
    textStep->rectTop = ((s32)top * 0x10) + 0x7200;
    textStep->rectRight = ((s32)right * 0x10) + 0x7000;
    textStep->rectBottom = ((s32)bottom * 0x10) + 0x7200;
}

typedef struct PairSnapshot {
    u8 bytes[8];
} PairSnapshot;

typedef struct VectorSnapshot {
    u8 bytes[16];
} VectorSnapshot;

typedef struct Vec2f {
    f32 x;
    f32 y;
} Vec2f;

typedef struct BalloonRectView {
    u8 unk_00[0x20];
    f32 rectLeft;
    f32 rectTop;
    f32 rectRight;
    f32 rectBottom;
    u8 unk_30[0x70 - 0x30];
    VectorSnapshot vectorSnapshot;
    PairSnapshot pairSnapshot;
} BalloonRectView;

void x3_xglStudioCameraPlaneOffset(void *out, f32 x, f32 y);
void x3_xglStudioSetActiveCameraMatrices(void);
s32 x3_xglProjectPointToGsScreen(f32 *x, f32 *y, void *v);

/* Copies the scene point and the plane size into the balloon record, then fills its two screen rects. */
void x3_balloonSetRectFromPoint(BalloonRectView *balloonRect, VectorSnapshot *vectorSource, Vec2f *planePosition) {
    VectorSnapshot planeOffset;
    VectorSnapshot summedVector;
    VectorSnapshot *summedOut;
    union {
        Vec2f v;
    } *planePositionView;

    /* kept: 8-byte struct copy of the pair */
    balloonRect->pairSnapshot = *(PairSnapshot *)planePosition;
    balloonRect->vectorSnapshot = *vectorSource;
    /* kept: the union view with the void cast; a plain Vec2f field read does not match */
    planePositionView = (void *)planePosition;
    x3_xglStudioCameraPlaneOffset(&planeOffset, planePositionView->v.x, -planePositionView->v.y);
    summedOut = &summedVector;
    __asm__ __volatile__("lqc2 $vf20, 0(%2)\n\tlqc2 $vf21, 0(%3)\n\tvadd.xyzw $vf20, $vf20, $vf21\n\tsqc2 $vf20, 0(%1)"
                         : "=m"(*summedOut)
                         : "r"(summedOut), "r"(vectorSource), "r"(&planeOffset)
                         : "memory");
    x3_xglStudioSetActiveCameraMatrices();
    x3_xglProjectPointToGsScreen(&balloonRect->rectLeft, &balloonRect->rectTop, vectorSource);
    x3_xglProjectPointToGsScreen(&balloonRect->rectRight, &balloonRect->rectBottom, &summedVector);
}

/* Returns the step offsets, scaled by 0.8888 on the balloon path (textFlags bit 0). */
void x3_textStepGetScaledOffset(f32 *offsetX, f32 *offsetY, TextStep *textStep) {
    if (!(textStep->textFlags & 1)) {
        *offsetX = textStep->offsetX;
        *offsetY = textStep->offsetY;
    } else {
        *offsetX = textStep->offsetX * 0.8888f;
        *offsetY = textStep->offsetY * 0.8888f;
    }
}

/* Sets offsetX and offsetY, each only when its argument is not zero. */
void x3_stepStateSetOffsetIfNonZero(TextStep *textStep, f32 x, f32 y) {
    if (x != 0.0f) {
        textStep->offsetX = x;
    }
    if (y != 0.0f) {
        textStep->offsetY = y;
    }
}

/* Points windowStart and cursor at textStart, then updates windowEnd. */
void x3_stepStateResetWindow(TextStep *textStep) {
    s8 *textStart;

    textStart = textStep->textStart;
    textStep->windowStart = textStart;
    textStep->cursor = textStart;
    x3_stepStateUpdateWindowEnd(textStep);
}

/* Sets status bit 0x20 (blendMode 1) or 0x40 (blendMode 2) in *statusBits, after textStepBeginOpening. */
void x3_blendStateSetModeFlag(s32 *statusBits, s32 blendMode) {
    x3_textStepBeginOpening();
    if (blendMode == 1) {
        *statusBits = *statusBits | 0x20;
    } else if (blendMode == 2) {
        *statusBits = *statusBits | 0x40;
    }
}

/* Releases the owner, clears the tag key and reinitialises the step with textStepBeginClosing, then sets status bit
 * 0x20 (blendMode 1) or 0x40 (blendMode 2). */
void x3_textStepBeginClose(TextStep *textStep, s32 blendMode) {
    x3_keywordLabelRelease();
    x3_buttonPictureClearWindow(textStep);
    x3_textStepBeginClosing(textStep);
    if (blendMode == 1) {
        textStep->statusBits = textStep->statusBits | 0x20;
    } else if (blendMode == 2) {
        textStep->statusBits = textStep->statusBits | 0x40;
    }
}

/* Sets status bit 0x10 (started) and clears changeProgress; a non-zero requestedStepIndex is also applied with
 * textStepSetRows. */
void x3_textStepStartPageChange(TextStep *textStep, s32 requestedStepIndex) {
    s32 nextStatusBits;

    nextStatusBits = textStep->statusBits | 0x10;
    textStep->changeProgress = 0;
    textStep->statusBits = nextStatusBits;
    if (requestedStepIndex != 0) {
        x3_textStepSetRows(textStep, requestedStepIndex);
    }
}

void x3_textStepStateUpdate(TextTag *tag);
void x3_drawListInsert(s32 *drawObject);

/* Per-frame update of an active step: runs the draw mode and textStepStateUpdate unless game loop flag 0x4000 is set,
 * then drawListInsert while the step stays active. */
void x3_textStepUpdateFrame(TextStep *textStep) {
    if (textStep->statusBits & 1) {
        if (!(x3_gGameLoopRuntimeStorage.flags & 0x4000)) {
            if (textStep->textFlags & 1) {
                x3_textSetBalloonMode(1);
            } else {
                x3_textSetBalloonMode(0);
            }
            /* the original call passes a TextStep */
            x3_textStepStateUpdate((TextTag *)textStep);
        }
        if (textStep->statusBits & 1) {
            x3_drawListInsert((s32 *)textStep);
        }
    }
}

void x3_stepStateDraw(TextStep *textStep);

/* Draws the step when its scales are positive and its rect lies on screen (balloon or screen window bounds). */
void x3_textStepDrawIfVisible(TextStep *textStep) {
    if (textStep->textFlags & 1) {
        x3_textSetBalloonMode(1);
    } else {
        x3_textSetBalloonMode(0);
    }
    if (textStep->visibility <= 0.0f) {
        return;
    }
    if (textStep->rectRight <= textStep->rectLeft) {
        return;
    }
    if (textStep->rectBottom <= textStep->rectTop) {
        return;
    }
    if (textStep->textFlags & 1) {
        if (textStep->rectRight < 28672.0f) {
            return;
        }
        if (36864.0f <= textStep->rectLeft) {
            return;
        }
        if (textStep->rectBottom < 29184.0f) {
            return;
        }
        if (36352.0f <= textStep->rectTop) {
            return;
        }
    } else {
        if (textStep->rectRight < 0.0f) {
            return;
        }
        if (512.0f <= textStep->rectLeft) {
            return;
        }
        if (textStep->rectBottom < 0.0f) {
            return;
        }
        if (448.0f <= textStep->rectTop) {
            return;
        }
    }
    x3_stepStateDraw(textStep);
}

typedef union GsQueueSlot {
    struct {
        u64 value;
        u64 reg;
    } regWrite;
    u64 words[2];
} GsQueueSlot;

void x3_pageCursorDraw(GsQueueSlot *queue, s32 *count, void *a2, s32 flag);

/* Queues a GS TEX1_1 register write, then calls pageCursorDraw with the frame bit of gTextStepCounter. */
void x3_textGsQueueTexReset(GsQueueSlot *gsQueue, s32 *queueCount, void *drawArg) {
    s32 frameBit;

    frameBit = x3_gTextStepCounter & 8;
    gsQueue[*queueCount].words[1] = GS_TEX1_1;
    gsQueue[*queueCount].words[0] = 0;
    *queueCount += 1;
    x3_pageCursorDraw(gsQueue, queueCount, drawArg, frameBit);
}

/* Scratch batch callback: appends the GIF packets of the text tag owner (buttonPictureAppendGifPackets). */
void x3_textFlushCallback(void) {
    /* the original call passes no arguments */
    ((void (*)(void))x3_buttonPictureAppendGifPackets)();
}

/* Per-frame advance of a text step: 0.066 when statusBits 0x40 is set, 0.1 on the balloon path or by default, 0.0166
 * when textFlags 0x40 is set. */
f32 x3_textStepAdvanceRate(TextStep *textStep) {
    if (textStep->statusBits & 0x40) {
        return 0.066f;
    }
    if (textStep->textFlags & 1) {
        return 0.1f;
    }
    if (textStep->textFlags & 0x40) {
        return 0.0166f;
    }
    return 0.1f;
}

/* Releases the owner, clears the tag key, moves windowStart to windowEnd and updates windowEnd. */
void x3_stepStateSyncWindow(TextStep *textStep) {
    x3_keywordLabelRelease();
    x3_buttonPictureClearWindow(textStep);
    textStep->windowStart = textStep->windowEnd;
    x3_stepStateUpdateWindowEnd(textStep);
}

void x3_textStepBeginClose(TextStep *textStep, s32 blendMode);

/* Resets the blend state with mode 0 when holdFrames is zero. */
void x3_textStepCloseWhenHeld(TextStep *textStep) {
    if (textStep->holdFrames == 0) {
        x3_textStepBeginClose(textStep, 0);
    }
}

/* Advances the cursor through the scratch packet buffer, restarts the step when a different row count is requested,
 * sets status bit 0x8 and processes the packet list while the scratchpad flag is set. */
void x3_stepStateAdvanceText(TextStep *textStep, s32 advance) {
    x3_packetBufferSetCurrent(0x70003000);
    textStep->cursor = x3_packetSpanUpdate(textStep->cursor, textStep->windowEnd, textStep->packetBuffer, advance);
    x3_packetBufferSetCurrent(0);
    if ((textStep->requestedRows != 0) && (textStep->rowsPerPage != textStep->requestedRows)) {
        x3_textStepStartPageChange(textStep, textStep->requestedRows);
        x3_textStepUpdateActiveRow(textStep);
        x3_stepStateUpdateWindowEnd(textStep);
    }
    if (textStep->stopped != 0) {
        textStep->statusBits |= 8;
    }
    if (SEF_SCRATCHPAD(s8, 0x3000) != 0) {
        x3_textPacketListProcess((struct TextPacketEntry *)0x70003000, textStep);
    }
}

struct TextStepCursor;
s32 x3_textStepMeasureLine(f32 *rectOut, s8 *textStart, s8 *textEnd, s8 *extraTextEnd, struct TextStepCursor *cursor);
s32 x3_textStepMeasureRect(f32 *rectOut, s8 *windowStart, s8 *cursor, s32 extra, TextStep *textStep);

/* Measures the text rect with textStepMeasureLine and adds the print offsets to it. */
s32 x3_textStepMeasureRect(f32 *rectOut, s8 *windowStart, s8 *cursor, s32 extraTextEnd, TextStep *textStep) {
    if (x3_textStepMeasureLine(rectOut, windowStart, cursor, extraTextEnd, (struct TextStepCursor *)textStep)) {
        rectOut[0] = rectOut[0] + textStep->printOffsetX;
        rectOut[1] = rectOut[1] + textStep->printOffsetY;
        rectOut[2] = rectOut[2] + textStep->printOffsetX;
        rectOut[3] = rectOut[3] + textStep->printOffsetY;
        return 1;
    }
    return 0;
}

/* Returns the step offsetX and offsetY through the two output pointers. */
void x3_stepStateFetchOffset(f32 *offsetX, f32 *offsetY, TextStep *textStep) {
    *offsetX = textStep->offsetX;
    *offsetY = textStep->offsetY;
}

/* Stores auxValue. */
void x3_stepStateSetAuxValue(TextStep *textStep, s32 auxValue) {
    textStep->auxValue = auxValue;
}

/* Stores the visibility, 0 to 1 (a window at 0 is not drawn). */
void x3_textStepSetVisibility(TextStep *textStep, f32 visibility) {
    textStep->visibility = visibility;
}

/* Stores the colour word of the font (colourText). */
void x3_textStepSetColourText(TextStep *textStep, s32 fontColour) {
    textStep->colourText = fontColour;
}

/* Stores the colour word of the window box (colourBox). */
void x3_textStepSetColourBox(TextStep *textStep, s32 boxColour) {
    textStep->colourBox = boxColour;
}

/* Stores the sort key of the draw list (balloons store their camera distance). */
void x3_textStepSetSortKey(TextStep *textStep, f32 sortKey) {
    textStep->sortKey = sortKey;
}

typedef union VectorWords {
    Vector4 vector;
    s32 words[4];
} VectorWords;

/* Same object as TextStep, with a 16-byte position at 0x90 where TextStep has the text tail:
   kept apart: the position and the text tail overlap at 0x90. */
typedef struct TextStepWithPosition {
    s32 statusBits; /* +0x00: status bits (0x8 dirty, 0x10 started, 0x80 hold, 0x800 text pending) */
    s32 unk_04;     /* +0x04: cleared by stepStateResetToPending */
    u8 unk_08[0x10 - 0x08];
    f32 offsetX; /* +0x10: added to rectX0 for rectX1 */
    f32 offsetY; /* +0x14: added to rectY0 for rectY1 */
    u8 unk_18[0x20 - 0x18];
    f32 rectLeft;   /* +0x20 */
    f32 rectTop;    /* +0x24 */
    f32 rectRight;  /* +0x28 */
    f32 rectBottom; /* +0x2C */
    f32 sortKey;    /* +0x30 */
    f32 visibility; /* +0x34 */
    f32 openTimer;
    s32 colourText;       /* +0x3C */
    s32 colourBox;        /* +0x40 */
    s32 textFlags;        /* +0x44: bit 0: balloon (clear: screen window) */
    s32 nameText;         /* +0x48 */
    s8 *textStart;        /* +0x4C: text start pointer */
    s8 *windowStart;      /* +0x50 */
    s8 *cursor;           /* +0x54 */
    s8 *windowEnd;        /* +0x58 */
    s32 auxValue;         /* +0x5C */
    u8 packetBuffer[3];   /* +0x60: buffer passed to packetSpanUpdate */
    u8 stopped;           /* +0x63 */
    u8 requestedRows;     /* +0x64 */
    u8 text[0x2B];        /* +0x65 */
    VectorWords position; /* +0x90 */
    s32 changeProgress;   /* +0xA0 */
    u8 rowsPerPage;       /* +0xA4: current step index */
    u8 unk_A5;
    u8 holdFrames; /* +0xA6 */
    u8 heightDelta;
    s8 printOffsetX; /* +0xA8 */
    s8 printOffsetY; /* +0xA9 */
} TextStepWithPosition;

/* Stores the position in a TextStepWithPosition and sets textFlags bit 5. */
void x3_textStepSetPosition(TextStepWithPosition *textStep, Vector4 *position) {
    textStep->position.vector = *position;
    textStep->textFlags |= 0x20;
}

/* Stores holdFrames (minimum display time) and sets status bit 0x80. */
void x3_textStepSetHoldFrames(TextStep *textStep, s8 holdFrames) {
    textStep->holdFrames = holdFrames;
    textStep->statusBits |= 0x80;
}

extern char x3_gTextMarkerChars[];
s8 *stringFindSubstring(s8 *text, char *accept);
void x3_keywordLabelBind();

/* Binds every marker character of the text (the set in gTextMarkerChars) to the step through keywordLabelBind. */
void x3_textStepBindTags(TextStepWithPosition *textStep, s8 *text) {
    while (*text != 0) {
        text = stringFindSubstring(text, x3_gTextMarkerChars);
        if (text == 0) {
            break;
        }
        x3_keywordLabelBind(textStep, text);
        text++;
    }
}

/* gTextDefaults: the default text speed read by textStepInitDefaults, then the minigame flag (set by
 * messageSystemBegin; a balloon outside the minigame shows at most two rows). */
typedef struct TextDefaultsBlock {
    u8 textSpeed;
    u8 minigame;
} TextDefaultsBlock;

void x3_textMeasureLines(f32 *offsetX, f32 *offsetY, s8 *textStart);
s32 x3_textLineWidth(void *text);
s32 textFindCharOrEnd(s32, s32);

/* Lays out one text step: its print offsets, the name width when the step has a name, and the rectangle.
 * explicitRow 0 keeps the row from the text flags; any other value is the row itself. */
void x3_textStepLayout(TextStep *textStep, s32 explicitRow) {
    s8 *labelText;
    s32 closeBracket;
    s32 width;
    s32 flags;

    if (textStep->textFlags & 1) {
        textStep->printOffsetX = 16;
        textStep->printOffsetY = 8;
    } else {
        textStep->printOffsetX = 16;
        textStep->printOffsetY = 6;
    }
    x3_textMeasureLines(&textStep->offsetX, &textStep->offsetY, textStep->textStart);
    if (textStep->textFlags & 1) {
        labelText = (s8 *)textStep->nameText;
        if (labelText != 0) {
            closeBracket = textFindCharOrEnd((s32)labelText, ']');
            *(s8 *)closeBracket = 0;
            width = x3_textLineWidth((s8 *)textStep->nameText);
            *(s8 *)closeBracket = ']';
            if (textStep->offsetX < (f32)width) {
                textStep->offsetX = (f32)width;
            }
        }
    }
    textStep->offsetX = textStep->offsetX + (f32)(textStep->printOffsetX * 2);
    flags = textStep->textFlags;
    if (explicitRow == 0) {
        if (flags & 1) {
            if (((TextDefaultsBlock *)&x3_gTextDefaults)->minigame == 0 && 2.0f < textStep->offsetY) {
                textStep->offsetY = 2.0f;
            }
        } else if ((flags & 0xc0) == 0) {
            textStep->offsetY = 3.0f;
        }
    } else {
        textStep->offsetY = (f32)explicitRow;
    }
    textStep->offsetY = textStep->offsetY * 27.0f + (f32)(textStep->printOffsetY * 2);
    if (flags & 0x100) {
        textStep->offsetX = textStep->offsetX + 11.0f;
    }
    if ((textStep->textFlags & 1) && textStep->nameText != 0) {
        textStep->offsetY = textStep->offsetY + 25.0f;
    }
    if ((flags & 0xc1) == 0) {
        textStep->rectTop = 433.0f - textStep->offsetY;
    }
    textStep->rectRight = textStep->rectLeft + textStep->offsetX;
    textStep->rectBottom = textStep->rectTop + textStep->offsetY;
}

typedef struct PacketSpanBuffer {
    u8 unk00[2];
    u8 windowMode;
    u8 unk03;
    u8 unk04;
    u8 windowBytes[7];
} PacketSpanBuffer;

/* Scans the packet span of the text without keeping it: the requested rows replace the mode. */
void x3_textStepPeekMode(u8 *resolvedMode, TextStepWithPosition *textStep, s8 *textStart) {
    PacketSpanBuffer savedSpan;
    PacketSpanBuffer *packetSpan;
    s8 *windowEnd;

    /* kept: explicit span view of the u8 packetBuffer field */
    packetSpan = (PacketSpanBuffer *)textStep->packetBuffer;
    windowEnd = textFindCharOrEnd(textStart, 0);
    savedSpan = *packetSpan;
    x3_packetSpanUpdate(textStart, windowEnd, packetSpan, 0);
    if (textStep->requestedRows != 0) {
        *resolvedMode = textStep->requestedRows;
    }
    *packetSpan = savedSpan;
}

void x3_balloonQueueDraw(TextStep *textStep);
s32 x3_textFindLineBreak(TextStep *textStep);
void x3_stepStateQueueFlush(TextStep *textStep);
void x3_stepStateLayoutText(TextStep *textStep);
void x3_stepStateDrawText(TextStep *textStep);
void x3_textStepDrawPath(TextStepWithPosition *textStep);
void x3_messageParamsSet(s32, f32, f32);

/* Draws the step: the balloon path (textFlags bit 0) queues the balloon draw (balloonQueueDraw), the screen window path
 * calls textStepDrawPath; then the text is laid out and queued unless its status bits say it is done, and the scratch
 * batch callbacks run. */
void x3_stepStateDraw(TextStep *textStep) {
    s32 textFlags;

    textFlags = textStep->textFlags;
    if (textFlags & 1) {
        if (!(textFlags & 2)) {
            x3_messageParamsSet(0, 0.0f, 0.0f);
        } else {
            x3_messageParamsSet(1, 0.0f, 0.0f);
        }
        x3_balloonQueueDraw(textStep);
    } else {
        x3_messageParamsSet(0, textStep->rectLeft, textStep->rectTop);
        x3_textStepDrawPath(textStep);
    }
    if (textStep->textFlags & 1) {
        if (!(textStep->statusBits & 0x16)) {
            x3_stepStateLayoutText(textStep);
            x3_textFindLineBreak(textStep);
            x3_stepStateQueueFlush(textStep);
        }
    } else if (!(textStep->statusBits & 6)) {
        x3_stepStateDrawText(textStep);
        if (!(textStep->statusBits & 0x10)) {
            x3_textFindLineBreak(textStep);
            x3_stepStateQueueFlush(textStep);
        }
    }
    x3_scratchBatchRunCallbacks();
}

/* Fade amount (openTimer * visibility) passed by address to fadeLayerPacketWrite. */
static f32 sTextFadeAmount;
void x3_dialogueBandDraw();
void x3_windowBoxDraw();
void x3_windowBoxAnimatedDraw();
void x3_fadeLayerPacketWrite();

/* Draws the step: the darkening fade layer for textFlags 0x40, the 0x80 path (windowBoxDraw / windowBoxAnimatedDraw),
 * or the default path. */
void x3_textStepDrawPath(TextStepWithPosition *textStep) {
    s32 holdFlag;

    if (textStep->textFlags & 0x40) {
        sTextFadeAmount = textStep->openTimer * textStep->visibility;
        x3_scratchBatchQueueCallback(x3_fadeLayerPacketWrite, &sTextFadeAmount);
        return;
    }
    holdFlag = textStep->textFlags & 0x80;
    if (holdFlag != 0) {
        if (textStep->statusBits & 6) {
            x3_windowBoxAnimatedDraw(textStep, holdFlag);
            return;
        }
        x3_windowBoxDraw(textStep, holdFlag);
        return;
    }
    x3_dialogueBandDraw(textStep);
}

/* Queues balloonBatchAppendHeader (the balloon draw) on the batch with the step as argument. */
void x3_balloonQueueDraw(TextStep *textStep) {
    x3_scratchBatchQueueCallback(x3_balloonBatchAppendHeader, textStep);
}

/* When textFlags 0x100 is set and the cursor has reached windowEnd (with 0x200, or status bits 0x108 set), backs the
 * cursor over a trailing \n escape, measures the line into gTextLineBuffer and queues textGsQueueTexReset. Returns the
 * queue result or the status value. */
s32 x3_textFindLineBreak(TextStep *textStep) {
    s32 textFlags;
    s32 lineBreakResult;
    s32 lineBreakStatus;
    s8 *windowEnd;
    s8 *textStart;
    s8 *candidate;
    s8 *cursor;

    textFlags = textStep->textFlags;
    lineBreakStatus = textFlags & 0x100;
    if ((lineBreakStatus != 0) && ((cursor = textStep->cursor, windowEnd = textStep->windowEnd,
                                    lineBreakStatus = cursor < windowEnd, lineBreakStatus == 0))) {
        if ((textFlags & 0x200) || ((lineBreakStatus = textStep->statusBits & 0x108, lineBreakStatus != 0))) {
            textStart = textStep->textStart;
            candidate = cursor - 2;
            if (((candidate >= textStart) && (candidate[0] == '\\')) && (cursor[-1] == 'n')) {
                for (;;) {
                    cursor = candidate;
                    candidate = cursor - 2;
                    if (candidate[0] == '\\') {
                        if (cursor[-1] == 'n') {
                            continue;
                        }
                    }
                    break;
                }
            }
            x3_textStepMeasureRect(x3_gTextLineBuffer, textStep->windowStart, cursor, 0, textStep);
            lineBreakResult = x3_scratchBatchQueueCallback(x3_textGsQueueTexReset, x3_gTextLineBuffer);
            lineBreakStatus = lineBreakResult;
        }
    }
    return lineBreakStatus;
}

void x3_textFlushCallback(void);

/* Queues textFlushCallback on the scratch batch with the step as argument. */
void x3_stepStateQueueFlush(TextStep *textStep) {
    x3_scratchBatchQueueCallback(x3_textFlushCallback, textStep);
}

void x3_keywordLabelsDraw(s8 *, s8 *);
s32 x3_balloonPrintText(s32, s32);
void x3_textDrawPacket(s32, s8 *, s8 *, u8 *);
s32 x3_textDrawBracketTag(s32, s32);

/* Draws the text window through textDrawPacket, the name through textDrawBracketTag when the step has one, then the
 * header and the slot tags of the window. */
void x3_stepStateLayoutText(TextStep *textStep) {
    s32 labelOffset;

    labelOffset = 0;
    x3_textDrawPacket(0x70000000, textStep->windowStart, textStep->cursor, textStep->text);
    if (textStep->nameText != 0) {
        labelOffset = textFindCharOrEnd(0x70000000, 0) + 5;
        x3_textDrawBracketTag(labelOffset, textStep->nameText);
    }
    x3_balloonPrintText(0x70000000, labelOffset);
    x3_keywordLabelsDraw(textStep->windowStart, textStep->cursor);
}

/* Draws the name (with its plate unless textFlags 0x40 is set) and the step text at the print offsets; textFlags bit
 * 0x800 switches the inactive-speaker grey tint on and off around both. */
void x3_stepStateDrawText(TextStep *textStep) {
    s32 nameText;
    s32 textX;
    s32 textY;

    if (textStep->textFlags & 0x800) {
        x3_textSetInactiveTint(1);
        x3_scratchBatchQueueCallback(x3_nameplateSetInactive, 0);
    }
    nameText = textStep->nameText;
    if (nameText != 0) {
        x3_textDrawBracketTag(0x70000000, nameText);
        if (!(textStep->textFlags & 0x40)) {
            textX = x3_gTextLabelBox[0] + x3_xglFontGetStringWidth(0x70000000);
            textY = x3_gTextLabelBox[1] + 0x14;
            x3_gTextLabelBox[4] = textX;
            x3_gTextLabelBox[5] = textY;
            x3_scratchBatchQueueCallback(x3_nameplateDraw, x3_gTextLabelBox);
        }
        x3_xglFontPrint((s32)(x3_gWindowParams[0] + 25.0f), (s32)(x3_gWindowParams[1] + -16.0f), 0xFFFFFF, 0x70000000);
    }
    x3_textDrawPacket(0x70000000, textStep->windowStart, textStep->cursor, textStep->text);
    x3_xglFontPrint((s32)(textStep->printOffsetX + x3_gWindowParams[0]),
                 (s32)(textStep->printOffsetY + x3_gWindowParams[1] + 4.0f), 0xFFFFFF, 0x70000000);
    if (textStep->textFlags & 0x800) {
        x3_textSetInactiveTint(0);
        x3_scratchBatchQueueCallback(x3_nameplateSetActive, 0);
    }
}

s32 x3_gTextLabelBox[8] = {25, -11, 0, 0, 0, 0, 0, 0};

f32 x3_gTextRowScale = 0.0370370373f;

u8 x3_gTextStepCounter = 0;

char x3_gTextMarkerChars[] = "<k";

/* .sbss, autobss: the uninitialized data of this file, in address order. */
s32 x3_gNameplateInactive;
