#include "common.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/sound_driver.h"
#include "shared.h"
#include "main/mapProbeTransform.h"
#include "main/rg_dispmodel.h"
#include "main/gameLoop.h"
#include "main/trap.h"
#include "main/sefEffectRuntime.h"
#include "main/m_math.h"

#include "main/mapUnitHelpers.h"
/* A trap is a map unit of kind 0x10000: its block is block.trap, its actor a flat cylinder that is not drawn, and its
 * handler the update member of the unit. The actor's collision object is the one of the unit's actor. */

struct SefEffectObject;

s32 x3_mapUnitNextKey(void);
XenoActor *x3_XenoActorAlloc(void);
/* The address of the part of the resident file. The owner of the function returns it as a number on the console. */
void *x3_residentFilePartGet(s32 index);
s32 x3_actorModelLocate(XenoActor *model, void *payloadBlock);
void x3_trapStageStart(RgDispModel *slot);
void x3_trapBindGround(RgDispModel *slot, s32 layerId);
RgDispModel *x3_RgDispModelAlloc(s32 id);

/* Creates a trap (kind 0x10000) with a flat cylinder actor (radius 0.5 * unit scale, height 0.15, hidden) at the
 * request position: reach 3.2 * the unit scale of the game loop block, start delay from the request, first stage
 * trapStageStart, bound to the ground mesh of the player, the trap count of the game loop block increases. */
