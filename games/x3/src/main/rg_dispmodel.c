#include "common.h"

#include "shared.h"
#include "vu0_macro.h"
#include "main/xenoActor.h"
#include "main/rg_dispmodel.h"
extern float x3_gEffectScaleConstant[];
extern const AlignedVector4 x3_MMathUnitVector;
void x3_sefRequestInitPlaced(void *effectObject);
void x3_sefSpawnEffectFromRequest(void *request);

typedef int s32;

typedef struct RgEffectRequest {
    unsigned char unmodeled_00[0x2c];
    s32 effectId; /* +0x2c */
    unsigned char unmodeled_30[0x40 - 0x30];
    AlignedVector4 position;   /* +0x40 */
    AlignedVector4 zeroVector; /* +0x50 */
    AlignedVector4 scale;      /* +0x60 */
    unsigned char unmodeled_70[0x80 - 0x70];
} RgEffectRequest;

/* Copies one 16-byte vector through $8 with lq/sq: the quadword copy of the matrix and slot code. */
static inline void RgCopyQuadword(AlignedVector4 *storedVector, const AlignedVector4 *loadedVector) {
    __asm__ __volatile__("lq $8, 0(%1)\n"
                         "sq $8, 0(%0)\n"
                         :
                         : "r"(storedVector), "r"(loadedVector)
                         : "$8");
}

/* Stores the float splatted to x, y and z (vf0 supplies w): the scalar-to-vector form used for scales. */
static inline void RgVu0SplatScalarXyz(AlignedVector4 *splatTarget, float splatScalar) {
    __asm__ __volatile__("mfc1 $8, %1\n"
                         "qmtc2 $8, vf1\n"
                         "vaddx.xyz vf2, vf0, vf1x\n"
                         "vmove.w vf2, vf0\n"
                         "sqc2 vf2, 0(%0)\n"
                         :
                         : "r"(splatTarget), "f"(splatScalar)
                         : "$8");
}

/* Starts an effect at the position (unit vector when null) with the scale constant gEffectScaleConstant[0]; returns
 * through sefSpawnEffectFromRequest. */
void x3_mapUnitEffectSpawn(s32 effectId, AlignedVector4 *spawnPosition) {
    RgEffectRequest effectRequest;
    const AlignedVector4 *effectPosition;

    x3_sefRequestInitPlaced(&effectRequest);
    effectRequest.effectId = effectId;
    effectPosition = spawnPosition;
    if (effectPosition == 0) {
        effectPosition = &x3_MMathUnitVector;
    }
    RgCopyQuadword(&effectRequest.position, effectPosition);
    RgVu0SplatScalarXyz(&effectRequest.scale, x3_gEffectScaleConstant[0]);
    x3_sefSpawnEffectFromRequest(&effectRequest);
}

typedef unsigned char u8;

extern RgDispModel x3_gMapUnitTable[RG_DISPMODEL_SLOT_COUNT];

/* Scaffold data of rg_dispmodel, named by its splat label (no config/symbols name exists). */
static int gMapUnitCount;

/* Empties the unit table: sets the unit count gMapUnitCount to 0 and clears all 255 slots (called when the field starts
 * and when a scene is set up or left, so units never survive a change of place). */
void x3_mapUnitTableClear(void) {
    gMapUnitCount = 0;
    memset(x3_gMapUnitTable, 0, sizeof(x3_gMapUnitTable));
}

/* Copies one vector through the scratch register $8 with lq/sq. */
static inline void rgCopyT0(AlignedVector4 *storedVector, AlignedVector4 *loadedVector) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)" : : "r"(storedVector), "r"(loadedVector) : "$8", "memory");
}

/* Same copy as rgCopyT0, with the source lanes also listed as memory inputs so the sq stays ordered after the reads. */
static inline void rgCopyWithMemInputs(AlignedVector4 *storedVector, AlignedVector4 *loadedVector) {
    __asm__ __volatile__("lq $8,0(%1)\n sq $8,0(%0)"
                         :
                         : "r"(storedVector), "r"(loadedVector), "m"(loadedVector->x), "m"(loadedVector->y),
                           "m"(loadedVector->z), "m"(loadedVector->w)
                         : "$8", "memory");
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
            rgCopyT0(&model->prevPosition, &model->position);
            rgCopyT0(&model->prevRotation, &model->rotation);
            rgCopyWithMemInputs(&model->prevScale, &model->scale);
            model->modelFlags = modelFlags & 0xf4fffffd;
        }
    }
}

