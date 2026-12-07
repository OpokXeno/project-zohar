#include "common.h"
#include "main/find_native_method.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xenoActor.h"
#include "main/undulate.h"

typedef signed char s8;

typedef unsigned char u8;

typedef int s32;

typedef struct SlotSetup {
    s32 value;
    s32 byte5;
    s32 byte4;
    s32 flag;
    u8 unk_10[44];
} SlotSetup;

typedef float f32;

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
    Vector4 lerpStart;     /* 0x80; lerpStart.w at 0x8C */
    Vector4 lerpEnd;       /* 0x90; lerpEnd.w at 0x9C */
    f32 lerp0Start;        /* 0xA0 */
    f32 lerp0End;          /* 0xA4 */
    f32 limit0;            /* 0xA8 */
    f32 timer0;            /* 0xAC */
    f32 lerp1Start;        /* 0xB0 */
    f32 lerp1End;          /* 0xB4 */
    f32 limit1;            /* 0xB8 */
    f32 timer1;            /* 0xBC */
} CameraTrack;

extern CameraTrack x3_cameraTable[];
extern void *x3_gCameraLerpTargets[];
extern void *x3_gCameraAnglePointers[];
extern unsigned char x3_cameraStagingVector[];
extern void *x3_gCameraSlotPointers[];
void x3_slotSetupMode1(s32 slotId, s32 setupValue, SlotSetup *setup);
void x3_floatLerp(void *dst, f32 a, f32 b, f32 t);
f32 x3_cameraCurveProgress(s32 curveKind, f32 elapsedFrames, f32 durationFrames);
void x3_vector3fLerp(Vector4 *dst, Vector4 *a, Vector4 *b, f32 t);
void x3_cameraAnglesLerp(void *camera, Vector4 *a, Vector4 *b, f32 t);
void x3_cameraOrbitPosition(Vector4 *outPosition, const Vector4 *pivotPosition, const Vector4 *orbitAngles);
void x3_cameraAnglesBetween(void *camera, void *vector, void *source);

