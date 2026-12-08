#include "common.h"
#include "x3_symbols.h"
#include "main/messageControl.h"
#include "main/gameLoop.h"
#include "main/textStep.h"
#include "main/textStepMeasure.h"
#include "main/textStepRows.h"
#include "main/textStepState.h"
#include "gs.h"
#include "main/xgl_thread.h"
#include "x3_frame.h"
#include "x3_original_defect.h"
#include "zohar/zstep.h"

#include "main/textPacketWrite.h"
extern u8 x3_gTextStepCounter;
extern s32 x3_gTextLabelBox[8];
extern f32 x3_gTextLineBuffer[4];

/* The text work areas that the original kept in the scratchpad (0x70000000 and 0x70003000): the text packet that
 * textDrawPacket writes and the packet list that packetSpanUpdate fills. */
char x3_gTextScratch[TEXT_SCRATCH_SIZE];
u8 x3_gPacketListScratch[PACKET_LIST_SCRATCH_SIZE];

struct TextPacketEntry;

void x3_buttonPictureAppendGifPackets(TextStep *owner);
void x3_keywordLabelRelease(TextStep *owner);
void x3_nameplateDraw(const s32 *labelBox);

/* The queued call of the nameplate draw: the queue passes its argument untyped. */
static void nameplateDrawQueued(void *labelBox) {
    x3_nameplateDraw(labelBox);
}
void x3_nameplateSetInactive(void *unused);
void x3_nameplateSetActive(void *unused);
void x3_balloonBatchAppendHeader(void *textStep);
void x3_textPacketListProcess(struct TextPacketEntry *packetEntry, TextStep *textStep);
char *x3_packetSpanUpdate(char *cursor, char *windowEnd, TextReveal *reveal, s32 advance);
s32 x3_xglFontGetStringWidth(const char *text);
void x3_xglFontPrint(s32 x, s32 y, u32 colour, const char *text);
void x3_buttonPictureClearWindow(TextStep *textStep);

/* Advances gTextStepCounter by one. */
void x3_textStepCounterAdvance(void) {
    x3_gTextStepCounter += 1;
}

/* Resets a text step to its defaults: flags, rect, scales and print offsets, then sets the active row. */
void x3_textStepInitDefaults(TextStep *textStep) {
    memset(textStep, 0, sizeof(*textStep));
    textStep->drawKind = 1;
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
    textStep->reveal.speed = x3_gTextDefaults;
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
            textStep->rowsPerPage = zgs_console_to_uint(stepRow);
            return;
        }
    }
    stepRow = ((textStep->offsetY - (textStep->printOffsetY * 2)) + 0.1f) * x3_gTextRowScale;
    textStep->rowsPerPage = zgs_console_to_uint(stepRow);
}

/* Releases the owner, clears the draw kind and marks the step text pending (status bit 0x800, bit 0x1 cleared). */
void x3_stepStateResetToPending(TextStep *textStep) {
    x3_keywordLabelRelease(textStep);
    x3_buttonPictureClearWindow(textStep);
    textStep->drawKind = 0;
    textStep->statusBits = (textStep->statusBits & ~1) | 0x800;
}

char *x3_textSkipBracketGroup(char *text);
char *x3_textSkipOpenBracket(char *text);
void x3_textStepBindTags(TextStep *textStep, char *text);
void x3_textStepLayout(TextStep *textStep, s32 mode);
void x3_textStepPeekMode(u8 *resolvedMode, TextStep *textStep, char *textStart);

/* Sets the draw mode and both tags from textFlags bit 0, stores the text start and the name pointer, resolves the mode
 * and lays the step out. */
