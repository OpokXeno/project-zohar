/*
 * OV04 original TU 16: 0x00a9e368..0x00a9f6e0 (22 functions)
 */
#include "common.h"
#include "ov04/board.h"
#include "ov04/get.h"
#include "ov04/libc.h"
#include "ov04/actor.h"
#include "ov04/board_play.h"
#include "ov04/hud.h"
#include "ov04/voice.h"
#include "ov04/minigame_main.h"
#include "ov04/pad.h"
#include "ov04/main_calls.h"
#include "ov04/board_script.h"
#include "ov04/work_area.h"

/* Operand value that turns a script switch off (commands that set or clear one mode flag). */
#define SCRIPT_OPERAND_OFF 0xC

/* Operand value that turns a script switch on. */
#define SCRIPT_SWITCH_ON 10
/* Operand value of the wait-button command that waits for a press (any other value waits for the release). */
#define SCRIPT_BUTTON_WAIT_PRESS 10
/* Operand 4 of the message commands: 0xF selects the flag variant of the message. */
#define SCRIPT_MESSAGE_FLAG_VARIANT 0xF

/* Command numbers, the case labels of boardScriptUpdate. The operand counts are in gBoardScriptOperandCounts. */
#define SCRIPT_CMD_SET_CAMERA 0
#define SCRIPT_CMD_LOCK_CAMERA 1
#define SCRIPT_CMD_SET_PAUSED 2
#define SCRIPT_CMD_WAIT_FRAMES 3
#define SCRIPT_CMD_WAIT_BUTTON 4
#define SCRIPT_CMD_WAIT_ACTOR_AT_CELL 5
#define SCRIPT_CMD_SPAWN_CHARACTER 6
#define SCRIPT_CMD_EXPIRE_LONGEST_ACTOR 7
#define SCRIPT_CMD_SET_DEMO_BUTTONS_AND_FLAG 8
#define SCRIPT_CMD_SET_DEMO_BUTTONS 9
#define SCRIPT_CMD_SET_DEMO_INPUT 10
#define SCRIPT_CMD_CALL_ENTRY 11
#define SCRIPT_CMD_SHOW_MESSAGE 12
#define SCRIPT_CMD_SHOW_ACTOR_MESSAGE 13
#define SCRIPT_CMD_SHOW_LIFT_MESSAGE 14
#define SCRIPT_CMD_SHOW_CELL_MESSAGE 15
#define SCRIPT_CMD_SHOW_SCREEN_MESSAGE 16
#define SCRIPT_CMD_CLOSE_MESSAGE 17
#define SCRIPT_CMD_NOOP 18
#define SCRIPT_CMD_STOP 19
/* Marker words of the script layout, found by boardScriptFindSection: the stage marker is followed by the stage number.
 */
#define SCRIPT_MARK_STAGE 0x12
#define SCRIPT_END 0x14
/* Every scan of the script stops at this index. */
#define BOARD_SCRIPT_SCAN_LIMIT 0xC00

/* Values of gBoardScriptWaitState (0 means the script runs on). */
#define SCRIPT_WAIT_FRAMES 1
#define SCRIPT_WAIT_BUTTON 2
#define SCRIPT_WAIT_ACTOR_AT_CELL 3
#define SCRIPT_WAIT_STOPPED 4

/* Button operands of the wait-button and demo-button commands: 2..9 name the pad buttons in this order. */
#define SCRIPT_BUTTON_CIRCLE 2
#define SCRIPT_BUTTON_CROSS 3
#define SCRIPT_BUTTON_TRIANGLE 4
#define SCRIPT_BUTTON_SQUARE 5
#define SCRIPT_BUTTON_L1 6
#define SCRIPT_BUTTON_R1 7
#define SCRIPT_BUTTON_L2 8
#define SCRIPT_BUTTON_R2 9

/* Message kind of the messages the script shows (command 17 closes them). */
#define MESSAGE_KIND_SCRIPT 0x1D
/* The newest message slot, command 17 searches the message slots from here down to 0. */
#define MESSAGE_SLOT_LAST 31
/* The first of the placed records that boardScriptUpdate rescales at random. */
#define PLACED_RECORD_FIRST_SCALED 0x4A

/* modeBits 0x8 while a board script runs: set when the stage has a section, cleared when the script stops. */

extern s16 x3_gBoardScriptSectionStart;
extern s16 x3_gBoardScriptSectionEnd;
extern s16 x3_gBoardScriptOperandCounts[]; /* the number of operands of each script command */
extern s16 x3_gBoardScript[];              /* the board script: commands, each followed by its operands */

extern s16 x3_gBoardScriptCursor;
extern s16 x3_gBoardScriptWaitState;
extern s16 x3_gBoardScriptWaitFrames;
extern s16 x3_gBoardScriptButtonOperand;
extern s16 x3_gBoardScriptButtonWaitMode;
extern s16 x3_gBoardScriptWaitActorSlot;
extern s16 x3_gBoardScriptWaitCell[];
void x3_boardScriptSetCamera(void);

void x3_boardScriptSetDemoButtonsAndFlag(void);
void x3_boardScriptStop(void);
void x3_boardScriptSpawnCharacter(void);
void x3_boardScriptSetPaused(void);
void x3_boardScriptLockCamera(void);
void x3_boardScriptShowMessage(void);
void x3_boardScriptHurrySpawn(void);
void x3_boardScriptWaitFrames(void);
void x3_boardScriptWaitActorAtCell(void);
void x3_boardScriptWaitButton(void);
void x3_boardScriptSetDemoButtons(void);
void x3_boardScriptSetDemoInput(void);
void x3_boardScriptShowActorMessage(void);
void x3_boardScriptShowLiftMessage(void);
void x3_boardScriptShowCellMessage(void);
void x3_boardScriptShowScreenMessage(void);
void x3_boardScriptCloseMessage(void);
s32 x3_boardScriptAddLogEntry(void);
void x3_boardScriptNoop(void);

