#include "common.h"

#include "main/xgl_pad.h"
#include "main/partyRoster.h"
#include "main/mainMenu.h"
#include "main/padStatus.h"
#include "main/optionsSceneReturn.h"
#include "x3_memory.h"
#include "main/xgl_font.h"

#include "main/systemMessageTable.h"
#include "main/cameraShared.h"
#include "main/xgl_render.h"
#include "main/gs_packet_setup.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"
static u16 gStatusBitsLow;
static u16 gStatusBitsHigh;
static unsigned char gPadStatusMasks[16];

#define gPadStatus (*(MenuPadStatus *)gPadStatusMasks)

/* Resets the menu pad status words, sets the repeat of pad 0 and opens both status masks (all bits). */
void x3_padStatusMasksClear(void) {
    x3_xglPadSetRepeat(0, 0xf000, 8, 1);
    gPadStatus.held = 0;
    gPadStatus.pressed = 0;
    gPadStatus.repeated = 0;
    gStatusBitsHigh = -1;
    gPadStatus.previousPressed = 0;
    gStatusBitsLow = -1;
}

extern PadRecord x3_PadData[];

/* Per-frame menu pad update: the previous frame's pressed bits move to previousPressed, then the direction bits of
 * PadData[0] and its group pressed and repeated words are masked into the menu pad status. */
void x3_padStatusSampleGroups(void) {
    gPadStatus.previousPressed = gPadStatus.pressed;
    gPadStatus.held = x3_PadData[0].directionHeld & gStatusBitsLow;
    gPadStatus.pressed = x3_PadData[0].directionPressed & gStatusBitsLow;
    gPadStatus.repeated = x3_PadData[0].directionRepeated & gStatusBitsLow;
    gPadStatus.stickPressed = x3_PadData[0].groupPressed & gStatusBitsHigh;
    gPadStatus.stickRepeated = x3_PadData[0].groupRepeated & gStatusBitsHigh;
}

/* Clears the status bits in the low and high masks (only their low 16 bits) from gStatusBitsLow and gStatusBitsHigh. */
void x3_clearStatusBits(s32 clearLowBits, s32 clearHighBits) {
    s32 lowKeepMask;
    s32 highKeepMask;

    lowKeepMask = ~(clearLowBits & 0xFFFF);
    highKeepMask = ~(clearHighBits & 0xFFFF);
    gStatusBitsLow &= lowKeepMask;
    gStatusBitsHigh &= highKeepMask;
}

/* ORs the low and high status bits into gStatusBitsLow and gStatusBitsHigh. */
void x3_setStatusBits(s32 setLowBits, s32 setHighBits) {
    gStatusBitsLow |= setLowBits;
    gStatusBitsHigh |= setHighBits;
}

/* ORs the low bits into the direction words and the high bits into the group words. */
void x3_padStatusSetBits(u16 lowBits, u16 highBits) {
    gPadStatus.held = lowBits | gPadStatus.held;
    gPadStatus.pressed = lowBits | gPadStatus.pressed;
    gPadStatus.repeated = lowBits | gPadStatus.repeated;
    gPadStatus.stickPressed = highBits | gPadStatus.stickPressed;
    gPadStatus.stickRepeated = highBits | gPadStatus.stickRepeated;
}

/* A clean CIRCLE press (menu confirm): 1 when the pressed bits are exactly PAD_CIRCLE (0x20) and no bit was pressed in
 * the previous frame. */
s32 x3_menuPadConfirmPressed(void) {
    s32 isModeMatch;
    isModeMatch = 0;
    if (gPadStatus.pressed == PAD_CIRCLE) {
        isModeMatch = gPadStatus.previousPressed == 0;
    }
    return isModeMatch;
}

/* A clean CROSS press (menu cancel): 1 when the pressed bits are exactly PAD_CROSS (0x40) and no bit was pressed in the
 * previous frame. */
s32 x3_menuPadCancelPressed(void) {
    s32 isModeMatch;
    isModeMatch = 0;
    if (gPadStatus.pressed == PAD_CROSS) {
        isModeMatch = gPadStatus.previousPressed == 0;
    }
    return isModeMatch;
}

