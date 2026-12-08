#ifndef INCLUDE_MAIN_CAMERASHARED_H
#define INCLUDE_MAIN_CAMERASHARED_H

/* The camera system's shared types and objects (the files cameraBlend, cameraModule, cameraTrack, cameraView,
 * cameraViewFit, cameraWave, scriptedCamera and the battle camera files). One definition of each, so that every view
 * of an object is the same on a 64-bit host. */

#include "shared.h"
#include "main/filter.h"

/* The three camera slots: pointers to the position, the rotation and the field of view of the studio camera, or of the
 * private fallbacks of cameraSlotsSelect. The slot pointers of the original lay in one table of three words, the
 * rotation pointer was also named gCameraAnglePointers[0] and the field of view pointer gCameraLerpTargets[0]. */
typedef struct CameraSlotPointers {
    Vector4 *position;
    Vector4 *angles;
    f32 *fovSlot;
} CameraSlotPointers;

extern CameraSlotPointers x3_gCameraSlotPointers;

/* A blend pair record of the pair table: the progress curve and the length in frames. */
typedef struct CameraBlendPair {
    u8 curveKind; /* +0x00: the curve passed to cameraCurveProgress */
    u8 limit;     /* +0x01: frame count of the blend */
} CameraBlendPair;

/* The setup record of a screen effect slot (the 15 words that slotSetupMode1 takes). */
typedef struct SlotSetup {
    s32 value;
    s32 byte5;
    s32 byte4;
    s32 flag;
    u8 unk_10[44];
} SlotSetup;

/* The state of the five timed camera channels (cameraTable, 0xC0 bytes). */
typedef struct CameraTrack {
    u8 flags;              /* 0x00: bit 0 orbit (channel 3), bit 1 vector (channel 2) */
    s8 kind2;              /* 0x01: kind of channel 2 */
    s8 kind3;              /* 0x02: kind of channel 3 */
    s8 kind0;              /* 0x03: kind of channel 0 */
    s8 kind1;              /* 0x04: kind of channel 1 */
    u8 unk_05[11];         /* 0x05 */
    Vector4 vectorA;       /* 0x10 */
    Vector4 vectorB;       /* 0x20 */
    f32 limit2;            /* 0x30 */
    f32 timer2;            /* 0x34 */
    u8 unk_38[8];          /* 0x38 */
    Vector4 orbitSource;   /* 0x40 */
    Vector4 orbitTarget;   /* 0x50 */
    f32 limit3;            /* 0x60 */
    f32 timer3;            /* 0x64 */
    u8 unk_68[8];          /* 0x68 */
    Vector4 orbitPosition; /* 0x70 */
    Vector4 lerpStart;     /* 0x80, lerpStart.w at 0x8C */
    Vector4 lerpEnd;       /* 0x90, lerpEnd.w at 0x9C */
    f32 lerp0Start;        /* 0xA0 */
    f32 lerp0End;          /* 0xA4 */
    f32 limit0;            /* 0xA8 */
    f32 timer0;            /* 0xAC */
    f32 lerp1Start;        /* 0xB0 */
    f32 lerp1End;          /* 0xB4 */
    f32 limit1;            /* 0xB8 */
    f32 timer1;            /* 0xBC */
} CameraTrack;

_Static_assert(sizeof(CameraTrack) == 0xC0, "camera track table size");

/* The source block that cameraSourcesCopyFromObject copies into the camera slots: the first two vectors and the first
 * scalar of an object transform, a camera animation or a ring source. */
typedef struct CameraSourceBlock {
    Vector4 first;  /* 0x00: the position slot */
    Vector4 second; /* 0x10: the rotation slot */
    f32 scalar;     /* 0x20: the field of view slot */
} CameraSourceBlock;

/* One depth source of a camera entry (two per entry at +0xB0 and +0xBC): the screen offset, the slot setup bytes, the step
 * count and the extent. */
typedef struct CameraSource {
    f32 x;     /* 0x00 */
    u8 byte4;  /* 0x04 */
    u8 byte5;  /* 0x05 */
    u8 count;  /* 0x06 */
    u8 unk_07; /* 0x07 */
    f32 z;     /* 0x08 */
} CameraSource;

void x3_cameraSourceSlotsEmit(s32 from, s32 to, CameraSource *source, s32 flag);
void x3_cameraSourcesRecordDepth(Vector4 *origin, CameraSource *leftSource, CameraSource *rightSource);

/* Places a point at distance and direction (the two angles at the start of angles) from basePosition (buttonPicture.c). */
void x3_pointPlaceAtAngles(void *outPosition, void *basePosition, const void *angles, f32 distance);