void x3_sefEffectHandleRelease(s32 handle);

/* Kept apart from XenoActor: the enum-typed draw flags decide the emitted order of the blink update. */
enum BlinkDrawFlags {
    BLINK_DRAW_FLAGS_NONE = 0,
    BLINK_DRAW_FLAGS_WIDTH = 0x7fffffff /* only forces an int-wide enum */
};

/* The actor fields the blink countdown of mapUnitEffectsPass touches. */
typedef struct BlinkActorView {
    unsigned char unmodeled_00[0x90];
    enum BlinkDrawFlags drawFlags; /* +0x90 */
    f32 alpha;                     /* +0x94 */
} BlinkActorView;

typedef struct RgDispLoopBlock {
    unsigned char unmodeled_000[0x16C];
    f32 scale16C; /* +0x16C */
} RgDispLoopBlock;

extern RgDispLoopBlock x3_gGameLoopRuntimeStorage;
s32 x3_mapUnitTopPointGet(AlignedVector4 *out, RgDispModel *model);
void x3_sefHandleSetPosition(s32 effectHandle, AlignedVector4 *offset);

void x3_RgDispModelRelease(RgDispModel *model);

/* Copies one vector through $8 with lq/sq; the four lanes are listed as memory outputs. */
static inline void RgDispCopyVector(AlignedVector4 *storedVector, AlignedVector4 *loadedVector) {
    __asm__ __volatile__("lq $8,0(%5)\n sq $8,0(%4)"
                         : "=m"(storedVector->x), "=m"(storedVector->y), "=m"(storedVector->z), "=m"(storedVector->w)
                         : "r"(storedVector), "r"(loadedVector)
                         : "$8");
}

/* Stores the VU0 constant vf0 (zero on xyz) into the vector; the lanes are listed as memory outputs. */
static inline void RgDispZeroVector(AlignedVector4 *clearedVector) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(clearedVector->x), "=m"(clearedVector->y), "=m"(clearedVector->z),
                           "=m"(clearedVector->w)
                         : "r"(clearedVector));
}

/* Stores the float splatted to xyz with w from vf0: the scale vector of a scalar. */
static inline void RgDispScaleVector(AlignedVector4 *scaleTarget, f32 scaleFactor) {
    __asm__ __volatile__(
        "mfc1 $8, %5\n qmtc2 $8, $vf1\n vaddx.xyz $vf2, $vf0, $vf1x\n vmove.w $vf2, $vf0\n sqc2 $vf2, 0(%4)"
        : "=m"(scaleTarget->x), "=m"(scaleTarget->y), "=m"(scaleTarget->z), "=m"(scaleTarget->w)
        : "r"(scaleTarget), "f"(scaleFactor)
        : "$8");
}

/* Stores firstTerm + secondTerm on xyz with VU0 (w is kept from the first term). */
static inline void RgDispAddVector(AlignedVector4 *sumVector, AlignedVector4 *firstTerm, AlignedVector4 *secondTerm) {
    __asm__ __volatile__("lqc2 $vf1,0(%1)\n lqc2 $vf2,0(%2)\n vadd.xyz $vf1,$vf1,$vf2\n sqc2 $vf1,0(%0)"
                         :
                         : "r"(sumVector), "r"(firstTerm), "r"(secondTerm)
                         : "memory");
}

/* Effects pass of the frame, over the live units: frees the released ones (RgDispModelRelease), spawns or releases the
 * marker effect (0x1006401E chosen target, 0x1006401F in reach) when the examine bits change, moves it to the top of
 * the unit, and runs the blink of flag 0x200 on the actor alpha. */
