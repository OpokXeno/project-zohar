#include "common.h"
#include "x3_original_defect.h"
#include "main/cameraModule.h"
#include "main/cameraShared.h"
#include "main/rg_dispmodel.h"
#include "main/sb_vm.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "vu0_macro.h"

#include "main/xglPointSegment.h"
void x3_objectUpdateAngles(ObjectTransform *transform);
void x3_objectApplyAxisFlags(ObjectTransform *transform);
float x3_xglPointLength(Vector4 *a, Vector4 *b);
void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *format, ...);

/* JP: カメラ座標を見失いました。
 * EN: Lost track of the camera position. */
const unsigned char x3_gCameraPathMissingText[32] =
    "\xa5\xab\xa5\xe1\xa5\xe9\xba\xc2\xc9\xb8\xa4\xf2\xb8\xab\xbc\xba\xa4\xa4\xa4\xde\xa4\xb7\xa4\xbf\xa1\xa3";

extern SbNativeMethod x3_gCameraOffsetNativeMethods[];

/* Registers the camera native methods (gCameraOffsetNativeMethods) under the owner name "inv". */
void x3_cameraNativesRegister(void) {
    x3_sbNativeOwnerAdd("inv", x3_gCameraOffsetNativeMethods);
}

void x3_cameraActorFalloffReset(void);
void x3_cameraFalloffFractionsSet(f32 x, f32 y);

/* Camera module init: default actor falloff fractions 0.31 and 0.62, reset of the actor falloffs, then the native
 * registration. */
void x3_cameraInitModule(void) {
    x3_cameraFalloffFractionsSet(0.31f, 0.62f);
    x3_cameraActorFalloffReset();
    x3_cameraNativesRegister();
}

f32 x3_cameraActorFalloff(Vector4 *actorPos, Vector4 *refPos);

/* Per-frame: for each actor in display class 0x8006 with draw flag 0x20000, stores the falloff of its distance to the
 * camera position (cameraActorFalloff) in its field at +0x98. */
void x3_cameraActorFalloffUpdate(void) {
    RgDispModel *slot;
    RgDispModel *refModel;
    XenoActor *refActor;
    XenoActor *actor;

    slot = 0;
    if (x3_gCameraModeState[0] == -1) {
        return;
    }
    refModel = x3_RgDispModelFindByKey(0);
    if (refModel == 0) {
        /* B13: the original reads the actor of the reference model without testing the model */
        X3_ORIGINAL_DEFECT(B13, "cameraActorFalloffUpdate: no reference display model");
        return;
    }
    refActor = refModel->actor;
    if (refActor == 0) {
        return;
    }
    for (;;) {
        slot = x3_RgDispModelNextByKind(0x8006, slot);
        if (slot == 0) {
            break;
        }
        actor = slot->actor;
        if ((actor->drawFlags & 0x20000) != 0) {
            actor->cameraFalloff = x3_cameraActorFalloff(&actor->position, &refActor->position);
        }
    }
}

/* Resets the falloff (field at +0x98) to 1.0 on every actor in display class 0x8006. */
void x3_cameraActorFalloffReset(void) {
    RgDispModel *slot;

    slot = 0;
    for (;;) {
        slot = x3_RgDispModelNextByKind(0x8006, slot);
        if (slot == 0) {
            break;
        }
        slot->actor->cameraFalloff = 1.0f;
    }
}

/* Stores the two actor falloff fractions (near and far, of the distance from the camera to the reference actor) in
 * gCameraFalloffFractions[0] and gCameraFalloffFractions[1]. */
void x3_cameraFalloffFractionsSet(f32 x, f32 y) {
    x3_gCameraFalloffFractions[0] = x;
    x3_gCameraFalloffFractions[1] = y;
}

/* Returns a 0..1 falloff for an actor position, from the near (gCameraFalloffFractions[0]) and far
 * (gCameraFalloffFractions[1]) fractions of the distance between the camera position and refPos. */