/* Per-frame camera track update: advances the active timers in CameraTrack and applies their lerps. */
void x3_cameraTracksUpdate(void) {
    Vector4 orbitVector;
    SlotSetup setup;
    f32 frameDelta;
    f32 value;
    f32 blend;
    void *camera;
    f32 savedZ;
    s32 orbitFlags;

    blend = 0.0f;
    /* kept: the frame delta field (0x5F4) of the camera returned by xglStudioGetCamera2 has no struct yet. */
    frameDelta = *(f32 *)((u8 *)((void *(*)(s32 cameraIndex))x3_xglStudioGetCamera2)(0) + 0x5F4);

    if (x3_cameraTable->limit0 != 0.0f) {
        if (x3_cameraTable->timer0 < x3_cameraTable->limit0) {
            x3_cameraTable->timer0 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable->kind0, x3_cameraTable->timer0, x3_cameraTable->limit0);
        x3_floatLerp(x3_gCameraLerpTargets[0], x3_cameraTable->lerp0Start, x3_cameraTable->lerp0End, value);
        if (x3_cameraTable->limit0 <= x3_cameraTable->timer0) {
            x3_cameraTable->limit0 = 0.0f;
        }
    }
    if (x3_cameraTable->limit1 != 0.0f) {
        if (x3_cameraTable->timer1 < x3_cameraTable->limit1) {
            x3_cameraTable->timer1 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable->kind1, x3_cameraTable->timer1, x3_cameraTable->limit1);
        /* kept: the destination is the 8-byte offset of gCameraAnglePointers[0]; the typed view changes the call order.
         */
        x3_floatLerp((u8 *)x3_gCameraAnglePointers[0] + 8, x3_cameraTable->lerp1Start, x3_cameraTable->lerp1End, value);
        if (x3_cameraTable->limit1 <= x3_cameraTable->timer1) {
            x3_cameraTable->limit1 = 0.0f;
        }
    }
    if (x3_cameraTable->limit2 != 0.0f) {
        if (x3_cameraTable->timer2 < x3_cameraTable->limit2) {
            x3_cameraTable->timer2 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable->kind2, x3_cameraTable->timer2, x3_cameraTable->limit2);
        if (x3_cameraTable->flags & 2) {
            x3_vector3fLerp((Vector4 *)x3_cameraStagingVector, &x3_cameraTable->vectorA, &x3_cameraTable->vectorB, value);
        } else {
            camera = x3_gCameraSlotPointers[1];
            savedZ = ((f32 *)camera)[2];
            x3_cameraAnglesLerp(camera, &x3_cameraTable->vectorA, &x3_cameraTable->vectorB, value);
            ((f32 *)x3_gCameraSlotPointers[1])[2] = savedZ;
        }
        if (x3_cameraTable->limit2 <= x3_cameraTable->timer2) {
            x3_cameraTable->limit2 = 0.0f;
        }
        if (x3_cameraTable->kind2 == 8) {
            blend = value;
        }
    }
    if (x3_cameraTable->limit3 != 0.0f) {
        if (x3_cameraTable->timer3 < x3_cameraTable->limit3) {
            x3_cameraTable->timer3 += frameDelta;
        }
        value = x3_cameraCurveProgress(x3_cameraTable->kind3, x3_cameraTable->timer3, x3_cameraTable->limit3);
        orbitFlags = x3_cameraTable->flags;
        if (orbitFlags & 1) {
            x3_cameraAnglesLerp(&orbitVector, &x3_cameraTable->lerpStart, &x3_cameraTable->lerpEnd, value);
            x3_floatLerp(&orbitVector.w, x3_cameraTable->lerpStart.w, x3_cameraTable->lerpEnd.w, value);
            x3_cameraOrbitPosition(x3_gCameraSlotPointers[0], &x3_cameraTable->orbitPosition, &orbitVector);
        } else {
            x3_vector3fLerp(x3_gCameraSlotPointers[0], &x3_cameraTable->orbitSource, &x3_cameraTable->orbitTarget, value);
        }
        if (x3_cameraTable->limit3 <= x3_cameraTable->timer3) {
            x3_cameraTable->limit3 = 0.0f;
        }
        if (x3_cameraTable->kind3 == 8) {
            blend = value;
        }
    }
    if (x3_cameraTable->flags & 2) {
        x3_cameraAnglesBetween(x3_gCameraSlotPointers[1], x3_cameraStagingVector, x3_gCameraSlotPointers[0]);
    }
    if (blend != 0.0f) {
        memset(&setup, 0, 60);
        setup.value = (s32)(sinf(blend * 3.14f) * 75.0f);
        x3_slotSetupMode1(0x20, 4, &setup);
    }
}

typedef short s16;

/* The object transform block: the fields the functions below read and write. */
typedef struct ObjectTransform {
    f32 position[4];       /* 0x00: x, y, z; objectApplyAxisFlags copies the axis values here */
    f32 pitch;             /* 0x10: written by xglVectorToAngles */
    f32 yaw;               /* 0x14: written by xglVectorToAngles */
    f32 copiedValue;       /* 0x18: copied from sourceValue */
    f32 angleScale;        /* 0x1C: set to 1.0f by xglVectorToAngles */
    u8 unk_20[0x10];       /* 0x20 */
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
    f32 lookAtOffset[4];   /* 0x60 */
    f32 rotation[2];       /* 0x70: pitch, yaw */
    f32 sourceValue;       /* 0x78 */
    u8 unk_7C[4];          /* 0x7C */
    f32 offsetLength;      /* 0x80 */
    s16 recordId;          /* 0x84: id of the path block or guide mesh */
    u8 flags;              /* 0x86: bit 0 follows the first path entry */
    u8 unk_87[9];          /* 0x87 */
    f32 trackPoint[4];     /* 0x90 */
} ObjectTransform;

