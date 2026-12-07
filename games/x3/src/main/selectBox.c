#include "common.h"
#include "main/xgl_pad.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))

typedef int s32;

typedef float f32;

typedef unsigned char u8;

struct SelectBox {
    s32 boxFlags;
    s32 drawKind;
    u8 unmodeled_08[0x8];
    f32 originX;
    f32 originY;
    u8 unmodeled_18[0x8];
    f32 posX;
    f32 posY;
    f32 posZ;
    f32 posW;
    u8 unmodeled_30[0x4];
    f32 scale;
    f32 fadeLevel;
    s32 colorWord0;
    s32 colorWord1;
    s32 id;
    signed char firstVisibleRow;
    signed char rowCount;
    signed char visibleRows;
    signed char cursorRow;
    f32 scroll;
    f32 scrollTarget;
    u8 unmodeled_54[0xC];
};

void x3_selectBoxMeasure(f32 *pos, s32 placeMode, s32 placeIndex);
s32 x3_textCountNewlines(s32 index);

/* Sets up the selection box (runtime Sel) for the text of keyedEntry, one choice per line: clears it, then places a box
 * centred on (256, 224) whose width is the measured widest line plus 32 and whose height is 27 pixels per visible row
 * plus 8 (at most 5 rows shown). */
void x3_selectBoxSetup(struct SelectBox *box, s32 keyedEntry) {
    f32 pos;
    s32 placeSlot;
    s32 totalRows;
    f32 layerHeight;
    double halfPos;
    double halfHeight;

    memset(box, 0, sizeof(*box));
    box->drawKind = 2;
    /* kept: &placeSlot goes in as the placeMode argument; passing the value is NOTSTRICT. */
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
    halfPos = (double)pos * 0.5;
    box->posX = (f32)(256.0 - halfPos);
    halfHeight = (double)layerHeight * 0.5;
    box->posY = (f32)(224.0 - halfHeight);
    box->posZ = (f32)(halfPos + 256.0);
    box->posW = (f32)(halfHeight + 224.0);
    box->colorWord0 = 0x6E2F2F2F;
    box->colorWord1 = 0x786C6448;
    box->id = keyedEntry;
    box->scale = 1.0f;
    box->fadeLevel = 1.0f;
    box->scroll = -9999.0f;
    box->boxFlags |= 1;
}

/* Position block of an object: the origin (0x10/0x14) and the local and world coordinates (0x20-0x2C). */
struct ObjectPosition {
    u8 pad_00[0x10];
    f32 originX;
    f32 originY;
    u8 pad_18[0x8];
    f32 localX;
    f32 localY;
    f32 worldX;
    f32 worldY;
};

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

extern s32 x3_gGameLoopRuntimeStorage[];
s32 x3_selectBoxCursorStep(struct SelectBox *box);
void x3_drawListInsert(s32 *drawObject);

/* Per-frame update of an active selection box: runs the cursor step unless gGameLoopRuntimeStorage[0] has bit 0x4000,
 * then queues the box in the draw list while it is still active. */
void x3_selectBoxUpdate(s32 *boxFlags) {
    s32 layerFlagWord;

    layerFlagWord = *boxFlags;
    if (layerFlagWord & 1) {
        if (!(x3_gGameLoopRuntimeStorage[0] & 0x4000)) {
            x3_selectBoxCursorStep(boxFlags);
        }
        if (*boxFlags & 1) {
            x3_drawListInsert(boxFlags);
        }
    }
}

void x3_selectBoxRender(struct SelectBox *box);
s32 x3_textSetBalloonMode(s32 value);

/* Draws a selection box (kind 2 entry of the draw list): resets the text draw mode to 0, then calls selectBoxRender on
   the box that value points to. */
void x3_selectBoxDrawEntry(s32 value) {
    x3_textSetBalloonMode(0);
    x3_selectBoxRender(value);
}

/* Returns the origin (originX, originY) of an object position block. */
void x3_objectPositionGetOrigin(f32 *outX, f32 *outY, struct ObjectPosition *position) {
    *outX = position->originX;
    *outY = position->originY;
}

s32 x3_textMeasureLines(f32 *pos, s32 placeMode, s32 id);
s32 x3_textSkipBracketGroup(s32);

/* Measures the choice text: resets the text draw mode, skips the leading bracket group of the text placeIndex
   (textSkipBracketGroup), measures the widest line into pos with textMeasureLines, then adds 32 pixels of padding. */
void x3_selectBoxMeasure(f32 *pos, s32 placeMode, s32 placeIndex) {
    s32 objectId;

    x3_textSetBalloonMode(0);
    objectId = x3_textSkipBracketGroup(placeIndex);
    x3_textMeasureLines(pos, placeMode, objectId);
    *pos += 32.0f;
}

void x3_seVoiceStartDefault(unsigned int voice);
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
s32 x3_selectBoxCursorStep(struct SelectBox *box) {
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

u8 x3_gSelectBoxCursorRect[64];
void x3_windowBoxDraw(struct SelectBox *box);
void x3_windowBoxAnimatedDraw(struct SelectBox *box);
s32 x3_textSkipNewlines(s32 id, s32 row);
void x3_textCopyMarked(u8 *text, s32 first, s32 middle, s32 last);
void x3_windowBoxCommandSend();
void x3_scratchBatchRunCallbacks();
void x3_xglFontPrint(int x, int y, unsigned int color, u8 *text);
int x3_xglFontPrintExtFunc(int z, void *callback, void *arg);

/* Draws one selection box. While a fade runs (flags 2 or 4) it is drawn by windowBoxAnimatedDraw; otherwise
 * windowBoxDraw draws the box, the cursor bar eases toward the cursor row (27 pixels per row) and the visible
 * rows are printed inside the box with the cursor row marked. */
void x3_selectBoxRender(struct SelectBox *box) {
    s32 firstRowId;
    s32 lastRowId;
    s32 middleRowId;
    s32 scrollDistance;
    f32 boxTop;
    f32 *boxRect;
    u8 *rowText;

    if (box->boxFlags & 6) {
        x3_windowBoxAnimatedDraw(box);
    } else {
        x3_windowBoxDraw(box);
        scrollDistance = 27 * (box->cursorRow - box->firstVisibleRow);
        box->scrollTarget = (f32)scrollDistance;
        if (box->scroll == -9999.0f) {
            box->scroll = (f32)scrollDistance;
        } else {
            box->scroll = ((f32)scrollDistance - box->scroll) * 0.5f + box->scroll;
        }
        boxTop = box->posY + 4.0f + box->scroll - 1.0f;
        boxRect = (f32 *)x3_gSelectBoxCursorRect;
        boxRect[1] = boxTop;
        boxRect[3] = boxTop + 27.0f + 2.0f;
        boxRect[0] = box->posX + 2.0f;
        boxRect[2] = box->posZ - 4.0f;
        x3_xglFontPrintExtFunc(0, x3_windowBoxCommandSend, boxRect);
        firstRowId = x3_textSkipNewlines(box->id, box->firstVisibleRow);
        lastRowId = x3_textSkipNewlines(box->id, box->cursorRow);
        middleRowId = x3_textSkipNewlines(firstRowId, box->visibleRows);
        rowText = &SEF_SCRATCHPAD(u8, 0x0);
        x3_textCopyMarked(rowText, firstRowId, middleRowId, lastRowId);
        x3_xglFontPrint((s32)(box->posX + 16.0f), (s32)(box->posY + 4.0f), 0xFFFFFF, rowText);
    }
    x3_scratchBatchRunCallbacks();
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
