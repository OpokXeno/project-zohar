/* The table of map units (map-units.md).
 *
 * Port: the vector copies, clears and splats of the original's vector unit are plain C on the
 * vector helpers, lane by lane as the original stored them. The effect requests are the
 * SefSpawnRequest of the effect system, the actor fields are those of XenoActor, the loop block
 * is GameLoopBlock and the state block GameStateBlock, not views at fixed offsets. The original's
 * gEffectScaleConstant (0x3E481C) and gMapUnitPlayerPointers (0x3E47B0) are words of the game
 * loop block, scale16C (+0x16C) and the player unit (+0x100): they are read there. The walk of
 * RgDispModelNextByKind ends at the end of the table, not at the address of the buffer after it. */
#include "common.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "engine/zgs_vec.h"
#include "main/gameLoop.h"
/* sefEffectRuntime.h still declares its own view of the game loop block: its name is moved
 * aside here, the block is read through GAME_LOOP_BLOCK of main/gameLoop.h. */
#define x3_gGameLoopRuntimeStorage x3_gGameLoopRuntimeStorage_sefView
#include "main/sefEffectRuntime.h"
#undef x3_gGameLoopRuntimeStorage
#include "main/stageState.h"
#include "main/xenoActor.h"
#include "main/rg_dispmodel.h"
#include "main/xgl_thread.h"
#include "x3_step_audit.h"
/* m_math.h is not used here: the calls below pass the matrices as plain addresses (see the report) */
Vector4 *x3_MMathCalcDirVector(AlignedVector4 *direction, const Vector4 *from, const AlignedVector4 *to);
Vector4 *x3_MMathApplyMatrix(void *dst, void *matrix, void *src);
Matrix4 *x3_MMathScaleMatrix(void *dst, void *src, void *scale);
Matrix4 *x3_MMathTranslateMatrix(void *dst, void *src, void *offset);
#include "main/mapUnitHelpers.h"
extern const AlignedVector4 x3_MMathUnitVector;

typedef int s32;

/* The effect scale of the scene (gEffectScaleConstant[0] of the original, the loop block's scale16C). */
#define RG_EFFECT_SCALE (GAME_LOOP_BLOCK->scale16C)

/* The quadword copy of the original (lq/sq). */
static inline void RgCopyQuadword(AlignedVector4 *storedVector, const AlignedVector4 *loadedVector) {
    QuadwordCopy(storedVector, loadedVector);
}

/* The float splatted to x, y and z over the constant register (0 + scalar), w from it (1.0): the scale vector of a
 * scalar. */
static inline void RgVu0SplatScalarXyz(AlignedVector4 *splatTarget, float splatScalar) {
    Vector4 origin = zgs_vec_origin();

    zgs_vec_store(splatTarget, zgs_vec_make(origin.x + splatScalar, origin.y + splatScalar, origin.z + splatScalar,
                                            origin.w));
}

/* Stores the constant register of the vector unit, (0, 0, 0, 1). */
static inline void RgVu0StoreOrigin(AlignedVector4 *clearedVector) {
    zgs_vec_store(clearedVector, zgs_vec_origin());
}

/* Starts an effect at the position (unit vector when null) with the scale constant gEffectScaleConstant[0] and returns
 * the effect sefSpawnEffectFromRequest started. */
SefEffectObject *x3_mapUnitEffectSpawn(s32 effectId, AlignedVector4 *spawnPosition) {
    SefSpawnRequest effectRequest;
    const AlignedVector4 *effectPosition;

    x3_sefRequestInitPlaced(&effectRequest);
    effectRequest.effectKey = effectId;
    effectPosition = spawnPosition;
    if (effectPosition == 0) {
        effectPosition = &x3_MMathUnitVector;
    }
    RgCopyQuadword(&effectRequest.vector40, effectPosition);
    RgVu0SplatScalarXyz(&effectRequest.vector60, RG_EFFECT_SCALE);
    return x3_sefSpawnEffectFromRequest(&effectRequest);
}

typedef unsigned char u8;

extern RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];

/* Scaffold data of rg_dispmodel, named by its splat label (no config/symbols name exists). */
static int gMapUnitCount;

/*
 * PORT: the parts of the stage's sub-scene model between two logic frames (doors, elevators,
 * breakable and child map parts). The map units write their part transforms directly into the
 * matrix table of GameStateBlock.subSceneData once per logic frame. On each logic frame before
 * XenoActorDisp, x3_mapUnitPartsStepKeep snapshots the matrix table, pairing each entry with the
 * logic frame before unless its move jumps beyond MAP_PART_STEP_PLACE. For a picture at r < 1,
 * x3_mapUnitPartsStepShow writes the interpolated matrices (x3_XenoActorStepMatrixAt) into the
 * table before XenoActorDisp, and x3_mapUnitPartsStepRestore puts the logic frame's matrices back
 * after the render step flushes them (xgl_thread.c).
 */
