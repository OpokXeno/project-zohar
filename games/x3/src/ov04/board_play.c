/*
 * OV04 original TU 4: 0x00a870a8..0x00a8deb0 (40 functions)
 */
#include "common.h"
#include "main/nml_model_set.h"
#include "ov04/get.h"
#include "ov04/board.h"
#include "ov04/effect_record.h"
#include "ov04/libc.h"
#include "ov04/actor.h"
#include "ov04/board_play.h"
#include "ov04/board_setup.h"
#include "ov04/menus.h"
#include "ov04/transform_pool.h"
#include "ov04/hud.h"
#include "ov04/backgroundModel.h"
#include "ov04/options.h"
#include "ov04/text_util.h"
#include "ov04/board_script.h"
#include "ov04/voice.h"
#include "ov04/minigame_main.h"
#include "ov04/option_state.h"
#include "ov04/pad.h"
#include "ov04/main_calls.h"
#include "main/xgl_cd.h"

s32 x3_boardCheckSpaceAbove(EntryCoord *coord, s16 cellValue);
s32 x3_boardCheckHeadroomBelow(EntryCoord *coord);
s32 x3_boardCheckNeighbourFacing(EntryCoord *coord, s16 cellValue);
s32 x3_boardCheckSlopeExit(EntryCoord *coord, s16 cellValue);
s16 x3_boardFindFreeLift(void);
s32 x3_boardPlaceLift(EntryCoord *coord, s16 cellValue);
s32 x3_actorTableOverlapsCell(s16 actorIndex, EntryCoord *coord);
s16 x3_transformPoolFindAt(EntryCoord *coord);
s32 x3_boardRemoveCell(EntryCoord *coord);

/* Message ids passed to boardEditorShowMessage (board editor messages), named after the condition that raises them. */
#define MESSAGE_LIMIT_KIND_A_AND_D 0x21F
#define MESSAGE_LIMIT_KIND_C 0x220
#define MESSAGE_LIMIT_KIND_D 0x221
#define MESSAGE_NO_FREE_LIFT 0x222
#define MESSAGE_CURSOR_OUT_OF_BOARD 0x223
#define MESSAGE_TARGET_OUT_OF_BOARD 0x224
#define MESSAGE_TARGET_TOO_FAR 0x225
#define MESSAGE_TARGET_OCCUPIED 0x226
#define MESSAGE_TARGET_ABOVE_KIND_C 0x227
#define MESSAGE_TARGET_ABOVE_KIND_D 0x228
#define MESSAGE_TARGET_AXIS_LOCKED 0x229
#define MESSAGE_COUNTER_A_AT_MAXIMUM 0x22A
#define MESSAGE_COUNTER_A_AT_MINIMUM 0x22B
#define MESSAGE_COUNTER_B_AT_MAXIMUM 0x22C
#define MESSAGE_COUNTER_B_AT_MINIMUM 0x22D
#define MESSAGE_LOCKED_CELL_PLACE 0x230
#define MESSAGE_LOCKED_CELL_COPY 0x231
#define MESSAGE_LOCKED_CELL_ERASE 0x232
#define MESSAGE_NO_KIND_C 0x219
#define MESSAGE_HEADROOM_BLOCKED 0x21B
#define MESSAGE_SPACE_ABOVE_TAKEN 0x21C
#define MESSAGE_NEIGHBOUR_FACING 0x21D
#define MESSAGE_SLOPE_EXIT_TAKEN 0x21E

/* Cell kinds of gBoardTable->cells, by the ranges the placed-kind counters and the lift code use: kinds A and D
   count in placedKindAD, C in placedKindC, D also in placedKindD; 6..13 are lifts; 2..5 are slopes. */
#define BOARD_KIND_A_FIRST 1
#define BOARD_KIND_A_LAST 5
#define BOARD_KIND_SLOPE_FIRST 2
#define BOARD_KIND_SLOPE_LAST 5
#define BOARD_KIND_LIFT_FIRST 6
#define BOARD_KIND_LIFT_LAST 13
#define BOARD_KIND_C_FIRST 14
#define BOARD_KIND_C_LAST 18
#define BOARD_KIND_D_FIRST 19
#define BOARD_KIND_D_LAST 23
/* Cells on a lift's path (kind 24): the cursor cannot place, copy or erase them. */
#define BOARD_KIND_LOCKED 24
/* A kind 1 block with another kind 1 block on top of it (next row) uses the model BOARD_MODEL_STACKED_OFFSET after its
 * plain model. */
#define BOARD_MODEL_STACKED_OFFSET 7

/* Local constants of this file: the limits and counts of the board editor and the board kinds. */
/* board editor limits on placed cells (placedKindAD, placedKindC, placedKindD) */
#define PLACED_LIMIT_KIND_AD 150
#define PLACED_LIMIT_KIND_C 4
#define PLACED_LIMIT_KIND_D 20
/* a plain kind 1 block; a block with another block above it uses the stacked model */
#define BOARD_KIND_BLOCK 1
#define BOARD_KIND_C_COUNT (BOARD_KIND_C_LAST - BOARD_KIND_C_FIRST + 1)
#define BOARD_KIND_D_COUNT (BOARD_KIND_D_LAST - BOARD_KIND_D_FIRST + 1)
/* entries of gBoardCellKindTable, and the four horizontal directions of the board */
#define BOARD_CELL_KIND_COUNT 25
#define BOARD_DIRECTION_COUNT 4
/* the model sets of the cell kinds: kind 1 is BOARD_MODEL_BLOCK_BASE + variant, kinds 2..5 variant +
 * BOARD_MODEL_SLOPE_BASE */
#define BOARD_MODEL_BLOCK_BASE 1
#define BOARD_MODEL_SLOPE_BASE 15
#define BOARD_MODEL_VARIANT_LAST 6
/* the first model of the background of each stage group */
#define BACKGROUND_MODEL_BASE 45
/* the stage group of the board editor (stages 80..89) */
#define STAGE_GROUP_EDIT 8
#define STAGE_NUMBER_EDIT 80
/* transform kinds of the editor cursor and of the placement target marker */
#define CURSOR_MODEL_KIND 0x24
#define TARGET_MARKER_MODEL_KIND 0x25
/* the cursor pulses once every CURSOR_PULSE_FRAMES frames */
#define CURSOR_PULSE_FRAMES 32
/* the editor counters are two digits: 0..99 */
#define BOARD_COUNTER_LIMIT 100
/* frames a board load phase waits (boardLoadTimer) */
#define BOARD_LOAD_FRAMES 30
/* message ids of a cell entry are CELL_MESSAGE_ID_BASE + cachedCellEntry */
#define CELL_MESSAGE_ID_BASE 0x200
/* frames a lift lane stays raised or lowered before it changes state */
#define LIFT_TIMER_FRAMES 5
/* the direction keys: four per camera quadrant */
#define DIRECTION_KEYS_PER_QUADRANT 4
#define DIRECTION_KEY_QUADRANT_COUNT 4
#define DEGREES_PER_TURN 360
/* controller ports and speed levels */
#define CONTROLLER_PORT_COUNT 2
#define SPEED_LEVEL_COUNT 3
/* the twelve probe points of an actor box */
#define ACTOR_PROBE_POINTS 12
/* index of the stage copy board: boards stage + STAGE_CACHE_BOARD_BASE */
#define STAGE_CACHE_BOARD_BASE 2
/* word index of CellKindEntry.standable in the cell kind table */
#define BOARD_ENTRY_STANDABLE_WORD 2

/* Places cellValue on the board cell at coord. Returns 1 when placed, 0 when refused (a refusal shows its message). */
s32 x3_boardPlaceCell(EntryCoord *coord, s16 cellValue) {
    s32 cellIndex = BOARD_CELL_INDEX(coord->cellGroupIndex, coord->rowIndex, coord->columnIndex);
    s16 currentCell = x3_gBoardTable->cells[cellIndex];
    s32 actorIndex;

    if (currentCell == cellValue) {
        return 0;
    }
    if (x3_boardCheckSpaceAbove(coord, cellValue) == 0) {
        return 0;
    }
    if (x3_boardCheckHeadroomBelow(coord) == 0) {
        return 0;
    }
    if (x3_boardCheckNeighbourFacing(coord, cellValue) == 0) {
        return 0;
    }
    if (x3_boardCheckSlopeExit(coord, cellValue) == 0) {
        return 0;
    }
    if (!(currentCell >= BOARD_KIND_LIFT_FIRST && currentCell <= BOARD_KIND_LIFT_LAST) &&
        (cellValue >= BOARD_KIND_LIFT_FIRST && cellValue <= BOARD_KIND_LIFT_LAST) && x3_boardFindFreeLift() == -1) {
        x3_boardEditorShowMessage(MESSAGE_NO_FREE_LIFT);
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
        return 0;
    }
    if (!(currentCell >= BOARD_KIND_A_FIRST && currentCell <= BOARD_KIND_A_LAST) &&
        !(currentCell >= BOARD_KIND_D_FIRST && currentCell <= BOARD_KIND_D_LAST) &&
        ((cellValue >= BOARD_KIND_A_FIRST && cellValue <= BOARD_KIND_A_LAST) ||
         (cellValue >= BOARD_KIND_D_FIRST && cellValue <= BOARD_KIND_D_LAST)) &&
        x3_gScreenModeControlStorage.blockAndGoalCount >= PLACED_LIMIT_KIND_AD) {
        x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_A_AND_D);
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
        return 0;
    }
    if (!(currentCell >= BOARD_KIND_C_FIRST && currentCell <= BOARD_KIND_C_LAST) &&
        (cellValue >= BOARD_KIND_C_FIRST && cellValue <= BOARD_KIND_C_LAST) &&
        x3_gScreenModeControlStorage.startCount >= PLACED_LIMIT_KIND_C) {
        x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_C);
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
        return 0;
    }
    if (!(currentCell >= BOARD_KIND_D_FIRST && currentCell <= BOARD_KIND_D_LAST) &&
        (cellValue >= BOARD_KIND_D_FIRST && cellValue <= BOARD_KIND_D_LAST) &&
        x3_gScreenModeControlStorage.goalCount >= PLACED_LIMIT_KIND_D) {
        x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_D);
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
        return 0;
    }
    x3_boardRemoveCell(coord);
    if ((cellValue >= BOARD_KIND_LIFT_FIRST && cellValue <= BOARD_KIND_LIFT_LAST) &&
        x3_boardPlaceLift(coord, cellValue) == -1) {
        return 1;
    }
    if (cellValue >= BOARD_KIND_A_FIRST && cellValue <= BOARD_KIND_A_LAST) {
        if (x3_gScreenModeControlStorage.blockAndGoalCount >= PLACED_LIMIT_KIND_AD) {
            x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_A_AND_D);
            x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
            return 0;
        }
        {
            s32 newCellIndex = BOARD_CELL_INDEX(coord->cellGroupIndex, coord->rowIndex, coord->columnIndex);

            x3_gBoardTable->cells[newCellIndex] = cellValue;
        }
        x3_gScreenModeControlStorage.blockAndGoalCount++;
    }
    if (cellValue >= BOARD_KIND_C_FIRST && cellValue <= BOARD_KIND_C_LAST) {
        if (x3_gScreenModeControlStorage.startCount >= PLACED_LIMIT_KIND_C) {
            x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_C);
            x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
            return 0;
        }
        {
            s32 newCellIndex = BOARD_CELL_INDEX(coord->cellGroupIndex, coord->rowIndex, coord->columnIndex);

            x3_gBoardTable->cells[newCellIndex] = cellValue;
        }
        x3_gScreenModeControlStorage.startCount++;
    }
    if (cellValue >= BOARD_KIND_D_FIRST && cellValue <= BOARD_KIND_D_LAST) {
        if (x3_gScreenModeControlStorage.blockAndGoalCount >= PLACED_LIMIT_KIND_AD) {
            x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_A_AND_D);
            x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
            return 0;
        }
        if (x3_gScreenModeControlStorage.goalCount >= PLACED_LIMIT_KIND_D) {
            x3_boardEditorShowMessage(MESSAGE_LIMIT_KIND_D);
            x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
            return 0;
        }
        {
            s32 newCellIndex = BOARD_CELL_INDEX(coord->cellGroupIndex, coord->rowIndex, coord->columnIndex);

            x3_gBoardTable->cells[newCellIndex] = cellValue;
        }
        x3_gScreenModeControlStorage.blockAndGoalCount++;
        x3_gScreenModeControlStorage.goalCount++;
    }
    x3_boardCellModelCreate(coord);
    for (actorIndex = 0; actorIndex < MOVING_ACTOR_COUNT; actorIndex++) {
        if (x3_gMovingActorSlots.slots[actorIndex].id != -1 && x3_actorTableOverlapsCell(actorIndex, coord) == 1) {
            x3_actorTableRemoveRange(actorIndex, actorIndex);
        }
    }
    return 1;
}

/* Clears the cell at coord (0 when it was already empty, else 1): updates the placed-kind counts, frees a lift,
   hides the cell's model, and turns every covered kind 1 block whose cell above is now empty back to its plain model.
 */
s32 x3_boardRemoveCell(EntryCoord *coord) {
    s16 cellKind = *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord->rowIndex * BOARD_COLUMNS +
                                coord->columnIndex);
    s32 i;
    TransformSlot *transformSlotIndex;

    if (cellKind == 0) {
        return 0;
    }
    if (cellKind >= BOARD_KIND_A_FIRST && cellKind <= BOARD_KIND_A_LAST) {
        x3_gScreenModeControlStorage.blockAndGoalCount--;
    }
    if (cellKind >= BOARD_KIND_D_FIRST && cellKind <= BOARD_KIND_D_LAST) {
        x3_gScreenModeControlStorage.blockAndGoalCount--;
        x3_gScreenModeControlStorage.goalCount--;
    }
    if (cellKind >= BOARD_KIND_LIFT_FIRST && cellKind <= BOARD_KIND_LIFT_LAST) {
        x3_boardRemoveLift(coord);
    }
    if (cellKind >= BOARD_KIND_C_FIRST && cellKind <= BOARD_KIND_C_LAST) {
        x3_gScreenModeControlStorage.startCount--;
    }
    *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord->rowIndex * BOARD_COLUMNS +
                 coord->columnIndex) = 0;
    (x3_transformPoolFindAt(coord) + x3_gTransformPool->slots)->kind = -1;
    for (i = TRANSFORM_POOL_FIRST_GENERAL; i < LIFT_FIRST_SLOT; i++) {
        transformSlotIndex = &x3_gTransformPool->slots[i];
        if (transformSlotIndex->kind == x3_gBoardCellKindTable[1].modelKind + BOARD_MODEL_STACKED_OFFSET &&
            transformSlotIndex->coord.rowIndex < BOARD_ROWS - 1) {
            /* kept: the cell above is read through the cell pointer, [BOARD_COLUMNS]; a plain index changes the address
             * code. */
            cellKind = (transformSlotIndex->coord.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                        transformSlotIndex->coord.rowIndex * BOARD_COLUMNS + transformSlotIndex->coord.columnIndex +
                        x3_gBoardTable->cells)[BOARD_COLUMNS];
            if (cellKind == 0) {
                transformSlotIndex->kind = x3_gBoardCellKindTable[1].modelKind;
            }
        }
    }
    return 1;
}

/* Editor "copy cell value" (triangle button): returns the byte offset of the board cell at coord in gBoardTable. When
 * the cell value differs from the cached one, it caches the value, shows the name text of that cell kind and returns
 * the sound call's result instead. */
