/*
 * OV04 original TU 6: 0x00a90940..0x00a974e0 (38 functions)
 */
#include "common.h"
#include "ov04/screen_mode_control.h"
#include "ov04/option_state.h"
#include "ov04/placed_record.h"
#include "ov04/effect_record.h"
#include "ov04/get.h"
#include "ov04/libc.h"
#include "ov04/actor.h"
#include "ov04/board_play.h"
#include "ov04/screen_modes.h"
#include "ov04/menus.h"
#include "ov04/hud.h"
#include "ov04/transform_pool.h"
#include "ov04/voice.h"
#include "ov04/minigame_main.h"
#include "ov04/pad.h"
#include "ov04/board_setup.h"
#include "ov04/helpers.h"
#include "ov04/password.h"
#include "ov04/options.h"
#include "ov04/text_util.h"
#include "ov04/best_records.h"
#include "ov04/main_calls.h"
#include "x3_release.h"
#include "x3_text.h"

/* Stages and stage groups: a group holds ten stages; group 8 shows the titles of the saved boards 82..91 in its
   stage menu; stage 89 is the tenth saved board, and clearing it always ends at the milestone screen. */
#define STAGE_GROUP_COUNT 10
#define STAGE_GROUP_SAVED 8
#define STAGE_MILESTONE_SPECIAL 89
#define STAGE_HINT_TEXT_FIRST 0x12B
#define PLACED_RECORD_GROUP_MARKER_FIRST 42
#define MENU_INPUT_DELAY_FRAMES 20
#define SCREEN_COUNTDOWN_FRAMES 0x78

void x3_boardTitleInputOpen(void);

void x3_helpPagesOpen(void);
void x3_testPlayPauseMenuUpdate(void);
void x3_boardPasswordOpen(void);
void x3_editorNoticeOpen(void);

extern char x3_gResultTimesText[];
extern char x3_gResultScoresText[];
s32 x3_stageMilestoneCheck(signed char mode);

/* Opens the stage group menu on screenMode: one text per group, the locked groups marked. The screen it
   was opened from is kept as the return screen. */
void x3_stageGroupMenuOpen(s16 screenMode) {
    s32 rowSpacing;
    s32 groupMenuSize;
    s32 groupRow;
    s32 messageId;

    if (x3_gMasterCodeActive == 1) {
        groupMenuSize = STAGE_GROUP_COUNT;
        rowSpacing = 32;
    } else {
        groupMenuSize = (x3_gScreenModeControlStorage.unlockedStages == 8) ? 8 : 6;
        rowSpacing = (x3_gScreenModeControlStorage.unlockedStages == 8) ? 34 : 40;
    }
    x3_messageShowEntry(0x26E, 8, 96, 32, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (groupRow = 0; groupRow < groupMenuSize && x3_gWorldTable->groupTexts[groupRow][0] != 0; groupRow++) {
        messageId = x3_messageShow(x3_gWorldTable->groupTexts[groupRow], 8, groupRow * 8 + 32,
                                   groupRow * rowSpacing + 100, -1, -1, 0, 0, 2.0f, 0, 0x80272F5F);
        x3_gScreenModeControlStorage.menuTexts[groupRow] = messageId;
        x3_gScreenModeControlStorage.menuTextColors[groupRow] = 0x80272F5F;
        if (groupRow >= x3_gScreenModeControlStorage.unlockedStages) {
            /* The message handle is the s16 the text functions take. */
            x3_textStepSetVisibility(&x3_gScreenModeControlStorage.messageTable.messages[(s16)messageId].step, 0.75f);
            {
                s16 randomX = x3_Get_Rnd(0, 512);
                s16 randomY = x3_Get_Rnd(0, 448);

                x3_placedRecordSetup(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 74, randomX, randomY, 4.0f, 0, -1);
            }
            x3_placedRecordSetScale(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 1.0f, 8.0f);
            x3_placedRecordSetAlpha(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 255.0f, x3_Get_Rnd(4, 32));
            x3_placedRecordSetTarget(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, groupRow * 8 + 20,
                                     groupRow * rowSpacing + 116, 4.0f, 4.0f);
            x3_gScreenModeControlStorage.menuTextColors[groupRow] = 0x60272F5F;
        }
        if (x3_optionStageBitRangeAllSet(groupRow * STAGES_PER_GROUP, groupRow * STAGES_PER_GROUP + 9) == 1) {
            x3_textStepSetColourText(
                &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[groupRow]]
                     .step,
                0x70275F5F);
            x3_textStepSetVisibility(
                &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[groupRow]]
                     .step,
                0.875f);
            {
                s16 randomX = x3_Get_Rnd(0, 512);
                s16 randomY = x3_Get_Rnd(0, 448);

                x3_placedRecordSetup(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 73, randomX, randomY, 4.0f, 0, -1);
            }
            x3_placedRecordSetScale(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 1.0f, 8.0f);
            x3_placedRecordSetAlpha(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, 255.0f, x3_Get_Rnd(4, 32));
            x3_placedRecordSetTarget(groupRow + PLACED_RECORD_GROUP_MARKER_FIRST, groupRow * 8 + 20,
                                     groupRow * rowSpacing + 116, 4.0f, 4.0f);
            x3_gScreenModeControlStorage.menuTextColors[groupRow] = 0x70275F5F;
        }
    }
    x3_gScreenModeControlStorage.menuTexts[groupRow] = -1;
    if (!x3_gMasterCodeActive) {
        /* kept: the operand order of rowSpacing * groupRow decides the emitted code. */
        x3_gScreenModeControlStorage.menuTexts[groupRow] =
            x3_messageShow(x3_gWorldTable->groupTexts[8], 8, groupRow * 8 + 32, rowSpacing * groupRow + 100, -1, -1, 0,
                           0, 2.0f, 0, 0x80272F5F);
        x3_gScreenModeControlStorage.menuTextColors[groupRow] = 0x80272F5F;
        x3_gScreenModeControlStorage.menuTexts[groupRow + 1] = -1;
    }
    x3_gWorldTable->shownGroupCount = groupRow; /* scratch: the number of groups shown, not a count of pairs */
    x3_gScreenModeControlStorage.countdownTicks = 0;
    x3_gScreenModeControlStorage.returnScreenMode = x3_gScreenModeControlStorage.screenMode;
    x3_gScreenModeControlStorage.screenMode = screenMode;
    x3_gsMenuDimFadeSet(1);
}
/* Stage group menu input: a group opens the stage menu of the current screen; cancel opens the screen the
   menu was opened from (main, pause, stage start, result or editor). Locked groups play a refusal sound. */
void x3_stageGroupMenuUpdate(void) {
    s16 placedRecordIndex;
    s16 menuChoice;
    s16 textHandle;
    s32 groupMenuSize;
    s32 rowSpacing;
    Vector4 position;

    if (x3_Get_Rnd(0, 1) == 0) {
        placedRecordIndex = x3_Get_Rnd(0, 9) + PLACED_RECORD_GROUP_MARKER_FIRST;
        x3_placedRecordSetScale(placedRecordIndex, x3_Get_Rnd(50, 150) / 100.0f, 4.0f);
    }
    if (x3_gMasterCodeActive == 1) {
        groupMenuSize = STAGE_GROUP_COUNT;
        rowSpacing = 32;
    } else {
        groupMenuSize = x3_gScreenModeControlStorage.unlockedStages == 8 ? 9 : 7;
        rowSpacing = x3_gScreenModeControlStorage.unlockedStages == 8 ? 34 : 40;
    }
    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, groupMenuSize, 1);
    switch (menuChoice) {
    case -2: break;
    case -1:
        switch (x3_gScreenModeControlStorage.screenMode) {
        case SCREEN_GROUP_MENU_FROM_MAIN:
            x3_mainMenuOpen();
            x3_menuCursorInit(1);
            break;
        case SCREEN_GROUP_MENU_FROM_PAUSE:
            x3_pauseMenuOpen();
            x3_menuCursorInit(1);
            break;
        case SCREEN_GROUP_MENU_FROM_STAGE_START:
            x3_stageStartMenuOpen();
            x3_menuCursorInit(1);
            break;
        case SCREEN_GROUP_MENU_FROM_RESULT:
            x3_resultMenuOpen();
            x3_menuCursorInit(1);
            break;
        case SCREEN_GROUP_MENU_EDITOR_LOAD:
        case SCREEN_GROUP_MENU_EDITOR_SAVE:
            x3_editorMenuOpen();
            x3_menuCursorInit(1);
            break;
        }
        break;
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * rowSpacing + 100.0f + 20.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        if (!x3_gMasterCodeActive && ((groupMenuSize == 7 && x3_gScreenModeControlStorage.menuCursor == 6) ||
                                      (groupMenuSize == 9 && x3_gScreenModeControlStorage.menuCursor == 8))) {
            x3_messageShowEntry(0x197, 0xC, 0x120, 0x60, -1, -1, 0, &position, 1.0f, 0, -1);
        } else {
            if (x3_gScreenModeControlStorage.unlockedStages <= x3_gScreenModeControlStorage.menuCursor) {
                x3_messageShowEntry(0x199 + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x120, 0x60, -1, -1, 0,
                                    &position, 1.0f, 0, -1);
            } else {
                x3_messageShowEntry(0x18F + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x120, 0x60, -1, -1, 0,
                                    &position, 1.0f, 0, -1);
            }
        }
        break;
    default:
        x3_gScreenModeControlStorage.selectedStageGroup = menuChoice;
        if (!x3_gMasterCodeActive && ((groupMenuSize == 7 && x3_gScreenModeControlStorage.menuCursor == 6) ||
                                      (groupMenuSize == 9 && x3_gScreenModeControlStorage.menuCursor == 8))) {
            x3_gScreenModeControlStorage.selectedStageGroup = STAGE_GROUP_SAVED;
        } else if (x3_gScreenModeControlStorage.unlockedStages <= x3_gScreenModeControlStorage.menuCursor) {
            x3_soundPlay(-1, 5, 3);
            return;
        }
        switch (x3_gScreenModeControlStorage.screenMode) {
        case SCREEN_GROUP_MENU_FROM_MAIN:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_MAIN, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        case SCREEN_GROUP_MENU_FROM_PAUSE:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_PAUSE, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        case SCREEN_GROUP_MENU_FROM_STAGE_START:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_STAGE_START, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        case SCREEN_GROUP_MENU_FROM_RESULT:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_RESULT, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        case SCREEN_GROUP_MENU_EDITOR_LOAD:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_EDITOR_LOAD, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        case SCREEN_GROUP_MENU_EDITOR_SAVE:
            x3_stageMenuOpen(SCREEN_STAGE_MENU_EDITOR_SAVE, x3_gScreenModeControlStorage.selectedStageGroup);
            break;
        }
        x3_menuCursorInit(0);
        if (x3_gScreenModeControlStorage.selectedStageGroup ==
            x3_gScreenModeControlStorage.stageNumber / STAGES_PER_GROUP) {
            x3_gScreenModeControlStorage.menuCursor = x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP;
        } else {
            x3_gScreenModeControlStorage.menuCursor = 0;
        }
        break;
    }
    if (menuChoice >= -1) {
        x3_messageCloseKind(8);
        x3_messageCloseKind(0xC);
        x3_placedRecordFadeOutRange(0x2A, 0x33);
    }
}

/* .rodata: the stage menu strings, after the jump tables of stageGroupMenuUpdate. */
const char x3_gStageMenuRowPrefix[8] = " 0.";
/* JP: ×
 * EN: × (an empty stage row) */
const char x3_gStageEmptyText[8] = "\xa1"
                                   "\xdf"
                                   "";

/* Opens the stage menu of a group (ten rows): each row shows its stage name, or the locked text. Group 8 rows
   show the titles of the saved boards 82..91. */