#define MAP_PART_STEP_PLACE 8.0f

static struct {
    SceneData *table;
    int count;
    unsigned long long logic, logicBefore;
    Matrix4 *now, *before;
    float *move;
    unsigned char *paired;
    int shown;
} mapParts = {0, 0, ~0ull, ~0ull, 0, 0, 0, 0, 0};
static unsigned int mapPartsStepChecks;

static float mapPartMatrixDistance(const Matrix4 a, const Matrix4 b) {
    float dx = a[3][0] - b[3][0], dy = a[3][1] - b[3][1], dz = a[3][2] - b[3][2];

    return zgs_console_sqrt(dx * dx + dy * dy + dz * dz);
}

static int mapPartsGetTable(SceneData **tableOut, Matrix4 **entriesOut, int *countOut) {
    GameStateBlock *state = x3_stateBlockGet();
    SceneData *table;

    if (state == 0 || state->stageModel == 0 || state->sceneData == 0 || state->sceneData->subSceneOffset == 0 ||
        state->subSceneData == 0 || state->subSceneData->matrixTableOffset == 0 || state->subSceneRecordCount <= 0) {
        return 0;
    }
    table = state->subSceneData;
    *tableOut = table;
    *entriesOut = (Matrix4 *)((u8 *)table + table->matrixTableOffset);
    *countOut = state->subSceneRecordCount;
    return 1;
}

void x3_mapUnitPartsStepRestore(void) {
    SceneData *table;
    Matrix4 *entries;
    int count;

    if (!mapParts.shown) {
        return;
    }
    mapParts.shown = 0;
    if (mapPartsGetTable(&table, &entries, &count) && table == mapParts.table && count == mapParts.count &&
        mapParts.now != 0) {
        memcpy(entries, mapParts.now, (size_t)count * sizeof(Matrix4));
    }
}

void x3_mapUnitPartsStepKeep(unsigned long long logic) {
    SceneData *table;
    Matrix4 *entries;
    Matrix4 *swap;
    int count;
    int i;

    if (mapParts.shown) {
        x3_mapUnitPartsStepRestore();
    }
    if (!zstep_active()) {
        return;
    }
    if (!mapPartsGetTable(&table, &entries, &count)) {
        mapParts.logic = mapParts.logicBefore = ~0ull;
        return;
    }
    if (mapParts.table != table || mapParts.count != count) {
        free(mapParts.now);
        free(mapParts.before);
        free(mapParts.move);
        free(mapParts.paired);
        mapParts.now = (Matrix4 *)calloc((size_t)count, sizeof(Matrix4));
        mapParts.before = (Matrix4 *)calloc((size_t)count, sizeof(Matrix4));
        mapParts.move = (float *)calloc((size_t)count, sizeof(float));
        mapParts.paired = (unsigned char *)calloc((size_t)count, 1);
        mapParts.table = table;
        mapParts.count =
            mapParts.now != 0 && mapParts.before != 0 && mapParts.move != 0 && mapParts.paired != 0 ? count : 0;
        mapParts.logic = mapParts.logicBefore = ~0ull;
    }
    if (mapParts.count == 0 || mapParts.logic == logic) {
        return;
    }
    swap = mapParts.before;
    mapParts.before = mapParts.now;
    mapParts.now = swap;
    mapParts.logicBefore = mapParts.logic;
    mapParts.logic = logic;
    memcpy(mapParts.now, entries, (size_t)count * sizeof(Matrix4));
    for (i = 0; i < count; i++) {
        const int follows = mapParts.logicBefore != ~0ull && mapParts.logicBefore + 1 == logic;
        const float move = follows ? mapPartMatrixDistance(mapParts.before[i], mapParts.now[i]) : 0.0f;

        mapParts.paired[i] = (unsigned char)(follows && move <= 2.0f * mapParts.move[i] + MAP_PART_STEP_PLACE);
        mapParts.move[i] = mapParts.paired[i] ? move : 0.0f;
    }
}

