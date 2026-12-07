#include "common.h"
#include "main/gameLoopRuntime.h"

typedef float f32;

typedef int s32;

typedef unsigned char u8;

/* The pickup block at +0x150 of a map unit slot (kind 0x400, 0x230 bytes per slot): the item key (+0x158), category
 * (+0x160), item number (+0x164), quantity (+0x168), name text, label text (+0x174), model class and scale (+0x17C),
 * then the handler counters. */
typedef struct PickupBlock {
    unsigned char unk_00[0x08];
    s32 itemKey; /* +0x08 */
    unsigned char unk_0C[0x10 - 0x0C];
    s32 category;   /* +0x10, compared with 10 */
    s32 itemNumber; /* +0x14 */
    s32 quantity;   /* +0x18 */
    s32 itemName;   /* +0x1C */
    unsigned char unk_20[0x24 - 0x20];
    s32 labelText; /* +0x24 */
    unsigned char unk_28[0x2C - 0x28];
    f32 scale;        /* +0x2C */
    s32 frameCounter; /* +0x30 */
    f32 liftStep;     /* +0x34, scale * 0.08f */
} PickupBlock;

typedef struct RgDispActor {
    unsigned char unk_00[0x24];
    union { /* +0x24: kept as a union: alias set 0 decides the emitted reloads */
        f32 offsetY;
        s32 offsetYBits;
    };
    unsigned char unk_28[0x54 - 0x28];
    f32 sceneValue; /* +0x54, copied from the scene block */
} RgDispActor;

typedef struct RgDispModel RgDispModel;

/* One display-model slot as this TU reads it. */
struct RgDispModel {
    s32 modelBits; /* +0x00, bit 0x40 requests a table reset */
    unsigned char unk_04[0x18];
    s32 updateFnAddr; /* +0x1C, address of the per-frame update function, kept as an integer word */
    unsigned char unk_20[0x4];
    union { /* +0x24: an actor id, or the actor pointer (same word) */
        s32 actorId;
        RgDispActor *actor;
    };
    s32 itemKeyArg; /* +0x28, passed to sbEventMessagePost */
    unsigned char unk_2C[0x40 - 0x2C];
    f32 position[3]; /* +0x40 */
    unsigned char unk_4C[0x12C - 0x4C];
    f32 bounceVelocity; /* +0x12C */
    f32 bounceDamping;  /* +0x130 */
    f32 range;          /* +0x134 */
    unsigned char unk_138[0x150 - 0x138];
    PickupBlock block; /* +0x150 */
};

/* The global scene block root at gRgSceneRoot: its pointer leads to a block with a float at +0xA4. */
typedef struct RgDispScene {
    unsigned char unk_00[0xA4];
    f32 sceneValue; /* +0xA4 */
} RgDispScene;

extern RgDispScene *x3_gRgSceneRoot[];

/* Bit 0x40 of RgDispModel.modelBits: the request that the RgDispModel arming handlers and pickupArmWake test and clear.
 */
#define RG_DISP_MODEL_RESET_REQUEST 0x40

void x3_moneyNotice(s32, s32);
void x3_itemNotice(s32, s32, s32);
void x3_sbEventMessagePost(s32, s32, s32);
void x3_seVoiceStartDefault(unsigned int handle);
f32 x3_standingHeightGet(s32);
f32 x3_MMathCalcDist(void *, void *);
f32 x3_MMathCalcDistXZ(void *, void *);
s32 x3_mapUnitRelease(void *);
s32 x3_mapUnitSetPosition(void *, s32);
s32 x3_mapUnitFollowGround(void *, f32);
RgDispModel *x3_RgDispModelFindByKey(s32);
void x3_mapUnitFadeStart(RgDispModel *model, f32 value, s32 index);
void x3_pickupCollect(RgDispModel *model);
void x3_pickupCopyCameraYaw(RgDispModel *model);
void x3_pickupUpdateFloat(RgDispModel *model);
void x3_pickupUpdateBounce(RgDispModel *model);
void x3_pickupUpdateLyingWoken(RgDispModel *model);

/* Collects the item (plays nothing): adds quantity to the inventory count of itemNumber, sets the bit of itemKey in the
 * pickup bitmap so the item never appears again, shows the notice (moneyNotice builds the amount text of money,
 * category 10; otherwise itemNotice builds name and count), posts event 2 with itemKeyArg and starts sound 12. */
void x3_pickupCollect(RgDispModel *model) {
    PickupBlock *modelBlock;
    s32 itemCount;

    modelBlock = &model->block;
    itemCount = x3_itemCountGet(modelBlock->category, modelBlock->itemNumber);
    x3_itemCountSet(modelBlock->category, modelBlock->itemNumber, itemCount + modelBlock->quantity);
    x3_bitmapSecondSetBit(modelBlock->itemKey, 1);
    if (modelBlock->category == 10) {
        x3_moneyNotice(modelBlock->labelText, modelBlock->quantity);
    } else {
        x3_itemNotice(modelBlock->labelText, modelBlock->itemName, modelBlock->quantity);
    }
    x3_sbEventMessagePost(2, model->itemKeyArg, modelBlock->itemKey);
    x3_seVoiceStartDefault(12);
}

/* Copies the yaw of the active camera (gRgSceneRoot[0], +0xA4) into the yaw of the actor, so the pickup always shows
 * the same side to the camera. */
