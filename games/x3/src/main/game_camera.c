#include "common.h"
#include "shared.h"
#include "main/undulate.h"

typedef int s32;

typedef signed char s8;

static unsigned char gCameraFallbackPos[16];
static unsigned char gCameraFallbackAngles[16];
static DoublewordAlignedVector4 gCameraSavedPos;
static DoublewordAlignedVector4 gCameraSavedAngles;
static unsigned char gCameraBlock[0x2080];
static unsigned char gCameraSlotPairs[3216]; /* gCameraRollOffset is its last word (+3212) */
static unsigned char gCameraProbe[28];
static unsigned char gCameraProbeMeshSelector[20];
static f32 gCameraSavedFloat;

float x3_xglAtan2(float y, float x);
void x3_cameraAnglesBetween(Vector4 *angles, const Vector4 *from, const Vector4 *to);

/* Angles, in radians. */
#define CAMERA_PI 3.1415927f

void *x3_xglStudioGetCamera2(s32 index);

typedef struct StudioCameraView {
    unsigned int active;      /* +0x00 */
    unsigned int cameraState; /* +0x04 */
    unsigned char unk08[0x94 - 0x08];
    unsigned char unk94[0xA0 - 0x94]; /* +0x94: its address is stored by cameraSlotsSelect */
    Vector4 angles;                   /* +0xA0 */
    unsigned char unkB0[0xD0 - 0xB0];
    Vector4 position; /* +0xD0 */
} StudioCameraView;

extern void *x3_gCameraSlotPointers[];
extern f32 x3_gCameraDefaultFov;

/* The three camera slots of gCameraSlotPointers: the camera position, the angles and the field of view. */
typedef struct CameraSlotPointers {
    Vector4 *position;
    Vector4 *angles;
    f32 *fovSlot;
} CameraSlotPointers;

#define cameraSlots (*(CameraSlotPointers *)x3_gCameraSlotPointers)
void x3_cameraSlotsSelect();

/* Points the three camera slots of gCameraSlotPointers (position, angles, field of view) at the studio camera
 * while its state is 4, else at the private fallbacks. */
void x3_cameraSlotsSelect(void) {
    StudioCameraView *camera;

    camera = x3_xglStudioGetCamera2(0);
    if (camera->cameraState == 4) {
        cameraSlots.position = &camera->position;
        cameraSlots.angles = &camera->angles;
        cameraSlots.fovSlot = (f32 *)camera->unk94;
    } else {
        /* kept: the fallbacks are 16-byte data definitions read as Vector4 slots */
        cameraSlots.position = (Vector4 *)gCameraFallbackPos;
        cameraSlots.angles = (Vector4 *)gCameraFallbackAngles;
        cameraSlots.fovSlot = &x3_gCameraDefaultFov;
    }
}

s32 x3_xglCameraMove(void *camera);

/* Passes the studio camera to xglCameraMove. */
void x3_cameraSyncMove(void) {
    void *camera;
    camera = x3_xglStudioGetCamera2(0);
    x3_xglCameraMove(camera);
}

/* The camera mode block: the mode at +0, the current camera index at +1 and the previous camera index at +2. */
typedef struct CameraModeState {
    s8 modeId;              /* +0x00 */
    s8 cameraIndex;         /* +0x01: the current camera index */
    s8 previousCameraIndex; /* +0x02: the previous camera index; -1 after a cut */
    unsigned char unk03[0x30 - 0x03];
} CameraModeState;

/* One camera entry (40 of them): the origin of its probe is the Vector4 at +0x20. */
typedef struct CameraEntry {
    unsigned char unk00[0x20];
    f32 probeOrigin[4]; /* +0x20 */
    unsigned char unk30[0xD0 - 0x30];
} CameraEntry;

typedef struct CameraObject {
    unsigned char motionKind; /* +0x00: 1..5 select the motion */
    unsigned char unmodeled_01[3];
    float distance; /* +0x04 */
    unsigned char unmodeled_08[8];
    unsigned char motion[0x30];     /* +0x10 */
    unsigned char cameraView[0x60]; /* +0x40: the view, up to +0xA0 */
    Vector4 viewPointA0;            /* +0xA0 */
    Vector4 viewPointB0;            /* +0xB0: x is tested by cameraUpdateMode, w is passed as +0xBC */
} CameraObject;

/* The camera table block: 40 entries, then the init bytes and the saved pair at +0x2D04 and +0x2D08. */
typedef struct CameraBlock {
    CameraEntry cameraEntries[0x28]; /* +0x0000 */
    s8 initCameraMode;               /* +0x2080 */
    s8 initCameraFlag;               /* +0x2081 */
    unsigned char unk2082[0x2D04 - 0x2082];
    s32 savedFirst;  /* +0x2D04 */
    s32 savedSecond; /* +0x2D08 */
    unsigned char unk2D0C[0x2D10 - 0x2D0C];
} CameraBlock;

