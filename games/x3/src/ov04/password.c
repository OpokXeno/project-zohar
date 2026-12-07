/*
 * OV04 original TU 12: 0x00a9a9d0..0x00a9c918 (14 functions)
 */
#include "common.h"
#include "ov04/libc.h"
#include "ov04/board_play.h"
#include "ov04/minigame_main.h"
#include "ov04/text_util.h"
#include "ov04/board.h"
#include "ov04/password.h"
#include "ov04/board_setup.h"
#include "ov04/options.h"

#define PASSWORD_BYTES 0x118 /* the longest packed board */

/* Packed codes of the stream: a single empty cell, or a run of empty cells with its length in one or two 4-bit fields.
 */
#define PASSWORD_CODE_EMPTY_CELL 0
#define PASSWORD_CODE_EMPTY_RUN_SHORT 1 /* the length, 2 to 15, in one 4-bit field */
#define PASSWORD_CODE_EMPTY_RUN_LONG 2  /* the length, 16 to 255, as a high and a low 4-bit field */
#define PASSWORD_RUN_MIN 2              /* shorter runs are written as single cells */
#define PASSWORD_RUN_NIBBLE 16          /* the value of one 4-bit field of a run length */
#define PASSWORD_RUN_LIMIT 256          /* runs of this length or more are not coded */
#define PASSWORD_RUN_MAX 0xFF           /* a run stops at this length */

/* Bit widths of the fields of the packed stream, in the order they are written. */
#define PASSWORD_BITS_PER_BYTE 8
#define PASSWORD_BITS_CODE 4
#define PASSWORD_BITS_LIFT_COUNT 4
#define PASSWORD_BITS_LIFT_GROUP 5  /* cellGroupIndex, 0..18 */
#define PASSWORD_BITS_LIFT_ROW 3    /* rowIndex, 0..7 */
#define PASSWORD_BITS_LIFT_COLUMN 5 /* columnIndex, 0..18 */
#define PASSWORD_BITS_LIFT_KIND 2
#define PASSWORD_BITS_LIFT_DIRECTION 3 /* LIFT_DIRECTION_* */
#define PASSWORD_BITS_LIFT_TRAVEL 3
#define PASSWORD_BITS_START_COUNT 2
#define PASSWORD_BITS_START_CELL 12 /* the cell index, 0 to 2887 */
#define PASSWORD_BITS_START_KIND 2
#define PASSWORD_BITS_COUNTER 7 /* board counterA and counterB */

/* The password text: two bytes per character, and a glyph table entry of 4 bytes (two characters) for each of the 256
   glyphs. Lines are wrapped at 20 characters. */
#define PASSWORD_CHAR_BYTES 2
#define PASSWORD_GLYPH_BYTES 4
#define PASSWORD_GLYPH_COUNT 256
#define PASSWORD_GLYPH_TEXT 0x24B /* text entry of the glyph table */
#define PASSWORD_CHECK_TEXT_BYTES 64
#define PASSWORD_LINE_CHARS 20
#define PASSWORD_LINE_BYTES 40   /* PASSWORD_LINE_CHARS characters */
#define PASSWORD_HEADER_BYTES 12 /* the fixed prefix of the wrapped text */

/* The ten password stages: their names are the text entries from PASSWORD_STAGE_TEXT_FIRST, and their stage index is
   the name number plus PASSWORD_STAGE_INDEX_BASE. */
#define PASSWORD_STAGE_COUNT 10
#define PASSWORD_STAGE_TEXT_FIRST 591
#define PASSWORD_STAGE_INDEX_BASE 0x3C

/* Packs board boardIndex into gPasswordData and writes its password text to text. The text is emptied when the board
   does not fit. */
void x3_boardPasswordTextBuild(s16 boardIndex, char *text) {
    s32 packedSize;

    packedSize = (x3_gLastPasswordSize = x3_boardPasswordEncode(boardIndex, x3_gPasswordData));
    if (packedSize < 0) {
        *x3_gPasswordTextBuffer = 0;
        return;
    }
    x3_boardPasswordToText(x3_gPasswordData, packedSize, text);
}

/* Packs a board into 4-bit codes: 0 an empty cell, 1 and 2 runs of them, 3 to 12 the cell kinds, then the lifts, the
   start cells and the counters as bit fields. Returns the length in bytes, -1 when it does not fit. */