/* A block whose first word says whether it is in use; the other two words are offsets from its start. */
typedef struct OffsetBlockHeader {
    s32 inUse;        /* 0x00 */
    s32 firstOffset;  /* 0x04 */
    s32 secondOffset; /* 0x08 */
} OffsetBlockHeader;

/* Zeroes the camera track table (0xC0 bytes) and the 16-byte staging vector. */
void x3_cameraTablesClear(void) {
    memset(x3_cameraTable, 0, 0xC0);
    memset(x3_cameraStagingVector, 0, 0x10);
}

typedef struct CameraTable {
    u8 flags; /* 0x00: bit 0 is set or timer0 by the camera updates */
    u8 kind2; /* 0x01 */
    u8 kind3; /* 0x02 */
    u8 kind0; /* 0x03 */
    u8 kind1; /* 0x04 */
    u8 unk_05[0xB];
    DoublewordVector4 vectorA; /* 0x10 */
    Vector4 vectorB;           /* 0x20 */
    f32 limit2;                /* 0x30 */
    f32 timer2;                /* 0x34 */
    u8 unk_38[0x8];
    Vector4 orbitSource; /* 0x40 */
    Vector4 orbitTarget; /* 0x50 */
    f32 limit3;          /* 0x60 */
    f32 timer3;          /* 0x64 */
    u8 unk_68[0x8];
    DoublewordVector4 orbitPosition; /* 0x70 */
    Vector4 lerpStart;               /* 0x80 */
    Vector4 lerpEnd;                 /* 0x90 */
    f32 lerp0Start;                  /* 0xA0 */
    f32 lerp0End;                    /* 0xA4 */
    f32 limit0;                      /* 0xA8 */
    f32 timer0;                      /* 0xAC */
    f32 lerp1Start;                  /* 0xB0 */
    f32 lerp1End;                    /* 0xB4 */
    f32 limit1;                      /* 0xB8 */
    f32 timer1;                      /* 0xBC */
} CameraTable;

void x3_cameraLookAtSet(Vector4 *angles, s32 frames, s32 curve);

/* Look-at channel (channel 2, point form): starts a move of the aim point to angles over frames with the given curve
 * kind, and sets flags bit 1. With frames 0 the point is written to the staging vector at once. */
void x3_cameraLookAtSet(Vector4 *angles, s32 frames, s32 curve) {
    CameraTable *trackTable;

    if (frames == 0) {
        *(Vector4 *)x3_cameraStagingVector = *angles;
        frames = 1;
    }
    trackTable = (CameraTable *)x3_cameraTable;
    trackTable->vectorA.words[0] = ((DoublewordVector4 *)x3_cameraStagingVector)->words[0];
    trackTable->vectorA.words[1] = ((DoublewordVector4 *)x3_cameraStagingVector)->words[1];
    trackTable->vectorB = *angles;
    trackTable->limit2 = frames;
    trackTable->timer2 = 0.0f;
    trackTable->kind2 = curve;
    trackTable->flags |= 2;
}

void x3_cameraPendingRestore(void);
void x3_cameraRotationSet(Vector4 *angles, s32 frames, s32 curve);

/* Rotation channel (channel 2, angle form): restores the pending save, then starts a move of the camera angles to
 * angles over frames with the given curve kind, and clears flags bit 1. */
void x3_cameraRotationSet(Vector4 *angles, s32 frames, s32 curve) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        *(Vector4 *)x3_gCameraSlotPointers[1] = *angles;
        frames = 1;
    }
    ((CameraTable *)x3_cameraTable)->vectorA.vector = *(Vector4 *)x3_gCameraSlotPointers[1];
    ((CameraTable *)x3_cameraTable)->vectorB = *angles;
    ((CameraTable *)x3_cameraTable)->kind2 = curve;
    ((CameraTable *)x3_cameraTable)->limit2 = frames;
    ((CameraTable *)x3_cameraTable)->timer2 = 0.0f;
    ((CameraTable *)x3_cameraTable)->flags &= 0xFD;
}

