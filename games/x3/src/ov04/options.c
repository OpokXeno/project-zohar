/*
 * OV04 original TU 13: 0x00a9c918..0x00a9d408 (12 functions)
 */
#include "common.h"
#include "ov04/best_records.h"
#include "main/gameLoopRuntime.h"
#include "ov04/options.h"
#include "ov04/option_state.h"
#include "ov04/board.h"
#include "main/xgl_pad.h"
#include "main/mcSaveImage.h"
#include "x3_text.h"

/* HEADER include/main/xgl_pad.h (the same values; this file does not include it) */

/* Sets the default camera of board `board` of gBoardTable: focus (0, 4, 0), pitch 16, yaw 0, distance 1024. */
void x3_boardSetDefaultCamera(s16 board) {
    BoardImage *image = &x3_gBoardTable[board];

    image->cameraFocus.vector.x = 0.0f;
    image->cameraFocus.vector.y = 4.0f;
    image->cameraFocus.vector.z = 0.0f;
    image->cameraFocus.vector.w = 1.0f;
    image->cameraPitch = 16.0f;
    image->cameraYaw = 0.0f;
    image->cameraDistance = 1024.0f;
}

/* Copies boards 82..91 into gOptionWords.savedStages, then gOptionWords into the save image x3_gOptionSaveImage. */
void x3_optionStateSave(void) {
    s32 i;

    for (i = 0; i < OPTION_SAVED_BOARD_COUNT; i++) {
        /* kept: without the (s16) cast the object differs. */
        x3_gOptionWords.savedStages[i] = x3_gBoardTable[(s16)(i + OPTION_SAVED_BOARD_FIRST)];
    }
    /* kept: without the memcpy the object differs. */
    __builtin_memcpy(&x3_gOptionSaveImage, &x3_gOptionWords, sizeof(x3_gOptionWords));
}

/* Loads x3_gOptionSaveImage into gOptionWords, applies the unlocks, and copies the ten saved boards back to 82..91. */
void x3_optionStateLoad(void) {
    s32 i;

    __builtin_memcpy(&x3_gOptionWords, &x3_gOptionSaveImage, sizeof(x3_gOptionWords));
    x3_optionStateInitDefaults();
    x3_optionUnlocksUpdate(0);

    x3_gScreenModeControlStorage.cancelButtons = (x3_gOptionWords.confirmButton == PAD_CIRCLE) ? PAD_CROSS : PAD_CIRCLE;

    for (i = 0; i < OPTION_SAVED_BOARD_COUNT; i++) {
        s16 boardIndex = i + OPTION_SAVED_BOARD_FIRST;

        x3_gBoardTable[boardIndex] = x3_gOptionWords.savedStages[i];
        x3_gScreenModeControlStorage.stageCacheLoaded[boardIndex - 2] = 1;
    }
}

/* Resets the options of a new game, unless the flags say they were already initialized (flags bit 0):
   no boards saved, cell transforms cleared, empty titles and hints. */