s16 x3_boardPasswordEncode(s16 boardIndex, unsigned char *packedData) {
    unsigned char cellCodes[BOARD_CELL_COUNT];
    unsigned char packedCodes[BOARD_CELL_COUNT];
    s16 startCellKinds[8];
    s16 startCellIndices[8];
    s16 bitOffset = 0;
    s16 startCellCount = 0;
    s16 packedCodeCount = 0;
    s16 liftCount = 0;
    s16 cellKind;
    s32 cellCount =
        0; /* kept: one counter for the cells read and then for the run length (a second variable changes the match) */
    s32 cellCode;
    s32 i;
    s32 j;
    s32 k;
    s32 cellGroup;
    s32 cellRow;
    s32 cellColumn;
    s32 packedByteCount;
    BoardImage *board = &x3_gBoardTable[boardIndex];

    for (i = 0; i < PASSWORD_BYTES + 8; i++) {
        packedData[i] = 0;
    }
    for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
        for (cellRow = 0; cellRow < BOARD_ROWS; cellRow++) {
            for (cellColumn = 0; cellColumn < BOARD_COLUMNS; cellColumn++) {
                cellKind = board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)];
                switch (cellKind) {
                case 1: cellCode = 3; break;
                case 2: cellCode = 4; break;
                case 3: cellCode = 5; break;
                case 4: cellCode = 6; break;
                case 5: cellCode = 7; break;
                case 19: cellCode = 8; break;
                case 20: cellCode = 9; break;
                case 21: cellCode = 10; break;
                case 22: cellCode = 11; break;
                case 23: cellCode = 12; break;
                default:
                    cellCode = 0;
                    if (cellKind >= BOARD_CELL_START_FIRST && cellKind < BOARD_CELL_START_END) {
                        startCellIndices[startCellCount] = cellCount;
                        startCellKinds[startCellCount] = cellKind - BOARD_CELL_START_FIRST;
                        startCellCount++;
                    }
                    break;
                }
                cellCodes[cellCount] = cellCode;
                cellCount++;
            }
        }
    }
    for (i = 0; i < BOARD_CELL_COUNT; i++) {
        packedCodes[i] = 0;
    }
    for (i = 0; i < BOARD_CELL_COUNT; i++) {
        if (cellCodes[i] == PASSWORD_CODE_EMPTY_CELL) {
            cellCount = 0;
            for (j = i; j < BOARD_CELL_COUNT; j++) {
                if (cellCodes[j] != 0) {
                    break;
                }
                cellCount++;
                if (cellCount >= PASSWORD_RUN_MAX) {
                    break;
                }
            }
            /* kept: the do-while (0) keeps the branch layout of the original */
            do {
                if (cellCount == 1) {
                    packedCodes[packedCodeCount++] = PASSWORD_CODE_EMPTY_CELL;
                    break;
                }
                if (cellCount >= PASSWORD_RUN_MIN && cellCount < PASSWORD_RUN_NIBBLE) {
                    packedCodes[packedCodeCount++] = PASSWORD_CODE_EMPTY_RUN_SHORT;
                    i += cellCount - 1;
                    packedCodes[packedCodeCount++] = cellCount;
                    break;
                }
                if (cellCount >= PASSWORD_RUN_NIBBLE && cellCount < PASSWORD_RUN_LIMIT) {
                    packedCodes[packedCodeCount++] = PASSWORD_CODE_EMPTY_RUN_LONG;
                    packedCodes[packedCodeCount++] = cellCount / PASSWORD_RUN_NIBBLE;
                    packedCodes[packedCodeCount++] = cellCount % PASSWORD_RUN_NIBBLE;
                    i += cellCount - 1;
                    break;
                }
                exit(1);
            } while (0);
        } else {
            packedCodes[packedCodeCount++] = cellCodes[i];
        }
    }
    for (i = 0; i < packedCodeCount; i++) {
        x3_bitStreamWrite(packedCodes[i], PASSWORD_BITS_CODE, packedData, &bitOffset);
        if (bitOffset / PASSWORD_BITS_PER_BYTE >= PASSWORD_BYTES) {
            return -1;
        }
    }
    for (k = 0; k < LIFT_COUNT; k++) {
        if (board->liftTravel[k] != LIFT_TRAVEL_NONE) {
            liftCount++;
        }
    }
    x3_bitStreamWrite(liftCount, PASSWORD_BITS_LIFT_COUNT, packedData, &bitOffset);
    for (k = 0; k < LIFT_COUNT; k++) {
        if (board->liftTravel[k] != LIFT_TRAVEL_NONE) {
            x3_bitStreamWrite(board->liftCoords[k].cellGroupIndex, PASSWORD_BITS_LIFT_GROUP, packedData, &bitOffset);
            x3_bitStreamWrite(board->liftCoords[k].rowIndex, PASSWORD_BITS_LIFT_ROW, packedData, &bitOffset);
            x3_bitStreamWrite(board->liftCoords[k].columnIndex, PASSWORD_BITS_LIFT_COLUMN, packedData, &bitOffset);
            x3_bitStreamWrite(
                board->cells[BOARD_CELL_INDEX(board->liftCoords[k].cellGroupIndex, board->liftCoords[k].rowIndex,
                                              board->liftCoords[k].columnIndex)] -
                    BOARD_CELL_LIFT_FIRST,
                PASSWORD_BITS_LIFT_KIND, packedData, &bitOffset);
            x3_bitStreamWrite(board->liftDirection[k], PASSWORD_BITS_LIFT_DIRECTION, packedData, &bitOffset);
            x3_bitStreamWrite(board->liftTravel[k], PASSWORD_BITS_LIFT_TRAVEL, packedData, &bitOffset);
            if (bitOffset / PASSWORD_BITS_PER_BYTE >= PASSWORD_BYTES) {
                return -1;
            }
        }
    }
    /* The count has 2 bits: four start cells are written as 0 but all four entries follow (game behaviour, kept). */
    x3_bitStreamWrite(startCellCount, PASSWORD_BITS_START_COUNT, packedData, &bitOffset);
    for (j = 0; j < startCellCount; j++) {
        x3_bitStreamWrite(startCellIndices[j], PASSWORD_BITS_START_CELL, packedData, &bitOffset);
        x3_bitStreamWrite(startCellKinds[j], PASSWORD_BITS_START_KIND, packedData, &bitOffset);
        if (bitOffset / PASSWORD_BITS_PER_BYTE >= PASSWORD_BYTES) {
            return -1;
        }
    }
    x3_bitStreamWrite(board->quota, PASSWORD_BITS_COUNTER, packedData, &bitOffset);
    x3_bitStreamWrite(board->characterCount, PASSWORD_BITS_COUNTER, packedData, &bitOffset);
    if (bitOffset / PASSWORD_BITS_PER_BYTE >= PASSWORD_BYTES) {
        return -1;
    }
    if (bitOffset % PASSWORD_BITS_PER_BYTE != 0) {
        packedByteCount = bitOffset / PASSWORD_BITS_PER_BYTE + 1;
    } else {
        packedByteCount = bitOffset / PASSWORD_BITS_PER_BYTE;
    }
    /* kept: an empty loop over the byte count; removing it changes the emitted code */
    for (i = 0; i < packedByteCount; i++) {
    }
    return packedByteCount;
}

