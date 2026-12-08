#include "common.h"
#include "main/xgl_pad.h"
#include "main/selectBox.h"
#include "main/gameLoop.h"
#include "main/textPacketWrite.h"
#include "main/textStepMeasure.h"
#include "main/windowFrame.h"
#include "main/xgl_font.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

void x3_drawListInsert(void *drawObject);
void x3_scratchBatchRunCallbacks(void);
void x3_selectBoxMeasure(f32 *pos, f32 *height, char *text);
#include "main/sound_driver.h"
#include "main/windowFrame.h"

/* Sets up the selection box (runtime Sel) for the text of keyedEntry, one choice per line: clears it, then places a box
 * centred on (256, 224) whose width is the measured widest line plus 32 and whose height is 27 pixels per visible row
 * plus 8 (at most 5 rows shown). */
void x3_selectBoxSetup(struct SelectBox *box, char *keyedEntry) {
    f32 pos;
    f32 placeSlot;
    s32 totalRows;
    f32 layerHeight;
    double halfPos;
    double halfHeight;

    memset(box, 0, sizeof(*box));
    box->drawKind = 2;
    x3_selectBoxMeasure(&pos, &placeSlot, keyedEntry);
    totalRows = x3_textCountNewlines(keyedEntry) + 1;
    box->rowCount = totalRows;
    if ((signed char)totalRows >= 6) {
        box->visibleRows = 5;
    } else {
        box->visibleRows = totalRows;
    }
    layerHeight = (f32)box->visibleRows * 27.0f + 8.0f;
    box->originX = pos;
    box->originY = layerHeight;
    halfPos = ZGS_DOUBLE((double)pos * 0.5);
    box->posX = ZGS_DOUBLE_TO_FLOAT(256.0 - halfPos);
    halfHeight = ZGS_DOUBLE((double)layerHeight * 0.5);
    box->posY = ZGS_DOUBLE_TO_FLOAT(224.0 - halfHeight);
    box->posZ = ZGS_DOUBLE_TO_FLOAT(halfPos + 256.0);
    box->posW = ZGS_DOUBLE_TO_FLOAT(halfHeight + 224.0);
    box->colorWord0 = 0x6E2F2F2F;
    box->colorWord1 = 0x786C6448;
    box->text = keyedEntry;
    box->scale = 1.0f;
    box->fadeLevel = 1.0f;
    box->scroll = -9999.0f;
    box->boxFlags |= 1;
}

/* Clears the active bit (1) of a selection box flags word. */
void x3_selectBoxClearActive(s32 *boxFlags) {
    *boxFlags &= ~1;
}

/* Sets the local x and y of an object position and derives the world x and y by adding the origin. */
void x3_objectPositionSetLocal(struct ObjectPosition *position, f32 x, f32 y) {
    position->localX = x;
    position->localY = y;
    position->worldX = x + position->originX;
    position->worldY = y + position->originY;
}

void x3_selectBoxCursorStep(struct SelectBox *box);

/* PORT: snapshot of selection box fade and cursor bar scroll for high-FPS draw runs without
 * mutating logic state. */
static struct SelectBox *sSelectBoxStepTarget;
static uint64_t sSelectBoxFadeLogic = ~(uint64_t)0;
static s32 sSelectBoxBeforeFlags;
static s32 sSelectBoxAfterFlags;
static f32 sSelectBoxBeforeFade;
static f32 sSelectBoxAfterFade;
static uint64_t sSelectBoxScrollLogic = ~(uint64_t)0;
static f32 sSelectBoxBeforeScroll;
static f32 sSelectBoxAfterScroll;

/* Per-frame update of an active selection box: runs the cursor step unless gGameLoopRuntimeStorage[0] has bit 0x4000,
 * then queues the box in the draw list while it is still active. */
void x3_selectBoxUpdate(struct SelectBox *box) {
    s32 layerFlagWord;

    layerFlagWord = box->boxFlags;
    if (layerFlagWord & 1) {
        const s32 beforeFlags = box->boxFlags;
        const f32 beforeFade = box->fadeLevel;

        if (!(x3_gGameLoopRuntimeStorage.loopFlags & LOOP_FLAG_START_MENU_OPEN)) {
            x3_selectBoxCursorStep(box);
        }
        if (box->boxFlags & 1) {
            sSelectBoxStepTarget = box;
            sSelectBoxFadeLogic = x3_xglStepLogicFrame();
            sSelectBoxBeforeFlags = beforeFlags;
            sSelectBoxAfterFlags = box->boxFlags;
            sSelectBoxBeforeFade = beforeFade;
            sSelectBoxAfterFade = box->fadeLevel;
            x3_drawListInsert(box);
        }
    }
}

void x3_selectBoxRender(struct SelectBox *box);

