#include "common.h"
#include "ov01/ov01_task.h"
#include "ov01/unit_cmd.h"
#include "main/game_camera.h"
#include "ov01/unit_fade.h"
#include "ov01/cmd_exec.h"

/* A unit has three slot actors (+0x1DC) and a part flag word per slot (+0x7A). */
#define FADE_SLOT_COUNT 3
/* slotPartFlags bit: the slot is skipped by every fade step. */
#define FADE_SLOT_SKIP 0x4000

void x2_unitFadeInStep(FadeTask *task);
void x2_unitFadeOutStep(FadeTask *task);
void x2_unitSlotFadeInStep(FadeTask *task);
void x2_unitSlotFadeOutStep(FadeTask *task);
void x2_unitFadeToStep(FadeTask *task);

/*
 * unitFadeIn: starts a fade-in of a unit. It takes a
 * fade task from ov01TaskClaim at progress 0 with step 0.1, sets the 0x10000
 * flag on the unit's motion actor (+0x1D0) and its slot actors, and records
 * the task at unit+0x1E8. Callers include unitBind.
 */
FadeTask *x2_unitFadeIn(BattleUnit *unit) {
    FadeTask *fade;
    int slotIndex;

    fade = x2_ov01TaskClaim();
    if (fade == 0) {
        return 0;
    }
    fade->payload.x2_unitFade.unit = unit;
    fade->payload.x2_unitFade.step = FADE_DEFAULT_STEP;
    fade->payload.x2_unitFade.progress = 0.0f;
    fade->update = x2_unitFadeInStep;
    fade->draw = 0;
    unit->unit->drawFlags |= ACTOR_STATE_FADING;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        if (unit->children[slotIndex] != 0) {
            unit->children[slotIndex]->drawFlags |= ACTOR_STATE_FADING;
        }
    }
    x2_statEffOn(unit);
    unit->fade = fade;
    return fade;
}

/*
 * unitFadeInStep: per-frame step of unitFadeIn's
 * task. It writes the progress as transparency to the motion actor and the
 * slot actors, and at 1.0 clears the 0x10000 flag and ends the task.
 */
void x2_unitFadeInStep(FadeTask *task) {
    BattleUnit *unit;
    struct XenoActor *slot;
    float progress;
    int slotIndex;

    unit = task->payload.x2_unitFade.unit;
    progress = task->payload.x2_unitFade.progress + task->payload.x2_unitFade.step;
    task->payload.x2_unitFade.progress = progress;
    if (progress >= 1.0f) {
        unit->unit->drawFlags &= ~ACTOR_STATE_FADING;
        for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
            if (unit->children[slotIndex] != 0 && (unit->stats->pairSecond[slotIndex] & FADE_SLOT_SKIP) == 0) {
                unit->children[slotIndex]->drawFlags &= ~ACTOR_STATE_FADING;
            }
        }
        x2_ov01TaskRelease(task);
        unit->fade = 0;
        return;
    }
    unit->unit->alpha = progress;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        slot = unit->children[slotIndex];
        if (slot != 0 && (unit->stats->pairSecond[slotIndex] & FADE_SLOT_SKIP) == 0) {
            slot->alpha = task->payload.x2_unitFade.progress;
        }
    }
}

/*
 * unitFadeOut: starts a fade-out of a unit from progress
 * 1.0 with step 0.1 and callback unitFadeOutStep; sets 0x10000 on its actors.
 */
FadeTask *x2_unitFadeOut(BattleUnit *unit) {
    FadeTask *task;
    int slotIndex;

    task = x2_ov01TaskClaim();
    if (task == 0) {
        return 0;
    }
    task->payload.x2_unitFade.progress = 1.0f;
    task->payload.x2_unitFade.step = FADE_DEFAULT_STEP;
    task->payload.x2_unitFade.unit = unit;
    task->update = x2_unitFadeOutStep;
    task->draw = 0;
    unit->unit->drawFlags |= ACTOR_STATE_FADING;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        if (unit->children[slotIndex] != 0) {
            unit->children[slotIndex]->drawFlags |= ACTOR_STATE_FADING;
        }
    }
    x2_statEffOff(unit);
    unit->fade = task;
    return task;
}

/*
 * unitFadeOutStep: per-frame step of unitFadeOut's
 * task. At 0.0 it sets transparency 0 on the motion actor and slot actors and
 * ends the task.
 */
void x2_unitFadeOutStep(FadeTask *task) {
    BattleUnit *unit;
    struct XenoActor *slot;
    float progress;
    int slotIndex;

    unit = task->payload.x2_unitFade.unit;
    progress = task->payload.x2_unitFade.progress - task->payload.x2_unitFade.step;
    task->payload.x2_unitFade.progress = progress;
    if (progress <= 0.0f) {
        unit->unit->alpha = 0.0f;
        for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
            slot = unit->children[slotIndex];
            if (slot != 0) {
                slot->alpha = 0.0f;
            }
        }
        x2_ov01TaskRelease(task);
        unit->fade = 0;
        return;
    }
    unit->unit->alpha = progress;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        slot = unit->children[slotIndex];
        if (slot != 0) {
            slot->alpha = task->payload.x2_unitFade.progress;
        }
    }
}

/*
 * unitSlotFadeIn: fades in the actor in slot `index`
 * (unit+0x1DC + 4*index) with the FadeTask callback unitSlotFadeInStep.
 * It clears bit 0x4 and sets 0x10000 on that actor.
 */