void x3_optionStateInitDefaults(void) {
    s32 i;
    s32 stage;
    s32 cellGroup;
    s32 cellRow;
    s32 cellColumn;
    s32 liftIndex;
    BoardImage *board;

    if (x3_gOptionWords.flags & OPTION_FLAG_INITIALIZED) {
        return;
    }
    x3_gOptionWords.flags = OPTION_STAGE_ONMEMORY | 0x1201;
    x3_gOptionWords.cameraSpeed = 1;
    x3_gOptionWords.confirmButton = PAD_CIRCLE;
    x3_gScreenModeControlStorage.cancelButtons = PAD_CROSS;
    x3_gOptionWords.reverseCameraX = 0;
    x3_gOptionWords.reverseCameraY = 0;
    x3_bestRecordsClear();
    for (i = 0; i < 4; i++) {
        x3_gOptionWords.liftPad[i] = 0;
    }
    for (i = 0; i < 4; i++) {
        x3_gOptionWords.characterIndex[i] = i;
    }
    /* kept: a one-pass loop; a plain store to word 0 changes the object. */
    for (i = 0; i < 1; i++) {
        x3_gOptionWords.bitmapWords[i] = 0;
    }
    for (i = 0; i < 4; i++) {
        x3_optionCharacterBitSet(i);
    }
    for (i = 0; i < OPTION_STAGE_WORDS; i++) {
        x3_gOptionWords.bitmapWords[i + 1] = 0;
    }
    for (stage = 0; stage < OPTION_SAVED_BOARD_COUNT; stage++) {
        board = &x3_gOptionWords.savedStages[stage];
        for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
            for (cellRow = 0; cellRow < BOARD_ROWS; cellRow++) {
                for (cellColumn = 0; cellColumn < BOARD_COLUMNS; cellColumn++) {
                    board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0;
                    x3_gScreenModeControlStorage.cellTransforms[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = -1;
                }
            }
        }
        for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
            board->liftCoords[liftIndex].cellGroupIndex = board->liftCoords[liftIndex].rowIndex =
                board->liftCoords[liftIndex].columnIndex = 0;
            board->liftTravel[liftIndex] = LIFT_TRAVEL_NONE;
            board->liftDirection[liftIndex] = LIFT_DIRECTION_COLUMN_DOWN;
        }
        board->quota = 1;
        board->characterCount = 1;
        board->cameraFocus.vector.x = 8.5f;
        board->cameraFocus.vector.y = 1.5f;
        board->cameraFocus.vector.z = 11.5f;
        board->cameraPitch = -0.6285035f;
        board->cameraYaw = 0.3247778f;
        board->cameraDistance = 26.75998f;
        /* kept: plain strcpy changes the object. */
        __builtin_strcpy(board->title, x3_text(X3_TEXT_OV04_OPTIONS_EMPTY));
        __builtin_strcpy(board->hint, x3_text(X3_TEXT_OV04_OPTIONS_NOHINT));
    }
}

/* gOptionWords.bitmapWords holds one bit per index, 32 indices per word. Word 0 is the character bitmap and
   the stage bitmap starts at word 1. */
/* Returns whether character bit bitIndex (word 0 of the bitmap) is set. */
s32 x3_optionCharacterBitTest(s16 bitIndex) {
    s32 bitmapWordIndex;
    s32 bitMask;

    bitmapWordIndex = bitIndex / OPTION_BITS_PER_WORD;
    bitMask = 1 << bitIndex;
    return (x3_gOptionWords.bitmapWords[bitmapWordIndex] & bitMask) != 0;
}

/* Sets character bit bitIndex (word 0 of the bitmap). */
void x3_optionCharacterBitSet(s16 bitIndex) {
    s32 bitmapWordIndex;
    s32 *bitmapWordPtr;

    bitmapWordIndex = bitIndex / OPTION_BITS_PER_WORD;
    bitmapWordPtr = &x3_gOptionWords.bitmapWords[bitmapWordIndex];
    *bitmapWordPtr |= 1 << bitIndex;
}

/* Returns whether stage bit bitIndex (the bitmap from word 1) is set. */
s32 x3_optionStageBitTest(s16 bitIndex) {
    s32 bitmapWordIndex;
    s32 bitMask;

    bitmapWordIndex = bitIndex / OPTION_BITS_PER_WORD;
    bitMask = 1 << bitIndex;
    return (x3_gOptionWords.bitmapWords[bitmapWordIndex + 1] & bitMask) != 0;
}

/* Returns 1 when every stage bit from firstBit to lastBit is set; -1 means the first bit 0 and the last bit 99. */
s32 x3_optionStageBitRangeAllSet(s16 firstBit, s16 lastBit) {
    s16 limit = lastBit;
    s32 hasFirstBit = firstBit != -1;
    s32 bitIndex = 0;

    if (lastBit == -1) {
        limit = OPTION_STAGE_LAST_BIT;
    }
    if (hasFirstBit) {
        bitIndex = firstBit;
    }
    for (; bitIndex <= limit; bitIndex++) {
        if (x3_optionStageBitTest(bitIndex) == 0) {
            return 0;
        }
    }
    return 1;
}

/* Sets stage bit bitIndex (the bitmap from word 1). */
void x3_optionStageBitSet(s16 bitIndex) {
    s32 bitmapWordIndex;
    s32 *bitmapWordPtr;
    s32 *secondBitmap;

    bitmapWordIndex = bitIndex / OPTION_BITS_PER_WORD;
    /* kept: the base is written as - -1; the plain + 1 changes the object. */
    secondBitmap = x3_gOptionWords.bitmapWords - -1;
    bitmapWordPtr = &secondBitmap[bitmapWordIndex];
    *bitmapWordPtr |= 1 << bitIndex;
}

