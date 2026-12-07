/*
 * OV04 original TU 3: 0x00a864a8..0x00a870a8 (4 functions)
 */
#include "common.h"
#include "ov04/board_setup.h"
#include "ov04/get.h"
#include "ov04/board.h"
#include "ov04/board_play.h"
#include "ov04/minigame_main.h"
#include "ov04/option_state.h"
#include "main/gameLoop.h"
#include "ov04/work_area.h"

/* The number of boards in gBoardTable (boardClear with -1 empties all of them). */
/* The cell kind of the rail cells that a lift travels along (boardModelsCreate, boardCellTransformSetup). */
/* The interior of the board that a shift keeps the cells in: groups and columns 1..17, rows 1..7 (boardShift). */
/* boardPlaceRandomBlocks puts this many cells of kind 1 on the board. */

/* Empties board boardIndex of gBoardTable, or all 102 boards with -1, and resets the editor cursor. */
void x3_boardClear(s16 boardIndex) {
    s32 firstBoard;
    s16 endBoard;
    s32 i;
    s32 cellGroup;
    s32 row;
    s32 column;
    s32 lift;
    BoardImage *board;

    if (boardIndex == -1) {
        firstBoard = 0;
        endBoard = BOARD_COUNT;
    } else {
        firstBoard = boardIndex;
        endBoard = boardIndex + 1;
    }
    for (i = firstBoard; i < endBoard; i++) {
        board = &x3_gBoardTable[i];
        for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
            for (row = 0; row < BOARD_ROWS; row++) {
                for (column = 0; column < BOARD_COLUMNS; column++) {
                    board->cells[BOARD_CELL_INDEX(cellGroup, row, column)] = 0;
                    x3_gScreenModeControlStorage.cellTransforms[BOARD_CELL_INDEX(cellGroup, row, column)] = -1;
                }
            }
        }
        for (lift = 0; lift < LIFT_COUNT; lift++) {
            board->liftCoords[lift].cellGroupIndex = board->liftCoords[lift].rowIndex =
                board->liftCoords[lift].columnIndex = 0;
            board->liftTravel[lift] = -1;
            board->liftDirection[lift] = LIFT_DIRECTION_COLUMN_DOWN;
        }
        board->quota = 1;
        board->characterCount = 1;
    }
    x3_gScreenModeControlStorage.cursor.cellGroupIndex = 9;
    x3_gScreenModeControlStorage.cursor.rowIndex = 4;
    x3_gScreenModeControlStorage.cursor.columnIndex = 9;
    x3_gScreenModeControlStorage.target = x3_gScreenModeControlStorage.cursor;
    x3_gScreenModeControlStorage.lastMessage = -1;
    x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
    x3_gScreenModeControlStorage.blockAndGoalCount = 0;
    x3_gScreenModeControlStorage.startCount = 0;
    x3_gScreenModeControlStorage.goalCount = 0;
    x3_gScreenModeControlStorage.inputDelayTicks = 0;
    /* Slots 6 up to the moving actors; not sure what slot 6 holds. */
    for (i = 6; i < MOVING_ACTOR_TRANSFORM_FIRST; i++) {
        x3_gTransformPool->slots[i].kind = -1;
    }
}

/* Puts 16 cells of kind 1 at random positions of board boardIndex (a position may be drawn twice). */
void x3_boardPlaceRandomBlocks(s16 boardIndex) {
    BoardImage *board = &x3_gBoardTable[boardIndex];
    s16 cellGroup;
    s16 row;
    s16 column;
    s32 i;

    for (i = PLACED_RANDOM_BLOCK_COUNT - 1; i >= 0; i--) {
        cellGroup = x3_Get_Rnd(0, BOARD_CELL_GROUPS - 1);
        row = x3_Get_Rnd(0, BOARD_ROWS - 1);
        column = x3_Get_Rnd(0, BOARD_COLUMNS - 1);
        board->cells[BOARD_CELL_INDEX(cellGroup, row, column)] = 1;
    }
}

/* Creates the models of board boardIndex (its cells and lifts), counts the blocks and goals (placedKindAD), the goals
   (placedKindD) and the starts (placedKindC), and checks the master code pattern. */