/* The probe block that the map probes take: the record pair, the behaviour bits at +0x0A and the kind byte at +0x24. */
typedef struct CameraProbe {
    s32 probeRecord;         /* +0x00 */
    s32 previousProbeRecord; /* +0x04 */
    unsigned char unk08[0x0A - 0x08];
    s16 bits; /* +0x0A */
    unsigned char unk0C[0x24 - 0x0C];
    unsigned char probeKind; /* +0x24 */
} CameraProbe;

/* The current camera slot: the flag word at +0x6C4. */
typedef struct CameraView {
    long long first;
    long long second;
} CameraView;

typedef struct CurrentCameraSlot {
    unsigned char unk000[0x20];
    CameraView probeOriginView; /* +0x20: copied into the pending entry by cameraTransitionUpdate */
    unsigned char unk030[0x6C4 - 0x30];
    s32 cameraFlags; /* +0x6C4: bit 0x100 is tested by cameraCurrentFlagged */
} CurrentCameraSlot;

#define cameraModeState (*(CameraModeState *)x3_gCameraModeState)
#define cameraBlock (*(CameraBlock *)gCameraBlock)
#define cameraProbe (*(CameraProbe *)gCameraProbe)
#define cameraProbeMeshSelector (*(s32 *)gCameraProbeMeshSelector)
#define cameraRollOffset (*(f32 *)gCameraRollOffset)

extern unsigned char gCameraRollOffset[];

extern unsigned char x3_gCameraModeState[];
extern unsigned char x3_gCameraFallbackEntry[];
static CurrentCameraSlot *gCurrentCameraSlot;
void x3_cameraRegisterBcamNatives();
void x3_cameraSetStudioState();
void x3_cameraMeshSelect();
void x3_cameraBlendClear();
void x3_cameraRegisterEffcamNatives();
void x3_cameraRegisterNativeOwner();
void x3_cameraTablesClear();
void x3_cameraAuxReset();
void x3_cameraPendingClear();
void x3_cameraPathBlocksSelect();
void x3_cameraWaveSlotsClear();

/* Resets the camera system: clears the mode state and the camera block, prepares the probe object and resource,
 * selects the studio camera slots, registers the natives and clears the work tables; the init mode becomes 6. */
void x3_cameraInit(void) {
    memset(x3_gCameraModeState, 0, 0x30);
    cameraModeState.previousCameraIndex = -1;
    cameraModeState.modeId = 1;
    memset(gCameraBlock, 0, 0x2D10);
    gCurrentCameraSlot = 0;
    /* kept: gCameraProbe is the 28-byte head of the 0x30-byte MapCollisionObject the callee writes */
    x3_mapCollisionObjectInit((MapCollisionObject *)gCameraProbe);
    cameraProbe.previousProbeRecord = 0;
    cameraProbe.probeRecord = 0;
    cameraProbe.bits = 0x4C00;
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
    cameraBlock.initCameraMode = 6;
    cameraBlock.initCameraFlag = 0;
}

/* Sets the current camera slot that cameraUpdateFrame and cameraTransitionUpdate work on. */
void x3_cameraSetCurrent(CurrentCameraSlot *camera) {
    gCurrentCameraSlot = camera;
}

void x3_cameraUpdateAll(void);
void x3_cameraUpdateMode(void);

/* Per-frame camera update: refreshes the slots, runs cameraUpdateAll (mode -1) or cameraUpdateMode,
 * then cameraSyncMove, only while a mode and a current slot are set. */
void x3_cameraUpdateFrame(void) {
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
    StudioCameraView *camera;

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
    *outSavedFirst = cameraBlock.savedFirst;
    *outSavedSecond = cameraBlock.savedSecond;
}

/* Finds the record group of type 0x600 (the camera mesh) with keep id resourceId (-1: the first one) through
 * mapRecordGroupFind and keeps it in gCameraProbeMeshSelector when it exists. Nothing is loaded or allocated. */