void x3_stageMenuOpen(s16 screenMode, s16 stageGroup) {
    char rowTemplate[8];
    unsigned char *labelDigit;
    unsigned char *firstRowText;
    s32 rowIndex;
    /* kept: the byte offset (not an index) decides the address arithmetic. */
    s32 boardImageOffset;
    s32 lastRowIndex;
    s16 stageNumber;
    ScreenModeControl *screen;
    const char *rowPrefix = x3_gStageMenuRowPrefix;
    __builtin_memcpy(rowTemplate, rowPrefix, 4);

    screen = &x3_gScreenModeControlStorage;
    if (stageGroup == -1) {
        screen->selectedStageGroup = screen->stageNumber / STAGES_PER_GROUP;
    } else {
        screen->selectedStageGroup = stageGroup;
    }
    firstRowText = x3_gStageMenuTexts[0];
    for (rowIndex = 0, lastRowIndex = 9, boardImageOffset = 80 * sizeof(BoardImage), labelDigit = firstRowText + 1;
         rowIndex < STAGES_PER_GROUP;
         boardImageOffset += sizeof(BoardImage), labelDigit += sizeof(x3_gStageMenuTexts[0]), rowIndex++) {
        x3_gStageMenuTexts[rowIndex][0] = 0;
        strcpy(x3_gStageMenuTexts[rowIndex], rowTemplate);
        x3_gStageMenuTexts[rowIndex][0] = rowIndex == lastRowIndex ? '1' : ' ';
        if (rowIndex != lastRowIndex) {
            x3_gStageMenuTexts[rowIndex][1] = rowIndex + '1';
        } else {
            *labelDigit = '0';
        }
        if (x3_gWorldTable->groupCounts[x3_gScreenModeControlStorage.selectedStageGroup] - 1 < rowIndex) {
            strcat(x3_gStageMenuTexts[rowIndex], x3_gStageEmptyText);
        } else if (x3_gScreenModeControlStorage.selectedStageGroup != STAGE_GROUP_SAVED) {
            strcat(x3_gStageMenuTexts[rowIndex],
                   TEXT_ENTRY(x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP + rowIndex + 99));
        } else {
            strcat(x3_gStageMenuTexts[rowIndex], ((BoardImage *)((u8 *)x3_gBoardTable + boardImageOffset))[2].title);
        }
    }
    x3_messageShow(x3_gWorldTable->groupTexts[x3_gScreenModeControlStorage.selectedStageGroup], 9, 28, 52, -1, -1, 0, 0,
                   2.0f, 0, 0x80005F2F);
    for (rowIndex = 0; rowIndex < STAGES_PER_GROUP; rowIndex++) {
        rowTemplate[6] = rowIndex + '1';
        stageNumber = x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP + rowIndex;
        if ((unsigned short)stageNumber < 5 || stageNumber == 10 || stageNumber == 11 || stageNumber == 12 ||
            stageNumber == 14 || stageNumber == 13) {
            x3_gScreenModeControlStorage.menuTexts[rowIndex] =
                x3_messageShow(x3_gStageMenuTexts[rowIndex], 9, rowIndex * 8 + 40, rowIndex * 32 + 100, -1, -1, 0, 0,
                               2.0f, 0, 0x80273F5F);
            x3_gScreenModeControlStorage.menuTextColors[rowIndex] = 0x80273F5F;
            if (x3_optionStageBitTest(x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP + rowIndex) ==
                1) {
                x3_textStepSetVisibility(&x3_gScreenModeControlStorage.messageTable
                                              .messages[x3_gScreenModeControlStorage.menuTexts[rowIndex]]
                                              .step,
                                         0.75f);
                {
                    s16 randomX = x3_Get_Rnd(0, 512);
                    s16 randomY = x3_Get_Rnd(0, 448);

                    x3_placedRecordSetup(rowIndex, 73, randomX, randomY, 4.0f, 0, -1);
                }
                x3_placedRecordSetScale(rowIndex, 1.0f, 8.0f);
                x3_placedRecordSetAlpha(rowIndex, 255.0f, x3_Get_Rnd(4, 32));
                x3_placedRecordSetTarget(rowIndex, rowIndex * 8 + 20, rowIndex * 32 + 116, 4.0f, 4.0f);
                x3_gScreenModeControlStorage.menuTextColors[rowIndex] = 0x70273F5F;
            }
        } else {
            x3_gScreenModeControlStorage.menuTexts[rowIndex] =
                x3_messageShow(x3_gStageMenuTexts[rowIndex], 9, rowIndex * 8 + 40, rowIndex * 32 + 100, -1, -1, 0, 0,
                               2.0f, 0, 0x80272F5F);
            x3_gScreenModeControlStorage.menuTextColors[rowIndex] = 0x80272F5F;
            if (x3_optionStageBitTest(x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP + rowIndex) ==
                1) {
                x3_textStepSetVisibility(&x3_gScreenModeControlStorage.messageTable
                                              .messages[x3_gScreenModeControlStorage.menuTexts[rowIndex]]
                                              .step,
                                         0.75f);
                {
                    s16 randomX = x3_Get_Rnd(0, 512);
                    s16 randomY = x3_Get_Rnd(0, 448);

                    x3_placedRecordSetup(rowIndex, 73, randomX, randomY, 4.0f, 0, -1);
                }
                x3_placedRecordSetScale(rowIndex, 1.0f, 8.0f);
                x3_placedRecordSetAlpha(rowIndex, 255.0f, x3_Get_Rnd(4, 32));
                x3_placedRecordSetTarget(rowIndex, rowIndex * 8 + 20, rowIndex * 32 + 116, 4.0f, 4.0f);
                x3_gScreenModeControlStorage.menuTextColors[rowIndex] = 0x60272F5F;
            }
        }
    }
    x3_gScreenModeControlStorage.menuTexts[rowIndex] = -1;
    x3_gScreenModeControlStorage.countdownTicks = 0;
    x3_gScreenModeControlStorage.returnScreenMode = x3_gScreenModeControlStorage.screenMode;
    x3_gScreenModeControlStorage.screenMode = screenMode;
    if (x3_gScreenModeControlStorage.selectedStageGroup >= STAGE_GROUP_COUNT) {
        x3_gScreenModeControlStorage.selectedStageGroup = 0;
    }
    x3_gScreenModeControlStorage.stageMenuCount =
        x3_gWorldTable->groupCounts[x3_gScreenModeControlStorage.selectedStageGroup];
    x3_gsMenuDimFadeSet(1);
}

/* Stage menu input (ten stages, three columns): a stage in column 0 is loaded for play or into the editor, or the
   edited board is saved over it (editor save screen); in the popup the columns show the description, the best time and
   the best score of the stage. Cancel goes to the group menu (or back to the editor menu from the save screen). */
void x3_stageMenuUpdate(void) {
    s16 placedRecordIndex;
    s16 stageNumber;
    s16 textHandle;
    s16 menuChoice;
    TransformPosition position;

    if (x3_Get_Rnd(0, 1) == 0) {
        placedRecordIndex = x3_Get_Rnd(0, 9);
        x3_placedRecordSetScale(placedRecordIndex, x3_Get_Rnd(50, 150) / 100.0f, 4.0f);
    }
    menuChoice = x3_menuCursorUpdate(-0x40, 0x38, 3, STAGES_PER_GROUP, 1);
    switch (menuChoice) {
    case -2: break;
    case -1:
        switch (x3_gScreenModeControlStorage.screenMode) {
        case SCREEN_STAGE_MENU_FROM_MAIN:
            x3_stageGroupMenuOpen(SCREEN_GROUP_MENU_FROM_MAIN);
            x3_menuCursorInit(1);
            break;
        case SCREEN_STAGE_MENU_FROM_PAUSE:
            x3_stageGroupMenuOpen(SCREEN_GROUP_MENU_FROM_PAUSE);
            x3_menuCursorInit(1);
            break;
        case SCREEN_STAGE_MENU_FROM_STAGE_START:
            x3_stageGroupMenuOpen(SCREEN_GROUP_MENU_FROM_STAGE_START);
            x3_menuCursorInit(1);
            break;
        case SCREEN_STAGE_MENU_FROM_RESULT:
            x3_stageGroupMenuOpen(SCREEN_GROUP_MENU_FROM_RESULT);
            x3_menuCursorInit(1);
            break;
        case SCREEN_STAGE_MENU_EDITOR_LOAD:
            x3_stageGroupMenuOpen(SCREEN_GROUP_MENU_EDITOR_LOAD);
            x3_menuCursorInit(1);
            break;
        case SCREEN_STAGE_MENU_EDITOR_SAVE:
            x3_editorMenuOpen();
            x3_menuCursorInit(1);
            break;
        }
        break;
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.vector.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.vector.y = x3_gScreenModeControlStorage.menuCursor * 32.0f + 20.0f + 100.0f;
        position.vector.z = 0.0f;
        position.vector.w = 1.0f;
        switch (x3_gScreenModeControlStorage.menuColumn) {
        case 0:
            x3_messageShowEntry(0xC7 + x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP +
                                    x3_gScreenModeControlStorage.menuCursor,
                                0xC, 0x120, 0x60, -1, -1, 0, &position.vector, 1.0f, 0, -1);
            break;
        case 1:
            x3_bestTimesFormat(x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP +
                                   x3_gScreenModeControlStorage.menuCursor,
                               x3_gBestTimesText, 0x3D);
            x3_messageShow(x3_gBestTimesText, 0xC, 0x130, 0x60, -1, -1, 0, &position.vector, 1.0f, 0, -1);
            break;
        case 2:
            x3_bestScoresFormat(x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP +
                                    x3_gScreenModeControlStorage.menuCursor,
                                x3_gBestScoresText, 0x3D);
            x3_messageShow(x3_gBestScoresText, 0xC, 0x130, 0x60, -1, -1, 0, &position.vector, 1.0f, 0, -1);
            break;
        }
        break;
    default:
        stageNumber = x3_gScreenModeControlStorage.selectedStageGroup * STAGES_PER_GROUP + menuChoice / 3;
        switch (x3_gScreenModeControlStorage.screenMode) {
        case SCREEN_STAGE_MENU_FROM_MAIN:
        case SCREEN_STAGE_MENU_FROM_PAUSE:
        case SCREEN_STAGE_MENU_FROM_STAGE_START:
        case SCREEN_STAGE_MENU_FROM_RESULT:
            if (x3_boardLoadStageFile(-1, stageNumber) == 1) {
                x3_boardLoadStart(stageNumber, 1);
                x3_gsMenuDimFadeSet(0);
            } else {
                x3_messageLogAdd(x3_text(X3_TEXT_OV04_G_STAGE_FILE_ERROR_TEXT));
            }
            break;
        case SCREEN_STAGE_MENU_EDITOR_LOAD:
            if (x3_boardLoadStageFile(-1, stageNumber) == 1) {
                x3_boardLoadStart(stageNumber, 0);
                x3_editorMenuOpen();
                x3_menuCursorInit(1);
                x3_gsMenuDimFadeSet(0);
            } else {
                x3_messageLogAdd(x3_text(X3_TEXT_OV04_G_STAGE_FILE_ERROR_TEXT));
            }
            break;
        case SCREEN_STAGE_MENU_EDITOR_SAVE:
            x3_boardSaveStageFile(0, stageNumber);
            x3_editorMenuOpen();
            x3_menuCursorInit(1);
            break;
        }
        break;
    }
    if (menuChoice >= -1) {
        x3_messageCloseKind(9);
        x3_messageCloseKind(0xC);
        x3_placedRecordFadeOutRange(0, 9);
    }
}

/* Opens the result screen (0x12) of the stage just played: its title, the best time and score texts, the menu
   and the stage's bit in the second bitmap (optionStageBitSet). */