/* Writes a packed board as text, one entry of the glyph table per byte, with a check character after every line of 20
   and the number of check characters at the end. */
void x3_boardPasswordToText(unsigned char *packedBytes, s16 packedByteCount, unsigned char *text) {
    unsigned char checkText[PASSWORD_CHECK_TEXT_BYTES];
    s16 textLength = 0;
    s16 checkTextLength = 0;
    s16 lineSum = 0;
    s16 lineCharCount = 0;
    s16 textOffset;
    s16 nextCharOffset;
    unsigned char *glyphs = TEXT_ENTRY(PASSWORD_GLYPH_TEXT);
    s16 glyphOffset;
    s32 i;

    for (i = 0; i < packedByteCount; i++) {
        glyphOffset = packedBytes[i] * PASSWORD_GLYPH_BYTES;
        text[textLength++] = glyphs[glyphOffset];
        text[textLength++] = glyphs[glyphOffset + 1];
        if (glyphs[glyphOffset + 2] != '_') {
            text[textLength++] = glyphs[glyphOffset + 2];
        }
        if (glyphs[glyphOffset + 3] != '_') {
            text[textLength++] = glyphs[glyphOffset + 3];
        }
    }
    text[textLength] = 0;
    textOffset = 0;
    for (;;) {
        nextCharOffset = -1;
        if (textOffset < strlen(text) - PASSWORD_CHAR_BYTES) {
            nextCharOffset = textOffset + PASSWORD_CHAR_BYTES;
        }
        lineSum += x3_textFindChar(glyphs, text + textOffset);
        lineCharCount++;
        if (nextCharOffset == -1 ||
            (x3_textIsNoLineStartChar(text + nextCharOffset) == 0 && lineCharCount >= PASSWORD_LINE_CHARS)) {
            glyphOffset = lineSum % PASSWORD_GLYPH_COUNT * PASSWORD_GLYPH_BYTES;
            checkText[checkTextLength++] = glyphs[glyphOffset];
            checkText[checkTextLength++] = glyphs[glyphOffset + 1];
            if (glyphs[glyphOffset + 2] != '_') {
                checkText[checkTextLength++] = glyphs[glyphOffset + 2];
            }
            if (glyphs[glyphOffset + 3] != '_') {
                checkText[checkTextLength++] = glyphs[glyphOffset + 3];
            }
            checkText[checkTextLength] = 0;
            lineCharCount = 0;
            lineSum = 0;
        }
        if (textOffset < strlen(text) - PASSWORD_CHAR_BYTES) {
            textOffset += PASSWORD_CHAR_BYTES;
        } else {
            break;
        }
    }
    glyphOffset = strlen(checkText) / PASSWORD_CHAR_BYTES * PASSWORD_GLYPH_BYTES;
    checkText[checkTextLength++] = glyphs[glyphOffset];
    checkText[checkTextLength++] = glyphs[glyphOffset + 1];
    if (glyphs[glyphOffset + 2] != '_') {
        checkText[checkTextLength++] = glyphs[glyphOffset + 2];
    }
    if (glyphs[glyphOffset + 3] != '_') {
        checkText[checkTextLength++] = glyphs[glyphOffset + 3];
    }
    checkText[checkTextLength] = 0;
    strcat(text, checkText);
}

