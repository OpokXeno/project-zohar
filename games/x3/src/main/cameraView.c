#include "common.h"

#include "shared.h"
#include "main/cameraShared.h"
#include "main/sb_vm.h"
#include "main/rg_dispmodel.h"
#include "main/xenoActor.h"
#include "vu0_macro.h"

#include "main/game_camera.h"
int x3_vmArgGet(SbThread *thread, int argIndex);
XenoActor *x3_rgDispModelGetActorId(s32 actorKey);
float dptofp(double value);
double dpmul(double lhs, double rhs);
void x3_xglVectorLength(float *length, const void *vector);
void x3_xglVectorNormal(Vector4 *normalizedVector, const Vector4 *vector);
void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, const Vector4 *addend, float scale);
float x3_xglPointLength(Vector4 *from, Vector4 *to);
void x3_cameraViewportDirection(Vector4 *viewDir, f32 scale);
f32 x3_cameraDistanceSmooth(f32 distance);

/* Effect camera native "Look": three values scaled by 0.01 form the look-at point, then cameraLookAtSet gets it with
 * the length in frames and the curve kind. */
s32 x3_effcamNativeLook(SbThread *vm, int *status) {
    Vector4 angles;
    s32 frames;
    s32 curve;

    angles.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    angles.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    angles.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    angles.w = 1.0f;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraLookAtSet(&angles, frames, curve);
    return 1;
}

/* Effect camera native "LookAct": the position of the display model with the given key, raised by the float at +0x14 of
 * its actor record, is the look-at point, cameraLookAtSet gets it with the length in frames and the curve kind. */
s32 x3_effcamNativeLookAct(SbThread *vm, int *status) {
    Vector4 position;
    XenoActor *actor;
    s32 frames;
    s32 curve;

    actor = x3_rgDispModelGetActorId(x3_vmArgGet(vm, 1));
    position = actor->position;
    position.y = position.y + actor->extents.y;
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraLookAtSet(&position, frames, curve);
    return 1;
}

/* Effect camera native "AngXY": pitch and yaw (scaled by 0.01, converted to radians, roll 0), then cameraRotationSet
 * gets them with the length in frames and the curve kind. */
s32 x3_effcamNativeAngXY(SbThread *vm, int *status) {
    Vector4 angles;
    s32 frames;
    s32 curve;

    angles.x = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 1), 0.01), 0.017453279346227646));
    angles.y = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 2), 0.01), 0.017453279346227646));
    angles.z = 0.0f;
    angles.w = 1.0f;
    frames = x3_vmArgGet(vm, 3);
    curve = x3_vmArgGet(vm, 4);
    x3_cameraRotationSet(&angles, frames, curve);
    return 1;
}

/* Effect camera native "AngZ": the roll (scaled by 0.01, converted to radians), set with cameraRollSet (the roll
 * channel) over frames with the curve kind. */
s32 x3_effcamNativeAngZ(SbThread *vm, int *status) {
    f32 angleZ;
    s32 frames;
    s32 curve;

    angleZ = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 1), 0.01), 0.017453279346227646));
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraRollSet(frames, curve, angleZ);
    return 1;
}

/* Effect camera native "Pos": three values scaled by 0.01 form the camera position, then cameraPositionSet gets it with
 * the length in frames and the curve kind. */
s32 x3_effcamNativePos(SbThread *vm, int *status) {
    Vector4 angles;
    s32 frames;
    s32 curve;

    angles.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    angles.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    angles.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    angles.w = 1.0f;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraPositionSet(&angles, frames, curve);
    return 1;
}

/* Effect camera native "PosCircle": three values scaled by 0.01 form the camera position, then cameraOrbitSet (the arc
 * around the look-at point) gets it with the length in frames and the curve kind. */
s32 x3_effcamNativePosCircle(SbThread *vm, int *status) {
    Vector4 angles;
    s32 frames;
    s32 curve;

    angles.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    angles.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    angles.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    angles.w = 1.0f;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraOrbitSet(&angles, frames, curve);
    return 1;
}

/* Effect camera native "Pers": argument 1, the field of view in whole degrees (times pi/180), arguments 2 and 3 are the
 * length in frames and the curve kind of cameraFovSet (the field of view channel). */
s32 x3_effcamNativePers(SbThread *vm, int *status) {
    f32 fov;
    s32 frames;
    s32 curve;

    fov = x3_vmArgGet(vm, 1) * 0.0174532793f;
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraFovSet(frames, curve, fov);
    return 1;
}

/* The native table of the owner "effcam": script name, function, minimum argument count. A null name ends it. The
 * natives take the status word of the VM and leave it alone. */
static SbNativeMethod sEffcamNativeTable[8] = {
    {"Look", x3_effcamNativeLook, 5},   {"LookAct", x3_effcamNativeLookAct, 3},
    {"AngXY", x3_effcamNativeAngXY, 4}, {"AngZ", x3_effcamNativeAngZ, 3},
    {"Pos", x3_effcamNativePos, 5},     {"PosCircle", x3_effcamNativePosCircle, 5},
    {"Pers", x3_effcamNativePers, 3},   {0, 0, 0},
};

/* Registers the effect camera native table with the script owner "effcam". */
void x3_cameraRegisterEffcamNatives(void) {
    x3_sbNativeOwnerAdd("effcam", sEffcamNativeTable);
}

/* The stored point of the view point limiter: where the view point was last frame. */
static Vector4 sCameraPendingView;
static f32 sCameraSmoothedDistance;
static f32 sCameraRefDistance;
static f32 sCameraRefScale;