s32 x3_boardEditorPickCell(EntryCoord *coord) {
    s16 *cellValueAt;
    s32 cachedCellValue;
    s32 rowIndex;
    s32 columnIndex;
    s32 cellByteOffset;
    s32 cellValue;
    ScreenModeControl *screenControl;
    s32 coordEntryIndex;
    rowIndex = coord->rowIndex;
    screenControl = &x3_gScreenModeControlStorage;
    columnIndex = coord->columnIndex;
    cachedCellValue = screenControl->cachedCellEntry;
    coordEntryIndex =
        ((rowIndex * BOARD_COLUMNS) + ((coord->cellGroupIndex) * (BOARD_ROWS * BOARD_COLUMNS))) + columnIndex;
    cellByteOffset = coordEntryIndex * 2;
    cellValueAt = &x3_gBoardTable->cells[coordEntryIndex];
    cellValue = (u16)(*cellValueAt);
    if (cachedCellValue != (*cellValueAt)) {
        screenControl->cachedCellEntry = cellValue;
        x3_boardEditorShowKindName();
        return x3_soundPlay(-1, 0, 4);
    }
    return cellByteOffset;
}

/* Creates the transform of the cell at coord: kinds A and D take a free general slot (before the lifts), kind C one
   of 177..180. */
void x3_boardCellModelCreate(EntryCoord *coord) {
    s16 cellKind = *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord->rowIndex * BOARD_COLUMNS +
                                coord->columnIndex);
    s16 transformSlotIndex = -1;

    /* kept: the pointer sums keep the original operand order; subscripting changes the addressing. */
    if ((cellKind >= BOARD_KIND_A_FIRST && cellKind <= BOARD_KIND_A_LAST) ||
        (cellKind >= BOARD_KIND_D_FIRST && cellKind <= BOARD_KIND_D_LAST)) {
        for (transformSlotIndex = TRANSFORM_POOL_FIRST_GENERAL;
             transformSlotIndex < LIFT_FIRST_SLOT && (transformSlotIndex + x3_gTransformPool->slots)->kind != -1;
             transformSlotIndex++) {
        }
        if (transformSlotIndex == LIFT_FIRST_SLOT) {
            return;
        }
    }
    if (cellKind >= BOARD_KIND_C_FIRST && cellKind <= BOARD_KIND_C_LAST) {
        for (transformSlotIndex = SPAWN_POINT_FIRST_SLOT;
             transformSlotIndex < SPAWN_POINT_FIRST_SLOT + SPAWN_POINT_COUNT &&
             (transformSlotIndex + x3_gTransformPool->slots)->kind != -1;
             transformSlotIndex++) {
        }
        if (transformSlotIndex == SPAWN_POINT_FIRST_SLOT + SPAWN_POINT_COUNT) {
            return;
        }
    }
    if (transformSlotIndex != -1) {
        return x3_boardCellTransformSetup(transformSlotIndex, coord, cellKind);
    }
}

/* Returns 1 (and shows message MESSAGE_NO_KIND_C) when the board has no kind C cell (14..18), which a board needs to be
 * played. */
s32 x3_boardLacksKindC(void) {
    s32 cellGroupIndex;
    s32 rowIndex;
    s32 columnIndex;
    s32 found = 0;
    s32 invalid = 0;
    s16 cellValue;

    for (cellGroupIndex = 0; cellGroupIndex < BOARD_CELL_GROUPS; cellGroupIndex++) {
        for (rowIndex = 0; rowIndex < BOARD_ROWS; rowIndex++) {
            for (columnIndex = 0; columnIndex < BOARD_COLUMNS; columnIndex++) {
                cellValue = x3_gBoardTable->cells[BOARD_CELL_INDEX(cellGroupIndex, rowIndex, columnIndex)];
                if (cellValue >= BOARD_KIND_C_FIRST && cellValue <= BOARD_KIND_C_LAST) {
                    found = 1;
                }
            }
        }
    }
    if (found == 0) {
        invalid = 1;
        x3_messageLogAddEntry(MESSAGE_NO_KIND_C);
    }
    if (invalid == 1) {
        x3_soundPlay(-1, 3, 4);
        x3_recordTextShowEntry(0x381, 0x54, 0x50, 0x120, 0x20, 1.0f, 0, 0x78);
    }
    return invalid;
}

/* World position of the centre of a board cell. */
void x3_boardCellCenter(EntryCoord *coord, TransformPosition *position) {
    position->vector.x = x3_gScreenModeControlStorage.boardOrigin.vector.x + coord->cellGroupIndex + 0.5f;
    position->vector.y = x3_gScreenModeControlStorage.boardOrigin.vector.y + coord->rowIndex + 0.5f;
    position->vector.z = x3_gScreenModeControlStorage.boardOrigin.vector.z + coord->columnIndex + 0.5f;
}

/* Starts play of the board in gBoardTable: collects the start cells, resets the play state and the camera, shows the
 * stage title and spawns the first actors. */
void x3_boardPlayStart(void) {
    EntryCoord coord;
    TransformPosition center;
    char stageText[] = "...WORLD 0-00";
    char customText[] = "EDIT STAGE 00";
    s16 spawnIndex = 0;
    s32 cellGroupIndex;
    s32 rowIndex;
    s32 columnIndex;
    s32 spawnTurn;
    s32 spawnCharacter;
    int newModeBits;
    int modeBitsBeforeEntry;

    {
        s32 i;

        for (i = 0; i < LIFT_COUNT; i++) {
            x3_gTransformPool->slots[LIFT_GHOST_FIRST_SLOT + i].kind = -1;
        }

        for (i = 0; i < SPAWN_POINT_COUNT; i++) {
            x3_gScreenModeControlStorage.spawnPoints[i].cellGroupIndex =
                x3_gScreenModeControlStorage.spawnPoints[i].rowIndex =
                    x3_gScreenModeControlStorage.spawnPoints[i].columnIndex = -1;
        }
    }
    for (cellGroupIndex = 0; cellGroupIndex < BOARD_CELL_GROUPS; cellGroupIndex++) {
        for (rowIndex = 0; rowIndex < BOARD_ROWS; rowIndex++) {
            for (columnIndex = 0; columnIndex < BOARD_COLUMNS; columnIndex++) {
                spawnCharacter =
                    x3_gBoardTable->cells[BOARD_CELL_INDEX(cellGroupIndex, rowIndex, columnIndex)] - BOARD_KIND_C_FIRST;
                if ((u16)spawnCharacter < BOARD_KIND_C_COUNT) {
                    x3_gScreenModeControlStorage.spawnPoints[spawnIndex].cellGroupIndex = cellGroupIndex;
                    x3_gScreenModeControlStorage.spawnPoints[spawnIndex].rowIndex = rowIndex;
                    x3_gScreenModeControlStorage.spawnPoints[spawnIndex].columnIndex = columnIndex;
                    x3_gScreenModeControlStorage.spawnCharacters[spawnIndex++] = spawnCharacter;
                }
            }
        }
    }
    newModeBits = x3_gScreenModeControlStorage.modeBits;
    newModeBits &= ~SCREEN_MODE_DEMO_INPUT;
    newModeBits &= ~SCREEN_MODE_RECORDING;
    newModeBits &= ~0x1000;
    newModeBits &= ~0x2000;
    newModeBits &= ~0x4000;
    newModeBits &= ~0x8000;
    newModeBits &= ~4;
    x3_gScreenModeControlStorage.quota = x3_gBoardTable->quota;
    x3_gScreenModeControlStorage.characterStock = x3_gBoardTable->characterCount;
    x3_gScreenModeControlStorage.modeBits = newModeBits;
    x3_gScreenModeControlStorage.progressCount = 0;
    x3_gScreenModeControlStorage.spawnedCount = 0;
    x3_gScreenModeControlStorage.spawnRateIndex = 0;
    x3_gScreenModeControlStorage.elapsedFrames = 0;
    x3_gScreenModeControlStorage.inputDelayTicks = 0;
    x3_gScreenModeControlStorage.spawnCursor = 0;
    x3_gScreenModeControlStorage.score[1] = 0;
    x3_gScreenModeControlStorage.score[0] = 0;
    x3_gScreenModeControlStorage.demoButtons = 0;
    x3_gScreenModeControlStorage.spawnDelayTicks = SPAWN_DELAY_PLAY_TICKS;
    {
        s32 laneIndex;

        for (laneIndex = 0; laneIndex < LIFT_LANE_COUNT; laneIndex++) {
            x3_gScreenModeControlStorage.liftState[laneIndex] = 0;
            x3_gScreenModeControlStorage.liftHeight[laneIndex] = 0;
            x3_gScreenModeControlStorage.liftTimer[laneIndex] = -1;
            x3_gScreenModeControlStorage.liftPad[laneIndex] = x3_gOptionWords.liftPad[laneIndex];
        }
    }
    x3_gsMenuDimFadeSet(0);
    x3_gsLetterboxFadeSet(0);
    x3_placedRecordFadeOutRange(74, 82);
    x3_boardScriptFindSection();
    coord.rowIndex = BOARD_ROWS / 2;
    coord.columnIndex = coord.cellGroupIndex = BOARD_COLUMNS / 2;
    x3_boardCellCenter(&coord, &center);
    if (!(x3_gScreenModeControlStorage.modeBits & 0x10000)) {
        x3_gScreenModeControlStorage.cameraFocus = x3_gScreenModeControlStorage.cameraFocusTarget = x3_gBoardTable->cameraFocus;
        x3_gScreenModeControlStorage.cameraPitchHome = x3_gScreenModeControlStorage.cameraPitchTarget =
            x3_gBoardTable->cameraPitch;
        x3_gScreenModeControlStorage.cameraYawHome = x3_gScreenModeControlStorage.cameraYawTarget = x3_gBoardTable->cameraYaw;
        x3_gScreenModeControlStorage.cameraDistanceHome = x3_gScreenModeControlStorage.cameraDistanceTarget =
            x3_gBoardTable->cameraDistance;
    } else {
        x3_gScreenModeControlStorage.cameraFocusTarget = x3_gBoardTable->cameraFocus;
        x3_gScreenModeControlStorage.cameraPitchTarget = x3_gBoardTable->cameraPitch;
        x3_gScreenModeControlStorage.cameraYawTarget = x3_gBoardTable->cameraYaw;
        x3_gScreenModeControlStorage.cameraDistanceTarget = x3_gBoardTable->cameraDistance;
    }

    modeBitsBeforeEntry = x3_gScreenModeControlStorage.modeBits;
    x3_gTransformPool->slots[0].kind = -1;
    x3_gTransformPool->slots[1].kind = -1;
    x3_gTransformPool->slots[3].kind = -1;
    /* kept: one shared else branch reloads the mode bits after either test. */
    if (!(modeBitsBeforeEntry & 0x100) && (x3_messageSlotsReset(-1), !(x3_gScreenModeControlStorage.modeBits & 0x100))) {
        x3_gScreenModeControlStorage.modeBits |= 0x40;
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
        x3_stageReadyOpen();
        x3_soundPlay(-1, 2, 1);
    } else {
        x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_DEMO_INPUT;
    }
    x3_actorTableRemoveRange(-1, -1);
    if (x3_gScreenModeControlStorage.modeBits & 0x100) {
        if (x3_gScreenModeControlStorage.modeBits & 0x200) {
            x3_gScreenModeControlStorage.modeBits |= 0x440;
            x3_actorTableSpawn(-1, 1);
        } else {
            for (spawnTurn = 0; spawnTurn < MOVING_ACTOR_COUNT; spawnTurn++) {
                x3_actorTableSpawn(-1, 0);
            }
        }
    } else {
        x3_hudDrawCounters();
        x3_messageLogInit();
        if (x3_gScreenModeControlStorage.stageNumber / 10 != STAGE_GROUP_EDIT) {
            x3_messageLogAddEntry(x3_gScreenModeControlStorage.stageNumber + 99);
        } else {
            x3_messageLogAdd(x3_gBoardTable->title);
        }
        x3_placedRecordFadeOutRange(26, 41);
        if (x3_gScreenModeControlStorage.stageNumber / 10 != STAGE_GROUP_EDIT) {
            stageText[9] = x3_gScreenModeControlStorage.stageNumber / 10 + '1';
            if (x3_gScreenModeControlStorage.stageNumber % 10 < 9) {
                stageText[11] = (x3_gScreenModeControlStorage.stageNumber + 1) % 10 + '0';
                stageText[12] = 0;
            } else {
                stageText[11] = '1';
                stageText[12] = '0';
            }
            x3_recordTextShow(stageText, 26, 96, 256, 32, 1.0f, 0, -1);
        } else {
            if (x3_gScreenModeControlStorage.stageNumber % 10 < 9) {
                customText[11] = (x3_gScreenModeControlStorage.stageNumber + 1) % 10 + '0';
                customText[12] = 0;
            } else {
                customText[11] = '1';
                customText[12] = '0';
            }
            x3_recordTextShow(customText, 26, 64, 256, 32, 1.0f, 0, -1);
        }
    }
    x3_backgroundNetColorPresetSet(x3_gScreenModeControlStorage.stageNumber / 10);
    x3_gScreenModeControlStorage.modeBits &= ~0x400000;
    x3_gScreenModeControlStorage.modeBits &= ~0x8000000;
    if (x3_gScreenModeControlStorage.modeBits & 0x10000) {
        x3_gScreenModeControlStorage.modeBits &= ~0x40;
    }
    if (x3_gScreenModeControlStorage.stageNumber / 10 != 9) {
        if ((x3_gScreenModeControlStorage.stageNumber / 10) % 2 == 0) {
            x3_musicPlay(0);
        } else {
            x3_musicPlay(1);
        }
    }
    if (x3_gScreenModeControlStorage.stageNumber >= 60 && x3_gScreenModeControlStorage.stageNumber < 80) {
        x3_gScreenModeControlStorage.liftStrokeFrames = 6;
        x3_messageLogAdd("This Stage's GimmickSpeed is the same as -");
        x3_messageLogAdd("the Japanese edition. With a thing!");
    } else {
        x3_gScreenModeControlStorage.liftStrokeFrames = 7;
    }
}

/* Sets the model kind of cell kind 1 to variant + 1 and of kinds 2..5 to variant + 15. variant is the stage group
 * (0..6) chosen by boardLoadUpdate. */
void x3_boardSetCellModelVariant(s16 modelSetIndex) {
    x3_gBoardCellKindTable[1].modelKind = modelSetIndex + 1;
    x3_gBoardCellKindTable[5].modelKind = x3_gBoardCellKindTable[4].modelKind = x3_gBoardCellKindTable[3].modelKind =
        x3_gBoardCellKindTable[2].modelKind = modelSetIndex + BOARD_MODEL_SLOPE_BASE;
}

