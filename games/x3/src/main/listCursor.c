#include "common.h"
#include "main/gameLoopRuntime.h"
#include "main/equipSkill.h"

typedef int s32;

typedef long long s64;

typedef signed char s8;

extern s64 gPad0HeldButtons;

/* List cursor (named ListCursor in the headers): a window of visible rows over a list, with the cursor row inside the
   window. position = windowStart + cursorRow. Accessors below read and write these fields. */
typedef struct ListCursor {
    /* 0x00 */ s32 movedPending; /* set while a step moves the cursor; system sound 1 plays when still set at the end of
                                    the step */
    /* 0x04 */ s32 position;
    /* 0x08 */ s32 lastItemIndex;
    /* 0x0C */ s32 windowStart;
    /* 0x10 */ s32 cursorRow;
    /* 0x14 */ s32 lastRowIndex;
    /* 0x18 */ s32 positionSaved;
    /* 0x1C */ s32 buttonPair;
    /* 0x20 */ s32 pageJumpSource;
    /* 0x24 */ s8 wrapMode;
} ListCursor;

/* Halfword table: (back, forward) button masks per buttonPair, read by listCursorStep. */
const unsigned short x3_gListCursorButtonMasks[16] = {4096, 16384, 32768, 8192, 4,   8,  0, 0,
                                                   0,    0,     32768, 8192, 128, 32, 0, 0};

/* 1 when L1, R1, SELECT and START are all held (every bit of 0x90C is set in pad 0's held word). Unused soft-reset
 * test. */
s32 x3_softResetButtonsHeld(void) {
    return (~gPad0HeldButtons & 0x90C) == 0;
}

/* Zeroes the positions, the page jump source, the button pair and the moved flag; wrapMode is left alone. */
void x3_listCursorClear(ListCursor *cursor) {
    cursor->lastItemIndex = 0;
    cursor->position = 0;
    cursor->lastRowIndex = 0;
    cursor->cursorRow = 0;
    cursor->windowStart = 0;
    cursor->buttonPair = 0;
    cursor->pageJumpSource = 0;
    cursor->positionSaved = 0;
    cursor->movedPending = 0;
}

/* Stores the wrap mode (+0x24): what listCursorStep does at the two ends of the list. */
void x3_listCursorSetWrapMode(ListCursor *cursor, s8 value) {
    cursor->wrapMode = value;
}

/* Returns the absolute position (windowStart + cursorRow). */
s32 x3_listCursorGetPosition(ListCursor *cursor) {
    return cursor->position;
}

/* Returns the cursor row inside the window. */
s32 x3_listCursorGetRow(ListCursor *cursor) {
    return cursor->cursorRow;
}

/* Returns the first item shown in the window. */
s32 x3_listCursorGetWindowStart(ListCursor *cursor) {
    return cursor->windowStart;
}

/* Stores the button pair (+0x1C): the gListCursorButtonMasks row whose two buttons move the cursor. */
void x3_listCursorSetButtonPair(ListCursor *cursor, s8 value) {
    cursor->buttonPair = value;
}

/* Stores the page jump source (+0x20): which buttons jump a whole window (0 none, 1 LEFT/RIGHT, 2 stick, 3 both). */
void x3_listCursorSetPageJumpSource(ListCursor *cursor, s8 value) {
    cursor->pageJumpSource = value;
}

/* Stores the absolute position. */
void x3_listCursorSetPosition(ListCursor *cursor, s32 newPosition) {
    cursor->position = newPosition;
}

/* Sets the list size: lastItemIndex = newItemCount - 1. */
void x3_listCursorSetItemCount(ListCursor *cursor, s32 newItemCount) {
    cursor->lastItemIndex = newItemCount - 1;
}

/* Sets the window start, the cursor row and the window size (lastRowIndex = newWindowSize - 1). */
void x3_listCursorSet(ListCursor *cursor, s32 newWindowStart, s32 newRow, s32 newWindowSize) {
    s32 storedDecodeStart;
    s32 storedDecodeEnd;
    s32 storedDecodeLastIndex;

    storedDecodeStart = newWindowStart;
    storedDecodeEnd = newRow;
    storedDecodeLastIndex = newWindowSize - 1;
    cursor->lastRowIndex = storedDecodeLastIndex;
    cursor->cursorRow = storedDecodeEnd;
    cursor->windowStart = storedDecodeStart;
}

/* Sets the first item shown in the window. */
void x3_listCursorSetWindowStart(ListCursor *cursor, s32 newWindowStart) {
    cursor->windowStart = newWindowStart;
}

/* Sets the cursor row inside the window. */
void x3_listCursorSetRow(ListCursor *cursor, s32 newRow) {
    cursor->cursorRow = newRow;
}

/* Sets the window size: lastRowIndex = newWindowSize - 1. */
void x3_listCursorSetWindowSize(ListCursor *cursor, s32 newWindowSize) {
    cursor->lastRowIndex = newWindowSize - 1;
}

void x3_listCursorStep(ListCursor *counter);

