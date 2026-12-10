#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/xenoActor.h"
#include "main/battleCamShotShared.h"

typedef unsigned char u8;
typedef int s32;
typedef float f32;
typedef signed char s8;
static s32 gActorSlotsReady;

/* 16 bytes at +0x10 of a slot, copied with ld/sd. */
typedef DoublewordAlignedVector4 SlotPlacement;

/* loadedBits flags of ActorSlot. */
#define ACTOR_SLOT_LOADED 0x1
#define ACTOR_SLOT_RADIUS_SET 0x2

/* One slot of the battle actor table at gActorSlots (8 slots, one per battle participant). The actor is a real pointer
   in the port, so the slot is larger than the original 0x60 bytes and the +offsets below are the original's. level and extent hold the results of battleSlotLevelGet and battleSlotExtentGet (meaning unknown). */
typedef struct ActorSlot {
    s8 loadedBits; /* +0x00: bit 0 = slot loaded, bit 1 = radius set by the caller. kept: signed, the field type decides
                      the emitted access */
    u8 pad_01[0x3];
    struct XenoActor *actor; /* +0x04 */
    SlotPlacement placement; /* +0x10 */
    Vector4 vectors[3];      /* +0x20: indexed by k */
    f32 radius;              /* +0x50 */
    s32 level;               /* +0x54 */
    s32 extent;              /* +0x58 */
} ActorSlot;

static ActorSlot gActorSlots[8];

/* Clears the whole actor slot table and sets gActorSlotsReady (battleResetState calls this). */
void x3_actorSlotsInit(void) {
    memset(gActorSlots, 0, sizeof(gActorSlots));
    gActorSlotsReady = 1;
}

void x3_actorSlotLoad(s32 actorSlotIndex);

/* Loads every slot from the battle actors and then clears gActorSlotsReady. */
void x3_actorSlotsLoadAll(void) {
    s32 i;

    for (i = 0; i < 8; i++) {
        x3_actorSlotLoad(i);
    }
    gActorSlotsReady = 0;
}

void x3_actorSlotClampVector(Vector4 *clampedPosition, struct XenoActor *actor, s32 tag);
struct XenoActor *x3_battleSlotMotionActorGet(s32 actorSlotIndex);
f32 x3_battleSlotRadiusGet(s32 actorSlotIndex);
s32 x3_battleSlotLevelGet(s32 actorSlotIndex);
s32 x3_battleSlotExtentGet(s32 actorSlotIndex);

/* Stores the battle actor of slot actorSlotIndex and clamps its vectors. Unless the loaded bit is set, it also computes
 * the radius (unless the radius-set bit is set), the level and the extent, then sets the loaded bit. */
void x3_actorSlotLoad(s32 actorSlotIndex) {
    struct XenoActor *actor;

    actor = x3_battleSlotMotionActorGet(actorSlotIndex);
    gActorSlots[actorSlotIndex].actor = actor;
    if (actor == 0) {
        return;
    }
    if (x3_gBattleModeActors.nextSyncMode == 4) {
        gActorSlots[actorSlotIndex].placement = actor->position;
    }
    x3_actorSlotClampVector(&gActorSlots[actorSlotIndex].vectors[0], gActorSlots[actorSlotIndex].actor, 32);
    x3_actorSlotClampVector(&gActorSlots[actorSlotIndex].vectors[1], gActorSlots[actorSlotIndex].actor, 33);
    x3_actorSlotClampVector(&gActorSlots[actorSlotIndex].vectors[2], gActorSlots[actorSlotIndex].actor, 34);
    if (gActorSlots[actorSlotIndex].loadedBits & ACTOR_SLOT_LOADED) {
        return;
    }
    if (!(gActorSlots[actorSlotIndex].loadedBits & ACTOR_SLOT_RADIUS_SET)) {
        gActorSlots[actorSlotIndex].radius = x3_battleSlotRadiusGet(actorSlotIndex);
    }
    gActorSlots[actorSlotIndex].level = x3_battleSlotLevelGet(actorSlotIndex);
    gActorSlots[actorSlotIndex].extent = x3_battleSlotExtentGet(actorSlotIndex);
    gActorSlots[actorSlotIndex].loadedBits |= ACTOR_SLOT_LOADED;
}

s32 x3_battleActorMatrixLoad(AlignedVector4 *outMatrix, struct XenoActor *actor, s32 pose);
f32 x3_xglPointLength(AlignedVector4 *a, AlignedVector4 *b);
void x3_xglVectorNormal(AlignedVector4 *dst, AlignedVector4 *src);
void x3_xglVectorScale(AlignedVector4 *dst, AlignedVector4 *src, f32 scale);

/* Pulls *clampedPosition back to within limit of the actor position: limit is 0.2 in battle mode 0 and 2.0 in the other
 * modes. While gActorSlotsReady is set it copies the actor position instead. */
