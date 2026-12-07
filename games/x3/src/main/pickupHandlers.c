#include "common.h"
#include "main/gameLoopRuntime.h"
#include "main/rg_dispmodel.h"
#include "main/gameLoop.h"
#include "main/pickupHandlers.h"
#include "main/sound_driver.h"
#include "main/m_math.h"
#include "main/messageControl.h"

#include "main/stepMove.h"
/* The pickup block at +0x150 of a map unit (kind 0x400) is block.pickup of the unit, its actor the unit's actor. The
 * yaw the handlers copy is the y of the actor's rotation and the height offset the y of its position. */

/* Bit 0x40 of RgDispModel.modelFlags: the request that the arming handlers and pickupArmWake test and clear. */
#define RG_DISP_MODEL_RESET_REQUEST 0x40

s32 x3_sbEventMessagePost(s32, s32, s32);
f32 x3_standingHeightGet(XenoActor *actor);
s32 x3_mapUnitFollowGround(RgDispModel *slot, f32 targetY);

/* Collects the item (plays nothing): adds quantity to the inventory count of itemNumber, sets the bit of itemKey in the
 * pickup bitmap so the item never appears again, shows the notice (moneyNotice builds the amount text of money,
 * category 10, otherwise itemNotice builds name and count), posts event 2 with the key of the unit and starts sound 12. */
void x3_pickupCollect(RgDispModel *model) {
    PickupKindBlock *modelBlock;
    s32 itemCount;

    modelBlock = &model->block.pickup;
    itemCount = x3_itemCountGet(modelBlock->category, modelBlock->itemNumber);
    x3_itemCountSet(modelBlock->category, modelBlock->itemNumber, itemCount + modelBlock->quantity);
    x3_bitmapSecondSetBit(modelBlock->itemKey, 1);
    if (modelBlock->category == 10) {
        x3_moneyNotice(modelBlock->labelText, modelBlock->quantity);
    } else {
        x3_itemNotice(modelBlock->labelText, modelBlock->itemName, modelBlock->quantity);
    }
    x3_sbEventMessagePost(2, model->lookupKey, modelBlock->itemKey);
    x3_seVoiceStartDefault(12);
}

/* Copies the yaw of the active camera (travel rotation y of the camera of the game loop block, the same word as
 * gRgSceneRoot[0] +0xA4) into the yaw of the actor, so the pickup always shows the same side to the camera. */
void x3_pickupCopyCameraYaw(RgDispModel *model) {
    f32 sceneValue;

    sceneValue = GAME_LOOP_BLOCK->camera->travel.rotation.y;
    model->actor->rotation.y = sceneValue;
}

/* Mode 0 handler: the item lies in the field. Copies the camera yaw, follows the ground height and collects the item
 * when the player comes within reach (3D distance). */
void x3_pickupUpdateLying(RgDispModel *model) {
    RgDispModel *reference;
    XenoActor *actor;

    actor = model->actor;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actor)) != 0) {
        x3_mapUnitSetPosition(model, (AlignedVector4 *)&actor->position);
    }
    if (!(model->halfScale0 < x3_MMathCalcDist(&reference->position, &model->position))) {
        x3_pickupCollect(model);
        x3_mapUnitRelease(model);
    }
}

/* Mode 1 handler (item in a treasure box, dormant): when the wake flag 0x40 is set it computes the lift (0.08 * scale),
 * clears bits 0x48, installs pickupUpdateFloat and starts the 75-frame counter. */
void x3_pickupArmFloat(RgDispModel *model) {
    s32 modelBits;
    PickupKindBlock *modelBlock;

    modelBits = model->modelFlags;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        modelBlock = &model->block.pickup;
        modelBlock->liftStep = modelBlock->scale * 0.08f;
        model->modelFlags = modelBits & ~0x48;
        model->update = x3_pickupUpdateFloat;
        modelBlock->frameCounter = 75;
    }
}

/* Mode 1, awake: counts the frame counter down, below 56 the height offset grows by the lift, which shrinks by a factor
 * of 0.9 (the item floats up), the item is collected at 48, fades over 9 frames at 10 and the unit is released below 0.
 */