/* Runs the board script while modeBits 0x08 is set: executes commands until one waits, then counts down the wait or
   checks the button or actor cell the script names. Also rescales one of the placed records 0x4A..0x52 at random. */
void x3_boardScriptUpdate(void) {
    EntryCoord actorCell;
    s16 recordNumber;

    if (!(x3_gScreenModeControlStorage.modeBits & SCREEN_MODE_SCRIPT_RUNNING)) {
        return;
    }
    /* Get_Rnd(0, 0) is always 0, so the random rescale below always runs. */
    if (x3_Get_Rnd(0, 0) == 0) {
        recordNumber = x3_Get_Rnd(0, 8) + PLACED_RECORD_FIRST_SCALED;
        x3_placedRecordSetScale(recordNumber, x3_Get_Rnd(50, 150) / 200.0f, 4.0f);
    }
    while (x3_gBoardScriptWaitState == 0) {
        switch (x3_gBoardScript[x3_gBoardScriptCursor]) {
        case SCRIPT_CMD_SET_CAMERA: x3_boardScriptSetCamera(); break;
        case SCRIPT_CMD_LOCK_CAMERA: x3_boardScriptLockCamera(); break;
        case SCRIPT_CMD_SET_PAUSED: x3_boardScriptSetPaused(); break;
        case SCRIPT_CMD_WAIT_FRAMES: x3_boardScriptWaitFrames(); break;
        case SCRIPT_CMD_WAIT_BUTTON: x3_boardScriptWaitButton(); break;
        case SCRIPT_CMD_WAIT_ACTOR_AT_CELL: x3_boardScriptWaitActorAtCell(); break;
        case SCRIPT_CMD_SPAWN_CHARACTER: x3_boardScriptSpawnCharacter(); break;
        case SCRIPT_CMD_EXPIRE_LONGEST_ACTOR: x3_boardScriptHurrySpawn(); break;
        case SCRIPT_CMD_SET_DEMO_BUTTONS_AND_FLAG: x3_boardScriptSetDemoButtonsAndFlag(); break;
        case SCRIPT_CMD_SET_DEMO_BUTTONS: x3_boardScriptSetDemoButtons(); break;
        case SCRIPT_CMD_SET_DEMO_INPUT: x3_boardScriptSetDemoInput(); break;
        case SCRIPT_CMD_CALL_ENTRY: x3_boardScriptAddLogEntry(); break;
        case SCRIPT_CMD_SHOW_MESSAGE: x3_boardScriptShowMessage(); break;
        case SCRIPT_CMD_SHOW_ACTOR_MESSAGE: x3_boardScriptShowActorMessage(); break;
        case SCRIPT_CMD_SHOW_LIFT_MESSAGE: x3_boardScriptShowLiftMessage(); break;
        case SCRIPT_CMD_SHOW_CELL_MESSAGE: x3_boardScriptShowCellMessage(); break;
        case SCRIPT_CMD_SHOW_SCREEN_MESSAGE: x3_boardScriptShowScreenMessage(); break;
        case SCRIPT_CMD_CLOSE_MESSAGE: x3_boardScriptCloseMessage(); break;
        case SCRIPT_CMD_NOOP: x3_boardScriptNoop(); break;
        case SCRIPT_CMD_STOP: x3_boardScriptStop(); break;
        }
    }
    switch (x3_gBoardScriptWaitState) {
    case SCRIPT_WAIT_FRAMES:
        if (x3_gBoardScriptWaitFrames-- <= 0) {
            x3_gBoardScriptWaitState = 0;
            x3_gBoardScriptWaitFrames = -1;
        }
        break;
    case SCRIPT_WAIT_BUTTON:
        if (x3_gBoardScriptButtonWaitMode == SCRIPT_BUTTON_WAIT_PRESS) {
            switch (x3_gBoardScriptButtonOperand) {
            case SCRIPT_BUTTON_CIRCLE:
                if (x3_PadData[0].pressed & PAD_CIRCLE) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_CROSS:
                if (x3_PadData[0].pressed & PAD_CROSS) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_TRIANGLE:
                if (x3_PadData[0].pressed & PAD_TRIANGLE) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_SQUARE:
                if (x3_PadData[0].pressed & PAD_SQUARE) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_L1:
                if (x3_PadData[0].pressed & PAD_L1) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_R1:
                if (x3_PadData[0].pressed & PAD_R1) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_L2:
                if (x3_PadData[0].pressed & PAD_L2) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_R2:
                if (x3_PadData[0].pressed & PAD_R2) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            }
            if (x3_gBoardScriptWaitState == 0) {
                x3_soundPlay(-1, 5, 2);
            }
        } else {
            switch (x3_gBoardScriptButtonOperand) {
            case SCRIPT_BUTTON_CIRCLE:
                if (!(x3_PadData[0].held & PAD_CIRCLE)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_CROSS:
                if (!(x3_PadData[0].held & PAD_CROSS)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_TRIANGLE:
                if (!(x3_PadData[0].held & PAD_TRIANGLE)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_SQUARE:
                if (!(x3_PadData[0].held & PAD_SQUARE)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_L1:
                if (!(x3_PadData[0].held & PAD_L1)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_R1:
                if (!(x3_PadData[0].held & PAD_R1)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_L2:
                if (!(x3_PadData[0].held & PAD_L2)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            case SCRIPT_BUTTON_R2:
                if (!(x3_PadData[0].held & PAD_R2)) {
                    x3_gBoardScriptWaitState = 0;
                }
                break;
            }
        }
        break;
    case SCRIPT_WAIT_ACTOR_AT_CELL:
        if (x3_gMovingActorSlots.slots[x3_gBoardScriptWaitActorSlot].id != -1) {
            x3_actorTableQueryPosition(x3_gBoardScriptWaitActorSlot, &actorCell, 0.0f, 0.0f, 0.0f);
            if (actorCell.cellGroupIndex == x3_gBoardScriptWaitCell[0] && actorCell.rowIndex == x3_gBoardScriptWaitCell[1] &&
                actorCell.columnIndex == x3_gBoardScriptWaitCell[2]) {
                x3_gBoardScriptWaitState = 0;
            }
        }
        break;
    }
}

/* Finds the script section of the current stage: the 0x12 marker followed by the stage number, ended by the 0x13
 * marker. Returns 0 and clears modeBits 0x08 when the stage has no section; exits when the section has no end. */
int x3_boardScriptFindSection(void) {
    s16 scanCursor;

    x3_gBoardScriptSectionStart = -1;
    x3_gBoardScriptSectionEnd = -1;
    for (scanCursor = 0; scanCursor < BOARD_SCRIPT_SCAN_LIMIT && x3_gBoardScript[scanCursor] != SCRIPT_END;
         scanCursor += 1 + x3_gBoardScriptOperandCounts[x3_gBoardScript[scanCursor]]) {
        if (x3_gBoardScript[scanCursor] == SCRIPT_MARK_STAGE &&
            x3_gBoardScript[scanCursor + 1] == x3_gScreenModeControlStorage.stageNumber) {
            x3_gBoardScriptSectionStart = scanCursor + 2;
            break;
        }
    }
    if (x3_gBoardScriptSectionStart == -1) {
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_SCRIPT_RUNNING;
        return 0;
    }
    for (; scanCursor < BOARD_SCRIPT_SCAN_LIMIT;
         scanCursor += 1 + x3_gBoardScriptOperandCounts[x3_gBoardScript[scanCursor]]) {
        if (x3_gBoardScript[scanCursor] == SCRIPT_CMD_STOP) {
            x3_gBoardScriptSectionEnd = scanCursor;
            break;
        }
    }
    if (x3_gBoardScriptSectionEnd == -1) {
        exit(1);
    }
    x3_recordTextShowEntry(0x37E, 0x4A, 0x20, 0x38, 0x10, 0.5f, 0, -1);
    x3_gBoardScriptWaitState = 0;
    x3_gBoardScriptCursor = x3_gBoardScriptSectionStart;
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_SCRIPT_RUNNING;
    return 1;
}

/* Script command 0: points the camera at a cell, with two angles (degrees) and a distance (hundredths). */
void x3_boardScriptSetCamera(void) {
    EntryCoord focusCell;
    TransformPosition focusPosition;

    focusCell.cellGroupIndex = x3_gBoardScript[x3_gBoardScriptCursor + 1];
    focusCell.rowIndex = x3_gBoardScript[x3_gBoardScriptCursor + 2];
    focusCell.columnIndex = x3_gBoardScript[x3_gBoardScriptCursor + 3];
    x3_boardCellCenter(&focusCell, &focusPosition);
    x3_gScreenModeControlStorage.cameraFocusTarget = focusPosition;
    x3_gScreenModeControlStorage.cameraFocus = focusPosition;
    x3_gScreenModeControlStorage.cameraPitchHome = x3_gScreenModeControlStorage.cameraPitchTarget =
        x3_gBoardScript[x3_gBoardScriptCursor + 4] / 180.0f * 3.1415927f;
    x3_gScreenModeControlStorage.cameraYawHome = x3_gScreenModeControlStorage.cameraYawTarget =
        x3_gBoardScript[x3_gBoardScriptCursor + 5] / 180.0f * 3.1415927f;
    x3_gScreenModeControlStorage.cameraDistanceHome = x3_gScreenModeControlStorage.cameraDistanceTarget =
        x3_gBoardScript[x3_gBoardScriptCursor + 6] / 100.0f;
    x3_gBoardScriptCursor += 7;
}

/* Script command 1: locks the camera (modeBits 0x20), or unlocks it when the operand is 0xC, then advances past the two
 * words. */
void x3_boardScriptLockCamera(void) {
    if (x3_gBoardScript[x3_gBoardScriptCursor + 1] == SCRIPT_OPERAND_OFF) {
        x3_gScreenModeControlStorage.modeBits &= ~0x20;
    } else {
        x3_gScreenModeControlStorage.modeBits |= 0x20;
    }
    x3_gBoardScriptCursor += 2;
}

/* Script command 2: sets SCREEN_MODE_PAUSED when the operand is 1, clears it otherwise, then advances two words. */
void x3_boardScriptSetPaused(void) {
    if (x3_gBoardScript[x3_gBoardScriptCursor + 1] == 1) {
        x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_PAUSED;
    } else {
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_PAUSED;
    }
    x3_gBoardScriptCursor += 2;
}

/* Script command 3: starts a wait of the operand's frame count (wait state 1), counted down once per update. */
void x3_boardScriptWaitFrames(void) {
    u16 waitFrames;

    x3_gBoardScriptWaitState = SCRIPT_WAIT_FRAMES;
    waitFrames = x3_gBoardScript[x3_gBoardScriptCursor + 1];
    x3_gBoardScriptCursor += 2;
    x3_gBoardScriptWaitFrames = waitFrames;
}

/* Script command 4: waits (wait state 2) for the pad button named by operand 1 (2 circle .. 9 R2). Operand 2 of 10
 * waits for the press, any other value for the release. */
void x3_boardScriptWaitButton(void) {
    x3_gBoardScriptWaitState = SCRIPT_WAIT_BUTTON;
    x3_gBoardScriptButtonOperand = x3_gBoardScript[x3_gBoardScriptCursor + 1];
    x3_gBoardScriptButtonWaitMode = x3_gBoardScript[x3_gBoardScriptCursor + 2];
    x3_gBoardScriptCursor += 3;
}

/* Script command 5: waits (wait state 3) until the moving actor in slot operand 1 stands on the cell given by
 * operands 2 to 4 (cell group, row, column). */
void x3_boardScriptWaitActorAtCell(void) {
    x3_gBoardScriptWaitState = SCRIPT_WAIT_ACTOR_AT_CELL;
    x3_gBoardScriptWaitActorSlot = x3_gBoardScript[x3_gBoardScriptCursor + 1];
    x3_gBoardScriptWaitCell[0] = x3_gBoardScript[x3_gBoardScriptCursor + 2];
    x3_gBoardScriptWaitCell[1] = x3_gBoardScript[x3_gBoardScriptCursor + 3];
    x3_gBoardScriptWaitCell[2] = x3_gBoardScript[x3_gBoardScriptCursor + 4];
    x3_gBoardScriptCursor += 5;
}

/* Script command 6: spawns the character named by operand 1 (actorTableSpawn with its sound), then advances two words.
 */
void x3_boardScriptSpawnCharacter(void) {
    x3_actorTableSpawn(x3_gBoardScript[x3_gBoardScriptCursor + 1], 1);
    x3_gBoardScriptCursor += 2;
}

/* Script command 7: hurries the next spawn (actorTableHurryLongestSpawn). */
void x3_boardScriptHurrySpawn(void) {
    x3_actorTableHurryLongestSpawn();
    x3_gBoardScriptCursor += 1;
}

/* Script command 8: enables demo input with the buttons whose next eight operands are 10 (circle, cross, triangle,
 * square, L1, L2, R1, R2), then sets flag block A to 1. */
void x3_boardScriptSetDemoButtonsAndFlag(void) {
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_DEMO_INPUT;
    x3_gScreenModeControlStorage.demoButtons = 0;
    if (x3_gBoardScript[x3_gBoardScriptCursor + 1] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons = PAD_CIRCLE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 2] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_CROSS;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 3] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_TRIANGLE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_SQUARE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 5] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_L1;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 6] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_L2;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 7] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_R1;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 8] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_R2;
    }
    x3_gsLetterboxFadeSet(1);
    x3_gBoardScriptCursor += 9;
}

/* Script command 9: enables demo input and presses the demo buttons whose operand is 10 (circle, cross, triangle,
 * square, L1, L2, R1, R2 in operand order). */
void x3_boardScriptSetDemoButtons(void) {
    x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_DEMO_INPUT;
    x3_gScreenModeControlStorage.demoButtons = 0;
    if (x3_gBoardScript[x3_gBoardScriptCursor + 1] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons = PAD_CIRCLE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 2] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_CROSS;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 3] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_TRIANGLE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_SQUARE;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 5] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_L1;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 6] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_L2;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 7] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_R1;
    }
    if (x3_gBoardScript[x3_gBoardScriptCursor + 8] == SCRIPT_SWITCH_ON) {
        x3_gScreenModeControlStorage.demoButtons |= PAD_R2;
    }
    x3_gBoardScriptCursor += 9;
}