void x3_boardModelsCreate(s16 boardIndex) {
    BoardImage *board = &x3_gBoardTable[boardIndex];
    EntryCoord coord;
    s16 cellGroup;
    s16 row;
    s16 column;
    s16 lift;
    s16 travelStep;
    s16 railSlot;
    s16 cell;

    x3_gScreenModeControlStorage.blockAndGoalCount = 0;
    x3_gScreenModeControlStorage.startCount = 0;
    x3_gScreenModeControlStorage.goalCount = 0;
    for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
        for (row = 0; row < BOARD_ROWS; row++) {
            for (column = 0; column < BOARD_COLUMNS; column++) {
                cell = board->cells[BOARD_CELL_INDEX(cellGroup, row, column)];
                if (!(cell >= 6 && cell <= 13)) {
                    if (CELL_KIND_ENTRY(cell)->modelKind != -1) {
                        coord.cellGroupIndex = cellGroup;
                        coord.rowIndex = row;
                        coord.columnIndex = column;
                        x3_boardCellModelCreate(&coord);
                        if (cell >= 1 && cell <= 5) {
                            x3_gScreenModeControlStorage.blockAndGoalCount++;
                        }
                        if (cell >= 19 && cell <= 23) {
                            x3_gScreenModeControlStorage.blockAndGoalCount++;
                            x3_gScreenModeControlStorage.goalCount++;
                        }
                        if (cell >= 14 && cell <= 18) {
                            x3_gScreenModeControlStorage.startCount++;
                        }
                    }
                }
            }
        }
    }
    for (lift = 0; lift < LIFT_COUNT; lift++) {
        if (board->liftTravel[lift] == -1) {
            continue;
        }
        cell = board->cells[BOARD_CELL_INDEX(board->liftCoords[lift].cellGroupIndex, board->liftCoords[lift].rowIndex,
                                             board->liftCoords[lift].columnIndex)];
        railSlot = LIFT_RAIL_FIRST_SLOT + lift * LIFT_RAIL_SLOTS;
        coord = board->liftCoords[lift];
        for (travelStep = 0; travelStep < board->liftTravel[lift]; travelStep++) {
            coord.cellGroupIndex += x3_gDirectionCellStepX[board->liftDirection[lift]];
            coord.rowIndex += x3_gDirectionCellStepY[board->liftDirection[lift]];
            coord.columnIndex += x3_gDirectionCellStepZ[board->liftDirection[lift]];
            x3_boardCellTransformSetup(railSlot + 1 + travelStep, &coord, CELL_KIND_RAIL);
            board->cells[BOARD_CELL_INDEX(coord.cellGroupIndex, coord.rowIndex, coord.columnIndex)] = CELL_KIND_RAIL;
        }
        x3_boardCellTransformSetup(railSlot, &board->liftCoords[lift], CELL_KIND_RAIL);
        x3_boardCellTransformSetup(LIFT_FIRST_SLOT + lift, &board->liftCoords[lift], cell);
        x3_boardCellTransformSetup(LIFT_GHOST_FIRST_SLOT + lift, &coord, cell);
        x3_gTransformPool->slots[LIFT_GHOST_FIRST_SLOT + lift].opacity = 0.5f; /* half transparent: 1 is opaque */
    }
    /* Master code: kinds 6, 7 and 8 are each set again on a second cell, and kind 9 sits at (5, 3, 6). */
    if ((GAME_LOOP_BLOCK->loopFlags & 0x8000000) && board->cells[BOARD_CELL_INDEX(4, 3, 1)] == 6 &&
        board->cells[BOARD_CELL_INDEX(9, 4, 1)] == 7 && board->cells[BOARD_CELL_INDEX(9, 3, 5)] == 8 &&
        board->cells[BOARD_CELL_INDEX(5, 3, 6)] == 9 &&
        board->cells[BOARD_CELL_INDEX(4, 2, 10)] == board->cells[BOARD_CELL_INDEX(4, 3, 1)] &&
        board->cells[BOARD_CELL_INDEX(4, 3, 14)] == board->cells[BOARD_CELL_INDEX(9, 4, 1)] &&
        board->cells[BOARD_CELL_INDEX(6, 4, 17)] == board->cells[BOARD_CELL_INDEX(9, 3, 5)]) {
        x3_gOptionWords.flags |= OPTION_MASTER_CODE;
    }
    x3_messageCloseKind(0x12);
    x3_messageCloseKind(0x15);
}