f32 x3_cameraActorFalloff(Vector4 *actorPos, Vector4 *refPos) {
    f32 refDistance;
    f32 nearDistance;
    f32 farDistance;
    f32 distance;

    refDistance = x3_xglPointLength(x3_gCameraSlotPointers.position, refPos);
    farDistance = refDistance;
    farDistance = farDistance * x3_gCameraFalloffFractions[1];
    nearDistance = refDistance * x3_gCameraFalloffFractions[0];
    distance = x3_xglPointLength(x3_gCameraSlotPointers.position, actorPos);
    if (distance == 0.0f) {
        return 0.0f;
    }
    if (farDistance == nearDistance) {
        return 0.0f;
    }
    if (distance <= nearDistance) {
        return 0.0f;
    }
    if (farDistance <= distance) {
        return 1.0f;
    }
    return zgs_console_div((distance - nearDistance), (farDistance - nearDistance));
}

s32 x3_cameraPendingFlag = 0;

/* Clears the pending-save flag without restoring the saved camera. */
void x3_cameraPendingClear(void) {
    x3_cameraPendingFlag = 0;
}

static f32 sCameraPendingFloat;
/* The three camera slots: the camera position, the angles and the field of view. game_camera.c points them at the
 * studio camera. */
CameraSlotPointers x3_gCameraSlotPointers;
Vector4 x3_gCameraPendingPosition;
Vector4 x3_gCameraPendingAngles;

/* Restores the saved camera position, angles and field of view when a save is pending, then clears the pending flag. */
void x3_cameraPendingRestore(void) {
    if (x3_cameraPendingFlag == 0) {
        return;
    }
    *x3_gCameraSlotPointers.position = x3_gCameraPendingPosition;
    *x3_gCameraSlotPointers.angles = x3_gCameraPendingAngles;
    *x3_gCameraSlotPointers.fovSlot = sCameraPendingFloat;
    x3_cameraPendingFlag = 0;
}

/* Saves the camera position, angles and field of view unless a save is already pending, and sets the pending flag. */
void x3_cameraPendingSave(void) {
    if (x3_cameraPendingFlag != 0) {
        return;
    }
    x3_gCameraPendingPosition = *x3_gCameraSlotPointers.position;
    x3_gCameraPendingAngles = *x3_gCameraSlotPointers.angles;
    x3_cameraPendingFlag = 1;
    sCameraPendingFloat = *x3_gCameraSlotPointers.fovSlot;
}

/* A block of the path file: the number of entries in use, then the entries as offsets from the start of the block. The
 * offsets are the file's own 32-bit values and stay as loaded. */
typedef struct OffsetBlockList {
    s32 inUse;      /* 0x00 */
    s32 offsets[1]; /* 0x04 */
} OffsetBlockList;

/* One path block: the number of entries in use, then the offsets from the start of the block of its three entries. */
typedef struct OffsetBlockWords {
    s32 inUse;        /* 0x00 */
    s32 firstOffset;  /* 0x04 */
    s32 secondOffset; /* 0x08 */
    s32 thirdOffset;  /* 0x0C */
} OffsetBlockWords;

/* The list of path blocks (record group 0xC00 of the map), or 0. */
static OffsetBlockList *sCameraPathBlocks;

/* Keeps the first record group of type 0xC00 (the list of path blocks) in sCameraPathBlocks. Nothing is allocated. */
void x3_cameraPathBlocksSelect(void) {
    sCameraPathBlocks = (OffsetBlockList *)x3_mapRecordGroupFind(0xC00, -1);
}

/* A path entry of an offset block: key range and kind. */
typedef struct PathEntry {
    s32 count;        /* 0x00 */
    s32 state;        /* 0x04 */
    f32 lowKey;       /* 0x08 */
    f32 highKey;      /* 0x0C */
    s32 rowStep;      /* 0x10 */
    signed char kind; /* 0x14: 2 closes the loop */
} PathEntry;

OffsetBlockWords *x3_offsetBlockGetIndexed(OffsetBlockList *block, s32 index);
void *x3_blockGetFirstEntry(OffsetBlockWords *offsetBlock);
void *x3_blockGetSecondEntry(OffsetBlockWords *offsetBlock);
void *x3_offsetBlockGetThirdPath(OffsetBlockWords *offsetBlock);
void x3_cameraKeyEase(f32 *value, s32 mode, f32 start, f32 end);
void x3_segmentTableSelect(void *entry);
s32 x3_segmentFindKeyOfPoint(void *self, void *point);
s32 x3_segmentSplineSample(void *outPoint, f32 key);