s32 x3_trapCreate(TrapRequest *request) {
    RgDispModel *slot;
    XenoActor *model;
    s32 slotId;

    slotId = x3_mapUnitNextKey();
    slot = x3_RgDispModelAlloc(slotId);
    if (slot == 0) {
        return 0;
    }
    {
        TrapKindBlock *state = &slot->block.trap;
        slot->spawnKind = 0x10000;
        slot->lookupKey = slotId;
        slot->halfScale0 = x3_gGameLoopRuntimeStorage.scale16C * 3.2f;
        slot->update = x3_trapStageStart;
        state->startDelay = request->startDelay;
        state->effectObject = 0;
        model = x3_XenoActorAlloc();
        slot->actor = model;
        if (model == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        model->drawFlags |= 0xc;
        /* the extents were cleared with a store of vf0 (0, 0, 0, 1) */
        zgs_vec_store(&model->extents, zgs_vec_origin());
        model->shape = 0;
        model->extents.x = model->extents.w = x3_gGameLoopRuntimeStorage.scale16C * 0.5f;
        model->extents.y = 0.15f;
        QuadwordCopyT0(&model->position, &request->position);
        /* the rotation was cleared with a store of vf0 (0, 0, 0, 1) */
        zgs_vec_store(&model->rotation, zgs_vec_origin());
        /* the scale (scale, scale, scale, 1.0): the original broadcast the scalar through the coprocessor
         *   mfc1 $8, value / qmtc2 $8, $vf1 / vaddx.xyz $vf2, $vf0, $vf1x / vmove.w $vf2, $vf0 / sqc2 $vf2, 0(destination) */
        MapUnitSetUniform(&model->scale, x3_gGameLoopRuntimeStorage.scale16C);
        x3_actorModelLocate(model, x3_residentFilePartGet(0x16));
        x3_trapBindGround(slot, request->groundId);
        x3_gGameLoopRuntimeStorage.trapCount++;
        return 1;
    }
}

/* Ground binder of kind 0x10000 (traps, bits 0x102, class 3): stores the ground mesh id in the unit and restarts the
 * collision object of the actor with it. */
void x3_trapBindGround(RgDispModel *slot, s32 layerId) {
    f32 baseScale;
    MapRecordGroup *collisionBlock;
    s32 storedLayerId;
    XenoActor *model;

    storedLayerId = layerId;
    slot->id = storedLayerId;
    model = slot->actor;
    if (model != 0) {
        x3_mapCollisionObjectInit(model->collision);
        model->collision->bits = 0x102;
        model->collision->wallClass = 3;
        collisionBlock = x3_mapRecordGroupFind(0x100, slot->id);
        baseScale = model->extents.x;
        model->collision->radius = baseScale;
        model->collision->block = collisionBlock;
    }
}

RgDispModel *x3_RgDispModelNextByKind(s32 kind, RgDispModel *previous);
void x3_trapStageStun(RgDispModel *self);

/* Native clearTrap: counts the traps whose update is trapStageStun, flagging each with 0x100000 so it cuts its timer to
 * 30 frames and stuns nobody more. */
s32 x3_trapClearAll(void) {
    RgDispModel *model;
    s32 count;

    count = 0;
    model = 0;
    while ((model = x3_RgDispModelNextByKind(0x10000, model)) != 0) {
        if (model->update == x3_trapStageStun) {
            model->modelFlags |= 0x100000;
            count++;
        }
    }
    return count;
}

struct SefEffectObject *x3_mapUnitEffectSpawn(u32 id, Vector4 *position);

void x3_trapStageFuse(RgDispModel *self);

/* Stage 1 of a trap: counts the start delay down, at 0 the trap can be struck (flag 0x200000), is shown, plays sound
 * 0x12, starts effects 0x10064027 and 0x1006402C and installs trapStageFuse. */
void x3_trapStageStart(RgDispModel *self) {
    TrapKindBlock *progress = &self->block.trap;

    if (--progress->startDelay > 0) {
        return;
    }
    self->modelFlags |= 0x200000;
    self->actor->drawFlags &= ~4;
    self->update = x3_trapStageFuse;
    x3_seVoiceStartDefault(0x12);
    x3_mapUnitEffectSpawn(0x10064027, (Vector4 *)&self->position);
    progress->effectObject = x3_mapUnitEffectSpawn(0x1006402C, (Vector4 *)&self->position);
}

void x3_sefHandleSetPosition(struct SefEffectObject *effect, const void *position);

void x3_sefEffectHandleRelease(struct SefEffectObject *effectObject);

void x3_breakableVibrationSet(int a0);

/* Stage 2 of a trap: probes the ground under it each frame, on a strike or shootTrap (flag 0x20) the fuse counts down
 * and at 0 the explosion effect 0x10064028 and sound 0x13 start, the trigger radius grows to four times
 * gEffectScaleConstant[0], the timer is set to 300 frames and trapStageStun is installed. */
void x3_trapStageFuse(RgDispModel *self) {
    Vector4 probe;
    int flags;
    int newFlags;
    int hitCount;
    TrapKindBlock *progress = &self->block.trap;
    XenoActor *state = self->actor;

    /* the probe vector was cleared with a store of vf0: sqc2 vf0, 0(&probe), which is (0, 0, 0, 1) */
    zgs_vec_store(&probe, zgs_vec_origin());
    x3_floorKindMoveAlways(&probe, &probe, state->collision);
    state->position.y = x3_UnduCheck((Vector4 *)&state->position, &probe, state->collision);
    x3_sefHandleSetPosition(progress->effectObject, &state->position);
    flags = self->modelFlags;
    if (!(flags & 0x20)) {
        return;
    }
    newFlags = flags & ~0x200000;
    hitCount = progress->hitCount - 1;
    self->modelFlags = newFlags;
    progress->hitCount = hitCount;
    if (hitCount > 0) {
        return;
    }
    x3_sefEffectHandleRelease(progress->effectObject);
    progress->effectObject = x3_mapUnitEffectSpawn(0x10064028, (Vector4 *)&self->position);
    x3_seVoiceStartDefault(0x13);
    x3_breakableVibrationSet(1);
    self->update = x3_trapStageStun;
    self->actor->extents.x = GAME_LOOP_BLOCK->scale16C * 4.0f;
    self->actor->drawFlags |= 4;
    progress->timer = 300;
}



s32 x3_sbEventMessagePost(int kind, int value, int extra);

/* Stage 3 of a trap: counts the timer down, unless cut short (flag 0x400000) it stuns every character of kinds 2 and 4
 * inside the radius (effect 0x10064029, event 5) and releases the trap at 0. */
void x3_trapStageStun(RgDispModel *self) {
    TrapKindBlock *progress;
    RgDispModel *entry;
    int timer;
    int remaining;
    int oldTimer;
    int remainingTimer;

    progress = &self->block.trap;
    entry = 0;
    if (self->modelFlags & 0x100000) {
        timer = progress->timer;
        remaining = timer - 30;
        self->modelFlags = (self->modelFlags & 0xFFEFFFFF) | 0x400000;
        if (remaining > 0) {
            progress->timer = timer - remaining;
            x3_sefRunEffectFrames(progress->effectObject, (float)remaining, 10.0f);
            oldTimer = progress->timer;
        } else {
            oldTimer = timer;
        }
    } else {
        oldTimer = progress->timer;
    }
    remainingTimer = oldTimer - 1;
    progress->timer = remainingTimer;
    if (remainingTimer <= 0) {
        /* the trap count of the game loop block was reached as halfword 0xB8 of the block (+0x170) */
        x3_gGameLoopRuntimeStorage.trapCount--;
        x3_mapUnitRelease(self);
        return;
    }
    if (!(self->modelFlags & 0x400000)) {
        while ((entry = x3_RgDispModelNextByKind(6, entry)) != 0) {
            if (entry->modelFlags & 0x2000) {
                continue;
            }
            if (!(entry->modelFlags & 0x20)) {
                continue;
            }
            if (x3_MMathCalcDist((Vector4 *)&self->position, (Vector4 *)&entry->position) < self->actor->extents.x) {
                x3_characterStunStart(entry, 0);
                x3_sbEventMessagePost(5, entry->lookupKey, 0);
            }
        }
    }
}
