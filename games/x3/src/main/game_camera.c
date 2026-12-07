#include "common.h"
#include "shared.h"
#include "main/undulate.h"
#include "main/cameraShared.h"
#include "main/xgl_2.h"
#include "main/xenoActor.h"
#include "x3_freecam.h"

#include <stddef.h>

typedef int s32;

typedef signed char s8;

static Vector4 gCameraFallbackPos;
static Vector4 gCameraFallbackAngles;
static DoublewordAlignedVector4 gCameraSavedPos;
static DoublewordAlignedVector4 gCameraSavedAngles;
static f32 gCameraSavedFloat;

/* One camera entry of the map (40 of them, 0xD0 bytes): the motion kind, the distance, the motion block (an object
 * transform, or the source block of kind 5) and two depth sources. The view point of the entry is the target position
 * of the transform (+0x40) and its track point (+0xA0). */
typedef struct CameraObject {
    u8 motionKind; /* +0x00: 1..5 select the motion */
    u8 unmodeled_01[3];
    f32 distance; /* +0x04 */
    u8 unmodeled_08[8];
    union {
        ObjectTransform transform;
        CameraSourceBlock source;
    } motion;                     /* +0x10 */
    CameraSource depthSources[2]; /* +0xB0 and +0xBC */
    u8 unmodeled_C8[8];
} CameraObject;

_Static_assert(sizeof(CameraObject) == 0xD0, "a camera entry");
_Static_assert(offsetof(CameraObject, motion.transform.targetPosition) == 0x40, "the view point of an entry");
_Static_assert(offsetof(CameraObject, motion.transform.trackPoint) == 0xA0, "the track point of an entry");

/* The camera block: the 40 entries, the blend pair of a cut, the pair table of every two cameras, the last pair
 * saved, and the roll offset. The original kept the entries and the rest as two objects next to each other and
 * cleared both as one block. */
typedef struct CameraBlock {
    CameraObject cameraEntries[0x28];   /* +0x0000 */
    CameraBlendPair initPair;           /* +0x2080: the blend of a cut, also the head of the pair table */
    CameraBlendPair pairs[0x28 * 0x28]; /* +0x2082: the pair records, indexed by 40 * lower + higher */
    u8 unmodeled_2D02[2];
    s32 savedFirst;  /* +0x2D04 */
    s32 savedSecond; /* +0x2D08 */
    f32 rollOffset;  /* +0x2D0C */
} CameraBlock;

_Static_assert(sizeof(CameraBlock) == 0x2D10, "the camera block");
_Static_assert(offsetof(CameraBlock, savedFirst) == 0x2D04, "the saved pair");

static CameraBlock gCameraBlock;
/* The probe of the camera mesh: its block member selects the mesh (cameraMeshSelect), and the kind of the triangle it
 * finds is the camera number. */
static MapCollisionObject gCameraProbe;

float x3_xglAtan2(float y, float x);

/* Angles, in radians. */
#define CAMERA_PI 3.1415927f

#define cameraSlots x3_gCameraSlotPointers
extern f32 x3_gCameraDefaultFov;
void x3_xglCameraMove(XglCamera *camera);
void x3_cameraSlotsSelect(void);

/* Points the three camera slots of gCameraSlotPointers (position, angles, field of view) at the studio camera
 * while its state is 4, else at the private fallbacks. */
void x3_cameraSlotsSelect(void) {
    XglCamera *camera;

    /* The studio camera's position, rotation and field of view are its travel view (+0xD0, +0xA0 and +0x94). */
    camera = x3_xglStudioGetCamera2(0);
    if (camera->cameraState == 4) {
        cameraSlots.position = &camera->travel.position;
        cameraSlots.angles = &camera->travel.rotation;
        cameraSlots.fovSlot = &camera->travel.fov;
    } else {
        cameraSlots.position = &gCameraFallbackPos;
        cameraSlots.angles = &gCameraFallbackAngles;
        cameraSlots.fovSlot = &x3_gCameraDefaultFov;
    }
}

/* Passes the studio camera to xglCameraMove. */
void x3_cameraSyncMove(void) {
    XglCamera *camera;
    camera = x3_xglStudioGetCamera2(0);
    x3_xglCameraMove(camera);
    /* PORT: the free camera of the debug overlay draws with its own pose. */
    x3_freecam_apply(camera);
}

