#include "common.h"

#include "shared.h"
#include "quadword.h"
typedef int s32;

typedef unsigned short u16;

typedef float f32;

typedef unsigned char u8;

/* Copies the 16-byte vector at source to destination with one lq/sq pair through $8, without VU0 instructions. */
static inline void CopyVectorMemOut(AlignedVector4 *destination, const AlignedVector4 *source) {
    __asm__ __volatile__("lq $8, 0(%5)\n\tsq $8, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source)
                         : "$8");
}

typedef struct ModeEffectRequest {
    unsigned char unmodeled_00[0x2C];
    s32 eventId; /* +0x2C */
    unsigned char unmodeled_30[0x40 - 0x30];
    AlignedVector4 from;   /* +0x40: copy of the slot vector at +0x40 */
    AlignedVector4 to;     /* +0x50: copy of the slot vector at +0x60 */
    AlignedVector4 offset; /* +0x60: the VU0 result */
    unsigned char unmodeled_70[0x80 - 0x70];
} ModeEffectRequest;

/* The actor of a treasure box (+0x24 of the slot). */
typedef struct ModeModel {
    unsigned char unmodeled_00[0x20];
    union {
        Vector4 position; /* +0x20 */
        struct {
            unsigned char unmodeled_00[4];
            union {
                f32 value;
                s32 bits;
            } y; /* +0x24: kept as a union with the word view: the access is alias set 0 and decides the emitted order
                  */
        } coordinates;
    };
    unsigned char unmodeled_30[0x4EC - 0x30];
    s32 stateFlags; /* +0x4EC: bit 0x1 cleared when the trigger fires */
} ModeModel;

/* Bits of the box flags (ModeTimerBlock.modeFlagBits): 0x10 opened (never opens again), 0x40 waiting for the opening
 * motion. */
enum ModeTimerFlags { MODE_FLAG_TRIGGER_DONE = 0x10, MODE_FLAG_WAITING_MODEL = 0x40 };

/* The kind block of a treasure box at +0x150. */
typedef struct ModeTimerBlock {
    u16 modeFlagBits; /* +0x00: 0x10 = trigger done, 0x40 = waiting for the model, 0x50 set by treasureBoxOpen */
    u8 unmodeled_02[0x08 - 0x02];
    s32 scanBound; /* +0x08 */
    u8 unmodeled_0C[0x18 - 0x0C];
    f32 scale; /* +0x18 */
    s32 timer; /* +0x1C */
} ModeTimerBlock;

/* Treasure box slot (kind 0x200) allocated by RgDispModelAlloc (stride 0x230, see rg_dispmodel.c). */
typedef struct ModeSlot {
    s32 flags; /* +0x00 */
    u8 unmodeled_04[0x1C - 0x04];
    void (*update)(); /* +0x1C: the state handler the slot calls */
    s32 unmodeled_20;
    ModeModel *model;  /* +0x24 */
    s32 lastScanIndex; /* +0x28 */
    u8 unmodeled_2C[0x34 - 0x2C];
    s32 foundSlotKind; /* +0x34: slot kind handed to RgDispModelFindByKey */
    u8 unmodeled_38[0x40 - 0x38];
    AlignedVector4 position; /* +0x40 */
    u8 unmodeled_50[0x60 - 0x50];
    AlignedVector4 target; /* +0x60 */
    u8 unmodeled_70[0x12C - 0x70];
    f32 unmodeled_12C; /* +0x12C */
    f32 unmodeled_130; /* +0x130 */
    f32 maxDistance;   /* +0x134 */
    u8 unmodeled_138[0x150 - 0x138];
    ModeTimerBlock modeTimer; /* +0x150 */
} ModeSlot;

void x3_sefRequestInitPlaced(ModeEffectRequest *request);
void x3_sefSpawnEffectFromRequest(ModeEffectRequest *request);
void x3_seVoiceStartDefault(unsigned int handle);
ModeSlot *x3_RgDispModelFindByKey(s32 mode);
s32 x3_mapUnitSetRotation(ModeSlot *slot, AlignedVector4 *vector);
s32 x3_sbEventMessagePost(s32 mode, s32 index, s32 option);
s32 x3_mapUnitSetPosition(ModeSlot *slot, AlignedVector4 *position);

/* Stores (value, value, value, 1) at destination: the float goes through $8 into vf1, and vf0 supplies w. Builds the
 * offset of a mode effect request. */
static inline void StoreOffsetVector(AlignedVector4 *destination, f32 value) {
    __asm__ __volatile__(
        "mfc1 $8, %1\n qmtc2 $8, $vf1\n vaddx.xyz $vf2, $vf0, $vf1x\n vmove.w $vf2, $vf0\n sqc2 $vf2, 0(%0)"
        :
        : "r"(destination), "f"(value)
        : "$8", "memory");
}

