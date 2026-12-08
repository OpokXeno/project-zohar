#include "common.h"

#include "main/cameraShared.h"
#include "shared.h"

/* A focus band of a camera entry: centre, alpha, passes, count and length. */
typedef struct ScriptedCameraParams {
    f32 centre; /* +0x00 */
    s8 alpha;   /* +0x04 */
    s8 passes;  /* +0x05 */
    s8 count;   /* +0x06 */
    u8 unk_07;
    f32 length; /* +0x08 */
} ScriptedCameraParams;

/* The camera entry that the script natives edit (gEditedCameraEntry): one 0xD0-byte entry of the 0x28-entry camera table
 * from cameraGetEntry. It holds no pointers. */
typedef struct ScriptedCamera {
    s8 motionKind; /* 0x00: 1..5, set by cameraEntryOpen */
    u8 unk_01[3];
    f32 leadDistance; /* 0x04 */
    u8 unk_08[8];
    f32 position[3]; /* 0x10 */
    u8 unk_1C[4];
    Vector4 angles; /* 0x20: degrees scaled to radians */
    f32 fov;        /* 0x30 */
    u8 unk_34[0x1C];
    Vector4 aimLimits; /* 0x50 */
    s8 lockXEnabled;   /* 0x60 */
    s8 lockYEnabled;   /* 0x61 */
    s8 lockZEnabled;   /* 0x62 */
    u8 unk_63;
    f32 lockX;           /* 0x64 */
    f32 lockY;           /* 0x68 */
    f32 lockZ;           /* 0x6C */
    f32 lookAtOffset[3]; /* 0x70 */
    u8 unk_7C[4];
    Vector4 fixedAngles; /* 0x80: copy of angles */
    f32 offsetLength;    /* 0x90 */
    s16 recordId;        /* 0x94 */
    s8 flags;            /* 0x96 */
    u8 unk_97[0x19];
    ScriptedCameraParams focusBands[2]; /* 0xB0 */
    u8 unk_C8[8];
} ScriptedCamera;

_Static_assert(offsetof(ScriptedCamera, angles) == 0x20, "scripted camera angles");
_Static_assert(offsetof(ScriptedCamera, aimLimits) == 0x50, "scripted camera aim limits");
_Static_assert(offsetof(ScriptedCamera, fixedAngles) == 0x80, "scripted camera fixed angles");
_Static_assert(offsetof(ScriptedCamera, recordId) == 0x94, "scripted camera record id");
_Static_assert(offsetof(ScriptedCamera, focusBands) == 0xB0, "scripted camera focus bands");
_Static_assert(sizeof(ScriptedCamera) == 0xD0, "scripted camera size");

/* The camera entry the cam natives edit, null when no "Start" is open. */
ScriptedCamera *x3_gEditedCameraEntry = 0;

/* Writes focus band 0 or 1 of the edited entry: centre always, alpha, passes, count and length only when nonzero. */
void x3_cameraEntrySetFocusBand(s32 bandIndex, s32 alpha, s32 passes, s32 count, f32 centre, f32 length) {
    ScriptedCameraParams *focusBand;

    if ((x3_gEditedCameraEntry != 0) && (bandIndex >= 0) && (bandIndex < 2)) {
        focusBand = &x3_gEditedCameraEntry->focusBands[bandIndex];
        focusBand->centre = centre;
        if ((alpha & 0xFF) != 0) {
            focusBand->alpha = alpha & 0xFF;
        }
        if ((passes & 0xFF) != 0) {
            focusBand->passes = passes & 0xFF;
        }
        if (length != 0.0f) {
            focusBand->length = length;
        }
        if ((count & 0xFF) != 0) {
            focusBand->count = count & 0xFF;
        }
    }
}

void *x3_cameraGetStateBlock(void);
void *x3_cameraPairRecord(s32 cameraA, s32 cameraB);

/* Stores the default blend pair (curve 0..8, frames) in the pair table gCameraSlotPairs. */
void x3_cameraBlendDefaultSet(s32 curve, s32 frames) {
    CameraBlendPair *pair;

    if (curve >= 0) {
        if (curve < 9) {
            pair = x3_cameraGetStateBlock();
            pair->curveKind = curve;
            pair->limit = frames;
        }
    }
}

/* Stores the blend pair (curve 0..8, frames) in the record that cameraPairRecord finds for cameras a and b. */
void x3_cameraBlendPairSet(s32 cameraA, s32 id, s32 curve, s32 frames) {
    CameraBlendPair *pair;

    if (curve >= 0) {
        if (curve < 9) {
            pair = x3_cameraPairRecord(cameraA, id);
            if (pair != 0) {
                pair->curveKind = curve;
                pair->limit = frames;
            }
        }
    }
}

void *x3_cameraGetEntry(s32 index);
void x3_scriptedCameraSetupInit(ScriptedCamera *object);

/* Opens camera entry entryIndex for editing, resets it to the defaults (scriptedCameraSetupInit) and sets its motion
 * kind when it is 1..5. */
void x3_cameraEntryOpen(s32 entryIndex, s32 motionKind) {
    ScriptedCamera *scriptedCamera;

    scriptedCamera = x3_cameraGetEntry(entryIndex);
    x3_gEditedCameraEntry = scriptedCamera;
    if (scriptedCamera != 0) {
        x3_scriptedCameraSetupInit(scriptedCamera);
        if (motionKind > 0) {
            if (motionKind < 6) {
                x3_gEditedCameraEntry->motionKind = motionKind;
            }
        }
    }
}

