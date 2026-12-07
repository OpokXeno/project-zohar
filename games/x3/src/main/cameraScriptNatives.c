#include "common.h"
#include "shared.h"
#include "main/sb_vm.h"

typedef int s32;

/* Script arguments are scaled by 1/100 before they reach the camera code. */
#define SCRIPT_CAMERA_SCALE 0.01

struct SbThread;
s32 x3_vmArgGet(struct SbThread *thread, s32 argIndex);
void x3_cameraBlendDefaultSet(s32 curve, s32 frames);

/* Native "DefMov": sets the default blend between cameras that have no pair record (curve, frames). */
s32 x3_scriptCameraDefMov(struct SbThread *scriptHandle) {
    s32 curve;
    s32 frames;

    curve = x3_vmArgGet(scriptHandle, 1);
    frames = x3_vmArgGet(scriptHandle, 2);
    x3_cameraBlendDefaultSet(curve, frames);
    return 1;
}

void x3_cameraBlendPairSet(s32 cameraA, s32 cameraB, s32 curve, s32 frames);

/* Native "Mov": sets the blend (curve, frames) between cameras a and b, given from 1 and made 0-based. */
s32 x3_scriptCameraMov(struct SbThread *scriptHandle) {
    s32 cameraA;
    s32 cameraB;
    s32 curve;
    s32 frames;

    cameraA = x3_vmArgGet(scriptHandle, 1) - 1;
    cameraB = x3_vmArgGet(scriptHandle, 2) - 1;
    curve = x3_vmArgGet(scriptHandle, 3);
    frames = x3_vmArgGet(scriptHandle, 4);
    x3_cameraBlendPairSet(cameraA, cameraB, curve, frames);
    return 1;
}

void x3_cameraEntryOpen(s32 entryIndex, s32 motionKind);

/* Native "Start": opens camera entry n for editing (n made 0-based), resets it to the defaults and sets its motion
 * kind. */
s32 x3_scriptCameraStart(struct SbThread *scriptHandle) {
    s32 entryIndex;
    s32 motionKind;

    entryIndex = x3_vmArgGet(scriptHandle, 1) - 1;
    motionKind = x3_vmArgGet(scriptHandle, 2);
    x3_cameraEntryOpen(entryIndex, motionKind);
    return 1;
}

void x3_cameraEntryClose(void);

/* Native "Exit": closes the entry that "Start" opened. */
s32 x3_scriptCameraExit(void) {
    x3_cameraEntryClose();
    return 1;
}

void x3_cameraEntrySetRecordId(s32 recordId);

/* Native "Line": sets the record id (path block or guide mesh) of the entry (script value made 0-based). */
s32 x3_scriptCameraLine(struct SbThread *scriptHandle) {
    s32 recordNumber;

    recordNumber = x3_vmArgGet(scriptHandle, 1);
    x3_cameraEntrySetRecordId(recordNumber - 1);
    return 1;
}

void x3_cameraEntrySetRecordIdPositive(s32 recordId);

/* Native "CamID": sets the record id of the entry from the script value. */
s32 x3_scriptCameraCamId(struct SbThread *scriptHandle) {
    s32 recordId;

    recordId = x3_vmArgGet(scriptHandle, 1);
    x3_cameraEntrySetRecordIdPositive(recordId);
    return 1;
}

double dpmul(double value, double factor);
float dptofp(double value);
void x3_cameraEntrySetPosition(float x, float y, float z);

/* Native "Pos": the camera position of the entry from three script values, each scaled by SCRIPT_CAMERA_SCALE. */
s32 x3_scriptCameraSetPosition(struct SbThread *scriptHandle) {
    float x;
    float y;
    float z;

    x = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    y = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 2), SCRIPT_CAMERA_SCALE));
    z = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 3), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetPosition(x, y, z);
    return 1;
}

void x3_cameraEntrySetAngleYZ(float yaw, float roll);

/* Native "AngYZ": yaw and roll of the entry (the pitch becomes 0), scaled. */
s32 x3_scriptCameraSetAngleYZ(struct SbThread *scriptHandle) {
    float yaw;
    float roll;

    yaw = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    roll = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 2), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetAngleYZ(yaw, roll);
    return 1;
}