typedef struct CameraTableView {
    u8 flags;  /* 0x00: bit 0 is set or timer0 by the camera updates */
    u8 unk_01; /* 0x01 */
    u8 kind3;  /* 0x02 */
    u8 kind0;  /* 0x03 */
    u8 kind1;  /* 0x04 */
    u8 unk_05[0x1B];
    Vector4 vectorB; /* 0x20 */
    f32 limit2;      /* 0x30 */
    u8 unk_34[0xC];
    Vector4 orbitSource; /* 0x40 */
    Vector4 orbitTarget; /* 0x50 */
    f32 limit3;          /* 0x60 */
    f32 timer3;          /* 0x64 */
    u8 unk_68[0x38];
    f32 lerp0Start; /* 0xA0 */
    f32 lerp0End;   /* 0xA4 */
    f32 limit0;     /* 0xA8 */
    f32 timer0;     /* 0xAC */
    f32 lerp1Start; /* 0xB0 */
    f32 lerp1End;   /* 0xB4 */
    f32 limit1;     /* 0xB8 */
    f32 timer1;     /* 0xBC */
} CameraTableView;

void x3_cameraPositionSet(Vector4 *angles, s32 frames, s32 curve);

/* Position channel (channel 3, straight form): starts a straight move of the camera position to angles (a point) over
 * frames with the given curve kind, and clears flags bit 0. */
void x3_cameraPositionSet(Vector4 *angles, s32 frames, s32 curve) {
    CameraTableView *trackTable;

    x3_cameraPendingRestore();
    trackTable = (CameraTableView *)x3_cameraTable;
    if (frames == 0) {
        *(Vector4 *)x3_gCameraSlotPointers[0] = *angles;
        frames = 1;
    }
    trackTable->orbitSource = *(Vector4 *)x3_gCameraSlotPointers[0];
    trackTable->orbitTarget = *angles;
    trackTable->kind3 = curve;
    trackTable->flags &= 0xFE;
    trackTable->limit3 = frames;
    trackTable->timer3 = 0.0f;
}

typedef struct CameraTableAlt {
    u8 flags;  /* 0x00: bit 0 is set or timer0 by the camera updates */
    u8 unk_01; /* 0x01 */
    u8 kind3;  /* 0x02 */
    u8 kind0;  /* 0x03 */
    u8 kind1;  /* 0x04 */
    u8 unk_05[0x1B];
    Vector4 vectorB; /* 0x20 */
    f32 limit2;      /* 0x30 */
    u8 unk_34[0xC];
    Vector4 orbitSource; /* 0x40 */
    Vector4 orbitTarget; /* 0x50 */
    f32 limit3;          /* 0x60 */
    f32 timer3;          /* 0x64 */
    u8 unk_68[0x8];
    DoublewordVector4 orbitPosition; /* 0x70 */
    Vector4 lerpStart;               /* 0x80 */
    Vector4 lerpEnd;                 /* 0x90 */
    f32 lerp0Start;                  /* 0xA0 */
    f32 lerp0End;                    /* 0xA4 */
    f32 limit0;                      /* 0xA8 */
    f32 timer0;                      /* 0xAC */
    f32 lerp1Start;                  /* 0xB0 */
    f32 lerp1End;                    /* 0xB4 */
    f32 limit1;                      /* 0xB8 */
    f32 timer1;                      /* 0xBC */
} CameraTableAlt;

float x3_xglPointLength(Vector4 *a, Vector4 *b);
void x3_cameraOrbitSet(Vector4 *angles, s32 frames, s32 curve);

/* Orbit channel (channel 3, arc form): does cameraPositionSet, sets flags bit 0 and stores the angles and distance of
 * the start and end position around the staging point. */
