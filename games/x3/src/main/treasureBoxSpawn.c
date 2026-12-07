#include "common.h"

#include "quadword.h"
#include "shared.h"
#include "main/undulate.h"
typedef signed char s8;

typedef short s16;

typedef int s32;

typedef float f32;

typedef unsigned char u8;

typedef unsigned short u16;

typedef unsigned int u32;

/* Stored kind and flag words of a map unit slot; only the declared width matters. */
enum SlotKind {
    SLOT_KIND_NONE = 0,
    SLOT_KIND_CHILD_TABLE = 0x20000,
    SLOT_KIND_DESCRIPTOR = 0x200,
    SLOT_KIND_WIDTH = 0x7fffffff
};

enum SlotFlags { SLOT_FLAGS_NONE = 0, SLOT_FLAGS_WIDTH = 0x7fffffff };

/* The actor a map unit draws, allocated by XenoActorAlloc. */
typedef struct SpawnedModel {
    s32 unmodeled_00;
    s32 active; /* +0x04: set to 1 on creation */
    u8 unmodeled_08[8];
    union {
        Vector4 vector;
        s32 words[4];
    } extents;        /* +0x10: (size, size, size, half length in XZ) */
    Vector4 position; /* +0x20 */
    Vector4 unmodeled_30;
    Vector4 unmodeled_40;
    Vector4 rotation; /* +0x50 */
    Vector4 unmodeled_60;
    Vector4 unmodeled_70;
    Vector4 scale; /* +0x80 */
    s32 drawFlags; /* +0x90: bit 0x8 set on creation */
    u8 unmodeled_94[0x4ec - 0x94];
    s32 stateFlags; /* +0x4EC: low bits 3 set once loaded */
    u8 unmodeled_4F0[0x510 - 0x4f0];
    void *loadedResource; /* +0x510 */
    u8 unmodeled_514[0x6A0 - 0x514];
    u8 collisionObjectHead[0x0A]; /* +0x6A0 */
    s16 collisionBits;
    u8 unmodeled_6AC[0x6B3 - 0x6AC];
    s8 collisionProbeMode;
    u8 unmodeled_6B4[0x6BC - 0x6B4];
    MapRecordGroup *collisionBlock; /* +0x6BC */
    u8 unmodeled_6C0[0x6CC - 0x6C0];
    f32 savedScale; /* +0x6CC: copy of the scale at +0x1C */
} SpawnedModel;

/* Kind block of a child map part (kind 0x20000): one row of the child table of the game and its matrix. */
typedef struct ChildTableState {
    s32 rowIndex;
    u8 *tableRow; /* +0x4: row of the child table (112 bytes each) */
    Matrix4 *sourceMatrix;
    s32 unmodeled_0C;
    Matrix4 matrix;
} ChildTableState;

/* Kind block of a treasure box (kind 0x200): handler index, item key, item row, two model keys and the scale. */
typedef struct DescriptorResourceState {
    u16 descriptorFlags; /* +0x0: copy of the descriptor flags, bit 2 selects the second resource loader */
    s32 callbackIndex;   /* +0x4: row of the callback table */
    s32 descriptorKey;   /* +0x8 */
    struct SpawnDescriptor *descriptor;
    s32 resourceKeyA; /* +0x10 */
    s32 resourceKeyB; /* +0x14 */
    f32 scale;        /* +0x18 */
} DescriptorResourceState;

typedef struct SlotAttachHandles {
    s32 unmodeled_00;
    s32 attachHandle; /* +0x4: handle used by childPartAttachFind and cleared by treasureBoxReset */
} SlotAttachHandles;

/* Map unit slot allocated by RgDispModelAlloc (stride 0x230, see rg_dispmodel.c). */
typedef struct SpawnSlot {
    enum SlotFlags flags;
    u8 unmodeled_04[0xC];
    enum SlotKind kind; /* +0x10 */
    u8 unmodeled_14[8];
    void (*update)();    /* +0x1C */
    void (*release)();   /* +0x20 */
    SpawnedModel *model; /* +0x24 */
    s32 slotId;          /* +0x28 */
    s32 objectId;        /* +0x2C */
    s32 childHandle;     /* +0x30 */
    u8 unmodeled_34[0xc];
    Vector4 position; /* +0x40 */
    u8 unmodeled_50[0x10];
    Vector4 rotation; /* +0x60 */
    u8 unmodeled_70[0x134 - 0x70];
    f32 halfScale; /* +0x134 */
    u8 unmodeled_138[0x150 - 0x138];
    union {
        ChildTableState childTable;
        DescriptorResourceState descriptor;
        SlotAttachHandles attachHandles;
    } state; /* +0x150 */
} SpawnSlot;

typedef struct SpawnRequest {
    s32 slotId;
    s32 rowIndex;
    s32 key; /* used by treasureBoxCreate only */
} SpawnRequest;