FadeTask *x2_unitSlotFadeIn(BattleUnit *unit, int index) {
    struct XenoActor *actor = unit->children[index];
    FadeTask *task;

    if (actor == 0) {
        return 0;
    }
    task = x2_ov01TaskClaim();
    if (task != 0) {
        task->payload.slotFade.actor = actor;
        task->payload.slotFade.step = FADE_DEFAULT_STEP;
        task->payload.slotFade.progress = 0.0f;
        task->update = x2_unitSlotFadeInStep;
        task->draw = 0;
        actor->drawFlags |= ACTOR_STATE_FADING;
        actor->drawFlags &= ~ACTOR_STATE_HIDDEN;
    }
    return task;
}

/*
 * unitSlotFadeInStep: the step of unitSlotFadeIn's
 * task. Progress rises by step; at 1.0 the actor's 0x10000 flag is cleared
 * and the task ends.
 */
void x2_unitSlotFadeInStep(FadeTask *task) {
    struct XenoActor *actor;
    float progress;

    actor = task->payload.slotFade.actor;
    progress = task->payload.slotFade.progress + task->payload.slotFade.step;
    task->payload.slotFade.progress = progress;
    if (progress >= 1.0f) {
        actor->drawFlags &= ~ACTOR_STATE_FADING;
        x2_ov01TaskRelease(task);
        return;
    }
    actor->alpha = progress;
}

/*
 * unitSlotFadeOut: fades out the actor in slot
 * `index` from progress 1.0 with the callback unitSlotFadeOutStep. Sets 0x10000.
 */
FadeTask *x2_unitSlotFadeOut(BattleUnit *unit, int index) {
    struct XenoActor *actor = unit->children[index];
    FadeTask *fade;

    if (actor == 0) {
        return 0;
    }
    fade = x2_ov01TaskClaim();
    if (fade == 0) {
        return 0;
    }
    fade->payload.slotFade.step = FADE_DEFAULT_STEP;
    fade->payload.slotFade.progress = 1.0f;
    fade->payload.slotFade.actor = actor;
    fade->update = x2_unitSlotFadeOutStep;
    actor->drawFlags |= ACTOR_STATE_FADING;
    fade->draw = 0;
    return fade;
}

/*
 * unitSlotFadeOutStep: the step of unitSlotFadeOut's
 * task. Progress falls by step; at 0.0 the actor becomes transparent, bit
 * 0x4 is set (the actor is hidden), and the task ends.
 */
void x2_unitSlotFadeOutStep(FadeTask *task) {
    struct XenoActor *actor;
    float progress;

    actor = task->payload.slotFade.actor;
    progress = task->payload.slotFade.progress - task->payload.slotFade.step;
    task->payload.slotFade.progress = progress;
    if (progress <= 0.0f) {
        actor->alpha = 0.0f;
        actor->drawFlags |= ACTOR_STATE_HIDDEN;
        x2_ov01TaskRelease(task);
        return;
    }
    actor->alpha = progress;
}

/*
 * unitFadeTo: fades a unit to targetPercent over `frames`
 * steps with the callback unitFadeToStep.
 */
FadeTask *x2_unitFadeTo(BattleUnit *unit, int frames, int targetPercent) {
    FadeTask *task;
    int slotIndex;

    task = x2_ov01TaskClaim();
    if (task == 0) {
        return 0;
    }
    task->payload.x2_unitFade.unit = unit;
    task->update = x2_unitFadeToStep;
    task->draw = 0;
    task->payload.x2_unitFade.progress = unit->unit->alpha;
    task->payload.x2_unitFade.target = (float)targetPercent / 100.0f;
    task->payload.x2_unitFade.step =
        zgs_console_div(task->payload.x2_unitFade.target - task->payload.x2_unitFade.progress, (float)frames);
    unit->unit->drawFlags |= ACTOR_STATE_FADING;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        if (unit->children[slotIndex] != 0) {
            unit->children[slotIndex]->drawFlags |= ACTOR_STATE_FADING;
        }
    }
    unit->fade = task;
    return task;
}

/*
 * unitFadeToStep: the per-frame step of
 * unitFadeTo's task. It advances progress by step, writes it to the
 * motion actor and the slot actors that do not carry the 0x4000 part flag,
 * and ends the task once the remaining distance is below |step|.
 */
void x2_unitFadeToStep(FadeTask *task) {
    BattleUnit *unit;
    struct XenoActor *slot;
    float progress;
    float remaining;
    int slotIndex;

    unit = task->payload.x2_unitFade.unit;
    progress = task->payload.x2_unitFade.progress + task->payload.x2_unitFade.step;
    remaining = task->payload.x2_unitFade.target - progress;
    task->payload.x2_unitFade.progress = progress;
    if (remaining < 0.0f) {
        remaining = -remaining;
    }
    if (remaining < (task->payload.x2_unitFade.step < 0.0f ? -task->payload.x2_unitFade.step : task->payload.x2_unitFade.step)) {
        x2_ov01TaskRelease(task);
        unit->fade = 0;
        return;
    }
    unit->unit->alpha = task->payload.x2_unitFade.progress;
    for (slotIndex = 0; slotIndex < FADE_SLOT_COUNT; slotIndex++) {
        slot = unit->children[slotIndex];
        if (slot != 0 && (unit->stats->pairSecond[slotIndex] & FADE_SLOT_SKIP) == 0) {
            slot->alpha = task->payload.x2_unitFade.progress;
        }
    }
}