void x3_cameraOrbitSet(Vector4 *angles, s32 frames, s32 curve) {
    CameraTableAlt *trackTable;

    trackTable = (CameraTableAlt *)x3_cameraTable;
    x3_cameraPositionSet(angles, frames, curve);
    trackTable->flags |= 1;
    trackTable->orbitPosition.words[0] = ((DoublewordVector4 *)x3_cameraStagingVector)->words[0];
    trackTable->orbitPosition.words[1] = ((DoublewordVector4 *)x3_cameraStagingVector)->words[1];
    x3_cameraAnglesBetween(&trackTable->lerpStart, (const Vector4 *)x3_cameraStagingVector, &trackTable->orbitSource);
    x3_cameraAnglesBetween(&trackTable->lerpEnd, (const Vector4 *)x3_cameraStagingVector, &trackTable->orbitTarget);
    trackTable->lerpStart.w = x3_xglPointLength(&trackTable->orbitSource, (Vector4 *)x3_cameraStagingVector);
    trackTable->lerpEnd.w = x3_xglPointLength(&trackTable->orbitTarget, (Vector4 *)x3_cameraStagingVector);
}

typedef struct CameraTableLocal {
    u8 unk_00[0x3];
    u8 kind0; /* 0x03 */
    u8 unk_04[0x1C];
    Vector4 vectorB; /* 0x20 */
    f32 limit2;      /* 0x30 */
    u8 unk_34[0x6C];
    f32 lerp0Start; /* 0xA0 */
    f32 lerp0End;   /* 0xA4 */
    f32 limit0;     /* 0xA8 */
    f32 timer0;     /* 0xAC */
} CameraTableLocal;

void x3_cameraFovSet(s32 frames, s32 curve, f32 value);

/* Field of view channel (channel 0): starts a move of the field of view to value over frames with the given curve kind.
 * It does not blend cameras. */
void x3_cameraFovSet(s32 frames, s32 curve, f32 value) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        *(f32 *)x3_gCameraSlotPointers[2] = value;
        frames = 1;
    }
    ((CameraTableLocal *)x3_cameraTable)->lerp0Start = *(f32 *)x3_gCameraSlotPointers[2];
    ((CameraTableLocal *)x3_cameraTable)->kind0 = curve;
    ((CameraTableLocal *)x3_cameraTable)->lerp0End = value;
    ((CameraTableLocal *)x3_cameraTable)->limit0 = frames;
    ((CameraTableLocal *)x3_cameraTable)->timer0 = 0.0f;
}

typedef struct CameraTableOther {
    u8 unk_00[0x3];
    u8 kind0; /* 0x03 */
    u8 kind1; /* 0x04 */
    u8 unk_05[0x1B];
    Vector4 vectorB; /* 0x20 */
    f32 limit2;      /* 0x30 */
    u8 unk_34[0x6C];
    f32 lerp0Start; /* 0xA0 */
    f32 lerp0End;   /* 0xA4 */
    f32 limit0;     /* 0xA8 */
    f32 timer0;     /* 0xAC */
    f32 lerp1Start; /* 0xB0 */
    f32 lerp1End;   /* 0xB4 */
    f32 limit1;     /* 0xB8 */
    f32 timer1;     /* 0xBC */
} CameraTableOther;

typedef struct CameraFloatBlock {
    u8 unk_00[0x8];
    f32 roll; /* 0x08 */
} CameraFloatBlock;

void x3_cameraRollSet(s32 frames, s32 curve, f32 value);

/* Roll channel (channel 1): starts a move of the camera roll to value over frames with the given curve kind. It does
 * not fade the screen. */
void x3_cameraRollSet(s32 frames, s32 curve, f32 value) {
    x3_cameraPendingRestore();
    if (frames == 0) {
        ((CameraFloatBlock *)x3_gCameraSlotPointers[1])->roll = value;
        frames = 1;
    }
    ((CameraTableOther *)x3_cameraTable)->lerp1Start = ((CameraFloatBlock *)x3_gCameraSlotPointers[1])->roll;
    ((CameraTableOther *)x3_cameraTable)->kind1 = curve;
    ((CameraTableOther *)x3_cameraTable)->lerp1End = value;
    ((CameraTableOther *)x3_cameraTable)->limit1 = frames;
    ((CameraTableOther *)x3_cameraTable)->timer1 = 0.0f;
}