/* Loads the board of a password into board boardIndex: one of the ten stage names of the text table or a packed
   board. Returns 0 when the password is wrong. */
s32 x3_boardPasswordEnter(s16 boardIndex, char *text) {
    s32 i;
    s16 stageIndex;

    for (i = 0; i < PASSWORD_STAGE_COUNT; i++) {
        if (strcmp(text, TEXT_ENTRY(i + PASSWORD_STAGE_TEXT_FIRST)) == 0) {
            i += PASSWORD_STAGE_INDEX_BASE;
            stageIndex = i;
            x3_boardClear(0);
            x3_boardLoadStageFile(0, stageIndex);
            x3_boardModelsCreate(0);
            return 1;
        }
    }
    x3_gPasswordWrongText[0] = 0;
    x3_gPasswordWrongCheck[0] = 0;
    if ((x3_gLastPasswordSize = x3_boardPasswordFromText(text, x3_gPasswordData)) < 0) {
        return 0;
    }
    x3_boardPasswordDecode(x3_gPasswordData, boardIndex);
    x3_boardSetDefaultCamera(boardIndex);
    return 1;
}

/* Unpacks what boardPasswordEncode packs. */
void x3_boardPasswordDecode(unsigned char *packedData, s16 boardIndex) {
    s16 bitOffset = 0;
    s16 cellGroup = 0;
    s16 cellRow = 0;
    s16 cellColumn = 0;
    BoardImage *board = &x3_gBoardTable[boardIndex];
    s16 sectionCount; /* kept: one counter for the lift list, then the start-cell list */
    s16 liftKind;
    s16 cellCount;
    s16 cellCountHigh;
    s16 startCellIndex;
    s32 i;
    s32 j;
    s32 k;
    s32 done = 0;

    do {
        switch ((s16)x3_bitStreamRead(PASSWORD_BITS_CODE, packedData, &bitOffset)) {
        case PASSWORD_CODE_EMPTY_CELL: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0; break;
        case PASSWORD_CODE_EMPTY_RUN_SHORT:
            cellCount = x3_bitStreamRead(PASSWORD_BITS_CODE, packedData, &bitOffset);
            if (x3_boardCoordAdvance(&cellGroup, &cellRow, &cellColumn, cellCount - 1) == 1) {
                done = 1;
            }
            break;
        case PASSWORD_CODE_EMPTY_RUN_LONG:
            cellCountHigh = x3_bitStreamRead(PASSWORD_BITS_CODE, packedData, &bitOffset);
            cellCount =
                x3_bitStreamRead(PASSWORD_BITS_CODE, packedData, &bitOffset) + cellCountHigh * PASSWORD_RUN_NIBBLE;
            if (x3_boardCoordAdvance(&cellGroup, &cellRow, &cellColumn, cellCount - 1) == 1) {
                done = 1;
            }
            break;
        case 3: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 1; break;
        case 4: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 2; break;
        case 5: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 3; break;
        case 6: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 4; break;
        case 7: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 5; break;
        case 8: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0x13; break;
        case 9: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0x14; break;
        case 10: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0x15; break;
        case 11: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0x16; break;
        case 12: board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] = 0x17; break;
        case 13:
        case 14:
        case 15: break; /* unused */
        }
        if (x3_boardCoordAdvance(&cellGroup, &cellRow, &cellColumn, 1) == 1) {
            done = 1;
        }
    } while (done != 1);
    sectionCount = x3_bitStreamRead(PASSWORD_BITS_LIFT_COUNT, packedData, &bitOffset);
    for (i = 0; i < sectionCount; i++) {
        board->liftCoords[i].cellGroupIndex = x3_bitStreamRead(PASSWORD_BITS_LIFT_GROUP, packedData, &bitOffset);
        board->liftCoords[i].rowIndex = x3_bitStreamRead(PASSWORD_BITS_LIFT_ROW, packedData, &bitOffset);
        board->liftCoords[i].columnIndex = x3_bitStreamRead(PASSWORD_BITS_LIFT_COLUMN, packedData, &bitOffset);
        liftKind = x3_bitStreamRead(PASSWORD_BITS_LIFT_KIND, packedData, &bitOffset);
        board->cells[BOARD_CELL_INDEX(board->liftCoords[i].cellGroupIndex, board->liftCoords[i].rowIndex,
                                      board->liftCoords[i].columnIndex)] = liftKind + BOARD_CELL_LIFT_FIRST;
        board->liftDirection[i] = x3_bitStreamRead(PASSWORD_BITS_LIFT_DIRECTION, packedData, &bitOffset);
        board->liftTravel[i] = x3_bitStreamRead(PASSWORD_BITS_LIFT_TRAVEL, packedData, &bitOffset);
        for (j = 1; j < board->liftTravel[i]; j++) {
            board->cells[(board->liftCoords[i].cellGroupIndex + x3_gDirectionCellStepX[board->liftDirection[i]] * j) *
                             (BOARD_ROWS * BOARD_COLUMNS) +
                         ((board->liftCoords[i].rowIndex + x3_gDirectionCellStepY[board->liftDirection[i]] * j) *
                              BOARD_COLUMNS +
                          (board->liftCoords[i].columnIndex + x3_gDirectionCellStepZ[board->liftDirection[i]] * j))] =
                BOARD_CELL_LIFT_RAIL;
        }
        board->cells[(board->liftCoords[i].cellGroupIndex +
                      x3_gDirectionCellStepX[board->liftDirection[i]] * board->liftTravel[i]) *
                         (BOARD_ROWS * BOARD_COLUMNS) +
                     ((board->liftCoords[i].rowIndex +
                       x3_gDirectionCellStepY[board->liftDirection[i]] * board->liftTravel[i]) *
                          BOARD_COLUMNS +
                      (board->liftCoords[i].columnIndex +
                       x3_gDirectionCellStepZ[board->liftDirection[i]] * board->liftTravel[i]))] =
            liftKind + BOARD_CELL_LIFT_END_FIRST;
    }
    sectionCount = x3_bitStreamRead(PASSWORD_BITS_START_COUNT, packedData, &bitOffset);
    for (k = 0; k < sectionCount; k++) {
        startCellIndex = x3_bitStreamRead(PASSWORD_BITS_START_CELL, packedData, &bitOffset);
        cellGroup = startCellIndex / (BOARD_ROWS * BOARD_COLUMNS);
        cellRow = startCellIndex / BOARD_COLUMNS % BOARD_ROWS;
        cellColumn = startCellIndex % BOARD_COLUMNS;
        board->cells[BOARD_CELL_INDEX(cellGroup, cellRow, cellColumn)] =
            x3_bitStreamRead(PASSWORD_BITS_START_KIND, packedData, &bitOffset) + BOARD_CELL_START_FIRST;
    }
    board->quota = x3_bitStreamRead(PASSWORD_BITS_COUNTER, packedData, &bitOffset);
    board->characterCount = x3_bitStreamRead(PASSWORD_BITS_COUNTER, packedData, &bitOffset);
}