void x3_resultMenuOpen(void) {
    s32 i;
    s32 resultTextCount;
    Vector4 position;

    x3_placedRecordFadeOutRange(0x2A, 0x49);
    x3_messageCloseKind(0x12);
    x3_messageCloseKind(0x15);
    x3_messageCloseKind(0x11);
    x3_messageShowEntry(0x283, 4, 0x60, 0x10, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    x3_bestTimesFormat(x3_gScreenModeControlStorage.stageNumber, x3_gResultTimesText, 0x3D);
    x3_bestScoresFormat(x3_gScreenModeControlStorage.stageNumber, x3_gResultScoresText, 0x3D);
    x3_messageShow(x3_gResultTimesText, 4, 0x60, 0x48, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
    x3_messageShow(x3_gResultScoresText, 4, 0x130, 0x48, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
    if (!x3_optionStageBitTest(x3_gScreenModeControlStorage.stageNumber)) {
        x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_FIRST_CLEAR;
    }
    x3_optionStageBitSet(x3_gScreenModeControlStorage.stageNumber);
    x3_stageGroupClearReward(x3_gScreenModeControlStorage.stageNumber);
    if (x3_stageMilestoneCheck(1) == 0) {
        for (i = 0; i < 3; i++) {
            x3_gScreenModeControlStorage.menuTexts[i] =
                x3_messageShowEntry(0x284 + i, 4, 0x30, 0x118 + i * 0x28, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
            x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
        }
        x3_gScreenModeControlStorage.menuTexts[i] = -1;
        x3_gScreenModeControlStorage.countdownTicks = 0;
        resultTextCount = 3;
    } else {
        x3_gScreenModeControlStorage.menuTexts[0] =
            x3_messageShowEntry(0x28A, 4, 0x30, 0x118, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[0] = 0x802F4F5F;
        x3_gScreenModeControlStorage.menuTexts[1] = -1;
        x3_gScreenModeControlStorage.countdownTicks = 1;
        resultTextCount = 1;
    }
    if (x3_gScreenModeControlStorage.resultRows[0] >= 0) {
        position.x = 112.0f;
        position.y = x3_gScreenModeControlStorage.resultRows[0] * 32.0f + 120.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_gScreenModeControlStorage.menuTexts[resultTextCount] =
            x3_messageShowEntry(0x28C, 4, 8, 0xE8, -1, -1, 0, &position, 1.0f, 0, 0x6C000F3F);
        x3_gScreenModeControlStorage.menuTextColors[resultTextCount] = 0x6C000F3F;
        x3_gScreenModeControlStorage.menuTexts[resultTextCount + 1] = -1;
        x3_soundPlay(-1, 2, x3_gScreenModeControlStorage.resultRows[0] == 0 ? 5 : 6);
    }
    if (x3_gScreenModeControlStorage.resultRows[1] >= 0) {
        position.x = 312.0f;
        position.y = x3_gScreenModeControlStorage.resultRows[1] * 32.0f + 120.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_gScreenModeControlStorage.menuTexts[resultTextCount + 1] =
            x3_messageShowEntry(0x28C, 4, 0xD0, 0xE8, -1, -1, 0, &position, 1.0f, 0, 0x6C000F3F);
        x3_gScreenModeControlStorage.menuTextColors[resultTextCount + 1] = 0x6C000F3F;
        x3_gScreenModeControlStorage.menuTexts[resultTextCount + 2] = -1;
        x3_soundPlay(-1, 2, x3_gScreenModeControlStorage.resultRows[1] == 0 ? 5 : 6);
    }
    x3_gScreenModeControlStorage.screenMode = SCREEN_RESULT_MENU;
    x3_gsMenuDimFadeSet(1);
}

/* Result screen input: the entries pulse their colour; the first entry plays the next stage (or leaves when a
   stage milestone is reached), the second opens the stage menu, the third returns to the title. */
void x3_resultMenuUpdate(void) {
    s32 resultTextCount;
    s16 red;
    s16 green;
    s16 blue;
    unsigned char *colorBytes;
    s32 menuChoice;
    s32 textHandle;
    TransformPosition position;

    if (x3_gScreenModeControlStorage.countdownTicks == 0) {
        resultTextCount = 3;
    } else {
        resultTextCount = 1;
    }
    colorBytes = (u8 *)&x3_gScreenModeControlStorage.menuTextColors[resultTextCount];
    red = colorBytes[0];
    green = colorBytes[1];
    blue = colorBytes[2];
    red = (int)(ZGS_DOUBLE(red + (191 - red) * __builtin_fabs((127 - x3_gScreenModeControlStorage.colorPulseFrame)) *
                                     0.0078125));
    green = (int)(ZGS_DOUBLE(
        green + (191 - green) * __builtin_fabs((127 - x3_gScreenModeControlStorage.colorPulseFrame)) * 0.0078125));
    blue = (int)(ZGS_DOUBLE(blue + (191 - blue) * __builtin_fabs((127 - x3_gScreenModeControlStorage.colorPulseFrame)) *
                                       0.0078125));
    if (x3_gScreenModeControlStorage.menuTexts[resultTextCount] != -1) {
        x3_textStepSetColourText(
            &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[resultTextCount]]
                 .step,
            ((blue << 16) + (green << 8) + red) |
                (x3_gScreenModeControlStorage.menuTextColors[x3_gScreenModeControlStorage.menuCursor] & 0xFF000000));
    }
    if (x3_gScreenModeControlStorage.menuTexts[resultTextCount + 1] != -1) {
        x3_textStepSetColourText(
            &x3_gScreenModeControlStorage.messageTable
                 .messages[x3_gScreenModeControlStorage.menuTexts[resultTextCount + 1]]
                 .step,
            ((blue << 16) + (green << 8) + red) |
                (x3_gScreenModeControlStorage.menuTextColors[x3_gScreenModeControlStorage.menuCursor] & 0xFF000000));
    }
    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, resultTextCount, 0);
    switch (menuChoice) {
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.vector.y = x3_gScreenModeControlStorage.menuCursor * 40.0f + 20.0f + 280.0f;
        position.vector.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.vector.z = 0.0f;
        position.vector.w = 1.0f;
        if (resultTextCount == 3) {
            x3_messageShowEntry(0x287 + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x110, 0x130, -1, -1, 0,
                                &position.vector, 1.0f, 0, -1);
        } else {
            x3_messageShowEntry(0x28B, 0xC, 0x110, 0x130, -1, -1, 0, &position.vector, 1.0f, 0, -1);
        }
        break;
    case -2: break;
    case -1: break;
    case 0:
        if (x3_stageMilestoneCheck(0) == 0) {
            x3_boardLoadStart(x3_gScreenModeControlStorage.stageNumber + 1, 1);
            x3_gsMenuDimFadeSet(0);
        }
        break;
    case 1:
        x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_RESULT, -1);
        x3_menuCursorInit(0);
        break;
    case 2:
        x3_titleScreenOpen();
        x3_gsMenuDimFadeSet(0);
        break;
    }
    if (menuChoice >= 0) {
        x3_messageCloseKind(4);
        x3_messageCloseKind(0xC);
        x3_placedRecordFadeOutRange(0x6B, 0x7D);
    }
}

/* Opens the stage start menu (screen 0x0E): three entries, and a fourth one (the stage hint) unless the hint text
   starts with 'N' (NoHint!). */
void x3_stageStartMenuOpen(void) {
    s32 i;

    x3_placedRecordFadeOutRange(0x2A, 0x49);
    x3_messageShowEntry(0x28D, 5, 0x60, 0x84, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < 3; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x28E + i, 5, 0x30, 0xC8 + i * 0x28, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    if (x3_gTextData[x3_gTextOffsets[STAGE_HINT_TEXT_FIRST + x3_gScreenModeControlStorage.stageNumber]] == 'N') {
        x3_gScreenModeControlStorage.menuTexts[3] = -1;
    } else {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x28E + i, 5, 0x30, 0xC8 + i * 0x28, -1, -1, 0, 0, 2.0f, 0, 0x80272F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x80272F5F;
        x3_gScreenModeControlStorage.menuTexts[4] = -1;
    }
    x3_gScreenModeControlStorage.screenMode = SCREEN_STAGE_START_MENU;
    x3_gScreenModeControlStorage.countdownTicks = 0;
    x3_gsMenuDimFadeSet(1);
}

/* Stage start menu input: 0 starts the stage, 1 returns to the stage menu, 2 leaves to the title, 3 adds a
   random text to the message log and keeps the menu open. */
void x3_stageStartMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    Vector4 position;

    menuChoice = x3_menuCursorUpdate(
        -0x10, 0x38, 1,
        x3_gTextData[x3_gTextOffsets[STAGE_HINT_TEXT_FIRST + x3_gScreenModeControlStorage.stageNumber]] == 'N' ? 3 : 4,
        0);
    switch (menuChoice) {
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 40.0f + 200.0f + 20.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        if (x3_gScreenModeControlStorage.menuCursor != 3) {
            x3_messageShowEntry(0x292 + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x100, 0xE0, -1, -1, 0, &position,
                                1.0f, 0, -1);
        } else {
            x3_messageShowEntry(STAGE_HINT_TEXT_FIRST + x3_gScreenModeControlStorage.stageNumber, 0xC, 0xE8, 0xE0, -1,
                                -1, 0, &position, 1.0f, 0, -1);
        }
        break;
    case 0:
        x3_boardLoadStart(x3_gScreenModeControlStorage.stageNumber, 1);
        x3_gsMenuDimFadeSet(0);
        x3_gScreenModeControlStorage.modeBits |= 0x10000;
        break;
    case 1:
        x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_STAGE_START, -1);
        x3_menuCursorInit(0);
        break;
    case 2:
        x3_titleScreenOpen();
        x3_gsMenuDimFadeSet(0);
        break;
    case 3:
        menuChoice = -2;
        x3_messageLogAddEntry(x3_Get_Rnd(0, 0x1C) + 0x1D9);
        break;
    }
    if (menuChoice >= 0) {
        x3_messageCloseKind(5);
        x3_messageCloseKind(0xC);
        x3_placedRecordFadeOutRange(0x6B, 0x7D);
        x3_gsMenuDimFadeSet(0);
    }
}

/* Returns 1 when the stage just cleared (stageNumber) is stage 89, completes a group or unlocks one.
   With queryOnly 0 it also shows the milestone texts and enters screen SCREEN_MILESTONE (37). */
s32 x3_stageMilestoneCheck(signed char queryOnly) {
    s32 isMilestone;
    s16 stageNumber;

    isMilestone = 0;
    /* kept: the do { } while (0) decides the emitted prologue order. */
    do {
        stageNumber = x3_gScreenModeControlStorage.stageNumber;
        if (stageNumber == STAGE_MILESTONE_SPECIAL) {
            if (!queryOnly) {
                x3_recordTextShowEntry(0x38F, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                x3_recordTextShowEntry(0x390, 0x2A, 0x54, 0xE0, 0x14, 0.6f, 0, -1);
                x3_messageShowEntry(0x30A, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
            }
            isMilestone = 1;
        } else if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_FIRST_CLEAR) {
            if (x3_optionStageBitRangeAllSet(0, 59) == 1) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x391, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x392, 0x2A, 0x54, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x303, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else if (x3_optionStageBitRangeAllSet(0, 49) == 1 && x3_gScreenModeControlStorage.stageNumber < 50) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x393, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x394, 0x2A, 0x5E, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x304, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                    x3_gScreenModeControlStorage.unlockedStages = 6;
                }
                isMilestone = 1;
            } else if (x3_optionStageBitRangeAllSet(x3_gScreenModeControlStorage.stageNumber -
                                                        x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP,
                                                    x3_gScreenModeControlStorage.stageNumber -
                                                        x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP +
                                                        9) == 0) {
                if (x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP == 9) {
                    if (!queryOnly) {
                        x3_recordTextShowEntry(0x395, 0x1A, 0x6A, 0xC0, 0x1E, 1.0f, 0, -1);
                        x3_recordTextShowEntry(0x396, 0x2A, 0x72, 0xE0, 0x14, 0.6f, 0, -1);
                        x3_messageShowEntry(0x309, 0x21, 0x50, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                    }
                    isMilestone = 1;
                }
            } else if (x3_optionStageBitRangeAllSet(0, x3_gScreenModeControlStorage.unlockedStages * STAGES_PER_GROUP -
                                                           1) == 0) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x397, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x398, 0x2A, 0x5E, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x305, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else if (x3_gScreenModeControlStorage.unlockedStages * STAGES_PER_GROUP - 1 <=
                       x3_gScreenModeControlStorage.stageNumber / STAGES_PER_GROUP * 10 + 9) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x399, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x39A, 0x2A, 0x4A, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x306, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else if (x3_optionStageBitRangeAllSet(x3_gScreenModeControlStorage.stageNumber -
                                                        x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP,
                                                    x3_gScreenModeControlStorage.stageNumber -
                                                        x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP +
                                                        9) == 1) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x39B, 0x1A, 0x1F, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x39C, 0x2A, 0x5E, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x305, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            }
        } else if (x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP == 9) {
            if (x3_optionStageBitRangeAllSet(x3_gScreenModeControlStorage.stageNumber -
                                                 x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP,
                                             x3_gScreenModeControlStorage.stageNumber -
                                                 x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP + 9) ==
                0) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x39D, 0x1A, 0x4C, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x39E, 0x2A, 0x5E, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x307, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else if (x3_optionStageBitRangeAllSet(0, x3_gScreenModeControlStorage.unlockedStages * STAGES_PER_GROUP -
                                                           1) == 0) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x39F, 0x1A, 0x4C, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x3A0, 0x2A, 0x5E, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x305, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else if (x3_gScreenModeControlStorage.stageNumber >=
                       x3_gScreenModeControlStorage.unlockedStages * STAGES_PER_GROUP - 1) {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x3A1, 0x1A, 0x4C, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x3A2, 0x2A, 0x4A, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x308, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            } else {
                if (!queryOnly) {
                    x3_recordTextShowEntry(0x3A3, 0x1A, 0x4C, 0xC0, 0x1E, 1.0f, 0, -1);
                    x3_recordTextShowEntry(0x3A4, 0x2A, 0x72, 0xE0, 0x14, 0.6f, 0, -1);
                    x3_messageShowEntry(0x308, 0x21, 0x28, 0x118, -1, -1, 0, 0, 2.0f, 5, 0x741F343F);
                }
                isMilestone = 1;
            }
        }
        if (!queryOnly) {
            x3_gScreenModeControlStorage.screenMode = SCREEN_MILESTONE;
            x3_gScreenModeControlStorage.countdownTicks = 0;
            if (isMilestone == 1) {
                x3_soundPlay(-1, 2, 4);
                x3_soundDefaultSlotReset();
                x3_gsMenuDimFadeSet(1);
                x3_placedRecordFadeOutRange(0x4A, 0x52);
                x3_characterVoicePlay(x3_Get_Rnd(0, 3), 5);
            }
        }
    } while (0);

    return isMilestone;
}

