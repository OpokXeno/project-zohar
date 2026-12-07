#include "common.h"

#include "shared.h"
#include "quadword.h"
typedef int s32;

extern s32 x3_gDispModelEventCount;

typedef struct DispModelBlock {
    u8 unmodeled_00[0xC0];
    s32 lookupKey;
} DispModelBlock;

typedef struct DistancePose {
    u8 unmodeled_00[0x14];
    f32 scaleAt14;
    u8 unmodeled_18[0x1C - 0x18];
    f32 scaleAt1C;
    u8 unmodeled_20[0x6A0 - 0x20];
} DistancePose;

typedef struct DistanceModel {
    u32 modelFlags;
    u8 unmodeled_04[0x10 - 0x04];
    s32 displayKind;
    u8 unmodeled_14[0x24 - 0x14];
    DistancePose *pose;
    s32 eventKind;
    u8 unmodeled_2C[0x40 - 0x2C];
    Vector4 position;
    u8 unmodeled_50[0xB0 - 0x50];
    Vector4 distanceTarget;
    u8 unmodeled_C0[0x134 - 0xC0];
    f32 eventRange;
    f32 heightBand;
    u32 sectorMaskBits;
    u8 unmodeled_140[0x150 - 0x140];
    DispModelBlock eventKeyBlock;
} DistanceModel;

extern s32 x3_gDispModelPreviousEventCount;
extern DistanceModel *x3_gDispModelEventSorted[];
DistanceModel *x3_RgDispModelFindByKey(s32 key);
DistanceModel *x3_RgDispModelNextByKind(s32 displayKind, DistanceModel *prev);
s32 x3_interactTargetTest(DistanceModel *owner, DistanceModel *model);

s32 x3_interactTargetPush(DistanceModel *owner, DistanceModel *model);
void x3_interactCandidatesSort(void);

/* The event array: each slot holds slotEventKind (flag bits 0x40000000 and 0x20000000 mark state) and distanceMilli. */
DistanceModel *x3_interactTargetFind(s32 key, u32 selectionMode);
void x3_seVoiceStartDefault(unsigned int handle);

/* Per-frame rebuild of the list of interaction targets of the player: resets the pending event slots, collects the
   candidates (kind 0x10052 and 2), sorts them with interactCandidatesSort and starts the default voice (13) when the
   first event lacks flag 0x20000000. */
void x3_interactTargetsRebuild(void) {
    DistanceModel *owner;
    DistanceModel *candidate;

    owner = x3_RgDispModelFindByKey(0);
    x3_gDispModelPreviousEventCount = x3_gDispModelEventCount;
    x3_gDispModelEventCount = 0;
    memset(x3_gDispModelEventSorted, 0, 0x50);
    if (!(owner->modelFlags & 0x400000)) {
        return;
    }
    candidate = 0;
    while ((candidate = x3_RgDispModelNextByKind(0x10052, candidate)) != 0) {
        if (x3_interactTargetTest(owner, candidate)) {
            candidate->modelFlags |= 0x01000000;
        }
    }
    candidate = 0;
    while ((candidate = x3_RgDispModelNextByKind(2, candidate)) != 0) {
        x3_interactTargetPush(owner, candidate);
    }
    x3_interactCandidatesSort();
    if (x3_gDispModelPreviousEventCount != 0) {
        return;
    }
    if (x3_gDispModelEventCount == 0) {
        return;
    }
    if (!(x3_interactTargetFind(0, 3)->modelFlags & 0x20000000)) {
        x3_seVoiceStartDefault(13);
    }
}

f32 x3_MMathCalcDist(const Vector4 *fromPoint, const Vector4 *toPoint);
s32 x3_interactCandidatePush(s32 eventKind, f32 scale);

typedef struct DistanceCamera {
    u8 unmodeled_00[0x94];
    f32 fov;
    u8 unmodeled_98[0xD0 - 0x98];
    u8 eye[0x10];
} DistanceCamera;