typedef struct SpawnDescriptor {
    u8 unmodeled_00[2];
    s8 flags; /* bit 0 = large (scale 5.0), bit 1 = second loader */
    u8 unmodeled_03;
} SpawnDescriptor;

typedef struct SpawnCallbackTable {
    void (*update[3])();
} SpawnCallbackTable;

struct GameMatrixTable {
    u8 unmodeled_00[0x68];
    s32 firstMatrixOffset;
};

struct ActorVisibility {
    u8 unmodeled_00[0x310];
    unsigned int bits[1];
};

struct GameWorldTables {
    u8 unmodeled_000[0x830];
    struct ActorVisibility *visibility; /* +0x830 */
    u8 unmodeled_834[0xC94 - 0x834];
    s32 childCount;
    u8 *childTable;
    struct GameMatrixTable *matrixTable;
};

struct GameWorldTables *x3_stateBlockGet(void);
SpawnSlot *x3_RgDispModelAlloc(s32 flags);
SpawnedModel *x3_XenoActorAlloc(void);
void x3_mapUnitRelease(SpawnSlot *spawnSlot);
float x3_MMathCalcLengthXZ(const Vector4 *vector);
Vector4 *x3_MMathCalcAngleMatrixZ(Vector4 *outAngles, Matrix4 *matrix);
Matrix4 *x3_MMathRotateMatrixX(Matrix4 *outMatrix, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathRotateMatrixY(Matrix4 *outMatrix, Matrix4 *matrix, float angle);

s32 x3_childPartAttachFind(SpawnSlot *spawnSlot);
void x3_childPartRelease(SpawnSlot *spawnSlot);
void x3_childPartUpdate(void);

/* Stores the vector (1, 1, 1, 1) at destination: vmaxw takes the w lane of vf0, which is 1. */
static inline void SetVectorOne(Vector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Copies the 16-byte vector at source to destination with one lq/sq pair through $8. */
static inline void CopyVector(Vector4 *destination, Vector4 *source) {
    __asm__ __volatile__("lq $8, 0(%5)\n sq $8, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source), "m"(source->x), "m"(source->y), "m"(source->z), "m"(source->w)
                         : "$8");
}

/* Stores the translation column (the +0x30 vector) of the matrix at source into destination, with w set to 1. */
static inline void CopyMatrixTranslation(Vector4 *destination, Matrix4 *source) {
    __asm__ __volatile__("lqc2 $vf1, 0x30(%5)\n vmove.w $vf1, $vf0\n sqc2 $vf1, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "r"(source));
}

/* Creates a child part of the map model (kind 0x20000) for one named part of the map model: a 1 x 1 x 1 box actor at
 * the position of the part matrix with the empty update handler. */
s32 x3_childPartCreate(SpawnRequest *spawnRequest) {
    struct GameWorldTables *worldTables;
    SpawnSlot *spawnSlot;
    ChildTableState *childState;
    SpawnedModel *model;

    worldTables = x3_stateBlockGet();
    if (spawnRequest->rowIndex < 0 || spawnRequest->rowIndex >= worldTables->childCount) {
        return 0;
    }
    spawnSlot = x3_RgDispModelAlloc(spawnRequest->slotId);
    if (spawnSlot == 0) {
        return 0;
    }
    childState = &spawnSlot->state.childTable;
    spawnSlot->slotId = spawnRequest->slotId;
    spawnSlot->kind = SLOT_KIND_CHILD_TABLE;
    spawnSlot->update = x3_childPartUpdate;
    spawnSlot->release = x3_childPartRelease;
    childState->rowIndex = spawnRequest->rowIndex;
    childState->tableRow = worldTables->childTable + childState->rowIndex * 112;
    childState->sourceMatrix =
        (Matrix4 *)((u8 *)worldTables->matrixTable + worldTables->matrixTable->firstMatrixOffset) +
        spawnRequest->rowIndex;
    QuadwordCopyMatrixT0(childState->matrix, childState->sourceMatrix);
    model = x3_XenoActorAlloc();
    spawnSlot->model = model;
    if (model == 0) {
        x3_mapUnitRelease(spawnSlot);
        return 0;
    }
    model->active = 1;
    model->drawFlags |= 8;
    SetVectorOne(&model->extents.vector);
    model->extents.vector.w = x3_MMathCalcLengthXZ(&model->extents.vector) * 0.5f;
    CopyMatrixTranslation(&model->position, childState->sourceMatrix);
    x3_MMathCalcAngleMatrixZ(&model->rotation, childState->sourceMatrix);
    SetVectorOne(&model->scale);
    CopyVector(&spawnSlot->position, &model->position);
    CopyVector(&spawnSlot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(&childState->matrix, &childState->matrix, -model->rotation.y);
    x3_MMathRotateMatrixX(&childState->matrix, &childState->matrix, -model->rotation.x);
    if (x3_childPartAttachFind(spawnSlot) == 0) {
        x3_mapUnitRelease(spawnSlot);
        return 0;
    }
    return 1;
}

/* Release handler of a child part: sets the bit of the part in the visibility mask. */
void x3_childPartRelease(SpawnSlot *spawnSlot) {
    struct GameWorldTables *worldTables;
    s32 *bitIndex;
    s32 childBit;

    bitIndex = &spawnSlot->state.childTable.rowIndex;
    worldTables = x3_stateBlockGet();
    childBit = *bitIndex;
    worldTables->visibility->bits[childBit >> 5] |= 1 << (childBit & 0x1F);
}

/* Update handler that does nothing, used by child parts. */
void x3_childPartUpdate(void) {}

SpawnSlot *x3_RgDispModelNextByKind(s32 kind, SpawnSlot *from);
void x3_RgDispModelSetOwner(SpawnSlot *owner, SpawnSlot *child);

/* Finds the breakable part (kind 0x10) whose name is a prefix of the name of the child (strncmp returns 0) and links
 * the child to it, so it follows the parent and is released with it. */
s32 x3_childPartAttachFind(SpawnSlot *owner) {
    SpawnSlot *cursor;
    s32 ownerHandle;
    s32 childHandle;

    ownerHandle = owner->state.attachHandles.attachHandle;
    cursor = 0;
    for (;;) {
        cursor = x3_RgDispModelNextByKind(16, cursor);
        if (cursor == 0) {
            break;
        }
        if (cursor != owner) {
            childHandle = cursor->state.attachHandles.attachHandle;
            if (strncmp(ownerHandle, childHandle, strlen(childHandle)) == 0) {
                x3_RgDispModelSetOwner(owner, cursor);
                return 1;
            }
        }
    }
    return 0;
}

/* Stores the zero vector (vf0) at destination. */
static inline void ZeroVector(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

/* Stores (value, value, value, 1) at destination: the float goes through $8 into vf1, and vf0 supplies w. */
static inline void BroadcastScalarXYZ(Vector4 *destination, f32 value) {
    __asm__ __volatile__(
        "mfc1 $8, %5\n qmtc2 $8, $vf1\n vaddx.xyz $vf2, $vf0, $vf1x\n vmove.w $vf2, $vf0\n sqc2 $vf2, 0(%4)"
        : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
        : "r"(destination), "f"(value)
        : "$8");
}

void x3_treasureBoxUpdateStanding();
void x3_treasureBoxArmPopUp();
void x3_treasureBoxArmAppear();
const SpawnCallbackTable x3_gTreasureBoxHandlers = {
    {x3_treasureBoxUpdateStanding, x3_treasureBoxArmPopUp, x3_treasureBoxArmAppear},
};
extern u32 x3_gTreasureBoxOpenMotion[];
void x3_slotSetValueSelector();
void x3_slotApplyPendingFlags();
s32 x3_XenoActorRebuildBuffers();
s32 x3_actorModelLoad();
s32 x3_actorModelLocate();
SpawnDescriptor *x3_pickupEntryFind();
s32 x3_residentFilePartGet();
s32 x3_slotBindingClaim();
s32 x3_treasureBoxItemCreate();
void x3_treasureBoxBindGround(SpawnSlot *spawnSlot, s32 newId);
void x3_mapUnitCollisionSet(SpawnSlot *spawnSlot, s32 mode);

/* Creates a treasure box (kind 0x200, native setNumber): the item key is argument 3 and spawnRequest->rowIndex
 * (argument 4, 0 to 2) selects the handler from gTreasureBoxHandlers; the actor is a cube of 0.7 * scale with the
 * opening motion gTreasureBoxOpenMotion, handlers 1 and 2 make the box dormant, and treasureBoxItemCreate creates the
 * item inside. */
int x3_treasureBoxCreate(SpawnRequest *spawnRequest) {
    SpawnCallbackTable callbacks = x3_gTreasureBoxHandlers;
    SpawnDescriptor *descriptor;
    SpawnSlot *spawnSlot;
    SpawnedModel *model;
    f32 scale;
    s32 resourceLoaded;
    DescriptorResourceState *descriptorState;

    if ((u32)spawnRequest->rowIndex >= 3) {
        return 0;
    }
    descriptor = x3_pickupEntryFind(spawnRequest->key);
    if (descriptor == 0) {
        return 0;
    }
    scale = (descriptor->flags & 1) ? 5.0f : 1.0f;
    spawnSlot = x3_RgDispModelAlloc(spawnRequest->slotId);
    if (spawnSlot == 0) {
        return 0;
    }
    spawnSlot->update = callbacks.update[spawnRequest->rowIndex];
    spawnSlot->kind = SLOT_KIND_DESCRIPTOR;
    spawnSlot->slotId = spawnRequest->slotId;
    spawnSlot->halfScale = scale * 1.5f;
    if (descriptor->flags & 1) {
        spawnSlot->flags |= 0x100;
    }
    {
        descriptorState = &spawnSlot->state.descriptor;
        descriptorState->descriptorFlags = (s8)descriptor->flags;
        descriptorState->callbackIndex = spawnRequest->rowIndex;
        descriptorState->descriptorKey = spawnRequest->key;
        descriptorState->descriptor = descriptor;
        descriptorState->resourceKeyA = (descriptorState->descriptorFlags & 2) ? 0x2040188 : 0x2040187;
        descriptorState->resourceKeyB = x3_residentFilePartGet(0x17);
        descriptorState->scale = scale;
        model = x3_XenoActorAlloc();
        spawnSlot->model = model;
        if (model == 0) {
            x3_mapUnitRelease(spawnSlot);
            return 0;
        }
        ZeroVector(&model->extents.vector);
        model->active = 1;
        model->extents.vector.x = model->extents.vector.y = model->extents.vector.z = scale * 0.7f;
        model->extents.vector.w = x3_MMathCalcLengthXZ(&model->extents.vector) * 0.5f;
        ZeroVector(&model->position);
        ZeroVector(&model->rotation);
        BroadcastScalarXYZ(&model->scale, scale);
        if (descriptorState->descriptorFlags & 2) {
            resourceLoaded = x3_actorModelLoad(model, descriptorState->resourceKeyA);
        } else {
            resourceLoaded = x3_actorModelLocate(model, descriptorState->resourceKeyB);
        }
        if (resourceLoaded) {
            model->loadedResource = x3_gTreasureBoxOpenMotion;
        } else {
            model->loadedResource = 0;
        }
        x3_XenoActorRebuildBuffers(model);
        model->stateFlags |= 3;
        x3_treasureBoxBindGround(spawnSlot, -1);
        spawnSlot->childHandle = x3_slotBindingClaim(model);
        x3_slotSetValueSelector(spawnSlot->childHandle, 0);
        x3_slotApplyPendingFlags(spawnSlot->childHandle);
        switch (descriptorState->callbackIndex) {
        case 0: break;
        case 1:
        case 2:
            spawnSlot->flags |= 8;
            x3_mapUnitCollisionSet(spawnSlot, 0);
            break;
        }
        x3_treasureBoxItemCreate(spawnSlot);
        return 1;
    }
}

/* Ground binder of kind 0x200 (treasure boxes, bits 0, class 3): stores the id and, when the box has a model, rebuilds
 * its collision object with a 0x100 ground mesh for that id. */
void x3_treasureBoxBindGround(SpawnSlot *spawnSlot, s32 newId) {
    f32 scale;
    MapRecordGroup *collisionBlock;
    s32 storedOwnerId;
    SpawnedModel *model;

    storedOwnerId = newId;
    spawnSlot->objectId = storedOwnerId;
    model = spawnSlot->model;
    if (model != 0) {
        /* kept: collisionObjectHead is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)model->collisionObjectHead);
        model->collisionProbeMode = 3;
        model->collisionBits = 0;
        collisionBlock = x3_mapRecordGroupFind(0x100, spawnSlot->objectId);
        scale = model->extents.vector.w;
        model->savedScale = scale;
        model->collisionBlock = collisionBlock;
    }
}

void x3_treasureBoxUpdateStanding();

/* Resets a treasure box to its waiting handler (handler 0), with ground following and its collision on: flags 0x11000
 * with bit 0x8 cleared, a cleared attach handle and child state 1. */
void x3_treasureBoxReset(SpawnSlot *spawnSlot) {
    s32 updatedFlagBits;

    updatedFlagBits = (spawnSlot->flags & (~8)) | 0x11000;
    spawnSlot->update = x3_treasureBoxUpdateStanding;
    spawnSlot->state.attachHandles.attachHandle = 0;
    spawnSlot->flags = updatedFlagBits;
    x3_mapUnitCollisionSet(spawnSlot, 1);
}

unsigned int x3_gTreasureBoxOpenMotion[48] = {
    0x20434158u, 0x3FD9999Au, 0,  0x42160000u, 4,           0,         0,           0,          0,           0,
    0,           0,           80, 192,         192,         192,       192,         192,        192,         192,
    511,         16384,       0,  16384,       0,           16384,     0,           16384,      0,           16384,
    0,           16384,       0,  16384,       0x3F800000u, 16384,     0x3F800000u, 16384,      0x3F800000u, 0x10000u,
    0x10000u,    0x10020u,    2,  0x3E999864u, 0,           0x1E4002u, 0x3EB9A50Bu, 0x3FE429F9u};