void x3_cameraMeshSelect(s32 resourceId) {
    MapRecordGroup *resourceHandle;

    resourceHandle = x3_mapRecordGroupFind(0x600, resourceId);
    if (resourceHandle != 0) {
        /* kept: cameraProbeMeshSelector is the s32 view of gCameraProbeMeshSelector */
        cameraProbeMeshSelector = (s32)resourceHandle;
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
    StudioCameraView *camera;

    camera = x3_xglStudioGetCamera2(0);
    camera->position = *position;
}

/* Sets the angles of studio camera 0 to those of a camera at its stored position that looks at fromPos. */
void x3_cameraComputeAngles(Vector4 *fromPos) {
    StudioCameraView *camera;

    camera = x3_xglStudioGetCamera2(0);
    x3_cameraAnglesBetween(&camera->angles, fromPos, &camera->position);
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackSave(Matrix4 matrix);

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
    angles->x = x3_xglAtan2(dy, __builtin_sqrtf(dx + dz));
    angles->w = __builtin_sqrtf(dx + dy * dy + dz);
}

/* Returns the camera entry at cameraIndex (0..39) of the camera block, or 0 when the index is outside that range. */
void *x3_cameraGetEntry(s32 cameraIndex) {
    void *cameraEntry;

    cameraEntry = 0;
    if (cameraIndex >= 0) {
        if (cameraIndex < 0x28) {
            cameraEntry = &cameraBlock.cameraEntries[cameraIndex];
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
    return (CameraObject *)x3_gCameraFallbackEntry;
}

/* Returns the camera pair-record table gCameraSlotPairs. */
u8 *x3_cameraGetStateBlock(void) {
    return gCameraSlotPairs;
}

/* The 2-byte pair record of two cameras in gCameraSlotPairs (the order does not matter), or 0 for the same camera. */
u8 *x3_cameraPairRecord(s32 firstCamera, s32 secondCamera) {
    if (firstCamera == secondCamera) {
        return 0;
    }
    if (firstCamera < secondCamera) {
        return &gCameraSlotPairs[2 + 2 * (40 * firstCamera + secondCamera)];
    }
    return &gCameraSlotPairs[2 + 2 * (40 * secondCamera + firstCamera)];
}

/* Captures the camera slots (captureCamera != 0) or restores them (captureCamera == 0). */
void x3_cameraStepPending(s32 captureCamera) {
    x3_cameraCaptureOrRestoreSlots(captureCamera);
}

s32 x3_cameraCurrentFlagged(void);
void x3_cameraStorePreviousIndex(void);
void x3_cameraTransitionUpdate(void);

void x3_cameraObjectUpdate(CameraObject *cameraObject);
void x3_cameraSourcesRecordDepth();
void x3_cameraBlendUpdate(void);
s32 x3_cameraPendingRestore();
s32 x3_cameraPendingSave();
s32 x3_cameraWaveSlotsUpdate();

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
        /* kept: the call through void (*)() decides the emitted call */
        ((void (*)())x3_cameraWaveSlotsUpdate)();
        if (cameraRollOffset != 0.0f) {
            cameraSlots.angles->z += cameraRollOffset;
        }
        x3_cameraBlendUpdate();
        x3_cameraStorePreviousIndex();
        if (cameraEntry->viewPointB0.x == 0.0f) {
            if (cameraEntry->viewPointB0.w == 0.0f) {
                return;
            }
        }
        x3_cameraSourcesRecordDepth(&cameraEntry->viewPointA0, &cameraEntry->viewPointB0.x, &cameraEntry->viewPointB0.w);
    }
}

s32 x3_cameraTracksUpdate();

/* Camera update for mode -1: restores the pending camera, runs the tracks update, saves the pending camera, then
 * updates the slots and the block. */
void x3_cameraUpdateAll(void) {
    x3_cameraPendingRestore();
    x3_cameraTracksUpdate();
    x3_cameraPendingSave();
    x3_cameraWaveSlotsUpdate();
    x3_cameraBlendUpdate();
}

struct CameraModeFlags {
    unsigned char cameraModeValueSet;
    unsigned char cameraModeValue;
    unsigned char unmodeled_02[2];
};
void x3_cameraBlendStart(struct CameraModeFlags *flags);
u8 x3_cameraEntryProbe(CameraEntry *cameraEntry);

/* Camera transition: records the current camera index from the probe and copies the current slot's view
 * into its entry; when the camera changed, saves the pair of cameras and runs cameraBlendStart on its record. */
void x3_cameraTransitionUpdate(void) {
    CameraObject *cameraEntry;
    u8 *cameraSlotPair;

    cameraModeState.cameraIndex = x3_cameraEntryProbe((CameraEntry *)gCurrentCameraSlot);
    cameraEntry = x3_cameraGetEntry(cameraModeState.cameraIndex);
    if (cameraEntry == 0 || cameraEntry->motionKind == 0) {
        cameraEntry = (CameraObject *)x3_gCameraFallbackEntry;
    }
    /* kept: the 16-byte copies go through CameraView (two doublewords) */
    *(CameraView *)&cameraEntry->viewPointA0 = *(CameraView *)cameraEntry->cameraView =
        gCurrentCameraSlot->probeOriginView;
    if (cameraModeState.previousCameraIndex != -1 &&
        cameraModeState.previousCameraIndex != cameraModeState.cameraIndex) {
        cameraSlotPair = x3_cameraPairRecord(cameraModeState.previousCameraIndex, cameraModeState.cameraIndex);
        if (cameraSlotPair != 0 && cameraSlotPair[0] != 0) {
            cameraBlock.savedFirst = cameraModeState.previousCameraIndex;
            cameraBlock.savedSecond = cameraModeState.cameraIndex;
        } else {
            cameraSlotPair = (u8 *)&cameraBlock.initCameraMode;
            cameraBlock.savedSecond = 0;
            cameraBlock.savedFirst = 0;
        }
        /* kept: the cast is the u8 pair-record view that cameraBlendStart takes */
        x3_cameraBlendStart((struct CameraModeFlags *)cameraSlotPair);
    }
}

void x3_cameraViewClampDistance(unsigned char *view, float distance);
void x3_cameraPositionSmooth(unsigned char *view);
void x3_objectAdvanceAlongPath(unsigned char *motion);
void x3_objectAdvanceToTarget(unsigned char *motion);
void x3_objectAdvanceRotated(unsigned char *motion);
void x3_objectAdvanceAndAim(unsigned char *motion);
void x3_cameraSourcesCopyFromObject(unsigned char *motion);
void x3_cameraUpdateRefDistance(unsigned char *view);

/* Updates one camera object: its view and distance, the motion picked by motionKind (1..5),
 * then its reference distance. */
void x3_cameraObjectUpdate(CameraObject *cameraObject) {
    x3_cameraViewClampDistance(cameraObject->cameraView, cameraObject->distance);
    x3_cameraPositionSmooth(cameraObject->cameraView);
    switch (cameraObject->motionKind) {
    case 1: x3_objectAdvanceAlongPath(cameraObject->motion); break;
    case 2: x3_objectAdvanceToTarget(cameraObject->motion); break;
    case 3: x3_objectAdvanceRotated(cameraObject->motion); break;
    case 4: x3_objectAdvanceAndAim(cameraObject->motion); break;
    case 5: x3_cameraSourcesCopyFromObject(cameraObject->motion); break;
    }
    x3_cameraUpdateRefDistance(cameraObject->cameraView);
}

/* Copies the current camera index into the previous camera index. */
void x3_cameraStorePreviousIndex(void) {
    cameraModeState.previousCameraIndex = cameraModeState.cameraIndex;
}

s32 x3_UnduCheck();

/* Runs the probe (UnduCheck) at the entry origin into gCameraProbe and returns its probe kind byte. */
u8 x3_cameraEntryProbe(CameraEntry *cameraEntry) {
    x3_UnduCheck(cameraEntry->probeOrigin, 0, gCameraProbe);
    return cameraProbe.probeKind;
}

/* Returns 1 when the current camera slot has flag bit 0x100 set, else 0. */
s32 x3_cameraCurrentFlagged(void) {
    if ((gCurrentCameraSlot->cameraFlags & 0x100) != 0) {
        return 1;
    }
    return 0;
}

unsigned char x3_gCameraFallbackEntry[208] = {
    3,   0,   0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   0,   0,  0,  0,  0, 0, 0, 0, 0,   0,   0,   0,
    0,   0,   0,  0,  0,  0,   232, 102, 223, 190, 0,  0,  0,  0,   0,   0,  0,  0,  0, 0, 0, 0, 186, 184, 50,  63,
    0,   0,   0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   0,   0,  0,  0,  0, 0, 0, 0, 0,   0,   0,   0,
    0,   0,   36, 95, 13, 196, 36,  95,  13,  68,  36, 95, 13, 196, 36,  95, 13, 68, 0, 0, 0, 0, 0,   0,   0,   0,
    0,   0,   0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   128, 63, 0,  0,  0, 0, 0, 0, 0,   0,   232, 102,
    223, 190, 0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   0,   0,  32, 65, 0, 0, 0, 0, 0,   0,   0,   0,
    0,   0,   0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   0,   0,  0,  0,  0, 0, 0, 0, 0,   0,   0,   0,
    0,   0,   0,  0,  0,  0,   0,   0,   0,   0,   0,  0,  0,  0,   0,   0,  0,  0,  0, 0, 0, 0, 0,   0,   0,   0};

unsigned char x3_gCameraModeState[48] = {0};

f32 x3_gCameraDefaultFov = 0.698131204f;