/* Moves (cellGroup, cellRow, cellColumn) on by steps cells in board order. Returns 1 when that passes the last cell. */
s32 x3_boardCoordAdvance(s16 *cellGroup, s16 *cellRow, s16 *cellColumn, s16 steps) {
    s16 currentCellGroup = *cellGroup;
    s16 currentRow = *cellRow;
    s16 currentColumn = *cellColumn;
    s32 reachedEnd = 0;
    s32 i;

    for (i = 0; i < steps; i++) {
        currentColumn++;
        if (currentColumn >= BOARD_COLUMNS) {
            currentColumn = 0;
            currentRow++;
        }
        if (currentRow >= BOARD_ROWS) {
            currentRow = 0;
            currentCellGroup++;
        }
        if (currentCellGroup >= BOARD_CELL_GROUPS) {
            reachedEnd = 1;
            break;
        }
    }
    *cellGroup = currentCellGroup;
    *cellRow = currentRow;
    *cellColumn = currentColumn;
    return reachedEnd;
}

/* Reads password text back into bytes and checks the characters of every line. Returns the length in bits, or -1 with
   the wrong part in gPasswordWrongText and gPasswordWrongCheck. */
s32 x3_boardPasswordFromText(unsigned char *text, unsigned char *packedBytes) {
    unsigned char firstChar[16];
    unsigned char secondChar[16];
    s16 lineSums[16];
    unsigned char checkText[PASSWORD_CHECK_TEXT_BYTES];
    unsigned char *textCopy = x3_gPasswordText;
    unsigned char *glyphs = TEXT_ENTRY(PASSWORD_GLYPH_TEXT);
    s16 bitCount = 0;
    s16 scanOffset = 0;
    s16 lineStart;
    s16 lineIndex = 0;
    s16 lineLength;
    s16 lineSum;
    s16 nextCharOffset;
    s16 glyphIndex;
    s32 noLineStart;
    s16 byteLength;
    s32 readCharOffset = 0;
    s32 checkCharCount;
    s32 lineCount;
    s32 i;

    strcpy(textCopy, text);
    firstChar[0] = textCopy[0];
    firstChar[1] = textCopy[1];
    secondChar[0] = textCopy[2];
    secondChar[1] = textCopy[3];
    while (firstChar[0] != 0) {
        noLineStart = x3_textIsNoLineStartChar(secondChar);
        glyphIndex = 0;
        if (noLineStart == 0) {
            for (i = 0; i < PASSWORD_GLYPH_COUNT; i++) {
                if (firstChar[0] == glyphs[i * PASSWORD_GLYPH_BYTES] &&
                    firstChar[1] == glyphs[i * PASSWORD_GLYPH_BYTES + 1] &&
                    glyphs[i * PASSWORD_GLYPH_BYTES + 2] == '_' && glyphs[i * PASSWORD_GLYPH_BYTES + 3] == '_') {
                    glyphIndex = i;
                    break;
                }
            }
            readCharOffset += PASSWORD_CHAR_BYTES;
        } else {
            for (i = 0; i < PASSWORD_GLYPH_COUNT; i++) {
                if (firstChar[0] == glyphs[i * PASSWORD_GLYPH_BYTES] &&
                    firstChar[1] == glyphs[i * PASSWORD_GLYPH_BYTES + 1] &&
                    secondChar[0] == glyphs[i * PASSWORD_GLYPH_BYTES + 2] &&
                    secondChar[1] == glyphs[i * PASSWORD_GLYPH_BYTES + 3]) {
                    glyphIndex = i;
                    break;
                }
            }
            readCharOffset += PASSWORD_GLYPH_BYTES;
        }
        packedBytes[bitCount / PASSWORD_BITS_PER_BYTE] = glyphIndex;
        bitCount += PASSWORD_BITS_PER_BYTE;
        firstChar[0] = textCopy[readCharOffset];
        firstChar[1] = textCopy[readCharOffset + 1];
        secondChar[0] = textCopy[readCharOffset + 2];
        secondChar[1] = textCopy[readCharOffset + 3];
    }
    byteLength = bitCount / PASSWORD_BITS_PER_BYTE;
    checkCharCount = packedBytes[byteLength - 1];
    if (checkCharCount >= strlen(textCopy) - 1) {
        strcpy(x3_gPasswordWrongText, textCopy);
        return -1;
    }
    x3_textCopyRange(checkText, textCopy, strlen(textCopy) - checkCharCount * PASSWORD_CHAR_BYTES - PASSWORD_CHAR_BYTES,
                     strlen(textCopy) - 1);
    textCopy[strlen(textCopy) - checkCharCount * PASSWORD_CHAR_BYTES - PASSWORD_CHAR_BYTES] = 0;
    lineCount = x3_textCountLineStartChars(checkText);
    for (i = 0; i < lineCount - 1; i++) {
        /* kept: one variable for the check count and then the index of the line sums (a second one changes the match)
         */
        checkCharCount = byteLength - lineCount + i;
        lineSums[i] = packedBytes[checkCharCount];
    }
    lineStart = 0;
    lineSum = 0;
    lineLength = 0;
    for (;;) {
        nextCharOffset = -1;
        if (scanOffset < strlen(textCopy) - PASSWORD_CHAR_BYTES) {
            nextCharOffset = scanOffset + PASSWORD_CHAR_BYTES;
        }
        lineSum += x3_textFindChar(glyphs, textCopy + scanOffset);
        lineLength++;
        if (nextCharOffset == -1 ||
            (x3_textIsNoLineStartChar(textCopy + nextCharOffset) == 0 && lineLength >= PASSWORD_LINE_CHARS)) {
            lineSum = lineSum % PASSWORD_GLYPH_COUNT;
            if (lineSums[lineIndex] != lineSum) {
                x3_textCopyRange(x3_gPasswordWrongText, textCopy, lineStart, scanOffset + 1);
                strcpy(x3_gPasswordWrongCheck, checkText);
                return -1;
            }
            lineLength = 0;
            lineSum = 0;
            lineStart = scanOffset + PASSWORD_CHAR_BYTES;
            lineIndex++;
        }
        if (scanOffset < strlen(textCopy) - PASSWORD_CHAR_BYTES) {
            scanOffset += PASSWORD_CHAR_BYTES;
        } else {
            break;
        }
    }
    return bitCount;
}