void x3_mapUnitPartsStepShow(float r) {
    SceneData *table;
    Matrix4 *entries;
    int count;
    int moved = 0;
    int i;

    if (!zstep_active() || !(r < 1.0f)) {
        return;
    }
    if (mapParts.count == 0 || mapParts.logic != x3_xglStepLogicFrame()) {
        return;
    }
    if (!mapPartsGetTable(&table, &entries, &count) || table != mapParts.table || count != mapParts.count) {
        return;
    }
    for (i = 0; i < count && !moved; i++) {
        moved = mapParts.paired[i] && memcmp(mapParts.before[i], mapParts.now[i], sizeof(Matrix4)) != 0;
    }
    if (!moved) {
        return;
    }
    for (i = 0; i < count; i++) {
        if (mapParts.paired[i] && memcmp(mapParts.before[i], mapParts.now[i], sizeof(Matrix4)) != 0) {
            x3_XenoActorStepMatrixAt(entries[i], mapParts.before[i], mapParts.now[i], r);
        } else {
            memcpy(entries[i], mapParts.now[i], sizeof(Matrix4));
        }
    }
    mapParts.shown = 1;
}

void x3_mapUnitPartsStepAudit(unsigned long long logic, float reached) {
    int i;

    if (mapParts.count == 0 || mapParts.logic + 1 != logic) {
        return;
    }
    for (i = 0; i < mapParts.count; i++) {
        Matrix4 shown;
        float place;
        float turn = 0.0f;
        int row, column;

        if (!mapParts.paired[i]) {
            continue;
        }
        x3_XenoActorStepMatrixAt(shown, mapParts.before[i], mapParts.now[i], reached >= 1.0f ? 1.0f : reached);
        for (row = 0; row < 3; row++) {
            for (column = 0; column < 3; column++) {
                const float d = fabsf(shown[row][column] - mapParts.now[i][row][column]);

                if (d > turn) {
                    turn = d;
                }
            }
        }
        place = mapPartMatrixDistance(shown, mapParts.now[i]);
        x3_step_pose_count(X3_STEP_POSE_MAP_OBJECT, ++mapPartsStepChecks);
        if (fabsf(reached - 1.0f) > 1.0e-4f || place > 1.0e-3f || turn > 1.0e-4f) {
            x3_step_pose_mismatch(X3_STEP_POSE_MAP_OBJECT, i, mapParts.logic, reached, place, turn);
        }
    }
}

/* Empties the unit table: sets the unit count gMapUnitCount to 0 and clears all 255 slots (called when the field starts
 * and when a scene is set up or left, so units never survive a change of place). */
void x3_mapUnitTableClear(void) {
    x3_mapUnitPartsStepRestore();
    mapParts.table = 0;
    mapParts.logic = mapParts.logicBefore = ~0ull;
    gMapUnitCount = 0;
    memset(x3_gMapUnitTable, 0, sizeof(x3_gMapUnitTable));
}

/* Latches the previous-frame copies of every live unit (state, position, rotation, scale) and clears the per-frame
 * flags (updated this frame, in the examine list, chosen target, chosen talk target). */
void x3_RgDispModelLatchPrevious() {
    RgDispModel *model;
    s32 modelIndex;
    model = x3_gMapUnitTable;
    for (modelIndex = 0; modelIndex < RG_DISPMODEL_SLOT_COUNT; modelIndex++, model++) {
        s32 modelFlags = model->modelFlags;
        if (modelFlags & 1) {
            model->previousModelFlags = modelFlags;
            model->previousStateBits = model->stateBits;
            RgCopyQuadword(&model->prevPosition, &model->position);
            RgCopyQuadword(&model->prevRotation, &model->rotation);
            RgCopyQuadword(&model->prevScale, &model->scale);
            model->modelFlags = modelFlags & 0xf4fffffd;
        }
    }
}


s32 x3_mapUnitTopPointGet(AlignedVector4 *out, RgDispModel *model);
void x3_sefEffectHandleRelease(SefEffectObject *effectObject);
void x3_sefHandleSetPosition(SefEffectObject *effect, const void *position);

void x3_RgDispModelRelease(RgDispModel *model);

/* xyz of the two terms added, w kept from the first term. */
static inline void RgDispAddVector(AlignedVector4 *sumVector, AlignedVector4 *firstTerm, AlignedVector4 *secondTerm) {
    zgs_vec_store(sumVector, zgs_vec_add_xyz(zgs_vec_load(firstTerm), zgs_vec_load(secondTerm)));
}

/* Effects pass of the frame, over the live units: frees the released ones (RgDispModelRelease), spawns or releases the
 * marker effect (0x1006401E chosen target, 0x1006401F in reach) when the examine bits change, moves it to the top of
 * the unit, and runs the blink of flag 0x200 on the actor alpha. */