/* Draws a selection box (kind 2 entry of the draw list): resets the text draw mode to 0, then calls selectBoxRender on
   the box. */
void x3_selectBoxDrawEntry(void *drawEntry) {
    x3_textSetBalloonMode(0);
    x3_selectBoxRender(drawEntry);
}

/* Returns the origin (originX, originY) of an object position block. */
void x3_objectPositionGetOrigin(f32 *outX, f32 *outY, struct ObjectPosition *position) {
    *outX = position->originX;
    *outY = position->originY;
}

/* Measures the choice text: resets the text draw mode, skips the leading bracket group of the text placeIndex
   (textSkipBracketGroup), measures the widest line into pos with textMeasureLines, then adds 32 pixels of padding. */
void x3_selectBoxMeasure(f32 *pos, f32 *height, char *text) {
    char *objectId;

    x3_textSetBalloonMode(0);
    objectId = x3_textSkipBracketGroup(text);
    x3_textMeasureLines(pos, height, objectId);
    *pos += 32.0f;
}

s32 x3_selectBoxFadeInStep(struct SelectBox *box);
s32 x3_selectBoxFadeOutStep(struct SelectBox *box);
extern PadRecord x3_PadData[];
extern unsigned char x3_gMessageMinigameFlag;

/* Nonzero when candidateRow, read as a signed char, is below the box rowCount. */
static inline int rowBeforeEnd(struct SelectBox *box, int candidateRow) {
    return (signed char)candidateRow < box->rowCount;
}

/* Per-frame cursor of the selection box: runs the fade flags 2 and 4 first, then the pad. Pad bits 0x4000 and 0x1000
 * (repeated) step cursorRow forward and back and scroll firstVisibleRow, bit 0x40 jumps to the last row, and a row
 * change plays sound effect 1.
 * kept: the goto blockADone and the do { } while (0) blocks order the
 * branches as the match needs; the restructured forms were NOTSTRICT. */
void x3_selectBoxCursorStep(struct SelectBox *box) {
    s32 padPressed;
    s32 padRepeated;
    signed char originalRow;
    unsigned char row;
    s32 previousRow;

    if (box->boxFlags & 2) {
        if (x3_selectBoxFadeInStep(box)) {
            box->boxFlags &= ~2;
        }
    }
    if (box->boxFlags & 4) {
        if (x3_selectBoxFadeOutStep(box)) {
            box->boxFlags &= ~4;
            x3_selectBoxClearActive(&box->boxFlags);
        }
    }
    if (!(box->boxFlags & 6)) {
        if (box->boxFlags & 1) {
            row = box->cursorRow;
            originalRow = box->cursorRow;
            if (!x3_gMessageMinigameFlag) {
                padRepeated = x3_PadData[0].directionRepeated;
                padPressed = x3_PadData[0].directionPressed;
            } else {
                padRepeated = x3_PadData[0].repeated;
                padPressed = x3_PadData[0].pressed;
            }
            if (padRepeated & 0x4000) {
                box->cursorRow = row + 1;
                if (padPressed & 0x4000) {
                    if (!rowBeforeEnd(box, row + 1)) {
                        box->cursorRow = 0;
                        box->firstVisibleRow = 0;
                        goto blockADone;
                    }
                } else if (!rowBeforeEnd(box, row + 1)) {
                    box->cursorRow = row;
                    goto blockADone;
                }
                if ((signed char)box->cursorRow >= box->firstVisibleRow + box->visibleRows) {
                    box->firstVisibleRow++;
                }
            }
        /* kept: goto target of the branch above */
        blockADone:
            /* kept: do { } while (0) groups the tail with the goto target */
            do {
                if (padRepeated & 0x1000) {
                    row = box->cursorRow;
                    previousRow = row - 1;
                    box->cursorRow = previousRow;
                    do {
                        if (padPressed & 0x1000) {
                            if ((previousRow << 24) < 0) {
                                box->cursorRow = box->rowCount - 1;
                                box->firstVisibleRow = box->rowCount - box->visibleRows;
                                break;
                            }
                        } else if ((previousRow << 24) < 0) {
                            box->cursorRow = row;
                            break;
                        }
                        if ((signed char)box->cursorRow < box->firstVisibleRow) {
                            box->firstVisibleRow--;
                        }
                    } while (0);
                }
                if (x3_PadData[0].pressed & 0x40) {
                    box->cursorRow = box->rowCount - 1;
                    box->firstVisibleRow = box->rowCount - box->visibleRows;
                }
            } while (0);
            if (originalRow != box->cursorRow) {
                x3_seVoiceStartDefault(1);
            }
        }
    }
}

/* The cursor bar rectangle (left, top, right, bottom). The font queue calls windowBoxCommandSend with it when the
 * text is flushed, so it outlives the call that fills it. */