/* Closes the edit: no entry is open (gEditedCameraEntry becomes NULL). */
void x3_cameraEntryClose(void) {
    x3_gEditedCameraEntry = 0;
}

/* Stores a record id (0..0x1E) in the edited entry (+0x94): the path block or guide mesh. Does not test that an entry
 * is open. */
void x3_cameraEntrySetRecordId(s32 recordNumber) {
    if (recordNumber >= 0) {
        if (recordNumber < 0x1F) {
            x3_gEditedCameraEntry->recordId = recordNumber;
        }
    }
}

/* Stores a positive record id in the edited entry (+0x94) when an entry is open. */
void x3_cameraEntrySetRecordIdPositive(s32 recordId) {
    if ((x3_gEditedCameraEntry != 0) && (recordId > 0)) {
        x3_gEditedCameraEntry->recordId = recordId;
    }
}

/* Stores the camera position (x, y, z) of the edited entry. */
void x3_cameraEntrySetPosition(f32 x, f32 y, f32 z) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->position[0] = x;
        x3_gEditedCameraEntry->position[1] = y;
        x3_gEditedCameraEntry->position[2] = z;
    }
}

/*
 * Sets the angles of the edited entry from yaw and roll in degrees: the pitch is zeroed, yaw and roll are converted to
 * radians (pi/180 factor). Does nothing without a camera.
 */
void x3_cameraEntrySetAngleYZ(f32 y, f32 z) {
    ScriptedCamera *camera = x3_gEditedCameraEntry;

    if (camera != 0) {
        camera->angles.x = 0.0f;
        camera->angles.y = y * 0.017453279f;
        camera->angles.z = z * 0.017453279f;
    }
}

/*
 * Sets the angles of the edited entry from pitch, yaw and roll in degrees, converted to radians, and copies them to
 * fixedAngles (+0x80). Does nothing without a camera.
 */
void x3_cameraEntrySetAngles(f32 x, f32 y, f32 z) {
    ScriptedCamera *camera = x3_gEditedCameraEntry;

    if (camera != 0) {
        camera->angles.x = x * 0.017453279f;
        camera->angles.y = y * 0.017453279f;
        camera->angles.z = z * 0.017453279f;
        camera->fixedAngles = camera->angles;
    }
}

/* Sets the offset length of the edited entry (distance of kind 2, offset of kind 3). */
void x3_cameraEntrySetOffsetLength(f32 offsetLength) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->offsetLength = offsetLength;
    }
}

/* Locks the x of the camera position of the edited entry to lockValue. */
void x3_cameraEntryLockX(f32 lockValue) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->lockXEnabled = 1;
        x3_gEditedCameraEntry->lockX = lockValue;
    }
}

/* Locks the y of the camera position of the edited entry to lockValue. */
void x3_cameraEntryLockY(f32 lockValue) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->lockYEnabled = 1;
        x3_gEditedCameraEntry->lockY = lockValue;
    }
}

/* Locks the z of the camera position of the edited entry to lockValue. */
void x3_cameraEntryLockZ(f32 lockValue) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->lockZEnabled = 1;
        x3_gEditedCameraEntry->lockZ = lockValue;
    }
}

/* Stores the look-at offset (x, y, z) of the edited entry. */
void x3_cameraEntrySetLookAtOffset(f32 x, f32 y, f32 z) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->lookAtOffset[0] = x;
        x3_gEditedCameraEntry->lookAtOffset[1] = y;
        x3_gEditedCameraEntry->lookAtOffset[2] = z;
    }
}

/*
 * Sets the aim limits of the edited entry (pitch min, pitch max, yaw min, yaw max) from degrees, converted to radians.
 * Does nothing without a camera.
 */
void x3_cameraEntrySetAimLimits(f32 x, f32 y, f32 z, f32 w) {
    ScriptedCamera *camera = x3_gEditedCameraEntry;

    if (camera != 0) {
        camera->aimLimits.x = x * 0.017453279f;
        camera->aimLimits.y = y * 0.017453279f;
        camera->aimLimits.z = z * 0.017453279f;
        camera->aimLimits.w = w * 0.017453279f;
    }
}

/*
 * Sets the field of view of the edited entry from degrees, converted to radians. Does nothing without a camera.
 */
void x3_cameraEntrySetFov(f32 x) {
    ScriptedCamera *camera = x3_gEditedCameraEntry;

    if (camera != 0) {
        camera->fov = x * 0.01745327935f;
    }
}

/* Sets the lead distance of the view point of the edited entry. */
void x3_cameraEntrySetLeadDistance(f32 leadDistance) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->leadDistance = leadDistance;
    }
}

/* Stores the flags byte (+0x96) of the edited entry. */
void x3_cameraEntrySetFlags(s32 flags) {
    if (x3_gEditedCameraEntry != 0) {
        x3_gEditedCameraEntry->flags = flags;
    }
}

/* Sets the previous camera index (not an object flag) to -1: the next camera update treats the
 * frame as a cut. */
void x3_cameraMarkCut(void) {
    X3_CAMERA_PREVIOUS_INDEX = -1;
}