/* Appends the low bitCount bits of bitField to streamBytes at *bitOffset, least significant bit first. */
void x3_bitStreamWrite(s32 bitField, s16 bitCount, unsigned char *streamBytes, s16 *bitOffset) {
    s16 bitPosition = *bitOffset;
    s32 i;
    s32 bitValue;

    if (bitCount == 0) {
        return;
    }
    for (i = 0; i < bitCount; i++) {
        bitValue = (bitField / (s32)ZGS_DOUBLE(pow(2.0, i))) & 1;
        streamBytes[bitPosition / PASSWORD_BITS_PER_BYTE] |=
            bitValue * (s32)ZGS_DOUBLE(pow(2.0, bitPosition % PASSWORD_BITS_PER_BYTE));
        bitPosition++;
    }
    *bitOffset = bitPosition;
}

/* Reads bitCount bits from streamBytes at *bitOffset, least significant bit first, and advances *bitOffset. */
s32 x3_bitStreamRead(s16 bitCount, unsigned char *streamBytes, s16 *bitOffset) {
    s16 bitPosition = *bitOffset;
    s32 i;
    s32 bitFieldValue = 0;

    for (i = 0; i < bitCount; i++) {
        bitFieldValue |= ((streamBytes[bitPosition / PASSWORD_BITS_PER_BYTE] /
                           (s32)ZGS_DOUBLE(pow(2.0, bitPosition % PASSWORD_BITS_PER_BYTE))) &
                          1) *
                         (s32)ZGS_DOUBLE(pow(2.0, i));
        bitPosition++;
    }
    *bitOffset = bitPosition;
    return bitFieldValue;
}