/* Runs the board change started by boardLoadStart (see boardLoadState). */
void x3_boardLoadUpdate(void) {
    s32 i;
    TransformSlot *transform;
    TransformPool *transformPool;
    s32 stageGroup;
    s32 nextStageGroup;

    if (x3_gScreenModeControlStorage.boardLoadState == BOARD_LOAD_STATE_IDLE) {
        return;
    }
    switch (x3_gScreenModeControlStorage.boardLoadState) {
    case BOARD_LOAD_STATE_LEAVING:
        for (i = TRANSFORM_POOL_FIRST_GENERAL; i < MOVING_ACTOR_TRANSFORM_FIRST; i++) {
            transform = &x3_gTransformPool->slots[i];
            if (transform->kind != -1) {
                transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z =
                    1.0f - x3_gScreenModeControlStorage.boardLoadTimer * x3_gScreenModeControlStorage.boardLoadTimer / 900.0f;
                transform->rotation.vector.x += i * 0.001f;
                transform->rotation.vector.z += i * 0.001f;
                transform->position.vector.y -= x3_gScreenModeControlStorage.boardLoadTimer / 200.0f;
            }
        }
        if (x3_gScreenModeControlStorage.boardLoadTimer++ >= BOARD_LOAD_FRAMES) {
            x3_gScreenModeControlStorage.boardLoadState = BOARD_LOAD_STATE_SWAP;
            x3_gScreenModeControlStorage.boardLoadTimer = 0;
        }
        break;
    case BOARD_LOAD_STATE_SWAP:
        x3_gScreenModeControlStorage.stageNumber = x3_gScreenModeControlStorage.loadStage;
        x3_boardClear(0);
        stageGroup = x3_gScreenModeControlStorage.stageNumber / 10;
        if (!(x3_gScreenModeControlStorage.modeBits & 0x800000)) {
            if (stageGroup >= 7) {
                x3_boardSetCellModelVariant(0);
                x3_backgroundModelSet(BACKGROUND_MODEL_BASE);
            } else {
                nextStageGroup = stageGroup + 1;
                x3_boardSetCellModelVariant(x3_intMaxCapped(nextStageGroup, 0, BOARD_MODEL_VARIANT_LAST));
                x3_backgroundModelSet(x3_intMaxCapped(nextStageGroup, 0, BOARD_MODEL_VARIANT_LAST) + BACKGROUND_MODEL_BASE);
            }
        }
        x3_boardSwapFirstTwo();
        x3_boardModelsCreate(0);
        x3_transformPoolStartGrow();
        break;
    case BOARD_LOAD_STATE_GROWING:
        transformPool = x3_gTransformPool;
        for (i = TRANSFORM_POOL_FIRST_GENERAL; i < MOVING_ACTOR_TRANSFORM_FIRST; i++) {
            transform = &transformPool->slots[i];
            if (transform->kind != -1) {
                transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z =
                    x3_gScreenModeControlStorage.boardLoadTimer * x3_gScreenModeControlStorage.boardLoadTimer / 900.0f;
                transform->rotation.vector.x /= 0.1f;
                transform->rotation.vector.z /= 0.1f;
            }
        }
        if (x3_gScreenModeControlStorage.boardLoadTimer++ >= BOARD_LOAD_FRAMES) {
            transform = &transformPool->slots[MOVING_ACTOR_TRANSFORM_FIRST - 1];
            x3_gScreenModeControlStorage.boardLoadState = BOARD_LOAD_STATE_DONE;
            x3_gScreenModeControlStorage.boardLoadTimer = 0;
            transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z = 1.0f;
            transform->rotation.vector.x = transform->rotation.vector.z = 0.0f;
            if (x3_gScreenModeControlStorage.loadMode == 1) {
                x3_boardPlayStart();
                if (x3_boardLacksKindC() == 1) {
                    x3_messageLogAddEntry(0x21A);
                    x3_gScreenModeControlStorage.boardLoadState = 0;
                    x3_boardEditorOpen(0);
                    break;
                }
            }
            if (!(x3_gScreenModeControlStorage.modeBits & 0x800000)) {
                break;
            }
            x3_gScreenModeControlStorage.screenMode = 1;
        }
        break;
    case BOARD_LOAD_STATE_DONE: x3_gScreenModeControlStorage.boardLoadState = 0; break;
    }
}

/* Starts loading a stage: clears the play flags, the cells and the actors, and reads the stage file into board 1.
 * boardLoadUpdate then runs the change. */
void x3_boardLoadStart(s16 stage, s16 loadPlayMode) {
    s32 newModeBits = x3_gScreenModeControlStorage.modeBits;
    s32 cellGroupIndex;
    s32 rowIndex;
    s32 columnIndex;

    newModeBits &= ~1;
    newModeBits &= ~0x100;
    newModeBits &= ~0x200;
    newModeBits &= ~0x40;
    newModeBits &= ~0x10000;
    x3_gScreenModeControlStorage.loadMode = loadPlayMode;
    x3_gScreenModeControlStorage.boardLoadState = 1;
    x3_gScreenModeControlStorage.loadStage = stage;
    x3_gScreenModeControlStorage.modeBits = newModeBits;
    x3_gScreenModeControlStorage.screenMode = 8;
    x3_gScreenModeControlStorage.boardLoadTimer = 0;
    x3_boardLoadStageFile(1, stage);
    x3_placedRecordFadeOutRange(0x6B, 0x7D);
    for (cellGroupIndex = 0; cellGroupIndex < BOARD_CELL_GROUPS; cellGroupIndex++) {
        for (rowIndex = 0; rowIndex < BOARD_ROWS; rowIndex++) {
            for (columnIndex = 0; columnIndex < BOARD_COLUMNS; columnIndex++) {
                x3_gBoardTable->cells[BOARD_CELL_INDEX(cellGroupIndex, rowIndex, columnIndex)] = 0;
            }
        }
    }
    x3_actorTableRemoveRange(-1, -1);
}

/* Resets the 270 transform slots from TRANSFORM_POOL_FIRST_GENERAL (zero scale, zero rotation on x and z) and starts
 * the board grow phase (boardLoadState 3). */
void x3_transformPoolStartGrow(void) {
    ScreenModeControl *screenControl = &x3_gScreenModeControlStorage;
    float zeroScalar;
    int transformIndex;
    TransformSlot *transform;
    transform = &x3_gTransformPool->slots[TRANSFORM_POOL_FIRST_GENERAL];
    screenControl->boardLoadTimer = 0;
    screenControl->boardLoadState = BOARD_LOAD_STATE_GROWING;
    for (transformIndex = 0; transformIndex < TRANSFORM_POOL_COUNT - TRANSFORM_POOL_FIRST_GENERAL; transformIndex++) {
        zeroScalar = 0.0f;
        transform->scale.vector.z = zeroScalar;
        transform->scale.vector.x = (transform->scale.vector.y = zeroScalar);
        transform->scale.vector.w = 1.0f;
        transform->rotation.vector.x = 0.0f;
        transform->rotation.vector.z = 0.0f;
        transform->rotation.vector.w = 1.0f;
        transform += 1;
    }
}

/* Opens the board editor: finishes or restarts a pending board load, sets up the cursor and target transforms, shows
 * the editor text and clears the message log when resetText is 1. */
void x3_boardEditorOpen(s8 resetText) {
    switch (x3_gScreenModeControlStorage.boardLoadState) {
    case 0: break;
    case BOARD_LOAD_STATE_LEAVING:
    case BOARD_LOAD_STATE_SWAP:
        x3_boardLoadStart(99, 0);
        x3_backgroundNetColorPresetSet(9);
        break;
    case BOARD_LOAD_STATE_GROWING:
    case BOARD_LOAD_STATE_DONE:
        x3_gScreenModeControlStorage.loadStage = STAGE_NUMBER_EDIT;
        x3_gScreenModeControlStorage.loadMode = 0;
        x3_backgroundNetColorPresetSet(9);
        break;
    }
    x3_placedRecordFadeOutRange(42, 73);
    x3_placedRecordFadeOutRange(74, 83);
    x3_recordTextShowEntry(0x37D, 74, 128, 320, 32, 1.0f, 0, 120);
    x3_gScreenModeControlStorage.modeBits &= ~0x100;
    x3_gScreenModeControlStorage.modeBits &= ~0x200;
    x3_gScreenModeControlStorage.modeBits &= ~0x400;
    x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
    x3_gScreenModeControlStorage.modeBits &= ~0x40;
    x3_gScreenModeControlStorage.modeBits &= ~0x20;
    x3_gScreenModeControlStorage.stageNumber = STAGE_NUMBER_EDIT;
    x3_transformSlotSetup(0, CURSOR_MODEL_KIND, 0, 1.0f);
    x3_transformSlotSetup(3, 44, 0, 3.0f);
    x3_gTransformPool->slots[3].position.vector.z = x3_gTransformPool->slots[3].position.vector.x = 19.0f;
    x3_gTransformPool->slots[3].position.vector.y = 2.0f;
    x3_placedRecordFadeOutRange(107, 125);
    x3_messageSlotsReset(-1);
    x3_gScreenModeControlStorage.screenMode = 25;
    x3_gsMenuDimFadeSet(0);
    x3_gsLetterboxFadeSet(0);
    if (x3_gScreenModeControlStorage.nextKind == -1) {
        x3_backgroundModelSet(45);
        x3_backgroundNetColorPresetSet(0);
    }
    if (!(x3_gOptionWords.flags & 0x800)) {
        x3_editorHelpOpen();
        x3_menuCursorInit(1);
        x3_gOptionWords.flags |= 0x800;
    } else {
        x3_boardEditorShowKindName();
    }
    if (resetText == 1) {
        x3_messageLogInit();
    }
    x3_messageLogAddEntry(0x1F6);
}

/* The pad direction that moves the cursor along each axis, per camera quadrant (indices DIRECTION_KEY_*). */
#define DIRECTION_KEY_COLUMN_DOWN 0
#define DIRECTION_KEY_GROUP_UP 1
#define DIRECTION_KEY_COLUMN_UP 2
#define DIRECTION_KEY_GROUP_DOWN 3

typedef struct DirectionKeyTable {
    s16 keys[DIRECTION_KEYS_PER_QUADRANT * DIRECTION_KEY_QUADRANT_COUNT];
} DirectionKeyTable;

/* Read-only cursor key masks: four per camera quadrant, in the order of the DIRECTION_KEY_* indices. */
const DirectionKeyTable x3_gCursorDirectionKeys = {4096,  8192,   16384, -32768, 8192,   16384, -32768, 4096,
                                                16384, -32768, 4096,  8192,   -32768, 4096,  8192,   16384};

void x3_boardSetLiftPath(EntryCoord *cursor, EntryCoord *target);
s16 x3_boardCountFreeLifts(void);
s16 x3_boardFindLiftAt(EntryCoord *coord);

/* Runs one frame of the board editor: moves the cursor and the lift target with the pad, places or removes cells,
 * changes the counters and updates the cursor transforms and HUD text. */