void x3_mapUnitEffectsPass(void) {
    s32 modelIndex;
    RgDispModel *model;
    AlignedVector4 effectPosition;
    SefSpawnRequest spawnRequest;
    s32 effectMode;
    XenoActor *actor;
    model = x3_gMapUnitTable;
    for (modelIndex = 0; modelIndex < RG_DISPMODEL_SLOT_COUNT; modelIndex++, model++) {
        if (!(model->modelFlags & 1)) {
            continue;
        }
        if (model->modelFlags & 4) {
            x3_RgDispModelRelease(model);
            gMapUnitCount--;
            continue;
        }
        effectMode = model->modelFlags & 0x03000000;
        if (effectMode != (model->previousModelFlags & 0x03000000)) {
            if (model->effectHandle != 0) {
                x3_sefEffectHandleRelease(model->effectHandle);
                model->effectHandle = 0;
            }
            if (effectMode != 0) {
                x3_sefRequestInitPlaced(&spawnRequest);
                spawnRequest.effectKey = (effectMode & 0x02000000) ? 0x1006401E : 0x1006401F;
                RgCopyQuadword(&spawnRequest.vector40, &model->position);
                RgVu0StoreOrigin(&spawnRequest.vector50);
                RgVu0SplatScalarXyz(&spawnRequest.vector60, GAME_LOOP_BLOCK->scale16C);
                model->effectHandle = x3_sefSpawnEffectFromRequest(&spawnRequest);
            }
        }
        if (model->effectHandle != 0) {
            x3_mapUnitTopPointGet(&effectPosition, model);
            RgDispAddVector(&effectPosition, &effectPosition, &model->effectOffset);
            x3_sefHandleSetPosition(model->effectHandle, &effectPosition);
        }
        if ((model->modelFlags & 0x200) && (actor = model->actor) != 0) {
            if (--model->effectFramesLeft <= 0) {
                model->modelFlags &= ~0x200;
                actor->drawFlags &= ~0x10000;
                actor->alpha = 1.0f;
            } else if (--model->blinkFramesLeft <= 0) {
                actor->alpha = 0.5f;
                model->blinkFramesLeft =
                    (s16)(model->effectFramesLeft < 46 ? (45 - model->effectFramesLeft) / 4 + 2 : 2);
            } else {
                actor->alpha = 1.0f;
            }
        }
    }
}

void x3_XenoActorRelease(XenoActor *actor);
void x3_slotReleaseBinding(s32 modelId);

/* Frees a released unit: calls the release handler of its kind, clears the live bit, frees its effects, its binding and
 * its actor. */
void x3_RgDispModelRelease(RgDispModel *model) {
    void (*callback)(RgDispModel *);
    SefEffectObject *effectHandle;
    SefEffectObject *auxEffectHandle;
    s32 modelId;
    XenoActor *actor;

    callback = model->release;
    if (callback != 0) {
        callback(model);
    }
    effectHandle = model->effectHandle;
    model->modelFlags &= ~1;
    if (effectHandle != 0) {
        x3_sefEffectHandleRelease(effectHandle);
    }
    auxEffectHandle = model->auxEffectHandle;
    if (auxEffectHandle != 0) {
        x3_sefEffectHandleRelease(auxEffectHandle);
    }
    modelId = model->modelId;
    if (modelId != -1) {
        x3_slotReleaseBinding(modelId);
    }
    actor = model->actor;
    if (actor != 0) {
        x3_XenoActorRelease(actor);
    }
}

float x3_MMathVectorDotProduct(const Vector4 *left, const Vector4 *right);
s32 x3_MMathRotTransPersClip(s32 *screen, XglCamera *camera, Matrix4 viewMatrix, const AlignedVector4 *point);
extern const char x3_gRgDispLabelKeyFormatText[];
extern const char x3_gRgDispLabelStateFormatText[];
void x3_xglFontDebugPrintf(int x, int y, const char *format, ...);

