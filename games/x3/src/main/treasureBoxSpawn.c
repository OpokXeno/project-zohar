#include "common.h"

#include <string.h>
#include "quadword.h"
#include "shared.h"
#include "x3_sb_ref.h"
#include "main/undulate.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/mapUnitKinds.h"

/* The request of childPartCreate and treasureBoxCreate (natives setNumber). */
typedef struct SpawnRequest {
    s32 slotId;
    s32 rowIndex;
    s32 key; /* used by treasureBoxCreate only */
} SpawnRequest;

RgDispModel *x3_RgDispModelAlloc(s32 flags);
XenoActor *x3_XenoActorAlloc(void);
float x3_MMathCalcLengthXZ(const Vector4 *vector);
Vector4 *x3_MMathCalcAngleMatrixZ(Vector4 *outAngles, Matrix4 *matrix);
Matrix4 *x3_MMathRotateMatrixX(Matrix4 *outMatrix, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathRotateMatrixY(Matrix4 *outMatrix, Matrix4 *matrix, float angle);

s32 x3_childPartAttachFind(RgDispModel *spawnSlot);
void x3_childPartRelease(RgDispModel *spawnSlot);
void x3_childPartUpdate(RgDispModel *spawnSlot);

/* Creates a child part of the map model (kind 0x20000) for one named part of the map model: a 1 x 1 x 1 box actor at
 * the position of the part matrix with the empty update handler. */
s32 x3_childPartCreate(SpawnRequest *spawnRequest) {
    GameStateBlock *worldTables;
    RgDispModel *spawnSlot;
    ChildPartKindBlock *childState;
    XenoActor *model;

    worldTables = x3_stateBlockGet();
    if (spawnRequest->rowIndex < 0 || spawnRequest->rowIndex >= worldTables->subSceneRecordCount) {
        return 0;
    }
    spawnSlot = x3_RgDispModelAlloc(spawnRequest->slotId);
    if (spawnSlot == 0) {
        return 0;
    }
    childState = &spawnSlot->block.childPart;
    spawnSlot->lookupKey = spawnRequest->slotId;
    spawnSlot->spawnKind = 0x20000;
    spawnSlot->update = x3_childPartUpdate;
    spawnSlot->release = x3_childPartRelease;
    childState->rowIndex = spawnRequest->rowIndex;
    childState->tableRow = worldTables->subSceneRecords + childState->rowIndex * 112;
    childState->sourceMatrix =
        (Matrix4 *)((u8 *)worldTables->subSceneData + worldTables->subSceneData->matrixTableOffset) +
        spawnRequest->rowIndex;
    QuadwordCopyMatrixT0(childState->matrix, childState->sourceMatrix);
    model = x3_XenoActorAlloc();
    spawnSlot->actor = model;
    if (model == 0) {
        x3_mapUnitRelease(spawnSlot);
        return 0;
    }
    model->shape = 1;
    model->drawFlags |= 8;
    /* the extents (1, 1, 1, 1): vmaxw.xyzw vf1, vf0, vf0w / sqc2 vf1, extents */
    MapUnitSetOne(&model->extents);
    model->extents.w = x3_MMathCalcLengthXZ(&model->extents) * 0.5f;
    /* the position is the translation row of the part matrix with w = 1:
     *   lqc2 vf1, 0x30(matrix) / vmove.w vf1, vf0 / sqc2 vf1, position */
    zgs_vec_store(&model->position, zgs_vec_with_w(zgs_vec_row(*childState->sourceMatrix, 3), 1.0f));
    x3_MMathCalcAngleMatrixZ((Vector4 *)&model->rotation, childState->sourceMatrix);
    MapUnitSetOne(&model->scale);
    /* lq $8, 0(source) / sq $8, 0(destination) */
    QuadwordCopyT0(&spawnSlot->position, &model->position);
    QuadwordCopyT0(&spawnSlot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(&childState->matrix, &childState->matrix, -model->rotation.y);
    x3_MMathRotateMatrixX(&childState->matrix, &childState->matrix, -model->rotation.x);
    if (x3_childPartAttachFind(spawnSlot) == 0) {
        x3_mapUnitRelease(spawnSlot);
        return 0;
    }
    return 1;
}

/* Release handler of a child part: sets the bit of the part in the visibility mask. */
void x3_childPartRelease(RgDispModel *spawnSlot) {
    GameStateBlock *worldTables;
    s32 *bitIndex;
    s32 childBit;

    bitIndex = &spawnSlot->block.childPart.rowIndex;
    worldTables = x3_stateBlockGet();
    childBit = *bitIndex;
    worldTables->stageModel->subVisibility[childBit >> 5] |= 1 << (childBit & 0x1F);
}

/* Update handler that does nothing, used by child parts. */
void x3_childPartUpdate(RgDispModel *spawnSlot) {}

void x3_RgDispModelSetOwner(RgDispModel *owner, RgDispModel *child);

/* Finds the breakable part (kind 0x10) whose name is a prefix of the name of the child (strncmp returns 0) and links
 * the child to it, so it follows the parent and is released with it. The names are the first bytes of the part rows. */
s32 x3_childPartAttachFind(RgDispModel *owner) {
    RgDispModel *cursor;
    const char *ownerHandle;
    const char *childHandle;

    ownerHandle = (const char *)owner->block.childPart.tableRow;
    cursor = 0;
    for (;;) {
        cursor = x3_RgDispModelNextByKind(16, cursor);
        if (cursor == 0) {
            break;
        }
        if (cursor != owner) {
            childHandle = (const char *)cursor->block.breakablePart.tableRow;
            if (strncmp(ownerHandle, childHandle, strlen(childHandle)) == 0) {
                x3_RgDispModelSetOwner(owner, cursor);
                return 1;
            }
        }
    }
    return 0;
}

void x3_treasureBoxUpdateStanding(RgDispModel *slot);
void x3_treasureBoxArmPopUp(RgDispModel *slot);
void x3_treasureBoxArmAppear(RgDispModel *slot);
/* The handler of each row of the box kind: the original kept the three functions in a table of its own. */
static void (*const gTreasureBoxHandlers[3])(RgDispModel *) = {x3_treasureBoxUpdateStanding, x3_treasureBoxArmPopUp,
                                                              x3_treasureBoxArmAppear};
extern u32 x3_gTreasureBoxOpenMotion[];
void x3_slotSetValueSelector(s32 value, s32 mode);
void x3_slotApplyPendingFlags(s32 value);
s32 x3_slotBindingClaim(s32 channelId);
s32 x3_XenoActorRebuildBuffers(XenoActor *actor);
s32 x3_actorModelLoad(XenoActor *model, s32 blockValue);
s32 x3_actorModelLocate(XenoActor *model, void *payloadBlock);
const PickupEntry *x3_pickupEntryFind(s32 key);
void *x3_residentFilePartGet(s32 index);
s32 x3_treasureBoxItemCreate(RgDispModel *slot);
void x3_treasureBoxBindGround(RgDispModel *spawnSlot, s32 newId);
s32 x3_mapUnitCollisionSet(RgDispModel *spawnSlot, s32 mode);

/* Creates a treasure box (kind 0x200, native setNumber): the item key is argument 3 and spawnRequest->rowIndex
 * (argument 4, 0 to 2) selects the handler from gTreasureBoxHandlers, the actor is a cube of 0.7 * scale with the
 * opening motion gTreasureBoxOpenMotion, handlers 1 and 2 make the box dormant, and treasureBoxItemCreate creates the
 * item inside. */
int x3_treasureBoxCreate(SpawnRequest *spawnRequest) {
    const PickupEntry *descriptor;
    RgDispModel *spawnSlot;
    XenoActor *model;
    f32 scale;
    s32 resourceLoaded;
    TreasureBoxKindBlock *descriptorState;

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
    spawnSlot->update = gTreasureBoxHandlers[spawnRequest->rowIndex];
    spawnSlot->spawnKind = 0x200;
    spawnSlot->lookupKey = spawnRequest->slotId;
    spawnSlot->halfScale0 = scale * 1.5f;
    if (descriptor->flags & 1) {
        spawnSlot->modelFlags |= 0x100;
    }
    {
        descriptorState = &spawnSlot->block.treasureBox;
        descriptorState->flags = (s8)descriptor->flags;
        descriptorState->handlerIndex = spawnRequest->rowIndex;
        descriptorState->itemKey = spawnRequest->key;
        descriptorState->entry = descriptor;
        descriptorState->modelKey = (descriptorState->flags & 2) ? 0x2040188 : 0x2040187;
        descriptorState->modelPayload = x3_residentFilePartGet(0x17);
        descriptorState->scale = scale;
        model = x3_XenoActorAlloc();
        spawnSlot->actor = model;
        if (model == 0) {
            x3_mapUnitRelease(spawnSlot);
            return 0;
        }
        /* the extents, the position and the rotation were cleared with a store of vf0 (0, 0, 0, 1) */
        zgs_vec_store(&model->extents, zgs_vec_origin());
        model->shape = 1;
        model->extents.x = model->extents.y = model->extents.z = scale * 0.7f;
        model->extents.w = x3_MMathCalcLengthXZ(&model->extents) * 0.5f;
        zgs_vec_store(&model->position, zgs_vec_origin());
        zgs_vec_store(&model->rotation, zgs_vec_origin());
        /* the scale (scale, scale, scale, 1.0): the original broadcast the scalar through the coprocessor
         *   mfc1 $8, value / qmtc2 $8, $vf1 / vaddx.xyz $vf2, $vf0, $vf1x / vmove.w $vf2, $vf0 / sqc2 $vf2, 0(dest) */
        MapUnitSetUniform(&model->scale, scale);
        if (descriptorState->flags & 2) {
            resourceLoaded = x3_actorModelLoad(model, descriptorState->modelKey);
        } else {
            resourceLoaded = x3_actorModelLocate(model, descriptorState->modelPayload);
        }
        if (resourceLoaded) {
            model->rsrc[XAct_Rsrc_3] = x3_gTreasureBoxOpenMotion;
        } else {
            model->rsrc[XAct_Rsrc_3] = 0;
        }
        x3_XenoActorRebuildBuffers(model);
        model->resetFlags |= 3;
        x3_treasureBoxBindGround(spawnSlot, -1);
        spawnSlot->modelId = x3_slotBindingClaim(x3_sb_ref(model));
        x3_slotSetValueSelector(spawnSlot->modelId, 0);
        x3_slotApplyPendingFlags(spawnSlot->modelId);
        switch (descriptorState->handlerIndex) {
        case 0: break;
        case 1:
        case 2:
            spawnSlot->modelFlags |= 8;
            x3_mapUnitCollisionSet(spawnSlot, 0);
            break;
        }
        x3_treasureBoxItemCreate(spawnSlot);
        return 1;
    }
}

/* Ground binder of kind 0x200 (treasure boxes, bits 0, class 3): stores the id and, when the box has a model, rebuilds
 * its collision object with a 0x100 ground mesh for that id. */
void x3_treasureBoxBindGround(RgDispModel *spawnSlot, s32 newId) {
    f32 scale;
    MapRecordGroup *collisionBlock;
    s32 storedOwnerId;
    XenoActor *model;

    storedOwnerId = newId;
    spawnSlot->id = storedOwnerId;
    model = spawnSlot->actor;
    if (model != 0) {
        x3_mapCollisionObjectInit(model->collision);
        model->collision->wallClass = 3;
        model->collision->bits = 0;
        collisionBlock = x3_mapRecordGroupFind(0x100, spawnSlot->id);
        scale = model->extents.w;
        model->collision->radius = scale;
        model->collision->block = collisionBlock;
    }
}

/* Resets a treasure box to its waiting handler (handler 0), with ground following and its collision on: flags 0x11000
 * with bit 0x8 cleared, a cleared handler row and child state 1. */
void x3_treasureBoxReset(RgDispModel *spawnSlot) {
    s32 updatedFlagBits;

    updatedFlagBits = (spawnSlot->modelFlags & (~8)) | 0x11000;
    spawnSlot->update = x3_treasureBoxUpdateStanding;
    spawnSlot->block.treasureBox.handlerIndex = 0;
    spawnSlot->modelFlags = updatedFlagBits;
    x3_mapUnitCollisionSet(spawnSlot, 1);
}

unsigned int x3_gTreasureBoxOpenMotion[48] = {
    0x20434158u, 0x3FD9999Au, 0,  0x42160000u, 4,           0,         0,           0,          0,           0,
    0,           0,           80, 192,         192,         192,       192,         192,        192,         192,
    511,         16384,       0,  16384,       0,           16384,     0,           16384,      0,           16384,
    0,           16384,       0,  16384,       0x3F800000u, 16384,     0x3F800000u, 16384,      0x3F800000u, 0x10000u,
    0x10000u,    0x10020u,    2,  0x3E999864u, 0,           0x1E4002u, 0x3EB9A50Bu, 0x3FE429F9u};
