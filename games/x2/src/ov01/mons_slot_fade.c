#include "common.h"
#include "ov01/ov01_task.h"
#include "ov01/mons_slot_run.h"
#include "main/game_camera.h"
#include "ov01/unit_cmd.h"
#include "shared.h"

void x2_monsSlotFadeInStep(FadeTask *task);
void x2_monsSlotFadeOutStep(FadeTask *task);

/*
 * monsSlotFadeInStart: starts a fade-in of the owner's actor. It takes a FadeTask
 * at progress 0 with step 0.1, sets the 0x10000 flag on the actor, and
 * stores the task in owner->fadeActive. It returns the task, or 0 when none was free.
 */
FadeTask *x2_monsSlotFadeInStart(MonsSlot *owner) {
    FadeTask *task = x2_ov01TaskClaim();

    if (task != 0) {
        task->payload.monsFade.owner = owner;
        task->payload.monsFade.step = FADE_DEFAULT_STEP;
        task->payload.monsFade.progress = 0.0f;
        task->update = x2_monsSlotFadeInStep;
        task->draw = 0;
        owner->fadeActive = task;
        owner->actor->drawFlags |= ACTOR_STATE_FADING;
    }
    return task;
}

/*
 * monsSlotFadeInStep: the per-frame step of the fade-in
 * task. At 1.0 it clears the actor's 0x10000 flag, ends the task and clears
 * fadeActive; below 1.0 it writes the progress to the actor's alpha.
 */
void x2_monsSlotFadeInStep(FadeTask *task) {
    MonsSlot *owner;
    struct XenoActor *target;
    f32 progress;

    owner = task->payload.monsFade.owner;
    progress = task->payload.monsFade.progress + task->payload.monsFade.step;
    task->payload.monsFade.progress = progress;
    if (progress >= 1.0f) {
        target = owner->actor;
        target->drawFlags &= ~ACTOR_STATE_FADING;
        x2_ov01TaskRelease(task);
        owner->fadeActive = 0;
        return;
    }
    owner->actor->alpha = progress;
}

/*
 * monsSlotFadeOutStart: starts a fade-out of the owner's
 * actor from progress 1.0 with step 0.1, with the callback monsSlotFadeOutStep,
 * and sets the 0x10000 flag on the actor.
 */
FadeTask *x2_monsSlotFadeOutStart(MonsSlot *owner) {
    FadeTask *task = x2_ov01TaskClaim();

    if (task != 0) {
        task->payload.monsFade.progress = 1.0f;
        task->payload.monsFade.step = FADE_DEFAULT_STEP;
        task->payload.monsFade.owner = owner;
        task->update = x2_monsSlotFadeOutStep;
        task->draw = 0;
        owner->fadeActive = task;
        owner->actor->drawFlags |= ACTOR_STATE_FADING;
    }
    return task;
}

/*
 * monsSlotFadeOutStep: the per-frame step of the fade-out
 * task. At 0.0 it sets the actor's alpha to 0, ends the task and
 * clears fadeActive; the 0x10000 flag stays set.
 */
void x2_monsSlotFadeOutStep(FadeTask *task) {
    MonsSlot *owner;
    f32 progress;

    owner = task->payload.monsFade.owner;
    progress = task->payload.monsFade.progress - task->payload.monsFade.step;
    task->payload.monsFade.progress = progress;
    if (progress <= 0.0f) {
        owner->actor->alpha = 0.0f;
        x2_ov01TaskRelease(task);
        owner->fadeActive = 0;
        return;
    }
    owner->actor->alpha = progress;
}