/* Debug label of a unit: draws its key and state bits at its projected screen position when the camera sees it. */
void x3_RgDispModelDrawDebugLabels(RgDispModel *model) {
    AlignedVector4 direction;
    s32 projected[4];
    char labelText[16];
    float dot;
    s32 cellX;
    s32 cellY;
    s32 labelX;
    s32 labelY;
    GameLoopBlock *loopRuntime = GAME_LOOP_BLOCK;

    /* The camera's travel position (+0xD0) and field of view (+0x94), the loop block's view matrix (+0x40). */
    x3_MMathCalcDirVector(&direction, &loopRuntime->camera->travel.position, &model->position);
    dot = x3_MMathVectorDotProduct(&loopRuntime->viewDirection, (const Vector4 *)&direction);
    if (dot + loopRuntime->camera->travel.fov * 0.15915495f < 1.0f) {
        return;
    }
    if (x3_MMathRotTransPersClip(projected, loopRuntime->camera, loopRuntime->viewMatrix, &model->position) != 0) {
        return;
    }
    cellX = projected[0] >> 5;
    cellY = projected[1] >> 5;
    labelX = cellX - 902;
    labelY = cellY - 916;
    if ((loopRuntime->subFlags & 0x10000) != 0) {
        sprintf(labelText, x3_gRgDispLabelKeyFormatText, model->lookupKey);
        x3_xglFontDebugPrintf(labelX, labelY, labelText);
    }
    if ((loopRuntime->subFlags & 0x20000) != 0) {
        sprintf(labelText, x3_gRgDispLabelStateFormatText, model->stateBits);
        x3_xglFontDebugPrintf(cellX - 912, cellY - 911, labelText);
    }
}

void x3_RgDispModelUpdate(RgDispModel *model);


/* Calls RgDispModelUpdate on every slot of the unit table. */
void x3_mapUnitUpdateAll(void) {
    s32 modelSlotIndex;
    RgDispModel *modelSlot;
    modelSlot = x3_gMapUnitTable;
    for (modelSlotIndex = 0; modelSlotIndex < RG_DISPMODEL_SLOT_COUNT; modelSlotIndex++) {
        x3_RgDispModelUpdate(modelSlot);
        modelSlot++;
    }
}

void *x3_MMathRotateMatrixYXZ(void *matrix, void *angles, void *rotation);
void x3_XenoActorWrapRotation(XenoActor *actor);

void x3_RgDispModelAdvanceMoves(RgDispModel *self);
void x3_mapUnitSetPosition(RgDispModel *model, AlignedVector4 *newPosition);

/* Updates one unit (map-units.md Updating one unit): skips dead or already updated units, hides released ones, stops
 * dormant ones, updates the parent first, runs the update handler of its kind and the timed moves, copies the actor
 * pose back, builds the light of the unit and places it relative to its parent. */
void x3_RgDispModelUpdate(RgDispModel *model) {
    Matrix4 rotation;
    AlignedVector4 transformed;
    XenoActor *actor;
    RgDispModel *owner;
    void (*update)(RgDispModel *);
    s32 modelFlags;
    s32 flagsAfterMark;

    actor = model->actor;
    modelFlags = model->modelFlags;
    if ((modelFlags & 1) == 0) {
        return;
    }
    if ((modelFlags & 2) != 0) {
        return;
    }
    model->modelFlags = modelFlags | 2;
    modelFlags = model->modelFlags;
    if ((modelFlags & 4) != 0) {
        if (actor != 0) {
            actor->attr |= 8;
            actor->resetFlags |= 0x2000;
            actor->drawFlags |= 4;
        }
        return;
    }
    if (actor != 0) {
        actor->attr &= ~8;
    }
    flagsAfterMark = model->modelFlags;
    if ((flagsAfterMark & 8) != 0) {
        if ((flagsAfterMark & 0x40) == 0) {
            if (actor != 0) {
                actor->attr |= 8;
            }
            return;
        }
    }
    if (actor != 0) {
        if ((model->stateBits & 0x100000) != 0) {
            x3_XenoActorWrapRotation(model->actor);
        }
    }
    owner = model->ownerModel;
    if (owner != 0) {
        x3_RgDispModelUpdate(owner);
    }
    update = model->update;
    if (update != 0) {
        update(model);
    }
    x3_RgDispModelAdvanceMoves(model);
    if (actor != 0) {
        RgCopyQuadword(&model->position, (AlignedVector4 *)&actor->position);
        RgCopyQuadword(&model->rotation, (AlignedVector4 *)&actor->rotation);
        RgCopyQuadword(&model->scale, (AlignedVector4 *)&actor->scale);
        x3_mapUnitLightBuild(model);
    }
    if (model->ownerModel != 0) {
        x3_MMathRotateMatrixYXZ(rotation, 0, &model->ownerModel->rotation);
        Vu0MMathSetTranslation(rotation, &model->ownerModel->position);
        x3_MMathApplyMatrix(&transformed, rotation, &model->linkedOffset);
        x3_mapUnitSetPosition(model, &transformed);
    }
    switch (model->spawnKind) {
    case 0x10: {
        BreakablePartKindBlock *part = &model->block.breakablePart;
        x3_MMathRotateMatrixYXZ(part->sourceMatrix, &part->matrix, &model->rotation);
        x3_MMathScaleMatrix(part->sourceMatrix, part->sourceMatrix, &model->scale);
        Vu0MMathSetTranslation(part->sourceMatrix, &model->position);
        x3_MMathTranslateMatrix(part->sourceMatrix, part->sourceMatrix, &actor->vector60);
        break;
    }
    case 0x20000: {
        ChildPartKindBlock *part = &model->block.childPart;
        x3_MMathRotateMatrixYXZ(part->sourceMatrix, &part->matrix, &model->rotation);
        x3_MMathScaleMatrix(part->sourceMatrix, part->sourceMatrix, &model->scale);
        Vu0MMathSetTranslation(part->sourceMatrix, &model->position);
        break;
    }
    }
}