typedef struct DistanceLoopRuntime {
    u8 unmodeled_00[0x28];
    DistanceCamera *camera;
    u8 unmodeled_2C[0x30 - 0x2C];
    Vector4 direction;
} DistanceLoopRuntime;

extern DistanceLoopRuntime x3_gGameLoopRuntimeStorage;
float x3_MMathVectorDotProduct(const Vector4 *a, const Vector4 *b);
void x3_MMathCalcDirVector(Vector4 *dst, void *eye, Vector4 *pos);
s32 x3_mapUnitSectorClassify(DistanceModel *box, DistanceModel *point);

s32 x3_interactTargetOcclusionClear(DistanceModel *owner, DistanceModel *model);

/* Tests whether the player (owner) can interact with model: range, height band, sector mask, view direction and
   occlusion; a hit pushes it as an event (interactCandidatePush). The 0x400 flag skips the occlusion test. */
s32 x3_interactTargetTest(DistanceModel *owner, DistanceModel *model) {
    AlignedVector4 targetPos;
    AlignedVector4 viewDir;
    f32 distance;
    f32 ownerHeight;
    f32 heightDelta;
    s32 sectorIndex;
    s32 sectorMask;
    f32 viewDot;

    if (!(model->modelFlags & 0x200000)) {
        return 0;
    }
    QuadwordCopyT0NoClobber(&targetPos, &model->position);
    if (model->pose != 0) {
        targetPos.y += model->pose->scaleAt14 * 0.5f;
    }
    distance = x3_MMathCalcDist(&owner->position, &targetPos);
    if (distance > model->eventRange) {
        return 0;
    }
    ownerHeight = owner->position.y;
    heightDelta = ownerHeight - model->position.y;
    if (heightDelta < -model->heightBand || heightDelta > model->heightBand) {
        return 0;
    }
    sectorIndex = x3_mapUnitSectorClassify(model, owner);
    sectorMask = 1 << (sectorIndex * 4);
    if (!(model->sectorMaskBits & sectorMask)) {
        return 0;
    }
    x3_MMathCalcDirVector(&viewDir, x3_gGameLoopRuntimeStorage.camera->eye, &targetPos);
    viewDot = x3_MMathVectorDotProduct(&x3_gGameLoopRuntimeStorage.direction, &viewDir);
    heightDelta = viewDot + x3_gGameLoopRuntimeStorage.camera->fov * 0.15915495f;
    if (heightDelta < 1.0f) {
        return 0;
    }
    if (!(model->modelFlags & 0x400)) {
        if (!x3_interactTargetOcclusionClear(owner, model)) {
            return 0;
        }
    }
    return x3_interactCandidatePush(model->eventKind, distance);
}

s32 x3_walkMeshSegmentClear(Vector4 *a, Vector4 *b, void *c, void *d);
s32 x3_isPointNearSegmentXZ(Vector4 *a, Vector4 *b, Vector4 *c, f32 scale);

/* The top of a model's band: its position.y plus 95% of pose scaleAt14. */
static inline f32 distanceTop(DistanceModel *model) {
    return model->position.y + model->pose->scaleAt14 * 0.95f;
}

/* Occlusion test: walkMeshSegmentClear must pass for the pair, then each other kind-0xD0 model must clear it in height
   or pass isPointNearSegmentXZ. Returns 1 when clear. */