typedef struct CameraTableSecond {
    u8 unk_00[0x20];
    Vector4 vectorB; /* 0x20 */
    f32 limit2;      /* 0x30 */
} CameraTableSecond;

/* Replaces the end point of the look-at channel without restarting it; while the channel is idle (limit 0) it also
 * moves the staging vector at once. */
void x3_cameraLookAtRetarget(Vector4 *angles) {
    CameraTableSecond *trackTable = (CameraTableSecond *)x3_cameraTable;

    if (trackTable->limit2 == 0.0f) {
        *(Vector4 *)x3_cameraStagingVector = *angles;
    }
    trackTable->vectorB = *angles;
}

void x3_cameraTablesClear();

/* Resets the camera tables; same effect as cameraTablesClear. */
void x3_cameraTablesReset(void) {
    x3_cameraTablesClear();
}

extern s32 x3_gCameraCurveKinds[];

/* kept: cameraHandle is the address of the source that sdv.c passes as an int; the cast restores the pointer the
 * cameraValue* helpers take. */
void x3_cameraIndexedLookAt(s32 cameraHandle, s32 cameraValue, s32 cameraValueIndex) {
    x3_cameraLookAtSet((Vector4 *)cameraHandle, cameraValue, x3_gCameraCurveKinds[cameraValueIndex]);
}

/* Table-indexed form of cameraRotationSet: cameraValueIndex is looked up in gCameraCurveKinds first. */
void x3_cameraIndexedRotation(s32 cameraHandle, s32 cameraValue, s32 cameraValueIndex) {
    x3_cameraRotationSet((Vector4 *)cameraHandle, cameraValue, x3_gCameraCurveKinds[cameraValueIndex]);
}

/* Table-indexed form of cameraPositionSet (index from gCameraCurveKinds). */
void x3_cameraIndexedPosition(s32 cameraHandle, s32 cameraValue, s32 cameraValueIndex) {
    x3_cameraPositionSet((Vector4 *)cameraHandle, cameraValue, x3_gCameraCurveKinds[cameraValueIndex]);
}

/* Table-indexed form of cameraOrbitSet (index from gCameraCurveKinds). */
void x3_cameraIndexedOrbit(s32 cameraHandle, s32 cameraValue, s32 cameraValueIndex) {
    x3_cameraOrbitSet((Vector4 *)cameraHandle, cameraValue, x3_gCameraCurveKinds[cameraValueIndex]);
}

/* Table-indexed form of cameraFovSet (field of view): weight is the field of view. */
void x3_cameraIndexedFov(s32 cameraHandle, s32 cameraValueIndex, f32 weight) {
    x3_cameraFovSet(cameraHandle, x3_gCameraCurveKinds[cameraValueIndex], weight);
}

/* Table-indexed form of cameraRollSet (roll): amount is the roll. */
void x3_cameraIndexedRoll(s32 cameraHandle, s32 cameraValueIndex, f32 amount) {
    x3_cameraRollSet(cameraHandle, x3_gCameraCurveKinds[cameraValueIndex], amount);
}

extern s32 x3_gGlobalFadeCmd[];
s32 x3_filterGlobalFadeAwayStart();

/* Sends the GLOBAL FADE command (0x23, mode 0) with gGlobalFadeCmd, whose first word is the fade length in frames. No
 * camera index is involved. */
void x3_globalFadeStart(s32 fadeFrames) {
    x3_gGlobalFadeCmd[0] = fadeFrames;
    x3_filterGlobalFadeAwayStart(x3_gGlobalFadeCmd);
}

void x3_objectUpdateAngles();

/* Copies each enabled axis value (axisX, axisY, axisZ) into position, then updates the angles with objectUpdateAngles.
 */
void x3_objectApplyAxisFlags(ObjectTransform *transform) {
    f32 x;
    f32 y;
    f32 z;

    if (transform->axisXEnabled != 0) {
        x = transform->axisX;
        transform->position[0] = x;
    }
    if (transform->axisYEnabled != 0) {
        y = transform->axisY;
        transform->position[1] = y;
    }
    if (transform->axisZEnabled != 0) {
        z = transform->axisZ;
        transform->position[2] = z;
    }
    x3_objectUpdateAngles(transform);
}