/* The byte offset of the character at (column, row) of text wrapped at 20 characters, or of its end. */
s16 x3_textOffsetOfPosition(char *text, s16 column, s16 row) {
    s16 textByteOffset = 0;
    s16 currentColumn = 0;
    s16 currentRow = 0;

    for (;;) {
        if (text[textByteOffset] == 0) {
            return textByteOffset;
        }
        if (currentColumn == column && currentRow == row) {
            return textByteOffset;
        }
        currentColumn++;
        textByteOffset += PASSWORD_CHAR_BYTES;
        if (currentColumn >= PASSWORD_LINE_CHARS && x3_textIsNoLineStartChar(text + textByteOffset) == 0) {
            currentRow++;
            currentColumn = 0;
        }
    }
}

/* The column and row of the character at targetTextOffset in text wrapped at 20 characters (the inverse of
   textOffsetOfPosition). */
void x3_textPositionOfOffset(char *text, s16 *column, s16 *row, s16 targetTextOffset) {
    s16 textByteOffset = 0;
    s16 currentColumn = 0;
    s16 currentRow = 0;

    while (text[textByteOffset] != 0 && textByteOffset != targetTextOffset) {
        currentColumn++;
        textByteOffset += PASSWORD_CHAR_BYTES;
        if (currentColumn >= PASSWORD_LINE_CHARS && x3_textIsNoLineStartChar(text + textByteOffset) == 0) {
            currentRow++;
            currentColumn = 0;
        }
    }
    *column = currentColumn;
    *row = currentRow;
}

