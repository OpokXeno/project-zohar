#include "common.h"

#include "shared.h"
#include "main/gameLoop.h"
#include "main/m_math.h"
#include "main/mapUnitKinds.h"
#include "main/rg_dispmodel.h"
#include "main/stageState.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "quadword.h"
#include "vu0_macro.h"

#include "x3_sb_ref.h"

#include "main/sbNativeOwners.h"
typedef int s32;

typedef float f32;

/* Port: the units of this file are the map unit records of main/rg_dispmodel.h with their kind blocks
 * (main/mapUnitKinds.h), and their actors the XenoActor records. The original reached both through views of fixed
 * offsets, which do not hold once the records keep real pointers. */

typedef struct SpawnRequest {
    u32 kind;  /* +0x00 */
    s32 state; /* +0x04 */
    unsigned char unmodeled_08[0x10 - 0x08];
    AlignedVector4 position; /* +0x10 */
    AlignedVector4 offset;   /* +0x20 */
    f32 extent;              /* +0x30 */
    f32 sinCos;              /* +0x34 */
    f32 angle;               /* +0x38 */
} SpawnRequest;

RgDispModel *x3_RgDispModelAlloc(s32 key);
void x3_locatorUpdate(RgDispModel *model);
void x3_locatorRecordSetPoints(LocatorRecord *locator, AlignedVector4 *pointA, AlignedVector4 *pointB);
void x3_locatorRecordSetKind(LocatorRecord *locator, s32 triggerKind);
void x3_locatorRecordSetButtonMask(LocatorRecord *locator, s32 buttonMask);
void x3_locatorRecordSetHalfHeight(LocatorRecord *locator, f32 extent);
void x3_locatorRecordSetFacing(LocatorRecord *locator, f32 angle);
void x3_locatorRecordSetFanAngle(LocatorRecord *locator, f32 angle);

/* destination = left - right on xyz (the vector unit's vsub.xyz); the stored w lane is left's w. */
static inline void spawnVectorSubtract(AlignedVector4 *destination, AlignedVector4 *left, AlignedVector4 *right) {
    AlignedVector4 difference;

    difference.x = left->x - right->x;
    difference.y = left->y - right->y;
    difference.z = left->z - right->z;
    difference.w = left->w;
    *destination = difference;
}

/* Creates a locator (kind 0x1000, native setLocator): an invisible area trigger, a unit with no actor whose position is
 * the first point; the kind block holds the 0x40-byte locator record (two points, trigger kind, angle with sine and
 * cosine, half height). Nothing moves. */
s32 x3_locatorCreate(SpawnRequest *spawnRequest) {
    RgDispModel *model;
    LocatorRecord *locator;
    s32 modelKind;

    model = x3_RgDispModelAlloc(spawnRequest->kind);
    if (model == 0) {
        return 0;
    }
    modelKind = spawnRequest->kind;
    model->spawnKind = 0x1000;
    model->update = x3_locatorUpdate;
    model->lookupKey = modelKind;
    QuadwordCopyT0(&model->position, &spawnRequest->position);
    locator = &model->block.locator;
    /* The difference of the two points goes to the quadword after the record (+0x190 of the console's unit). */
    spawnVectorSubtract(&model->block.room[sizeof(LocatorRecord) / sizeof(AlignedVector4)], &spawnRequest->offset,
                        &spawnRequest->position);
    memset(locator, 0, sizeof(LocatorRecord));
    x3_locatorRecordSetPoints(locator, &spawnRequest->position, &spawnRequest->offset);
    x3_locatorRecordSetKind(locator, spawnRequest->state);
    x3_locatorRecordSetButtonMask(locator, 0x20);
    x3_locatorRecordSetFanAngle(locator, spawnRequest->angle);
    x3_locatorRecordSetFacing(locator, spawnRequest->sinCos);
    x3_locatorRecordSetHalfHeight(locator, spawnRequest->extent);
    return 1;
}

/* Makes locator the record that locatorTriggerTest reads (src/main/locatorTrigger.c). */
void x3_locatorFrameSet(LocatorRecord *locator);
s32 x3_locatorTriggerTest(XenoActor *actor, AlignedVector4 *previousPosition, float scale);