/* Waits for the confirm or start button, then closes the screen and starts a 120-frame countdown. */
void x3_screenContinueOnButton(void) {
    if (x3_PadData[0].heldAndPressed & PAD_PRESSED(PAD_START | PAD_CIRCLE)) {
        x3_messageCloseKind(0x21);
        x3_placedRecordFadeOutRange(0x1A, 0x29);
        x3_placedRecordFadeOutRange(0x2A, 0x49);
        x3_soundPlay(-1, 5, 2);
        x3_screenCountdownStart(SCREEN_COUNTDOWN_FRAMES);
        x3_gsMenuDimFadeSet(0);
    }
}

void x3_testPlayPauseMenuOpen(void);

/* Opens the pause menu (screen 0x0A); while test playing an edited board, the test play version. */
void x3_pauseMenuOpen(void) {
    s32 lane;
    s32 i;

    for (lane = 0; lane < LIFT_LANE_COUNT; lane++) {
        x3_gScreenModeControlStorage.liftPad[lane] = x3_gOptionWords.liftPad[lane];
    }
    if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_TEST_PLAY) {
        x3_testPlayPauseMenuOpen();
        return;
    }
    x3_messageShowEntry(0x295, 2, 0x80, 0x30, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < (x3_gMasterCodeActive == 1 ? 7 : 6); i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x296 + i, 2, 0x30, 0x64 + i * 0x28, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    x3_gScreenModeControlStorage.menuTexts[i] = -1;
    x3_gScreenModeControlStorage.screenMode = SCREEN_PAUSE_MENU;
    x3_soundPlay(-1, 5, 0x1A);
    x3_gsMenuDimFadeSet(1);
}

/* Pause menu input: 0 continue, 1 retry, 2 stage menu, 3 options, 4 help pages, 5 title, 6 board editor (master
   code only). */
void x3_pauseMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    Vector4 position;

    if (x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_TEST_PLAY) {
        x3_testPlayPauseMenuUpdate();
        return;
    }
    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, x3_gMasterCodeActive == 1 ? 7 : 6, 1);
    switch (menuChoice) {
    case -1:
        x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
        x3_gsMenuDimFadeSet(0);
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
        break;
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 16.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 40.0f + 20.0f + 100.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_messageShowEntry(0x29D + x3_gScreenModeControlStorage.menuCursor, 0xC, 0xE0, 0xC0, -1, -1, 0, &position,
                            1.0f, 0, -1);
        break;
    case 0:
        x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
        break;
    case 1:
        x3_boardLoadStart(x3_gScreenModeControlStorage.stageNumber, 1);
        x3_gsMenuDimFadeSet(0);
        x3_gScreenModeControlStorage.modeBits |= 0x10000;
        break;
    case 2:
        x3_stageMenuOpen(SCREEN_STAGE_MENU_FROM_PAUSE, -1);
        x3_menuCursorInit(0);
        break;
    case 3:
        x3_optionMenuOpen(x3_gScreenModeControlStorage.screenMode);
        x3_menuCursorInit(1);
        break;
    case 4:
        x3_helpPagesOpen();
        x3_menuCursorInit(1);
        break;
    case 5:
        x3_titleScreenOpen();
        x3_gsMenuDimFadeSet(0);
        break;
    case 6: x3_boardEditorOpen(1); break;
    }
    if (menuChoice >= -1) {
        x3_messageCloseKind(2);
        x3_messageCloseKind(0xC);
        x3_gsMenuDimFadeSet(0);
        if (menuChoice == -1 || menuChoice == 0) {
            x3_gScreenModeControlStorage.inputDelayTicks = MENU_INPUT_DELAY_FRAMES;
        }
    }
}

/* Opens the pause menu of a test play (an edited board). */
void x3_testPlayPauseMenuOpen(void) {
    s32 i;

    x3_messageShowEntry(0x2A4, 2, 0x80, 0x30, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < 5; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2A5 + i, 2, 0x30, 0x64 + i * 0x28, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    x3_gScreenModeControlStorage.menuTexts[i] = -1;
    x3_gScreenModeControlStorage.screenMode = SCREEN_PAUSE_MENU;
    x3_soundPlay(-1, 5, 0x1A);
    x3_gsMenuDimFadeSet(1);
}

/* Pause menu input of a test play: 0 continue, 1 restart the test (needs a kind C cell), 2 options, 3 help
   pages, 4 board editor. */
void x3_testPlayPauseMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    Vector4 position;

    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, 5, 1);
    switch (menuChoice) {
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 16.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 40.0f + 20.0f + 100.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_messageShowEntry(0x2AA + x3_gScreenModeControlStorage.menuCursor, 0xC, 0xF0, 0xC0, -1, -1, 0, &position,
                            1.0f, 0, -1);
        break;
    case -1:
    case 0:
        x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
        x3_gsMenuDimFadeSet(0);
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
        break;
    case 1:
        if (x3_boardLacksKindC() != 1) {
            x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
            x3_actorTableRemoveRange(-1, -1);
            x3_boardPlayStart();
            x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_TEST_PLAY;
            x3_gsMenuDimFadeSet(0);
        }
        break;
    case 2:
        x3_optionMenuOpen(x3_gScreenModeControlStorage.screenMode);
        x3_menuCursorInit(1);
        break;
    case 3:
        x3_helpPagesOpen();
        x3_menuCursorInit(1);
        break;
    case 4: x3_boardEditorOpen(1); break;
    }
    if (menuChoice >= -1) {
        x3_messageCloseKind(2);
        x3_messageCloseKind(0xC);
        x3_gsMenuDimFadeSet(0);
        if (menuChoice == -1 || menuChoice == 0) {
            x3_gScreenModeControlStorage.inputDelayTicks = MENU_INPUT_DELAY_FRAMES;
        }
    }
}

/* Opens the stage ready screen (0x0D) when START is pressed during play; shows its three texts. */
void x3_stageReadyOpen(void) {
    x3_gScreenModeControlStorage.screenMode = SCREEN_STAGE_READY;
    x3_gScreenModeControlStorage.countdownTicks = 0;
    x3_recordTextShowEntry(0x389, 0x2A, 0x150, 0x160, 0x20, 1.0f, 0, -1);
    x3_recordTextShowEntry(0x38A, 0x2F, 0x150, 0x180, 0x20, 1.0f, 0, -1);
    x3_recordTextShowEntry(0x38B, 0x34, 0x130, 0x1A2, 0x20, 1.0f, 0, -1);
    x3_soundPlay(-1, 5, 0x1A);
}

extern char x3_gLiftPadText[];

/* Screen 13, before and between play: the buttons assign the lift lanes to their controller, the camera moves
   freely; start restores the saved assignments and starts play. */
void x3_stageReadyUpdate(void) {
    u16 laneButtons[4] = {PAD_CIRCLE, PAD_CROSS, PAD_TRIANGLE, PAD_SQUARE};
    s16 placedRecordIndex;
    s32 port;
    s32 lane;
    s32 assignmentChanged = 0;
    s32 liftPadSum;
    f32 scaleDivisor = 100.0f;

    placedRecordIndex = x3_Get_Rnd(0, 16) + 42;
    x3_placedRecordSetScale(placedRecordIndex, zgs_console_div(x3_Get_Rnd(50, 150), scaleDivisor), 4.0f);
    placedRecordIndex = x3_Get_Rnd(0, 16) + 42;
    x3_placedRecordSetScale(placedRecordIndex, zgs_console_div(x3_Get_Rnd(50, 150), scaleDivisor), 4.0f);
    placedRecordIndex = x3_Get_Rnd(0, 8) + 74;
    x3_placedRecordSetScale(placedRecordIndex, x3_Get_Rnd(50, 150) / 200.0f, 4.0f);
    if (x3_PadData[0].rightY > 0 || x3_PadData[0].rightX != 0 || x3_PadData[0].leftY > 0 || x3_PadData[0].leftX != 0) {
        x3_gScreenModeControlStorage.modeBits &= ~0x40;
    }
    for (port = 0; port < 2; port++) {
        s32 pressedButtons = x3_PadData[port].pressed;

        for (lane = 0; lane < LIFT_LANE_COUNT; lane++) {
            if (pressedButtons & laneButtons[lane]) {
                x3_gScreenModeControlStorage.liftPad[lane] = port;
                x3_gLiftPadText[16 + lane * 8] = port + '1';
                x3_gOptionWords.liftPad[lane] = port;
                if (x3_gScreenModeControlStorage.countdownTicks == 0) {
                    x3_gScreenModeControlStorage.countdownTicks = 1;
                }
                assignmentChanged = 1;
            }
        }
    }
    if (assignmentChanged == 1) {
        liftPadSum = x3_gScreenModeControlStorage.liftPad[0] + x3_gScreenModeControlStorage.liftPad[1] +
                     x3_gScreenModeControlStorage.liftPad[2] + x3_gScreenModeControlStorage.liftPad[3];
        if (liftPadSum == 0 || liftPadSum == LIFT_LANE_COUNT) {
            x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_LANES_SPLIT;
            x3_backgroundNetColorPresetSet(x3_gScreenModeControlStorage.stageNumber / STAGES_PER_GROUP);
        } else {
            x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_LANES_SPLIT;
            x3_gScreenModeControlStorage.score[1] = 0;
            x3_gScreenModeControlStorage.score[0] = 0;
            x3_backgroundNetColorTargetSet(127.0f, 127.0f, 127.0f);
        }
    }
    if (x3_gScreenModeControlStorage.countdownTicks == 1) {
        x3_messageShow(x3_gLiftPadText, 30, 16, 48, -1, -1, 0, 0, 2.0f, 4, 0x802F4F5F);
        for (lane = 0; lane < LIFT_LANE_COUNT; lane++) {
            /* stores the port variable (2 after the loop above) into every lane: game behaviour, kept */
            x3_gScreenModeControlStorage.liftPad[lane] = port;
            x3_gLiftPadText[16 + lane * 8] = x3_gOptionWords.liftPad[lane] + '1';
            if (x3_gScreenModeControlStorage.countdownTicks == 0) {
                x3_gScreenModeControlStorage.countdownTicks = 1;
            }
        }
        x3_gScreenModeControlStorage.countdownTicks = 2;
    }
    if ((x3_PadData[0].heldAndPressed & (PAD_R2 | PAD_R1)) == (PAD_R2 | PAD_R1)) {
        x3_transformSlotSetup(4, 44, &x3_gScreenModeControlStorage.cameraFocus.vector, 0.5f);
        x3_gTransformPool->slots[4].position.vector.w = 1.0f;
    } else {
        x3_gTransformPool->slots[4].kind = -1;
    }
    if ((x3_PadData[0].pressed & PAD_SELECT) || (x3_PadData[1].pressed & PAD_SELECT)) {
        x3_messageLogAddEntry(x3_Get_Rnd(0, 28) + 0x1D9);
    }
    if ((x3_PadData[0].pressed & PAD_START) || (x3_PadData[1].pressed & PAD_START)) {
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
        x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
        x3_gScreenModeControlStorage.modeBits &= ~0x40;
        x3_messageCloseKind(30);
        x3_placedRecordFadeOutRange(42, 58);
        {
            s32 liftPadIndex;

            for (liftPadIndex = 0; liftPadIndex < LIFT_LANE_COUNT; liftPadIndex++) {
                x3_gScreenModeControlStorage.liftPad[liftPadIndex] = x3_gOptionWords.liftPad[liftPadIndex];
            }
        }
        x3_soundPlay(-1, 5, 26);
        x3_gTransformPool->slots[4].kind = -1;
        x3_gScreenModeControlStorage.inputDelayTicks = MENU_INPUT_DELAY_FRAMES;
    }
}

