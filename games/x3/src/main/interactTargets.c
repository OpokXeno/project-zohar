/* The interaction targets of the player: the units the player can talk to or examine this frame, sorted by distance.
 * For the port the units are the map unit records (RgDispModel) and their actors, and the sorted list holds the event
 * entries themselves (the original kept them in a table it declared as unit pointers). */
#include "common.h"

#include "shared.h"
#include "main/rg_dispmodel.h"
#include "main/xenoActor.h"
#include "main/gameLoop.h"
#include "main/undulate.h"
#include "main/xgl_2.h"
#include "main/interactTargets.h"

/* A distance above every candidate's: the start of the search for the nearest. */
#define INTERACT_DISTANCE_NONE (7 << 28)

extern s32 x3_gDispModelEventCount;
extern s32 x3_gDispModelPreviousEventCount;
extern InteractCandidate *x3_gDispModelEventSorted[INTERACT_CANDIDATE_COUNT];
extern InteractCandidate x3_gDispModelEventSlots[INTERACT_CANDIDATE_COUNT];

void x3_seVoiceStartDefault(unsigned int handle);

/* Per-frame rebuild of the list of interaction targets of the player: resets the pending event slots, collects the
   candidates (kind 0x10052 and 2), sorts them with interactCandidatesSort and starts the default voice (13) when the
   first event lacks flag 0x20000000. */
void x3_interactTargetsRebuild(void) {
    RgDispModel *owner;
    RgDispModel *candidate;

    owner = x3_RgDispModelFindByKey(0);
    x3_gDispModelPreviousEventCount = x3_gDispModelEventCount;
    x3_gDispModelEventCount = 0;
    memset(x3_gDispModelEventSorted, 0, sizeof(x3_gDispModelEventSorted));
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
    if (!(x3_interactTargetFind(0, 3)->slotEventKind & 0x20000000)) {
        x3_seVoiceStartDefault(13);
    }
}

f32 x3_MMathCalcDist(const Vector4 *fromPoint, const Vector4 *toPoint);
s32 x3_interactCandidatePush(s32 eventKind, f32 scale);
float x3_MMathVectorDotProduct(const Vector4 *a, const Vector4 *b);
Vector4 *x3_MMathCalcDirVector(Vector4 *outVector, const Vector4 *fromPoint, const Vector4 *toPoint);
s32 x3_mapUnitSectorClassify(RgDispModel *box, RgDispModel *point);

s32 x3_interactTargetOcclusionClear(RgDispModel *owner, RgDispModel *model);

/* Tests whether the player (owner) can interact with model: range, height band, sector mask, view direction and
   occlusion; a hit pushes it as an event (interactCandidatePush). The 0x400 flag skips the occlusion test. The range,
   the height band and the sector mask are the unit's halfScale0, halfScale1 and unk_13C, the view comes from the
   camera of the game loop block (its travel view: the field of view and the eye). */
s32 x3_interactTargetTest(RgDispModel *owner, RgDispModel *model) {
    AlignedVector4 targetPos;
    AlignedVector4 viewDir;
    f32 distance;
    f32 ownerHeight;
    f32 heightDelta;
    s32 sectorIndex;
    s32 sectorMask;
    f32 viewDot;
    XglCamera *camera;

    if (!(model->modelFlags & 0x200000)) {
        return 0;
    }
    targetPos = model->position;
    if (model->actor != 0) {
        targetPos.y += model->actor->extents.y * 0.5f;
    }
    distance = x3_MMathCalcDist(&owner->position, &targetPos);
    if (distance > model->halfScale0) {
        return 0;
    }
    ownerHeight = owner->position.y;
    heightDelta = ownerHeight - model->position.y;
    if (heightDelta < -model->halfScale1 || heightDelta > model->halfScale1) {
        return 0;
    }
    sectorIndex = x3_mapUnitSectorClassify(model, owner);
    sectorMask = 1 << (sectorIndex * 4);
    if (!((u32)model->unk_13C & sectorMask)) {
        return 0;
    }
    camera = GAME_LOOP_BLOCK->camera;
    x3_MMathCalcDirVector(&viewDir, &camera->travel.position, &targetPos);
    viewDot = x3_MMathVectorDotProduct(&GAME_LOOP_BLOCK->viewDirection, &viewDir);
    heightDelta = viewDot + camera->travel.fov * 0.15915495f;
    if (heightDelta < 1.0f) {
        return 0;
    }
    if (!(model->modelFlags & 0x400)) {
        if (!x3_interactTargetOcclusionClear(owner, model)) {
            return 0;
        }
    }
    return x3_interactCandidatePush(model->lookupKey, distance);
}

s32 x3_walkMeshSegmentClear(Vector4 *segmentFrom, Vector4 *segmentTo, MapCollisionObject *walker, MapRecord **cursor);
s32 x3_isPointNearSegmentXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, f32 radius);

/* The top of a unit's band: its position.y plus 95% of the height of its actor. */
static inline f32 distanceTop(RgDispModel *model) {
    return model->position.y + model->actor->extents.y * 0.95f;
}