void x3_boardEditorUpdate(void) {
    EntryCoord savedTarget;
    DirectionKeyTable directionKeys = x3_gCursorDirectionKeys;
    TransformSlot *cursorSlot;
    TransformSlot *targetMarker;
    s16 cameraDegrees;
    s32 heading;
    s32 quadrant;
    s32 cursorMoved;
    s32 groupFirstTransform;
    s32 transformIndex;
    s32 cursorCell;
    f32 pulse;
    double groupDistance;
    double rowDistance;
    double columnDistance;

    cursorMoved = 0;
    cursorSlot = x3_gTransformPool->slots;
    targetMarker = &cursorSlot[2];
    /* kept: the pointer sums keep the address instruction order; subscripting changes it. */
    if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PLACING) {
        if (!(x3_PadData[0].held & PAD_SQUARE)) {
            x3_boardSetLiftPath(&x3_gScreenModeControlStorage.cursor, &x3_gScreenModeControlStorage.target);
            x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PLACING;
        }
    } else if (x3_PadData[0].held & PAD_SQUARE) {
        s16 *cellAt = &x3_gBoardTable->cells[BOARD_CELL_INDEX(x3_gScreenModeControlStorage.cursor.cellGroupIndex,
                                                           x3_gScreenModeControlStorage.cursor.rowIndex,
                                                           x3_gScreenModeControlStorage.cursor.columnIndex)];
        cursorCell = *cellAt;
        if (cursorCell >= BOARD_KIND_LIFT_FIRST) {
            if (cursorCell < 10) {
                x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_PLACING;
                x3_gScreenModeControlStorage.target = x3_gScreenModeControlStorage.cursor;
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_NONE;
                groupFirstTransform = x3_boardFindLiftAt(&x3_gScreenModeControlStorage.cursor) * LIFT_RAIL_SLOTS;
                for (transformIndex = groupFirstTransform + 0xB6; transformIndex < groupFirstTransform + 0xBB;
                     transformIndex++) {
                    if ((x3_gTransformPool->slots + transformIndex)->kind != -1) {
                        x3_boardRemoveCell(&(x3_gTransformPool->slots + transformIndex)->coord);
                    }
                    (x3_gTransformPool->slots + transformIndex)->kind = -1;
                }
                x3_messageLogAddEntry(0x1FF);
            }
        }
    }
    if (!(x3_PadData[0].heldAndPressed & (PAD_TRIANGLE | PAD_CIRCLE | PAD_CROSS))) {
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_LOCKED;
    }

    cameraDegrees = x3_gScreenModeControlStorage.cameraYaw / 3.1415927f * 180.0f;
    while (cameraDegrees < 0) {
        cameraDegrees += DEGREES_PER_TURN;
    }
    heading = cameraDegrees % DEGREES_PER_TURN;
    do {
        if (heading >= 45 && heading < 135) {
            quadrant = DIRECTION_KEYS_PER_QUADRANT;
            break;
        }
        if (heading >= 135 && heading < 225) {
            quadrant = DIRECTION_KEYS_PER_QUADRANT * 2;
            break;
        }
        if (heading >= 225 && heading < 315) {
            quadrant = DIRECTION_KEYS_PER_QUADRANT * 3;
            break;
        }
        quadrant = 0;
    } while (0);

    if (!(x3_PadData[0].heldAndPressed & (PAD_SELECT | PAD_R3)) &&
        !(x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PLACING)) {
        if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_DOWN]) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.cellGroupIndex--;
        }
        if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_UP]) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.cellGroupIndex++;
        }
        if (x3_PadData[0].repeated & PAD_L1) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.rowIndex++;
        }
        if (x3_PadData[0].repeated & PAD_L2) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.rowIndex--;
        }
        if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_DOWN]) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.columnIndex--;
        }
        if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_UP]) {
            cursorMoved = 1;
            x3_gScreenModeControlStorage.cursor.columnIndex++;
        }
        if (cursorMoved == 1) {
            x3_boardCellCenter(&x3_gScreenModeControlStorage.cursor, &x3_gScreenModeControlStorage.cameraFocus);
            x3_soundPlay(-1, 3, 1);
            if (x3_gScreenModeControlStorage.cursor.rowIndex < 2) {
                x3_backgroundNetImpulse(x3_gScreenModeControlStorage.cursor.cellGroupIndex + 1,
                                     x3_gScreenModeControlStorage.cursor.columnIndex + 1, 0.5f);
            }
        }
    }

    if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PLACING) {
        if (x3_gScreenModeControlStorage.cursor.cellGroupIndex == x3_gScreenModeControlStorage.target.cellGroupIndex &&
            x3_gScreenModeControlStorage.cursor.rowIndex == x3_gScreenModeControlStorage.target.rowIndex &&
            x3_gScreenModeControlStorage.cursor.columnIndex == x3_gScreenModeControlStorage.target.columnIndex) {
            x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_NONE;
        }
        savedTarget = x3_gScreenModeControlStorage.target;
        if (x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_NONE ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_GROUP_UP ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_GROUP_DOWN) {
            if ((x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_DOWN]) ||
                (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_UP]) ||
                (x3_PadData[0].repeated & PAD_L1) || (x3_PadData[0].repeated & PAD_L2)) {
                if (x3_gScreenModeControlStorage.targetDirection != LIFT_DIRECTION_NONE) {
                    x3_boardEditorShowMessage(MESSAGE_TARGET_AXIS_LOCKED);
                }
            }
            if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_DOWN]) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_GROUP_DOWN;
                x3_gScreenModeControlStorage.target.cellGroupIndex--;
            }
            if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_UP]) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_GROUP_UP;
                x3_gScreenModeControlStorage.target.cellGroupIndex++;
            }
        }
        if (x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_NONE ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_ROW_DOWN ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_ROW_UP) {
            if ((x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_DOWN]) ||
                (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_UP]) ||
                (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_DOWN])) {
                if (x3_gScreenModeControlStorage.targetDirection != LIFT_DIRECTION_NONE) {
                    x3_boardEditorShowMessage(MESSAGE_TARGET_AXIS_LOCKED);
                }
            }
            if (x3_PadData[0].repeated & PAD_L1) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_ROW_UP;
                x3_gScreenModeControlStorage.target.rowIndex++;
            }
            if (x3_PadData[0].repeated & PAD_L2) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_ROW_DOWN;
                x3_gScreenModeControlStorage.target.rowIndex--;
            }
        }
        if (x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_NONE ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_COLUMN_DOWN ||
            x3_gScreenModeControlStorage.targetDirection == LIFT_DIRECTION_COLUMN_UP) {
            if ((x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_DOWN]) ||
                (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_GROUP_UP]) ||
                (x3_PadData[0].repeated & PAD_L1) || (x3_PadData[0].repeated & PAD_L2)) {
                if (x3_gScreenModeControlStorage.targetDirection != LIFT_DIRECTION_NONE) {
                    x3_boardEditorShowMessage(MESSAGE_TARGET_AXIS_LOCKED);
                }
            }
            if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_DOWN]) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_COLUMN_DOWN;
                x3_gScreenModeControlStorage.target.columnIndex--;
            }
            if (x3_PadData[0].repeated & directionKeys.keys[quadrant + DIRECTION_KEY_COLUMN_UP]) {
                x3_gScreenModeControlStorage.targetDirection = LIFT_DIRECTION_COLUMN_UP;
                x3_gScreenModeControlStorage.target.columnIndex++;
            }
        }
        if ((savedTarget.cellGroupIndex != x3_gScreenModeControlStorage.target.cellGroupIndex ||
             savedTarget.rowIndex != x3_gScreenModeControlStorage.target.rowIndex ||
             savedTarget.columnIndex != x3_gScreenModeControlStorage.target.columnIndex) &&
            (x3_gScreenModeControlStorage.cursor.cellGroupIndex != x3_gScreenModeControlStorage.target.cellGroupIndex ||
             x3_gScreenModeControlStorage.cursor.rowIndex != x3_gScreenModeControlStorage.target.rowIndex ||
             x3_gScreenModeControlStorage.cursor.columnIndex != x3_gScreenModeControlStorage.target.columnIndex)) {
            s16 *cellAt = &x3_gBoardTable->cells[BOARD_CELL_INDEX(x3_gScreenModeControlStorage.target.cellGroupIndex,
                                                               x3_gScreenModeControlStorage.target.rowIndex,
                                                               x3_gScreenModeControlStorage.target.columnIndex)];
            if (*cellAt != 0) {
                x3_boardEditorShowMessage(MESSAGE_TARGET_OCCUPIED);
                x3_gScreenModeControlStorage.target = savedTarget;
            }
            /* kept: these four tests keep their bounds and pointer sums; plain indexing changes the scheduling. */
            if (x3_gScreenModeControlStorage.target.rowIndex - 1 >= 0 &&
                (u32)((x3_gBoardTable->cells +
                       (x3_gScreenModeControlStorage.target.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                        x3_gScreenModeControlStorage.target.rowIndex * BOARD_COLUMNS +
                        x3_gScreenModeControlStorage.target.columnIndex))[-1 * BOARD_COLUMNS] -
                      BOARD_KIND_C_FIRST) < BOARD_KIND_C_COUNT) {
                x3_boardEditorShowMessage(MESSAGE_TARGET_ABOVE_KIND_C);
                x3_gScreenModeControlStorage.target = savedTarget;
            }
            if (x3_gScreenModeControlStorage.target.rowIndex - 2 >= 0 &&
                (u32)((x3_gBoardTable->cells +
                       (x3_gScreenModeControlStorage.target.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                        x3_gScreenModeControlStorage.target.rowIndex * BOARD_COLUMNS +
                        x3_gScreenModeControlStorage.target.columnIndex))[-2 * BOARD_COLUMNS] -
                      BOARD_KIND_C_FIRST) < BOARD_KIND_C_COUNT) {
                x3_boardEditorShowMessage(MESSAGE_TARGET_ABOVE_KIND_C);
                x3_gScreenModeControlStorage.target = savedTarget;
            }
            if (x3_gScreenModeControlStorage.target.rowIndex - 1 >= 0 &&
                (u32)((x3_gBoardTable->cells +
                       (x3_gScreenModeControlStorage.target.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                        x3_gScreenModeControlStorage.target.rowIndex * BOARD_COLUMNS +
                        x3_gScreenModeControlStorage.target.columnIndex))[-1 * BOARD_COLUMNS] -
                      BOARD_KIND_D_FIRST) < BOARD_KIND_D_COUNT) {
                x3_boardEditorShowMessage(MESSAGE_TARGET_ABOVE_KIND_D);
                x3_gScreenModeControlStorage.target = savedTarget;
            }
            if (x3_gScreenModeControlStorage.target.rowIndex - 2 >= 0 &&
                (u32)((x3_gBoardTable->cells +
                       (x3_gScreenModeControlStorage.target.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                        x3_gScreenModeControlStorage.target.rowIndex * BOARD_COLUMNS +
                        x3_gScreenModeControlStorage.target.columnIndex))[-2 * BOARD_COLUMNS] -
                      BOARD_KIND_D_FIRST) < BOARD_KIND_D_COUNT) {
                x3_boardEditorShowMessage(MESSAGE_TARGET_ABOVE_KIND_D);
                x3_gScreenModeControlStorage.target = savedTarget;
            }
            groupDistance =
                x3_gScreenModeControlStorage.cursor.cellGroupIndex - x3_gScreenModeControlStorage.target.cellGroupIndex;
            if (groupDistance < 0) {
                groupDistance = -groupDistance;
            }
            rowDistance = x3_gScreenModeControlStorage.cursor.rowIndex - x3_gScreenModeControlStorage.target.rowIndex;
            if (rowDistance < 0) {
                rowDistance = -rowDistance;
            }
            groupDistance += rowDistance;
            columnDistance =
                x3_gScreenModeControlStorage.cursor.columnIndex - x3_gScreenModeControlStorage.target.columnIndex;
            if (columnDistance < 0) {
                columnDistance = -columnDistance;
            }
            if (groupDistance + columnDistance > 5.0) {
                x3_gScreenModeControlStorage.target = savedTarget;
                x3_boardEditorShowMessage(MESSAGE_TARGET_TOO_FAR);
            }
        }
    }

    if (x3_gScreenModeControlStorage.cursor.cellGroupIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.cellGroupIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.cursor.rowIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.rowIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.cursor.columnIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.columnIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.cursor.cellGroupIndex >= BOARD_CELL_GROUPS - 1) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.cellGroupIndex = BOARD_CELL_GROUPS - 2;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.cursor.rowIndex >= BOARD_ROWS) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.rowIndex = BOARD_ROWS - 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.cursor.columnIndex >= BOARD_COLUMNS - 1) {
        x3_boardEditorShowMessage(MESSAGE_CURSOR_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.cursor.columnIndex = BOARD_COLUMNS - 2;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.cellGroupIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.cellGroupIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.rowIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.rowIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.columnIndex <= 0) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.columnIndex = 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.cellGroupIndex >= BOARD_CELL_GROUPS - 1) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.cellGroupIndex = BOARD_CELL_GROUPS - 2;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.rowIndex >= BOARD_ROWS) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.rowIndex = BOARD_ROWS - 1;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }
    if (x3_gScreenModeControlStorage.target.columnIndex >= BOARD_COLUMNS - 1) {
        x3_boardEditorShowMessage(MESSAGE_TARGET_OUT_OF_BOARD);
        x3_gScreenModeControlStorage.target.columnIndex = BOARD_COLUMNS - 2;
        x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    }

    if (!(x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_LOCKED)) {
        s16 *cellAt = &x3_gBoardTable->cells[BOARD_CELL_INDEX(x3_gScreenModeControlStorage.cursor.cellGroupIndex,
                                                           x3_gScreenModeControlStorage.cursor.rowIndex,
                                                           x3_gScreenModeControlStorage.cursor.columnIndex)];
        if (*cellAt != BOARD_KIND_LOCKED) {
            do {
                if (x3_PadData[0].held & PAD_CIRCLE) {
                    if (x3_boardPlaceCell(&x3_gScreenModeControlStorage.cursor, x3_gScreenModeControlStorage.cachedCellEntry) ==
                        1) {
                        x3_soundPlay(-1, 3, 2);
                    }
                    break;
                }
                if (x3_PadData[0].held & PAD_TRIANGLE) {
                    x3_boardEditorPickCell(&x3_gScreenModeControlStorage.cursor);
                    break;
                }
                if (x3_PadData[0].held & PAD_CROSS) {
                    if (x3_boardRemoveCell(&x3_gScreenModeControlStorage.cursor) == 1) {
                        x3_soundPlay(-1, 3, 3);
                    }
                }
            } while (0);
        } else {
            do {
                if (x3_PadData[0].held & PAD_CIRCLE) {
                    x3_boardEditorShowMessage(MESSAGE_LOCKED_CELL_PLACE);
                    break;
                }
                if (x3_PadData[0].held & PAD_TRIANGLE) {
                    x3_boardEditorShowMessage(MESSAGE_LOCKED_CELL_COPY);
                    break;
                }
                if (x3_PadData[0].held & PAD_CROSS) {
                    x3_boardEditorShowMessage(MESSAGE_LOCKED_CELL_ERASE);
                }
            } while (0);
        }
    }

    if (x3_PadData[0].held & PAD_R3) {
        if (x3_PadData[0].repeated & PAD_R1) {
            if (++x3_gBoardTable->quota >= BOARD_COUNTER_LIMIT) {
                x3_gBoardTable->quota = BOARD_COUNTER_LIMIT - 1;
                x3_boardEditorShowMessage(MESSAGE_COUNTER_A_AT_MAXIMUM);
            } else {
                x3_messageLogAddEntry(0x1F7);
            }
        }
        if (x3_PadData[0].repeated & PAD_R2) {
            if (--x3_gBoardTable->quota <= 0) {
                x3_gBoardTable->quota = 1;
                x3_boardEditorShowMessage(MESSAGE_COUNTER_A_AT_MINIMUM);
            } else {
                x3_messageLogAddEntry(0x1F8);
            }
        }
    }
    if (x3_PadData[0].held & PAD_R3) {
        if (x3_PadData[0].repeated & PAD_L1) {
            if (++x3_gBoardTable->characterCount >= BOARD_COUNTER_LIMIT) {
                x3_gBoardTable->characterCount = BOARD_COUNTER_LIMIT - 1;
                x3_boardEditorShowMessage(MESSAGE_COUNTER_B_AT_MAXIMUM);
            } else {
                x3_messageLogAddEntry(0x1F9);
            }
        }
        if (x3_PadData[0].repeated & PAD_L2) {
            if (--x3_gBoardTable->characterCount <= 0) {
                x3_gBoardTable->characterCount = 1;
                x3_boardEditorShowMessage(MESSAGE_COUNTER_B_AT_MINIMUM);
            } else {
                x3_messageLogAddEntry(0x1FA);
            }
        }
    }

    if (!(x3_PadData[0].heldAndPressed & (PAD_SELECT | PAD_R3))) {
        if (x3_PadData[0].repeated & PAD_R1) {
            for (;;) {
                x3_gScreenModeControlStorage.cachedCellEntry =
                    (x3_gScreenModeControlStorage.cachedCellEntry + (BOARD_CELL_KIND_COUNT - 1)) % BOARD_CELL_KIND_COUNT;
                if ((x3_gBoardCellKindTable + x3_gScreenModeControlStorage.cachedCellEntry)->enabled == 1) {
                    break;
                }
            }
            x3_boardEditorShowKindName();
        }
        if (x3_PadData[0].repeated & PAD_R2) {
            do {
                x3_gScreenModeControlStorage.cachedCellEntry =
                    (x3_gScreenModeControlStorage.cachedCellEntry + 1) % BOARD_CELL_KIND_COUNT;
            } while ((x3_gBoardCellKindTable + x3_gScreenModeControlStorage.cachedCellEntry)->enabled != 1);
            x3_boardEditorShowKindName();
        }
    }

    cursorSlot->kind = CURSOR_MODEL_KIND;
    x3_boardCellCenter(&x3_gScreenModeControlStorage.cursor, &cursorSlot->destination);
    pulse =
        sinf((x3_gScreenModeControlStorage.elapsedFrames % CURSOR_PULSE_FRAMES) * 6.2831855f * 0.03125f) * 0.1f + 1.11f;
    cursorSlot->scale.vector.w = 1.0f;
    cursorSlot->scale.vector.x = cursorSlot->scale.vector.y = cursorSlot->scale.vector.z = pulse;
    cursorSlot->position.vector.x =
        x3_floatApproach(cursorSlot->position.vector.x, cursorSlot->destination.vector.x, 2.0f);
    cursorSlot->position.vector.y =
        x3_floatApproach(cursorSlot->position.vector.y, cursorSlot->destination.vector.y, 2.0f);
    cursorSlot->position.vector.z =
        x3_floatApproach(cursorSlot->position.vector.z, cursorSlot->destination.vector.z, 2.0f);
    x3_gScreenModeControlStorage.elapsedFrames++;
    if (x3_gMasterCodeActive == 1 && (x3_gOptionWords.flags & 0x100)) {
        cursorSlot->kind = -1;
    }

    if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PLACING) {
        targetMarker->kind = TARGET_MARKER_MODEL_KIND;
        x3_boardCellCenter(&x3_gScreenModeControlStorage.target, &targetMarker->position);
    } else {
        targetMarker->kind = -1;
    }

    cursorSlot = &x3_gTransformPool->slots[1];
    cursorSlot->kind = x3_gBoardCellKindTable[x3_gScreenModeControlStorage.cachedCellEntry].modelKind;
    x3_boardCellCenter(&x3_gScreenModeControlStorage.cursor, &cursorSlot->position);
    cursorSlot->position = x3_gTransformPool->slots[0].position;
    cursorSlot->rotation.vector.y =
        (x3_gBoardCellKindTable + x3_gScreenModeControlStorage.cachedCellEntry)->angle / 180.0f * 3.1415927f;
    cursorSlot->scale.vector.z = 0.5f;
    cursorSlot->scale.vector.y = 0.5f;
    cursorSlot->scale.vector.x = 0.5f;

    if (x3_messageFindKind(0x12) == -1) {
        x3_messageShow(x3_gBoardStatusText, 0x12, 4, 4, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
        x3_messageShow(x3_gBoardCursorText, 0x12, 4, 0x24, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
        transformIndex = x3_messageShow(x3_gBoardTable->title, 0x12, 4, 0x188, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
        x3_gScreenModeControlStorage.textX[transformIndex] = 504.0f - x3_gScreenModeControlStorage.textWidth[transformIndex];
    } else {
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[0]] = (x3_gScreenModeControlStorage.cursor.cellGroupIndex) / 10 + '0';
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[0] + 1] =
            (x3_gScreenModeControlStorage.cursor.cellGroupIndex) % 10 + '0';
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[1]] = (x3_gScreenModeControlStorage.cursor.rowIndex) / 10 + '0';
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[1] + 1] = (x3_gScreenModeControlStorage.cursor.rowIndex) % 10 + '0';
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[2]] = (x3_gScreenModeControlStorage.cursor.columnIndex) / 10 + '0';
        x3_gBoardCursorText[x3_gBoardCursorDigitOffsets[2] + 1] = (x3_gScreenModeControlStorage.cursor.columnIndex) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[0]] = (x3_gBoardTable->characterCount) / 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[0] + 1] = (x3_gBoardTable->characterCount) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[1]] = (x3_gBoardTable->quota) / 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[1] + 1] = (x3_gBoardTable->quota) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2]] =
            (PLACED_LIMIT_KIND_AD - x3_gScreenModeControlStorage.blockAndGoalCount) / 100 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2] + 1] =
            (PLACED_LIMIT_KIND_AD - x3_gScreenModeControlStorage.blockAndGoalCount) / 10 % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[2] + 2] =
            (PLACED_LIMIT_KIND_AD - x3_gScreenModeControlStorage.blockAndGoalCount) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[3]] =
            (PLACED_LIMIT_KIND_D - x3_gScreenModeControlStorage.goalCount) / 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[3] + 1] =
            (PLACED_LIMIT_KIND_D - x3_gScreenModeControlStorage.goalCount) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[4]] = '4' - x3_gScreenModeControlStorage.startCount;
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[5]] = (x3_boardCountFreeLifts() / 10) % 10 + '0';
        x3_gBoardStatusText[x3_gBoardStatusDigitOffsets[5] + 1] = x3_boardCountFreeLifts() % 10 + '0';
    }

    if (x3_PadData[0].pressed & PAD_START) {
        x3_editorMenuOpen();
        x3_menuCursorInit(0);
    } else if (x3_PadData[0].pressed & PAD_SELECT) {
        x3_editorToolsMenuOpen();
        x3_menuCursorInit(0);
    }
}