/* Script command 10: turns demo input off (and flag block A to 0) when the operand is 0xC, otherwise on (flag block A
 * to 1). Advances two words. */
void x3_boardScriptSetDemoInput(void) {
    if (x3_gBoardScript[x3_gBoardScriptCursor + 1] == SCRIPT_OPERAND_OFF) {
        x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_DEMO_INPUT;
        x3_gsLetterboxFadeSet(0);
    } else {
        x3_gScreenModeControlStorage.modeBits |= SCREEN_MODE_DEMO_INPUT;
        x3_gsLetterboxFadeSet(1);
    }
    x3_gBoardScriptCursor += 2;
}

/* Script command 11: adds the entry named by operand 1 to the message log (messageLogAddEntry), advances the cursor two
 * words and returns the new cursor. */
s32 x3_boardScriptAddLogEntry(void) {
    s32 newScriptCursor;

    x3_messageLogAddEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1]);
    newScriptCursor = (u16)x3_gBoardScriptCursor + 2;
    x3_gBoardScriptCursor = newScriptCursor;
    return newScriptCursor;
}

/* Script command 12: plays a sound, then draws the message whose id is operand 1 at the position of operands 2 and 3;
 * operand 4 is 0xF for the flag variant. */
void x3_boardScriptShowMessage(void) {
    s32 messageFlag = x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_MESSAGE_FLAG_VARIANT;

    x3_soundPlay(-1, 5, 4);
    x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT, x3_gBoardScript[x3_gBoardScriptCursor + 2],
                     x3_gBoardScript[x3_gBoardScriptCursor + 3], -1, -1, 0, 0, 2.5f, messageFlag, 0x802F4F5F);
    x3_gBoardScriptCursor += 5;
}