/* A path entry exists when its pointer is not null. */
static inline int hasPath(void *pathEntry) {
    return pathEntry != 0;
}

/* Advances the object along its path: samples the first, second or third entry of the offset block at
 * recordId, or moves the target by the look-at offset when no path entry exists. */
void x3_objectAdvanceAlongPath(ObjectTransform *transform) {
    OffsetBlockWords *offsetBlock;
    PathEntry *firstPath;
    void *secondPath;
    void *thirdPath;
    f32 pathKey;
    u8 followFirstEntry;

    if (sCameraPathBlocks != 0) {
        if (transform->recordId != 9999) {
            offsetBlock = x3_offsetBlockGetIndexed(sCameraPathBlocks, transform->recordId);
            if (offsetBlock != 0) {
                if (offsetBlock->inUse != 0) {
                    secondPath = x3_blockGetSecondEntry(offsetBlock);
                    firstPath = x3_blockGetFirstEntry(offsetBlock);
                    thirdPath = x3_offsetBlockGetThirdPath(offsetBlock);
                    x3_segmentTableSelect(firstPath);
                    if (x3_segmentFindKeyOfPoint(&pathKey, transform->trackPoint) == 0) {
                        x3_xglFontDebugPrintAt(0x32, 0x32, (const char *)x3_gCameraPathMissingText);
                    } else {
                        x3_cameraKeyEase(&pathKey, firstPath->kind == 2, firstPath->lowKey, firstPath->highKey);
                        x3_segmentTableSelect(secondPath);
                        x3_segmentSplineSample(transform, pathKey);
                        followFirstEntry = transform->flags & 1;
                        if (followFirstEntry != 0) {
                            x3_segmentTableSelect(firstPath);
                            x3_segmentSplineSample(transform->targetPosition, pathKey);
                        } else if (hasPath(thirdPath)) {
                            x3_segmentTableSelect(thirdPath);
                            x3_segmentSplineSample(transform->targetPosition, pathKey);
                        } else {
                            Vu0AddVector(transform->targetPosition, transform->targetPosition, transform->lookAtOffset);
                        }
                        x3_objectUpdateAngles(transform);
                    }
                }
            }
        }
    }
}

/* Returns the entry at index of an offset block, or 0 when the block, index or entry is unused. */
OffsetBlockWords *x3_offsetBlockGetIndexed(OffsetBlockList *block, s32 index) {
    OffsetBlockWords *entry;

    if (block == 0) {
        return 0;
    }
    if (block->inUse == 0) {
        return 0;
    }
    if (index < 0) {
        return 0;
    }
    if (index >= block->inUse) {
        return 0;
    }
    entry = (OffsetBlockWords *)((u8 *)block + block->offsets[index]);
    if (entry->inUse == 0) {
        return 0;
    }
    return entry;
}

/* Returns the first entry of an in-use offset block (its firstOffset), or 0 when the block is unused. */
void *x3_blockGetFirstEntry(OffsetBlockWords *offsetBlock) {
    if (offsetBlock->inUse == 0) {
        return 0;
    }
    return (u8 *)offsetBlock + offsetBlock->firstOffset;
}

/* Returns the second entry of an in-use offset block (its secondOffset), or 0 when the block is unused. */
void *x3_blockGetSecondEntry(OffsetBlockWords *offsetBlock) {
    if (offsetBlock->inUse == 0) {
        return 0;
    }
    return (u8 *)offsetBlock + offsetBlock->secondOffset;
}

/* Returns the third offset entry of an in-use block with at least 3 entries, or 0. */
void *x3_offsetBlockGetThirdPath(OffsetBlockWords *offsetBlock) {
    if (offsetBlock->inUse == 0) {
        return 0;
    }
    if (offsetBlock->inUse < 3) {
        return 0;
    }
    return (u8 *)offsetBlock + offsetBlock->thirdOffset;
}