s32 x3_cameraAnglesWrapPi(void *);
s32 x3_xglVectorToAngles(void *angles, void *from, void *base, void *pitchLimits, void *yawLimits);
void x3_cameraSourcesCopyFromObject(ObjectTransform *transform);

/* Computes pitch and yaw from targetPosition relative to position within the limits, wraps the angles, and copies the
 * source block to the camera. */
void x3_objectUpdateAngles(ObjectTransform *transform) {
    void *angles;

    angles = &transform->pitch;
    x3_xglVectorToAngles(angles, transform->targetPosition, transform->position, transform->pitchLimits,
                      transform->yawLimits);
    x3_cameraAnglesWrapPi(angles);
    x3_cameraSourcesCopyFromObject(transform);
}

typedef struct CameraSourceSlots {
    DoublewordAlignedVector4 *lookAt; /* 0x00 */
    DoublewordAlignedVector4 *angles; /* 0x04 */
    f32 *scalar;                      /* 0x08 */
} CameraSourceSlots;

typedef struct CameraSourceBlock {
    DoublewordAlignedVector4 first;  /* 0x00 */
    DoublewordAlignedVector4 second; /* 0x10 */
    f32 scalar;                      /* 0x20 */
} CameraSourceBlock;

/* Copies the object source block (two vectors and a scalar) into the camera source pointers. */
void x3_cameraSourcesCopyFromObject(ObjectTransform *transform) {
    CameraSourceBlock *source = (CameraSourceBlock *)transform;

    *(*(CameraSourceSlots *)&x3_gCameraSlotPointers).lookAt = source->first;
    *(*(CameraSourceSlots *)&x3_gCameraSlotPointers).angles = source->second;
    *(*(CameraSourceSlots *)&x3_gCameraSlotPointers).scalar = source->scalar;
}

extern f32 x3_gCameraOrbitPivot[4];
void x3_xglStudioSetActiveCameraMatrices(void);
void x3_xglVectorScaleAdd(Vector4 *out, Vector4 *base, Vector4 *direction, f32 scale);
s32 x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);

typedef struct CameraSource {
    f32 x;     /* 0x00 */
    u8 byte4;  /* 0x04 */
    u8 byte5;  /* 0x05 */
    u8 count;  /* 0x06 */
    u8 unk_07; /* 0x07 */
    f32 z;     /* 0x08 */
} CameraSource;

void x3_cameraSourceSlotsEmit(s32 from, s32 to, CameraSource *source, s32 flag);

/* Places the two camera sources on screen when their offsets exceed 0.05 and records each in cameraSourceSlotsEmit. */
void x3_cameraSourcesRecordDepth(Vector4 *origin, CameraSource *leftSource, CameraSource *rightSource) {
    Vector4 dir;
    Vector4 orbit;
    Vector4 pointA;
    Vector4 pointB;
    ScreenVector4 screenA;
    ScreenVector4 screenB;

    dir = *((Vector4 **)&x3_gCameraAnglePointers)[0];
    dir.w = -1.0f;
    /* kept: gCameraOrbitPivot is the f32[4] data symbol (defined below), read here as the Vector4 the callee takes */
    x3_cameraOrbitPosition(&orbit, (const Vector4 *)x3_gCameraOrbitPivot, &dir);
    x3_xglStudioSetActiveCameraMatrices();
    if (0.05f < __builtin_fabsf(leftSource->x)) {
        x3_xglVectorScaleAdd(&pointA, &orbit, origin, leftSource->x - leftSource->z);
        x3_xglVectorScaleAdd(&pointB, &orbit, origin, leftSource->x);
        if (x3__CurRotTransPersClipScreen(&screenA, &pointA) == 0 && x3__CurRotTransPersClipScreen(&screenB, &pointB) == 0) {
            x3_cameraSourceSlotsEmit(screenB.z, screenA.z, leftSource, 1);
        }
    }
    if (0.05f < __builtin_fabsf(rightSource->x)) {
        x3_xglVectorScaleAdd(&pointA, &orbit, origin, rightSource->x);
        x3_xglVectorScaleAdd(&pointB, &orbit, origin, rightSource->x + rightSource->z);
        if (x3__CurRotTransPersClipScreen(&screenA, &pointA) == 0 && x3__CurRotTransPersClipScreen(&screenB, &pointB) == 0) {
            x3_cameraSourceSlotsEmit(screenA.z, screenB.z, rightSource, 0);
        }
    }
}