void x3_cameraEntrySetAngles(float pitch, float yaw, float roll);

/* Native "AngXYZ": pitch, yaw and roll of the entry, scaled. */
s32 x3_scriptCameraSetAngleXYZ(struct SbThread *scriptHandle) {
    float pitch;
    float yaw;
    float roll;

    pitch = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    yaw = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 2), SCRIPT_CAMERA_SCALE));
    roll = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 3), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetAngles(pitch, yaw, roll);
    return 1;
}

void x3_cameraEntrySetOffsetLength(float offsetLength);

/* Native "Len": the offset length of the entry (distance of kind 2, offset of kind 3), scaled. */
s32 x3_scriptCameraSetLength(struct SbThread *scriptHandle) {
    float length;

    length = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetOffsetLength(length);
    return 1;
}

void x3_cameraEntryLockX(float value);

/* Native "LockX": locks the x of the camera position to a scaled value. */
s32 x3_scriptCameraLockX(struct SbThread *scriptHandle) {
    float lockValue;

    lockValue = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    x3_cameraEntryLockX(lockValue);
    return 1;
}

void x3_cameraEntryLockY(float value);

/* Native "LockY": locks the y of the camera position to a scaled value. */
s32 x3_scriptCameraLockY(struct SbThread *scriptHandle) {
    float lockValue;

    lockValue = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    x3_cameraEntryLockY(lockValue);
    return 1;
}

void x3_cameraEntryLockZ(float value);

/* Native "LockZ": locks the z of the camera position to a scaled value. */
s32 x3_scriptCameraLockZ(struct SbThread *scriptHandle) {
    float lockValue;

    lockValue = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    x3_cameraEntryLockZ(lockValue);
    return 1;
}

void x3_cameraEntrySetLookAtOffset(float x, float y, float z);

/* Native "Act": the look-at offset of the entry (an offset from the player position, not a speed), scaled. */
s32 x3_scriptCameraSetLookAtOffset(struct SbThread *scriptHandle) {
    float x;
    float y;
    float z;

    x = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    y = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 2), SCRIPT_CAMERA_SCALE));
    z = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 3), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetLookAtOffset(x, y, z);
    return 1;
}

void x3_cameraEntrySetAimLimits(float pitchMin, float pitchMax, float yawMin, float yawMax);

/* Native "Limit": the pitch and yaw limits of the aim (pitch min, pitch max, yaw min, yaw max), scaled. */
s32 x3_scriptCameraSetLimit(struct SbThread *scriptHandle) {
    float pitchMin;
    float pitchMax;
    float yawMin;
    float yawMax;

    pitchMin = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    pitchMax = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 2), SCRIPT_CAMERA_SCALE));
    yawMin = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 3), SCRIPT_CAMERA_SCALE));
    yawMax = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 4), SCRIPT_CAMERA_SCALE));
    x3_cameraEntrySetAimLimits(pitchMin, pitchMax, yawMin, yawMax);
    return 1;
}

void x3_cameraEntrySetFov(float fov);

/* Native "Pers": the field of view of the entry, scaled. */
s32 x3_scriptCameraSetFov(struct SbThread *scriptHandle) {
    x3_cameraEntrySetFov(dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE)));
    return 1;
}

void x3_cameraEntrySetLeadDistance(float leadDistance);

/* Native "Front": the lead distance of the view point of the entry, scaled. */
s32 x3_scriptCameraSetLeadDistance(struct SbThread *scriptHandle) {
    x3_cameraEntrySetLeadDistance(dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE)));
    return 1;
}

void x3_cameraEntrySetFlags(s32 value);

/* Native "Mode": sets the flags byte of the entry (bit 0: kind 1 aims along its key path). */
s32 x3_scriptCameraSetEntryFlags(struct SbThread *scriptHandle) {
    s32 entryFlags;

    entryFlags = x3_vmArgGet(scriptHandle, 1);
    x3_cameraEntrySetFlags(entryFlags);
    return 1;
}

void x3_cameraEntrySetFocusBand(s32 cameraParamSlot, s32 alpha, s32 passes, s32 count, float centre, float length);

