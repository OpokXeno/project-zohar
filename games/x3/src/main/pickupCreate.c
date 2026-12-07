#include "common.h"
#include "main/undulate.h"

typedef signed char s8;
typedef short s16;
typedef int s32;
typedef float f32;
typedef unsigned char u8;
typedef unsigned short u16;

/* Index of the indexed table whose entry is the literal "GOLD" instead of a lookup. */
#define INDEXED_TABLE_GOLD 0xA

/* The actor of a pickup (reached from the slot at +0x24): its collision object at +0x6A0, behaviour bits +0x6AA, class
 * +0x6B3, ground mesh +0x6BC and owner radius +0x6CC, with the scale copied from baseScale. */
typedef struct DisplayModelState {
    unsigned char unmodeled_000[0x04];
    s32 stateWord04; /* 0x04 */
    unsigned char unmodeled_008[0x10 - 0x08];
    f32 halfScaleX; /* 0x10 */
    f32 halfScaleY; /* 0x14 */
    unsigned char unmodeled_018[0x1C - 0x18];
    f32 baseScale; /* 0x1C */
    unsigned char unmodeled_020[0x30];
    unsigned char unmodeled_050[0x30];
    unsigned char unmodeled_080[0x6A0 - 0x80];
    unsigned char collisionObject[0xA]; /* 0x6A0 */
    s16 behaviourBits;                  /* 0x6AA */
    unsigned char unmodeled_6AC[0x6B3 - 0x6AC];
    s8 mode; /* 0x6B3 */
    unsigned char unmodeled_6B4[0x6BC - 0x6B4];
    MapRecordGroup *groundMesh; /* 0x6BC */
    unsigned char unmodeled_6C0[0x6CC - 0x6C0];
    f32 scale; /* 0x6CC */
} DisplayModelState;

/* One 8-byte row of the item table that pickupEntryFind searches by its short key. */
typedef struct ActorScanEntry {
    s16 key;        /* 0x00: compared with the request's itemKey */
    u8 flags;       /* 0x02: bit 0 selects the 5.0 scale */
    s8 tableIndex;  /* 0x03 */
    s16 itemNumber; /* 0x04 */
    u16 quantity;   /* 0x06 */
} ActorScanEntry;

/* The pickup block at ActorObject +0x150 (map-units.md Creating a pickup): flags, mode (0 to 3), item key, table row,
 * category, item number, quantity, name text, model class, label text, model payload and scale. */
typedef struct ActorScanBlock {
    s16 flags; /* 0x00: the entry's flags byte */
    unsigned char unmodeled_02[0x154 - 0x152];
    s32 mode;              /* 0x04 (ActorObject +0x154) */
    s32 itemKey;           /* 0x08 */
    ActorScanEntry *entry; /* 0x0C */
    s32 category;          /* 0x10 */
    s32 itemNumber;        /* 0x14 */
    s32 quantity;          /* 0x18 */
    u8 *table;             /* 0x1C */
    s32 modelClass;        /* 0x20 */
    s32 labelText;         /* 0x24 */
    s32 modelPayload;      /* 0x28 */
    f32 scale;             /* 0x2C */
} ActorScanBlock;

/* The request of pickupCreate: key from argument 1 of setNumber. */
typedef struct ActorScanRequest {
    s32 scanFromIndex; /* 0x00 */
    s32 scanMode;      /* 0x04 */
    s32 itemKey;       /* 0x08 */
    s32 found;         /* 0x0C */
} ActorScanRequest;

/* The pickup slot: +0x00 actorFlags, +0x1C table, +0x24 actor, +0x2C id, +0x150 pickup block. */
typedef struct ActorObject {
    s32 actorFlags; /* 0x00 */
    unsigned char unmodeled_04[0x10 - 0x04];
    s32 stateWord; /* 0x10 */
    unsigned char unmodeled_14[0x1C - 0x14];
    u8 *table; /* 0x1C */
    unsigned char unmodeled_20[0x24 - 0x20];
    DisplayModelState *displayState; /* 0x24 */
    s32 lastScanIndex;               /* 0x28 */
    s32 id;                          /* 0x2C */
    unsigned char unmodeled_30[0x134 - 0x30];
    f32 halfScale; /* 0x134 */
    unsigned char unmodeled_138[0x150 - 0x138];
    ActorScanBlock scanBlock; /* 0x150 */
} ActorObject;