/* Shows the name text of the cell kind cached in cachedCellEntry (message id cachedCellEntry + 0x200) in the editor. */
void x3_boardEditorShowKindName(void) {
    s16 effectId;

    x3_messageCloseKind(0x15);
    effectId = x3_gScreenModeControlStorage.cachedCellEntry + CELL_MESSAGE_ID_BASE;
    x3_messageShowEntry(effectId, 0x15, 0x7C, 0x24, -1, -1, 0, 0, 1.0f, 0, 0x602F4F5F);
}

/* Plays the editor warning sound, resets the key repeat and shows message unless it is the one shown last. */
void x3_boardEditorShowMessage(s16 message) {
    x3_soundPlay(-1, 3, 4);
    x3_PadData[0].repeatCounter = -x3_PadData[0].repeatDelay;
    x3_messageLogDefaultsSet();
    if (x3_gScreenModeControlStorage.lastMessage != message) {
        x3_gScreenModeControlStorage.lastMessage = message;
        x3_messageLogAddEntry(message);
    }
}

/* Returns 0 (MESSAGE_SPACE_ABOVE_TAKEN) when a start or goal cell (14..23) has a cell taken one or two rows above it,
 * unless option OPTION_EDIT_UNLIMITED is set. */
s32 x3_boardCheckSpaceAbove(EntryCoord *coord, s16 cellValue) {
    s32 i;

    if (cellValue < BOARD_KIND_C_FIRST || cellValue > BOARD_KIND_D_LAST) {
        return 1;
    }
    for (i = 1; i <= 2; i++) {
        if (coord->rowIndex < BOARD_ROWS - i &&
            *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + (coord->rowIndex + i) * BOARD_COLUMNS +
                         coord->columnIndex) != 0) {
            x3_boardEditorShowMessage(MESSAGE_SPACE_ABOVE_TAKEN);
            return (x3_gOptionWords.flags & OPTION_EDIT_UNLIMITED) > 0;
        }
    }
    return 1;
}

/* Returns 0 (MESSAGE_HEADROOM_BLOCKED, unless option 0x4000) when one of the two cells below coord holds a start or
   goal (14..23), which needs both cells above it free. */
s32 x3_boardCheckHeadroomBelow(EntryCoord *coord) {
    s32 i;
    s16 cell;

    for (i = 1; i < 3; i++) {
        if (coord->rowIndex >= i) {
            cell = *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) +
                                (coord->rowIndex - i) * BOARD_COLUMNS + coord->columnIndex);
            if (cell >= BOARD_KIND_C_FIRST && cell <= BOARD_KIND_D_LAST) {
                x3_boardEditorShowMessage(MESSAGE_HEADROOM_BLOCKED);
                return (x3_gOptionWords.flags & OPTION_EDIT_UNLIMITED) > 0;
            }
        }
    }
    return 1;
}

/* Returns 0 (MESSAGE_NEIGHBOUR_FACING, unless OPTION_EDIT_UNLIMITED) when a cell next to coord, on its row or the row
 * below, holds the kind that faces back at cellValue. */
s32 x3_boardCheckNeighbourFacing(EntryCoord *coord, s16 cellValue) {
    s32 i;
    s32 direction;

    if (cellValue == 0 || cellValue == BOARD_KIND_LOCKED) {
        return 1;
    }
    for (i = 0; i < 2; i++) {
        if (coord->rowIndex >= i) {
            for (direction = 0; direction < BOARD_DIRECTION_COUNT; direction++) {
                /* kept: the group offset is computed unsigned, which the emitted arithmetic needs. */
                if (*entryCellAt(
                        (coord->rowIndex - i) * BOARD_COLUMNS +
                        ((coord->cellGroupIndex + x3_gDirectionCellStepX[direction]) * (u32)(BOARD_ROWS * BOARD_COLUMNS) +
                         (coord->columnIndex + x3_gDirectionCellStepZ[direction]))) ==
                    (direction + 2) % BOARD_DIRECTION_COUNT + BOARD_KIND_SLOPE_FIRST) {
                    x3_boardEditorShowMessage(MESSAGE_NEIGHBOUR_FACING);
                    return (x3_gOptionWords.flags & OPTION_EDIT_UNLIMITED) > 0;
                }
            }
        }
    }
    return 1;
}

/* Returns 0 (MESSAGE_SLOPE_EXIT_TAKEN, unless option 0x4000) when the cell a slope leads to, or the one above it, is
 * taken. */
s32 x3_boardCheckSlopeExit(EntryCoord *coord, s16 cellValue) {
    s16 *neighbourCell;
    s32 row;
    s16 neighbourValue;

    if (cellValue < BOARD_KIND_SLOPE_FIRST || cellValue > BOARD_KIND_SLOPE_LAST) {
        return 1;
    }
    for (row = 0; row < 2; row++) {
        if (coord->rowIndex < BOARD_ROWS - row) {
            neighbourCell =
                &x3_gBoardTable->cells[((coord->rowIndex + row) * BOARD_COLUMNS +
                                     (coord->cellGroupIndex + x3_gDirectionCellStepX[cellValue - BOARD_KIND_SLOPE_FIRST]) *
                                         (u32)(BOARD_ROWS * BOARD_COLUMNS)) +
                                    (coord->columnIndex + x3_gDirectionCellStepZ[cellValue - BOARD_KIND_SLOPE_FIRST])];
            neighbourValue = *neighbourCell;
            if (neighbourValue != 0 && neighbourValue != BOARD_KIND_LOCKED) {
                x3_boardEditorShowMessage(MESSAGE_SLOPE_EXIT_TAKEN);
                return (x3_gOptionWords.flags & OPTION_EDIT_UNLIMITED) > 0;
            }
        }
    }
    return 1;
}

/* Places a lift (cellValue 6..13) at coord: takes a free lift (or shows message 0x222 and returns -1), records its
   cell, travel 0 and no direction, creates its model and removes the six rail models of the lift. Returns the
   lift. */
s32 x3_boardPlaceLift(EntryCoord *coord, s16 cellValue) {
    s16 lift = x3_boardFindFreeLift();
    s32 railSlot;

    if (lift == -1) {
        x3_boardEditorShowMessage(MESSAGE_NO_FREE_LIFT);
        return -1;
    }
    x3_gBoardTable->liftCoords[lift] = *coord;
    x3_gBoardTable->liftTravel[lift] = 0;
    x3_gBoardTable->liftDirection[lift] = LIFT_DIRECTION_NONE;
    *entryCellAt(coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord->rowIndex * BOARD_COLUMNS +
                 coord->columnIndex) = cellValue;
    x3_boardCellTransformSetup(lift + LIFT_FIRST_SLOT, coord, cellValue);
    for (railSlot = LIFT_RAIL_FIRST_SLOT + lift * LIFT_RAIL_SLOTS;
         railSlot < LIFT_RAIL_FIRST_SLOT + (lift + 1) * LIFT_RAIL_SLOTS; railSlot++) {
        if ((&x3_gTransformPool->slots[railSlot])->kind != -1) {
            x3_boardRemoveCell(&x3_gTransformPool->slots[railSlot].coord);
        }
        (&x3_gTransformPool->slots[railSlot])->kind = -1;
    }
    return lift;
}

/* Makes the lift at cursor travel to target: its direction, travel and rail models. */
void x3_boardSetLiftPath(EntryCoord *liftCell, EntryCoord *liftDestination) {
    s32 liftIndex = x3_boardFindLiftAt(liftCell);
    s16 liftKind =
        x3_gBoardTable->cells[BOARD_CELL_INDEX(liftCell->cellGroupIndex, liftCell->rowIndex, liftCell->columnIndex)];
    s32 dx;
    s32 dy;
    s32 dz;
    s32 i;
    s32 rail;
    s16 firstTrail;
    EntryCoord coord;

    /* The lift direction (an index of gDirectionCellStepX/Y/Z). kept: the for (;;) runs once and only sets the code
     * layout. */
    for (;;) {
        if (liftDestination->columnIndex < liftCell->columnIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_COLUMN_DOWN;
            break;
        }
        if (liftDestination->columnIndex > liftCell->columnIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_COLUMN_UP;
            break;
        }
        if (liftDestination->cellGroupIndex < liftCell->cellGroupIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_GROUP_DOWN;
            break;
        }
        if (liftDestination->cellGroupIndex > liftCell->cellGroupIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_GROUP_UP;
            break;
        }
        if (liftDestination->rowIndex < liftCell->rowIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_ROW_DOWN;
            break;
        }
        if (liftDestination->rowIndex > liftCell->rowIndex) {
            x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_ROW_UP;
            break;
        }
        x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_NONE;
        break;
    }
    dx = liftCell->cellGroupIndex - liftDestination->cellGroupIndex;
    dy = liftCell->rowIndex - liftDestination->rowIndex;
    dz = liftCell->columnIndex - liftDestination->columnIndex;
    /* kept: __builtin_sqrtf keeps the square root as the original emits it. */
    x3_gBoardTable->liftTravel[liftIndex] = __builtin_sqrtf(dx * dx + dy * dy + dz * dz);
    for (rail = liftIndex * LIFT_RAIL_SLOTS + LIFT_RAIL_FIRST_SLOT;
         rail < liftIndex * LIFT_RAIL_SLOTS + LIFT_RAIL_FIRST_SLOT + LIFT_RAIL_SLOTS; rail++) {
        x3_gTransformPool->slots[rail].kind = -1;
    }
    coord = *liftCell;
    firstTrail = liftIndex * LIFT_RAIL_SLOTS + LIFT_RAIL_FIRST_SLOT;
    for (i = 0; i < x3_gBoardTable->liftTravel[liftIndex]; i++) {
        coord.cellGroupIndex += x3_gDirectionCellStepX[x3_gBoardTable->liftDirection[liftIndex]];
        coord.rowIndex += x3_gDirectionCellStepY[x3_gBoardTable->liftDirection[liftIndex]];
        coord.columnIndex += x3_gDirectionCellStepZ[x3_gBoardTable->liftDirection[liftIndex]];
        x3_boardCellTransformSetup(firstTrail + i + 1, &coord, BOARD_KIND_LOCKED);
        *entryCellAt(coord.cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord.rowIndex * BOARD_COLUMNS +
                     coord.columnIndex) = BOARD_KIND_LOCKED;
    }
    x3_boardCellTransformSetup(firstTrail, &x3_gBoardTable->liftCoords[liftIndex], BOARD_KIND_LOCKED);
    x3_boardCellTransformSetup(liftIndex + LIFT_FIRST_SLOT, &x3_gBoardTable->liftCoords[liftIndex], liftKind);
    x3_boardCellTransformSetup(liftIndex + LIFT_GHOST_FIRST_SLOT, liftDestination, liftKind);
    x3_gTransformPool->slots[liftIndex + LIFT_GHOST_FIRST_SLOT].opacity = 0.5f;
}

/* Removes the lift at coord: hides its models and rails, clears the cells it travels over and frees its entry. */
void x3_boardRemoveLift(EntryCoord *coord) {
    s32 liftIndex = x3_boardFindLiftAt(coord);
    s32 i;
    /* kept: the byte offset comes first in the address add. */
    TransformSlot *lift = transformSlotAt(liftIndex);
    s32 rail;
    EntryCoord cursor;
    s16 *cell;

    lift[LIFT_GHOST_FIRST_SLOT].kind = lift[LIFT_FIRST_SLOT].kind = -1;
    for (rail = 0; rail < LIFT_RAIL_SLOTS; rail++) {
        x3_gTransformPool->slots[LIFT_RAIL_FIRST_SLOT + liftIndex * LIFT_RAIL_SLOTS + rail].kind = -1;
    }
    cursor = x3_gBoardTable->liftCoords[liftIndex];
    for (i = 0; i < x3_gBoardTable->liftTravel[liftIndex]; i++) {
        cursor.cellGroupIndex += x3_gDirectionCellStepX[x3_gBoardTable->liftDirection[liftIndex]];
        cursor.rowIndex += x3_gDirectionCellStepY[x3_gBoardTable->liftDirection[liftIndex]];
        cursor.columnIndex += x3_gDirectionCellStepZ[x3_gBoardTable->liftDirection[liftIndex]];
        cell = &x3_gBoardTable->cells[BOARD_CELL_INDEX(cursor.cellGroupIndex, cursor.rowIndex, cursor.columnIndex)];
        *cell = 0;
    }
    x3_gBoardTable->liftCoords[liftIndex].cellGroupIndex = x3_gBoardTable->liftCoords[liftIndex].rowIndex =
        x3_gBoardTable->liftCoords[liftIndex].columnIndex = 0;
    x3_gBoardTable->liftTravel[liftIndex] = -1;
    x3_gBoardTable->liftDirection[liftIndex] = LIFT_DIRECTION_NONE;
}

/* The lifts: LIFT_COUNT moving platforms of the board. Lift j is drawn by transform slot LIFT_FIRST_SLOT + j; its
   cell in gBoardTable holds 6 + the lane that drives it, gBoardTable->liftStrokeFrames[j] its travel in cells (-1 when
   the lift is absent) and gBoardTable->liftDirection[j] its LIFT_DIRECTION_* axis. */

s16 x3_boardFindFreeLift(void) {
    s32 liftIndex;

    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (x3_gBoardTable->liftTravel[liftIndex] == -1) {
            return liftIndex;
        }
    }
    return -1;
}

/* Returns how many lift entries are free (travel -1). */
s16 x3_boardCountFreeLifts(void) {
    s32 liftIndex;
    s16 usedLiftCount = 0;

    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (x3_gBoardTable->liftTravel[liftIndex] != -1) {
            usedLiftCount++;
        }
    }
    return LIFT_COUNT - usedLiftCount;
}

/* Returns the index of the lift whose transform slot is at coord, or -1. */
s16 x3_boardFindLiftAt(EntryCoord *coord) {
    s32 liftIndex;

    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex].coord.cellGroupIndex == coord->cellGroupIndex &&
            x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex].coord.rowIndex == coord->rowIndex &&
            x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex].coord.columnIndex == coord->columnIndex) {
            return liftIndex;
        }
    }
    return -1;
}

/* Lane states (ScreenModeControl.liftState). */
#define LIFT_STATE_IDLE 0
#define LIFT_STATE_RISING 1
#define LIFT_STATE_LOWERING 2
#define LIFT_STATE_LOWERED 3
#define LIFT_STATE_RAISED 4
#define LIFT_STATE_HELD 5

/* Runs the lifts: each lane's button raises its lifts while held, then the lifts move their transforms one step and
   carry, push or knock back the actors on and around them. */
