#include "common.h"
#include "main/undulate.h"

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* The map unit slot returned by RgDispModelAlloc (its kind at +0x10 is 0x80 here; the source called it childAllocSize).
 */
typedef struct ActorOwner {
    u8 unmodeled_00[0x10];
    s32 kind; /* 0x10: 128 */
    u8 unmodeled_14[0x1C - 0x14];
    void (*callback)(void); /* 0x1C: invisibleActorUpdate */
    u8 unmodeled_20[0x24 - 0x20];
    void *child;      /* 0x24 */
    s32 unmodeled_28; /* 0x28: the first word of the argument */
    s32 handleId;     /* 0x2C */
    s32 selector;     /* 0x30 */
} ActorOwner;

/* The actor block returned by XenoActorAlloc and initialised here. */
typedef struct ActorBlock {
    u8 unmodeled_00[4];
    f32 zeroedFloat04; /* 0x04 */
    u8 unmodeled_08[0x10 - 0x08];
    f32 extentX; /* 0x10 */
    f32 extentY; /* 0x14 */
    u8 unmodeled_18[0x1C - 0x18];
    f32 extentW; /* 0x1C */
    u8 unmodeled_20[0x90 - 0x20];
} ActorBlock;

void x3_invisibleActorUpdate(void);
void x3_invisibleActorBindGround(ActorOwner *self, s32 handleId);
void x3_mapUnitRelease(ActorOwner *owner);
ActorOwner *x3_RgDispModelAlloc(s32 value);
ActorBlock *x3_XenoActorAlloc(void);
s32 x3_slotBindingClaim(ActorBlock *actorBlock);
void x3_slotSetValueSelector(s32 value, s32 mode);
void x3_slotApplyPendingFlags(s32 value);

/* Creates the invisible actor unit (kind 0x80): a map unit with an actor but no model (a cylinder of 0.64 x 1.5 at the
 * origin), the no-op update handler, ground binding through invisibleActorBindGround and a registration in the stream
 * binding table; returns 0 when no slot or actor is free. */
s32 x3_invisibleActorCreate(s32 *slotRequest) {
    ActorOwner *owner;
    ActorBlock *actorBlock;
    s32 actorBlockSize;
    s32 spawnKind;
    f32 actorExtent;
    u8 *scaleVector;
    s32 handleId;

    owner = x3_RgDispModelAlloc(*slotRequest);
    if (owner == 0) {
        return 0;
    }

    spawnKind = *slotRequest;
    actorBlockSize = 128;
    owner->kind = actorBlockSize;
    owner->callback = x3_invisibleActorUpdate;
    owner->unmodeled_28 = spawnKind;
    actorBlock = x3_XenoActorAlloc();
    owner->child = actorBlock;
    if (actorBlock == 0) {
        x3_mapUnitRelease(owner);
        return 0;
    }
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(actorBlock->unmodeled_00 + 0x10) : "memory");
    actorBlock->zeroedFloat04 = 0.0f;
    actorExtent = 0.64f;
    actorBlock->extentX = actorExtent;
    actorBlock->extentY = 1.5f;
    actorBlock->extentW = actorExtent;
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(actorBlock->unmodeled_00 + 0x20) : "memory");
    __asm__ __volatile__("sqc2 vf0, 0(%0)" : : "r"(actorBlock->unmodeled_00 + 0x50) : "memory");
    scaleVector = actorBlock->unmodeled_00 + 0x80;
    __asm__ __volatile__("vmaxw.xyzw vf1, vf0, vf0w" : : : "memory");
    __asm__ __volatile__("sqc2 vf1, 0(%0)" : : "r"(scaleVector) : "memory");
    do {
        handleId = -1;
        x3_invisibleActorBindGround(owner, handleId);
    } while (0);
    owner->selector = x3_slotBindingClaim(actorBlock);
    x3_slotSetValueSelector(owner->selector, 0);
    x3_slotApplyPendingFlags(owner->selector);
    return 1;
}

typedef signed char s8;

typedef short s16;

/* The actor of the unit, reached from the slot at +0x24: its collision object sits at +0x6A0 (behaviour bits +0x6AA,
 * class +0x6B3, ground mesh +0x6BC, owner radius +0x6CC). */
typedef struct ActorChild {
    u8 unk_00[0x10];
    f32 baseScale; /* 0x10 */
    u8 unk_14[0x6A0 - 0x14];
    u8 collisionBlock[0x6AA - 0x6A0]; /* 0x6A0, passed to mapCollisionObjectInit */
    s16 behaviourBits;                /* 0x6AA */
    u8 unk_6AC[0x6B3 - 0x6AC];
    s8 collisionClass; /* 0x6B3 */
    u8 unk_6B4[0x6BC - 0x6B4];
    MapRecordGroup *groundMesh; /* 0x6BC */
    u8 unk_6C0[0x6CC - 0x6C0];
    f32 ownerRadius; /* 0x6CC */
} ActorChild;

/* The unit slot: actor pointer at +0x24, stored state value at +0x2C. */

/* Ground binder of kind 0x80 (invisible actors, bits 0x103, class 3): stores the id and, when the unit has an actor,
 * rebuilds its collision object with the owner radius. */