extern unsigned char x3_pickupUpdateLying[];
extern unsigned char x3_pickupArmFloat[];
extern unsigned char x3_pickupArmBounce[];
extern unsigned char x3_pickupArmWake[];
ActorScanEntry *x3_pickupEntryFind(s32 itemKey);
s32 x3_bitmapSecondTestBit(s32 bit);
ActorObject *x3_RgDispModelAlloc(s32 index);
DisplayModelState *x3_XenoActorAlloc(void);
void x3_mapUnitRelease(ActorObject *actor);
void x3_actorModelLocate(DisplayModelState *state, s32 labelText);
u8 *x3_pickupNameGet();
s32 x3_pickupModelClassGet();
s32 x3_pickupLabelGet(s32 modelClass);
s32 x3_pickupModelGet(s32 modelClass);
void x3_pickupBindGround(ActorObject *actor, s32 id);

/* Creates a pickup (kind 0x400, native setNumber): looks up the item key in the item table, fails for an unknown key or
 * a mode above 3, reports "not found" (found = 0) when the item key is already marked in the pickup bitmap, otherwise
 * fills the pickup block and a small actor and binds it to the ground; returns 0 on failure, 1 on success. */
s32 x3_pickupCreate(ActorScanRequest *lookupRequest) {
    u8 *handlers[4] = {x3_pickupUpdateLying, x3_pickupArmFloat, x3_pickupArmBounce, x3_pickupArmWake};
    ActorScanEntry *scanEntry;
    ActorObject *actor;
    ActorScanBlock *actorScanBlock;
    DisplayModelState *displayState;
    f32 *halfScaleX;
    u8 *scanTable;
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
    scanTable = handlers[lookupRequest->scanMode];
    actor->stateWord = 0x400;
    actor->table = scanTable;
    actor->lastScanIndex = scanFromIndex;
    actor->halfScale = 0.5f * scale;
    if ((s8)scanEntry->flags & 1) {
        actor->actorFlags |= 0x100;
    }
    actorScanBlock = &actor->scanBlock;
    actorScanBlock->flags = (s8)scanEntry->flags;
    actorScanBlock->mode = lookupRequest->scanMode;
    actorScanBlock->itemKey = lookupRequest->itemKey;
    actorScanBlock->entry = scanEntry;
    actorScanBlock->category = scanEntry->tableIndex;
    actorScanBlock->itemNumber = scanEntry->itemNumber;
    actorScanBlock->quantity = scanEntry->quantity;
    actorScanBlock->table = x3_pickupNameGet(actorScanBlock->category, actorScanBlock->itemNumber);
    actorScanBlock->modelClass = x3_pickupModelClassGet(actorScanBlock->category, actorScanBlock->itemNumber);
    actorScanBlock->labelText = x3_pickupLabelGet(actorScanBlock->modelClass);
    actorScanBlock->modelPayload = x3_pickupModelGet(actorScanBlock->modelClass);
    actorScanBlock->scale = scale;
    switch (actorScanBlock->mode) {
    case 0: break;
    case 1:
    case 2:
    case 3: actor->actorFlags |= 8; break;
    }
    displayState = x3_XenoActorAlloc();
    actor->displayState = displayState;
    if (displayState == 0) {
        x3_mapUnitRelease(actor);
        return 0;
    }
    halfScaleX = &displayState->halfScaleX;
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(halfScaleX));
    displayState->stateWord04 = 0;
    *halfScaleX = displayState->halfScaleY = displayState->baseScale = 0.5f * scale;
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(displayState->unmodeled_020));
    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(displayState->unmodeled_050));
    __asm__ __volatile__("mfc1 $8, %1\n"
                         "qmtc2 $8, $vf1\n"
                         "vaddx.xyz $vf2xyz, $vf0xyz, $vf1x\n"
                         "vmove.w $vf2w, $vf0w\n"
                         "sqc2 $vf2, 0(%0)\n"
                         :
                         : "r"(displayState->unmodeled_080), "f"(scale)
                         : "$8");
    x3_actorModelLocate(displayState, actorScanBlock->modelPayload);
    x3_pickupBindGround(actor, -1);
    lookupRequest->found = 1;
    return 1;
}