/* Opens the box: sets box flags 0x50 and starts the opening motion, then unless silent starts effect 0x10064023 at the
 * box and sound 0x18, wakes the pickup inside (flag 0x40, at the box position) and posts event 2 with the key of the
 * box. */
void x3_treasureBoxOpen(ModeSlot *slot, s32 silent) {
    ModeEffectRequest request;
    ModeTimerBlock *modeTimer;
    ModeSlot *foundSlot;

    modeTimer = &slot->modeTimer;
    modeTimer->modeFlagBits |= 0x50;
    slot->model->stateFlags &= ~1;
    if (silent != 0) {
        return;
    }
    x3_sefRequestInitPlaced(&request);
    request.eventId = 0x10064023;
    CopyVectorMemOut(&request.from, &slot->position);
    CopyVectorMemOut(&request.to, &slot->target);
    StoreOffsetVector(&request.offset, modeTimer->scale);
    x3_sefSpawnEffectFromRequest(&request);
    x3_seVoiceStartDefault(0x18);
    if (slot->foundSlotKind != 0) {
        foundSlot = x3_RgDispModelFindByKey(slot->foundSlotKind);
        if (foundSlot != 0) {
            foundSlot->flags |= 0x40;
            x3_mapUnitSetPosition(foundSlot, &slot->position);
            x3_mapUnitSetRotation(foundSlot, &slot->target);
            x3_sbEventMessagePost(2, slot->lastScanIndex, 0);
        }
        slot->foundSlotKind = 0;
    }
}

/* Handler that does nothing per frame. */
void x3_treasureBoxIdle(void) {}

/* The request of pickupCreate that creates the item inside the box: the key of the box plus 1, the item key from 0x158,
 * mode 1 and the found flag. */
struct ModeScanRequest {
    s32 scanFromIndex; /* 0x00 */
    s32 scanMode;      /* 0x04 */
    s32 bound;         /* 0x08 */
    s32 found;         /* 0x0C */
};

s32 x3_pickupCreate(struct ModeScanRequest *scanRequest);

/* Creates the item inside the box through pickupCreate (a dormant mode 1 pickup, its key kept in the box at +0x34);
 * when the item was collected before no pickup is made and the box fires its trigger silently, so it is shown opened.
 * Returns 1 when the lookup handled the request. */
s32 x3_treasureBoxItemCreate(ModeSlot *slot) {
    struct ModeScanRequest scanRequest;
    s32 bound;
    s32 scanOutcome;
    s32 lookupHandled;

    bound = slot->modeTimer.scanBound;
    scanRequest.scanMode = 1;
    scanRequest.scanFromIndex = slot->lastScanIndex + 1;
    scanRequest.bound = bound;
    scanOutcome = x3_pickupCreate(&scanRequest);
    lookupHandled = scanOutcome;
    if (lookupHandled != 0) {
        if (scanRequest.found != 0) {
            slot->foundSlotKind = scanRequest.scanFromIndex;
        } else {
            x3_treasureBoxOpen(slot, 1);
        }
        lookupHandled = 1;
    }
    return lookupHandled;
}

extern u16 gPadDataPressed[];
f32 x3_MMathCalcDist(const Vector4 *fromPoint, const Vector4 *toPoint);
f32 x3_actorFacingError(ModeModel *model, const Vector4 *position);
s32 x3_treasureBoxCanOpen(ModeSlot *slot);

/* Opening test of all three handlers: the player exists, the box is not waiting for its opening motion (flag 0x40), the
 * action button (pad bit 0x20, CIRCLE) is newly pressed, the player is within the reach of the box, the box faces the
 * player within 30 degrees and the player faces the box within 45 degrees. Returns 1 when the box may open. */
s32 x3_treasureBoxCanOpen(ModeSlot *slot) {
    ModeSlot *player;
    ModeTimerBlock *modeTimer;
    u16 padPressed;

    player = x3_RgDispModelFindByKey(0);
    padPressed = gPadDataPressed[0];
    modeTimer = &slot->modeTimer;
    if (player == 0) {
        return 0;
    }
    if (modeTimer->modeFlagBits & MODE_FLAG_WAITING_MODEL) {
        return 0;
    }
    if (!(padPressed & 0x20)) {
        return 0;
    }
    if (slot->maxDistance < x3_MMathCalcDist(&slot->position, &player->position)) {
        return 0;
    }
    if (0.5235988f < x3_actorFacingError(slot->model, &player->position)) {
        return 0;
    }
    if (0.78539819f < x3_actorFacingError(player->model, &slot->position)) {
        return 0;
    }
    return 1;
}

s32 x3_XenoActorIsDone(ModeModel *model);
f32 x3_standingHeightGet(ModeModel *model);
s32 x3_mapUnitFollowGround(ModeSlot *slot, f32 arg);

/* Handler 0 (a box standing in the field): follows the ground height and opens the box through treasureBoxOpen once
 * treasureBoxCanOpen passes; while flag 0x40 is set it waits for the opening motion instead. */