/* The camera mode block: the mode, the current camera index and the previous camera index (-1 after a cut). */
typedef struct CameraModeState {
    s8 modeId;              /* +0x00 */
    s8 cameraIndex;         /* +0x01: the current camera index */
    s8 previousCameraIndex; /* +0x02: the previous camera index; -1 after a cut */
    s8 unk03[0x30 - 0x03];
} CameraModeState;

#define cameraModeState (*(CameraModeState *)x3_gCameraModeState)
#define cameraRollOffset (gCameraBlock.rollOffset)

extern CameraObject x3_gCameraFallbackEntry;
/* The actor the camera follows (the player's), set by cameraSetCurrent. */
static XenoActor *gCurrentCameraSlot;
void x3_cameraRegisterBcamNatives(void);
void x3_cameraSetStudioState(s32 useFallbackCamera);
void x3_cameraMeshSelect(s32 resourceId);
void x3_cameraRegisterEffcamNatives(void);
void x3_cameraRegisterNativeOwner(void);
void x3_cameraAuxReset(void);
void x3_cameraPendingClear(void);
void x3_cameraPathBlocksSelect(void);
void x3_cameraWaveSlotsClear(void);

/* Resets the camera system: clears the mode state and the camera block, prepares the probe object and resource,
 * selects the studio camera slots, registers the natives and clears the work tables; the init mode becomes 6. */
void x3_cameraInit(void) {
    memset(x3_gCameraModeState, 0, sizeof(CameraModeState));
    cameraModeState.previousCameraIndex = -1;
    cameraModeState.modeId = 1;
    memset(&gCameraBlock, 0, sizeof(gCameraBlock));
    gCurrentCameraSlot = 0;
    x3_mapCollisionObjectInit(&gCameraProbe);
    gCameraProbe.previousRecord = 0;
    gCameraProbe.record = 0;
    gCameraProbe.bits = 0x4C00;
    x3_cameraMeshSelect(-1);
    x3_cameraSetStudioState(0);
    x3_cameraSlotsSelect();
    x3_cameraRegisterNativeOwner();
    x3_cameraRegisterEffcamNatives();
    x3_cameraRegisterBcamNatives();
    x3_cameraPathBlocksSelect();
    x3_cameraAuxReset();
    x3_cameraBlendClear();
    x3_cameraPendingClear();
    x3_cameraTablesClear();
    x3_cameraWaveSlotsClear();
    gCameraBlock.initPair.curveKind = 6;
    gCameraBlock.initPair.limit = 0;
}

/* Sets the current camera slot that cameraUpdateFrame and cameraTransitionUpdate work on. */
void x3_cameraSetCurrent(XenoActor *camera) {
    gCurrentCameraSlot = camera;
}

void x3_cameraUpdateAll(void);
void x3_cameraUpdateMode(void);

/* Per-frame camera update: refreshes the slots, runs cameraUpdateAll (mode -1) or cameraUpdateMode,
 * then cameraSyncMove, only while a mode and a current slot are set. */
void x3_cameraUpdateFrame(void) {
    /* PORT: the game's camera code reads its own pose, not the free camera's. */
    x3_freecam_restore();
    x3_cameraSlotsSelect();
    if (cameraModeState.modeId != 0 && gCurrentCameraSlot != 0) {
        if (cameraModeState.modeId == -1) {
            x3_cameraUpdateAll();
        } else {
            x3_cameraUpdateMode();
        }
        x3_cameraSyncMove();
    }
}

/* captureCamera != 0 copies the three camera slots into the saved values;
 * captureCamera == 0 writes the saved values back into the slots. */
void x3_cameraCaptureOrRestoreSlots(s32 captureCamera);

void x3_cameraCaptureOrRestoreSlots(s32 captureCamera) {
    if (captureCamera != 0) {
        gCameraSavedPos = *cameraSlots.position;
        gCameraSavedAngles = *cameraSlots.angles;
        gCameraSavedFloat = *cameraSlots.fovSlot;
    } else {
        *cameraSlots.position = gCameraSavedPos;
        *cameraSlots.angles = gCameraSavedAngles;
        *cameraSlots.fovSlot = gCameraSavedFloat;
    }
}