s32 x3_interactTargetOcclusionClear(DistanceModel *owner, DistanceModel *model) {
    s32 occlusionClear;
    DistanceModel *otherModel;
    f32 bottom;
    f32 top;
    Vector4 unused; /* kept: its stack slot keeps the frame layout that matches */

    occlusionClear = x3_walkMeshSegmentClear(&model->position, &owner->position, model->pose + 1, owner->pose + 1);
    if (occlusionClear) {
        bottom = model->position.y;
        top = distanceTop(model);
        otherModel = 0;
        occlusionClear = 1;
        while ((otherModel = x3_RgDispModelNextByKind(0xD0, otherModel)) != 0) {
            if (otherModel != model && !(otherModel->modelFlags & 0x0C) && otherModel->pose != 0 &&
                (otherModel->displayKind != 16 || (otherModel->modelFlags & 0x200000))) {
                occlusionClear = x3_isPointNearSegmentXZ(&owner->position, &model->position, &otherModel->position,
                                                      otherModel->pose->scaleAt1C) == 0;
                if (!occlusionClear) {
                    if (distanceTop(otherModel) <= bottom) {
                        occlusionClear = 1;
                    }
                    if (top <= otherModel->position.y) {
                        occlusionClear = 1;
                    }
                    if (!occlusionClear) {
                        break;
                    }
                }
            }
        }
    }
    return occlusionClear;
}

/* Pushes model as an event when its 0x04000000 flag is set, at the owner-to-target distance. */
s32 x3_interactTargetPush(DistanceModel *owner, DistanceModel *model) {
    f32 distance;

    if (!(model->modelFlags & 0x04000000)) {
        return 0;
    }
    distance = x3_MMathCalcDist(&owner->position, &model->distanceTarget);
    return x3_interactCandidatePush(model->eventKind | 0x20000000, distance);
}

typedef struct InteractCandidate {
    s32 slotEventKind;
    s32 distanceMilli;
} InteractCandidate;

extern InteractCandidate x3_gDispModelEventSlots[];

/* Appends one event (kind, scale * 1000) to the 20-slot array; returns 0 when it is full. */
s32 x3_interactCandidatePush(s32 eventKind, f32 scale) {
    s32 eventIndex;
    s32 *pendingCount;
    InteractCandidate *candidateSlot;

    if (x3_gDispModelEventCount >= 20) {
        return 0;
    }
    pendingCount = &x3_gDispModelEventCount;
    eventIndex = *pendingCount;
    *pendingCount = eventIndex + 1;
    candidateSlot = &x3_gDispModelEventSlots[eventIndex];
    candidateSlot->slotEventKind = eventKind;
    candidateSlot->distanceMilli = (s32)(scale * 1000.0f);
    return 1;
}

/* Sets the pending 0x40000000 bit of an event slot's kind; interactCandidatesSort clears it again. */
static inline void interactCandidateMark(s32 *slotEventKind) {
    *slotEventKind |= 0x40000000;
}

/* Orders the pending events by value: marks each one with 0x40000000, then fills gDispModelEventSorted from the
   smallest marked value upward, clearing each mark as it is taken. */
void x3_interactCandidatesSort(void) {
    s32 i;
    s32 j;
    s32 best;
    s32 pendingCount;
    InteractCandidate *candidateSlot;

    pendingCount = x3_gDispModelEventCount;
    candidateSlot = x3_gDispModelEventSlots;
    for (j = 0; j < pendingCount; j++, candidateSlot++) {
        interactCandidateMark(&candidateSlot->slotEventKind);
    }
    for (i = 0; i < x3_gDispModelEventCount; i++) {
        best = 0x70000000;
        candidateSlot = x3_gDispModelEventSlots;
        for (j = 0; j < x3_gDispModelEventCount; j++, candidateSlot++) {
            if ((candidateSlot->slotEventKind & 0x40000000) && candidateSlot->distanceMilli < best) {
                x3_gDispModelEventSorted[i] = (DistanceModel *)candidateSlot;
                best = candidateSlot->distanceMilli;
            }
        }
        candidateSlot = (InteractCandidate *)x3_gDispModelEventSorted[i];
        candidateSlot->slotEventKind &= ~0x40000000;
    }
}

/* Returns the number of pending events. */
s32 x3_eventCountGet(void) {
    return x3_gDispModelEventCount;
}