/* Locator update: makes its record the current one and returns at once while loop flag 0x800 or unit flag 0x800 is
 * set; otherwise tests every character (kind mask 0x7) with locatorTriggerTest, scale 5.0 for an E.S. character (flag
 * 0x100), and sends event 1 to the place script on a match. The player (the unit of key 0) takes part only with flag
 * 0x400000 set and in movement mode 0. */
void x3_locatorUpdate(RgDispModel *locatorModel) {
    RgDispModel *displayModel;
    RgDispModel *ownerModel;
    float scale;

    displayModel = 0;
    ownerModel = x3_RgDispModelFindByKey(0);
    x3_locatorFrameSet(&locatorModel->block.locator);
    if (x3_gGameLoopRuntimeStorage.loopFlags & 0x800) {
        return;
    }
    if (locatorModel->modelFlags & 0x800) {
        return;
    }
    for (; (displayModel = x3_RgDispModelNextByKind(7, displayModel)) != 0;) {
        if (displayModel == ownerModel) {
            if (!(displayModel->modelFlags & 0x400000)) {
                continue;
            }
            if (displayModel->block.player.mode != 0) {
                continue;
            }
        }
        if (displayModel->modelFlags & 0x100) {
            scale = 5.0f;
        } else {
            scale = 1.0f;
        }
        if (x3_locatorTriggerTest(displayModel->actor, &displayModel->prevPosition, scale) != 0) {
            if (displayModel == ownerModel) {
                displayModel->stateBits |= 2;
            }
            x3_sbEventMessagePost(1, displayModel->lookupKey, locatorModel->lookupKey);
        }
    }
}

/* The output of actorExtentShapeFromName (ActorExtentShape of src/main/mapUnitTables.c): 32-bit words only. */
typedef struct SpawnDecodeOut {
    s32 modelKind;
    s32 unmodeled_04[3];
    Vector4 extents;
    s32 shakeClass;
    s32 breakEffect;
    s32 breakVoice;
    s32 keepsSlotFlags;
} SpawnDecodeOut;

void x3_breakablePartUpdate(RgDispModel *model);

/* Release handler of a breakable part: sets the bit of the part in the visibility mask of the map model, so the part
 * disappears. */
void x3_breakablePartRelease(RgDispModel *model);
s32 x3_actorExtentShapeFromName(SpawnDecodeOut *shape, const char *name);
XenoActor *x3_XenoActorAlloc(void);
s32 x3_slotBindingClaim(s32 channelId);
void x3_slotSetValueSelector(s32, s32);
void x3_slotApplyPendingFlags(s32);
void x3_slotMarkPending(s32);

void x3_breakablePartBindGround(RgDispModel *model, s32 bindValue);

typedef struct SpawnSlotRequest {
    s32 kind;         /* kind of the slot object to allocate */
    s32 displayIndex; /* index into the part rows */
} SpawnSlotRequest;

/* Creates a breakable part (kind 0x10, native setNumber argument 3 is the part index): the part must exist in the part
 * table of the stage state; it copies the part matrix, decodes the shape from the part name (actorExtentShapeFromName),
 * creates the actor and clears the visibility bit of the part so it is drawn. */