/* Script command 13: as command 12, for the moving actor in slot operand 5. The message is anchored to the actor, or
 * to its transform while it is spawning. */
void x3_boardScriptShowActorMessage(void) {
    s32 messageFlag = x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_MESSAGE_FLAG_VARIANT;
    s16 actorSlot;

    x3_soundPlay(-1, 5, 4);
    actorSlot = x3_gBoardScript[x3_gBoardScriptCursor + 5];
    if (x3_gMovingActorSlots.slots[actorSlot].motionState != ACTOR_STATE_SPAWNING) {
        x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT,
                         x3_gBoardScript[x3_gBoardScriptCursor + 2], x3_gBoardScript[x3_gBoardScriptCursor + 3], actorSlot, -1, 0,
                         0, 2.5f, messageFlag, 0x802F4F5F);
    } else {
        x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT,
                         x3_gBoardScript[x3_gBoardScriptCursor + 2], x3_gBoardScript[x3_gBoardScriptCursor + 3], -1,
                         actorSlot + MOVING_ACTOR_TRANSFORM_FIRST, 0, 0, 2.5f, messageFlag, 0x802F4F5F);
    }
    x3_gBoardScriptCursor += 6;
}

/* Script command 14: as command 12, anchored to the transform of lift operand 5 (LIFT_FIRST_SLOT + operand). */
void x3_boardScriptShowLiftMessage(void) {
    s32 messageFlag = x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_MESSAGE_FLAG_VARIANT;
    s16 liftTransform = x3_gBoardScript[x3_gBoardScriptCursor + 5] + LIFT_FIRST_SLOT;

    x3_soundPlay(-1, 5, 4);
    x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT, x3_gBoardScript[x3_gBoardScriptCursor + 2],
                     x3_gBoardScript[x3_gBoardScriptCursor + 3], -1, liftTransform, 0, 0, 2.5f, messageFlag, 0x802F4F5F);
    x3_gBoardScriptCursor += 6;
}

