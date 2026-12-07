#include "common.h"
#include "main/undulate.h"
#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/rg_dispmodel.h"
#include "main/mapUnitKinds.h"

#include "ov02/battle_data_records.h"
#include "ov02/battle_text.h"
#include "x3_text.h"
/* Index of the indexed table whose entry is the literal "GOLD" instead of a lookup. */
#define INDEXED_TABLE_GOLD 0xA

/* The pickup is a map unit of kind 0x400, its block is block.pickup and its actor the unit's actor. The scale, spin
 * angle and collision object of the actor sit in the extents, the rotation and the collision members of the actor. */

extern void x3_pickupUpdateLying(RgDispModel *model);
extern void x3_pickupArmFloat(RgDispModel *model);
extern void x3_pickupArmBounce(RgDispModel *model);
extern void x3_pickupArmWake(RgDispModel *model);
const PickupEntry *x3_pickupEntryFind(s32 itemKey);
s32 x3_bitmapSecondTestBit(s32 bit);
RgDispModel *x3_RgDispModelAlloc(s32 index);
XenoActor *x3_XenoActorAlloc(void);
s32 x3_actorModelLocate(XenoActor *model, void *payloadBlock);
/* The name, the model class, the label text and the model payload of an item. The label and the payload are addresses,
 * the owners of the functions return them as numbers on the console. */
const char *x3_pickupNameGet(s32 category, s32 itemNumber);
s32 x3_pickupModelClassGet(s32 category, s32 itemNumber);
const char *x3_pickupLabelGet(s32 modelClass);
void *x3_pickupModelGet(s32 modelClass);
void x3_pickupBindGround(RgDispModel *actor, s32 id);

/* Creates a pickup (kind 0x400, native setNumber): looks up the item key in the item table, fails for an unknown key or
 * a mode above 3, reports "not found" (found = 0) when the item key is already marked in the pickup bitmap, otherwise
 * fills the pickup block and a small actor and binds it to the ground, returns 0 on failure, 1 on success. */
s32 x3_pickupCreate(PickupRequest *lookupRequest) {
    void (*handlers[4])(RgDispModel *) = {x3_pickupUpdateLying, x3_pickupArmFloat, x3_pickupArmBounce, x3_pickupArmWake};
    const PickupEntry *scanEntry;
    RgDispModel *actor;
    PickupKindBlock *actorScanBlock;
    XenoActor *displayState;
    f32 scale;
    s32 scanEntryFlags;
    s32 scanFromIndex;

    if ((unsigned int)lookupRequest->scanMode >= 4) {
        return 0;
    }
    scanEntry = x3_pickupEntryFind(lookupRequest->itemKey);
    if (scanEntry == 0) {
        return 0;
    }
    if (x3_bitmapSecondTestBit(lookupRequest->itemKey) != 0) {
        lookupRequest->found = 0;
        return 1;
    }
    scanEntryFlags = scanEntry->flags;
    scale = (scanEntryFlags & 1) ? 5.0f : 1.0f;
    actor = x3_RgDispModelAlloc(lookupRequest->scanFromIndex);
    if (actor == 0) {
        return 0;
    }
    scanFromIndex = lookupRequest->scanFromIndex;
    actor->spawnKind = 0x400;
    actor->update = handlers[lookupRequest->scanMode];
    actor->lookupKey = scanFromIndex;
    actor->halfScale0 = 0.5f * scale;
    if ((s8)scanEntry->flags & 1) {
        actor->modelFlags |= 0x100;
    }
    actorScanBlock = &actor->block.pickup;
    actorScanBlock->flags = (s8)scanEntry->flags;
    actorScanBlock->mode = lookupRequest->scanMode;
    actorScanBlock->itemKey = lookupRequest->itemKey;
    actorScanBlock->entry = scanEntry;
    actorScanBlock->category = scanEntry->tableIndex;
    actorScanBlock->itemNumber = scanEntry->itemNumber;
    actorScanBlock->quantity = scanEntry->quantity;
    actorScanBlock->itemName = x3_pickupNameGet(actorScanBlock->category, actorScanBlock->itemNumber);
    actorScanBlock->modelClass = x3_pickupModelClassGet(actorScanBlock->category, actorScanBlock->itemNumber);
    actorScanBlock->labelText = x3_pickupLabelGet(actorScanBlock->modelClass);
    actorScanBlock->modelPayload = x3_pickupModelGet(actorScanBlock->modelClass);
    actorScanBlock->scale = scale;
    switch (actorScanBlock->mode) {
    case 0: break;
    case 1:
    case 2:
    case 3: actor->modelFlags |= 8; break;
    }
    displayState = x3_XenoActorAlloc();
    actor->actor = displayState;
    if (displayState == 0) {
        x3_mapUnitRelease(actor);
        return 0;
    }
    /* the extents were cleared with a store of vf0 (0, 0, 0, 1) */
    zgs_vec_store(&displayState->extents, zgs_vec_origin());
    displayState->shape = 0;
    displayState->extents.x = displayState->extents.y = displayState->extents.w = 0.5f * scale;
    /* the position and the rotation were cleared with a store of vf0 (0, 0, 0, 1) */
    zgs_vec_store(&displayState->position, zgs_vec_origin());
    zgs_vec_store(&displayState->rotation, zgs_vec_origin());
    /* the scale (scale, scale, scale, 1.0): the original broadcast the scalar through the coprocessor
     *   mfc1 $8, value / qmtc2 $8, $vf1 / vaddx.xyz $vf2, $vf0, $vf1x / vmove.w $vf2, $vf0 / sqc2 $vf2, 0(destination) */
    MapUnitSetUniform(&displayState->scale, scale);
    x3_actorModelLocate(displayState, actorScanBlock->modelPayload);
    x3_pickupBindGround(actor, -1);
    lookupRequest->found = 1;
    return 1;
}

