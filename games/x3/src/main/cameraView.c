#include "common.h"

#include "shared.h"
#include "vu0_macro.h"
extern const char x3_gEffcamNamePers[8];
extern const char x3_gEffcamNamePosCircle[16];
extern const char x3_gEffcamNameAngZ[8];
extern const char x3_gEffcamNameAngXY[8];
extern const char x3_gEffcamNameLookAct[8];
extern const char x3_gEffcamNameLook[8];
typedef int s32;

s32 x3_vmArgGet(s32 vm, s32 argIndex);
void x3_cameraLookAtSet(Vector4 *point, s32 frames, s32 curve);
float dptofp(double value);
double dpmul(double lhs, double rhs);

typedef float f32;

/* Effect camera native "Look" (gEffcamNativeTable below): three values scaled by 0.01 form the look-at point, then
 * cameraLookAtSet gets it with the length in frames and the curve kind. */
s32 x3_effcamNativeLook(s32 vm) {
    DoublewordAlignedVector4 angles;
    DoublewordAlignedVector4 scaledValues;
    s32 frames;
    s32 curve;

    scaledValues.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    scaledValues.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    scaledValues.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    scaledValues.w = 1.0f;
    angles = scaledValues;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraLookAtSet(&angles, frames, curve);
    return 1;
}

typedef struct SbActorRecord {
    unsigned char unk_00[0x14];
    f32 positionYOffset; /* +0x14 */
    unsigned char unk_18[0x20 - 0x18];
    DoublewordAlignedVector4 position; /* +0x20 */
} SbActorRecord;

s32 x3_rgDispModelGetActorId(void);

/* Effect camera native "LookAct": the position of the display model with the given key, raised by the float at +0x14 of
 * its actor record, is the look-at point; cameraLookAtSet gets it with the length in frames and the curve kind. */
s32 x3_effcamNativeLookAct(s32 vm) {
    DoublewordAlignedVector4 position;
    SbActorRecord *actor;
    s32 frames;
    s32 curve;

    /* the original call passes the actor key; the definition is src/main/tu103.c:64 */
    actor = (SbActorRecord *)((s32 (*)(s32 key))x3_rgDispModelGetActorId)(x3_vmArgGet(vm, 1));
    position = actor->position;
    position.y = position.y + actor->positionYOffset;
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraLookAtSet(&position, frames, curve);
    return 1;
}

void x3_cameraRotationSet(Vector4 *angles, s32 frames, s32 curve);

/* Effect camera native "AngXY": pitch and yaw (scaled by 0.01, converted to radians; roll 0), then cameraRotationSet
 * gets them with the length in frames and the curve kind. */
s32 x3_effcamNativeAngXY(s32 vm) {
    DoublewordAlignedVector4 angles;
    DoublewordAlignedVector4 scaledValues;
    s32 frames;
    s32 curve;

    scaledValues.x = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 1), 0.01), 0.017453279346227646));
    scaledValues.y = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 2), 0.01), 0.017453279346227646));
    scaledValues.z = 0.0f;
    scaledValues.w = 1.0f;
    angles = scaledValues;
    frames = x3_vmArgGet(vm, 3);
    curve = x3_vmArgGet(vm, 4);
    x3_cameraRotationSet(&angles, frames, curve);
    return 1;
}

/* kept: the call passes the roll first; the callee in cameraTrack.c takes (frames, curve, roll). */
s32 x3_cameraRollSet(f32 roll, s32 frames, s32 curve);

/* Effect camera native "AngZ": the roll (scaled by 0.01, converted to radians), set with cameraRollSet (the roll
 * channel) over frames with the curve kind. */
s32 x3_effcamNativeAngZ(s32 vm) {
    f32 angleZ;
    s32 frames;
    s32 curve;

    angleZ = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 1), 0.01), 0.017453279346227646));
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraRollSet(angleZ, frames, curve);
    return 1;
}

void x3_cameraPositionSet(Vector4 *position, s32 frames, s32 curve);