void x3_boardLiftsUpdate(void) {
    EntryCoord coord;
    TransformPosition home;
    TransformPosition top;
    TransformPosition previous;
    TransformPosition delta;
    u16 held[CONTROLLER_PORT_COUNT];
    u16 pressed[CONTROLLER_PORT_COUNT];
    u16 laneButtons[LIFT_LANE_COUNT] = {PAD_CIRCLE, PAD_CROSS, PAD_TRIANGLE, PAD_SQUARE};
    f32 knockbackSpeeds[SPEED_LEVEL_COUNT] = {0.2f, 0.3f, 0.4f};
    s32 laneIndex;
    s32 liftIndex;
    s32 actorIndex;
    s32 particleIndex;
    s32 divisor;
    s16 lane;
    s16 direction;
    s16 axis;
    TransformSlot *lift;
    MovingActorSlot *actor;
    ScreenModeControl *screenControl = &x3_gScreenModeControlStorage;

    if (screenControl->modeBits & SCREEN_MODE_DEMO_INPUT) {
        pressed[0] = pressed[1] = held[0] = held[1] = screenControl->demoButtons;
    } else {
        held[0] = x3_PadData[0].held;
        held[1] = x3_PadData[1].held;
        pressed[0] = x3_PadData[0].pressed;
        pressed[1] = x3_PadData[1].pressed;
    }
    for (laneIndex = 0; laneIndex < LIFT_LANE_COUNT; laneIndex++) {
        switch (x3_gScreenModeControlStorage.liftState[laneIndex]) {
        case LIFT_STATE_IDLE:
            if (held[x3_gScreenModeControlStorage.liftPad[laneIndex]] & laneButtons[laneIndex]) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_RISING;
                x3_gScreenModeControlStorage.liftHeight[laneIndex] = 1;
                for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
                    if (x3_gBoardTable->liftTravel[liftIndex] > 0) {
                        lift = &x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex];
                        coord = lift->coord;
                        lane = x3_gBoardTable
                                   ->cells[BOARD_CELL_INDEX(coord.cellGroupIndex, coord.rowIndex, coord.columnIndex)] -
                               BOARD_KIND_LIFT_FIRST;
                        if (lane == laneIndex) {
                            x3_soundPlay(-1, 1, x3_gScreenModeControlStorage.speedLevel > 0 ? liftIndex + 11 : liftIndex + 1);
                            x3_scoreAdd(x3_gScreenModeControlStorage.liftPad[lane], 1);
                        }
                    }
                }
            }
            break;
        case LIFT_STATE_RISING:
            if (x3_gScreenModeControlStorage.liftHeight[laneIndex]++ >= x3_gScreenModeControlStorage.liftStrokeFrames) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_RAISED;
                x3_gScreenModeControlStorage.liftHeight[laneIndex] = x3_gScreenModeControlStorage.liftStrokeFrames;
                x3_gScreenModeControlStorage.liftTimer[laneIndex] = 0;
            }
            break;
        case LIFT_STATE_LOWERING:
            if (x3_gScreenModeControlStorage.liftHeight[laneIndex]-- <= 0) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_LOWERED;
                x3_gScreenModeControlStorage.liftHeight[laneIndex] = 0;
                x3_gScreenModeControlStorage.liftTimer[laneIndex] = 0;
            }
            break;
        case LIFT_STATE_LOWERED:
            if (x3_gScreenModeControlStorage.liftTimer[laneIndex]++ >= LIFT_TIMER_FRAMES) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_IDLE;
            }
            break;
        case LIFT_STATE_RAISED:
            if (x3_gScreenModeControlStorage.liftTimer[laneIndex]++ >= LIFT_TIMER_FRAMES) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_HELD;
            }
            break;
        case LIFT_STATE_HELD:
            if (!(held[x3_gScreenModeControlStorage.liftPad[laneIndex]] & laneButtons[laneIndex])) {
                x3_gScreenModeControlStorage.liftState[laneIndex] = LIFT_STATE_LOWERING;
                x3_gScreenModeControlStorage.liftTimer[laneIndex] = 0;
                for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
                    if (x3_gBoardTable->liftTravel[liftIndex] > 0) {
                        lift = &x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex];
                        coord = lift->coord;
                        lane = x3_gBoardTable
                                   ->cells[BOARD_CELL_INDEX(coord.cellGroupIndex, coord.rowIndex, coord.columnIndex)] -
                               BOARD_KIND_LIFT_FIRST;
                        if (lane == laneIndex) {
                            x3_soundPlay(-1, 0, 8);
                        }
                    }
                }
            }
            break;
        }
        if (x3_gScreenModeControlStorage.liftHeight[laneIndex] < 0) {
            x3_gScreenModeControlStorage.liftHeight[laneIndex] = 0;
        }
        if (x3_gScreenModeControlStorage.liftHeight[laneIndex] > x3_gScreenModeControlStorage.liftStrokeFrames) {
            x3_gScreenModeControlStorage.liftHeight[laneIndex] = x3_gScreenModeControlStorage.liftStrokeFrames;
        }
    }

    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (x3_gBoardTable->liftTravel[liftIndex] == -1) {
            continue;
        }
        lift = &x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex];
        coord = lift->coord;
        lane = x3_gBoardTable->cells[BOARD_CELL_INDEX(coord.cellGroupIndex, coord.rowIndex, coord.columnIndex)] -
               BOARD_KIND_LIFT_FIRST;
        x3_boardCellCenter(&coord, &home);
        top = home;
        axis = x3_gBoardTable->liftDirection[liftIndex];
        top.vector.x += x3_gDirectionCellStepX[axis] * x3_gBoardTable->liftTravel[liftIndex];
        top.vector.y += x3_gDirectionCellStepY[axis] * x3_gBoardTable->liftTravel[liftIndex];
        top.vector.z += x3_gDirectionCellStepZ[axis] * x3_gBoardTable->liftTravel[liftIndex];
        previous = lift->position;
        /* Eases quadratically between home (height 0) and the top of the stroke (full travel). */
        lift->position.vector.x =
            top.vector.x +
            (home.vector.x - top.vector.x) *
                ((x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane]) *
                 (x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane])) /
                (x3_gScreenModeControlStorage.liftStrokeFrames * x3_gScreenModeControlStorage.liftStrokeFrames);
        lift->position.vector.y =
            top.vector.y +
            (home.vector.y - top.vector.y) *
                ((x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane]) *
                 (x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane])) /
                (x3_gScreenModeControlStorage.liftStrokeFrames * x3_gScreenModeControlStorage.liftStrokeFrames);
        lift->position.vector.z =
            top.vector.z +
            (home.vector.z - top.vector.z) *
                ((x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane]) *
                 (x3_gScreenModeControlStorage.liftStrokeFrames - x3_gScreenModeControlStorage.liftHeight[lane])) /
                (x3_gScreenModeControlStorage.liftStrokeFrames * x3_gScreenModeControlStorage.liftStrokeFrames);
        delta.vector.x = lift->position.vector.x - previous.vector.x;
        delta.vector.y = lift->position.vector.y - previous.vector.y;
        delta.vector.z = lift->position.vector.z - previous.vector.z;
        if (delta.vector.x != 0.0f || delta.vector.y != 0.0f || delta.vector.z != 0.0f) {
            if (lift->position.vector.y <= 2.0f) {
                x3_backgroundNetImpulse(lift->position.vector.x + 1.0f, lift->position.vector.z + 1.0f, 0.25f);
            }
            /* Carry the actors standing on this lift. */
            for (actorIndex = 0; actorIndex < MOVING_ACTOR_COUNT; actorIndex++) {
                if (x3_gMovingActorSlots.slots[actorIndex].id != -1 &&
                    x3_gMovingActorSlots.slots[actorIndex].liftIndex == liftIndex) {
                    MovingActorSlot *rider = &x3_gMovingActorSlots.slots[actorIndex];

                    rider->position.vector.x += delta.vector.x;
                    rider->position.vector.y += delta.vector.y;
                    rider->position.vector.z += delta.vector.z;
                    if (delta.vector.y == 0.0f) {
                        rider->walkTarget = lift->position;
                    }
                    {
                        float standY = x3_gMovingActorSlots.slots[actorIndex].walkTarget.vector.y;
                        MovingActorSlot *raised = &x3_gMovingActorSlots.slots[actorIndex];

                        raised->walkTarget.vector.y = standY + 0.35f;
                        raised->velocity.y += delta.vector.y * 0.35f;
                        if (raised->motionState == ACTOR_STATE_SLOPE) {
                            raised->motionState = ACTOR_STATE_WALKING;
                        }
                    }
                    if (delta.vector.y > 0.0f) {
                        x3_gMovingActorSlots.slots[actorIndex].liftIndex = -1;
                        /* kept: __builtin_sinf and __builtin_cosf keep the loads in order across the calls. */
                        x3_gMovingActorSlots.slots[actorIndex].velocity.x =
                            __builtin_sinf(x3_gMovingActorSlots.slots[actorIndex].rotation.vector.y) *
                            knockbackSpeeds[x3_gScreenModeControlStorage.speedLevel];
                        x3_gMovingActorSlots.slots[actorIndex].velocity.z =
                            __builtin_cosf(x3_gMovingActorSlots.slots[actorIndex].rotation.vector.y) *
                            knockbackSpeeds[x3_gScreenModeControlStorage.speedLevel];
                    }
                }
            }
        }
        direction = LIFT_DIRECTION_NONE;
        if (delta.vector.x < 0.0f) {
            direction = LIFT_DIRECTION_GROUP_DOWN;
        }
        if (delta.vector.x > 0.0f) {
            direction = LIFT_DIRECTION_GROUP_UP;
        }
        if (delta.vector.y < 0.0f) {
            direction = LIFT_DIRECTION_ROW_DOWN;
        }
        if (delta.vector.y > 0.0f) {
            direction = LIFT_DIRECTION_ROW_UP;
        }
        if (delta.vector.z < 0.0f) {
            direction = LIFT_DIRECTION_COLUMN_DOWN;
        }
        if (delta.vector.z > 0.0f) {
            direction = LIFT_DIRECTION_COLUMN_UP;
        }
        if (direction == LIFT_DIRECTION_NONE) {
            continue;
        }
        if (delta.vector.x == 0.0f && delta.vector.y == 0.0f && delta.vector.z == 0.0f) {
            continue;
        }
        /* Push the actors this lift runs into. */
        for (actorIndex = 0; actorIndex < MOVING_ACTOR_COUNT; actorIndex++) {
            actor = &x3_gMovingActorSlots.slots[actorIndex];
            if (actor->id == -1 || actor->liftIndex == liftIndex) {
                continue;
            }
            if (actor->position.vector.x + actor->extent.vector.x <= lift->position.vector.x - 0.5f ||
                lift->position.vector.x + 0.5f <= actor->position.vector.x - actor->extent.vector.x ||
                actor->position.vector.z + actor->extent.vector.z <= lift->position.vector.z - 0.5f ||
                lift->position.vector.z + 0.5f <= actor->position.vector.z - actor->extent.vector.z ||
                actor->position.vector.y + actor->extent.vector.y <= lift->position.vector.y - 0.5f ||
                lift->position.vector.y + 0.5f <= actor->position.vector.y) {
                continue;
            }
            switch (direction) {
            case LIFT_DIRECTION_COLUMN_DOWN:
                actor->position.vector.z = lift->position.vector.z - 0.5f - actor->extent.vector.z * 1.01f;
                actor->velocity.z += delta.vector.z;
                actor->targetHeading = x3_gDirectionFacingYaw[0];
                actor->direction = 0;
                break;
            case LIFT_DIRECTION_GROUP_UP:
                actor->position.vector.x = lift->position.vector.x + 0.5f + actor->extent.vector.x * 1.01f;
                actor->velocity.x += delta.vector.x;
                actor->targetHeading = x3_gDirectionFacingYaw[1];
                actor->direction = 1;
                break;
            case LIFT_DIRECTION_COLUMN_UP:
                actor->position.vector.z = lift->position.vector.z + 0.5f + actor->extent.vector.z * 1.01f;
                actor->velocity.z += delta.vector.z;
                actor->targetHeading = x3_gDirectionFacingYaw[2];
                actor->direction = 2;
                break;
            case LIFT_DIRECTION_GROUP_DOWN:
                actor->position.vector.x = lift->position.vector.x - 0.5f - actor->extent.vector.x * 1.01f;
                actor->velocity.x += delta.vector.x;
                actor->targetHeading = x3_gDirectionFacingYaw[3];
                actor->direction = 3;
                break;
            case LIFT_DIRECTION_ROW_DOWN:
                actor->position.vector.y = lift->position.vector.y - 0.5f - actor->extent.vector.y * 1.01f;
                actor->velocity.y += delta.vector.y * 0.5f;
                break;
            case LIFT_DIRECTION_ROW_UP:
                actor->position.vector.y = lift->position.vector.y + 0.5f + 0.01f;
                actor->velocity.y += delta.vector.y * 0.5f;
                if (actor->motionState == ACTOR_STATE_SLOPE) {
                    actor->motionState = ACTOR_STATE_WALKING;
                }
                actor->velocity.x =
                    sinf(actor->rotation.vector.y) * knockbackSpeeds[x3_gScreenModeControlStorage.speedLevel];
                actor->velocity.z =
                    cosf(actor->rotation.vector.y) * knockbackSpeeds[x3_gScreenModeControlStorage.speedLevel];
                actor->targetHeading = actor->rotation.vector.y;
                x3_soundPlay(actorIndex, 0, 4);
                x3_actorVoicePlay(actorIndex, x3_Get_Rnd(0, 1) == 0 ? 6 : 8);
                x3_actorTableStartFaceEntry(actorIndex, 7);
                break;
            }
            if (direction >= 0 && direction < 5) {
                x3_soundPlay(actorIndex, 0, 5);
                x3_actorVoicePlay(actorIndex, x3_Get_Rnd(8, 9));
                x3_actorTableStartFaceEntry(actorIndex, 4);
                for (particleIndex = 0; particleIndex < 3; particleIndex++) {
                    f32 x;
                    f32 z;

                    divisor = x3_Get_Rnd(1, 5);
                    x = sinf(x3_gDirectionFacingYaw[direction] + x3_Get_Rnd(-500, 500) / 1000.0f) / divisor;
                    divisor = x3_Get_Rnd(1, 5);
                    z = cosf(x3_gDirectionFacingYaw[direction] + x3_Get_Rnd(-500, 500) / 1000.0f) / divisor;

                    x3_transformParticleSpawn(x3_gMovingActorSlots.slots[actorIndex].id + 39, &actor->position.vector, x,
                                           0.25f, z, 0.5f);
                }
            }
            if (actor->motionState == ACTOR_STATE_WALKING) {
                actor->motionState = ACTOR_STATE_IDLE;
            }
            if (x3_actorTableFindCollision(actorIndex) == -1) {
                continue;
            }
            x3_actorTablePushOut(actorIndex);
            if (x3_actorTableFindCollision(actorIndex) == -1) {
                continue;
            }
            x3_soundPlay(actorIndex, 0, 3);
            x3_actorVoicePlay(actorIndex, 10);
            actor->motionState = ACTOR_STATE_CRUSHED;
            actor->extent.vector.x = actor->extent.vector.z = 0.0f;
            actor->model->stateSpeed = 0.0f;
            actor->timer = 0;
            if (direction == LIFT_DIRECTION_COLUMN_DOWN || direction == LIFT_DIRECTION_COLUMN_UP) {
                actor->scale.vector.z = 0.0f;
            }
            if (direction == LIFT_DIRECTION_GROUP_UP || direction == LIFT_DIRECTION_GROUP_DOWN) {
                actor->scale.vector.x = 0.0f;
            }
            if (direction == LIFT_DIRECTION_ROW_DOWN || direction == LIFT_DIRECTION_ROW_UP) {
                actor->scale.vector.y = 0.0f;
            }
            switch (direction) {
            case LIFT_DIRECTION_COLUMN_DOWN:
                actor->position.vector.z = lift->position.vector.z - 0.5f;
                actor->velocity.z += delta.vector.z;
                break;
            case LIFT_DIRECTION_GROUP_UP:
                actor->position.vector.x = lift->position.vector.x + 0.5f;
                actor->velocity.x += delta.vector.x;
                break;
            case LIFT_DIRECTION_COLUMN_UP:
                actor->position.vector.z = lift->position.vector.z + 0.5f;
                actor->velocity.z += delta.vector.z;
                break;
            case LIFT_DIRECTION_GROUP_DOWN:
                actor->position.vector.x = lift->position.vector.x - 0.5f;
                actor->velocity.x += delta.vector.x;
                break;
            case LIFT_DIRECTION_ROW_DOWN:
                actor->position.vector.y = lift->position.vector.y - 0.5f;
                actor->velocity.y += delta.vector.y * 0.5f;
                break;
            case LIFT_DIRECTION_ROW_UP:
                actor->position.vector.y = lift->position.vector.y + 0.5f;
                actor->velocity.y += delta.vector.y * 0.5f;
                break;
            }
        }
    }
}