int x3_breakablePartCreate(SpawnSlotRequest *bindRequest) {
    SpawnDecodeOut decoded;
    GameStateBlock *displayStateBlock = x3_stateBlockGet();
    RgDispModel *spawnModel;
    XenoActor *model;
    BreakablePartKindBlock *part;

    if (bindRequest->displayIndex < 0 || bindRequest->displayIndex >= displayStateBlock->subSceneRecordCount) {
        return 0;
    }
    spawnModel = x3_RgDispModelAlloc(bindRequest->kind);
    if (spawnModel == 0) {
        return 0;
    }
    part = &spawnModel->block.breakablePart;
    spawnModel->lookupKey = bindRequest->kind;
    spawnModel->modelFlags |= 0x210000;
    spawnModel->spawnKind = 0x10;
    spawnModel->update = x3_breakablePartUpdate;
    spawnModel->release = x3_breakablePartRelease;
    part->rowIndex = bindRequest->displayIndex;
    part->tableRow = displayStateBlock->subSceneRecords + part->rowIndex * 112;
    part->sourceMatrix =
        (Matrix4 *)((u8 *)displayStateBlock->subSceneData + displayStateBlock->subSceneData->matrixTableOffset) +
        bindRequest->displayIndex;
    memcpy(part->matrix, *part->sourceMatrix, sizeof(Matrix4));
    x3_actorExtentShapeFromName(&decoded, (const char *)part->tableRow);
    if (decoded.keepsSlotFlags == 0) {
        spawnModel->modelFlags &= ~0x210000;
    }
    part->shakeClass = decoded.shakeClass;
    part->breakEffect = decoded.breakEffect;
    part->breakVoice = decoded.breakVoice;
    model = x3_XenoActorAlloc();
    spawnModel->actor = model;
    if (model == 0) {
        x3_mapUnitRelease(spawnModel);
        return 0;
    }
    /* The vector unit's constant register (0, 0, 0, 1) first, then the decoded extents over it. */
    model->extents.x = 0.0f;
    model->extents.y = 0.0f;
    model->extents.z = 0.0f;
    model->extents.w = 1.0f;
    model->shape = decoded.modelKind;
    model->extents = decoded.extents;
    /* The translation row of the part matrix with w = 1. */
    model->position.x = (*part->sourceMatrix)[3][0];
    model->position.y = (*part->sourceMatrix)[3][1];
    model->position.z = (*part->sourceMatrix)[3][2];
    model->position.w = 1.0f;
    x3_MMathCalcAngleMatrixZ(&model->rotation, part->sourceMatrix);
    model->scale.x = 1.0f;
    model->scale.y = 1.0f;
    model->scale.z = 1.0f;
    model->scale.w = 1.0f;
    spawnModel->position = model->position;
    spawnModel->rotation = model->rotation;
    spawnModel->scale = model->scale;
    x3_MMathRotateMatrixY(&part->matrix, &part->matrix, -model->rotation.y);
    x3_MMathRotateMatrixX(&part->matrix, &part->matrix, -model->rotation.x);
    displayStateBlock->stageModel->subVisibility[part->rowIndex >> 5] &= ~(1u << (part->rowIndex & 0x1f));
    x3_breakablePartBindGround(spawnModel, -1);
    /* Port: the binding keeps a 32-bit word for its object. The original stored the actor's address there, the port
     * stores its reference number (x3_sb_ref). */
    spawnModel->modelId = x3_slotBindingClaim(x3_sb_ref(model));
    x3_slotSetValueSelector(spawnModel->modelId, 0);
    x3_slotApplyPendingFlags(spawnModel->modelId);
    if (decoded.keepsSlotFlags == 0) {
        x3_slotMarkPending(spawnModel->modelId);
    }
    return 1;
}

extern f32 x3_gDispModelProbeDelta[];

/* Ground binder of kind 0x10 (breakable parts, bits 0, class 3): stores the id and, when the part has an actor, resets
 * its collision object, sets class 3, binds the ground mesh, saves the radius of the box and probes once on the spot
 * with UnduCheck. */
void x3_breakablePartBindGround(RgDispModel *dispModel, s32 bindValue) {
    Vector4 probePosition;
    f32 scale;
    MapCollisionObject *collision;
    MapRecordGroup *allocatedHandle;
    XenoActor *actor;

    dispModel->id = bindValue;
    actor = dispModel->actor;
    if (actor != 0) {
        collision = actor->collision;
        x3_mapCollisionObjectInit(collision);
        collision->wallClass = 3;
        collision->bits = 0;
        allocatedHandle = x3_mapRecordGroupFind(0x100, dispModel->id);
        scale = actor->extents.w;
        collision->block = allocatedHandle;
        collision->radius = scale;
        x3_UnduCheck(&probePosition, (const Vector4 *)x3_gDispModelProbeDelta, collision);
    }
}

void x3_treasureBoxReset(RgDispModel *model);
void x3_slotReleaseBinding(s32);

/* Native sikomi, mode 1: when the unit hidden inside the breakable is a treasure box that is already open (kind 0x200,
 * box flag 0x10), releases the breakable at once and resets the box to its waiting handler (treasureBoxReset). */