void x3_mapUnitSetRotation(RgDispModel *model, Vector4 *vector);
void x3_mapUnitSetScale(RgDispModel *model, Vector4 *vector);
void x3_sefHandleSetAlpha(void *linkedObject, float value);

/* Advances the timed moves (position, rotation, scale, alpha) of a unit by one frame each. */
void x3_RgDispModelAdvanceMoves(RgDispModel *self) {
    RgDispModelState *moveState;
    s32 framesLeft;
    XenoActor *actor;
    Vector4 movedPosition;
    float alphaNow;
    s32 drawFlags;
    float alpha;

    moveState = &self->moveState;
    actor = self->actor;
    if (moveState->moveFlags & 0x1) {
        Vu0SefAddVectorXYZ(&movedPosition, actor ? &actor->position : &self->position, &moveState->offsetPosition);
        x3_mapUnitSetPosition(self, &movedPosition);
        framesLeft = moveState->framesLeft[0] - 1;
        moveState->framesLeft[0] = framesLeft;
        if ((s16)framesLeft <= 0) {
            moveState->moveFlags &= ~0x1;
        }
    }
    if (moveState->moveFlags & 0x4) {
        Vu0SefAddVectorXYZ(&movedPosition, actor ? &actor->rotation : &self->rotation, &moveState->offsetRotation);
        x3_mapUnitSetRotation(self, &movedPosition);
        framesLeft = moveState->framesLeft[1] - 1;
        moveState->framesLeft[1] = framesLeft;
        if ((s16)framesLeft <= 0) {
            moveState->moveFlags &= ~0x4;
        }
    }
    if (moveState->moveFlags & 0x10) {
        Vu0SefAddVectorXYZ(&movedPosition, actor ? &actor->scale : &self->scale, &moveState->offsetScale);
        x3_mapUnitSetScale(self, &movedPosition);
        framesLeft = moveState->framesLeft[2] - 1;
        moveState->framesLeft[2] = framesLeft;
        if ((s16)framesLeft <= 0) {
            moveState->moveFlags &= ~0x10;
        }
    }
    if (moveState->moveFlags & 0x40) {
        framesLeft = moveState->framesLeft[3] - 1;
        moveState->framesLeft[3] = framesLeft;
        if ((s16)framesLeft <= 0) {
            moveState->moveFlags &= ~0x40;
        }
        if ((s16)moveState->framesLeft[3] <= 0) {
            alphaNow = moveState->alphaTarget;
        } else {
            alphaNow = self->alpha + moveState->alphaStep;
        }
        self->alpha = alphaNow;
        switch (self->spawnKind) {
        case 0x4000:
            if (self->block.scriptEffect.effectObject != 0) {
                x3_sefHandleSetAlpha(self->block.scriptEffect.effectObject, alphaNow);
            }
            break;
        case 0x10:
            x3_stagePartAlphaSet(self->block.breakablePart.rowIndex, alphaNow);
            break;
        case 0x100:
            x3_stagePartAlphaSet(self->block.door.tableIndex, alphaNow);
            break;
        case 0x2000:
            x3_stagePartAlphaSet(self->block.mapPart.tableIndex, alphaNow);
            break;
        case 0x20000:
            x3_stagePartAlphaSet(self->block.childPart.rowIndex, alphaNow);
            break;
        default:
            if (actor != 0) {
                alpha = self->alpha;
                actor->alpha = alpha;
                if (0.999f <= alpha) {
                    drawFlags = actor->drawFlags;
                    drawFlags &= ~0x10000;
                } else {
                    drawFlags = actor->drawFlags;
                    drawFlags |= 0x10000;
                }
                actor->drawFlags = drawFlags;
            }
            break;
        }
    }
}