/* 1 when text has a character at (column, row) of the 20-character wrapping (and always at (0, 0)), 0 when the text
   ends before it. */
s32 x3_textHasPosition(char *text, s16 column, s16 row) {
    s16 currentColumn = 0;
    s16 textByteOffset = 0;
    s16 currentRow = 0;

    if (column == 0 && row == 0) {
        return 1;
    }
    for (;;) {
        if (currentColumn == column && currentRow == row) {
            return 1;
        }
        if (text[textByteOffset] == 0) {
            return 0;
        }
        currentColumn++;
        textByteOffset += PASSWORD_CHAR_BYTES;
        if (currentColumn >= PASSWORD_LINE_CHARS && x3_textIsNoLineStartChar(text + textByteOffset) == 0) {
            currentRow++;
            currentColumn = 0;
        }
    }
}

/* Counts the 2-byte characters of text that may start a line (textIsNoLineStartChar is 0). */
s16 x3_textCountLineStartChars(char *text) {
    s32 textByteOffset;
    s16 lineStartCount = 0;

    for (textByteOffset = 0; textByteOffset < strlen(text); textByteOffset += PASSWORD_CHAR_BYTES) {
        if (x3_textIsNoLineStartChar(text + textByteOffset) == 0) {
            lineStartCount++;
        }
    }
    return lineStartCount;
}

/* Copies passwordText into wrappedText after a fixed 12-byte prefix, breaking lines with the two characters \n after 40
   bytes where a line may start. Then marks the strings gPasswordWrongText and gPasswordWrongCheck where they occur in
   wrappedText. */
void x3_textFormatWrapped(unsigned char *passwordText, char *wrappedText) {
    s16 wrappedOffset = PASSWORD_HEADER_BYTES;
    s16 lineBytes = 1;
    s16 passwordOffset = 0;
    s16 matchEnd;
    s16 matchStart;

    /* kept: __builtin_memcpy of the constant 12 bytes is the inline copy the original emits */
    __builtin_memcpy(wrappedText, "<s0>$prop0;", PASSWORD_HEADER_BYTES);
    wrappedText[PASSWORD_HEADER_BYTES - 1] = passwordText[0];
    while (passwordText[passwordOffset] != 0) {
        wrappedText[wrappedOffset++] = passwordText[passwordOffset + 1];
        lineBytes++;
        if (lineBytes >= PASSWORD_LINE_BYTES &&
            x3_textIsNoLineStartChar(passwordText + passwordOffset + PASSWORD_CHAR_BYTES) == 0) {
            wrappedText[wrappedOffset++] = '\\';
            lineBytes = 0;
            wrappedText[wrappedOffset++] = 'n';
        }
        passwordOffset += PASSWORD_CHAR_BYTES;
        wrappedText[wrappedOffset++] = passwordText[passwordOffset];
        lineBytes++;
    }
    if (strlen(x3_gPasswordWrongText) != 0) {
        matchStart = x3_textFindSkippingAscii(wrappedText, x3_gPasswordWrongText, &matchEnd);
        if (matchStart != -1) {
            x3_textInsert(wrappedText, "$colc0c0c0;", matchEnd + 1, -1);
            x3_textInsert(wrappedText, "$col6060c0;", matchStart, -1);
        }
    }
    if (strlen(x3_gPasswordWrongCheck) != 0) {
        matchStart = x3_textFindSkippingAscii(wrappedText, x3_gPasswordWrongCheck, &matchEnd);
        if (matchStart != -1) {
            x3_textInsert(wrappedText, "$colc0c0c0;", matchEnd + 1, -1);
            x3_textInsert(wrappedText, "$col6060c0;", matchStart, -1);
        }
    }
}

/* Password check state: the size of the last packed board and the wrong line and check text of the last check. */
s16 x3_gLastPasswordSize = 0;
char x3_gPasswordWrongText[48] = {0};
char x3_gPasswordWrongCheck[44] = {0};
