/*
 * Battle step chain (the continuation set by ov01StepSetNext): ov01StepBattle ->
 * ov01StepStartFadeOut -> ov01StepAwaitObjectsIdle -> ov01StepBeginFinish -> ov01StepFinish.
 */
#include "common.h"
#include "ov01/tgt_select.h"
#include "ov01/choice_menu.h"
#include "ov01/scene.h"
#include "ov01/scene_finish.h"
#include "ov01/menu.h"
#include "ov01/ov01_slot.h"
#include "ov01/entry_first_init.h"
#include "main/game_data.h"
#include "main/msg_state.h"

extern int x2_ov01SceneDone;
void x2_ov01StepStartFadeOut(struct SaveStack *context);

#define FRAMES_PER_SECOND 30

/* First battle step: runs the target selection until it is done, then hides the cursor and moves on to
 * ov01StepStartFadeOut. Under a time limit it shows the remaining time and counts it down by one frame. */
void x2_ov01StepBattle(struct SaveStack *context) {
    int rate; /* the divisor sits in a register before the test, as in the original */

    if (x2_tgtSelectStep() != 0) {
        x2_menuBoostDispOff();
        x2_ov01StepSetNext(context, x2_ov01StepStartFadeOut);
    }
    rate = FRAMES_PER_SECOND;
    if (x2_cfEventGet() & CF_EVENT_TIME_LIMIT) {
        x2_msgPanelSetTimecode(0, 0, x2_gameWork.panelValue / rate, x2_gameWork.panelValue % rate);
        if (x2_gameWork.panelValue > 0) {
            x2_gameWork.panelValue--;
        }
    }
}

void x2_ov01StepAwaitObjectsIdle(struct SaveStack *context);
void x2_ov01StepBeginFinish(struct SaveStack *context);
void x2_ov01StepFinish(struct SaveStack *context);

/* Battle step: waits until battleAfter reports the battle over, then opens a
 * panel object (fadeOut) and moves on to ov01StepAwaitObjectsIdle. */
void x2_ov01StepStartFadeOut(struct SaveStack *context) {
    if (x2_battleAfter() == 0) {
        return;
    }
    x2_cfEventGet();
    x2_fadeOut(4, 2);
    x2_ov01StepSetNext(context, x2_ov01StepAwaitObjectsIdle);
}

/* Battle step: waits while the object list of entry_first_init.c is busy (fadeEndChk is
 * 1 when screenFadeTask is empty), then clears the scene (ov01SceneRelease). */
void x2_ov01StepAwaitObjectsIdle(struct SaveStack *context) {
    if (x2_fadeEndChk() == 0) {
        return;
    }
    x2_ov01SceneRelease();
    x2_ov01StepSetNext(context, x2_ov01StepBeginFinish);
}

void x2_ov01StepBeginFinish(struct SaveStack *context) {
    x2_ov01StepSetNext(context, x2_ov01StepFinish);
}

/* Last step of the scene: releases its entry and sets ov01SceneDone, the scene
 * done flag that the frame loop (ov01SceneIsDone) polls. */
void x2_ov01StepFinish(struct SaveStack *context) {
    x2_ov01CallbackSlotRelease(context);
    x2_ov01SceneDone = 1;
}