extern s32 x3_rgDispModelIdCounter;

/* Returns the next unit key for traps and other engine-made units: the counter plus 1 masked to 16 bits, tagged with
 * 0x10000 (never collides with the keys of scripts). */
s32 x3_mapUnitNextKey(void) {
    s32 nextModelId;

    nextModelId = (x3_rgDispModelIdCounter + 1) & 0xFFFF;
    x3_rgDispModelIdCounter = nextModelId;
    return nextModelId | 0x10000;
}

void x3_RgDispModelReset(RgDispModel *model);

/* Allocates a unit by key: starts at key % 255 and steps two slots (modulo 255) until a free slot (bit 0x1 of the flags
 * clear) is found; resets it and stores the key; returns 0 when the table is full. */
RgDispModel *x3_RgDispModelAlloc(s32 key) {
    RgDispModel *freeModel;
    s32 modelIndex;
    s32 slotsLeft;

    if (key > 0xFFFFFF) {
        key &= 0xFFFFFF;
    }
    slotsLeft = 255;
    modelIndex = key % 255;
    while (slotsLeft--) {
        freeModel = &(x3_gMapUnitTable)[modelIndex];
        if ((freeModel->modelFlags & 1) == 0) {
            gMapUnitCount++;
            x3_RgDispModelReset(freeModel);
            freeModel->lookupKey = key;
            return freeModel;
        }
        modelIndex = (modelIndex + 2) % 255;
    }
    return 0;
}


/* Stores the all-ones vector: the lanes of the constant register raised to its w (1.0). */
static inline void RgVu0SetOnesVector(AlignedVector4 *clearedVector) {
    Vector4 origin = zgs_vec_origin();

    zgs_vec_store(clearedVector, zgs_vec_make(zgs_vec_max(origin.x, origin.w), zgs_vec_max(origin.y, origin.w),
                                              zgs_vec_max(origin.z, origin.w), zgs_vec_max(origin.w, origin.w)));
}

/* Prepares a slot for a new unit: clears it, sets the flags to live, the ground mesh id and the binding id to -1, scale
 * and alpha to 1.0, the range, height band and bounce damping from the stage state, and the sector mask to 0x11111111.
 */
void x3_RgDispModelReset(RgDispModel *model) {
    GameStateBlock *gameState;
    s32 unsetId;

    gameState = x3_stateBlockGet();
    memset(model, 0, sizeof(RgDispModel));
    model->modelFlags = 1;
    unsetId = -1;
    model->id = unsetId;
    model->modelId = unsetId;
    RgVu0StoreOrigin(&model->position);
    RgVu0StoreOrigin(&model->prevPosition);
    RgVu0StoreOrigin(&model->rotation);
    RgVu0StoreOrigin(&model->prevRotation);
    RgVu0SetOnesVector(&model->scale);
    RgVu0SetOnesVector(&model->prevScale);
    RgVu0StoreOrigin(&model->linkedOffset);
    RgVu0StoreOrigin(&model->vectorB0);
    RgVu0StoreOrigin(&model->effectOffset);
    model->alpha = 1.0f;
    model->unk_146 = (s16)unsetId;
    model->unk_13C = 0x11111111;
    model->unk_130 = gameState->gravityParam;
    model->halfScale0 = gameState->unitRange * GAME_LOOP_BLOCK->scale16C;
    model->halfScale1 = gameState->unitHeightBand * GAME_LOOP_BLOCK->scale16C;
}

void x3_mapUnitReleaseLinked(RgDispModel *model);

/* First step of releasing a unit: marks the unit released through mapUnitReleaseLinked; the effects pass frees it at
 * the end of the frame. A null unit is ignored. */
void x3_mapUnitRelease(RgDispModel *model) {
    if (model != 0) {
        x3_mapUnitReleaseLinked(model);
    }
}

void x3_RgDispModelLink(RgDispModel *model, RgDispModel *partner);

/* Marks the unit released (bit 4), unlinks its partner and releases it too, then releases every unit owned by it (a
 * door releases both leaves, a parent its children). */
void x3_mapUnitReleaseLinked(RgDispModel *model) {
    RgDispModel *childModel;
    s32 modelIndex;

    if (model->modelFlags & 1) {
        model->modelFlags |= 4;
    }
    if (model->partnerModel != 0) {
        childModel = model->partnerModel;
        x3_RgDispModelLink(model, 0);
        x3_mapUnitRelease(childModel);
    }
    childModel = x3_gMapUnitTable;
    for (modelIndex = 0; modelIndex < RG_DISPMODEL_SLOT_COUNT; modelIndex++, childModel++) {
        if ((childModel->modelFlags & 1) && childModel->ownerModel == model) {
            x3_mapUnitReleaseLinked(childModel);
        }
    }
}