/* Effect camera native "Pos": three values scaled by 0.01 form the camera position, then cameraPositionSet gets it with
 * the length in frames and the curve kind. */
s32 x3_effcamNativePos(s32 vm) {
    DoublewordAlignedVector4 angles;
    DoublewordAlignedVector4 scaledValues;
    s32 frames;
    s32 curve;

    scaledValues.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    scaledValues.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    scaledValues.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    scaledValues.w = 1.0f;
    angles = scaledValues;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraPositionSet(&angles, frames, curve);
    return 1;
}

void x3_cameraOrbitSet(Vector4 *position, s32 frames, s32 curve);

/* Effect camera native "PosCircle": three values scaled by 0.01 form the camera position, then cameraOrbitSet (the arc
 * around the look-at point) gets it with the length in frames and the curve kind. */
s32 x3_effcamNativePosCircle(s32 vm) {
    DoublewordAlignedVector4 angles;
    DoublewordAlignedVector4 scaledValues;
    s32 frames;
    s32 curve;

    scaledValues.x = dptofp(dpmul((f32)x3_vmArgGet(vm, 1), 0.01));
    scaledValues.y = dptofp(dpmul((f32)x3_vmArgGet(vm, 2), 0.01));
    scaledValues.z = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    scaledValues.w = 1.0f;
    angles = scaledValues;
    frames = x3_vmArgGet(vm, 4);
    curve = x3_vmArgGet(vm, 5);
    x3_cameraOrbitSet(&angles, frames, curve);
    return 1;
}

const char x3_gEffcamNamePers[8] = "Pers";

const char x3_gEffcamNamePosCircle[16] = "PosCircle";

const char x3_gEffcamNameAngZ[8] = "AngZ";

const char x3_gEffcamNameAngXY[8] = "AngXY";

const char x3_gEffcamNameLookAct[8] = "LookAct";

const char x3_gEffcamNameLook[8] = "Look";

s32 x3_cameraFovSet(s32 frames, s32 curve, f32 fov);

/* Effect camera native "Pers": argument 1, the field of view in whole degrees (times pi/180); arguments 2 and 3 are the
 * length in frames and the curve kind of cameraFovSet (the field of view channel). */
s32 x3_effcamNativePers(s32 vm) {
    f32 fov;
    s32 frames;
    s32 curve;

    fov = x3_vmArgGet(vm, 1) * 0.0174532793f;
    frames = x3_vmArgGet(vm, 2);
    curve = x3_vmArgGet(vm, 3);
    x3_cameraFovSet(frames, curve, fov);
    return 1;
}

typedef unsigned char u8;

typedef struct PointRef {
    void *targetPoint;
    u8 pad_04[4];
    f32 *scale;
} PointRef;

typedef struct EffcamNative {
    const char *name;
    void (*method)();
    s32 argCount;
} EffcamNative;

extern EffcamNative x3_gEffcamNativeTable[];
s32 x3_sbNativeOwnerAdd(const char *name, void *methods);

/* Registers the effect camera native table gEffcamNativeTable with the script owner "effcam". */
void x3_cameraRegisterEffcamNatives(void) {
    x3_sbNativeOwnerAdd("effcam", x3_gEffcamNativeTable);
}

typedef struct RawBlock16 {
    unsigned char bytes[16];
} RawBlock16;

typedef struct DoublewordVectorBlock {
    DoublewordAlignedVector4 vector;
} DoublewordVectorBlock;

extern unsigned char gCameraPreviousIndex[];
unsigned char x3_gCameraPendingView[16];
void x3_cameraPendingEntry(void);
void x3_xglVectorLength(float *length, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *a, Vector4 *b);
void x3_xglVectorScaleAdd(Vector4 *scaledSum, const Vector4 *vector, float scale, const Vector4 *addend);
f32 x3_cameraDistanceSmooth(f32 a);