/* Sets the studio camera state: 4 (the state cameraSlotsSelect tests) or 2 when useFallbackCamera is set. */
void x3_cameraSetStudioState(s32 useFallbackCamera) {
    XglCamera *camera;

    if (useFallbackCamera == 0) {
        camera = x3_xglStudioGetCamera2(0);
        camera->cameraState = 4;
    } else {
        camera = x3_xglStudioGetCamera2(0);
        camera->cameraState = 2;
    }
}

/* Writes the saved camera pair of the camera block to the two out values. */
void x3_cameraGetSavedPair(s32 *outSavedFirst, s32 *outSavedSecond) {
    *outSavedFirst = gCameraBlock.savedFirst;
    *outSavedSecond = gCameraBlock.savedSecond;
}

/* Finds the record group of type 0x600 (the camera mesh) with keep id resourceId (-1: the first one) through
 * mapRecordGroupFind and keeps it as the mesh of the camera probe when it exists. Nothing is loaded or allocated. */
void x3_cameraMeshSelect(s32 resourceId) {
    MapRecordGroup *resourceHandle;

    resourceHandle = x3_mapRecordGroupFind(0x600, resourceId);
    if (resourceHandle != 0) {
        gCameraProbe.block = resourceHandle;
    }
}

/* Sets the roll offset (native RotZ); cameraUpdateMode adds it to the roll (angles z) while it is not zero. */
void x3_cameraSetRollOffset(f32 rollOffset) {
    cameraRollOffset = rollOffset;
}

/* Sets the camera mode; mode 1 also resets the camera flag to -1. */
void x3_cameraSetMode(s32 newModeId) {
    cameraModeState.modeId = newModeId;
    if (newModeId == 1) {
        cameraModeState.previousCameraIndex = -1;
    }
}

/* Stores the camera position of studio camera 0. */
void x3_cameraSetPosition(const Vector4 *position) {
    XglCamera *camera;

    camera = x3_xglStudioGetCamera2(0);
    camera->travel.position = *position;
}

/* Sets the angles of studio camera 0 to those of a camera at its stored position that looks at fromPos. */
void x3_cameraComputeAngles(Vector4 *fromPos) {
    XglCamera *camera;

    camera = x3_xglStudioGetCamera2(0);
    x3_cameraAnglesBetween(&camera->travel.rotation, fromPos, &camera->travel.position);
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackSave(float matrix[4][4]);

/* Computes the world position of an orbiting camera: pivotPosition, turned by orbitAngles
 * (y then x), then moved orbitAngles->w along z. The result goes to outPosition. */
void x3_cameraOrbitPosition(Vector4 *outPosition, const Vector4 *pivotPosition, const Vector4 *orbitAngles) {
    Vector4 distanceOffset;
    Vector4 pivotPoint;
    Matrix4 matrix;
    float homogeneousW;

    distanceOffset.z = orbitAngles->w;
    homogeneousW = 1.0f;
    pivotPoint.x = pivotPosition->x;
    pivotPoint.y = pivotPosition->y;
    distanceOffset.x = 0.0f;
    distanceOffset.y = 0.0f;
    distanceOffset.w = homogeneousW;
    pivotPoint.z = pivotPosition->z;
    pivotPoint.w = homogeneousW;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&pivotPoint);
    x3_xglMatrixStackRotY(orbitAngles->y);
    x3_xglMatrixStackRotX(orbitAngles->x);
    x3_xglMatrixStackTrans(&distanceOffset);
    x3_xglMatrixStackSave(matrix);
    outPosition->x = matrix[3][0];
    outPosition->y = matrix[3][1];
    outPosition->z = matrix[3][2];
}

/* Writes into angles the pitch (x), the yaw (y, plus pi) and the length (w) of the vector fromPos - toPos. */
void x3_cameraAnglesBetween(Vector4 *angles, const Vector4 *fromPos, const Vector4 *toPos) {
    float dx = fromPos->x - toPos->x;
    float dy = fromPos->y - toPos->y;
    float dz = fromPos->z - toPos->z;

    angles->y = x3_xglAtan2(dx, dz) + CAMERA_PI;
    dx = dx * dx;
    dz = dz * dz;
    angles->x = x3_xglAtan2(dy, zgs_console_sqrt(dx + dz));
    angles->w = zgs_console_sqrt(dx + dy * dy + dz);
}