/* Opens the options screen: the ten option names and their current values. */
void x3_optionMenuOpen(s16 screenMode) {
    s32 i;
    s32 liftPadIndex;
    s32 optionSetting;

    x3_messageShowEntry(0x2AF, 3, 128, 8, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < 10; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(i + 0x2B1, 3, 16, 48 + i * 32, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    x3_gScreenModeControlStorage.menuTexts[i] = -1;
    x3_messageShowEntry(0x2B0, 13, 288, 248, -1, -1, 0, 0, 2.0f, 0, 0x803F3F5F);
    if (x3_gOptionWords.flags & OPTION_FLAG_SETTING_SET) {
        if (x3_gOptionWords.flags & OPTION_FLAG_SETTING_SECOND) {
            optionSetting = 1;
        } else {
            optionSetting = 0;
        }
    } else {
        optionSetting = 2;
    }
    x3_gScreenModeControlStorage.optionValueTexts[0] =
        x3_messageShowEntry(x3_gOptionWords.reverseCameraX + 0x2C5, 3, 224, 48, -1, -1, 0, 0, 2.0f, 0, -1);
    x3_gScreenModeControlStorage.optionValueTexts[1] =
        x3_messageShowEntry(x3_gOptionWords.reverseCameraY + 0x2C5, 3, 224, 80, -1, -1, 0, 0, 2.0f, 0, -1);
    x3_gScreenModeControlStorage.optionValueTexts[2] =
        x3_messageShowEntry(x3_gOptionWords.cameraSpeed + 0x2C7, 3, 224, 112, -1, -1, 0, 0, 2.0f, 0, -1);
    x3_gScreenModeControlStorage.optionValueTexts[3] = x3_messageShowEntry(
        x3_gOptionWords.confirmButton != PAD_CIRCLE ? 0x2CB : 0x2CA, 3, 224, 144, -1, -1, 0, 0, 2.0f, 0, -1);
    x3_gScreenModeControlStorage.optionValueTexts[4] =
        x3_messageShowEntry(x3_gOptionWords.flags & 0x1000 ? 0x2CD : 0x2CC, 3, 224, 176, -1, -1, 0, 0, 2.0f, 0, -1);
    x3_gScreenModeControlStorage.optionValueTexts[5] =
        x3_messageShowEntry(optionSetting + 0x2CE, 3, 224, 208, -1, -1, 0, 0, 2.0f, 0, -1);
    for (liftPadIndex = 0; liftPadIndex < LIFT_LANE_COUNT; liftPadIndex++) {
        x3_gScreenModeControlStorage.optionValueTexts[6 + liftPadIndex] = x3_messageShowEntry(
            x3_gOptionWords.liftPad[liftPadIndex] + 0x2D1, 3, 224, 240 + liftPadIndex * 32, -1, -1, 0, 0, 2.0f, 0, -1);
    }
    if (screenMode != -1) {
        x3_gScreenModeControlStorage.returnScreenMode = x3_gScreenModeControlStorage.screenMode;
    }
    x3_gScreenModeControlStorage.screenMode = SCREEN_OPTIONS;
    x3_gsMenuDimFadeSet(1);
}

/* Options input: triangle resets the option under the cursor to its default; cross and circle change it (the
   fifth entry cycles three settings, entries 6..9 toggle the lift pads). */
void x3_optionMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    s32 optionSetting;
    Vector4 position;

    x3_gScreenModeControlStorage.modeBits &= ~0x40;
    menuChoice = x3_menuCursorUpdate(-16, 56, 1, 10, 1);
    if (x3_PadData[0].pressed & PAD_TRIANGLE) {
        switch (x3_gScreenModeControlStorage.menuCursor) {
        case 0:
            x3_gOptionWords.reverseCameraX = 0;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[0]);
            x3_gScreenModeControlStorage.optionValueTexts[0] =
                x3_messageShowEntry(x3_gOptionWords.reverseCameraX + 0x2C5, 3, 224, 48, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 1:
            x3_gOptionWords.reverseCameraY = 0;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[1]);
            x3_gScreenModeControlStorage.optionValueTexts[1] =
                x3_messageShowEntry(x3_gOptionWords.reverseCameraY + 0x2C5, 3, 224, 80, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 2:
            x3_gOptionWords.cameraSpeed = 1;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[2]);
            x3_gScreenModeControlStorage.optionValueTexts[2] =
                x3_messageShowEntry(x3_gOptionWords.cameraSpeed + 0x2C7, 3, 224, 112, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 3:
            x3_gOptionWords.confirmButton = PAD_CIRCLE;
            x3_gScreenModeControlStorage.cancelButtons = PAD_CROSS;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[3]);
            x3_gScreenModeControlStorage.optionValueTexts[3] =
                x3_messageShowEntry(0x2CA, 3, 224, 144, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 4:
            x3_gOptionWords.flags |= 0x1000;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[4]);
            x3_gScreenModeControlStorage.optionValueTexts[4] =
                x3_messageShowEntry(0x2CD, 3, 224, 176, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 5:
            x3_gOptionWords.flags |= OPTION_FLAG_SETTING_SET;
            x3_gOptionWords.flags &= ~OPTION_FLAG_SETTING_SECOND;
            x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[5]);
            x3_gScreenModeControlStorage.optionValueTexts[5] =
                x3_messageShowEntry(0x2CE, 3, 224, 208, -1, -1, 0, 0, 2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        case 6:
        case 7:
        case 8:
        case 9:
            x3_gOptionWords.liftPad[x3_gScreenModeControlStorage.menuCursor - 6] = 0;
            x3_messageSlotsReset(
                x3_gScreenModeControlStorage.optionValueTexts[x3_gScreenModeControlStorage.menuCursor]);
            x3_gScreenModeControlStorage.optionValueTexts[x3_gScreenModeControlStorage.menuCursor] =
                x3_messageShowEntry(0x2D1, 3, 224, x3_gScreenModeControlStorage.menuCursor * 32 + 48, -1, -1, 0, 0,
                                    2.0f, 0, -1);
            x3_soundPlay(-1, 5, 2);
            break;
        }
        return;
    }
    switch (menuChoice) {
    case -1:
        if (x3_gScreenModeControlStorage.returnScreenMode == SCREEN_MAIN_MENU) {
            x3_mainMenuOpen();
            x3_menuCursorInit(1);
        }
        if (x3_gScreenModeControlStorage.returnScreenMode == SCREEN_PAUSE_MENU) {
            x3_pauseMenuOpen();
            x3_menuCursorInit(1);
        }
        if (x3_gScreenModeControlStorage.returnScreenMode == SCREEN_EDITOR_MENU) {
            x3_editorMenuOpen();
            x3_menuCursorInit(1);
        }
        break;
    case -3:
        x3_messageCloseKind(12);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 32.0f + 20.0f + 48.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_messageShowEntry(x3_gScreenModeControlStorage.menuCursor + 0x2BB, 12, 144, 376, -1, -1, 0, &position, 1.0f,
                            0, -1);
        break;
    case 0:
        x3_gOptionWords.reverseCameraX = x3_gOptionWords.reverseCameraX != 1;
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[0]);
        x3_gScreenModeControlStorage.optionValueTexts[0] =
            x3_messageShowEntry(x3_gOptionWords.reverseCameraX + 0x2C5, 3, 224, 48, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    case 1:
        x3_gOptionWords.reverseCameraY = x3_gOptionWords.reverseCameraY != 1;
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[1]);
        x3_gScreenModeControlStorage.optionValueTexts[1] =
            x3_messageShowEntry(x3_gOptionWords.reverseCameraY + 0x2C5, 3, 224, 80, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    case 2:
        x3_gOptionWords.cameraSpeed = (x3_gOptionWords.cameraSpeed + 1) % 3;
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[2]);
        x3_gScreenModeControlStorage.optionValueTexts[2] =
            x3_messageShowEntry(x3_gOptionWords.cameraSpeed + 0x2C7, 3, 224, 112, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    case 3:
        x3_gScreenModeControlStorage.cancelButtons =
            x3_gOptionWords.confirmButton == PAD_CIRCLE ? PAD_CIRCLE : PAD_CROSS;
        x3_gOptionWords.confirmButton = x3_gOptionWords.confirmButton == PAD_CIRCLE ? PAD_CROSS : PAD_CIRCLE;
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[3]);
        x3_gScreenModeControlStorage.optionValueTexts[3] = x3_messageShowEntry(
            x3_gOptionWords.confirmButton != PAD_CIRCLE ? 0x2CB : 0x2CA, 3, 224, 144, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    case 4:
        if (x3_gOptionWords.flags & 0x1000) {
            x3_gOptionWords.flags &= ~0x1000;
        } else {
            x3_gOptionWords.flags |= 0x1000;
        }
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[4]);
        x3_gScreenModeControlStorage.optionValueTexts[4] = x3_messageShowEntry(
            (x3_gOptionWords.flags & 0x1000) ? 0x2CD : 0x2CC, 3, 224, 176, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    case 5:
        if (x3_gOptionWords.flags & OPTION_FLAG_SETTING_SET) {
            if (x3_gOptionWords.flags & OPTION_FLAG_SETTING_SECOND) {
                x3_gOptionWords.flags &= ~OPTION_FLAG_SETTING_SET;
                optionSetting = 2;
            } else {
                x3_gOptionWords.flags |= OPTION_FLAG_SETTING_SECOND;
                optionSetting = 1;
            }
        } else {
            x3_gOptionWords.flags |= OPTION_FLAG_SETTING_SET;
            x3_gOptionWords.flags &= ~OPTION_FLAG_SETTING_SECOND;
            optionSetting = 0;
        }
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[5]);
        x3_gScreenModeControlStorage.optionValueTexts[5] =
            x3_messageShowEntry(optionSetting + 0x2CE, 3, 224, 208, -1, -1, 0, 0, 2.0f, 0, -1);
        x3_messageLogAddEntry(0x2D3);
        break;
    case 6:
    case 7:
    case 8:
    case 9:
        x3_gOptionWords.liftPad[menuChoice - 6] = 1 - x3_gOptionWords.liftPad[menuChoice - 6];
        x3_messageSlotsReset(x3_gScreenModeControlStorage.optionValueTexts[menuChoice]);
        x3_gScreenModeControlStorage.optionValueTexts[menuChoice] = x3_messageShowEntry(
            x3_gOptionWords.liftPad[menuChoice - 6] + 0x2D1, 3, 224, menuChoice * 32 + 48, -1, -1, 0, 0, 2.0f, 0, -1);
        break;
    }
    if (menuChoice == -1 || menuChoice == 10) {
        x3_messageCloseKind(3);
        x3_messageCloseKind(12);
        x3_messageCloseKind(13);
    }
}

