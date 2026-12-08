#include "common.h"

#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/rg_dispmodel.h"
#include "main/sefEffectRuntime.h"
#include "main/xgl_pad.h"
#include "main/m_math.h"
#include "main/sound_driver.h"

/* The kind block of a treasure box is block.treasureBox of the unit, the box's actor is the unit's actor and the
 * handler the unit calls each frame is its update member. The key of the item inside the box is kept in linkedKey. */

/* Bits of the box flags (TreasureBoxKindBlock.flags): 0x10 opened (never opens again), 0x40 waiting for the opening
 * motion. */
enum ModeTimerFlags { MODE_FLAG_TRIGGER_DONE = 0x10, MODE_FLAG_WAITING_MODEL = 0x40 };

s32 x3_sbEventMessagePost(s32 mode, s32 index, s32 option);
f32 x3_actorFacingError(XenoActor *model, const Vector4 *position);
f32 x3_standingHeightGet(XenoActor *model);
s32 x3_mapUnitFollowGround(RgDispModel *slot, f32 arg);
s32 x3_mapUnitCollisionSet(RgDispModel *slot, s32 mode);
void x3_treasureBoxUpdatePopUp(RgDispModel *slot);
void x3_treasureBoxUpdateAppear(RgDispModel *slot);
s32 x3_treasureBoxCanOpen(RgDispModel *slot);

/* Opens the box: sets box flags 0x50 and starts the opening motion, then unless silent starts effect 0x10064023 at the
 * box and sound 0x18, wakes the pickup inside (flag 0x40, at the box position) and posts event 2 with the key of the
 * box. */
void x3_treasureBoxOpen(RgDispModel *slot, s32 silent) {
    SefSpawnRequest request;
    TreasureBoxKindBlock *modeTimer;
    RgDispModel *foundSlot;

    modeTimer = &slot->block.treasureBox;
    modeTimer->flags |= 0x50;
    slot->actor->resetFlags &= ~1;
    if (silent != 0) {
        return;
    }
    x3_sefRequestInitPlaced(&request);
    request.effectKey = 0x10064023;
    /* the copies were a quadword load and store through $8 (lq $8, 0(source) / sq $8, 0(destination)) */
    QuadwordCopyT0(&request.vector40, &slot->position);
    QuadwordCopyT0(&request.vector50, &slot->rotation);
    /* the offset (scale, scale, scale, 1.0): the original broadcast the scalar through the coprocessor
     *   mfc1 $8, value / qmtc2 $8, $vf1 / vaddx.xyz $vf2, $vf0, $vf1x / vmove.w $vf2, $vf0 / sqc2 $vf2, 0(destination) */
    MapUnitSetUniform(&request.vector60, modeTimer->scale);
    x3_sefSpawnEffectFromRequest(&request);
    x3_seVoiceStartDefault(0x18);
    if (slot->linkedKey != 0) {
        foundSlot = x3_RgDispModelFindByKey(slot->linkedKey);
        if (foundSlot != 0) {
            foundSlot->modelFlags |= 0x40;
            x3_mapUnitSetPosition(foundSlot, &slot->position);
            x3_mapUnitSetRotation(foundSlot, &slot->rotation);
            x3_sbEventMessagePost(2, slot->lookupKey, 0);
        }
        slot->linkedKey = 0;
    }
}

/* Handler that does nothing per frame. */
void x3_treasureBoxIdle(RgDispModel *slot) {}

/* Creates the item inside the box through pickupCreate (a dormant mode 1 pickup, its key kept in the box in linkedKey);
 * when the item was collected before no pickup is made and the box fires its trigger silently, so it is shown opened.
 * Returns 1 when the lookup handled the request. */
s32 x3_treasureBoxItemCreate(RgDispModel *slot) {
    PickupRequest scanRequest;
    s32 itemKey;
    s32 scanOutcome;
    s32 lookupHandled;

    itemKey = slot->block.treasureBox.itemKey;
    scanRequest.scanMode = 1;
    scanRequest.scanFromIndex = slot->lookupKey + 1;
    scanRequest.itemKey = itemKey;
    scanOutcome = x3_pickupCreate(&scanRequest);
    lookupHandled = scanOutcome;
    if (lookupHandled != 0) {
        if (scanRequest.found != 0) {
            slot->linkedKey = scanRequest.scanFromIndex;
        } else {
            x3_treasureBoxOpen(slot, 1);
        }
        lookupHandled = 1;
    }
    return lookupHandled;
}

/* Opening test of all three handlers: the player exists, the box is not waiting for its opening motion (flag 0x40), the
 * action button (pad bit 0x20, CIRCLE) is newly pressed, the player is within the reach of the box, the box faces the
 * player within 30 degrees and the player faces the box within 45 degrees. Returns 1 when the box may open. */