/* Native "FocusA": sets focus band 0 (centre, alpha, passes, length, count). */
s32 x3_scriptCameraSetFocusA(struct SbThread *scriptHandle) {
    float centre;
    float length;
    unsigned char alpha;
    unsigned char passes;
    unsigned char count;

    centre = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    alpha = x3_vmArgGet(scriptHandle, 2);
    passes = x3_vmArgGet(scriptHandle, 3);
    length = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 4), SCRIPT_CAMERA_SCALE));
    count = x3_vmArgGet(scriptHandle, 5);
    /* kept: the cast gives the call the argument layout of cameraEntrySetFocusBand (src/main/scriptedCamera.c). */
    ((void (*)(s32, float, s32, s32, s32, float))x3_cameraEntrySetFocusBand)(0, centre, alpha, passes, count, length);
    return 1;
}

/* Native "FocusB": sets focus band 1 (centre, alpha, passes, length, count). */
s32 x3_scriptCameraSetFocusB(struct SbThread *scriptHandle) {
    float centre;
    float length;
    unsigned char alpha;
    unsigned char passes;
    unsigned char count;

    centre = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE));
    alpha = x3_vmArgGet(scriptHandle, 2);
    passes = x3_vmArgGet(scriptHandle, 3);
    length = dptofp(dpmul((float)x3_vmArgGet(scriptHandle, 4), SCRIPT_CAMERA_SCALE));
    count = x3_vmArgGet(scriptHandle, 5);
    /* kept: the cast gives the call the argument layout of cameraEntrySetFocusBand (src/main/scriptedCamera.c). */
    ((void (*)(s32, float, s32, s32, s32, float))x3_cameraEntrySetFocusBand)(1, centre, alpha, passes, count, length);
    return 1;
}

void x3_cameraMeshSelect(s32 keepId);

/* Native "Chgid": switches the camera mesh to the record group 0x600 with that keep id (nothing is loaded). */
s32 x3_scriptCameraSelectMesh(struct SbThread *scriptHandle) {
    s32 keepId;

    keepId = x3_vmArgGet(scriptHandle, 1);
    x3_cameraMeshSelect(keepId);
    return 1;
}

void x3_cameraSetRollOffset(float rollOffset);

/* Native "RotZ": the roll offset added to the camera in every field frame: a script value in hundredths of a degree,
 * scaled by SCRIPT_CAMERA_SCALE and by a degrees-to-radians factor. */
void x3_scriptCameraSetRollOffset(struct SbThread *scriptHandle) {
    x3_cameraSetRollOffset(
        dptofp(dpmul(dpmul((float)x3_vmArgGet(scriptHandle, 1), SCRIPT_CAMERA_SCALE), 0.017453279346227646)));
}

struct CameraModeFlags {
    unsigned char curve;
    unsigned char frames;
    unsigned char unmodeled_02[2];
};

s32 x3_VM_PLUGIN_CNT_GET();
void x3_cameraSetMode(s32 mode);
void x3_cameraTablesClear(void);
void x3_cameraBlendStart(struct CameraModeFlags *flags);
static struct CameraModeFlags sCameraModeFlags;

/* Native "Cfcam": sets the camera mode and, from the optional frames and curve arguments, the blend pair
   (sCameraModeFlags); mode -1 also clears the camera tables. */
s32 x3_scriptCameraConfig(struct SbThread *scriptHandle) {
    s32 cameraMode;

    if ((x3_VM_PLUGIN_CNT_GET() <= 0) || (x3_VM_PLUGIN_CNT_GET(scriptHandle) >= 4)) {
        return 0;
    }
    cameraMode = x3_vmArgGet(scriptHandle, 1);
    x3_cameraSetMode(cameraMode);
    if (cameraMode == -1) {
        x3_cameraTablesClear();
    }
    if (x3_VM_PLUGIN_CNT_GET(scriptHandle) >= 3) {
        sCameraModeFlags.curve = x3_vmArgGet(scriptHandle, 3);
    } else {
        sCameraModeFlags.curve = 0;
    }
    if (sCameraModeFlags.curve != 0) {
        sCameraModeFlags.frames = x3_vmArgGet(scriptHandle, 2);
    } else {
        sCameraModeFlags.frames = 0;
    }
    x3_cameraBlendStart(&sCameraModeFlags);
    return 1;
}

s32 x3_cameraMarkCut();