void x3_pickupUpdateFloat(RgDispModel *model) {
    PickupKindBlock *modelBlock;
    XenoActor *actor;

    modelBlock = &model->block.pickup;
    actor = model->actor;
    modelBlock->frameCounter--;
    x3_pickupCopyCameraYaw(model);
    if (modelBlock->frameCounter < 56) {
        actor->position.y += modelBlock->liftStep;
        modelBlock->liftStep = modelBlock->liftStep * 0.9f;
        if (modelBlock->frameCounter == 48) {
            x3_pickupCollect(model);
        }
        if (modelBlock->frameCounter == 10) {
            x3_mapUnitFadeStart(model, 9, 0.0f);
        }
        if (modelBlock->frameCounter < 0) {
            x3_mapUnitRelease(model);
        }
    }
}

/* Mode 2 handler (item hidden in a crate, dormant): when the wake flag 0x40 is set the item rises by 0.2 * scale, gets
 * a bounce velocity of 0.27 * scale and damping 0.5, and pickupUpdateBounce takes over with a counter of 5. */
void x3_pickupArmBounce(RgDispModel *model) {
    PickupKindBlock *modelBlock;
    s32 modelBits;
    f32 liftStep;
    f32 scaled;

    modelBits = model->modelFlags;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        modelBlock = &model->block.pickup;
        liftStep = modelBlock->scale * 0.2f;
        model->modelFlags = (modelBits & ~0x48) | 0x11000;
        model->update = x3_pickupUpdateBounce;
        model->position.y += liftStep;
        model->actor->position.y += liftStep;
        modelBlock->frameCounter = 5;
        scaled = modelBlock->scale * 0.27f;
        model->unk_130 = 0.5f;
        model->bounceVelocity = scaled;
    }
}

/* Mode 2, awake: counts the frame counter down, once 0 it collects the item when the player is within reach in the
 * horizontal plane and the item lies between 0.5 * scale below and 2 * scale above the player. */
void x3_pickupUpdateBounce(RgDispModel *model) {
    f32 dy;
    f32 scale;
    XenoActor *actor;
    s32 cooldownFrames;
    PickupKindBlock *proximityBlock;
    RgDispModel *reference;

    proximityBlock = &model->block.pickup;
    actor = model->actor;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actor)) != 0) {
        x3_mapUnitSetPosition(model, (AlignedVector4 *)&actor->position);
    }
    cooldownFrames = proximityBlock->frameCounter;
    if (cooldownFrames != 0) {
        proximityBlock->frameCounter = cooldownFrames - 1;
    } else if (!(model->halfScale0 < x3_MMathCalcDistXZ(&reference->position, &model->position))) {
        scale = proximityBlock->scale;
        dy = model->position.y - reference->position.y;
        if ((!(dy < (scale * (-0.5f)))) && (!((2.0f * scale) < dy))) {
            x3_pickupCollect(model);
            x3_mapUnitRelease(model);
        }
    }
}

/* Mode 3 handler (dormant until woken): when the wake flag 0x40 is set it clears bits 0x48 and installs
 * pickupUpdateLyingWoken. */
void x3_pickupArmWake(RgDispModel *model) {
    s32 modelBits;
    s32 remainingBits;

    modelBits = model->modelFlags;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        remainingBits = modelBits & ~0x48;
        model->modelFlags = remainingBits;
        model->update = x3_pickupUpdateLyingWoken;
    }
}

/* Mode 3, woken: the same body as pickupUpdateLying. */
void x3_pickupUpdateLyingWoken(RgDispModel *model) {
    RgDispModel *reference;
    XenoActor *actor;

    actor = model->actor;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actor)) != 0) {
        x3_mapUnitSetPosition(model, (AlignedVector4 *)&actor->position);
    }
    if (!(model->halfScale0 < x3_MMathCalcDist(&reference->position, &model->position))) {
        x3_pickupCollect(model);
        x3_mapUnitRelease(model);
    }
}