void x3_actorSlotClampVector(Vector4 *clampedPosition, struct XenoActor *actor, s32 tag) {
    AlignedVector4 actorPosition;
    AlignedVector4 currentPosition;
    AlignedVector4 offsetFromPosition;
    f32 limit;

    if (!x3_battleActorMatrixLoad(&actorPosition, actor, tag)) {
        return;
    }
    limit = 0.2f;
    if (x3_gBattleModeActors.battleMode != 0) {
        limit = 2.0f;
    }
    if (gActorSlotsReady != 0) {
        memcpy(clampedPosition, &actorPosition, sizeof(Vector4));
        return;
    }
    memcpy(&currentPosition, clampedPosition, sizeof(Vector4));
    if (x3_xglPointLength(&actorPosition, &currentPosition) < limit) {
        return;
    }
    Vu0SubVector(&offsetFromPosition, &currentPosition, &actorPosition);
    x3_xglVectorNormal(&offsetFromPosition, &offsetFromPosition);
    x3_xglVectorScale(&offsetFromPosition, &offsetFromPosition, limit);
    Vu0AddVector(&currentPosition, &actorPosition, &offsetFromPosition);
    memcpy(clampedPosition, &currentPosition, sizeof(Vector4));
}

/* Sets gActorSlotsReady; until actorSlotsLoadAll clears it, actorSlotClampVector copies the actor position
 * (battleCameraSetPhase calls this). */
void x3_actorSlotsSetReady(void) {
    gActorSlotsReady = 1;
}

/* Clears the loaded bit of every slot so that actorSlotEnsureLoaded loads it again (battleActorSlotsClearFlags calls
 * this). */
void x3_actorSlotsClearFlags(void) {
    s32 i;
    ActorSlot *actorSlot;

    actorSlot = gActorSlots;
    for (i = 0; i < 8; i++) {
        actorSlot->loadedBits &= ~ACTOR_SLOT_LOADED;
        actorSlot++;
    }
}

/* Returns the actor of slot actorSlotIndex without loading the slot first. */
struct XenoActor *x3_actorSlotGetActor(s32 actorSlotIndex) {
    return gActorSlots[actorSlotIndex].actor;
}

void x3_actorSlotEnsureLoaded(s32 actorSlotIndex);

/* Returns the radius of slot actorSlotIndex, loading the slot first. */
f32 x3_actorSlotGetRadius(s32 actorSlotIndex) {
    x3_actorSlotEnsureLoaded(actorSlotIndex);
    return gActorSlots[actorSlotIndex].radius;
}

/* Returns the level of slot actorSlotIndex, loading the slot first. */
s32 x3_actorSlotGetLevel(s32 actorSlotIndex) {
    x3_actorSlotEnsureLoaded(actorSlotIndex);
    return gActorSlots[actorSlotIndex].level;
}

/* Returns the extent of slot actorSlotIndex, loading the slot first. */
s32 x3_actorSlotGetExtent(s32 actorSlotIndex) {
    x3_actorSlotEnsureLoaded(actorSlotIndex);
    return gActorSlots[actorSlotIndex].extent;
}

/* Copies tracked point k (0 to 2) of the slot to *vectorOut. Returns 0 when the slot has no actor. */
s32 x3_actorSlotGetVector(Vector4 *vectorOut, s32 actorSlotIndex, s32 k) {
    x3_actorSlotEnsureLoaded(actorSlotIndex);
    if (gActorSlots[actorSlotIndex].actor == 0) {
        return 0;
    }
    *vectorOut = gActorSlots[actorSlotIndex].vectors[k];
    return 1;
}

void x3_actorSlotLoad(s32 actorSlotIndex);

/* Calls actorSlotLoad for slot actorSlotIndex unless its loaded bit is set. */
void x3_actorSlotEnsureLoaded(s32 actorSlotIndex) {
    if (!(gActorSlots[actorSlotIndex].loadedBits & ACTOR_SLOT_LOADED)) {
        x3_actorSlotLoad(actorSlotIndex);
    }
}

/* Copies the slot placement (the actor position) to *placementOut. Returns 0 when the slot has no actor. */
s32 x3_actorSlotGetPlacement(SlotPlacement *placementOut, s32 actorSlotIndex) {
    x3_actorSlotEnsureLoaded(actorSlotIndex);
    if (gActorSlots[actorSlotIndex].actor == 0) {
        return 0;
    }
    *placementOut = gActorSlots[actorSlotIndex].placement;
    return 1;
}

/* Sets the slot radius and marks it set (loadedBits bit 1). */
void x3_actorSlotSetRadius(s32 actorSlotIndex, f32 radius) {
    gActorSlots[actorSlotIndex].radius = radius;
    gActorSlots[actorSlotIndex].loadedBits |= ACTOR_SLOT_RADIUS_SET;
}