/* Opens the board editor menu (screen 0x1A). */
void x3_editorMenuOpen(void) {
    s32 i;

    x3_messageCloseKind(0x12);
    x3_messageCloseKind(0x15);
    x3_messageShowEntry(0x2D4, 6, 0x60, 0x18, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < (x3_gMasterCodeActive == 1 ? 8 : 6); i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2D5 + i, 6, 0x18, 0x50 + i * 0x24, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    x3_gScreenModeControlStorage.menuTexts[i] = -1;
    x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR_MENU;
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_LOCKED;
    x3_gsMenuDimFadeSet(1);
}

/* Board editor menu input: 0 test play when the board has a kind C cell, else back to editing; 1 and 2 open the
   stage lists; 3 options; 4 editor help; 5 title; 6 password screen (0x20); 7 notice screen (0x21). */
void x3_editorMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    Vector4 position;

    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, x3_gMasterCodeActive == 1 ? 8 : 6, 1);
    switch (menuChoice) {
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 36.0f + 20.0f + 80.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_messageShowEntry(0x2DD + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x100, 0xC0, -1, -1, 0, &position,
                            1.0f, 0, -1);
        break;
    case -1:
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_boardEditorShowKindName();
        x3_gsMenuDimFadeSet(0);
        break;
    case 0:
        if (x3_boardLacksKindC() == 1) {
            x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
            x3_boardEditorShowKindName();
            x3_gsMenuDimFadeSet(0);
        } else {
            x3_gScreenModeControlStorage.screenMode = SCREEN_PLAY;
            x3_gScreenModeControlStorage.modeBits |= 0x10000;
            x3_actorTableRemoveRange(0, 3);
            x3_boardPlayStart();
            x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_TEST_PLAY;
            x3_gsMenuDimFadeSet(0);
        }
        break;
    case 1:
        x3_stageMenuOpen(SCREEN_STAGE_MENU_EDITOR_LOAD, x3_gMasterCodeActive == 1 ? -1 : 8);
        x3_menuCursorInit(0);
        break;
    case 2:
        x3_stageMenuOpen(SCREEN_STAGE_MENU_EDITOR_SAVE, x3_gMasterCodeActive == 1 ? -1 : 8);
        x3_menuCursorInit(0);
        break;
    case 3:
        x3_optionMenuOpen(x3_gScreenModeControlStorage.screenMode);
        x3_menuCursorInit(1);
        break;
    case 4:
        x3_editorHelpOpen();
        x3_menuCursorInit(1);
        break;
    case 5:
        x3_mainMenuOpen();
        x3_menuCursorInit(1);
        break;
    case 6:
        x3_boardPasswordOpen();
        x3_menuCursorInit(0);
        break;
    case 7:
        x3_editorNoticeOpen();
        x3_menuCursorInit(0);
        break;
    }
    if (menuChoice >= -1) {
        x3_messageCloseKind(6);
        x3_messageCloseKind(0xC);
    }
}

/* Opens the editor tools menu (screen 0x1B), nine entries in four colour groups. */
void x3_editorToolsMenuOpen(void) {
    s32 i;

    x3_messageCloseKind(0x12);
    x3_messageCloseKind(0x15);
    x3_messageShowEntry(0x2E5, 7, 0x60, 0x18, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    for (i = 0; i < 3; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2E6 + i, 7, 0x18, 0x50 + i * 0x24, -1, -1, 0, 0, 2.0f, 0, 0x802F4F5F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x802F4F5F;
    }
    for (i = 3; i < 5; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2E6 + i, 7, 0x18, 0x50 + i * 0x24, -1, -1, 0, 0, 2.0f, 0, 0x8027274F);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x8027274F;
    }
    for (i = 5; i < 7; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2E6 + i, 7, 0x18, 0x50 + i * 0x24, -1, -1, 0, 0, 2.0f, 0, 0x804F2727);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x804F2727;
    }
    for (i = 7; i < 9; i++) {
        x3_gScreenModeControlStorage.menuTexts[i] =
            x3_messageShowEntry(0x2E6 + i, 7, 0x18, 0x50 + i * 0x24, -1, -1, 0, 0, 2.0f, 0, 0x80274F27);
        x3_gScreenModeControlStorage.menuTextColors[i] = 0x80274F27;
    }
    x3_gScreenModeControlStorage.menuTexts[i] = -1;
    x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR_TOOLS_MENU;
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_LOCKED;
    x3_gsMenuDimFadeSet(1);
}

/* Editor tools input: 0 opens the title input, 1 clears the board, 2 removes the actors of lanes 0..3, 3..8 shift
   the board (boardShift with one direction each). */
void x3_editorToolsMenuUpdate(void) {
    s16 menuChoice;
    s16 textHandle;
    Vector4 position;

    menuChoice = x3_menuCursorUpdate(-0x10, 0x38, 1, 9, 1);
    switch (menuChoice) {
    case -1:
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_boardEditorShowKindName();
        x3_gsMenuDimFadeSet(0);
        break;
    case -3:
        x3_messageCloseKind(0xC);
        textHandle = x3_gScreenModeControlStorage.menuTexts[x3_gScreenModeControlStorage.menuCursor];
        position.x =
            x3_gScreenModeControlStorage.textX[textHandle] + x3_gScreenModeControlStorage.textWidth[textHandle] - 20.0f;
        position.y = x3_gScreenModeControlStorage.menuCursor * 36.0f + 20.0f + 80.0f;
        position.z = 0.0f;
        position.w = 1.0f;
        x3_messageShowEntry(0x2EF + x3_gScreenModeControlStorage.menuCursor, 0xC, 0x100, 0xC0, -1, -1, 0, &position,
                            1.0f, 0, -1);
        x3_gsMenuDimFadeSet(0);
        break;
    case 0: x3_boardTitleInputOpen(); break;
    case 1:
        x3_boardClear(0);
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_gsMenuDimFadeSet(0);
        break;
    case 2:
        x3_actorTableRemoveRange(0, 3);
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_gsMenuDimFadeSet(0);
        break;
    case 3: x3_boardShift(3); break;
    case 4: x3_boardShift(1); break;
    case 5: x3_boardShift(0); break;
    case 6: x3_boardShift(2); break;
    case 7: x3_boardShift(5); break;
    case 8: x3_boardShift(4); break;
    }
    if (menuChoice >= -1 && menuChoice <= 2) {
        x3_messageCloseKind(7);
        x3_messageCloseKind(0xC);
    }
}

extern s16 x3_gTitleInputCharacters[8];

/* Opens the board title input (screen 34): two headings, three record texts and a record, and clears the queued
   records. */
void x3_boardTitleInputOpen(void) {
    s32 i;

    x3_messageShowEntry(0x2F8, 0xB, 0x60, 0x18, -1, -1, 0, 0, 2.0f, 4, 0x80005F2F);
    x3_messageShowEntry(0x2F9, 0xB, 0x100, 0x140, -1, -1, 0, 0, 2.0f, 4, 0x6C3F3F5F);
    x3_recordTextShowEntry(0x38C, 0x10, 0x3C, 0x80, 0x1C, 0.75f, 0, -1);
    x3_recordTextShowEntry(0x38D, 0x1E, 0x3C, 0xA4, 0x1C, 0.75f, 0, -1);
    x3_recordTextShowEntry(0x38E, 0x2C, 0x3C, 0xC8, 0x1C, 0.75f, 0, -1);
    x3_placedRecordSetup(0, 0x46, 0x3C, 0x80, 2.0f, 0x80, -1);
    for (i = 0; i < 8; i++) {
        x3_gTitleInputCharacters[i] = -1;
    }
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_LOCKED;
    x3_gScreenModeControlStorage.menuColumn = 0;
    x3_gScreenModeControlStorage.screenMode = SCREEN_BOARD_TITLE_INPUT;
    x3_gScreenModeControlStorage.menuCursor = 0;
    x3_gScreenModeControlStorage.queuedRecordCount = 0;
    x3_gsMenuDimFadeSet(1);
}

/* Title input (screen 0x22): the cursor walks a 14 x 3 grid of characters; circle queues the character under the
   cursor (at most 8), triangle removes the last one, start stores the title in the board and cross leaves. */
void x3_boardTitleInputUpdate(void) {
    unsigned char *titleCharacters = (unsigned char *)TEXT_ENTRY(0x2FA);
    s32 cursorMoved = 0;
    s32 titleIndex;
    s16 titleCharacter;
    s16 titleRecord;
    s16 glyphRecord;

    if (x3_PadData[0].repeated & PAD_LEFT) {
        x3_gScreenModeControlStorage.menuColumn--;
        cursorMoved = 1;
    }
    if (x3_PadData[0].repeated & PAD_RIGHT) {
        x3_gScreenModeControlStorage.menuColumn++;
        cursorMoved = 1;
    }
    if (x3_PadData[0].repeated & PAD_UP) {
        x3_gScreenModeControlStorage.menuCursor--;
        cursorMoved = 1;
    }
    if (x3_PadData[0].repeated & PAD_DOWN) {
        x3_gScreenModeControlStorage.menuCursor++;
        cursorMoved = 1;
    }
    if (cursorMoved == 1) {
        if (x3_gScreenModeControlStorage.menuColumn < 0) {
            x3_gScreenModeControlStorage.menuColumn = 13;
        }
        if (x3_gScreenModeControlStorage.menuColumn >= 14) {
            x3_gScreenModeControlStorage.menuColumn = 0;
        }
        if (x3_gScreenModeControlStorage.menuCursor < 0) {
            x3_gScreenModeControlStorage.menuCursor = 2;
        }
        if (x3_gScreenModeControlStorage.menuCursor >= 3) {
            x3_gScreenModeControlStorage.menuCursor = 0;
        }
        x3_placedRecordSetTarget(0, x3_gScreenModeControlStorage.menuColumn * 28 + 60,
                                 x3_gScreenModeControlStorage.menuCursor * 36 + 128, 4.0f, 4.0f);
        x3_soundPlay(-1, 3, 1);
    }
    if (x3_Get_Rnd(0, 3) == 0) {
        x3_placedRecordSetScale(0, x3_Get_Rnd(175, 250) / 100.0f, 4.0f);
    }
    if (x3_PadData[0].pressed & PAD_CIRCLE) {
        if (x3_gScreenModeControlStorage.queuedRecordCount >= 8) {
            x3_soundPlay(-1, 3, 4);
            return;
        }
        titleCharacter = x3_gScreenModeControlStorage.menuColumn + x3_gScreenModeControlStorage.menuCursor * 14;
        glyphRecord = titleCharacter + 16;
        x3_gTitleInputCharacters[x3_gScreenModeControlStorage.queuedRecordCount] = titleCharacter;
        titleRecord = x3_gScreenModeControlStorage.queuedRecordCount + 1;
        x3_gPlacedRecordTable[glyphRecord].pulseScale = 2.0f;
        x3_placedRecordSetScale(glyphRecord, 0.75f, 4.0f);
        x3_placedRecordSetup(titleRecord, x3_gPlacedRecordTable[glyphRecord].kind,
                             (int)(x3_gPlacedRecordTable[glyphRecord].currentX),
                             (int)(x3_gPlacedRecordTable[glyphRecord].currentY), 1.0f, 0x80, -1);
        x3_placedRecordSetTarget(titleRecord, x3_gScreenModeControlStorage.queuedRecordCount * 32 + 128, 256, 4.0f,
                                 4.0f);
        x3_gScreenModeControlStorage.queuedRecordCount++;
        x3_soundPlay(-1, 3, 2);
        return;
    }
    if (x3_PadData[0].pressed & PAD_TRIANGLE) {
        if (x3_gScreenModeControlStorage.queuedRecordCount <= 0) {
            x3_soundPlay(-1, 3, 4);
            return;
        }
        x3_gTitleInputCharacters[--x3_gScreenModeControlStorage.queuedRecordCount] = -1;
        x3_placedRecordFadeOutRange(x3_gScreenModeControlStorage.queuedRecordCount + 1,
                                    x3_gScreenModeControlStorage.queuedRecordCount + 1);
        x3_soundPlay(-1, 3, 3);
        return;
    }
    if (x3_PadData[0].pressed & PAD_CROSS) {
        x3_soundPlay(-1, 5, 8);
        x3_placedRecordFadeOutRange(0, 0);
        x3_placedRecordFadeOutRange(16, 57);
        x3_placedRecordFadeOutRange(1, 8);
        x3_messageCloseKind(11);
        x3_editorToolsMenuOpen();
        x3_menuCursorInit(1);
        return;
    } else if (x3_PadData[0].pressed & PAD_START) {
        for (titleIndex = 0; titleIndex < 8 && x3_gTitleInputCharacters[titleIndex] != -1; titleIndex++) {
            x3_gBoardTable->title[titleIndex] = titleCharacters[x3_gTitleInputCharacters[titleIndex]];
        }
        x3_gBoardTable->title[titleIndex] = 0;
        x3_soundPlay(-1, 5, 2);

        x3_placedRecordFadeOutRange(0, 0);
        x3_placedRecordFadeOutRange(16, 57);
        x3_placedRecordFadeOutRange(1, 8);
        x3_messageCloseKind(11);
        x3_editorToolsMenuOpen();
        x3_menuCursorInit(1);
        return;
    }
}

/* Opens the help pages (screen 0x24) with their header and first page. */
void x3_helpPagesOpen(void) {
    x3_messageShowEntry(0x2FC, 0x19, 0x60, 0x10, -1, -1, 0, 0, 2.0f, 4, 0x74003F2F);
    x3_messageShowEntry(0x1A3, 0x1A, 0x10, 0x40, -1, -1, 0, 0, 1.0f, 5, -1);
    x3_gScreenModeControlStorage.screenMode = SCREEN_HELP_PAGES;
    x3_gScreenModeControlStorage.countdownTicks = 0;
}