void x3_breakableDetachOpenBox(RgDispModel *dispModel) {
    s32 displayEntryKey;
    RgDispModel *displayEntry;

    displayEntryKey = dispModel->linkedKey;
    if (displayEntryKey != 0) {
        displayEntry = x3_RgDispModelFindByKey(displayEntryKey);
        if ((displayEntry != 0) && (displayEntry->spawnKind == 0x200) && (displayEntry->block.treasureBox.flags & 0x10)) {
            x3_slotReleaseBinding(dispModel->modelId);
            dispModel->modelId = -1;
            x3_mapUnitRelease(dispModel);
            x3_treasureBoxReset(displayEntry);
        }
    }
}

/* Release handler of a breakable part: sets the bit of the part in the visibility mask of the map model, so the part
 * disappears. */
void x3_breakablePartRelease(RgDispModel *model) {
    GameStateBlock *displayStateBlock;
    s32 bitIndexValue;

    displayStateBlock = x3_stateBlockGet();
    bitIndexValue = model->block.breakablePart.rowIndex;
    displayStateBlock->stageModel->subVisibility[bitIndexValue >> 5] |= 1u << (bitIndexValue & 0x1f);
}

f32 x3_standingHeightGet(XenoActor *actor);
s32 x3_mapUnitFollowGround(RgDispModel *model, f32 scale);
s32 x3_breakableShakeClassGet(RgDispModel *model);
void x3_breakableVibrationSet(s32 kind);
void x3_breakableDebrisStart(RgDispModel *model, s32 handle);
void x3_seVoiceStartDefault(unsigned int handle);

/* Update handler of a breakable part: follows the ground and runs the break countdown (map-units.md Breaking); at 0 it
 * posts event 0, throws the debris, plays the voice, wakes the unit hidden inside and releases the part. */
void x3_breakablePartUpdate(RgDispModel *spawnModel) {
    BreakablePartKindBlock *part;
    XenoActor *actor;
    RgDispModel *displayEntry;
    f32 modelScale;
    s32 actorFlags;
    s32 sefEffectHandle;

    actor = spawnModel->actor;
    part = &spawnModel->block.breakablePart;
    if (spawnModel->ownerModel != 0) {
        return;
    }
    modelScale = x3_standingHeightGet(actor);
    if (x3_mapUnitFollowGround(spawnModel, modelScale) != 0) {
        x3_mapUnitSetPosition(spawnModel, (AlignedVector4 *)&actor->position);
    }
    actorFlags = spawnModel->modelFlags;
    if (actorFlags & 0x20) {
        part->countdown -= 1;
        if (part->countdown <= 0) {
            if ((actorFlags & 0x800) == 0) {
                x3_sbEventMessagePost(0, spawnModel->lookupKey, 0);
                actorFlags = spawnModel->modelFlags;
            }
            if (actorFlags & 0x800000) {
                spawnModel->modelFlags = actorFlags & ~0x20;
                if ((spawnModel->stateBits & 1) == 0) {
                    x3_breakableVibrationSet(x3_breakableShakeClassGet(spawnModel) == 3 ? 1 : 2);
                }
            } else {
                sefEffectHandle = part->breakEffect;
                spawnModel->modelFlags = actorFlags & ~0x200000;
                if (sefEffectHandle != 0) {
                    x3_breakableDebrisStart(spawnModel, sefEffectHandle);
                }
                if (part->breakVoice != 0) {
                    x3_seVoiceStartDefault(part->breakVoice);
                }
                if ((spawnModel->stateBits & 1) == 0) {
                    x3_breakableVibrationSet(x3_breakableShakeClassGet(spawnModel) == 3 ? 1 : 2);
                }
                if (spawnModel->linkedKey != 0) {
                    displayEntry = x3_RgDispModelFindByKey(spawnModel->linkedKey);
                    if (displayEntry != 0) {
                        displayEntry->modelFlags |= 0x40;
                        x3_mapUnitSetPosition(displayEntry, &spawnModel->position);
                    }
                    spawnModel->linkedKey = 0;
                }
                x3_mapUnitRelease(spawnModel);
            }
        }
    }
}

f32 x3_gDispModelProbeDelta[4] = {0.0f, 0.0f, 0.0f, 1.0f};

f32 x3_gEmitterStartDelta[4] = {0.0f, 0.0f, 0.0f, 1.0f};