void x3_invisibleActorBindGround(ActorOwner *self, s32 handleId) {
    f32 baseScale;
    MapRecordGroup *groundMesh;
    s32 storedHandleId;
    ActorChild *child;

    storedHandleId = handleId;
    self->handleId = storedHandleId;
    child = self->child;
    if (child != 0) {
        /* kept: child->collisionBlock is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)child->collisionBlock);
        child->behaviourBits = 0x103;
        child->collisionClass = 3;
        groundMesh = x3_mapRecordGroupFind(0x100, self->handleId);
        baseScale = child->baseScale;
        child->ownerRadius = baseScale;
        child->groundMesh = groundMesh;
    }
}

/* The update handler of the invisible actor: does nothing. */
void x3_invisibleActorUpdate(void) {}

typedef struct SectionOwner {
    u8 unk_00[0x504];
    u8 *sectionA; /* 0x504 */
    u8 *sectionB; /* 0x508 */
    u8 *sectionC; /* 0x50C */
    u8 unk_510[0x514 - 0x510];
    u8 *sectionE; /* 0x514 */
    u8 unk_518[0x530 - 0x518];
    u8 *sectionD; /* 0x530 */
} SectionOwner;

void *x3_poolBlockFindByTag(void *fromBlock, s32 fieldNumber, s32 wantedValue, s32 fieldMask);
s32 x3_poolBlockTagWordGet(void *payloadAddr, s32 fieldNumber);
/* Finds the resource of the payload block and stores its four section pointers (model, motion data, auxiliary tables)
 * where marked present. */
s32 x3_actorModelLocate(SectionOwner *self, void *payloadBlock);

/* Gives an actor its model: looks the resource key up in the resource pool (tag 1 first, then tag 0) and stores the
 * four sections (+0x504, +0x508, +0x50C, +0x530). */
s32 x3_actorModelLoad(SectionOwner *self, s32 blockValue) {
    void *handle;

    self->sectionA = 0;
    self->sectionB = 0;
    self->sectionC = 0;
    self->sectionD = 0;
    if (blockValue == 0) {
        return 1;
    }
    handle = x3_poolBlockFindByTag(0, 1, blockValue, -1);
    if (handle == 0) {
        handle = x3_poolBlockFindByTag(0, 0, blockValue, -1);
        if (handle == 0) {
            return 0;
        }
    }
    if (x3_poolBlockTagWordGet(handle, 0) == 0) {
        return 0;
    }
    return x3_actorModelLocate(self, handle);
}

typedef struct PayloadSection {
    s32 sectionOffset; /* from the payload sectionTable */
    s32 present;       /* nonzero when the section is stored */
} PayloadSection;

typedef struct PayloadBlock {
    PayloadSection section[4];
} PayloadBlock;

s32 x3_xcLocatePayload(PayloadBlock **out, void *handle);

/* Finds the resource without storing it: reads the section table of the payload block and stores each present section
 * pointer (absent sections stay 0). */
s32 x3_actorModelLocate(SectionOwner *self, void *payloadBlock) {
    PayloadBlock *sectionTable;

    self->sectionA = 0;
    self->sectionB = 0;
    self->sectionC = 0;
    self->sectionD = 0;
    if (x3_xcLocatePayload(&sectionTable, payloadBlock) == 0) {
        return 0;
    }
    if (sectionTable->section[0].present != 0) {
        self->sectionA = (u8 *)sectionTable + sectionTable->section[0].sectionOffset;
    }
    if (sectionTable->section[1].present != 0) {
        self->sectionB = (u8 *)sectionTable + sectionTable->section[1].sectionOffset;
    }
    if (sectionTable->section[2].present != 0) {
        self->sectionC = (u8 *)sectionTable + sectionTable->section[2].sectionOffset;
    }
    if (sectionTable->section[3].present != 0) {
        self->sectionD = (u8 *)sectionTable + sectionTable->section[3].sectionOffset;
    }
    return 1;
}

void x3_srsStartResourceLoad(void *payload, s32 zero);

/* Adds the further section (+0x514) from a second resource and, when flag is set, starts the loading of the textures
 * that section 2 needs (srsStartResourceLoad). */
s32 x3_actorModelSectionELoad(SectionOwner *self, s32 blockValue, s32 flag) {
    PayloadBlock *sectionTable;
    void *handle;

    self->sectionE = 0;
    if (blockValue == 0) {
        return 1;
    }
    handle = x3_poolBlockFindByTag(0, 1, blockValue, -1);
    if (handle == 0) {
        handle = x3_poolBlockFindByTag(0, 0, blockValue, -1);
        if (handle == 0) {
            return 0;
        }
    }
    if (x3_poolBlockTagWordGet(handle, 0) == 0) {
        return 0;
    }
    if (x3_xcLocatePayload(&sectionTable, handle) == 0) {
        return 0;
    }
    if (sectionTable->section[0].present != 0) {
        self->sectionE = (u8 *)sectionTable + sectionTable->section[0].sectionOffset;
    }
    if (flag == 0) {
        return 1;
    }
    if (sectionTable->section[1].present != 0) {
        x3_srsStartResourceLoad((u8 *)sectionTable + sectionTable->section[1].sectionOffset, 0);
    }
    return 1;
}