/* Sets up transform slot for the model of the cell at coord: a kind 1 block with another kind 1 block on top of
   it uses the stacked model, and a block below the new cell switches to its stacked model too. */
void x3_boardCellTransformSetup(s16 transformSlotIndex, EntryCoord *coord, s16 cellKind) {
    TransformSlot *transform;
    TransformPosition position;
    EntryCoord below;
    s16 cellKindWordOffset = cellKind * (sizeof(CellKindEntry) / sizeof(int));
    s16 modelKind = cellKindEntry(cellKindWordOffset)->modelKind;

    if (cellKind == BOARD_KIND_BLOCK && coord->rowIndex + 1 < BOARD_ROWS &&
        x3_gBoardTable->cells[(coord->rowIndex + 1) * BOARD_COLUMNS +
                           (coord->cellGroupIndex * (BOARD_ROWS * BOARD_COLUMNS) + coord->columnIndex)] == cellKind) {
        modelKind += BOARD_MODEL_STACKED_OFFSET;
    }
    x3_gScreenModeControlStorage
        .cellTransforms[BOARD_CELL_INDEX(coord->cellGroupIndex, coord->rowIndex, coord->columnIndex)] =
        transformSlotIndex;
    transform = &x3_gTransformPool->slots[transformSlotIndex];
    x3_boardCellCenter(coord, &position);
    transform->kind = modelKind;
    transform->position = position;
    transform->position.vector.w = 1.0f;
    transform->rotation.vector.x = transform->rotation.vector.z = 0.0f;
    transform->rotation.vector.w = 1.0f;
    transform->rotation.vector.y = cellKindEntry(cellKindWordOffset)->angle / 180.0f * 3.1415927f;
    transform->scale.vector.z = 1.0f;
    transform->scale.vector.y = 1.0f;
    transform->scale.vector.x = 1.0f;
    transform->scale.vector.w = 1.0f;
    transform->coord = *coord;
    below = *coord;
    below.rowIndex--;
    if (cellKind != 0 && coord->rowIndex >= 0 &&
        x3_gBoardTable->cells[BOARD_CELL_INDEX(below.cellGroupIndex, below.rowIndex, below.columnIndex)] == 1) {
        (x3_gTransformPool->slots + x3_transformPoolFindAt(&below))->kind =
            x3_gBoardCellKindTable[1].modelKind + BOARD_MODEL_STACKED_OFFSET;
    }
}

/* Returns the index of the live transform slot at coord, or -1. */
s16 x3_transformPoolFindAt(EntryCoord *coord) {
    s32 transformSlotIndex;

    for (transformSlotIndex = 0; transformSlotIndex < TRANSFORM_POOL_COUNT; transformSlotIndex++) {
        if (x3_gTransformPool->slots[transformSlotIndex].kind != -1 &&
            coord->cellGroupIndex == x3_gTransformPool->slots[transformSlotIndex].coord.cellGroupIndex &&
            coord->rowIndex == x3_gTransformPool->slots[transformSlotIndex].coord.rowIndex &&
            coord->columnIndex == x3_gTransformPool->slots[transformSlotIndex].coord.columnIndex) {
            return transformSlotIndex;
        }
    }
    return -1;
}

/* Advances the position, rotation, scale and alpha interpolations of actor by one step. Returns 1 when one of them
 * changed, 0 while paused or the input delay runs. */
s32 x3_actorStepInterpolation(MovingActorSlot *actor) {
    s32 changed = 0;

    if ((x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PAUSED) != 0 ||
        x3_gScreenModeControlStorage.inputDelayTicks > 0) {
        return 0;
    }
    if (actor->positionStep != -1) {
        x3_Get_MiddlePoint(&actor->positionFrom.vector, &actor->positionTo.vector, actor->positionStep,
                        actor->positionDuration, &actor->position.vector);
        actor->positionStep++;
        if (actor->positionStep > actor->positionDuration) {
            actor->positionStep = -1;
            actor->positionDuration = 0;
        }
        changed = 1;
    }
    if (actor->rotationStep != -1) {
        x3_Get_MiddlePoint(&actor->rotationFrom.vector, &actor->rotationTo.vector, actor->rotationStep,
                        actor->rotationDuration, &actor->rotation.vector);
        actor->rotationStep++;
        if (actor->rotationStep > actor->rotationDuration) {
            actor->rotationStep = -1;
            actor->rotationDuration = 0;
            if (actor->model != 0) {
                actor->targetHeading = actor->rotation.vector.y;
            }
        }
        changed = 1;
    }
    if (actor->scaleStep != -1) {
        actor->scale.vector.x = actor->scaleFrom.vector.x + (actor->scaleTo.vector.x - actor->scaleFrom.vector.x) *
                                                                actor->scaleStep / actor->scaleDuration;
        actor->scale.vector.y = actor->scaleFrom.vector.y + (actor->scaleTo.vector.y - actor->scaleFrom.vector.y) *
                                                                actor->scaleStep / actor->scaleDuration;
        actor->scale.vector.z = actor->scaleFrom.vector.z + (actor->scaleTo.vector.z - actor->scaleFrom.vector.z) *
                                                                actor->scaleStep / actor->scaleDuration;
        actor->scaleStep++;
        if (actor->scaleStep > actor->scaleDuration) {
            actor->scaleStep = -1;
            actor->scaleDuration = 0;
        }
        changed = 1;
    }
    if (actor->alphaStep != -1) {
        actor->fadeAlpha =
            actor->alphaFrom + (actor->alphaTo - actor->alphaFrom) * actor->alphaStep / actor->alphaDuration;
        actor->alphaStep++;
        if (actor->alphaStep > actor->alphaDuration) {
            actor->alphaStep = -1;
            actor->alphaDuration = 0;
        }
        changed = 1;
    }
    return changed;
}

/* Steps the moving actors unless paused or input-delayed: motion, lifts, push-out and still-frame counting. Then copies
 * every actor to its model and projects its screen position. */
void x3_actorTableUpdate(void) {
    s32 i;
    MovingActorSlot *actor;
    XenoActor *model;
    TransformPosition point;

    if (!(x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PAUSED) && x3_gScreenModeControlStorage.inputDelayTicks <= 0) {
        for (i = 0; i < MOVING_ACTOR_COUNT; i++) {
            x3_gMovingActorSlots.slots[i].previousPosition = x3_gMovingActorSlots.slots[i].position;
            if (x3_gMovingActorSlots.slots[i].id != -1) {
                x3_actorTableStepMotion(i);
            }
        }
        if (x3_gScreenModeControlStorage.screenMode == 9 || x3_gScreenModeControlStorage.screenMode == 21 ||
            x3_gScreenModeControlStorage.screenMode == 17) {
            x3_boardLiftsUpdate();
        }
        x3_actorTablePushOutAll();
        for (i = 0; i < MOVING_ACTOR_COUNT; i++) {
            if (x3_gMovingActorSlots.slots[i].id == -1 || x3_gMovingActorSlots.slots[i].liftIndex != -1) {
                continue;
            }
            if (x3_gMovingActorSlots.slots[i].previousPosition.vector.x == x3_gMovingActorSlots.slots[i].position.vector.x &&
                x3_gMovingActorSlots.slots[i].previousPosition.vector.y == x3_gMovingActorSlots.slots[i].position.vector.y &&
                x3_gMovingActorSlots.slots[i].previousPosition.vector.z == x3_gMovingActorSlots.slots[i].position.vector.z) {
                x3_gMovingActorSlots.slots[i].stillFrames++;
            } else {
                x3_gMovingActorSlots.slots[i].stillFrames = 0;
            }
        }
    } else {
        /* kept: the unused pointer keeps the four-pass loop; with an empty body the compiler would delete it. */
        for (i = 0; i < MOVING_ACTOR_COUNT; i++) {
            actor = &x3_gMovingActorSlots.slots[i];
        }
    }
    if ((x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PAUSED) || x3_gScreenModeControlStorage.inputDelayTicks > 0) {
        for (i = 0; i < MOVING_ACTOR_COUNT; i++) {
            model = x3_gMovingActorSlots.slots[i].model;
            if (x3_gMovingActorSlots.slots[i].id != -1) {
                model->stateSpeed = 0.0f;
            }
        }
        return;
    }
    for (i = 0; i < MOVING_ACTOR_COUNT; i++) {
        actor = &x3_gMovingActorSlots.slots[i];
        model = actor->model;
        if (actor->id == -1 || actor->motionState == ACTOR_STATE_SPAWNING ||
            actor->motionState == ACTOR_STATE_SPAWN_HURRIED) {
            continue;
        }
        model->drawFlags = (model->drawFlags & ~0x8000) | 0x8000000;
        if (actor->eventFlags & ACTOR_EVENT_SHOWN) {
            model->drawFlags &= ~4;
        } else {
            model->drawFlags |= 4;
        }
        x3_actorStepInterpolation(actor);
        model->position = actor->position.alignedVector;
        model->rotation = actor->rotation.alignedVector;
        model->scale = actor->scale.alignedVector;
        if (actor->fadeAlpha == 1.0f) {
            model->drawFlags &= ~0x10000;
        } else {
            model->alpha = actor->fadeAlpha;
            model->drawFlags |= 0x10000;
        }
        model->light = x3_gScreenModeControlStorage.lightSets[2].actorLight;
        point = actor->position;
        point.vector.y += actor->extent.vector.y;
        x3_boardProjectToScreen(&point.vector, &actor->screenPosition);
    }
}

/* Updates the falling, spinning and shrinking transforms, then draws every live transform slot. */
void x3_transformPoolUpdateDraw(void) {
    s32 transformSlotIndex;
    TransformSlot *transform;
    float distance;

    x3_pxySetColorScale(&x3_gScreenModeControlStorage.fadeColor);
    for (transformSlotIndex = 0; transformSlotIndex < TRANSFORM_POOL_COUNT; transformSlotIndex++) {
        transform = &x3_gTransformPool->slots[transformSlotIndex];
        if (transform->kind == -1) {
            continue;
        }
        if (!(x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_PAUSED) &&
            x3_gScreenModeControlStorage.inputDelayTicks <= 0) {
            if (transform->flags & TRANSFORM_FLAG_FALLING) {
                transform->velocity.y -= 0.02f;
                transform->velocity.x *= 0.95f;
                transform->velocity.z *= 0.95f;
            }
            transform->position.vector.x += transform->velocity.x;
            transform->position.vector.y += transform->velocity.y;
            transform->position.vector.z += transform->velocity.z;
            if (transform->flags & TRANSFORM_FLAG_SPINNING) {
                transform->rotation.vector.y += 0.2f;
            }
            if (transform->flags & TRANSFORM_FLAG_SHRINKING) {
                transform->scale.vector.x = transform->scale.vector.y = transform->scale.vector.z =
                    x3_floatApproach(transform->scale.vector.x, 0.0f, 8.0f);
                if (--transform->lifetime <= 0) {
                    transform->kind = -1;
                }
            }
        }
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackTrans(&transform->position.vector);
        x3_xglMatrixStackRotZ(transform->rotation.vector.z);
        x3_xglMatrixStackRotY(transform->rotation.vector.y);
        x3_xglMatrixStackRotX(transform->rotation.vector.x);
        x3_xglMatrixStackScale(&transform->scale.vector);
        x3_xglMatrixStackSave(transform->matrix);
        x3_nmlModelSetLight(&x3_gScreenModeControlStorage.lightSets[0].light);
        distance = x3_Get_Distance3D(&transform->position.vector, &x3_gScreenModeControlStorage.cameraPosition);
        if (transform->opacity < 1.0f) {
            if (distance < 1.0f) {
                continue;
            }
            x3_nmlModelSetStencil(1);
            if (distance < 3.0f) {
                x3_nmlModelSetTransparency(transform->opacity * (distance - 1.0f) * 0.5f);
            } else {
                x3_nmlModelSetTransparency(transform->opacity);
            }
            x3_nmlModelSetZwrite(1);
        } else if (transformSlotIndex != 5) {
            if (distance < 1.0f) {
                continue;
            }
            if (distance < 3.0f) {
                x3_nmlModelSetStencil(1);
                x3_nmlModelSetTransparency((distance - 1.0f) * 0.5f);
                x3_nmlModelSetZwrite(1);
            }
        }
        x3_nmlModelSetDrawMatrix(transform->matrix);
        x3_nmlModelSetTexture(x3_gLoadedResources[RESOURCE_TEXTURE(transform->kind)]);
        transform->phase = (transform->phase + 1) % 0x8000;
        x3_pxySetAnimTime(transform->phase);
        x3_pxySubmitModel(x3_gLoadedResources[RESOURCE_MODEL(transform->kind)]);
    }
}

/* Returns the index of the effect record pair equal to pair (two bytes), or -1. */
s16 x3_effectPairFind(u8 *effectBytePair) {
    s32 effectPairIndex;

    for (effectPairIndex = 0; effectPairIndex < x3_gWorldTable->shownGroupCount; effectPairIndex++) {
        if (effectBytePair[0] == x3_gWorldTable->groupCodes[effectPairIndex].effectByteA &&
            effectBytePair[1] == x3_gWorldTable->groupCodes[effectPairIndex].effectByteB) {
            return effectPairIndex;
        }
    }
    return -1;
}

/* Copies the first effect byte pair of effect record effectRecordId into effectBytePairOut. */
void x3_copyEffectRecordPair(s32 effectRecordId, u8 *effectBytePairOut) {
    s32 effectRecordOffset = (effectRecordId << 16) >> 15;

    /* kept: the table header displacement stays on each byte load; array indexing adds an address instruction. */
    effectBytePairOut[0] = ((WorldTable *)(effectRecordOffset + (s32)x3_gWorldTable))->groupCodes[0].effectByteA;
    effectBytePairOut[1] = ((WorldTable *)(effectRecordOffset + (s32)x3_gWorldTable))->groupCodes[0].effectByteB;
}

/* Byte offset of a CellKindEntry field. */
#define ENTRY_FIELD_OFFSET(field) ((s32) & ((CellKindEntry *)0)->field)

/* A byte of the cell-kind table entry at word index 'word' (kind * words per entry, truncated to s16 as the original
   does), at the byte offset of a field. The offset is a parameter so the table address stays in one register. */
static inline u8 cellKindByte(s16 cellKindWordIndex, s32 cellKindFieldOffset) {
    return ((u8 *)((int *)x3_gBoardCellKindTable + cellKindWordIndex))[cellKindFieldOffset];
}