void x3_pickupCopyCameraYaw(RgDispModel *model) {
    f32 sceneValue;

    sceneValue = x3_gRgSceneRoot[0]->sceneValue;
    model->actor->sceneValue = sceneValue;
}

/* Mode 0 handler: the item lies in the field. Copies the camera yaw, follows the ground height and collects the item
 * when the player comes within reach (3D distance). */
void x3_pickupUpdateLying(RgDispModel *model) {
    RgDispModel *reference;
    s32 actorId;

    actorId = model->actorId;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actorId)) != 0) {
        x3_mapUnitSetPosition(model, actorId + 0x20);
    }
    if (!(model->range < x3_MMathCalcDist(reference->position, model->position))) {
        x3_pickupCollect(model);
        x3_mapUnitRelease(model);
    }
}

/* Mode 1 handler (item in a treasure box, dormant): when the wake flag 0x40 is set it computes the lift (0.08 * scale),
 * clears bits 0x48, installs pickupUpdateFloat and starts the 75-frame counter. */
void x3_pickupArmFloat(RgDispModel *model) {
    s32 modelBits;
    PickupBlock *modelBlock;

    modelBits = model->modelBits;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        modelBlock = &model->block;
        modelBlock->liftStep = modelBlock->scale * 0.08f;
        model->modelBits = modelBits & ~0x48;
        model->updateFnAddr = (s32)x3_pickupUpdateFloat;
        modelBlock->frameCounter = 75;
    }
}

/* Mode 1, awake: counts the frame counter down; below 56 the height offset grows by the lift, which shrinks by a factor
 * of 0.9 (the item floats up); the item is collected at 48, fades over 9 frames at 10 and the unit is released below 0.
 */
void x3_pickupUpdateFloat(RgDispModel *model) {
    PickupBlock *modelBlock;
    RgDispActor *actor;

    modelBlock = &model->block;
    actor = model->actor;
    modelBlock->frameCounter--;
    x3_pickupCopyCameraYaw(model);
    if (modelBlock->frameCounter < 56) {
        actor->offsetY += modelBlock->liftStep;
        modelBlock->liftStep = modelBlock->liftStep * 0.9f;
        if (modelBlock->frameCounter == 48) {
            x3_pickupCollect(model);
        }
        if (modelBlock->frameCounter == 10) {
            x3_mapUnitFadeStart(model, 0.0f, 9);
        }
        if (modelBlock->frameCounter < 0) {
            /* kept: the do/while(0) block decides the emitted jump layout */
            do {
                x3_mapUnitRelease(model);
            } while (0);
        }
    }
}

/* Mode 2 handler (item hidden in a crate, dormant): when the wake flag 0x40 is set the item rises by 0.2 * scale, gets
 * a bounce velocity of 0.27 * scale and damping 0.5, and pickupUpdateBounce takes over with a counter of 5. */
void x3_pickupArmBounce(RgDispModel *model) {
    PickupBlock *modelBlock;
    s32 modelBits;
    f32 liftStep;
    f32 scaled;

    modelBits = model->modelBits;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        modelBlock = &model->block;
        liftStep = modelBlock->scale * 0.2f;
        model->modelBits = (modelBits & ~0x48) | 0x11000;
        model->updateFnAddr = (s32)x3_pickupUpdateBounce;
        model->position[1] += liftStep;
        model->actor->offsetY += liftStep;
        modelBlock->frameCounter = 5;
        scaled = modelBlock->scale * 0.27f;
        model->bounceDamping = 0.5f;
        model->bounceVelocity = scaled;
    }
}

/* Mode 2, awake: counts the frame counter down; once 0 it collects the item when the player is within reach in the
 * horizontal plane and the item lies between 0.5 * scale below and 2 * scale above the player. */
void x3_pickupUpdateBounce(RgDispModel *model) {
    f32 dy;
    f32 scale;
    s32 actorId;
    s32 cooldownFrames;
    PickupBlock *proximityBlock;
    RgDispModel *reference;

    proximityBlock = &model->block;
    actorId = model->actorId;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actorId)) != 0) {
        x3_mapUnitSetPosition(model, actorId + 0x20);
    }
    cooldownFrames = proximityBlock->frameCounter;
    if (cooldownFrames != 0) {
        proximityBlock->frameCounter = cooldownFrames - 1;
    } else if (!(model->range < x3_MMathCalcDistXZ(reference->position, model->position))) {
        scale = proximityBlock->scale;
        dy = model->position[1] - reference->position[1];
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

    modelBits = model->modelBits;
    if (modelBits & RG_DISP_MODEL_RESET_REQUEST) {
        remainingBits = modelBits & ~0x48;
        model->modelBits = remainingBits;
        model->updateFnAddr = (s32)x3_pickupUpdateLyingWoken;
    }
}

/* Mode 3, woken: the same body as pickupUpdateLying. */
void x3_pickupUpdateLyingWoken(RgDispModel *model) {
    RgDispModel *reference;
    s32 actorId;

    actorId = model->actorId;
    reference = x3_RgDispModelFindByKey(0);
    x3_pickupCopyCameraYaw(model);
    if (x3_mapUnitFollowGround(model, x3_standingHeightGet(actorId)) != 0) {
        x3_mapUnitSetPosition(model, actorId + 0x20);
    }
    if (!(model->range < x3_MMathCalcDist(reference->position, model->position))) {
        x3_pickupCollect(model);
        x3_mapUnitRelease(model);
    }
}