/* Script command 15: as command 12, placed at the centre of the cell given by operands 5 to 7. */
void x3_boardScriptShowCellMessage(void) {
    EntryCoord cell;
    TransformPosition cellPosition;
    s32 messageFlag = x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_MESSAGE_FLAG_VARIANT;

    x3_soundPlay(-1, 5, 4);
    cell.cellGroupIndex = x3_gBoardScript[x3_gBoardScriptCursor + 5];
    cell.rowIndex = x3_gBoardScript[x3_gBoardScriptCursor + 6];
    cell.columnIndex = x3_gBoardScript[x3_gBoardScriptCursor + 7];
    x3_boardCellCenter(&cell, &cellPosition);
    x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT, x3_gBoardScript[x3_gBoardScriptCursor + 2],
                     x3_gBoardScript[x3_gBoardScriptCursor + 3], -1, -1, &cellPosition.vector, 0, 2.5f, messageFlag,
                     0x802F4F5F);
    x3_gBoardScriptCursor += 8;
}

/* Script command 16: as command 12, placed at the screen position given by operands 5 and 6. */
void x3_boardScriptShowScreenMessage(void) {
    s32 messageFlag = x3_gBoardScript[x3_gBoardScriptCursor + 4] == SCRIPT_MESSAGE_FLAG_VARIANT;
    Vector4 screenPosition;

    x3_soundPlay(-1, 5, 4);
    screenPosition.x = x3_gBoardScript[x3_gBoardScriptCursor + 5];
    screenPosition.y = x3_gBoardScript[x3_gBoardScriptCursor + 6];
    screenPosition.z = 0;
    screenPosition.w = 2.0f;
    x3_messageShowEntry(x3_gBoardScript[x3_gBoardScriptCursor + 1], MESSAGE_KIND_SCRIPT, x3_gBoardScript[x3_gBoardScriptCursor + 2],
                     x3_gBoardScript[x3_gBoardScriptCursor + 3], -1, -1, 0, &screenPosition, 2.5f, messageFlag, 0x802F4F5F);
    x3_gBoardScriptCursor += 7;
}

/* Script command 17: plays a sound and closes the newest active message of kind MESSAGE_KIND_SCRIPT (slots searched
 * from 31 down). */
void x3_boardScriptCloseMessage(void) {
    s32 messageIndex;

    x3_soundPlay(-1, 5, 5);
    for (messageIndex = MESSAGE_SLOT_LAST; messageIndex >= 0; messageIndex--) {
        if (x3_gScreenModeControlStorage.messageTable.messageActive[messageIndex] == 1 &&
            x3_gScreenModeControlStorage.messageTable.messageKind[messageIndex] == MESSAGE_KIND_SCRIPT) {
            x3_messageSlotsReset(messageIndex);
            break;
        }
    }
    x3_gBoardScriptCursor++;
}

/* Script command 18: has no body and does not advance the cursor. */
void x3_boardScriptNoop(void) {}

/* Script command 19: stops the script: wait state 4 and the running bit 0x08 cleared. Advances one word. */
void x3_boardScriptStop(void) {
    x3_gBoardScriptWaitState = SCRIPT_WAIT_STOPPED;
    x3_gScreenModeControlStorage.modeBits &= ~SCREEN_MODE_SCRIPT_RUNNING;
    x3_gBoardScriptCursor += 1;
}

/* .data: the operand counts of each command, the board script (its labels inside are the script's words), and the
   wait and cursor state (zero), then the moving actors and actor files in the fixed work area. */