/* Clears stage bit bitIndex (the bitmap from word 1). */
void x3_optionStageBitClear(s16 bitIndex) {
    s32 bitmapWordIndex;
    s32 *bitmapWordPtr;
    s32 *secondBitmap;

    bitmapWordIndex = bitIndex / OPTION_BITS_PER_WORD;
    /* kept: the base is written as - -1; the plain + 1 changes the object. */
    secondBitmap = x3_gOptionWords.bitmapWords - -1;
    bitmapWordPtr = &secondBitmap[bitmapWordIndex];
    *bitmapWordPtr &= ~(1 << bitIndex);
}

/* Sets the stage bits from firstBit to lastBit, with the -1 defaults of optionStageBitRangeAllSet. */
void x3_optionStageBitRangeSet(s16 firstBit, s16 lastBit) {
    s16 limit = lastBit;
    s32 hasFirstBit = firstBit != -1;
    s32 bitIndex = 0;

    if (lastBit == -1) {
        limit = OPTION_STAGE_LAST_BIT;
    }
    if (hasFirstBit) {
        bitIndex = firstBit;
    }
    for (; bitIndex <= limit; bitIndex++) {
        x3_optionStageBitSet(bitIndex);
    }
}

/* Recomputes the unlock flags of gOptionWords.flags from the save progress (storyProgressGet); unlockAll 1 unlocks
   everything. Each unlock sets its character bits and the highest unlocked tier in
   gScreenModeControlStorage.unlockedStages. */
void x3_optionUnlocksUpdate(signed char unlockAll) {
    int progress = x3_storyProgressGet();

    if (x3_gOptionWords.flags & OPTION_MASTER_CODE) {
        x3_gCheatCodesEnabled = 1;
    }
    if (unlockAll == 1) {
        x3_gOptionWords.flags |= 0x8080;
        progress = 284;
    }
    if (progress >= 28) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUP_1;
    }
    if (progress >= 102) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUP_2;
    }
    if (progress >= 164) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUP_3;
    }
    if (progress >= 256) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUP_4;
    }
    if (progress >= 284) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUP_5;
    }
    if (x3_optionStageBitRangeAllSet(0, 49) == 1) {
        x3_gOptionWords.flags |= 0x40;
    }
    x3_gScreenModeControlStorage.unlockedStages = 1;
    if (x3_gOptionWords.flags & OPTION_UNLOCK_ALL) {
        x3_gOptionWords.flags |= OPTION_UNLOCK_GROUPS;
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_GROUP_1) {
        x3_optionCharacterBitSet(0);
        x3_optionCharacterBitSet(1);
        x3_optionCharacterBitSet(2);
        x3_optionCharacterBitSet(3);
        x3_optionCharacterBitSet(4);
        x3_optionCharacterBitSet(5);
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_GROUP_2) {
        x3_optionCharacterBitSet(6);
        x3_optionCharacterBitSet(8);
        x3_optionCharacterBitSet(9);
        x3_optionCharacterBitSet(10);
        x3_optionCharacterBitSet(11);
        x3_gScreenModeControlStorage.unlockedStages = 2;
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_GROUP_3) {
        x3_optionCharacterBitSet(12);
        x3_optionCharacterBitSet(13);
        x3_optionCharacterBitSet(14);
        x3_gScreenModeControlStorage.unlockedStages = 3;
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_GROUP_4) {
        x3_optionCharacterBitSet(7);
        x3_optionCharacterBitSet(15);
        x3_optionCharacterBitSet(16);
        x3_gScreenModeControlStorage.unlockedStages = 4;
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_GROUP_5) {
        x3_optionCharacterBitSet(17);
        x3_optionCharacterBitSet(18);
        x3_optionCharacterBitSet(19);
        x3_optionCharacterBitSet(20);
        x3_gScreenModeControlStorage.unlockedStages = 5;
    }
    if (x3_gOptionWords.flags & 0x40) {
        x3_gScreenModeControlStorage.unlockedStages = 6;
    }
    if (x3_gOptionWords.flags & OPTION_UNLOCK_ALL) {
        x3_gScreenModeControlStorage.unlockedStages = 10;
    }
}