/* Returns the camera entry at cameraIndex (0..39) of the camera block, or 0 when the index is outside that range. */
void *x3_cameraGetEntry(s32 cameraIndex) {
    void *cameraEntry;

    cameraEntry = 0;
    if (cameraIndex >= 0) {
        if (cameraIndex < 0x28) {
            cameraEntry = &gCameraBlock.cameraEntries[cameraIndex];
        }
    }
    return cameraEntry;
}

/* The entry of the current camera, or the fallback entry gCameraFallbackEntry when that entry is empty (motion kind 0).
 * The result of cameraGetEntry is not tested for 0 (camera numbers 40 and above). */
CameraObject *x3_cameraPendingEntry(void) {
    CameraObject *cameraEntry;

    cameraEntry = x3_cameraGetEntry(cameraModeState.cameraIndex);
    if (cameraEntry->motionKind != 0) {
        return cameraEntry;
    }
    return &x3_gCameraFallbackEntry;
}

/* Returns the pair table, whose head is the blend of a cut. */
CameraBlendPair *x3_cameraGetStateBlock(void) {
    return &gCameraBlock.initPair;
}

/* The pair record of two cameras (the order does not matter), or 0 for the same camera. */
CameraBlendPair *x3_cameraPairRecord(s32 firstCamera, s32 secondCamera) {
    if (firstCamera == secondCamera) {
        return 0;
    }
    if (firstCamera < secondCamera) {
        return &gCameraBlock.pairs[40 * firstCamera + secondCamera];
    }
    return &gCameraBlock.pairs[40 * secondCamera + firstCamera];
}

/* Captures the camera slots (captureCamera != 0) or restores them (captureCamera == 0). */
void x3_cameraStepPending(s32 captureCamera) {
    x3_cameraCaptureOrRestoreSlots(captureCamera);
}

s32 x3_cameraCurrentFlagged(void);
void x3_cameraStorePreviousIndex(void);
void x3_cameraTransitionUpdate(void);

void x3_cameraObjectUpdate(CameraObject *cameraObject);
void x3_cameraWaveSlotsUpdate(void);

/* Mode-driven camera update, skipped while the current slot has flag 0x100: transition, object
 * update of the pending camera, slot update, the float nudge, then the post-step. */
void x3_cameraUpdateMode(void) {
    CameraObject *cameraEntry;

    if (x3_cameraCurrentFlagged() == 0) {
        x3_cameraTransitionUpdate();
        x3_cameraPendingRestore();
        cameraEntry = x3_cameraPendingEntry();
        x3_cameraObjectUpdate(cameraEntry);
        x3_cameraPendingSave();
        x3_cameraWaveSlotsUpdate();
        if (cameraRollOffset != 0.0f) {
            cameraSlots.angles->z += cameraRollOffset;
        }
        x3_cameraBlendUpdate();
        x3_cameraStorePreviousIndex();
        if (cameraEntry->depthSources[0].x == 0.0f) {
            if (cameraEntry->depthSources[1].x == 0.0f) {
                return;
            }
        }
        x3_cameraSourcesRecordDepth((Vector4 *)cameraEntry->motion.transform.trackPoint, &cameraEntry->depthSources[0],
                                    &cameraEntry->depthSources[1]);
    }
}

void x3_cameraTracksUpdate(void);

/* Camera update for mode -1: restores the pending camera, runs the tracks update, saves the pending camera, then
 * updates the slots and the block. */
void x3_cameraUpdateAll(void) {
    x3_cameraPendingRestore();
    x3_cameraTracksUpdate();
    x3_cameraPendingSave();
    x3_cameraWaveSlotsUpdate();
    x3_cameraBlendUpdate();
}

u8 x3_cameraEntryProbe(const XenoActor *actor);

/* Camera transition: records the current camera index from the probe and copies the current slot's view
 * into its entry; when the camera changed, saves the pair of cameras and runs cameraBlendStart on its record. */