/* Clamps the view against the pending view to the smoothed distance from cameraDistanceSmooth and moves the view by
 * the clamped offset, a negative distance copies the pending view instead. */
void x3_cameraViewClampDistance(Vector4 *view, f32 distance) {
    Vector4 offsetToPending;
    f32 offsetLength;
    f32 smoothedDistance;

    if (X3_CAMERA_PREVIOUS_INDEX == -1) {
        sCameraPendingView = *view;
    }
    x3_cameraPendingEntry();
    if (distance != 0.0f) {
        smoothedDistance = x3_cameraDistanceSmooth(distance);
        Vu0SubVector(&offsetToPending, &sCameraPendingView, view);
        x3_xglVectorLength(&offsetLength, &offsetToPending);
        x3_xglVectorNormal(&offsetToPending, &offsetToPending);
        if (smoothedDistance <= offsetLength) {
            x3_xglVectorScaleAdd(&sCameraPendingView, &offsetToPending, view, smoothedDistance);
            offsetLength = smoothedDistance;
        }
        if (0.0f <= distance) {
            x3_xglVectorScaleAdd(view, &offsetToPending, view, -offsetLength);
        } else {
            *view = sCameraPendingView;
        }
    }
}

/* Stores the length from cameraPoint to the camera position slot and the field of view slot in sCameraRefDistance and
 * sCameraRefScale. */
void x3_cameraUpdateRefDistance(Vector4 *cameraPoint) {
    f32 length;
    f32 scale;

    length = x3_xglPointLength(cameraPoint, x3_gCameraSlotPointers.position);
    sCameraRefDistance = length;
    scale = *x3_gCameraSlotPointers.fovSlot;
    sCameraRefScale = scale;
}

/* Smooths the camera distance: the target value from distance and the reference values is blended half-way with the
 * previous value in sCameraSmoothedDistance, which is stored and returned (reset to 0 while the pending flag is -1). */
f32 x3_cameraDistanceSmooth(f32 distance) {
    Vector4 viewDir;
    f32 smoothed;

    if (X3_CAMERA_PREVIOUS_INDEX == -1) {
        f32 zeroDistance = 0.0f;

        sCameraSmoothedDistance = zeroDistance;
        return zeroDistance;
    }
    x3_cameraViewportDirection(&viewDir, sCameraRefScale);
    smoothed = (((__builtin_fabsf(distance) * viewDir.x * (zgs_console_div(sCameraRefDistance, -viewDir.z))) -
                 sCameraSmoothedDistance) *
                0.5f) +
               sCameraSmoothedDistance;
    sCameraSmoothedDistance = smoothed;
    return smoothed;
}

/* The output of the corner table builder, one block of 16 rows. */
static Vector4 sCameraCornerTables[16];

/* Fills the 16 corner rows of the table from the view direction of cameraViewportDirection, copying the mirrored rows,
 * and returns the table and 16 in cornerRowsOut and cornerCountOut. Nothing calls it. The table holds one block, so the
 * block index of the original (a 256-byte table) is ignored. */
void x3_cameraViewportCornerTablesBuild(Vector4 **cornerRowsOut, s32 *cornerCountOut, s32 cornerBlockIndex, f32 scale) {
    Vector4 viewDir;
    Vector4 *cornerRows;

    cornerRows = sCameraCornerTables;
    (void)cornerBlockIndex;
    x3_cameraViewportDirection(&viewDir, scale);
    memset(cornerRows, 0, sizeof(sCameraCornerTables));
    cornerRows[0].w = 1.0f;
    cornerRows[0].z = viewDir.z;
    cornerRows[0].x = -viewDir.x;
    cornerRows[0].y = -viewDir.y;
    cornerRows[1].x = viewDir.x;
    cornerRows[1].y = -viewDir.y;
    cornerRows[1].z = viewDir.z;
    cornerRows[1].w = 1.0f;
    cornerRows[2] = cornerRows[1];
    cornerRows[3].x = viewDir.x;
    cornerRows[3].y = viewDir.y;
    cornerRows[3].z = viewDir.z;
    cornerRows[3].w = 1.0f;
    cornerRows[4] = cornerRows[3];
    cornerRows[5].x = -viewDir.x;
    cornerRows[5].y = viewDir.y;
    cornerRows[5].z = viewDir.z;
    cornerRows[5].w = 1.0f;
    cornerRows[6] = cornerRows[5];
    cornerRows[7] = cornerRows[0];
    cornerRows[14].w = 1.0f;
    cornerRows[12] = cornerRows[14];
    cornerRows[10] = cornerRows[12];
    cornerRows[8] = cornerRows[10];
    cornerRows[9] = cornerRows[0];
    cornerRows[11] = cornerRows[2];
    *cornerRowsOut = cornerRows;
    cornerRows[13] = cornerRows[4];
    cornerRows[15] = cornerRows[6];
    *cornerCountOut = 16;
}

/* Builds the view direction of a 4:3 viewport: x = 4/3, y = 1, z = -1 / tan(scale * 0.5), then normalizes it. */
void x3_cameraViewportDirection(Vector4 *viewDir, f32 scale) {
    viewDir->x = 1.33333333f;
    viewDir->y = 1.0f;
    viewDir->z = zgs_console_div(-1.0f, tanf(dptofp(dpmul(scale, 0.5))));
    x3_xglVectorNormal(viewDir, viewDir);
}