short x3_gBoardScriptOperandCounts[24] = {6, 1, 1, 1, 2, 4, 1, 0, 8, 8, 1, 1, 4, 5, 5, 7, 6, 0, 1, 0, 0, 0, 0, 0};
s16 x3_gBoardScript[3072] = {
    18,   0,    11,   0,    0,    7,    4,   13,  -33,  50,   1342, 3,    60,   15,   6,    128,  64,   15,   7,   4,
    17,   2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    6,    -1,   13,   1,    128,  64,   14,  0,
    10,   13,   3,    120,  17,   13,   2,   192, 64,   15,   0,    2,    1,    4,    2,    10,   4,    2,    11,  17,
    2,    0,    3,    150,  10,   12,   13,  3,   192,  64,   15,   0,    2,    1,    4,    2,    10,   4,    2,   11,
    17,   2,    0,    13,   4,    192,  64,  15,  0,    2,    1,    4,    2,    10,   4,    2,    11,   17,   2,   0,
    3,    30,   13,   5,    32,   32,   15,  0,   3,    10,   2,    1,    4,    2,    10,   17,   2,    0,    5,   0,
    7,    5,    9,    0,    7,    5,    8,   -36, 145,  674,  15,   7,    160,  320,  15,   7,    4,    8,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    3,    30,   15,   8,    64,   64,   15,   7,    4,    8,   4,
    2,    10,   17,   15,   9,    64,   64,  15,  7,    4,    8,    4,    2,    10,   17,   15,   10,   64,   64,  14,
    7,    4,    8,    19,   18,   3,    0,   5,   1,    10,   -39,  -42,  937,  6,    -1,   3,    60,   7,    5,   0,
    8,    2,    7,    0,    8,    1,    9,   -32, -72,  1200, 15,   11,   160,  320,  15,   8,    1,    9,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    15,   12,   160,  320,  15,   8,    1,    9,    2,    1,   4,
    2,    10,   4,    2,    11,   17,   2,   0,   0,    10,   1,    9,    -32,  -72,  1200, 14,   13,   160,  320, 15,
    0,    2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    14,   14,   160,  320,  15,   0,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    8,    10,   11,   11,   11,   11,   11,   11,   11,   3,   30,
    14,   15,   160,  320,  14,   0,    3,   60,  17,   14,   16,   160,  320,  14,   0,    8,    11,   11,   11,  11,
    11,   11,   11,   11,   3,    90,   17,  14,  17,   160,  320,  15,   0,    2,    1,    4,    2,    10,   4,   2,
    11,   17,   2,    0,    10,   12,   5,   0,   11,   2,    11,   13,   18,   160,  320,  15,   0,    2,    1,   4,
    2,    10,   4,    2,    11,   17,   2,   0,   13,   19,   160,  320,  15,   0,    2,    1,    4,    2,    10,  4,
    2,    11,   17,   2,    0,    5,    0,   12,  2,    11,   13,   20,   32,   64,   14,   0,    0,    13,   1,   8,
    -32,  -72,  1400, 3,    150,  17,   19,  18,  10,   0,    6,    1,    6,    -36,  -29,  1327, 11,   21,   6,   -1,
    5,    0,    4,    2,    6,    13,   22,  160, 320,  15,   0,    2,    1,    4,    2,    10,   4,    2,    11,  17,
    2,    0,    13,   23,   160,  320,  15,  0,   2,    1,    4,    2,    10,   4,    2,    11,   17,   2,    0,   5,
    0,    5,    2,    6,    14,   24,   160, 320, 14,   0,    5,    0,    10,   2,    6,    17,   11,   28,   0,   8,
    1,    10,   -36,  -29,  1327, 5,    0,   11,  2,    10,   14,   25,   160,  320,  14,   1,    5,    0,    6,   2,
    10,   17,   11,   29,   0,    9,    1,   14,  -36,  -29,  1327, 5,    0,    5,    2,    14,   14,   26,   160, 320,
    14,   2,    5,    0,    10,   2,    14,  17,  11,   30,   5,    0,    11,   2,    14,   15,   27,   160,  320, 14,
    13,   1,    14,   3,    60,   17,   19,  18,  1,    6,    -1,   3,    60,   7,    5,    0,    2,    2,    9,   13,
    31,   160,  320,  15,   0,    2,    1,   4,   2,    10,   4,    2,    11,   17,   2,    0,    0,    2,    1,   6,
    -41,  36,   2000, 5,    0,    2,    2,   12,  13,   32,   160,  320,  14,   0,    3,    60,   17,   5,    0,   4,
    2,    13,   0,    3,    1,    12,   -60, 23,  1408, 13,   33,   160,  320,  14,   0,    5,    0,    4,    2,   9,
    17,   5,    0,    10,   2,    7,    0,   10,  1,    7,    -44,  -73,  1408, 15,   34,   160,  320,  15,   10,  1,
    7,    2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    5,    0,    10,   2,    11,   0,    11,  1,
    12,   -40,  45,   933,  15,   35,   160, 320, 15,   10,   1,    11,   2,    1,    4,    2,    10,   4,    2,   11,
    17,   2,    0,    5,    0,    10,   2,   3,   0,    15,   1,    8,    -31,  -36,  1998, 13,   36,   144,  288, 14,
    0,    5,    0,    15,   2,    7,    17,  13,  37,   160,  320,  14,   0,    5,    0,    15,   2,    14,   17,  5,
    0,    12,   2,    15,   0,    13,   1,   15,  -51,  -9,   1061, 15,   38,   160,  320,  15,   12,   1,    15,  2,
    1,    4,    2,    10,   4,    2,    11,  17,  2,    0,    19,   18,   4,    0,    6,    4,    11,   -40,  -39, 1129,
    6,    -1,   3,    60,   7,    5,    0,   5,   5,    11,   15,   39,   160,  320,  15,   8,    5,    9,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    5,    0,    7,    5,    9,    15,   40,   160,  320,  15,  8,
    5,    9,    2,    1,    4,    2,    10,  4,   2,    11,   17,   2,    0,    13,   41,   160,  320,  15,   0,   2,
    1,    4,    2,    10,   4,    2,    11,  17,  2,    0,    5,    0,    3,    5,    9,    0,    2,    4,    9,   -27,
    -141, 1129, 13,   42,   160,  320,  14,  0,   5,    0,    1,    4,    11,   17,   8,    11,   11,   11,   11,  10,
    10,   11,   11,   5,    0,    4,    4,   15,  8,    11,   11,   11,   11,   11,   11,   11,   11,   0,    7,   4,
    15,   -32,  -29,  1129, 13,   43,   160, 320, 14,   0,    5,    0,    9,    2,    15,   17,   13,   44,   160, 320,
    14,   0,    3,    120,  8,    11,   11,  11,  11,   11,   11,   11,   11,   17,   10,   12,   6,    -1,   0,   8,
    4,    15,   -54,  30,   2074, 13,   45,  160, 320,  14,   0,    10,   13,   3,    240,  10,   12,   17,   5,   0,
    1,    4,    11,   17,   13,   46,   160, 320, 15,   0,    2,    1,    4,    2,    10,   4,    2,    11,   17,  2,
    0,    13,   47,   160,  320,  15,   0,   2,   1,    4,    2,    10,   4,    2,    11,   17,   2,    0,    5,   0,
    5,    4,    15,   14,   48,   160,  320, 15,  0,    2,    1,    4,    2,    10,   4,    2,    11,   17,   2,   0,
    5,    0,    10,   4,    13,   12,   49,  48,  320,  15,   2,    1,    4,    2,    10,   4,    2,    11,   17,  2,
    0,    19,   18,   12,   0,    6,    4,   6,   -39,  -38,  1355, 10,   13,   6,    -1,   3,    5,    6,    -1,  3,
    60,   7,    3,    1,    7,    5,    1,   7,   4,    7,    10,   12,   14,   50,   160,  320,  15,   0,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    9,    10,   11,   11,   11,   11,   11,   11,   11,   3,   1,
    10,   12,   5,    0,    9,    5,    6,   0,   11,   4,    5,    -40,  -38,  1080, 14,   51,   160,  320,  15,  1,
    2,    1,    4,    2,    10,   4,    2,   11,  17,   2,    0,    5,    0,    11,   5,    6,    14,   52,   160, 320,
    14,   1,    2,    1,    4,    3,    10,  17,  2,    0,    9,    11,   10,   11,   11,   11,   11,   11,   11,  3,
    1,    10,   12,   5,    0,    14,   6,   10,  0,    15,   3,    10,   -9,   -61,  1429, 14,   53,   160,  320, 15,
    2,    2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    5,    0,    14,   6,    12,   14,   54,  160,
    320,  14,   2,    2,    1,    4,    4,   10,  17,   2,    0,    9,    11,   11,   10,   11,   11,   11,   11,  11,
    3,    1,    10,   12,   5,    0,    9,   4,   12,   0,    7,    3,    14,   -38,  -26,  1050, 14,   55,   160, 320,
    15,   3,    2,    1,    4,    2,    10,  4,   2,    11,   17,   2,    0,    5,    0,    7,    4,    12,   14,  56,
    160,  320,  14,   3,    2,    1,    4,   5,   10,   17,   2,    0,    9,    11,   11,   11,   10,   11,   11,  11,
    11,   3,    1,    10,   12,   5,    0,   4,   4,    16,   0,    7,    3,    14,   -38,  -26,  1659, 5,    0,   1,
    4,    12,   13,   57,   160,  320,  15,  0,   2,    1,    4,    2,    10,   4,    2,    11,   17,   2,    0,   19,
    18,   11,   0,    6,    6,    9,    -24, -74, 1124, 10,   13,   6,    0,    3,    60,   7,    3,    30,   6,   1,
    3,    60,   7,    10,   12,   5,    0,   8,   7,    7,    13,   58,   160,  320,  15,   0,    2,    1,    4,   2,
    10,   4,    2,    11,   17,   2,    0,   13,  59,   160,  320,  15,   0,    2,    1,    4,    2,    10,   4,   2,
    11,   17,   2,    0,    5,    0,    8,   7,   10,   13,   60,   160,  320,  15,   0,    2,    1,    4,    2,   10,
    4,    2,    11,   17,   2,    0,    15,  61,  160,  320,  15,   8,    6,    10,   2,    1,    4,    2,    10,  4,
    2,    11,   17,   2,    0,    5,    1,   8,   7,    7,    15,   62,   160,  320,  15,   8,    6,    7,    2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    6,    2,    3,    60,   7,    15,   63,   256,  240,  14,  4,
    6,    13,   0,    7,    6,    13,   -55, -26, 1124, 3,    60,   17,   6,    3,    3,    60,   7,    0,    8,   6,
    16,   -55,  -26,  1124, 15,   64,   256, 240, 14,   5,    6,    16,   3,    60,   17,   19,   18,   2,    0,   8,
    3,    9,    -66,  -22,  1397, 12,   65,  32,  80,   15,   2,    1,    4,    2,    10,   4,    2,    11,   17,  2,
    0,    12,   66,   32,   80,   15,   2,   1,   4,    2,    10,   4,    2,    11,   17,   2,    0,    16,   67,  32,
    80,   15,   40,   24,   2,    1,    4,   2,   10,   4,    2,    11,   17,   2,    0,    6,    -1,   16,   68,  32,
    80,   14,   40,   24,   10,   13,   3,   60,  7,    3,    60,   17,   10,   12,   5,    0,    10,   5,    9,   12,
    69,   32,   80,   15,   2,    1,    4,   2,   10,   4,    2,    11,   17,   2,    0,    12,   70,   32,   80,  15,
    2,    1,    4,    2,    10,   4,    2,   11,  17,   2,    0,    16,   71,   32,   80,   15,   256,  24,   2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    16,   72,   32,   80,   15,   160,  24,   2,    1,    4,   2,
    10,   4,    2,    11,   17,   2,    0,   10,  13,   13,   73,   32,   80,   14,   0,    3,    150,  17,   16,  74,
    32,   80,   15,   176,  24,   2,    1,   4,   2,    10,   4,    2,    11,   17,   2,    0,    12,   75,   32,  80,
    15,   2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    10,   12,   6,    -1,   5,    0,    10,  5,
    12,   13,   76,   96,   80,   15,   0,   2,   1,    4,    2,    10,   4,    2,    11,   17,   2,    0,    13,  77,
    96,   80,   15,   0,    2,    1,    4,   2,   10,   4,    2,    11,   17,   2,    0,    5,    0,    10,   5,   8,
    13,   78,   32,   256,  15,   0,    2,   1,   4,    2,    10,   4,    2,    11,   17,   2,    0,    13,   79,  128,
    256,  15,   0,    2,    1,    4,    2,   10,  4,    2,    11,   17,   2,    0,    19,   18,   14,   10,   13,  6,
    -1,   3,    5,    6,    -1,   3,    5,   6,   -1,   3,    5,    6,    -1,   3,    60,   7,    3,    1,    7,   3,
    1,    7,    3,    1,    7,    0,    11,  4,   13,   -56,  -32,  1958, 8,    11,   11,   11,   11,   10,   10,  11,
    11,   11,   80,   5,    1,    10,   5,   12,  8,    11,   11,   11,   11,   11,   11,   11,   11,   5,    1,   4,
    4,    15,   3,    30,   15,   81,   160, 320, 15,   4,    3,    15,   2,    1,    4,    2,    10,   4,    2,   11,
    17,   2,    0,    14,   82,   256,  320, 14,  0,    8,    10,   11,   11,   11,   10,   10,   11,   11,   3,   30,
    6,    -1,   3,    5,    6,    -1,   3,   5,   6,    -1,   3,    5,    6,    -1,   3,    60,   7,    3,    2,   7,
    3,    2,    7,    3,    2,    7,    5,   1,   6,    4,    15,   8,    10,   11,   11,   11,   11,   11,   11,  11,
    3,    60,   8,    11,   11,   11,   11,  11,  11,   11,   11,   3,    120,  17,   16,   83,   140,  160,  15,  40,
    24,   2,    1,    4,    2,    10,   4,   2,   11,   17,   2,    0,    12,   84,   64,   160,  15,   2,    1,   4,
    2,    10,   4,    2,    11,   17,   2,   0,   3,    120,  15,   85,   160,  320,  15,   4,    3,    15,   2,   1,
    4,    2,    10,   4,    2,    11,   17,  2,   0,    15,   86,   160,  320,  15,   4,    3,    15,   2,    1,   4,
    2,    10,   4,    2,    11,   17,   2,   0,   15,   87,   160,  320,  15,   4,    3,    15,   2,    1,    4,   2,
    10,   4,    2,    11,   17,   2,    0,   15,  88,   160,  320,  15,   4,    3,    15,   2,    1,    4,    2,   10,
    4,    2,    11,   17,   2,    0,    10,  12,  19,   18,   13,   6,    -1,   11,   89,   11,   90,   5,    0,   3,
    8,    5,    12,   91,   128,  240,  15,  2,   1,    4,    2,    10,   4,    2,    11,   17,   2,    0,    12,  92,
    128,  240,  15,   2,    1,    4,    2,   10,  4,    2,    11,   17,   2,    0,    12,   93,   128,  240,  15,  2,
    1,    4,    2,    10,   4,    2,    11,  17,  2,    0,    12,   94,   128,  240,  15,   2,    1,    4,    2,   10,
    4,    2,    11,   17,   2,    0,    12,  95,  128,  240,  15,   2,    1,    4,    2,    10,   4,    2,    11,  17,
    2,    0,    5,    0,    5,    8,    5,   0,   8,    4,    5,    -53,  52,   2000, 5,    0,    8,    2,    8,   0,
    8,    1,    11,   -52,  -31,  2317, 5,   0,   11,   6,    11,   0,    8,    1,    11,   -46,  -31,  2317, 5,   0,
    8,    6,    8,    0,    4,    5,    8,   -55, -22,  1045, 5,    0,    4,    4,    4,    0,    8,    5,    1,   -26,
    -182, 1294, 14,   96,   32,   64,   15,  3,   2,    1,    4,    2,    10,   4,    2,    11,   17,   2,    0,   5,
    0,    12,   4,    1,    0,    13,   4,   4,   -23,  -228, 1289, 5,    0,    16,   6,    6,    0,    12,   1,   9,
    -38,  -393, 2023, 5,    0,    1,    6,   14,  0,    2,    7,    1,    -30,  -503, 1262, 19,   20,   0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,   0,
    0,    0,    0,    0,    0,    0,    0,   0,   0,    0,    0,    0};
s16 x3_gBoardScriptCursor = 0;
s16 x3_gBoardScriptSectionStart = 0;
s16 x3_gBoardScriptSectionEnd = 0;
s16 x3_gBoardScriptWaitState = 0;
s16 x3_gBoardScriptWaitFrames = 0;
s16 x3_gBoardScriptButtonOperand = 0;
s16 x3_gBoardScriptButtonWaitMode = 0;
s16 x3_gBoardScriptWaitActorSlot = 0;
s16 x3_gBoardScriptWaitCell[10] = {0};
MovingActorTable x3_gMovingActorSlots = {(MovingActorSlot *)MINIGAME_WORK_AREA->movingActorSlots};
ActorFileSet *x3_gActorFiles = (ActorFileSet *)MINIGAME_WORK_AREA->actorFiles;