/* Emits the camera slot setups for one source, interpolating from the screen depth "from" to "to" over count steps. */
void x3_cameraSourceSlotsEmit(s32 from, s32 to, CameraSource *source, s32 flag) {
    SlotSetup setup;
    SlotSetup setupTemplate;
    s32 firstSetupIndex;
    s32 i;
    s32 stepCount;
    f32 depthDelta;
    f32 depthTo;
    CameraSource *sourceRecord;
    f32 stepFraction;

    sourceRecord = source;
    memset(&setupTemplate, 0, 60);
    setupTemplate.byte5 = sourceRecord->byte5;
    depthDelta = (f32)(from - to);
    if (flag != 0) {
        firstSetupIndex = 33;
    } else {
        firstSetupIndex = 43;
    }
    setupTemplate.byte4 = sourceRecord->byte4;
    setupTemplate.flag = flag;
    stepCount = sourceRecord->count;
    setup = setupTemplate;
    i = 0;
    if (stepCount != 0) {
        depthTo = (f32)to;
        do {
            if (sourceRecord->count < 2) {
                stepFraction = 1.0f;
            } else {
                stepFraction = (f32)i / (f32)(stepCount - 1);
            }
            setup.value = (s32)(depthDelta * stepFraction + depthTo);
            x3_slotSetupMode1(firstSetupIndex + i, 21, &setup);
            i++;
        } while (i < (stepCount = sourceRecord->count));
    }
}

s32 x3_mapProbeSpanHit(void *, s16, void *, void *, f32);
s32 x3_xglFontDebugPrintAt(s32, s32, void *);
void x3_objectApplyAxisFlags();

/* Adds lookAtOffset to targetPosition (VU0), probes the map span for it with mapProbeSpanHit and prints an ID-lost
 * message on a miss, then copies sourceValue and applies the axis flags. */
void x3_objectAdvanceToTarget(ObjectTransform *transform) {
    f32 copiedValue;
    void *targetPosition;

    targetPosition = transform->targetPosition;
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvadd.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%0)"
                         :
                         : "r"(targetPosition), "r"(transform->lookAtOffset)
                         : "memory");
    if (x3_mapProbeSpanHit(transform, transform->recordId, targetPosition, transform->rotation, transform->offsetLength) ==
        0) {
        /* JP: ID見失った
         * EN: Lost track of the ID (the guide mesh record). */
        x3_xglFontDebugPrintAt(0x28, 0x32, "ID\270\253\274\272\244\303\244\277");
    }
    copiedValue = transform->sourceValue;
    transform->copiedValue = copiedValue;
    x3_objectApplyAxisFlags(transform);
}

s32 x3_mapProbeObjectReset();

/* Resets the map probe object that the camera aux state uses (mapProbeObjectReset). */
void x3_cameraAuxReset(void) {
    x3_mapProbeObjectReset();
}

CameraTrack x3_cameraTable[1] = {0};

unsigned char x3_cameraStagingVector[16] = {0};

s32 x3_gCameraCurveKinds[6] = {1, 3, 5, 4, 0, 0};

s32 x3_gGlobalFadeCmd[6] = {0, 0, 0, 0, 128, 0};

f32 x3_gCameraOrbitPivot[4] = {0.0f, 0.0f, 0.0f, 1.0f};