s32 x3_treasureBoxCanOpen(RgDispModel *slot) {
    RgDispModel *player;
    TreasureBoxKindBlock *modeTimer;
    u16 padPressed;

    player = x3_RgDispModelFindByKey(0);
    padPressed = x3_padGetPortData(0)->pressed;
    modeTimer = &slot->block.treasureBox;
    if (player == 0) {
        return 0;
    }
    if (modeTimer->flags & MODE_FLAG_WAITING_MODEL) {
        return 0;
    }
    if (!(padPressed & 0x20)) {
        return 0;
    }
    if (slot->halfScale0 < x3_MMathCalcDist(&slot->position, &player->position)) {
        return 0;
    }
    if (0.5235988f < x3_actorFacingError(slot->actor, &player->position)) {
        return 0;
    }
    if (0.78539819f < x3_actorFacingError(player->actor, &slot->position)) {
        return 0;
    }
    return 1;
}

/* Handler 0 (a box standing in the field): follows the ground height and opens the box through treasureBoxOpen once
 * treasureBoxCanOpen passes, while flag 0x40 is set it waits for the opening motion instead. */
void x3_treasureBoxUpdateStanding(RgDispModel *slot) {
    TreasureBoxKindBlock *modeTimer;
    XenoActor *model;

    modeTimer = &slot->block.treasureBox;
    model = slot->actor;
    if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
        x3_mapUnitSetPosition(slot, (AlignedVector4 *)&model->position);
    }
    if (modeTimer->flags & MODE_FLAG_WAITING_MODEL) {
        if (x3_XenoActorIsDone(model) != 0) {
            modeTimer->flags &= 0xFFBF;
        }
    } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(modeTimer->flags & MODE_FLAG_TRIGGER_DONE))) {
        x3_treasureBoxOpen(slot, 0);
    }
}

/* Handler 1 (a box that appears when woken): when flag 0x40 is set it lifts the box by 0.2 * scale, installs
 * treasureBoxUpdatePopUp, selects child state 1 and arms the 30-frame timer. */
void x3_treasureBoxArmPopUp(RgDispModel *slot) {
    TreasureBoxKindBlock *modeTimer;
    s32 flags;
    f32 step;
    f32 scaled;

    flags = slot->modelFlags;
    if (flags & 0x40) {
        modeTimer = &slot->block.treasureBox;
        step = modeTimer->scale * 0.2f;
        slot->modelFlags = (flags & ~0x48) | 0x11000;
        slot->update = x3_treasureBoxUpdatePopUp;
        slot->position.y += step;
        slot->actor->position.y += step;
        scaled = modeTimer->scale * 0.27f;
        slot->unk_130 = 0.5f;
        slot->bounceVelocity = scaled;
        x3_mapUnitCollisionSet(slot, 1);
        modeTimer->timer = 30;
    }
}

/* Handler 1 after waking: follows the ground height and counts the 30-frame timer down, when it runs out the box can be
 * opened, as treasureBoxUpdateStanding does. */
void x3_treasureBoxUpdatePopUp(RgDispModel *slot) {
    TreasureBoxKindBlock *modeTimer;
    XenoActor *model;
    s32 framesLeft;

    modeTimer = &slot->block.treasureBox;
    model = slot->actor;
    if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
        x3_mapUnitSetPosition(slot, (AlignedVector4 *)&model->position);
    }
    framesLeft = modeTimer->timer;
    if (framesLeft != 0) {
        modeTimer->timer = framesLeft - 1;
    } else {
        if (modeTimer->flags & MODE_FLAG_WAITING_MODEL) {
            if (x3_XenoActorIsDone(model) != 0) {
                modeTimer->flags &= 0xFFBF;
            }
        } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(modeTimer->flags & MODE_FLAG_TRIGGER_DONE))) {
            x3_treasureBoxOpen(slot, 0);
        }
    }
}

/* Handler 2 (a box that appears when woken without a jump): when flag 0x40 is set it clears flags 0x48, installs
 * treasureBoxUpdateAppear and selects child state 1. */
void x3_treasureBoxArmAppear(RgDispModel *slot) {
    s32 clearedFlags;
    s32 slotFlags;

    slotFlags = slot->modelFlags;
    if (slotFlags & 0x40) {
        clearedFlags = slotFlags & (~0x48);
        slot->modelFlags = clearedFlags;
        slot->update = x3_treasureBoxUpdateAppear;
        x3_mapUnitCollisionSet(slot, 1);
    }
}

/* Handler 2 after waking: follows the ground height only when flag 0x10000 is set, then runs the wait-or-open step of
 * treasureBoxUpdateStanding. */
void x3_treasureBoxUpdateAppear(RgDispModel *slot) {
    TreasureBoxKindBlock *modeTimer;
    XenoActor *model;

    modeTimer = &slot->block.treasureBox;
    model = slot->actor;
    if (slot->modelFlags & 0x10000) {
        if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
            x3_mapUnitSetPosition(slot, (AlignedVector4 *)&model->position);
        }
    }
    if (modeTimer->flags & MODE_FLAG_WAITING_MODEL) {
        if (x3_XenoActorIsDone(model) != 0) {
            modeTimer->flags &= 0xFFBF;
        }
    } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(modeTimer->flags & MODE_FLAG_TRIGGER_DONE))) {
        x3_treasureBoxOpen(slot, 0);
    }
}