void x3_treasureBoxUpdateStanding(ModeSlot *slot) {
    ModeTimerBlock *modeTimer;
    ModeModel *model;

    modeTimer = &slot->modeTimer;
    model = slot->model;
    if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
        x3_mapUnitSetPosition(slot, &model->position);
    }
    /* The do/while(0) block keeps the join before the epilogue: without it the call below becomes a tail call. */
    do {
        if (modeTimer->modeFlagBits & MODE_FLAG_WAITING_MODEL) {
            if (x3_XenoActorIsDone(model) != 0) {
                modeTimer->modeFlagBits &= 0xFFBF;
            }
        } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(modeTimer->modeFlagBits & MODE_FLAG_TRIGGER_DONE))) {
            x3_treasureBoxOpen(slot, 0);
        }
    } while (0);
}

void x3_treasureBoxUpdatePopUp(ModeSlot *slot);

s32 x3_mapUnitCollisionSet(ModeSlot *slot, s32 mode);

/* Handler 1 (a box that appears when woken): when flag 0x40 is set it lifts the box by 0.2 * scale, installs
 * treasureBoxUpdatePopUp, selects child state 1 and arms the 30-frame timer. */
void x3_treasureBoxArmPopUp(ModeSlot *slot) {
    ModeTimerBlock *modeTimer;
    s32 flags;
    f32 step;
    f32 scaled;

    flags = slot->flags;
    if (flags & 0x40) {
        modeTimer = &slot->modeTimer;
        step = modeTimer->scale * 0.2f;
        slot->flags = (flags & ~0x48) | 0x11000;
        slot->update = x3_treasureBoxUpdatePopUp;
        slot->position.y += step;
        slot->model->coordinates.y.value += step;
        scaled = modeTimer->scale * 0.27f;
        slot->unmodeled_130 = 0.5f;
        slot->unmodeled_12C = scaled;
        x3_mapUnitCollisionSet(slot, 1);
        modeTimer->timer = 30;
    }
}

/* Handler 1 after waking: follows the ground height and counts the 30-frame timer down; when it runs out the box can be
 * opened, as treasureBoxUpdateStanding does. */
void x3_treasureBoxUpdatePopUp(ModeSlot *slot) {
    ModeTimerBlock *modeTimer;
    ModeModel *model;
    s32 framesLeft;

    modeTimer = &slot->modeTimer;
    model = slot->model;
    if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
        x3_mapUnitSetPosition(slot, &model->position);
    }
    framesLeft = modeTimer->timer;
    if (framesLeft != 0) {
        modeTimer->timer = framesLeft - 1;
    } else {
        /* The do/while(0) block keeps the join before the epilogue: without it the call below becomes a tail call. */
        do {
            if (slot->modeTimer.modeFlagBits & MODE_FLAG_WAITING_MODEL) {
                if (x3_XenoActorIsDone(model) != 0) {
                    slot->modeTimer.modeFlagBits &= 0xFFBF;
                }
            } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(slot->modeTimer.modeFlagBits & MODE_FLAG_TRIGGER_DONE))) {
                x3_treasureBoxOpen(slot, 0);
            }
        } while (0);
    }
}

void x3_treasureBoxUpdateAppear(ModeSlot *slot);

/* Handler 2 (a box that appears when woken without a jump): when flag 0x40 is set it clears flags 0x48, installs
 * treasureBoxUpdateAppear and selects child state 1. */
void x3_treasureBoxArmAppear(ModeSlot *slot) {
    s32 clearedFlags;
    s32 slotFlags;

    slotFlags = slot->flags;
    if (slotFlags & 0x40) {
        clearedFlags = slotFlags & (~0x48);
        slot->flags = clearedFlags;
        slot->update = x3_treasureBoxUpdateAppear;
        x3_mapUnitCollisionSet(slot, 1);
    }
}

/* Handler 2 after waking: follows the ground height only when flag 0x10000 is set, then runs the wait-or-open step of
 * treasureBoxUpdateStanding. */
void x3_treasureBoxUpdateAppear(ModeSlot *slot) {
    ModeTimerBlock *modeTimer;
    ModeModel *model;

    modeTimer = &slot->modeTimer;
    model = slot->model;
    if (slot->flags & 0x10000) {
        if (x3_mapUnitFollowGround(slot, x3_standingHeightGet(model)) != 0) {
            x3_mapUnitSetPosition(slot, &model->position);
        }
    }
    /* The do/while(0) block keeps the join before the epilogue: without it the call below becomes a tail call. */
    do {
        if (modeTimer->modeFlagBits & MODE_FLAG_WAITING_MODEL) {
            if (x3_XenoActorIsDone(model) != 0) {
                modeTimer->modeFlagBits &= 0xFFBF;
            }
        } else if ((x3_treasureBoxCanOpen(slot) != 0) && (!(modeTimer->modeFlagBits & MODE_FLAG_TRIGGER_DONE))) {
            x3_treasureBoxOpen(slot, 0);
        }
    } while (0);
}