/* The object transform block of the path cameras (kinds 1, 3 and 4): the fields the camera functions read and write. */
typedef struct ObjectTransform {
    f32 position[4];       /* 0x00: x, y, z, objectApplyAxisFlags copies the axis values here */
    f32 pitch;             /* 0x10: written by xglVectorToAngles */
    f32 yaw;               /* 0x14: written by xglVectorToAngles */
    f32 copiedValue;       /* 0x18: copied from sourceValue */
    f32 angleScale;        /* 0x1C: set to 1.0f by xglVectorToAngles */
    f32 scalar;            /* 0x20: the field of view slot value of the source block */
    u8 unk_24[0x0C];       /* 0x24 */
    f32 targetPosition[4]; /* 0x30 */
    f32 pitchLimits[2];    /* 0x40 */
    f32 yawLimits[2];      /* 0x48 */
    u8 axisXEnabled;       /* 0x50 */
    u8 axisYEnabled;       /* 0x51 */
    u8 axisZEnabled;       /* 0x52 */
    u8 unk_53;             /* 0x53 */
    f32 axisX;             /* 0x54 */
    f32 axisY;             /* 0x58 */
    f32 axisZ;             /* 0x5C */
    f32 lookAtOffset[4];   /* 0x60: offset from the player position to the aim point */
    f32 rotation[2];       /* 0x70: pitch, yaw */
    f32 sourceValue;       /* 0x78 */
    u8 unk_7C[4];          /* 0x7C */
    f32 offsetLength;      /* 0x80 */
    s16 recordId;          /* 0x84: id of the path block or guide mesh */
    u8 flags;              /* 0x86: bit 0 follows the first path entry */
    u8 unk_87[9];          /* 0x87 */
    f32 trackPoint[4];     /* 0x90 */
} ObjectTransform;

_Static_assert(sizeof(ObjectTransform) == 0xA0, "object transform size");

extern CameraTrack x3_cameraTable;
extern Vector4 x3_cameraStagingVector;

/* The blend between cameras (cameraBlend.c). */
f32 x3_floatClamp(f32 valueToClamp, f32 lowerBound, f32 upperBound);
void x3_cameraBlendClear(void);
void x3_cameraBlendStart(const CameraBlendPair *pair);
void x3_cameraBlendUpdate(void);
const CameraBlendPair *x3_cameraBlendPairRecord(void);
f32 x3_cameraCurveProgress(s32 curveKind, f32 elapsedFrames, f32 durationFrames);
void x3_vector3fLerp(Vector4 *outVector, const Vector4 *startVector, const Vector4 *endVector, f32 t);
void x3_cameraAnglesLerp(Vector4 *outAngles, const Vector4 *a, const Vector4 *b, f32 t);
void x3_floatLerp(f32 *outScalar, f32 startScalar, f32 endScalar, f32 t);

/* The timed channels (cameraTrack.c). */
void x3_cameraTablesClear(void);
void x3_cameraLookAtSet(const Vector4 *angles, s32 frames, s32 curve);
void x3_cameraLookAtRetarget(const Vector4 *angles);
void x3_cameraRotationSet(const Vector4 *angles, s32 frames, s32 curve);
void x3_cameraPositionSet(const Vector4 *angles, s32 frames, s32 curve);
void x3_cameraOrbitSet(const Vector4 *angles, s32 frames, s32 curve);
void x3_cameraFovSet(s32 frames, s32 curve, f32 value);
void x3_cameraRollSet(s32 frames, s32 curve, f32 value);

/* The camera functions of game_camera.c that the camera files call. */
void x3_cameraOrbitPosition(Vector4 *outPosition, const Vector4 *pivotPosition, const Vector4 *orbitAngles);
void x3_cameraAnglesBetween(Vector4 *angles, const Vector4 *fromPos, const Vector4 *toPos);
void x3_cameraAnglesWrapPi(f32 *angles);
void *x3_cameraGetEntry(s32 cameraIndex);
void x3_cameraPendingSave(void);
void x3_cameraPendingRestore(void);
void x3_cameraSourcesCopyFromObject(const CameraSourceBlock *source);

/* Camera mode block (gCameraModeState of game_camera.c): modeId, cameraIndex, previousCameraIndex. The previous
 * index is -1 for one frame after a cut. */
extern signed char x3_gCameraModeState[];
#define X3_CAMERA_PREVIOUS_INDEX (x3_gCameraModeState[2])

#endif /* INCLUDE_MAIN_CAMERASHARED_H */