/* Finds an entry of the event array by key (its flags): mode 0 exact, 1 previous, 2 next, 3 the first entry. */
DistanceModel *x3_interactTargetFind(s32 key, u32 selectionMode) {
    DistanceModel *candidate;
    s32 pendingCount;
    s32 i;

    pendingCount = x3_gDispModelEventCount;
    if (pendingCount == 0) {
        return 0;
    }
    if (key == 0) {
        return x3_gDispModelEventSorted[0];
    }
    switch (selectionMode) {
    case 0:
        for (i = 0; i < x3_gDispModelEventCount; i++) {
            candidate = x3_gDispModelEventSorted[i];
            if (candidate->modelFlags == key) {
                return candidate;
            }
        }
        break;
    case 1:
        for (i = 0; i < x3_gDispModelEventCount; i++) {
            candidate = x3_gDispModelEventSorted[i];
            if (candidate->modelFlags == key) {
                break;
            }
        }
        if (i == pendingCount) {
            return x3_gDispModelEventSorted[0];
        }
        i = i - 1;
        if (i < 0) {
            i = pendingCount - 1;
        }
        return x3_gDispModelEventSorted[i];
    case 2:
        for (i = 0; i < x3_gDispModelEventCount; i++) {
            candidate = x3_gDispModelEventSorted[i];
            if (candidate->modelFlags == key) {
                break;
            }
        }
        if (i == pendingCount) {
            return x3_gDispModelEventSorted[0];
        }
        i = i + 1;
        if (i >= pendingCount) {
            i = 0;
        }
        return x3_gDispModelEventSorted[i];
    case 3: return x3_gDispModelEventSorted[0];
    default: break;
    }
    return 0;
}

/* Sets the 0x08000000 or 0x02000000 flag of the display record whose key is key & 0xFFFFFF, by the flags of the event
 * entry. */
s32 x3_eventKeyApplyToRecord(s32 key) {
    DistanceModel *eventEntry;
    DistanceModel *displayRecord;
    s32 recordKey;

    eventEntry = x3_interactTargetFind(key, 0);
    recordKey = key & 0xFFFFFF;
    if (eventEntry == 0) {
        return 0;
    }
    displayRecord = x3_RgDispModelFindByKey(recordKey);
    if (displayRecord == 0) {
        return 0;
    }
    if (eventEntry->modelFlags & 0x20000000) {
        displayRecord->modelFlags |= 0x08000000;
    } else {
        displayRecord->modelFlags |= 0x02000000;
    }
    return 1;
}

/* Frame driver: keeps block->lookupKey pointing at the first event while the event entry still exists. */
void x3_interactTargetFrameDriver(void) {
    DistanceModel *owner;
    DispModelBlock *modelBlock;
    DistanceModel *firstEvent;

    owner = x3_RgDispModelFindByKey(0);
    if (owner == 0) {
        return;
    }
    modelBlock = &owner->eventKeyBlock;
    x3_interactTargetsRebuild();
    if (modelBlock->lookupKey == 0) {
        if (x3_eventCountGet() == 0) {
            return;
        }
        firstEvent = x3_interactTargetFind(0, 3);
        modelBlock->lookupKey = firstEvent->modelFlags;
        x3_eventKeyApplyToRecord(modelBlock->lookupKey);
        return;
    }
    if (x3_interactTargetFind(modelBlock->lookupKey, 0) == 0) {
        modelBlock->lookupKey = 0;
        return;
    }
    x3_eventKeyApplyToRecord(modelBlock->lookupKey);
}

void x3_Game();

/* Only calls Game; it is not a counter refresh (the caller is not yet identified). */
void x3_gameEnter(void) {
    x3_Game();
}

s32 x3_gDispModelEventCount = 0;
s32 x3_gDispModelPreviousEventCount = 0;
char x3_gEffectCommandNameMotText[8] = "mot";
char x3_gEffectCommandNameMdlText[8] = "mdl";
char x3_gEffectCommandNameEneText[8] = "ene";
char x3_gEffectCommandNameActText[8] = "act";
char x3_gEffectCommandNameMapText[4] = "map";

InteractCandidate x3_gDispModelEventSlots[20];
DistanceModel *x3_gDispModelEventSorted[20];