void x3_mapUnitEffectsPass(void) {
    s32 modelIndex;
    RgDispModel *model;
    AlignedVector4 effectPosition;
    RgEffectRequest spawnRequest;
    s32 effectMode;
    BlinkActorView *actor;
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
                spawnRequest.effectId = (effectMode & 0x02000000) ? 0x1006401E : 0x1006401F;
                RgDispCopyVector(&spawnRequest.position, &model->position);
                RgDispZeroVector(&spawnRequest.zeroVector);
                RgDispScaleVector(&spawnRequest.scale, x3_gGameLoopRuntimeStorage.scale16C);
                model->effectHandle = ((s32 (*)(RgEffectRequest *spawn))x3_sefSpawnEffectFromRequest)(&spawnRequest);
            }
        }
        if (model->effectHandle != 0) {
            x3_mapUnitTopPointGet(&effectPosition, model);
            RgDispAddVector(&effectPosition, &effectPosition, &model->effectOffset);
            x3_sefHandleSetPosition(model->effectHandle, &effectPosition);
        }
        if ((model->modelFlags & 0x200) && (actor = (BlinkActorView *)model->actor) != 0) {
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
    void (*callback)(void);
    s32 effectHandle;
    s32 auxEffectHandle;
    s32 modelId;
    XenoActor *actor;

    callback = model->release;
    if (callback != 0) {
        callback();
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

/* Camera of the game loop; only the fields the model label code reads. */
typedef struct RgCamera {
    unsigned char unk_00[0x94];
    float depthBias; /* +0x94 */
    unsigned char unk_98[0xD0 - 0x98];
    unsigned char cameraViewBlock[0x10]; /* +0xD0: passed to MMathCalcDirVector */
} RgCamera;

typedef struct GameLoopRuntimeStorage {
    unsigned char unk_00[0x4];
    s32 labelFlags; /* +0x04, bits 0x10000 and 0x20000 tested by RgDispModelDrawDebugLabels */
    unsigned char unk_08[0x28 - 0x08];
    RgCamera *camera; /* +0x28 */
    unsigned char unk_2C[0x30 - 0x2C];
    AlignedVector4 viewDirection; /* +0x30, read by the dot product */
    AlignedVector4 clipPoint;     /* +0x40, the Vector4 passed to the clip */
    unsigned char unk_50[0x16C - 0x50];
    float unk_16C; /* +0x16C, the float pool entry 91 used by RgDispModelReset */
} GameLoopRuntimeStorage;

void x3_MMathCalcDirVector(AlignedVector4 *clearedVector, void *source, AlignedVector4 *extra);
float x3_MMathVectorDotProduct(AlignedVector4 *left, AlignedVector4 *right);
s32 x3_MMathRotTransPersClip(s32 *screen, RgCamera *camera, void *left, void *right);
extern const char x3_gRgDispLabelKeyFormatText[];
extern const char x3_gRgDispLabelStateFormatText[];
void x3_xglFontDebugPrintf(s32 x, s32 y, void *text, ...);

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
    GameLoopRuntimeStorage *loopRuntime = &x3_gGameLoopRuntimeStorage;

    x3_MMathCalcDirVector(&direction, loopRuntime->camera->cameraViewBlock, &model->position);
    dot = x3_MMathVectorDotProduct(&loopRuntime->viewDirection, &direction);
    if (dot + loopRuntime->camera->depthBias * 0.15915495f < 1.0f) {
        return;
    }
    if (x3_MMathRotTransPersClip(projected, loopRuntime->camera, &loopRuntime->clipPoint, &model->position) != 0) {
        return;
    }
    cellX = projected[0] >> 5;
    cellY = projected[1] >> 5;
    labelX = cellX - 902;
    labelY = cellY - 916;
    if ((loopRuntime->labelFlags & 0x10000) != 0) {
        sprintf(labelText, x3_gRgDispLabelKeyFormatText, model->lookupKey);
        x3_xglFontDebugPrintf(labelX, labelY, labelText);
    }
    if ((loopRuntime->labelFlags & 0x20000) != 0) {
        sprintf(labelText, x3_gRgDispLabelStateFormatText, model->stateBits);
        x3_xglFontDebugPrintf(cellX - 912, cellY - 911, labelText);
    }
}

void x3_RgDispModelUpdate(RgDispModel *model);

#define RG_DISPMODEL_SLOT_SIZE 0x230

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
void x3_MMathApplyMatrix(void *dst, void *matrix, void *src);
void x3_MMathScaleMatrix(void *dst, void *src, void *scale);
void x3_MMathTranslateMatrix(void *dst, void *src, void *offset);
void x3_XenoActorWrapRotation(XenoActor *actor);

void x3_RgDispModelAdvanceMoves(RgDispModel *self);
void x3_mapUnitSetPosition(RgDispModel *model, void *transformed);
void x3_mapUnitLightBuild(RgDispModel *model);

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
    void *matrix;
    RgDispPlayback *playback;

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
    case 0x10:
        playback = &model->playback;
        x3_MMathRotateMatrixYXZ(playback->playbackObject, &model->modelAngles, &model->rotation);
        x3_MMathScaleMatrix(playback->playbackObject, playback->playbackObject, &model->scale);
        matrix = playback->playbackObject;
        Vu0MMathSetTranslation(matrix, &model->position);
        x3_MMathTranslateMatrix(matrix, matrix, &actor->vector60);
        break;
    case 0x20000:
        playback = &model->playback;
        x3_MMathRotateMatrixYXZ(playback->playbackObject, &model->modelAngles, &model->rotation);
        x3_MMathScaleMatrix(playback->playbackObject, playback->playbackObject, &model->scale);
        Vu0MMathSetTranslation(playback->playbackObject, &model->position);
        break;
    }
}