/* Steps through the help pages with a button (page in countdownTicks); cancel goes back to the pause menu. */
void x3_helpPagesUpdate(void) {
    Vector4 position;

    if (x3_PadData[0].pressed & x3_gScreenModeControlStorage.cancelButtons) {
        x3_messageCloseKind(0x19);
        x3_messageCloseKind(0x1A);
        x3_pauseMenuOpen();
        x3_menuCursorInit(1);
        return;
    }
    if (x3_PadData[0].pressed & x3_gOptionWords.confirmButton) {
        x3_soundPlay(-1, 5, 2);
        switch (x3_gScreenModeControlStorage.countdownTicks) {
        case 0:
            x3_messageCloseKind(0x1A);
            x3_messageShowEntry(0x1A4, 0x1A, 0x10, 0x40, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 1:
            x3_messageCloseKind(0x1A);
            x3_messageShowEntry(0x1A5, 0x1A, 0x10, 0x40, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 2:
            x3_messageCloseKind(0x1A);
            x3_messageShowEntry(0x1A6, 0x1A, 0x10, 0x40, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 3:
            x3_messageCloseKind(0x19);
            x3_messageCloseKind(0x1A);
            position.x = 160.0f;
            position.y = 24.0f;
            x3_messageShowEntry(0x1A9, 0x19, 0x30, 0xA0, -1, -1, 0, &position, 1.0f, 1, 0x70272F5F);
            position.x = 40.0f;
            position.y = 24.0f;
            x3_messageShowEntry(0x1A8, 0x19, 0x10, 0x50, -1, -1, 0, &position, 1.0f, 1, 0x70272F5F);
            position.x = 352.0f;
            position.y = 32.0f;
            x3_messageShowEntry(0x1AA, 0x19, 0x100, 0x90, -1, -1, 0, &position, 1.0f, 1, 0x70272F5F);
            position.x = 248.0f;
            position.y = 24.0f;
            x3_messageShowEntry(0x1A7, 0x19, 0xF0, 0x40, -1, -1, 0, &position, 1.0f, 1, 0x70272F5F);
            position.x = 96.0f;
            position.y = 432.0f;
            x3_messageShowEntry(0x1AB, 0x19, 0x40, 0x100, -1, -1, 0, &position, 1.0f, 1, 0x70272F5F);
            break;
        case 4:
            x3_messageCloseKind(0x19);
            x3_pauseMenuOpen();
            x3_menuCursorInit(1);
            break;
        }
        x3_gScreenModeControlStorage.countdownTicks++;
    }
}

/* Opens the editor help (screen 0x23) with its header and first page. */
void x3_editorHelpOpen(void) {
    x3_messageShowEntry(0x2FB, 0x16, 0x40, 0x10, -1, -1, 0, 0, 2.0f, 4, 0x74003F2F);
    x3_messageShowEntry(0x1AC, 0x17, 0x10, 0x40, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
    x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR_HELP;
    x3_gScreenModeControlStorage.countdownTicks = 0;
}

/* Editor help input: circle turns the pages; the last press stores nothing and returns to the editor menu. The
   fifth page also draws the board status, cursor and title texts. Cancel returns to the editor menu. */
void x3_editorHelpUpdate(void) {
    s32 titleTextHandle;

    if (x3_PadData[0].pressed & x3_gScreenModeControlStorage.cancelButtons) {
        x3_messageCloseKind(0x16);
        x3_messageCloseKind(0x17);
        x3_messageCloseKind(0x18);
        x3_messageCloseKind(0x15);
        x3_editorMenuOpen();
        x3_menuCursorInit(1);
        return;
    }
    if (x3_PadData[0].pressed & x3_gOptionWords.confirmButton) {
        x3_soundPlay(-1, 5, 2);
        switch (x3_gScreenModeControlStorage.countdownTicks) {
        case 0:
            x3_messageCloseKind(0x17);
            x3_messageShowEntry(0x1AD, 0x17, 16, 64, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 1:
            x3_messageCloseKind(0x17);
            x3_messageShowEntry(0x1AE, 0x17, 16, 64, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 2:
            x3_messageCloseKind(0x17);
            x3_messageShowEntry(0x1AF, 0x17, 16, 64, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 3:
            x3_messageCloseKind(0x17);
            x3_messageShowEntry(0x1B0, 0x17, 16, 64, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            break;
        case 4:
            x3_messageCloseKind(0x16);
            x3_messageCloseKind(0x17);
            if (!x3_release_is_japanese()) {
                x3_messageShowEntry(0x1B1, 0x17, 16, 64, -1, -1, 0, 0, 1.0f, 5, 0x741F343F);
            }
            x3_messageShow(x3_gBoardStatusText, 0x18, 4, 4, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
            x3_messageShow(x3_gBoardCursorText, 0x18, 4, 36, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
            titleTextHandle = x3_messageShow(x3_gBoardTable->title, 0x18, 4, 392, -1, -1, 0, 0, 2.0f, 2, 0x802F4F5F);
            x3_gScreenModeControlStorage.textX[titleTextHandle] =
                504.0f - x3_gScreenModeControlStorage.textWidth[titleTextHandle];
            x3_boardEditorShowKindName();
            if (x3_release_is_japanese()) {
                /* Japanese OV04.OVL (0x00a96d40..0x00a96ff0): nine separate HUD callouts (0x1B1..0x1B9) instead of the
                   North American combined legend box. */
                static const struct {
                    s16 entry;
                    s16 x;
                    s16 y;
                    f32 tailX;
                    f32 tailY;
                } jpCallouts[9] = {
                    {0x1B8, 0x18, 0x15C, 160.0f, 56.0f},  {0x1B7, 0x120, 0x100, 409.0f, 24.0f},
                    {0x1B4, 0x20, 0x100, 198.0f, 24.0f},  {0x1B6, 0xE0, 0xD0, 272.0f, 24.0f},
                    {0x1B5, 0x100, 0xA0, 342.0f, 24.0f},  {0x1B1, 0x18, 0x80, 88.0f, 56.0f},
                    {0x1B2, 0x10, 0x50, 56.0f, 24.0f},    {0x1B3, 0x90, 0x50, 124.0f, 24.0f},
                    {0x1B9, 0x140, 0x15C, 464.0f, 408.0f},
                };
                s32 k;
                for (k = 0; k < 9; k++) {
                    Vector4 tail = {jpCallouts[k].tailX, jpCallouts[k].tailY, 0.0f, 0.0f};
                    x3_messageShowEntry(jpCallouts[k].entry, 0x16, jpCallouts[k].x, jpCallouts[k].y, -1, -1, 0, &tail,
                                        1.0f, 1, 0x70272F5F);
                }
            }
            break;
        case 5:
            x3_messageCloseKind(0x16);
            x3_messageCloseKind(0x17);
            x3_messageCloseKind(0x18);
            x3_messageCloseKind(0x15);
            x3_editorMenuOpen();
            x3_menuCursorInit(1);
            break;
        }
        x3_gScreenModeControlStorage.countdownTicks++;
    }
}

/* Wrapped text of the password screen, and a copy of the raw password text. */
extern char *x3_gWrappedPasswordText;
extern char *x3_gPasswordTextCopy;

/* Opens the password screen (0x20): encodes the edited board (board 0) into its password text with
   boardPasswordTextBuild and shows it wrapped. A board that cannot be encoded shows message 0x2FF instead. */
void x3_boardPasswordOpen(void) {
    x3_boardPasswordTextBuild(0, x3_gPasswordTextBuffer);
    if (strlen(x3_gPasswordTextBuffer) == 0) {
        x3_messageCloseKind(0x12);
        x3_messageCloseKind(0x15);
        x3_messageShowEntry(0x2FD, 0xA, 0x70, 8, -1, -1, 0, 0, 1.0f, 4, 0x80005F2F);
        x3_messageShowEntry(0x2FF, 0xA, 0x10, 0x15C, -1, -1, 0, 0, 1.0f, 4, 0x802F4F5F);
        x3_gScreenModeControlStorage.screenMode = SCREEN_PASSWORD;
        return;
    }
    x3_textFormatWrapped(x3_gPasswordTextBuffer, x3_gWrappedPasswordText);
    strcpy(x3_gPasswordTextCopy, x3_gPasswordTextBuffer);
    x3_messageCloseKind(0x12);
    x3_messageCloseKind(0x15);
    x3_messageShowEntry(0x2FD, 0xA, 0x70, 8, -1, -1, 0, 0, 1.0f, 4, 0x80005F2F);
    x3_messageShow(x3_gWrappedPasswordText, 0xA, 0x10, 0x38, -1, -1, 0, 0, 1.0f, 5, 0x802F4F5F);
    x3_messageShowEntry(0x300, 0xA, 0x20, 0x15C, -1, -1, 0, 0, 1.0f, 4, 0x802F4F5F);
    x3_gScreenModeControlStorage.screenMode = SCREEN_PASSWORD;
    x3_gsMenuDimFadeSet(1);
}

/* Screen 0x20: confirm or start goes back to the editor. */
void x3_boardPasswordUpdate(void) {
    if (x3_PadData[0].heldAndPressed & PAD_PRESSED(PAD_START | PAD_CIRCLE)) {
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_messageCloseKind(0xA);
        x3_gsMenuDimFadeSet(0);
    }
}

/* Opens the notice screen (0x21): a header and one text; confirm or start returns to the editor. */
void x3_editorNoticeOpen(void) {
    x3_messageShowEntry(0x2FE, 0xB, 0x40, 0x10, -1, -1, 0, 0, 1.0f, 4, 0x74003F2F);
    x3_messageShowEntry(0x24C, 0xB, 8, 0x40, -1, -1, 0, 0, 1.0f, 5, 0x802F4F5F);
    x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR_NOTICE;
    x3_gsMenuDimFadeSet(1);
}

/* Screen 0x21: confirm or start goes back to the editor. */
void x3_editorNoticeUpdate(void) {
    if (x3_PadData[0].heldAndPressed & PAD_PRESSED(PAD_START | PAD_CIRCLE)) {
        x3_gScreenModeControlStorage.screenMode = SCREEN_EDITOR;
        x3_messageCloseKind(0xB);
        x3_gsMenuDimFadeSet(0);
    }
}

/* Clears the whole button history (32 entries). */
void x3_buttonHistoryClear(void) {
    s32 i;

    for (i = 31; i >= 0; i--) {
        x3_gScreenModeControlStorage.buttonHistory[i] = 0;
    }
}

/* Pushes a pressed pad button onto the button history. */
void x3_buttonHistoryPush(s16 button) {
    s32 i;

    for (i = 31; i > 0; i--) {
        x3_gScreenModeControlStorage.buttonHistory[i] = x3_gScreenModeControlStorage.buttonHistory[i - 1];
    }
    x3_gScreenModeControlStorage.buttonHistory[0] = button;
}

/* Returns 1 when the newest pad buttons of the button history spell the code, read from its last character backwards.
 * A character that names no button takes a history slot and matches anything. L / R are L1 / R1, Z is R2, S is
 * select, U / D are up / down, and the digits follow a numeric keypad over the face buttons: 8 triangle, 2 cross,
 * 4 square, 6 circle. */
s32 x3_buttonHistoryMatches(const char *buttonSequence) {
    unsigned int i;

    for (i = 0; i < strlen(buttonSequence); i++) {
        switch (buttonSequence[strlen(buttonSequence) - i - 1]) {
        case 'L':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_L1) {
                return 0;
            }
            break;
        case 'R':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_R1) {
                return 0;
            }
            break;
        case 'U':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_UP) {
                return 0;
            }
            break;
        case 'D':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_DOWN) {
                return 0;
            }
            break;
        case 'Z':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_R2) {
                return 0;
            }
            break;
        case 'S':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_SELECT) {
                return 0;
            }
            break;
        case '6':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_CIRCLE) {
                return 0;
            }
            break;
        case '2':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_CROSS) {
                return 0;
            }
            break;
        case '8':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_TRIANGLE) {
                return 0;
            }
            break;
        case '4':
            if (x3_gScreenModeControlStorage.buttonHistory[i] != PAD_SQUARE) {
                return 0;
            }
            break;
        }
    }
    return 1;
}

/* Clears the saved menu cursors (11 entries, the cursor each menu returns to). */
void x3_savedMenuCursorsClear(void) {
    s32 i;

    for (i = 10; i >= 0; i--) {
        x3_gScreenModeControlStorage.savedMenuCursors[i] = 0;
    }
}

/* Moves the menu cursor (columnCount columns, menuRowCount rows) and pulses the selected entry. Returns the confirmed
   entry, -1 cancelled, -2 no change, -3 moved. x and y are not read. */
s16 x3_menuCursorUpdate(s16 x, s16 y, s16 columnCount, s16 menuRowCount, signed char allowCancel) {
    s32 oldColumn;
    s16 blue;
    s32 selectedRow;
    s32 originalColor;
    s32 oldRow;
    s32 pulseFrame;
    s16 red;
    s16 green;
    unsigned char *colorBytes;
    s32 *colorWord;
    unsigned char *screenStateBytes;

    oldColumn = x3_gScreenModeControlStorage.menuColumn;
    oldRow = x3_gScreenModeControlStorage.menuCursor;
    if (x3_PadData[0].repeated & PAD_LEFT) {
        x3_gScreenModeControlStorage.menuColumn--;
    }
    if (x3_PadData[0].repeated & PAD_RIGHT) {
        x3_gScreenModeControlStorage.menuColumn++;
    }
    if (x3_PadData[0].repeated & PAD_UP) {
        x3_gScreenModeControlStorage.menuCursor--;
    }
    if (x3_PadData[0].repeated & PAD_DOWN) {
        x3_gScreenModeControlStorage.menuCursor++;
    }
    if (x3_gScreenModeControlStorage.menuColumn < 0) {
        x3_gScreenModeControlStorage.menuColumn = 0;
    }
    if (x3_gScreenModeControlStorage.menuColumn >= columnCount) {
        x3_gScreenModeControlStorage.menuColumn = columnCount - 1;
    }
    if (x3_gScreenModeControlStorage.menuCursor < 0) {
        x3_gScreenModeControlStorage.menuCursor = x3_PadData[0].pressed & PAD_UP ? menuRowCount - 1 : 0;
    }
    if (x3_gScreenModeControlStorage.menuCursor >= menuRowCount) {
        x3_gScreenModeControlStorage.menuCursor = x3_PadData[0].pressed & PAD_DOWN ? 0 : menuRowCount - 1;
    }
    if (oldColumn != x3_gScreenModeControlStorage.menuColumn || oldRow != x3_gScreenModeControlStorage.menuCursor) {
        x3_soundPlay(-1, 5, 1);
    }
    if (oldColumn == x3_gScreenModeControlStorage.menuColumn && oldRow == x3_gScreenModeControlStorage.menuCursor) {
        if (x3_PadData[0].pressed & x3_gOptionWords.confirmButton) {
            x3_soundPlay(-1, 5, 2);
            return x3_gScreenModeControlStorage.menuColumn + columnCount * x3_gScreenModeControlStorage.menuCursor;
        }
        if ((x3_PadData[0].pressed & x3_gScreenModeControlStorage.cancelButtons) && allowCancel == 1) {
            x3_soundPlay(-1, 5, 8);
            return -1;
        }
    }
    switch (x3_gScreenModeControlStorage.screenMode) {
    case SCREEN_MAIN_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[0] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case 5: x3_gScreenModeControlStorage.savedMenuCursors[1] = x3_gScreenModeControlStorage.menuCursor; break;
    case 22: x3_gScreenModeControlStorage.savedMenuCursors[2] = x3_gScreenModeControlStorage.menuCursor; break;
    case SCREEN_PAUSE_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[7] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_STAGE_START_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[6] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_RESULT_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[5] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_OPTIONS:
        x3_gScreenModeControlStorage.savedMenuCursors[8] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_EDITOR_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[9] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_EDITOR_TOOLS_MENU:
        x3_gScreenModeControlStorage.savedMenuCursors[10] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_GROUP_MENU_FROM_MAIN:
    case SCREEN_GROUP_MENU_FROM_PAUSE:
    case SCREEN_GROUP_MENU_FROM_STAGE_START:
    case SCREEN_GROUP_MENU_FROM_RESULT:
    case SCREEN_GROUP_MENU_EDITOR_LOAD:
    case SCREEN_GROUP_MENU_EDITOR_SAVE:
        x3_gScreenModeControlStorage.savedMenuCursors[3] = x3_gScreenModeControlStorage.menuCursor;
        break;
    case SCREEN_STAGE_MENU_FROM_MAIN:
    case SCREEN_STAGE_MENU_FROM_PAUSE:
    case SCREEN_STAGE_MENU_FROM_STAGE_START:
    case SCREEN_STAGE_MENU_FROM_RESULT:
    case SCREEN_STAGE_MENU_EDITOR_LOAD:
    case SCREEN_STAGE_MENU_EDITOR_SAVE:
        x3_gScreenModeControlStorage.savedMenuCursors[4] = x3_gScreenModeControlStorage.menuCursor;
        break;
    }
    if (oldRow >= 0 && oldRow < menuRowCount) {
        x3_textStepSetColourText(
            &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[oldRow]].step,
            x3_gScreenModeControlStorage.menuTextColors[oldRow]);
    }
    pulseFrame = (x3_gScreenModeControlStorage.colorPulseFrame + 8) % 255;
    selectedRow = x3_gScreenModeControlStorage.menuCursor;
    /* kept: the byte index is formed before the color-field offset is added. */
    screenStateBytes = (unsigned char *)&x3_gScreenModeControlStorage;
    screenStateBytes += selectedRow * sizeof(*colorWord);
    colorWord = ((ScreenModeControl *)screenStateBytes)->menuTextColors;
    colorBytes = (unsigned char *)colorWord;
    blue = colorBytes[2];
    green = colorBytes[1];
    originalColor = *colorWord;
    red = colorBytes[0];
    x3_gScreenModeControlStorage.colorPulseFrame = pulseFrame;
    red = (int)(ZGS_DOUBLE(red + (191 - red) * __builtin_fabs((127 - pulseFrame)) * 0.0078125));
    green = (int)(ZGS_DOUBLE(green + (191 - green) * __builtin_fabs((127 - pulseFrame)) * 0.0078125));
    blue = (int)(ZGS_DOUBLE(blue + (191 - blue) * __builtin_fabs((127 - pulseFrame)) * 0.0078125));
    x3_textStepSetColourText(
        &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[selectedRow]].step,
        ((blue << 16) + (green << 8) + red) | (originalColor & 0xFF000000));
    return oldColumn != x3_gScreenModeControlStorage.menuColumn || oldRow != x3_gScreenModeControlStorage.menuCursor
               ? -3
               : -2;
}