/* Moves the whole board one cell in direction, or shows message 0x22E when a cell would leave it. */
void x3_boardShift(s16 direction) {
    BoardImage *board = x3_gBoardTable;
    BoardImage *spareBoard = x3_gSpareBoard;
    s16 cellGroup;
    s16 row;
    s16 column;
    s16 liftIndex;
    s16 transformSlotIndex;
    s32 destinationBoardOffset;
    s32 destCellGroup;
    s32 destRow;
    s32 destColumn;
    s32 blocked = 0;

    /* The shift is refused when a cell with a value would leave the interior: groups and columns 1..17, rows 1..7. */
    for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
        for (row = 0; row < BOARD_ROWS; row++) {
            for (column = 0; column < BOARD_COLUMNS; column++) {
                if (board->cells[BOARD_CELL_INDEX(cellGroup, row, column)] != 0) {
                    if (cellGroup + x3_gDirectionCellStepX[direction] < 1 ||
                        cellGroup + x3_gDirectionCellStepX[direction] > BOARD_INTERIOR_LAST_GROUP) {
                        blocked = 1;
                        break;
                    }
                    if (row + x3_gDirectionCellStepY[direction] < 1 ||
                        row + x3_gDirectionCellStepY[direction] > BOARD_INTERIOR_LAST_ROW) {
                        blocked = 1;
                        break;
                    }
                    if (column + x3_gDirectionCellStepZ[direction] < 1 ||
                        column + x3_gDirectionCellStepZ[direction] > BOARD_INTERIOR_LAST_COLUMN) {
                        blocked = 1;
                        break;
                    }
                }
            }
            if (blocked == 1) {
                break;
            }
        }
        if (blocked == 1) {
            break;
        }
    }
    if (blocked == 1) {
        x3_boardEditorShowMessage(0x22E);
        return;
    }
    for (cellGroup = 0; cellGroup < BOARD_CELL_GROUPS; cellGroup++) {
        for (row = 0; row < BOARD_ROWS; row++) {
            for (column = 0; column < BOARD_COLUMNS; column++) {
                spareBoard->cells[BOARD_CELL_INDEX(cellGroup, row, column)] =
                    board->cells[BOARD_CELL_INDEX(cellGroup, row, column)];
            }
        }
    }
    for (cellGroup = 1; cellGroup < BOARD_CELL_GROUPS - 1; cellGroup++) {
        for (row = 1; row < BOARD_ROWS; row++) {
            for (column = 1; column < BOARD_COLUMNS - 1; column++) {
                destColumn = (column + x3_gDirectionCellStepZ[direction] + 16) % 17;
                destRow = (row + x3_gDirectionCellStepY[direction] + 6) % 7;
                destCellGroup = (cellGroup + x3_gDirectionCellStepX[direction] + 16) % 17;
                /* kept: the byte offset is computed first, row and column, then the group; the store divides it
                   back by sizeof(s16) to index the cells (the order of the address arithmetic). */
                destinationBoardOffset = (destRow * BOARD_COLUMNS + destColumn) * sizeof(s16);
                destinationBoardOffset += destCellGroup * (BOARD_ROWS * BOARD_COLUMNS) * sizeof(s16);
                board->cells[destinationBoardOffset / sizeof(s16) + BOARD_CELL_INDEX(1, 1, 1)] =
                    spareBoard->cells[BOARD_CELL_INDEX(cellGroup, row, column)];
            }
        }
    }
    /* Moves the lift cells with the board; the wrap keeps them in the interior, 1..17 (groups and columns) and 1..7
     * (rows). */
    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (board->liftTravel[liftIndex] != -1) {
            board->liftCoords[liftIndex].cellGroupIndex =
                (board->liftCoords[liftIndex].cellGroupIndex + x3_gDirectionCellStepX[direction] + 16) % 17 + 1;
            board->liftCoords[liftIndex].rowIndex =
                (board->liftCoords[liftIndex].rowIndex + x3_gDirectionCellStepY[direction] + 6) % 7 + 1;
            board->liftCoords[liftIndex].columnIndex =
                (board->liftCoords[liftIndex].columnIndex + x3_gDirectionCellStepZ[direction] + 16) % 17 + 1;
        }
    }
    for (transformSlotIndex = 6; transformSlotIndex < MOVING_ACTOR_TRANSFORM_FIRST; transformSlotIndex++) {
        x3_gTransformPool->slots[transformSlotIndex].kind = -1;
    }
    x3_boardModelsCreate(0);
}