/* Returns 1 when the soft-reset buttons (PAD_SOFT_RESET_HELD) are all held and START is pressed this frame. */
s32 x3_menuPadSoftReset(void) {
    s32 isSoftResetStartPressed;

    isSoftResetStartPressed = 0;
    if ((gPadStatus.held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
        isSoftResetStartPressed = (gPadStatus.pressed & PAD_START) != isSoftResetStartPressed;
    }
    return isSoftResetStartPressed;
}

void x3_setSteppedValue(SteppedValue *stepped, s16 currentLevel, s16 targetLevel) {
    stepped->level = currentLevel;
    stepped->targetLevel = targetLevel;
}

/* Sets only the target level of a SteppedValue; stepValueTowardTarget moves the level toward it. */
void x3_setSteppedTarget(SteppedValue *stepped, s16 targetLevel) {
    stepped->targetLevel = targetLevel;
}

/* Moves the level one step toward targetLevel per frame; the step is gVsyncsPerFrame in 1/16 units and the level
 * stops on the target. */
static void stepValueTowardTargetOnce(SteppedValue *stepped) {
    s32 currentLevel;
    s32 targetLevel;
    s32 stepAmount;
    s32 unsignedLevel;

    currentLevel = stepped->level;
    targetLevel = stepped->targetLevel;
    stepAmount = (x3_gVsyncsPerFrame << 0x18) >> 0x14;
    unsignedLevel = (u16)stepped->level;
    if (currentLevel < targetLevel) {
        if ((targetLevel - currentLevel) >= stepAmount) {
            stepped->level = stepAmount + unsignedLevel;
            return;
        }
        stepped->level = stepped->targetLevel;
        return;
    }
    if (targetLevel < currentLevel) {
        if ((currentLevel - targetLevel) < stepAmount) {
            stepped->level = stepped->targetLevel;
            return;
        }
        stepped->level = unsignedLevel - stepAmount;
    }
}

/* PORT: in a screen that advances by the pieces of a frame (main/step_loop.h), the level's move of
 * the logic frame is noted and shown on its way between two logic frames: a draw run moves nothing
 * and writes the shown value again, and a draw callback that steps a value starts from its logic
 * frame's value. At 30/60 fps where noting is inactive, this runs stepValueTowardTargetOnce directly. */
void x3_stepValueTowardTarget(SteppedValue *stepped) {
    s16 before;

    if (!x3_StepShownNoting()) {
        stepValueTowardTargetOnce(stepped);
        return;
    }
    if (x3_StepDrawRun) {
        x3_StepShownAgain(&stepped->level);
        return;
    }
    x3_StepShownLogical(&stepped->level);
    before = stepped->level;
    stepValueTowardTargetOnce(stepped);
    x3_StepShownMoved(&stepped->level, X3_STEP_SHOWN_SHORT, &before);
}

/* gMenuTransitionFlag is the flag that says the final packet callback slots 7 and 10 of gRenderStateBlock are
 * exchanged. */
extern s8 x3_gMenuTransitionFlag;

/* The two final packet callback slots (7 and 10, +0x38 and +0x44 of the render state block) that the swap flag exchanges. */
#define SWAP_SLOT_A 7
#define SWAP_SLOT_B X3_RENDER_HOOK_GAME_LOOP

static void menuTransitionSlotsSwap(void) {
    XglRenderFadeCallback savedSlotA = x3_gRenderStateBlock.finalPacketCallbacks[SWAP_SLOT_A];

    x3_gRenderStateBlock.finalPacketCallbacks[SWAP_SLOT_A] = x3_gRenderStateBlock.finalPacketCallbacks[SWAP_SLOT_B];
    x3_gRenderStateBlock.finalPacketCallbacks[SWAP_SLOT_B] = savedSlotA;
}

typedef struct ScratchpadPacket {
    unsigned char packet[8];
} ScratchpadPacket;

extern const unsigned char x3_gSwapCommandTemplate[];

/* kept: the one-byte struct store keeps the flag in its own alias set (a plain store of 1 schedules differently). */
typedef struct SwapFlag {
    s8 isSwapped;
} SwapFlag;

/* Begins a menu transition: sends screen command 0x0A with the argument, then exchanges the two callback slots and sets
 * the flag. Does nothing while the flag is already set. */
void x3_menuTransitionBegin(s32 argument) {
    ScratchpadPacket command = *(ScratchpadPacket *)x3_gSwapCommandTemplate;
    SwapFlag swapped;

    if (!x3_gMenuTransitionFlag) {
        *(s32 *)command.packet = argument;
        x3_filterCrossFadeStart((const s32 *)&command);
        swapped.isSwapped = 1;
        *(SwapFlag *)&x3_gMenuTransitionFlag = swapped;
        menuTransitionSlotsSwap();
    }
}

/* Ends the menu transition: if the flag is set, clears it and exchanges the two callback slots back. */
void x3_menuTransitionEnd(void) {

    if (x3_gMenuTransitionFlag != 0) {
        x3_gMenuTransitionFlag = 0;
        menuTransitionSlotsSwap();
    }
}

extern char *x3_gFontEscapeBuffer;

/* Points gFontEscapeBuffer and gFontNumberBuffer at the scratchpad (its offsets 0 and 0x100), then resets the
 * buffer cursor, the scene, the new-game state and the memory-card options. Called from control_entry.c. */
void x3_systemStateInit(void) {
    x3_gFontEscapeBuffer = (char *)x3_memScratchpadAt(0);
    x3_gFontNumberBuffer = (char *)x3_memScratchpadAt(0x100);
    x3_systemMessageTableDisable();
    x3_sceneReset();
    x3_newGameStateReset();
    x3_xglMcOptionsReset();
    /* PORT: the options are the program's settings. */
    x3_xglMcOptionsApply();
}

/* The screen drawer slot: slot X3_RENDER_HOOK_GAME_LOOP of the final packet callbacks (the original named it
 * gGameLoopCallbacks). */
#define gGameLoopCallback (x3_gRenderStateBlock.finalPacketCallbacks[X3_RENDER_HOOK_GAME_LOOP])

void x3_completionFlagsReset(void);
void x3_menuDrawListRun(XglPacket *packet);
extern u32 x3_gMenuPulseCounter;

/* Resets the 2D draw list of the menu screens, the menu pad status and the menu pulse counter, and installs
 * menuDrawListRun (which runs the draw list) as a render callback (slot 10 of the final packet callbacks). */
void x3_menuDrawListInit(void) {
    x3_completionFlagsReset();
    x3_padStatusMasksClear();
    x3_gMenuPulseCounter = 0;
    gGameLoopCallback = x3_menuDrawListRun;
}

float x3_xglSin(float);
extern u8 x3_gMenuPulseFast;
extern u8 x3_gMenuPulseMid;
extern u8 x3_gMenuPulseSlow;
void x3_pxySetFieldMode(s32 enabled);
void x3_VibrationEngine(void);

/* One menu pulse step: the 16-bit counter moves on, and the three pulse bytes follow sine waves of 64, 128 and
 * 256 steps, each mapped to 0..128. MENU_PULSE_WAVE takes the counter mask and the angle scale of its wave. */
#define MENU_PULSE_WAVE(mask, scale) ((int)(x3_xglSin((x3_gMenuPulseCounter & (mask)) * 3.14159265f * (scale)) * 64.0f) + 64)

#define MENU_PULSE_ADVANCE()                                                                                           \
    x3_gMenuPulseCounter = (x3_gMenuPulseCounter + 1) & 0xFFFF;                                                              \
    x3_gMenuPulseFast = MENU_PULSE_WAVE(0x3F, 0.03125f);                                                                  \
    x3_gMenuPulseMid = MENU_PULSE_WAVE(0x7F, 0.015625f);                                                                  \
    x3_gMenuPulseSlow = MENU_PULSE_WAVE(0xFF, 0.0078125f)

/* PORT: deferred post-sleep menu step (vibration, pad group sample, pulse advance) when a 60 Hz menu
 * loop advances by pieces (zstep_active). It runs at the start of the next logic frame, once the last
 * draw run's frame boundary has run x3_xglPadRead for that logic frame. */
static int sMenuPostStepPending = 0;

/* PORT: one menu pulse step with shown-value tracking while a step loop is active. */
static void menuPulseAdvanceStep(void) {
    if (!x3_StepShownNoting()) {
        MENU_PULSE_ADVANCE();
        return;
    }
    if (x3_StepDrawRun) {
        return;
    }
    {
        u8 fastBefore = x3_gMenuPulseFast;
        u8 midBefore = x3_gMenuPulseMid;
        u8 slowBefore = x3_gMenuPulseSlow;

        MENU_PULSE_ADVANCE();
        x3_StepShownMoved(&x3_gMenuPulseFast, X3_STEP_SHOWN_BYTE, &fastBefore);
        x3_StepShownMoved(&x3_gMenuPulseMid, X3_STEP_SHOWN_BYTE, &midBefore);
        x3_StepShownMoved(&x3_gMenuPulseSlow, X3_STEP_SHOWN_BYTE, &slowBefore);
    }
}

/* Menu frame step: starts the header scan, sleeps, runs the vibration engine, updates the menu pad, then one pulse
 * step. */
void x3_menuFrameStep(void) {
    sMenuPostStepPending = 0;
    x3_pxySetFieldMode(1);
    x3_xglSleep();
    x3_VibrationEngine();
    x3_padStatusSampleGroups();
    MENU_PULSE_ADVANCE();
}

/* PORT: begins a frame of a 60 Hz menu loop that advances by pieces (main/step_loop.h). */
int x3_menuStepLoopFrameBegin(void) {
    if (!x3_StepLoopFrameBegin()) {
        return 0;
    }
    if (sMenuPostStepPending) {
        sMenuPostStepPending = 0;
        x3_VibrationEngine();
        x3_padStatusSampleGroups();
        menuPulseAdvanceStep();
    }
    return 1;
}

/* PORT: a draw run of a 60 Hz menu loop whose picture is its queued menu draw callback. */
void x3_menuStepLoopDrawRun(CompletionCallback draw) {
    x3_StepLoopDrawRunBegin();
    if (draw != 0) {
        x3_menuDrawListAdd(draw);
    }
    x3_StepLoopDrawRunEnd();
}

/* PORT: ends a logic frame of a 60 Hz menu loop (replaces x3_menuFrameStep on non-exit frames). */
void x3_menuStepLoopFrameEnd(void) {
    x3_pxySetFieldMode(1);
    x3_StepLoopShownForPicture();
    x3_StepLoopFrameEnd();
    if (!zstep_active()) {
        sMenuPostStepPending = 0;
        x3_VibrationEngine();
        x3_padStatusSampleGroups();
        MENU_PULSE_ADVANCE();
    } else {
        sMenuPostStepPending = 1;
    }
}

/* PORT: leaves a 60 Hz menu step loop, clearing any deferred post-step and restoring shown values. */
void x3_menuStepLoopLeave(void) {
    sMenuPostStepPending = 0;
    x3_StepLoopLeave();
}

/* Returns the menu pad status record gPadStatus (see include/main/padStatus.h). */
MenuPadStatus *x3_menuPadStatusGet(void) {
    return &gPadStatus;
}

/* Sets the menu pulse counter gMenuPulseCounter; the three pulse bytes are waves of it. */
void x3_menuPulseCounterSet(s32 newStatusBits) {
    x3_gMenuPulseCounter = newStatusBits;
}

/* One menu pulse step without the pad update (same statements as menuFrameStep after padStatusSampleGroups). */
void x3_menuPulseAdvance(void) {
    menuPulseAdvanceStep();
}

/* Returns the menu pulse counter gMenuPulseCounter. */
s32 x3_menuPulseCounterGet(void) {
    return x3_gMenuPulseCounter;
}

/* Returns pulse byte 0 (gMenuPulseFast): a 0..128 wave of the menu pulse counter with a period of 64 steps. */
u8 x3_menuPulseFastGet(void) {
    return x3_gMenuPulseFast;
}

/* Returns pulse byte 1 (gMenuPulseMid): a 0..128 wave of the menu pulse counter with a period of 128 steps. */
u8 x3_menuPulseMidGet(void) {
    return x3_gMenuPulseMid;
}

/* Returns pulse byte 2 (gMenuPulseSlow): a 0..128 wave of the menu pulse counter with a period of 256 steps. */
u8 x3_menuPulseSlowGet(void) {
    return x3_gMenuPulseSlow;
}

typedef void (*CompletionCallback)(void);

extern CompletionCallback x3_gMenuDrawList[];
extern int x3_gMenuDrawListCount;

/* kept: the one-member struct view of gMenuDrawListCount decides the emitted order of the count accesses. */
typedef struct CompletionCount {
    int queuedCallbacks;
} CompletionCount;

#define CALLBACK_COUNT (((CompletionCount *)&x3_gMenuDrawListCount)->queuedCallbacks)

/* Appends a function to the 2D draw list of the menu screens (kept null-terminated); a null argument clears the list.
 */
void x3_menuDrawListAdd(CompletionCallback completionCallback) {
    if (completionCallback) {
        x3_gMenuDrawList[CALLBACK_COUNT++] = completionCallback;
        x3_gMenuDrawList[x3_gMenuDrawListCount] = 0;
    } else {
        x3_gMenuDrawListCount = 0;
        x3_gMenuDrawList[0] = 0;
    }
}

/* PORT: 1 while the menu draw list has callbacks queued for the render step (used by xgl_render.c in draw runs). */
int x3_menuDrawListPending(void) {
    return x3_gMenuDrawList[0] != 0;
}


/* Runs the draw list functions in order until the null terminator, then clears the list and calls xglFontFlush. */
void x3_menuDrawListRun(XglPacket *packet) {
    (void)packet;
    int completionSlot = 0;

    while (x3_gMenuDrawList[completionSlot]) {
        x3_gMenuDrawList[completionSlot++]();
    }
    x3_menuDrawListAdd(0);
    x3_xglFontFlush();
}

/* Command template of menuTransitionBegin: the 8-byte packet of screen command 0x0A. */
const unsigned char x3_gSwapCommandTemplate[8] = {0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};

/* The 2D draw list of the menu screens: a fixed table of six entries, cleared at boot. */
CompletionCallback x3_gMenuDrawList[6] = {0};

/* The menu pulse counter and its wave values, the callback swap flag and the font buffers. */
u32 x3_gMenuPulseCounter = 0;
u8 x3_gMenuPulseFast = 0;
u8 x3_gMenuPulseMid = 0;
u8 x3_gMenuPulseSlow = 0;
s8 x3_gMenuTransitionFlag = 0;
char *x3_gFontEscapeBuffer = 0;
char *x3_gFontNumberBuffer = 0;
int x3_gMenuDrawListCount = 0;