/* Native "MovSignal": sets the previous camera index to -1, a one-frame cut (cameraMarkCut). */
s32 x3_scriptCameraMovSignal(void) {
    x3_cameraMarkCut();
    return 1;
}

/* Native "MovBlur": does nothing and returns 1. */
s32 x3_scriptCameraMovBlur(void) {
    return 1;
}

/* Native "Focus": does nothing and returns 1. */
s32 x3_scriptCameraFocus(void) {
    return 1;
}

int x3_scriptCameraDefMov();
int x3_scriptCameraMov();
int x3_scriptCameraStart();
int x3_scriptCameraExit();
int x3_scriptCameraLine();
int x3_scriptCameraCamId();
int x3_scriptCameraSetPosition();
int x3_scriptCameraSetAngleYZ();
int x3_scriptCameraSetAngleXYZ();
int x3_scriptCameraSetLength();
int x3_scriptCameraLockX();
int x3_scriptCameraLockY();
int x3_scriptCameraLockZ();
int x3_scriptCameraSetLookAtOffset();
int x3_scriptCameraSetLimit();
int x3_scriptCameraSetFov();
int x3_scriptCameraSetLeadDistance();
int x3_scriptCameraSetEntryFlags();
int x3_scriptCameraSetFocusA();
int x3_scriptCameraSetFocusB();
int x3_scriptCameraSelectMesh();
int x3_scriptCameraConfig();

/* Native table of the "cam" module: script name, function, argument counts; two zero entries end it. */
SbNativeMethod x3_gCameraNativeMethods[28] = {
    {"DefMov", x3_scriptCameraDefMov, {2, 0, 0, 0}},
    {"Mov", x3_scriptCameraMov, {4, 0, 0, 0}},
    {"Start", x3_scriptCameraStart, {2, 0, 0, 0}},
    {"Exit", x3_scriptCameraExit, {0, 0, 0, 0}},
    {"Line", x3_scriptCameraLine, {1, 0, 0, 0}},
    {"CamID", x3_scriptCameraCamId, {1, 0, 0, 0}},
    {"Pos", x3_scriptCameraSetPosition, {3, 0, 0, 0}},
    {"AngYZ", x3_scriptCameraSetAngleYZ, {2, 0, 0, 0}},
    {"AngXYZ", x3_scriptCameraSetAngleXYZ, {3, 0, 0, 0}},
    {"Len", x3_scriptCameraSetLength, {1, 0, 0, 0}},
    {"LockX", x3_scriptCameraLockX, {1, 0, 0, 0}},
    {"LockY", x3_scriptCameraLockY, {1, 0, 0, 0}},
    {"LockZ", x3_scriptCameraLockZ, {1, 0, 0, 0}},
    {"Act", x3_scriptCameraSetLookAtOffset, {3, 0, 0, 0}},
    {"Limit", x3_scriptCameraSetLimit, {4, 0, 0, 0}},
    {"Pers", x3_scriptCameraSetFov, {1, 0, 0, 0}},
    {"Front", x3_scriptCameraSetLeadDistance, {1, 0, 0, 0}},
    {"Mode", x3_scriptCameraSetEntryFlags, {1, 0, 0, 0}},
    {"FocusA", x3_scriptCameraSetFocusA, {5, 0, 0, 0}},
    {"FocusB", x3_scriptCameraSetFocusB, {5, 0, 0, 0}},
    {"Chgid", x3_scriptCameraSelectMesh, {1, 0, 0, 0}},
    {"RotZ", x3_scriptCameraSetRollOffset, {1, 0, 0, 0}},
    {"Cfcam", x3_scriptCameraConfig, {0, 0, 0, 0}},
    {"MovSignal", x3_scriptCameraMovSignal, {0, 0, 0, 0}},
    {"MovBlur", x3_scriptCameraMovBlur, {2, 0, 0, 0}},
    {"Focus", x3_scriptCameraFocus, {0, 0, 0, 0}},
    {0, 0, {0, 0, 0, 0}},
    {0, 0, {0, 0, 0, 0}},
};

/* Registers gCameraNativeMethods with the script VM under the module name "cam". */
void x3_cameraRegisterNativeOwner(void) {
    x3_sbNativeOwnerAdd("cam", x3_gCameraNativeMethods);
}