/* Clamps the view against the pending view gCameraPendingView to the smoothed distance from cameraDistanceSmooth and
 * moves the view by the clamped offset; a negative distance copies the pending view instead. */
void x3_cameraViewClampDistance(unsigned char *view, f32 distance) {
    Vector4 offsetToPending;
    f32 offsetLength;
    f32 smoothedDistance;

    if ((signed char)gCameraPreviousIndex[0] == -1) {
        *(RawBlock16 *)x3_gCameraPendingView = *(RawBlock16 *)view;
    }
    x3_cameraPendingEntry();
    if (distance != 0.0f) {
        smoothedDistance = x3_cameraDistanceSmooth(distance);
        Vu0SubVector(&offsetToPending, x3_gCameraPendingView, view);
        x3_xglVectorLength(&offsetLength, &offsetToPending);
        x3_xglVectorNormal(&offsetToPending, &offsetToPending);
        if (smoothedDistance <= offsetLength) {
            x3_xglVectorScaleAdd((Vector4 *)x3_gCameraPendingView, &offsetToPending, smoothedDistance, (Vector4 *)view);
            offsetLength = smoothedDistance;
        }
        if (0.0f <= distance) {
            x3_xglVectorScaleAdd((Vector4 *)view, &offsetToPending, -offsetLength, (Vector4 *)view);
        } else {
            *(DoublewordVectorBlock *)view = *(DoublewordVectorBlock *)x3_gCameraPendingView;
        }
    }
}

extern unsigned char x3_gCameraSlotPointers[];

#define gPointRef (*(PointRef *)x3_gCameraSlotPointers)

static f32 gCameraSmoothedDistance;
static f32 gCameraRefDistance;
static f32 gCameraRefScale;
f32 x3_xglPointLength(void *cameraPoint, void *to);

/* Stores the length from cameraPoint to the reference target point and the reference scale in gCameraRefDistance and
 * gCameraRefScale. */
void x3_cameraUpdateRefDistance(void *cameraPoint) {
    f32 length;
    f32 scale;

    length = x3_xglPointLength(cameraPoint, gPointRef.targetPoint);
    gCameraRefDistance = length;
    scale = *gPointRef.scale;
    gCameraRefScale = scale;
}

void x3_cameraViewportDirection(Vector4 *v, f32 scale);

/* Smooths the camera distance: the target value from distance and the reference values is blended half-way with the
 * previous value in gCameraSmoothedDistance, which is stored and returned (reset to 0 while the pending flag is -1). */
f32 x3_cameraDistanceSmooth(f32 distance) {
    Vector4 viewDir;
    f32 smoothed;

    if ((signed char)gCameraPreviousIndex[0] == -1) {
        f32 zeroDistance = 0.0f;

        gCameraSmoothedDistance = zeroDistance;
        return zeroDistance;
    }
    x3_cameraViewportDirection(&viewDir, gCameraRefScale);
    smoothed =
        (((__builtin_fabsf(distance) * viewDir.x * (gCameraRefDistance / -viewDir.z)) - gCameraSmoothedDistance) *
         0.5f) +
        gCameraSmoothedDistance;
    gCameraSmoothedDistance = smoothed;
    return smoothed;
}

typedef union RowUnion {
    RawBlock16 raw;
    Vector4 vector;
} RowUnion;

extern unsigned char x3_gCameraCornerTables[256];


/* Fills the 16 corner rows in the 256-byte block cornerBlockIndex of gCameraCornerTables from the view direction of
 * cameraViewportDirection, copying the mirrored rows as raw blocks; returns the table and 16 in cornerRowsOut and
 * cornerCountOut. */