/* Sets the cursor of the current screen's menu: restoreSaved 1 restores the saved cursor, otherwise it starts at the
   first entry (or at the stage group or stage number on the stage menus). Screens 4, 10, 26 and 27 equalize the text
   widths; every entry colour is faded by its row. */
void x3_menuCursorInit(s16 restoreSaved) {
    s32 i;
    s16 menuRowCount;
    f32 maxTextWidth = -1.0f;

    x3_gScreenModeControlStorage.menuColumn = -1;
    x3_gScreenModeControlStorage.menuCursor = -1;
    x3_soundPlay(-1, 5, 4);
    switch (x3_gScreenModeControlStorage.screenMode) {
    case SCREEN_MAIN_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[0] : 0;
        break;
    case 5:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[1] : 0;
        break;
    case 22:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[2] : 0;
        break;
    case SCREEN_PAUSE_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[7] : 0;
        break;
    case SCREEN_STAGE_START_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[6] : 0;
        break;
    case SCREEN_RESULT_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[5] : 0;
        break;
    case SCREEN_OPTIONS:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[8] : 0;
        break;
    case SCREEN_EDITOR_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[9] : 0;
        break;
    case SCREEN_EDITOR_TOOLS_MENU:
        x3_gScreenModeControlStorage.menuCursor =
            restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[10] : 0;
        break;
    case SCREEN_GROUP_MENU_FROM_MAIN:
    case SCREEN_GROUP_MENU_FROM_PAUSE:
    case SCREEN_GROUP_MENU_FROM_STAGE_START:
    case SCREEN_GROUP_MENU_FROM_RESULT:
    case SCREEN_GROUP_MENU_EDITOR_LOAD:
    case SCREEN_GROUP_MENU_EDITOR_SAVE:
        x3_gScreenModeControlStorage.menuCursor = restoreSaved == 1 ? x3_gScreenModeControlStorage.savedMenuCursors[3]
                                                                    : x3_gScreenModeControlStorage.stageGroup;
        break;
    case SCREEN_STAGE_MENU_FROM_MAIN:
    case SCREEN_STAGE_MENU_FROM_PAUSE:
    case SCREEN_STAGE_MENU_FROM_STAGE_START:
    case SCREEN_STAGE_MENU_FROM_RESULT:
    case SCREEN_STAGE_MENU_EDITOR_LOAD:
    case SCREEN_STAGE_MENU_EDITOR_SAVE:
        x3_gScreenModeControlStorage.menuCursor = restoreSaved == 1
                                                      ? x3_gScreenModeControlStorage.savedMenuCursors[4]
                                                      : x3_gScreenModeControlStorage.stageNumber % STAGES_PER_GROUP;
        break;
    }
    for (i = 0; i < 12 && x3_gScreenModeControlStorage.menuTexts[i] != -1; i++) {
    }
    menuRowCount = i;
    if (x3_gScreenModeControlStorage.screenMode == SCREEN_MAIN_MENU ||
        x3_gScreenModeControlStorage.screenMode == SCREEN_PAUSE_MENU ||
        x3_gScreenModeControlStorage.screenMode == SCREEN_EDITOR_MENU ||
        x3_gScreenModeControlStorage.screenMode == SCREEN_EDITOR_TOOLS_MENU) {
        for (i = 0; i < menuRowCount; i++) {
            if (maxTextWidth <= x3_gScreenModeControlStorage.textWidth[x3_gScreenModeControlStorage.menuTexts[i]]) {
                maxTextWidth = x3_gScreenModeControlStorage.textWidth[x3_gScreenModeControlStorage.menuTexts[i]];
            }
        }
        for (i = 0; i < menuRowCount; i++) {
            x3_gScreenModeControlStorage.textWidth[x3_gScreenModeControlStorage.menuTexts[i]] = maxTextWidth;
        }
    }
    for (i = 0; i < menuRowCount; i++) {
        x3_gScreenModeControlStorage.menuTextColors[i] =
            x3_colorScaleChannels(x3_gScreenModeControlStorage.menuTextColors[i],
                                  zgs_console_div((menuRowCount * 1.5f - i), (menuRowCount * 1.5f)));
        x3_textStepSetColourText(
            &x3_gScreenModeControlStorage.messageTable.messages[x3_gScreenModeControlStorage.menuTexts[i]].step,
            x3_gScreenModeControlStorage.menuTextColors[i]);
    }
}

/* .data: the menu texts and the zero-filled text buffers of this file, in address order. */
char x3_gResultTimesText[168] = X3_TEXT_ARRAY(X3_TEXT_OV04_G_RESULT_TIMES_TEXT);
char x3_gResultScoresText[168] = X3_TEXT_ARRAY(X3_TEXT_OV04_G_RESULT_SCORES_TEXT);
/* JP: <○> 1P <×> 1P <△> 1P <□> 1P
 * EN: <○> 1P <×> 1P <△> 1P <□> 1P (lift pad legend: circle, cross, triangle and square buttons, each with its player 1P
 * number) */
char x3_gLiftPadText[56] = "<s0>$xx3,1;<\xa1"
                           "\xfb"
                           "> 1P <\xa1"
                           "\xdf"
                           "> 1P <\xa2"
                           "\xa4"
                           "> 1P <\xa2"
                           "\xa2"
                           "> 1P$xx3,0;";
char x3_gBoardStatusText[256] = {0};
char x3_gBoardCursorText[256] = {0};
char x3_gBestTimesText[256] = {0};
char x3_gBestScoresText[256] = {0};

/* TEXT: cells of the tables of this file that x3_text_mount fills. */
static const X3TextCell x3_text_cells[] = {
    X3_TEXT_ARRAY_CELL(x3_gResultTimesText, X3_TEXT_OV04_G_RESULT_TIMES_TEXT),
    X3_TEXT_ARRAY_CELL(x3_gResultScoresText, X3_TEXT_OV04_G_RESULT_SCORES_TEXT),
};
X3_TEXT_CELLS(x3_text_cells)