f32 x3_gSelectBoxCursorRect[4];
/* The text of the visible rows with the cursor row marked, in the form the font queue reads. */
static char gSelectBoxRowText[2048];

/* Draws one selection box. While a fade runs (flags 2 or 4) it is drawn by windowBoxAnimatedDraw; otherwise
 * windowBoxDraw draws the box, the cursor bar eases toward the cursor row (27 pixels per row) and the visible
 * rows are printed inside the box with the cursor row marked. */
void x3_selectBoxRender(struct SelectBox *box) {
    const uint64_t logic = x3_xglStepPictureLogicFrame();
    const s32 savedFlags = box->boxFlags;
    const f32 savedFade = box->fadeLevel;
    s32 restoreFade = 0;
    char *firstRowId;
    char *lastRowId;
    char *middleRowId;
    s32 scrollDistance;
    f32 shownScroll;
    f32 boxTop;
    f32 *boxRect;
    char *rowText;

    if (!x3_StepDrawRun && !(savedFlags & 6)) {
        scrollDistance = 27 * (box->cursorRow - box->firstVisibleRow);
        box->scrollTarget = (f32)scrollDistance;
        if (box->scroll == -9999.0f) {
            sSelectBoxBeforeScroll = (f32)scrollDistance;
            box->scroll = (f32)scrollDistance;
        } else {
            sSelectBoxBeforeScroll = box->scroll;
            box->scroll = ((f32)scrollDistance - box->scroll) * 0.5f + box->scroll;
        }
        sSelectBoxAfterScroll = box->scroll;
        sSelectBoxScrollLogic = logic;
        sSelectBoxStepTarget = box;
    }
    if (zstep_active() && x3_StepShown < 1.0f && sSelectBoxStepTarget == box && sSelectBoxFadeLogic == logic &&
        (sSelectBoxBeforeFlags & 6)) {
        box->fadeLevel = sSelectBoxBeforeFade + (sSelectBoxAfterFade - sSelectBoxBeforeFade) * x3_StepShown;
        if (!(sSelectBoxAfterFlags & 6)) {
            box->boxFlags = sSelectBoxBeforeFlags;
        }
        restoreFade = 1;
    }
    if (box->boxFlags & 6) {
        x3_windowBoxAnimatedDraw((const WindowBoxView *)box);
    } else {
        x3_windowBoxDraw((const WindowBoxView *)box);
        shownScroll = box->scroll;
        if (zstep_active() && x3_StepShown < 1.0f && sSelectBoxStepTarget == box && sSelectBoxScrollLogic == logic) {
            shownScroll = sSelectBoxBeforeScroll + (sSelectBoxAfterScroll - sSelectBoxBeforeScroll) * x3_StepShown;
        }
        boxTop = box->posY + 4.0f + shownScroll - 1.0f;
        boxRect = x3_gSelectBoxCursorRect;
        boxRect[1] = boxTop;
        boxRect[3] = boxTop + 27.0f + 2.0f;
        boxRect[0] = box->posX + 2.0f;
        boxRect[2] = box->posZ - 4.0f;
        x3_xglFontPrintExtFunc(0, x3_windowBoxCommandSend, boxRect);
        firstRowId = x3_textSkipNewlines(box->text, box->firstVisibleRow);
        lastRowId = x3_textSkipNewlines(box->text, box->cursorRow);
        middleRowId = x3_textSkipNewlines(firstRowId, box->visibleRows);
        rowText = gSelectBoxRowText;
        x3_textCopyMarked(rowText, firstRowId, middleRowId, lastRowId);
        x3_xglFontPrint((s32)(box->posX + 16.0f), (s32)(box->posY + 4.0f), 0xFFFFFF, rowText);
    }
    x3_scratchBatchRunCallbacks();
    if (restoreFade) {
        box->boxFlags = savedFlags;
        box->fadeLevel = savedFade;
    }
}

/* One fade-in step of a selection box (+0.1 per call, clamped at 1.0).
 * Returns 1 once the box is fully visible. */
s32 x3_selectBoxFadeInStep(struct SelectBox *box) {
    f32 nextFade;

    nextFade = box->fadeLevel + 0.1f;
    box->fadeLevel = nextFade;
    if (1.0f <= nextFade) {
        box->fadeLevel = 1.0f;
        return 1;
    }
    return 0;
}

/* One fade-out step of a selection box (-0.1 per call, clamped at 0.0).
 * Returns 1 once the box is fully hidden. */
s32 x3_selectBoxFadeOutStep(struct SelectBox *box) {
    f32 nextFade;

    nextFade = box->fadeLevel - 0.1f;
    box->fadeLevel = nextFade;
    if (nextFade <= 0.0f) {
        box->fadeLevel = 0.0f;
        return 1;
    }
    return 0;
}