/* .data: the spare board pointer (the start of the fixed work area), the cell kind table and the text prefixes and
   suffixes of the rank and board texts. */
BoardImage *x3_gSpareBoard = (BoardImage *)MINIGAME_WORK_AREA->spareBoard;

CellKindEntry x3_gBoardCellKindTable[25] = {{-1, 0, 0, 0, 0, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}},
                                         {1, 0, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 255, {0, 0, 0}},
                                         {15, 90, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 255, {0, 0, 0}},
                                         {15, 0, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 255, {0, 0, 0}},
                                         {15, 270, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 255, {0, 0, 0}},
                                         {15, 180, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 255, {0, 0, 0}},
                                         {22, 0, 0, 1, 255, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}},
                                         {23, 0, 0, 1, 0, {0, 0, 0}, 0, {0, 0, 0}, 255, {0, 0, 0}},
                                         {24, 0, 0, 1, 0, {0, 0, 0}, 255, {0, 0, 0}, 0, {0, 0, 0}},
                                         {25, 0, 0, 1, 255, {0, 0, 0}, 127, {0, 0, 0}, 127, {0, 0, 0}},
                                         {22, 0, 0, 0, 127, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}},
                                         {23, 0, 0, 0, 0, {0, 0, 0}, 0, {0, 0, 0}, 127, {0, 0, 0}},
                                         {24, 0, 0, 0, 0, {0, 0, 0}, 127, {0, 0, 0}, 0, {0, 0, 0}},
                                         {25, 0, 0, 0, 127, {0, 0, 0}, 63, {0, 0, 0}, 63, {0, 0, 0}},
                                         {26, 0, 1, 1, 255, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}},
                                         {27, 0, 1, 1, 0, {0, 0, 0}, 0, {0, 0, 0}, 255, {0, 0, 0}},
                                         {28, 0, 1, 1, 0, {0, 0, 0}, 255, {0, 0, 0}, 0, {0, 0, 0}},
                                         {29, 0, 1, 1, 255, {0, 0, 0}, 0, {0, 0, 0}, 255, {0, 0, 0}},
                                         {30, 0, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 0, {0, 0, 0}},
                                         {31, 0, 1, 1, 255, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}},
                                         {32, 0, 1, 1, 0, {0, 0, 0}, 0, {0, 0, 0}, 255, {0, 0, 0}},
                                         {33, 0, 1, 1, 0, {0, 0, 0}, 255, {0, 0, 0}, 0, {0, 0, 0}},
                                         {34, 0, 1, 1, 255, {0, 0, 0}, 0, {0, 0, 0}, 255, {0, 0, 0}},
                                         {35, 0, 1, 1, 255, {0, 0, 0}, 255, {0, 0, 0}, 0, {0, 0, 0}},
                                         {0, 0, 0, 0, 0, {0, 0, 0}, 0, {0, 0, 0}, 0, {0, 0, 0}}};

char x3_gRankTextPrefix[48] = "<s0>$prop1;$xx3,12;$xx7,1;$han1;$zoom16,16;";
char x3_gRankTextSuffix[40] = "$prop0;$xx3,0;$xx7,0;$zoom16,16;";
char x3_gBoardTextPrefix[40] = "<s0>$prop1;$xx3,12;$xx7,-2;$han1;";
char x3_gBoardTextSuffix[24] = "$prop0;$xx3,0;$xx7,0;";