/* Occlusion test: walkMeshSegmentClear must pass for the pair (with the collision object of the target's actor and the
   triangle of the owner's), then each other kind-0xD0 unit must clear it in height or pass isPointNearSegmentXZ with
   the radius of its actor. Returns 1 when clear. */
s32 x3_interactTargetOcclusionClear(RgDispModel *owner, RgDispModel *model) {
    s32 occlusionClear;
    RgDispModel *otherModel;
    f32 bottom;
    f32 top;

    occlusionClear = x3_walkMeshSegmentClear(&model->position, &owner->position, &model->actor->collision[0],
                                             &owner->actor->collision[0].record);
    if (occlusionClear) {
        bottom = model->position.y;
        top = distanceTop(model);
        otherModel = 0;
        occlusionClear = 1;
        while ((otherModel = x3_RgDispModelNextByKind(0xD0, otherModel)) != 0) {
            if (otherModel != model && !(otherModel->modelFlags & 0x0C) && otherModel->actor != 0 &&
                (otherModel->spawnKind != 16 || (otherModel->modelFlags & 0x200000))) {
                occlusionClear = x3_isPointNearSegmentXZ(&owner->position, &model->position, &otherModel->position,
                                                         otherModel->actor->extents.w) == 0;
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

/* Pushes a person as an event when its 0x04000000 flag is set, at the distance from the owner to its talk point. */
s32 x3_interactTargetPush(RgDispModel *owner, RgDispModel *model) {
    f32 distance;

    if (!(model->modelFlags & 0x04000000)) {
        return 0;
    }
    distance = x3_MMathCalcDist(&owner->position, &model->vectorB0);
    return x3_interactCandidatePush(model->lookupKey | 0x20000000, distance);
}

/* Appends one event (kind, scale * 1000) to the 20-slot array; returns 0 when it is full. */
s32 x3_interactCandidatePush(s32 eventKind, f32 scale) {
    s32 eventIndex;
    s32 *pendingCount;
    InteractCandidate *candidateSlot;

    if (x3_gDispModelEventCount >= INTERACT_CANDIDATE_COUNT) {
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
        best = INTERACT_DISTANCE_NONE;
        candidateSlot = x3_gDispModelEventSlots;
        for (j = 0; j < x3_gDispModelEventCount; j++, candidateSlot++) {
            if ((candidateSlot->slotEventKind & 0x40000000) && candidateSlot->distanceMilli < best) {
                x3_gDispModelEventSorted[i] = candidateSlot;
                best = candidateSlot->distanceMilli;
            }
        }
        candidateSlot = x3_gDispModelEventSorted[i];
        candidateSlot->slotEventKind &= ~0x40000000;
    }
}

/* Returns the number of pending events. */
s32 x3_eventCountGet(void) {
    return x3_gDispModelEventCount;
}

/* Finds an entry of the event array by key (its flags): mode 0 exact, 1 previous, 2 next, 3 the first entry. */
InteractCandidate *x3_interactTargetFind(s32 key, u32 selectionMode) {
    InteractCandidate *candidate;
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
            if (candidate->slotEventKind == key) {
                return candidate;
            }
        }
        break;
    case 1:
        for (i = 0; i < x3_gDispModelEventCount; i++) {
            candidate = x3_gDispModelEventSorted[i];
            if (candidate->slotEventKind == key) {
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
            if (candidate->slotEventKind == key) {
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

/* Sets the 0x08000000 or 0x02000000 flag of the unit whose key is key & 0xFFFFFF, by the flags of the event entry. */
s32 x3_eventKeyApplyToRecord(s32 key) {
    InteractCandidate *eventEntry;
    RgDispModel *displayRecord;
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
    if (eventEntry->slotEventKind & 0x20000000) {
        displayRecord->modelFlags |= 0x08000000;
    } else {
        displayRecord->modelFlags |= 0x02000000;
    }
    return 1;
}

/* Frame driver: keeps the talk entry of the player (its kind block) on the first event while that event still
 * exists. */
void x3_interactTargetFrameDriver(void) {
    RgDispModel *owner;
    InteractCandidate *firstEvent;

    owner = x3_RgDispModelFindByKey(0);
    if (owner == 0) {
        return;
    }
    x3_interactTargetsRebuild();
    if (owner->talkEntry == 0) {
        if (x3_eventCountGet() == 0) {
            return;
        }
        firstEvent = x3_interactTargetFind(0, 3);
        owner->talkEntry = firstEvent->slotEventKind;
        x3_eventKeyApplyToRecord(owner->talkEntry);
        return;
    }
    if (x3_interactTargetFind(owner->talkEntry, 0) == 0) {
        owner->talkEntry = 0;
        return;
    }
    x3_eventKeyApplyToRecord(owner->talkEntry);
}

void x3_Game(void);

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

InteractCandidate x3_gDispModelEventSlots[INTERACT_CANDIDATE_COUNT];
InteractCandidate *x3_gDispModelEventSorted[INTERACT_CANDIDATE_COUNT];
