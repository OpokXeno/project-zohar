/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_PADSTATUS_H
#define INCLUDE_MAIN_PADSTATUS_H

#include "shared.h"

typedef void (*CompletionCallback)(void);

/* Menu pad status at gPadStatusMasks (not a header): the pad masks of the frame (+0x00 held, +0x02 pressed, +0x04
 * repeated, +0x06 pressed in the previous frame) and the two group words at +0x08 and +0x0A. */
typedef struct MenuPadStatus {
    unsigned short held;
    unsigned short pressed;
    unsigned short repeated;
    unsigned short previousPressed;
    unsigned short stickPressed;
    unsigned short stickRepeated;
} MenuPadStatus;

/* A 16-bit level that steps toward a target level. */
typedef struct SteppedValue {
    s16 level;
    s16 targetLevel;
} SteppedValue;

/* The scratchpad text buffer numbers and formatted texts are written to. */
extern char *x3_gFontNumberBuffer;

/* The menu pulse bytes: fast and middle sine waves of the menu pulse counter. */
u8 x3_menuPulseFastGet(void);
u8 x3_menuPulseMidGet(void);

/* Returns the menu pad status of the frame. */
MenuPadStatus *x3_menuPadStatusGet(void);

/* Appends a function to the 2D draw list of the menu screens (null-terminated); a null argument clears the list. */
void x3_menuDrawListAdd(CompletionCallback completionCallback);
/* PORT: 1 while the menu draw list has callbacks queued for the render step (used by xgl_render.c in draw runs). */
int x3_menuDrawListPending(void);

/* Sets the level and the target level of stepped. */
void x3_setSteppedValue(SteppedValue *stepped, s16 currentLevel, s16 targetLevel);
/* Sets the target level of stepped. */
void x3_setSteppedTarget(SteppedValue *stepped, s16 targetLevel);
/* Moves the level one step toward the target level per frame and stops on it. */
void x3_stepValueTowardTarget(SteppedValue *stepped);

/* Resets the menu draw list, the menu pad status and the menu pulse counter. */
void x3_menuDrawListInit(void);
/* Clears / sets bits of the low and high status masks the pad status is filtered with. */
void x3_clearStatusBits(s32 clearLowBits, s32 clearHighBits);
void x3_setStatusBits(s32 setLowBits, s32 setHighBits);
/* 1 when only PAD_CIRCLE / only PAD_CROSS is pressed this frame and nothing was pressed the frame before. */
s32 x3_menuPadConfirmPressed(void);
s32 x3_menuPadCancelPressed(void);
/* 1 when L1, R1 and SELECT are held and START is pressed (the soft reset). */
s32 x3_menuPadSoftReset(void);
/* Begins a menu transition: sends screen command 0x0A with argument and exchanges the final packet callback slots 7 and
   10; menuTransitionEnd ends it. */
void x3_menuTransitionBegin(s32 argument);
void x3_menuTransitionEnd(void);
/* The menu frame step: pad update and one menu pulse step. */
void x3_menuFrameStep(void);
/* PORT: 60 Hz menu step-loop helpers (main/step_loop.h): advance menus by pieces at 120+ fps while staying
 * bit-identical to x3_menuFrameStep at 30/60 fps. */
int x3_menuStepLoopFrameBegin(void);
void x3_menuStepLoopDrawRun(CompletionCallback draw);
void x3_menuStepLoopFrameEnd(void);
void x3_menuStepLoopLeave(void);

/* Returns the menu pulse counter gMenuPulseCounter. */
s32 x3_menuPulseCounterGet(void);

#endif /* INCLUDE_MAIN_PADSTATUS_H */