/* Writes board source to the stage file of stage: a 48x48 preview bitmap, then the board. */
void x3_boardSaveStageFile(s16 sourceBoard, s16 stageNumber) {
    char path[] = "host0:/home/xeno/vcd-f/x3u/mg1/com/Stage/Stage_0000.BMP";
    unsigned char pixels[STAGE_FILE_PIXELS_SIZE];
    BoardBitmapHeader bitmapHeader;
    s32 fileDescriptor;
    s32 i;
    unsigned char *clearPixel;
    s32 cellGroupIndex;
    s32 rowIndex;
    s32 columnIndex;
    long long pixelByteOffset;
    s16 cellKind;
    s16 colorWord;

    path[47] = stageNumber / 100 + '0';
    path[48] = stageNumber / 10 % 10 + '0';
    path[49] = '0';
    path[50] = stageNumber % 10 + '0';
    sceRemove(path);
    fileDescriptor = sceOpen(path, 0x602, 0x1FF);
    bitmapHeader.signature = BMP_SIGNATURE;
    bitmapHeader.fileSize = STAGE_FILE_BOARD_OFFSET;
    bitmapHeader.reservedA = bitmapHeader.reservedB = 0;
    bitmapHeader.pixelOffset = STAGE_FILE_HEADER_SIZE;
    bitmapHeader.headerSize = BMP_INFO_HEADER_SIZE;
    bitmapHeader.width = STAGE_IMAGE_SIZE;
    bitmapHeader.height = STAGE_IMAGE_SIZE;
    bitmapHeader.planes = 1;
    bitmapHeader.bitsPerPixel = STAGE_IMAGE_BITS_PER_PIXEL;
    bitmapHeader.compression = 0;
    bitmapHeader.imageSize = STAGE_FILE_PIXELS_SIZE;
    bitmapHeader.horizontalResolution = 0;
    bitmapHeader.verticalResolution = 0;
    bitmapHeader.colorCount = 0;
    bitmapHeader.importantColorCount = 0;
    for (i = (STAGE_FILE_PIXELS_SIZE - 1), clearPixel = pixels + (STAGE_FILE_PIXELS_SIZE - 1); i >= 0; i--) {
        *clearPixel-- = 0;
    }
    for (rowIndex = 0; rowIndex < BOARD_ROWS; rowIndex++) {
        for (cellGroupIndex = 0; cellGroupIndex < BOARD_CELL_GROUPS; cellGroupIndex++) {
            for (columnIndex = 0; columnIndex < BOARD_COLUMNS; columnIndex++) {
                cellKind = x3_gBoardTable[sourceBoard].cells[BOARD_CELL_INDEX(cellGroupIndex, rowIndex, columnIndex)];
                pixelByteOffset = 0x1A70 - rowIndex * 141 + cellGroupIndex * 6 - columnIndex * 288;
                colorWord = cellKind * (sizeof(CellKindEntry) / sizeof(int));
                if (cellKind != 0) {
                    u8 red;
                    u8 green;
                    u8 blue;
                    red = cellKindByte(colorWord, ENTRY_FIELD_OFFSET(red));
                    green = cellKindByte(colorWord, ENTRY_FIELD_OFFSET(green));
                    blue = cellKindByte(colorWord, ENTRY_FIELD_OFFSET(blue));
                    pixels[pixelByteOffset + 2] = red;
                    pixels[pixelByteOffset + 1] = green;
                    pixels[pixelByteOffset] = blue;
                    pixels[pixelByteOffset + 5] = red;
                    pixels[pixelByteOffset + 4] = green;
                    pixels[pixelByteOffset + 3] = blue;
                    pixels[pixelByteOffset - 142] = red;
                    pixels[pixelByteOffset - 143] = green;
                    pixels[pixelByteOffset - 144] = blue;
                    pixels[pixelByteOffset - 139] = red;
                    pixels[pixelByteOffset - 140] = green;
                    pixels[pixelByteOffset - 141] = blue;
                }
            }
        }
    }
    sceWrite(fileDescriptor, &bitmapHeader.signature, sizeof(bitmapHeader.signature));
    sceWrite(fileDescriptor, &bitmapHeader.fileSize, 4);
    sceWrite(fileDescriptor, &bitmapHeader.reservedA, sizeof(bitmapHeader.reservedA));
    sceWrite(fileDescriptor, &bitmapHeader.reservedB, sizeof(bitmapHeader.reservedB));
    sceWrite(fileDescriptor, &bitmapHeader.pixelOffset, 4);
    sceWrite(fileDescriptor, &bitmapHeader.headerSize, 4);
    sceWrite(fileDescriptor, &bitmapHeader.width, 4);
    sceWrite(fileDescriptor, &bitmapHeader.height, 4);
    sceWrite(fileDescriptor, &bitmapHeader.planes, sizeof(bitmapHeader.planes));
    sceWrite(fileDescriptor, &bitmapHeader.bitsPerPixel, sizeof(bitmapHeader.bitsPerPixel));
    sceWrite(fileDescriptor, &bitmapHeader.compression, 4);
    sceWrite(fileDescriptor, &bitmapHeader.imageSize, 4);
    sceWrite(fileDescriptor, &bitmapHeader.horizontalResolution, 4);
    sceWrite(fileDescriptor, &bitmapHeader.verticalResolution, 4);
    sceWrite(fileDescriptor, &bitmapHeader.colorCount, 4);
    sceWrite(fileDescriptor, &bitmapHeader.importantColorCount, 4);
    sceWrite(fileDescriptor, pixels, sizeof(pixels));
    x3_gBoardTable[sourceBoard].cameraFocus = x3_gScreenModeControlStorage.cameraFocus;
    x3_gBoardTable[sourceBoard].cameraPitch = x3_gScreenModeControlStorage.cameraPitch;
    x3_gBoardTable[sourceBoard].cameraYaw = x3_gScreenModeControlStorage.cameraYaw;
    x3_gBoardTable[sourceBoard].cameraDistance = x3_gScreenModeControlStorage.cameraDistance;
    sceWrite(fileDescriptor, &x3_gBoardTable[sourceBoard], sizeof(BoardImage));
    sceClose(fileDescriptor);
    x3_gBoardTable[stageNumber + STAGE_CACHE_BOARD_BASE] = x3_gBoardTable[sourceBoard];
    x3_gScreenModeControlStorage.stageCacheLoaded[stageNumber] = 1;
    x3_optionStageBitClear(stageNumber);
}
/* Loads saved stage `stage` into board `destination` of gBoardTable (-1: only check that it exists). The
   stage file is read into the board at gSpareBoard, its board data moved to the start of that buffer, and kept as
   board stage + 2 so the next load needs no CD read. Returns 0 when the file is missing. */
int x3_boardLoadStageFile(s16 destinationBoard, s16 stageNumber) {
    unsigned char *fileBoard;
    BoardImage *spareBoard;
    char path[] = "mg1\\com\\Stage\\Stage_0000.BMP";

    /* kept: fileBoard is set in two steps, the same as the buffer pointer below. */
    fileBoard = (unsigned char *)x3_gSpareBoard;
    fileBoard += STAGE_FILE_BOARD_OFFSET;
    spareBoard = x3_gSpareBoard;

    if (x3_gScreenModeControlStorage.stageCacheLoaded[stageNumber] == 1) {
        if (destinationBoard == -1) {
            return 1;
        }
        x3_gBoardTable[destinationBoard] = x3_gBoardTable[stageNumber + STAGE_CACHE_BOARD_BASE];
    } else {
        path[20] = stageNumber / 100 + '0';
        path[21] = stageNumber / 10 % 10 + '0';
        path[22] = '0';
        path[23] = stageNumber % 10 + '0';
        if (x3_xglCdGetFileSize(path) <= 0) {
            return 0;
        }
        if (destinationBoard == -1) {
            return 1;
        }
        x3_xglCdReadFile(path, x3_gSpareBoard, CD_READ_NO_EXTRACT, CD_NOTIFY_DUMMY);
        memmove(x3_gSpareBoard, fileBoard, sizeof(BoardImage));
        x3_gBoardTable[destinationBoard] = *spareBoard;
        x3_gScreenModeControlStorage.stageCacheLoaded[stageNumber] = 1;
        x3_gBoardTable[stageNumber + STAGE_CACHE_BOARD_BASE] = *spareBoard;
    }
    return 1;
}

/* Swaps boards 0 and 1 of gBoardTable through the board at gSpareBoard. */
void x3_boardSwapFirstTwo(void) {
    BoardImage *spareBoard = x3_gSpareBoard;

    *spareBoard = x3_gBoardTable[0];
    x3_gBoardTable[0] = x3_gBoardTable[1];
    x3_gBoardTable[1] = *spareBoard;
}

s16 x3_boardSolidSlotAtPoint(TransformPosition *point);

/* Probes twelve points of the actor's box (four corners at the feet, the top and half height) with
   boardSolidSlotAtPoint; returns the first hit, or -1. */
int x3_actorTableFindCollision(s16 actorIndex) {
    TransformPosition points[ACTOR_PROBE_POINTS];
    s32 i;
    s16 hit;

    for (i = 0; i < ACTOR_PROBE_POINTS; i++) {
        points[i].vector = x3_gMovingActorSlots.slots[actorIndex].position.vector;
    }
    points[0].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[0].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[1].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[1].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[2].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[2].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[3].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[3].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[4].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[4].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[4].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y;
    points[5].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[5].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[5].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y;
    points[6].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[6].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[6].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y;
    points[7].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[7].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[7].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y;
    points[8].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[8].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[8].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y * 0.5f;
    points[9].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[9].vector.z -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[9].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y * 0.5f;
    points[10].vector.x -= x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[10].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[10].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y * 0.5f;
    points[11].vector.x += x3_gMovingActorSlots.slots[actorIndex].extent.vector.x;
    points[11].vector.z += x3_gMovingActorSlots.slots[actorIndex].extent.vector.z;
    points[11].vector.y += x3_gMovingActorSlots.slots[actorIndex].extent.vector.y * 0.5f;
    x3_debugDrawPoints(points, &points[7], 1);
    for (i = 0; i < 4; i++) {
        x3_debugDrawLine(&points[i], &points[i + 4], 1);
    }
    for (i = 0; i < ACTOR_PROBE_POINTS; i++) {
        hit = x3_boardSolidSlotAtPoint(&points[i]);
        if (hit != -1) {
            x3_debugDrawMarker(&points[i], 5, 0.2f);
            return hit;
        }
    }
    return -1;
}

/* Returns the index of the lift whose box overlaps the actor's box, or -1. Nothing calls it. */
s8 x3_actorFindStandingLift(s16 actorIndex) {
    MovingActorSlot *actor = &x3_gMovingActorSlots.slots[actorIndex];
    TransformSlot *lift;
    s32 liftIndex;

    for (liftIndex = 0; liftIndex < LIFT_COUNT; liftIndex++) {
        if (x3_gBoardTable->liftTravel[liftIndex] == -1) {
            continue;
        }
        lift = &x3_gTransformPool->slots[LIFT_FIRST_SLOT + liftIndex];
        if (actor->position.vector.x + actor->extent.vector.x <= lift->position.vector.x - 0.5f ||
            lift->position.vector.x + 0.5f <= actor->position.vector.x - actor->extent.vector.x ||
            actor->position.vector.z + actor->extent.vector.z <= lift->position.vector.z - 0.5f ||
            lift->position.vector.z + 0.5f <= actor->position.vector.z - actor->extent.vector.z ||
            actor->position.vector.y + actor->extent.vector.y <= lift->position.vector.y - 0.5f ||
            lift->position.vector.y + 0.5f <= actor->position.vector.y) {
            continue;
        }
        return liftIndex;
    }
    return -1;
}

/* 1 when the box of actor `actorIndex` (position +- extent, from its feet up) overlaps the model on the cell at
   coord (+-0.5); 0 when not or when the cell has no model. */
s32 x3_actorTableOverlapsCell(s16 actorIndex, EntryCoord *coord) {
    MovingActorSlot *actor = &x3_gMovingActorSlots.slots[actorIndex];
    s16 transformIndex = x3_transformPoolFindAt(coord);
    TransformSlot *transform;

    if (transformIndex == -1) {
        return 0;
    }
    transform = &x3_gTransformPool->slots[transformIndex];
    if (actor->position.vector.x + actor->extent.vector.x <= transform->position.vector.x - 0.5f) {
        return 0;
    }
    if (transform->position.vector.x + 0.5f <= actor->position.vector.x - actor->extent.vector.x) {
        return 0;
    }
    if (actor->position.vector.z + actor->extent.vector.z <= transform->position.vector.z - 0.5f) {
        return 0;
    }
    if (transform->position.vector.z + 0.5f <= actor->position.vector.z - actor->extent.vector.z) {
        return 0;
    }
    if (actor->position.vector.y + actor->extent.vector.y <= transform->position.vector.y - 0.5f) {
        return 0;
    }
    if (transform->position.vector.y + 0.5f <= actor->position.vector.y) {
        return 0;
    }
    return 1;
}

/* The transform slot of the lift or board cell that point is inside, or -1. Slopes (kinds 2..5) count only below
   their surface; other cells only when their kind is standable. */
s16 x3_boardSolidSlotAtPoint(TransformPosition *point) {
    EntryCoord coord;
    TransformPosition center;
    s32 i;
    s16 cellKind;
    s16 propertyWord;
    f32 height = 0.0f;
    f32 fractionX;
    f32 fractionZ;

    for (i = 0; i < LIFT_COUNT; i++) {
        if (x3_gBoardTable->liftTravel[i] != -1) {
            TransformSlot *lift = &x3_gTransformPool->slots[i + LIFT_FIRST_SLOT];
            if (point->vector.x <= lift->position.vector.x - 0.5f ||
                point->vector.x >= lift->position.vector.x + 0.5f ||
                point->vector.y <= lift->position.vector.y - 0.5f ||
                point->vector.y >= lift->position.vector.y + 0.5f ||
                point->vector.z <= lift->position.vector.z - 0.5f ||
                point->vector.z >= lift->position.vector.z + 0.5f) {
                continue;
            }
            return i + LIFT_FIRST_SLOT;
        }
    }
    x3_boardCellAtPosition(point, &coord);
    if ((u16)coord.cellGroupIndex >= BOARD_CELL_GROUPS) {
        return -1;
    }
    if ((u16)coord.rowIndex >= BOARD_ROWS) {
        return -1;
    }
    if ((u16)coord.columnIndex >= BOARD_COLUMNS) {
        return -1;
    }
    cellKind = x3_gBoardTable->cells[BOARD_CELL_INDEX(coord.cellGroupIndex, coord.rowIndex, coord.columnIndex)];
    /* gBoardCellKindTable[kind].standable, read as word kind * 7 + 2 of the table through a short index (kept: the
       word index is truncated to 16 bits; a field access is not). */
    propertyWord = cellKind * (sizeof(CellKindEntry) / sizeof(int)) + BOARD_ENTRY_STANDABLE_WORD;
    if (cellKind >= BOARD_KIND_SLOPE_FIRST && cellKind <= BOARD_KIND_SLOPE_LAST) {
        x3_boardCellCenter(&coord, &center);
        fractionX = point->vector.x - (s32)point->vector.x;
        fractionZ = point->vector.z - (s32)point->vector.z;
        switch (cellKind) {
        case 2: height = x3_gScreenModeControlStorage.boardOrigin.vector.y + fractionZ + coord.rowIndex; break;
        case 3: height = x3_gScreenModeControlStorage.boardOrigin.vector.y + 1.0f - fractionX + coord.rowIndex; break;
        case 4: height = x3_gScreenModeControlStorage.boardOrigin.vector.y + 1.0f - fractionZ + coord.rowIndex; break;
        case 5: height = x3_gScreenModeControlStorage.boardOrigin.vector.y + fractionX + coord.rowIndex; break;
        }
        if (point->vector.y < height) {
            return x3_transformPoolFindAt(&coord);
        }
        return -1;
    }
    if (((int *)x3_gBoardCellKindTable)[propertyWord] == 1) {
        return x3_transformPoolFindAt(&coord);
    }
    return -1;
}