static Vector4 sCameraSmoothPosition;

/* Eases a position toward the stored copy sCameraSmoothPosition by 0.25 and stores the result back into both. */
void x3_cameraPositionSmooth(Vector4 *position) {
    if (X3_CAMERA_PREVIOUS_INDEX == -1) {
        sCameraSmoothPosition = *position;
    }
    x3_vector3fLerp(position, &sCameraSmoothPosition, position, 0.25f);
    sCameraSmoothPosition = *position;
}

s32 x3_cameraEntryChanged(void);
static f32 sCameraEaseLast;

/* Eases the path key: moves it 20 percent of the way from the key of the last frame (restarting after a change of
 * camera), a closed path (closed != 0) takes the short way round within [start, end]. */
void x3_cameraKeyEase(f32 *value, s32 closed, f32 start, f32 end) {
    f32 span;
    f32 diff;
    f32 wrapDistance;
    f32 easeStep;

    if (x3_cameraEntryChanged() != 0) {
        sCameraEaseLast = *value;
    }
    if (closed == 0) {
        x3_floatLerp(value, sCameraEaseLast, *value, 0.2f);
    } else {
        span = end - start;
        diff = *value - sCameraEaseLast;
        if (__builtin_fabsf(diff) < span * 0.5f) {
            x3_floatLerp(value, sCameraEaseLast, *value, 0.2f);
        } else {
            wrapDistance = span - __builtin_fabsf(diff);
            easeStep = wrapDistance * 0.2f;
            if (0.0f < diff) {
                *value = sCameraEaseLast - easeStep;
            } else {
                *value = sCameraEaseLast + easeStep;
            }
            while (*value < start) {
                *value = *value + span;
            }
            while (end < *value) {
                *value = *value - span;
            }
        }
    }
    sCameraEaseLast = *value;
}

/* The two fields of a camera entry that the comparison of entries reads. */
typedef struct CameraEntryView {
    u8 kind;               /* 0x00 */
    u8 unmodeled_01[0x93]; /* 0x01 */
    s16 recordId;          /* 0x94 */
} CameraEntryView;

/* Returns 1 when the previous camera index is -1 or the entries of the previous and the current camera differ in motion
 * kind or record id, 0 when they match. It compares entries, not camera modes. */
s32 x3_cameraEntryChanged(void) {
    CameraEntryView *first;
    CameraEntryView *second;

    if (x3_gCameraModeState[2] == x3_gCameraModeState[1]) {
        return 0;
    }
    if (x3_gCameraModeState[2] == -1) {
        return 1;
    }
    first = x3_cameraGetEntry(x3_gCameraModeState[2]);
    second = x3_cameraGetEntry(x3_gCameraModeState[1]);
    if (first == 0 || second == 0) {
        /* B14: the original reads the entries without testing them, a camera number of 40 or more has none */
        X3_ORIGINAL_DEFECT(B14, "cameraEntryChanged: camera number outside the table of entries");
        return 1;
    }
    if (first->kind != second->kind) {
        return 1;
    }
    return first->recordId != second->recordId;
}

/* Adds the look-at offset to the target position, then updates the object angles. */
void x3_objectAdvanceAndAim(ObjectTransform *transform) {
    Vu0AddVector(transform->targetPosition, transform->targetPosition, transform->lookAtOffset);
    x3_objectUpdateAngles(transform);
}

/* Adds the look-at offset to the target position, adds the rotated offset (rotation, offsetLength), copies
 * sourceValue to copiedValue and applies the axis flags. */
void x3_objectAdvanceRotated(ObjectTransform *transform) {
    f32 copiedValue;

    Vu0AddVector(transform->targetPosition, transform->targetPosition, transform->lookAtOffset);
    x3_xglPointAddRotatedOffset(transform, transform->targetPosition, transform->rotation, transform->offsetLength);
    copiedValue = transform->sourceValue;
    transform->copiedValue = copiedValue;
    x3_objectApplyAxisFlags(transform);
}

f32 x3_gCameraFalloffFractions[4] = {0.31f, 0.62f, 0.0f, 0.0f};