void x3_stepStateSetup(TextStep *textStep, char *textSource, s32 requestedMode) {
    u8 resolvedMode;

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
    textStep->textStart = x3_textSkipBracketGroup(textSource);
    textStep->nameText = x3_textSkipOpenBracket(textSource);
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
    char *windowStart;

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

void x3_xglStudioCameraPlaneOffset(Vector4 *out, f32 x, f32 y);
void x3_xglStudioSetActiveCameraMatrices(void);
s32 x3_xglProjectPointToGsScreen(f32 *x, f32 *y, const Vector4 *v);

/* Copies the scene point and the plane size into the balloon record, then fills its two screen rects. */
void x3_balloonSetRectFromPoint(TextStep *balloon, const Vector4 *anchor, const f32 *planeOffset) {
    Vector4 planeVector;
    Vector4 summedVector;

    balloon->planeOffset[0] = planeOffset[0];
    balloon->planeOffset[1] = planeOffset[1];
    balloon->anchor = *anchor;
    x3_xglStudioCameraPlaneOffset(&planeVector, planeOffset[0], -planeOffset[1]);
    /* The original added the two vectors with the vector unit, one add for each of the four lanes. */
    summedVector.x = anchor->x + planeVector.x;
    summedVector.y = anchor->y + planeVector.y;
    summedVector.z = anchor->z + planeVector.z;
    summedVector.w = anchor->w + planeVector.w;
    x3_xglStudioSetActiveCameraMatrices();
    x3_xglProjectPointToGsScreen(&balloon->rectLeft, &balloon->rectTop, anchor);
    x3_xglProjectPointToGsScreen(&balloon->rectRight, &balloon->rectBottom, &summedVector);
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
    char *textStart;

    textStart = textStep->textStart;
    textStep->windowStart = textStart;
    textStep->cursor = textStart;
    x3_stepStateUpdateWindowEnd(textStep);
}

/* Sets status bit 0x20 (blendMode 1) or 0x40 (blendMode 2), after textStepBeginOpening. */
void x3_blendStateSetModeFlag(TextStep *textStep, s32 blendMode) {
    x3_textStepBeginOpening(textStep);
    if (blendMode == 1) {
        textStep->statusBits = textStep->statusBits | 0x20;
    } else if (blendMode == 2) {
        textStep->statusBits = textStep->statusBits | 0x40;
    }
}

/* Releases the owner, clears the tag key and reinitialises the step with textStepBeginClosing, then sets status bit
 * 0x20 (blendMode 1) or 0x40 (blendMode 2). */
void x3_textStepBeginClose(TextStep *textStep, s32 blendMode) {
    x3_keywordLabelRelease(textStep);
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

/* PORT: sub-frame interpolation of TextStep animation timers (openTimer, changeProgress, flash
 * frameCount, visibility) between two logic frames. */
#define TEXT_STEP_SHOW_MAX 40

typedef struct TextStepShowEntry {
    TextStep *step;
    s32 textFlags;
    s32 beforeStatusBits;
    s32 afterStatusBits;
    f32 beforeOpenTimer;
    f32 afterOpenTimer;
    f32 beforeChangeProgress;
    f32 afterChangeProgress;
    s8 beforeFrameCount;
    s8 afterFrameCount;
    f32 beforeVisibility;
    f32 afterVisibility;
} TextStepShowEntry;

static TextStepShowEntry sTextStepShowCurr[TEXT_STEP_SHOW_MAX];
static TextStepShowEntry sTextStepShowPrev[TEXT_STEP_SHOW_MAX];
static s32 sTextStepShowCurrCount;
static s32 sTextStepShowPrevCount;
static uint64_t sTextStepShowLogic = ~(uint64_t)0;
static uint64_t sTextStepShowPrevLogic = ~(uint64_t)0;

static TextStep *sTextStepShowDrawing;
static s32 sTextStepShowActive;
static s32 sTextStepSavedStatusBits;
static f32 sTextStepSavedOpenTimer;
static f32 sTextStepSavedChangeProgress;
static f32 sTextStepSavedVisibility;
static f32 sTextStepShowFlashFrame;

void x3_textStepShowReset(void) {
    sTextStepShowCurrCount = 0;
    sTextStepShowPrevCount = 0;
    sTextStepShowLogic = ~(uint64_t)0;
    sTextStepShowPrevLogic = ~(uint64_t)0;
    sTextStepShowDrawing = 0;
    sTextStepShowActive = 0;
}

static void textStepShowRecord(uint64_t logic, TextStep *textStep, s32 beforeStatusBits, f32 beforeOpenTimer,
                               f32 beforeChangeProgress, s8 beforeFrameCount) {
    TextStepShowEntry *entry = 0;
    f32 beforeVisibility;
    s32 i;

    if (logic != sTextStepShowLogic) {
        if (sTextStepShowCurrCount > 0) {
            memcpy(sTextStepShowPrev, sTextStepShowCurr, (size_t)sTextStepShowCurrCount * sizeof(TextStepShowEntry));
        }
        sTextStepShowPrevCount = sTextStepShowCurrCount;
        sTextStepShowPrevLogic = sTextStepShowLogic;
        sTextStepShowCurrCount = 0;
        sTextStepShowLogic = logic;
    }
    for (i = 0; i < sTextStepShowCurrCount; i++) {
        if (sTextStepShowCurr[i].step == textStep) {
            entry = &sTextStepShowCurr[i];
            entry->textFlags = textStep->textFlags;
            entry->afterStatusBits = textStep->statusBits;
            entry->afterOpenTimer = textStep->openTimer;
            entry->afterChangeProgress = textStep->changeProgress;
            entry->afterFrameCount = textStep->frameCount;
            entry->afterVisibility = textStep->visibility;
            return;
        }
    }
    if (sTextStepShowCurrCount >= TEXT_STEP_SHOW_MAX) {
        return;
    }
    beforeVisibility = textStep->visibility;
    if (sTextStepShowPrevLogic != ~(uint64_t)0 && sTextStepShowPrevLogic + 1 == logic) {
        for (i = 0; i < sTextStepShowPrevCount; i++) {
            if (sTextStepShowPrev[i].step == textStep && sTextStepShowPrev[i].textFlags == textStep->textFlags) {
                beforeVisibility = sTextStepShowPrev[i].afterVisibility;
                break;
            }
        }
    }
    entry = &sTextStepShowCurr[sTextStepShowCurrCount++];
    entry->step = textStep;
    entry->textFlags = textStep->textFlags;
    entry->beforeStatusBits = beforeStatusBits;
    entry->afterStatusBits = textStep->statusBits;
    entry->beforeOpenTimer = beforeOpenTimer;
    entry->afterOpenTimer = textStep->openTimer;
    entry->beforeChangeProgress = beforeChangeProgress;
    entry->afterChangeProgress = textStep->changeProgress;
    entry->beforeFrameCount = beforeFrameCount;
    entry->afterFrameCount = textStep->frameCount;
    entry->beforeVisibility = beforeVisibility;
    entry->afterVisibility = textStep->visibility;
}

void x3_textStepShowBegin(TextStep *step, f32 r) {
    const TextStepShowEntry *entry = 0;
    s32 shownStatusBits;
    s32 i;

    sTextStepShowDrawing = 0;
    sTextStepShowActive = 0;
    if (!zstep_active() || r >= 1.0f || step == 0 || sTextStepShowLogic != x3_xglStepPictureLogicFrame()) {
        return;
    }
    for (i = 0; i < sTextStepShowCurrCount; i++) {
        if (sTextStepShowCurr[i].step == step) {
            entry = &sTextStepShowCurr[i];
            break;
        }
    }
    if (entry == 0) {
        return;
    }
    sTextStepSavedStatusBits = step->statusBits;
    sTextStepSavedOpenTimer = step->openTimer;
    sTextStepSavedChangeProgress = step->changeProgress;
    sTextStepSavedVisibility = step->visibility;
    sTextStepShowDrawing = step;
    sTextStepShowActive = 1;
    sTextStepShowFlashFrame = (f32)step->frameCount;

    shownStatusBits = entry->afterStatusBits;
    if (entry->beforeStatusBits & 0x6) {
        step->openTimer = entry->beforeOpenTimer + (entry->afterOpenTimer - entry->beforeOpenTimer) * r;
        if ((entry->beforeStatusBits & 0x2) && !(entry->afterStatusBits & 0x2)) {
            shownStatusBits = (shownStatusBits & ~0x200) | (entry->beforeStatusBits & 0x62);
        }
    }
    if (entry->beforeStatusBits & 0x10) {
        step->changeProgress =
            entry->beforeChangeProgress + (entry->afterChangeProgress - entry->beforeChangeProgress) * r;
        if (!(entry->afterStatusBits & 0x10)) {
            shownStatusBits |= 0x10;
        }
    }
    if (entry->beforeStatusBits & 0x200) {
        sTextStepShowFlashFrame =
            (f32)entry->beforeFrameCount + ((f32)entry->afterFrameCount - (f32)entry->beforeFrameCount) * r;
        if (!(entry->afterStatusBits & 0x200)) {
            shownStatusBits |= 0x200;
        }
    }
    step->statusBits = shownStatusBits;
    step->visibility = entry->beforeVisibility + (entry->afterVisibility - entry->beforeVisibility) * r;
}

void x3_textStepShowEnd(void) {
    if (sTextStepShowActive && sTextStepShowDrawing != 0) {
        sTextStepShowDrawing->statusBits = sTextStepSavedStatusBits;
        sTextStepShowDrawing->openTimer = sTextStepSavedOpenTimer;
        sTextStepShowDrawing->changeProgress = sTextStepSavedChangeProgress;
        sTextStepShowDrawing->visibility = sTextStepSavedVisibility;
    }
    sTextStepShowDrawing = 0;
    sTextStepShowActive = 0;
}

f32 x3_textStepShownFlashFrame(const TextStep *step) {
    if (sTextStepShowActive && sTextStepShowDrawing == step) {
        return sTextStepShowFlashFrame;
    }
    return (f32)step->frameCount;
}

/* Per-frame update of an active step: runs the draw mode and textStepStateUpdate unless game loop flag 0x4000 is set,
 * then drawListInsert while the step stays active. */
void x3_textStepUpdateFrame(TextStep *textStep) {
    if (textStep->statusBits & 1) {
        const uint64_t logic = x3_xglStepLogicFrame();
        const s32 beforeStatusBits = textStep->statusBits;
        const f32 beforeOpenTimer = textStep->openTimer;
        const f32 beforeChangeProgress = textStep->changeProgress;
        const s8 beforeFrameCount = textStep->frameCount;

        if (!(x3_gGameLoopRuntimeStorage.loopFlags & LOOP_FLAG_START_MENU_OPEN)) {
            if (textStep->textFlags & 1) {
                x3_textSetBalloonMode(1);
            } else {
                x3_textSetBalloonMode(0);
            }
            x3_textStepStateUpdate(textStep);
        }
        if (textStep->statusBits & 1) {
            textStepShowRecord(logic, textStep, beforeStatusBits, beforeOpenTimer, beforeChangeProgress,
                               beforeFrameCount);
            x3_drawListInsert(textStep);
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

void x3_pageCursorDraw(const f32 *rect, s32 flag);

/* Deferred call: draws the page cursor at the line rect with the frame bit of gTextStepCounter. The original also
 * queued a texture register write (TEX1_1 set to 0) in front of it, which the 2D interface has no use for. */
void x3_textGsQueueTexReset(void *drawArg) {
    s32 frameBit;

    frameBit = x3_gTextStepCounter & 8;
    x3_pageCursorDraw(drawArg, frameBit);
}

/* Deferred call: draws the button pictures of the text step. */
void x3_textFlushCallback(void *textStep) {
    x3_buttonPictureAppendGifPackets(textStep);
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
    x3_keywordLabelRelease(textStep);
    x3_buttonPictureClearWindow(textStep);
    textStep->windowStart = textStep->windowEnd;
    x3_stepStateUpdateWindowEnd(textStep);
}

/* Resets the blend state with mode 0 when holdFrames is zero. */
void x3_textStepCloseWhenHeld(TextStep *textStep) {
    if (textStep->holdFrames == 0) {
        x3_textStepBeginClose(textStep, 0);
    }
}

/* Advances the cursor through the packet list buffer, restarts the step when a different row count is requested,
 * sets status bit 0x8 and processes the packet list while its first byte is set. */
void x3_stepStateAdvanceText(TextStep *textStep, s32 advance) {
    x3_packetBufferSetCurrent(x3_textPacketListArea());
    textStep->cursor = x3_packetSpanUpdate(textStep->cursor, textStep->windowEnd, &textStep->reveal, advance);
    x3_packetBufferSetCurrent(0);
    if ((textStep->reveal.requestedRows != 0) && (textStep->rowsPerPage != textStep->reveal.requestedRows)) {
        x3_textStepStartPageChange(textStep, textStep->reveal.requestedRows);
        x3_textStepUpdateActiveRow(textStep);
        x3_stepStateUpdateWindowEnd(textStep);
    }
    if (textStep->reveal.stopped != 0) {
        textStep->statusBits |= 8;
    }
    if (x3_textPacketListArea()->packetKind != 0) {
        x3_textPacketListProcess(x3_textPacketListArea(), textStep);
    }
}

/* Measures the text rect with textStepMeasureLine and adds the print offsets to it. */
s32 x3_textStepMeasureRect(f32 *rectOut, char *windowStart, char *cursor, char *extraTextEnd, TextStep *textStep) {
    if (x3_textStepMeasureLine(rectOut, windowStart, cursor, extraTextEnd, textStep)) {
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

/* Stores the position the balloon tail aims at and sets textFlags bit 5. */
void x3_textStepSetPosition(TextStep *textStep, const Vector4 *position) {
    textStep->position = *position;
    textStep->textFlags |= 0x20;
}

/* Stores holdFrames (minimum display time) and sets status bit 0x80. */
void x3_textStepSetHoldFrames(TextStep *textStep, s32 holdFrames) {
    textStep->holdFrames = holdFrames;
    textStep->statusBits |= 0x80;
}

extern char x3_gTextMarkerChars[];
void x3_keywordLabelBind(TextStep *textStep, char *marker);

/* Binds every marker character of the text (the set in gTextMarkerChars) to the step through keywordLabelBind. */
void x3_textStepBindTags(TextStep *textStep, char *text) {
    while (*text != 0) {
        text = strstr(text, x3_gTextMarkerChars);
        if (text == 0) {
            break;
        }
        x3_keywordLabelBind(textStep, text);
        text++;
    }
}

/* Lays out one text step: its print offsets, the name width when the step has a name, and the rectangle.
 * explicitRow 0 keeps the row from the text flags, any other value is the row itself. */
void x3_textStepLayout(TextStep *textStep, s32 explicitRow) {
    char *labelText;
    char *closeBracket;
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
        labelText = textStep->nameText;
        if (labelText != 0) {
            closeBracket = strchr(labelText, ']');
            *closeBracket = 0;
            width = x3_textLineWidth(textStep->nameText);
            *closeBracket = ']';
            if (textStep->offsetX < (f32)width) {
                textStep->offsetX = (f32)width;
            }
        }
    }
    textStep->offsetX = textStep->offsetX + (f32)(textStep->printOffsetX * 2);
    flags = textStep->textFlags;
    if (explicitRow == 0) {
        if (flags & 1) {
            if (x3_gMessageMinigameFlag == 0 && 2.0f < textStep->offsetY) {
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

/* Scans the packet span of the text without keeping it: the requested rows replace the mode. The reveal state is
 * saved and put back around the scan. */
void x3_textStepPeekMode(u8 *resolvedMode, TextStep *textStep, char *textStart) {
    TextReveal savedReveal;
    char *windowEnd;

    windowEnd = strchr(textStart, 0);
    savedReveal = textStep->reveal;
    x3_packetSpanUpdate(textStart, windowEnd, &textStep->reveal, 0);
    if (textStep->reveal.requestedRows != 0) {
        *resolvedMode = textStep->reveal.requestedRows;
    }
    textStep->reveal = savedReveal;
}

void x3_balloonQueueDraw(TextStep *textStep);
s32 x3_textFindLineBreak(TextStep *textStep);
void x3_stepStateQueueFlush(TextStep *textStep);
void x3_stepStateLayoutText(TextStep *textStep);
void x3_stepStateDrawText(TextStep *textStep);
void x3_textStepDrawPath(TextStep *textStep);

/* Draws the step: the balloon path (textFlags bit 0) queues the balloon draw (balloonQueueDraw), the screen window path
 * calls textStepDrawPath, then the text is laid out and queued unless its status bits say it is done, and the queued
 * calls run. */
void x3_stepStateDraw(TextStep *textStep) {
    s32 textFlags;
    int savedAnchor = 0;
    int anchorLeft = 0;

    textFlags = textStep->textFlags;
    if (textFlags & 1) {
        if (!(textFlags & 2)) {
            x3_messageParamsSet(0, 0.0f, 0.0f);
        } else {
            x3_messageParamsSet(1, 0.0f, 0.0f);
        }
        x3_balloonQueueDraw(textStep);
    } else {
        if ((textFlags & 0x80) && textStep->rectRight <= 256.0f) {
            savedAnchor = x3_frame_anchor();
            anchorLeft = 1;
            x3_frame_anchor_set(ZR_ANCHOR_LEFT);
        }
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
    if (anchorLeft) {
        x3_frame_anchor_set(savedAnchor);
    }
}

/* Fade amount (openTimer * visibility) passed by address to fadeLayerPacketWrite. */
static f32 sTextFadeAmount;
void x3_dialogueBandDraw(TextStep *textStep);
struct WindowBoxView;
void x3_windowBoxDraw(const struct WindowBoxView *sprite);
void x3_windowBoxAnimatedDraw(const struct WindowBoxView *sprite);
void x3_fadeLayerPacketWrite(void *fadeAmount);

/* Draws the step: the darkening fade layer for textFlags 0x40, the 0x80 path (windowBoxDraw / windowBoxAnimatedDraw),
 * or the default path. */
void x3_textStepDrawPath(TextStep *textStep) {
    s32 holdFlag;

    if (textStep->textFlags & 0x40) {
        sTextFadeAmount = textStep->openTimer * textStep->visibility;
        x3_scratchBatchQueueCallback(x3_fadeLayerPacketWrite, &sTextFadeAmount);
        return;
    }
    holdFlag = textStep->textFlags & 0x80;
    if (holdFlag != 0) {
        if (textStep->statusBits & 6) {
            x3_windowBoxAnimatedDraw((const struct WindowBoxView *)textStep);
            return;
        }
        x3_windowBoxDraw((const struct WindowBoxView *)textStep);
        return;
    }
    x3_dialogueBandDraw(textStep);
}

/* Queues balloonBatchAppendHeader (the balloon draw) with the step as argument. */
void x3_balloonQueueDraw(TextStep *textStep) {
    x3_scratchBatchQueueCallback(x3_balloonBatchAppendHeader, textStep);
}

/* When textFlags 0x100 is set and the cursor has reached windowEnd (with 0x200, or status bits 0x108 set), backs the
 * cursor over a trailing \n escape, measures the line into gTextLineBuffer and queues textGsQueueTexReset. Returns the
 * queue result or the status value. */
s32 x3_textFindLineBreak(TextStep *textStep) {
    s32 textFlags;
    s32 lineBreakStatus;
    char *windowEnd;
    char *textStart;
    char *candidate;
    char *cursor;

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
                    /* B11: a text made only of \n escapes read before its start here */
                    if (candidate < textStart) {
                        X3_ORIGINAL_DEFECT(B11, "textFindLineBreak backed over the start of the text");
                        break;
                    }
                    if (candidate[0] == '\\') {
                        if (cursor[-1] == 'n') {
                            continue;
                        }
                    }
                    break;
                }
            }
            x3_textStepMeasureRect(x3_gTextLineBuffer, textStep->windowStart, cursor, 0, textStep);
            x3_scratchBatchQueueCallback(x3_textGsQueueTexReset, x3_gTextLineBuffer);
            lineBreakStatus = 1;
        }
    }
    return lineBreakStatus;
}

void x3_textFlushCallback(void *textStep);

/* Queues textFlushCallback with the step as argument. */
void x3_stepStateQueueFlush(TextStep *textStep) {
    x3_scratchBatchQueueCallback(x3_textFlushCallback, textStep);
}

void x3_keywordLabelsDraw(char *windowStart, char *cursor);
void x3_balloonPrintText(const char *text, const char *highlight);
void x3_textDrawBracketTag(char *packetOut, char *text);

/* PORT: the window's text as it is drawn with the Xbox names of the buttons (x3_symbols.h): a copy with the words
 * replaced, and the place in it that shows as much as the reveal has reached. The game measures, wraps and reveals
 * the original text, so the lines, the pages and the timing stay those of the console's names. */
#define STEP_SHOWN_BYTES 4096

static char stepShownText[STEP_SHOWN_BYTES];

static void stepShownRange(TextStep *textStep, char **start, char **end) {
    size_t length;
    size_t shown;

    *start = textStep->windowStart;
    *end = textStep->cursor;
    if (!x3_symbols_xbox() || textStep->windowStart == 0 || textStep->cursor < textStep->windowStart) {
        return;
    }
    length = strlen(textStep->windowStart);
    if (length >= STEP_SHOWN_BYTES || (size_t)(textStep->cursor - textStep->windowStart) > length) {
        return;
    }
    x3_symbols_words_shown(textStep->windowStart, length, (size_t)(textStep->cursor - textStep->windowStart),
                           stepShownText, sizeof(stepShownText), &shown);
    *start = stepShownText;
    *end = stepShownText + shown;
}

/* Draws the text window through textDrawPacket, the name through textDrawBracketTag when the step has one, then the
 * header and the slot tags of the window. */
void x3_stepStateLayoutText(TextStep *textStep) {
    char *labelOut;
    char *shownStart;
    char *shownEnd;

    labelOut = 0;
    stepShownRange(textStep, &shownStart, &shownEnd);
    x3_textDrawPacket(x3_gTextScratch, shownStart, shownEnd, (char *)textStep->reveal.fade);
    if (textStep->nameText != 0) {
        labelOut = strchr(x3_gTextScratch, 0) + 5;
        x3_textDrawBracketTag(labelOut, textStep->nameText);
    }
    x3_balloonPrintText(x3_gTextScratch, labelOut);
    x3_keywordLabelsDraw(textStep->windowStart, textStep->cursor);
}

/* Draws the name (with its plate unless textFlags 0x40 is set) and the step text at the print offsets, textFlags bit
 * 0x800 switches the inactive-speaker grey tint on and off around both. */
void x3_stepStateDrawText(TextStep *textStep) {
    char *nameText;
    char *shownStart;
    char *shownEnd;
    s32 textX;
    s32 textY;

    if (textStep->textFlags & 0x800) {
        x3_textSetInactiveTint(1);
        x3_scratchBatchQueueCallback(x3_nameplateSetInactive, 0);
    }
    nameText = textStep->nameText;
    if (nameText != 0) {
        x3_textDrawBracketTag(x3_gTextScratch, nameText);
        if (!(textStep->textFlags & 0x40)) {
            textX = x3_gTextLabelBox[0] + x3_xglFontGetStringWidth(x3_gTextScratch);
            textY = x3_gTextLabelBox[1] + 0x14;
            x3_gTextLabelBox[4] = textX;
            x3_gTextLabelBox[5] = textY;
            x3_scratchBatchQueueCallback(nameplateDrawQueued, x3_gTextLabelBox);
        }
        x3_xglFontPrint((s32)(x3_gWindowParams[0].originX + 25.0f), (s32)(x3_gWindowParams[0].originY + -16.0f),
                        0xFFFFFF, x3_gTextScratch);
    }
    stepShownRange(textStep, &shownStart, &shownEnd);
    x3_textDrawPacket(x3_gTextScratch, shownStart, shownEnd, (char *)textStep->reveal.fade);
    x3_xglFontPrint((s32)(textStep->printOffsetX + x3_gWindowParams[0].originX),
                    (s32)(textStep->printOffsetY + x3_gWindowParams[0].originY + 4.0f), 0xFFFFFF, x3_gTextScratch);
    if (textStep->textFlags & 0x800) {
        x3_textSetInactiveTint(0);
        x3_scratchBatchQueueCallback(x3_nameplateSetActive, 0);
    }
}

s32 x3_gTextLabelBox[8] = {25, -11, 0, 0, 0, 0, 0, 0};

f32 x3_gTextRowScale = 0.0370370373f;

u8 x3_gTextStepCounter = 0;

char x3_gTextMarkerChars[] = "<k";

s32 x3_gNameplateInactive;