/* Ground binder of kind 0x400 (pickups, bits 0, class 3): stores the id and, when the pickup has an actor, resets its
 * collision object, sets class 3 and binds the ground mesh with the owner radius. */
void x3_pickupBindGround(RgDispModel *actor, s32 id) {
    f32 baseScale;
    MapRecordGroup *groundMesh;
    XenoActor *displayState;

    actor->id = id;
    displayState = actor->actor;
    if (displayState != 0) {
        x3_mapCollisionObjectInit(displayState->collision);
        displayState->collision->wallClass = 3;
        displayState->collision->bits = 0;
        groundMesh = x3_mapRecordGroupFind(0x100, actor->id);
        baseScale = displayState->extents.w;
        displayState->collision->radius = baseScale;
        displayState->collision->block = groundMesh;
    }
}

/* Resets a pickup to the plain pickup handler (mode 0): clears bit 0x8 and sets 0x11000 in its flags, sets the pickup
 * mode to 0 and installs pickupUpdateLying. */
void x3_pickupResetHandler(RgDispModel *actor) {
    s32 newActorFlags;

    newActorFlags = (actor->modelFlags & ~8) | 0x11000;
    actor->modelFlags = newActorFlags;
    actor->block.pickup.mode = 0;
    actor->update = x3_pickupUpdateLying;
}

const char *x3_gIndexedTableFallback = "**unknown**";

/* Name text of the item (pickupNameGet): the literal "GOLD" for money (INDEXED_TABLE_GOLD), or the **unknown** fallback
 * when the lookup finds nothing. */
/* The item number is the second argument of the lookup. The original declared the lookups with the category only and
 * the item number still stood in the second argument register of the call. */
const char *x3_pickupNameGet(s32 tableIndex, s32 itemNumber) {
    const char *selectedTable;

    if (tableIndex != INDEXED_TABLE_GOLD) {
        selectedTable = x3_battleRecordNameByKind(tableIndex + 1, itemNumber);
    } else {
        selectedTable = x3_text(X3_TEXT_MAIN_PICKUP_CREATE_GOLD);
    }
    return (selectedTable != 0) ? selectedTable : x3_gIndexedTableFallback;
}


/* Model class of the item (pickupModelClassGet): the table count of the index plus 1 minus one, or 0x11 for money. */
s32 x3_pickupModelClassGet(s32 tableIndex, s32 itemNumber) {
    if (tableIndex != INDEXED_TABLE_GOLD) {
        return x3_battleEntryByteByKind(tableIndex + 1, itemNumber) - 1;
    }
    return 0x11;
}

const char *x3_gIndexedValueFallback = "**unknown**";

/* Label text of the item (pickupLabelGet): entry valueIndex + 0x4C of the message table, or the **unknown** fallback
 * when the lookup returns 0. */
const char *x3_pickupLabelGet(s32 valueIndex) {
    const char *lookedUpValue;

    lookedUpValue = x3_stringTableGet(valueIndex + 0x4C);
    return (lookedUpValue == 0) ? x3_gIndexedValueFallback : lookedUpValue;
}

void *x3_residentFilePartGet(s32 modelClass);

/* The model of the item: the system payload of the model class (residentFilePartGet). */
void *x3_pickupModelGet(s32 tableRowCount) {
    return x3_residentFilePartGet(tableRowCount);
}