void x3_cameraViewportCornerTablesBuild(void **cornerRowsOut, s32 *cornerCountOut, s32 cornerBlockIndex, f32 scale) {
    Vector4 viewDir;
    Vector4 *cornerRows;

    cornerRows = ((Vector4 *)x3_gCameraCornerTables) + cornerBlockIndex * 16;
    x3_cameraViewportDirection(&viewDir, scale);
    memset(cornerRows, 0, 256);
    cornerRows[0].w = 1.0f;
    cornerRows[0].z = viewDir.z;
    cornerRows[0].x = -viewDir.x;
    cornerRows[0].y = -viewDir.y;
    cornerRows[1].x = viewDir.x;
    cornerRows[1].y = -viewDir.y;
    cornerRows[1].z = viewDir.z;
    cornerRows[1].w = 1.0f;
    ((RowUnion *)&cornerRows[2])->raw = ((RowUnion *)&cornerRows[1])->raw;
    cornerRows[3].x = viewDir.x;
    cornerRows[3].y = viewDir.y;
    cornerRows[3].z = viewDir.z;
    cornerRows[3].w = 1.0f;
    ((RowUnion *)&cornerRows[4])->raw = ((RowUnion *)&cornerRows[3])->raw;
    cornerRows[5].x = -viewDir.x;
    cornerRows[5].y = viewDir.y;
    cornerRows[5].z = viewDir.z;
    cornerRows[5].w = 1.0f;
    ((RowUnion *)&cornerRows[6])->raw = ((RowUnion *)&cornerRows[5])->raw;
    ((RowUnion *)&cornerRows[7])->raw = ((RowUnion *)&cornerRows[0])->raw;
    cornerRows[14].w = 1.0f;
    ((RowUnion *)&cornerRows[12])->raw = ((RowUnion *)&cornerRows[14])->raw;
    ((RowUnion *)&cornerRows[10])->raw = ((RowUnion *)&cornerRows[12])->raw;
    ((RowUnion *)&cornerRows[8])->raw = ((RowUnion *)&cornerRows[10])->raw;
    ((RowUnion *)&cornerRows[9])->raw = ((RowUnion *)&cornerRows[0])->raw;
    cornerRows[11] = cornerRows[2];
    *cornerRowsOut = cornerRows;
    ((RowUnion *)&cornerRows[13])->raw = ((RowUnion *)&cornerRows[4])->raw;
    ((RowUnion *)&cornerRows[15])->raw = ((RowUnion *)&cornerRows[6])->raw;
    *cornerCountOut = 16;
}

double dpmul(double lhs, double rhs);
float dptofp(double value);

/* Builds the view direction of a 4:3 viewport: x = 4/3, y = 1, z = -1 / tan(scale * 0.5), then normalizes it. */
void x3_cameraViewportDirection(Vector4 *viewDir, f32 scale) {
    viewDir->x = 1.33333333f;
    viewDir->y = 1.0f;
    viewDir->z = -1.0f / tanf(dptofp(dpmul(scale, 0.5)));
    x3_xglVectorNormal(viewDir, viewDir);
}

extern const char x3_gEffcamNameLook[];
extern const char x3_gEffcamNameLookAct[];
extern const char x3_gEffcamNameAngXY[];
extern const char x3_gEffcamNameAngZ[];
extern const char x3_gEffcamNamePosCircle[];
extern const char x3_gEffcamNamePers[];
extern char x3_gEffcamNamePos[4];

char x3_gEffcamNamePos[4] = "Pos";

EffcamNative x3_gEffcamNativeTable[] = {
    {x3_gEffcamNameLook, x3_effcamNativeLook, 5},   {x3_gEffcamNameLookAct, x3_effcamNativeLookAct, 3},
    {x3_gEffcamNameAngXY, x3_effcamNativeAngXY, 4}, {x3_gEffcamNameAngZ, x3_effcamNativeAngZ, 3},
    {x3_gEffcamNamePos, x3_effcamNativePos, 5},     {x3_gEffcamNamePosCircle, x3_effcamNativePosCircle, 5},
    {x3_gEffcamNamePers, x3_effcamNativePers, 3},   {0, 0, 0},
};

unsigned char x3_gCameraCornerTables[256] = {0};

/* .sbss, autobss: the uninitialized data of this file, in address order. */
static f32 gCameraSmoothedDistance;