void x3_mapUnitSetRotation(RgDispModel *model, Vector4 *vector);
void x3_mapUnitSetScale(RgDispModel *model, Vector4 *vector);
void x3_stagePartAlphaSet(s32 handle);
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
            if (self->playback.playbackObject != 0) {
                x3_sefHandleSetAlpha(self->playback.playbackObject, alphaNow);
            }
            break;
        case 0x10:
        case 0x100:
        case 0x2000:
        case 0x20000: x3_stagePartAlphaSet(self->playback.effectHandleId); break;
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

float *x3_stateBlockGet(RgDispModel *model);

/* Clears the vector by storing vf0. */
static inline void RgVu0ClearVector(AlignedVector4 *clearedVector) {
    __asm__ __volatile__("sqc2 $vf0, 0(%0)\n" : : "r"(clearedVector));
}

/* Stores the all-ones vector: vf0 lanes maxed against vf0.w (1.0). */
static inline void RgVu0SetOnesVector(AlignedVector4 *clearedVector) {
    __asm__ __volatile__("vmaxw.xyzw vf1, vf0, vf0w\n"
                         "sqc2 $vf1, 0(%0)\n"
                         :
                         : "r"(clearedVector));
}

/* Prepares a slot for a new unit: clears it, sets the flags to live, the ground mesh id and the binding id to -1, scale
 * and alpha to 1.0, the range, height band and bounce damping from the stage state, and the sector mask to 0x11111111.
 */
void x3_RgDispModelReset(RgDispModel *model) {
    float *gameStateFloats;
    s32 unsetId;

    gameStateFloats = x3_stateBlockGet(model);
    memset(model, 0, sizeof(RgDispModel));
    model->modelFlags = 1;
    unsetId = -1;
    model->id = unsetId;
    model->modelId = unsetId;
    RgVu0ClearVector(&model->position);
    RgVu0ClearVector(&model->prevPosition);
    RgVu0ClearVector(&model->rotation);
    RgVu0ClearVector(&model->prevRotation);
    RgVu0SetOnesVector(&model->scale);
    RgVu0SetOnesVector(&model->prevScale);
    RgVu0ClearVector(&model->linkedOffset);
    RgVu0ClearVector(&model->vectorB0);
    RgVu0ClearVector(&model->effectOffset);
    model->alpha = 1.0f;
    model->unk_146 = (s16)unsetId;
    model->unk_13C = 0x11111111;
    model->unk_130 = gameStateFloats[526];
    model->halfScale0 = gameStateFloats[527] * x3_gGameLoopRuntimeStorage.scale16C;
    model->halfScale1 = gameStateFloats[528] * x3_gGameLoopRuntimeStorage.scale16C;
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

extern RgDispModel *x3_gMapUnitPlayerPointers[];

/* Finds the live, unreleased unit with this key, probing like RgDispModelAlloc (key 0 returns the player unit at +0x100
 * of the game loop block, gMapUnitPlayerPointers[0]). */
RgDispModel *x3_RgDispModelFindByKey(s32 key) {
    RgDispModel *foundModel;
    s32 modelIndex;
    s32 slotsLeft;

    slotsLeft = 255;
    modelIndex = key % 255;
    if (key == 0) {
        return x3_gMapUnitPlayerPointers[0];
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

extern unsigned char x3_gLightSetBuffer[]; /* one past the end of gMapUnitTable */

/* Next live, unreleased unit after previousModel (or from the table start) whose kind shares a bit with kindMask: the
 * "for all units of kind X" loop. */
RgDispModel *x3_RgDispModelNextByKind(s32 kindMask, RgDispModel *previousModel) {
    RgDispModel *modelSlot;
    RgDispModel *modelsEnd;
    s32 liveFlags;

    modelSlot = previousModel ? previousModel + 1 : x3_gMapUnitTable;
    modelsEnd = (RgDispModel *)x3_gLightSetBuffer;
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
unsigned char x3_gLightSetBuffer[384];
RgDispModel *x3_gMapUnitPlayerPointers[27] = {0};
float x3_gEffectScaleConstant[] = {0.0f};
s32 x3_rgDispModelIdCounter = 0;