/* Finds the live, unreleased unit with this key, probing like RgDispModelAlloc (key 0 returns the player unit at +0x100
 * of the game loop block, gMapUnitPlayerPointers[0] of the original). */
RgDispModel *x3_RgDispModelFindByKey(s32 key) {
    RgDispModel *foundModel;
    s32 modelIndex;
    s32 slotsLeft;

    slotsLeft = 255;
    modelIndex = key % 255;
    if (key == 0) {
        return (RgDispModel *)GAME_LOOP_BLOCK->scaleObject;
    }
    while (slotsLeft--) {
        foundModel = &(x3_gMapUnitTable)[modelIndex];
        if ((foundModel->modelFlags & 1) != 0 && foundModel->lookupKey == key) {
            return ((foundModel->modelFlags & 4) == 0) ? foundModel : 0;
        }
        modelIndex = (modelIndex + 2) % 255;
    }
    return 0;
}

/* Finds the live unit whose actor is the given actor, by a linear search. */
RgDispModel *x3_RgDispModelFindByActor(XenoActor *actor) {
    RgDispModel *modelSlot;
    s32 modelIndex;
    s32 liveFlags;

    if (actor == 0) {
        return 0;
    }
    modelSlot = x3_gMapUnitTable;
    for (modelIndex = 0; modelIndex < RG_DISPMODEL_SLOT_COUNT; modelIndex++) {
        liveFlags = modelSlot->modelFlags;
        if ((liveFlags & 1) != 0 && modelSlot->actor == actor) {
            return ((liveFlags & 4) == 0) ? modelSlot : 0;
        }
        modelSlot++;
    }
    return 0;
}


/* Next live, unreleased unit after previousModel (or from the table start) whose kind shares a bit with kindMask: the
 * "for all units of kind X" loop. */
RgDispModel *x3_RgDispModelNextByKind(s32 kindMask, RgDispModel *previousModel) {
    RgDispModel *modelSlot;
    RgDispModel *modelsEnd;
    s32 liveFlags;

    modelSlot = previousModel ? previousModel + 1 : x3_gMapUnitTable;
    modelsEnd = x3_gMapUnitTable + RG_DISPMODEL_SLOT_COUNT;
    while (modelSlot != modelsEnd) {
        liveFlags = modelSlot->modelFlags;
        if ((liveFlags & 1) != 0 && (modelSlot->spawnKind & kindMask) != 0) {
            if ((liveFlags & 4) == 0) {
                return modelSlot;
            }
        }
        modelSlot++;
    }
    return 0;
}

/* Kept as a wrapper: the macro argument order decides the emitted address order. */
static inline void RgLinkedVectorSubtractTo(AlignedVector4 *difference, AlignedVector4 *minuend,
                                            AlignedVector4 *subtrahend) {
    Vu0SubVectorXYZ12(difference, minuend, subtrahend);
}

/* Links this unit to its parent and stores the offset of its position from the parent position. */
void x3_RgDispModelSetOwner(RgDispModel *model, RgDispModel *owner) {
    model->ownerModel = owner;
    if (owner != 0) {
        RgLinkedVectorSubtractTo(&model->linkedOffset, &model->position, &owner->position);
    }
}

/* Pairs two units as partners (the two leaves of a door), or unpairs when partner is null. */
void x3_RgDispModelLink(RgDispModel *model, RgDispModel *partner) {
    RgDispModel *oldPartner;

    if (partner == 0) {
        oldPartner = model->partnerModel;
        if (oldPartner != 0) {
            model->partnerModel = 0;
            oldPartner->partnerModel = 0;
        }
    } else {
        if (model->partnerModel != 0) {
            x3_RgDispModelLink(model, 0);
        }
        model->partnerModel = partner;
        partner->partnerModel = model;
    }
}

/* Read-only strings of the debug label text (the 8-byte packet heads are followed by a printf format). */
const char x3_gRgDispLabelKeyFormatText[8] = "\x12\x08\x08%03d";
const char x3_gRgDispLabelStateFormatText[8] = "\x12\x08\x08%08X";

/* Slot table and its end sentinel, the model pointers of RgDispModelFindByKey, the counters. */
RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];
s32 x3_rgDispModelIdCounter = 0;