void x3_cameraTransitionUpdate(void) {
    CameraObject *cameraEntry;
    const CameraBlendPair *cameraSlotPair;

    cameraModeState.cameraIndex = x3_cameraEntryProbe(gCurrentCameraSlot);
    cameraEntry = x3_cameraGetEntry(cameraModeState.cameraIndex);
    if (cameraEntry == 0 || cameraEntry->motionKind == 0) {
        cameraEntry = &x3_gCameraFallbackEntry;
    }
    /* The view point and the track point of the entry become the position of the followed actor. */
    memcpy(cameraEntry->motion.transform.targetPosition, &gCurrentCameraSlot->position, sizeof(Vector4));
    memcpy(cameraEntry->motion.transform.trackPoint, &gCurrentCameraSlot->position, sizeof(Vector4));
    if (cameraModeState.previousCameraIndex != -1 &&
        cameraModeState.previousCameraIndex != cameraModeState.cameraIndex) {
        cameraSlotPair = x3_cameraPairRecord(cameraModeState.previousCameraIndex, cameraModeState.cameraIndex);
        if (cameraSlotPair != 0 && cameraSlotPair->curveKind != 0) {
            gCameraBlock.savedFirst = cameraModeState.previousCameraIndex;
            gCameraBlock.savedSecond = cameraModeState.cameraIndex;
        } else {
            cameraSlotPair = &gCameraBlock.initPair;
            gCameraBlock.savedSecond = 0;
            gCameraBlock.savedFirst = 0;
        }
        x3_cameraBlendStart(cameraSlotPair);
    }
}

void x3_cameraViewClampDistance(Vector4 *view, f32 distance);
void x3_cameraPositionSmooth(Vector4 *position);
void x3_objectAdvanceAlongPath(ObjectTransform *transform);
void x3_objectAdvanceToTarget(ObjectTransform *transform);
void x3_objectAdvanceRotated(ObjectTransform *transform);
void x3_objectAdvanceAndAim(ObjectTransform *transform);
void x3_cameraUpdateRefDistance(Vector4 *cameraPoint);

/* Updates one camera object: its view and distance, the motion picked by motionKind (1..5),
 * then its reference distance. */
void x3_cameraObjectUpdate(CameraObject *cameraObject) {
    Vector4 *view = (Vector4 *)cameraObject->motion.transform.targetPosition;

    x3_cameraViewClampDistance(view, cameraObject->distance);
    x3_cameraPositionSmooth(view);
    switch (cameraObject->motionKind) {
    case 1: x3_objectAdvanceAlongPath(&cameraObject->motion.transform); break;
    case 2: x3_objectAdvanceToTarget(&cameraObject->motion.transform); break;
    case 3: x3_objectAdvanceRotated(&cameraObject->motion.transform); break;
    case 4: x3_objectAdvanceAndAim(&cameraObject->motion.transform); break;
    case 5: x3_cameraSourcesCopyFromObject(&cameraObject->motion.source); break;
    }
    x3_cameraUpdateRefDistance(view);
}

/* Copies the current camera index into the previous camera index. */
void x3_cameraStorePreviousIndex(void) {
    cameraModeState.previousCameraIndex = cameraModeState.cameraIndex;
}

/* Runs the camera probe (UnduCheck) under the actor's position and returns the low byte of the kind of the triangle
 * it finds, the camera number. */
u8 x3_cameraEntryProbe(const XenoActor *actor) {
    Vector4 origin = actor->position;

    x3_UnduCheck(&origin, 0, &gCameraProbe);
    return (u8)gCameraProbe.kind;
}

/* Returns 1 when the ground kind under the followed actor has bit 0x100 set (no camera update), else 0. */
s32 x3_cameraCurrentFlagged(void) {
    if ((gCurrentCameraSlot->collision[0].kind & 0x100) != 0) {
        return 1;
    }
    return 0;
}

/* The entry used when the camera number has none: motion kind 3 (rotated object), pitched down 25 degrees (-0.4363323
 * rad), a field of view of 40 degrees (0.6981312 rad), unlimited angles (-565.4866 to 565.4866 rad), aimed one unit
 * above the player and 10 units away. */
CameraObject x3_gCameraFallbackEntry = {
    .motionKind = 3,
    .motion.transform =
        {
            .pitch = -0.436331987f,
            .scalar = 0.698131204f,
            .pitchLimits = {-565.486572f, 565.486572f},
            .yawLimits = {-565.486572f, 565.486572f},
            .lookAtOffset = {0.0f, 1.0f, 0.0f, 0.0f},
            .rotation = {-0.436331987f, 0.0f},
            .offsetLength = 10.0f,
        },
};

signed char x3_gCameraModeState[48] = {0};

f32 x3_gCameraDefaultFov = 0.698131204f;