/* Ground binder of kind 0x400 (pickups, bits 0, class 3): stores the id and, when the pickup has an actor, resets its
 * collision object, sets class 3 and binds the ground mesh with the owner radius. */
void x3_pickupBindGround(ActorObject *actor, s32 id) {
    f32 baseScale;
    MapRecordGroup *groundMesh;
    DisplayModelState *displayState;

    actor->id = id;
    displayState = actor->displayState;
    if (displayState != 0) {
        /* kept: displayState->collisionObject is the 0xA-byte head of the 0x30-byte MapCollisionObject the callee
         * writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)displayState->collisionObject);
        displayState->mode = 3;
        displayState->behaviourBits = 0;
        groundMesh = x3_mapRecordGroupFind(0x100, actor->id);
        baseScale = displayState->baseScale;
        displayState->scale = baseScale;
        displayState->groundMesh = groundMesh;
    }
}

/* Resets a pickup to the plain pickup handler (mode 0): clears bit 0x8 and sets 0x11000 in its flags, sets the pickup
 * mode to 0 and installs pickupUpdateLying. */
void x3_pickupResetHandler(ActorObject *actor) {
    s32 newActorFlags;

    newActorFlags = (actor->actorFlags & ~8) | 0x11000;
    actor->actorFlags = newActorFlags;
    actor->scanBlock.mode = 0;
    actor->table = x3_pickupUpdateLying;
}

u8 *x3_gIndexedTableFallback = (u8 *)"**unknown**";
u8 *x3_battleRecordNameByKind(s32 index);

/* Name text of the item (pickupNameGet): the literal "GOLD" for money (INDEXED_TABLE_GOLD), or the **unknown** fallback
 * when the lookup finds nothing. */
u8 *x3_pickupNameGet(s32 tableIndex) {
    u8 *selectedTable;

    if (tableIndex != INDEXED_TABLE_GOLD) {
        selectedTable = x3_battleRecordNameByKind(tableIndex + 1);
    } else {
        selectedTable = "GOLD";
    }
    return (selectedTable != 0) ? selectedTable : x3_gIndexedTableFallback;
}

s32 x3_battleEntryByteByKind(s32);

/* Model class of the item (pickupModelClassGet): the table count of the index plus 1 minus one, or 0x11 for money. */
s32 x3_pickupModelClassGet(s32 tableIndex) {
    if (tableIndex != INDEXED_TABLE_GOLD) {
        return x3_battleEntryByteByKind(tableIndex + 1) - 1;
    }
    return 0x11;
}

s32 x3_gIndexedValueFallback = (s32) "**unknown**";
s32 x3_stringTableGet(s32);

/* Label text of the item (pickupLabelGet): entry valueIndex + 0x4C of the message table, or the **unknown** fallback
 * when the lookup returns 0. */
s32 x3_pickupLabelGet(s32 valueIndex) {
    s32 lookedUpValue;

    lookedUpValue = x3_stringTableGet(valueIndex + 0x4C);
    return (lookedUpValue == 0) ? x3_gIndexedValueFallback : lookedUpValue;
}

s32 x3_residentFilePartGet(s32 modelClass);

/* The model of the item: the system payload of the model class (residentFilePartGet). */
s32 x3_pickupModelGet(s32 tableRowCount) {
    return x3_residentFilePartGet(tableRowCount);
}