/* Steps the cursor once, saves the resulting position in positionSaved and returns it. */
s32 x3_listCursorUpdate(ListCursor *cursor) {
    s32 position;

    x3_listCursorStep(cursor);
    position = cursor->position;
    cursor->positionSaved = position;
    return position;
}

typedef struct MenuPadView {
    unsigned short statusBits00;
    unsigned short pressedButtons;
    unsigned short repeatedButtons;
    unsigned short statusBits06;
    unsigned char unmodeled_08[2];
    unsigned short stickRepeatedButtons;
} MenuPadView;

extern MenuPadView x3_gMenuPad[];
extern const unsigned short gListCursorPageJumpMasks[8];
void x3_seVoiceStartDefault(unsigned int voice);

/* Steps the list cursor once from the menu pad words: the back or forward button of its buttonPair moves the cursor row
 * and the window start (wrapMode decides at the ends), pageJumpSource may jump a whole window, then position is
 * stored and system sound 1 plays when the cursor moved. */
void x3_listCursorStep(ListCursor *counter) {
    s32 startAfterMove;
    s32 startLimit;
    s32 clampedWrapStart;
    s32 wrapStartIndex;
    s32 endTarget;
    s32 shiftedStart;
    unsigned int upMask;
    s32 repeatedButtons;
    unsigned int downMask;

    upMask = x3_gListCursorButtonMasks[counter->buttonPair * 2];
    repeatedButtons = x3_gMenuPad->repeatedButtons;
    if (repeatedButtons & upMask) {
        counter->movedPending = 1;
        /* kept: one local carries the repeated buttons, then the wrap mode; a second local changes the registers. */
        repeatedButtons = counter->wrapMode;
        switch (repeatedButtons) {
        case 0:
            counter->cursorRow--;
            if (counter->cursorRow < 0) {
                counter->cursorRow = 0;
                if (counter->windowStart >= 0) {
                    counter->windowStart--;
                    if (counter->windowStart < 0) {
                        counter->windowStart = 0;
                        counter->movedPending = 0;
                    }
                }
            }
            break;
        case 1:
            counter->cursorRow--;
            if (counter->cursorRow < 0) {
                counter->cursorRow = 0;
                if (counter->windowStart >= 0) {
                    counter->windowStart--;
                    if (counter->windowStart < 0) {
                        counter->cursorRow = counter->lastRowIndex;
                        counter->windowStart = counter->lastItemIndex - counter->lastRowIndex;
                        counter->movedPending = 0;
                    }
                } else {
                    counter->cursorRow = counter->lastRowIndex;
                    counter->windowStart = counter->lastItemIndex - counter->lastRowIndex;
                }
            }
            break;
        case 2:
            counter->cursorRow--;
            if (counter->cursorRow < 0) {
                counter->cursorRow = 0;
                if (counter->windowStart >= 0) {
                    counter->windowStart--;
                    if (counter->windowStart < 0) {
                        counter->movedPending = 0;
                        counter->windowStart = 0;
                        if (x3_gMenuPad->pressedButtons & upMask) {
                            counter->windowStart = counter->lastItemIndex - counter->lastRowIndex;
                            counter->cursorRow = counter->lastRowIndex;
                            counter->movedPending = 1;
                        }
                    }
                }
            }
            break;
        }
    } else {
        downMask = x3_gListCursorButtonMasks[counter->buttonPair * 2 + 1];
        if (repeatedButtons & downMask) {
            counter->movedPending = 1;
            switch (counter->wrapMode) {
            case 0:
                startLimit = counter->lastRowIndex;
                counter->cursorRow++;
                if (counter->cursorRow > startLimit) {
                    counter->cursorRow = startLimit;
                    if (counter->windowStart >= 0) {
                        counter->windowStart++;
                        wrapStartIndex = counter->lastItemIndex - startLimit;
                        if (wrapStartIndex < counter->windowStart) {
                            counter->windowStart = wrapStartIndex;
                            counter->movedPending = 0;
                        }
                    }
                }
                break;
            case 1:
                startLimit = counter->lastRowIndex;
                counter->cursorRow++;
                if (counter->cursorRow > startLimit) {
                    counter->cursorRow = startLimit;
                    if (counter->windowStart >= 0) {
                        counter->windowStart++;
                        if (counter->lastItemIndex - startLimit < counter->windowStart) {
                            counter->windowStart = 0;
                            counter->cursorRow = 0;
                            counter->movedPending = 0;
                        }
                    }
                }
                break;
            case 2:
                startLimit = counter->lastRowIndex;
                counter->cursorRow++;
                if (counter->cursorRow > startLimit) {
                    counter->cursorRow = startLimit;
                    if (counter->windowStart >= 0) {
                        counter->windowStart++;
                        clampedWrapStart = counter->lastItemIndex - startLimit;
                        if (clampedWrapStart < counter->windowStart) {
                            counter->movedPending = 0;
                            counter->windowStart = clampedWrapStart;
                            if (x3_gMenuPad->pressedButtons & downMask) {
                                counter->movedPending = 1;
                                counter->windowStart = 0;
                                counter->cursorRow = 0;
                            }
                        }
                    }
                }
                break;
            }
        }
    }
    startAfterMove = counter->windowStart;
    switch (counter->pageJumpSource) {
    case 1:
        if (x3_gMenuPad->repeatedButtons & gListCursorPageJumpMasks[2]) {
            counter->movedPending = 1;
            if (startAfterMove == 0) {
                if (counter->cursorRow == 0) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = 0;
            } else {
                shiftedStart = startAfterMove - counter->lastRowIndex - 1;
                counter->windowStart = shiftedStart;
                if (shiftedStart < 0) {
                    counter->windowStart = 0;
                    startAfterMove = 0;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        } else if (x3_gMenuPad->repeatedButtons & gListCursorPageJumpMasks[3]) {
            counter->movedPending = 1;
            startLimit = counter->lastItemIndex - counter->lastRowIndex;
            if (startAfterMove == startLimit) {
                endTarget = counter->lastItemIndex - startAfterMove;
                if (counter->cursorRow == endTarget) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = endTarget;
            } else {
                shiftedStart = startAfterMove + counter->lastRowIndex + 1;
                counter->windowStart = shiftedStart;
                if (startLimit < shiftedStart) {
                    counter->windowStart = startLimit;
                    startAfterMove = startLimit;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        }
        break;
    case 2:
        if (x3_gMenuPad->stickRepeatedButtons & gListCursorPageJumpMasks[4]) {
            counter->movedPending = 1;
            if (startAfterMove == 0) {
                if (counter->cursorRow == 0) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = 0;
            } else {
                shiftedStart = startAfterMove - counter->lastRowIndex - 1;
                counter->windowStart = shiftedStart;
                if (shiftedStart < 0) {
                    counter->windowStart = 0;
                    startAfterMove = 0;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        } else if (x3_gMenuPad->stickRepeatedButtons & gListCursorPageJumpMasks[5]) {
            counter->movedPending = 1;
            startLimit = counter->lastItemIndex - counter->lastRowIndex;
            if (startAfterMove == startLimit) {
                endTarget = counter->lastItemIndex - startAfterMove;
                if (counter->cursorRow == endTarget) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = endTarget;
            } else {
                shiftedStart = startAfterMove + counter->lastRowIndex + 1;
                counter->windowStart = shiftedStart;
                if (startLimit < shiftedStart) {
                    counter->windowStart = startLimit;
                    startAfterMove = startLimit;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        }
        break;
    case 3:
        if ((x3_gMenuPad->repeatedButtons & gListCursorPageJumpMasks[2]) ||
            (x3_gMenuPad->stickRepeatedButtons & gListCursorPageJumpMasks[4])) {
            counter->movedPending = 1;
            if (startAfterMove == 0) {
                if (counter->cursorRow == 0) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = 0;
            } else {
                shiftedStart = startAfterMove - counter->lastRowIndex - 1;
                counter->windowStart = shiftedStart;
                if (shiftedStart < 0) {
                    counter->windowStart = 0;
                    startAfterMove = 0;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        }
        if ((x3_gMenuPad->repeatedButtons & gListCursorPageJumpMasks[3]) ||
            (x3_gMenuPad->stickRepeatedButtons & gListCursorPageJumpMasks[5])) {
            counter->movedPending = 1;
            startLimit = counter->lastItemIndex - counter->lastRowIndex;
            if (startAfterMove == startLimit) {
                endTarget = counter->lastItemIndex - startAfterMove;
                if (counter->cursorRow == endTarget) {
                    counter->movedPending = 0;
                }
                counter->cursorRow = endTarget;
            } else {
                shiftedStart = startAfterMove + counter->lastRowIndex + 1;
                counter->windowStart = shiftedStart;
                if (startLimit < shiftedStart) {
                    counter->windowStart = startLimit;
                    startAfterMove = startLimit;
                } else {
                    startAfterMove = shiftedStart;
                }
            }
        }
        break;
    }
    counter->position = startAfterMove + counter->cursorRow;
    if (counter->movedPending != 0) {
        x3_seVoiceStartDefault(1);
    }
    counter->movedPending = 0;
}

/* 1 when the party owns the item: the inventory holds itemId of category (itemCountGet), else the first nonzero
 * equipItemIsWorn result over the characters 1..7, then 13..16 (0 when nobody wears it). Nothing random in it. */
s32 x3_partyOwnsItem(s32 category, s32 itemId) {
    s32 index;
    s32 result;

    result = 0;
    if (x3_itemCountGet(category, itemId) != 0) {
        result = 1;
    } else {
        for (index = 0; index < 7; index++) {
            result = x3_equipItemIsWorn(index + 1, category, itemId);
            if (result != 0) {
                break;
            }
        }
        if (result != 0) {
            return result;
        }
        index = 0;
        while (index < 4) {
            result = x3_equipItemIsWorn(index + 13, category, itemId);
            index++;
            if (result != 0) {
                break;
            }
        }
        if (result != 0) {
            return result;
        }
    }
    return result;
}
