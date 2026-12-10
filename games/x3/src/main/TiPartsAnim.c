#include "common.h"
#include "shared.h"
#include "main/TiMRPackage.h"

void x3_assertFailed(const char *message, const char *file, int line);
/* kept: the definition is src/main/TiXacAnimCurve.c:773 (returns u8 *); the void return keeps the call's v0 free (a
 * pointer result changes xrgPartsAdvance's registers, NOTSTRICT). */

float x3_XrgInnerVector(Vector4 *first, Vector4 *second);
void x3_XrgOuterVector(Vector4 *destination, Vector4 *first, Vector4 *second);
/* Row-major 4x4 float matrix. */
void x3_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurMulTranslate(f32 *translate);
void x3_xglCurMulRotateX(f32 angle);
void x3_xglCurMulRotateY(f32 angle);
void x3_xglCurMulRotateZ(f32 angle);
void x3_xglCurMulScaleXYZ(f32 *scale);
void x3_tiVu0LoadIdentityMatrix(void);
void x3_tiVu0CurMatrixMulShear(f32 *vec);

const char x3_gTiPartsAnimPamDataAssertText[16] = "pPack->pPamData";
const char x3_gTiPartsAnimSourceFileName[24] = "TiPartsAnim.euc.c";
const char x3_gTiPartsAnimNotFoundFormat[32] = "not found parts anim id %d\n";

typedef int s32;

#include "quadword.h"
#include "main/TiXacAnimCurve.h"

/* Parts state returned by xrgPartsFindState: flagBits at 0, a float at 4 and a float at 8 (set by XrgPartsSetTime and
 * XrgPartsSetWeight). */
typedef struct XrgPartsState {
    s32 flagBits;
    f32 time;
    f32 weight;
} XrgPartsState;

XrgPartsState *x3_xrgPartsFindState(s32 partId, TiMRPackage *pack);
s32 x3_xrgPartsBuildMatrix(Matrix4 matrix, u8 **ppJointHeader, f32 curveParam);

/* Advances every parts record of the package by its weight and wraps or restarts its time, and rebuilds the joint
 * matrix of each record whose matrix is not yet set (bit 0 of its [3][3] word clear). */
void x3_xrgPartsAdvance(Matrix4 *matrices, TiMRPackage *pPack) {
    /* One curve sample per record: 0..2 translate, 3..5 rotate X/Y/Z, 6..8 pivot, 9..11 translate, 12..14 scale,
     * 15..17 pivot B, 18..20 translate, 21..23 vector multiply. */
    f32 jointValues[24];
    f32 negatedOffset[3];
    u8 *curveCursor;
    u8 **curveCursorRef;
    u8 *recordHead;
    u8 *endTimeSlot;
    f32 *startTimeSlot;
    Matrix4 *jointMatrix;
    s32 animPartIndex;
    s32 recordId;

    if (pPack->pamData == 0) {
        x3_assertFailed(x3_gTiPartsAnimPamDataAssertText, x3_gTiPartsAnimSourceFileName, 122);
    }
    recordHead = pPack->pamData->curves;
    startTimeSlot = (f32 *)(pPack->pamData->curves + 4);
    endTimeSlot = pPack->pamData->curves + 8;
    for (animPartIndex = 0; animPartIndex < pPack->pamData->animPartCount; animPartIndex++) {
        recordId = *(s32 *)recordHead;
        jointMatrix = matrices + recordId;
        curveCursor = endTimeSlot + 4;
        curveCursorRef = &curveCursor;
        x3_xacReadJointCurves24(jointValues, curveCursorRef, pPack->partsStates[animPartIndex].time);
        /* The rebuild runs while bit 0 of the [3][3] word is clear (meaning of the bit not proven). */
        if ((*(s32 *)&(*jointMatrix)[3][3] & 1) == 0) {
            x3_tiVu0LoadIdentityMatrix();
            if (jointValues[0] != 0.0f || jointValues[1] != 0.0f || jointValues[2] != 0.0f) {
                x3_xglCurMulTranslate(jointValues);
            }
            x3_xglCurMulTranslate(&jointValues[9]);
            if (jointValues[6] != 0.0f || jointValues[7] != 0.0f || jointValues[8] != 0.0f) {
                /* kept: the negated pivot is stored here although this branch never reads it; dropping the stores
                 * changes the code. */
                negatedOffset[0] = -jointValues[6];
                negatedOffset[1] = -jointValues[7];
                negatedOffset[2] = -jointValues[8];
                x3_xglCurMulTranslate(&jointValues[6]);
                if (jointValues[5] != 0.0f) {
                    x3_xglCurMulRotateZ(jointValues[5]);
                }
                if (jointValues[4] != 0.0f) {
                    x3_xglCurMulRotateY(jointValues[4]);
                }
                if (jointValues[3] != 0.0f) {
                    x3_xglCurMulRotateX(jointValues[3]);
                }
            } else {
                if (jointValues[5] != 0.0f) {
                    x3_xglCurMulRotateZ(jointValues[5]);
                }
                if (jointValues[4] != 0.0f) {
                    x3_xglCurMulRotateY(jointValues[4]);
                }
                if (jointValues[3] != 0.0f) {
                    x3_xglCurMulRotateX(jointValues[3]);
                }
            }
            x3_xglCurMulTranslate(&jointValues[18]);
            if (jointValues[15] != 0.0f || jointValues[16] != 0.0f || jointValues[17] != 0.0f) {
                negatedOffset[0] = -jointValues[15];
                negatedOffset[1] = -jointValues[16];
                negatedOffset[2] = -jointValues[17];
                x3_xglCurMulTranslate(&jointValues[15]);
                if (jointValues[21] + jointValues[22] + jointValues[23] != 0.0f) {
                    x3_tiVu0CurMatrixMulShear(&jointValues[21]);
                }
                if (jointValues[14] != 1.0f || jointValues[13] != 1.0f || jointValues[12] != 1.0f) {
                    x3_xglCurMulScaleXYZ(&jointValues[12]);
                }
                x3_xglCurMulTranslate(negatedOffset);
            } else {
                if (jointValues[21] + jointValues[22] + jointValues[23] != 0.0f) {
                    x3_tiVu0CurMatrixMulShear(&jointValues[21]);
                }
                if (jointValues[14] != 1.0f || jointValues[13] != 1.0f || jointValues[12] != 1.0f) {
                    x3_xglCurMulScaleXYZ(&jointValues[12]);
                }
            }
            x3_xglCurMatrixGet(*jointMatrix);
        }
        pPack->partsStates[animPartIndex].time =
            pPack->partsStates[animPartIndex].time + pPack->partsStates[animPartIndex].weight;
        if (pPack->partsStates[animPartIndex].flagBits & 1) {
            if (*(f32 *)endTimeSlot <= pPack->partsStates[animPartIndex].time) {
                pPack->partsStates[animPartIndex].time = *(f32 *)endTimeSlot;
            }
        } else {
            if (*(f32 *)endTimeSlot <= pPack->partsStates[animPartIndex].time) {
                pPack->partsStates[animPartIndex].time = *startTimeSlot;
            }
        }
        recordHead = curveCursor;
        startTimeSlot = (f32 *)(curveCursor + 4);
        endTimeSlot = curveCursor + 8;
    }
}

/* PORT: evaluates every animated parts record of pPack into matrices[0..matrixCount-1] at sub-frame
 * fraction r in (0, 1) between fromTimes and logicTimes without modifying pPack->partsStates. */
void x3_xrgPartsEvalShown(Matrix4 *matrices, s32 matrixCount, const TiMRPackage *pPack, const f32 *fromTimes,
                          const f32 *logicTimes, const f32 *weights, f32 r) {
    u8 *recordHead;
    f32 *startTimeSlot;
    u8 *endTimeSlot;
    u8 *curveCursor;
    s32 animPartIndex;
    s32 recordId;
    f32 startTime;
    f32 endTime;
    f32 from;
    f32 to;
    f32 weight;
    f32 t;

    if (matrices == 0 || matrixCount <= 0 || pPack == 0 || pPack->pamData == 0) {
        return;
    }
    recordHead = pPack->pamData->curves;
    startTimeSlot = (f32 *)(pPack->pamData->curves + 4);
    endTimeSlot = pPack->pamData->curves + 8;
    for (animPartIndex = 0; animPartIndex < pPack->pamData->animPartCount; animPartIndex++) {
        recordId = *(s32 *)recordHead;
        startTime = *startTimeSlot;
        endTime = *(f32 *)endTimeSlot;
        curveCursor = endTimeSlot + 4;
        from = fromTimes[animPartIndex];
        to = logicTimes[animPartIndex];
        weight = weights[animPartIndex];
        if (weight == 0.0f || from == to) {
            t = to;
        } else if ((weight > 0.0f && to < from) || (weight < 0.0f && to > from)) {
            /* Wrapped around the loop boundary: continue from 'from' along weight * r. */
            t = from + weight * r;
            if (endTime > startTime) {
                if (t >= endTime) {
                    t = startTime + (t - endTime);
                } else if (t < startTime) {
                    t = endTime - (startTime - t);
                }
                if (t < startTime) {
                    t = startTime;
                } else if (t > endTime) {
                    t = endTime;
                }
            } else {
                t = to;
            }
        } else {
            f32 diff = to - from;
            f32 stepErr = diff - weight;
            if (stepErr < 0.0f) {
                stepErr = -stepErr;
            }
            if (stepErr > (weight < 0.0f ? -weight : weight) + 1.0f) {
                /* Discontinuous seek (e.g. XrgPartsSetTime): hold logic frame time. */
                t = to;
            } else {
                t = from + diff * r;
            }
        }
        if (recordId >= 0 && recordId < matrixCount) {
            x3_xrgPartsBuildMatrix(matrices[recordId], &curveCursor, t);
        } else {
            f32 skipValues[24];
            x3_xacReadJointCurves24(skipValues, &curveCursor, t);
        }
        recordHead = curveCursor;
        startTimeSlot = (f32 *)(curveCursor + 4);
        endTimeSlot = curveCursor + 8;
    }
}

/* Returns the parts state of the record whose id is partId (the first argument), or 0 after printing "not found" when
 * no record has that id. */
XrgPartsState *x3_xrgPartsFindState(s32 partId, TiMRPackage *pack) {
    f32 jointValues[24];
    u8 *curveCursor;
    u8 *recordHead;
    u8 *endTimeSlot;
    s32 animPartIndex;

    if (pack->pamData == 0) {
        x3_assertFailed(x3_gTiPartsAnimPamDataAssertText, x3_gTiPartsAnimSourceFileName, 173);
    }
    recordHead = pack->pamData->curves;
    endTimeSlot = pack->pamData->curves + 8;
    for (animPartIndex = 0; animPartIndex < pack->pamData->animPartCount; animPartIndex++) {
        curveCursor = endTimeSlot + 4;
        if (partId == *(s32 *)recordHead) {
            return &pack->partsStates[animPartIndex];
        }
        x3_xacReadJointCurves24(jointValues, &curveCursor, 0.0f);
        recordHead = curveCursor;
        endTimeSlot = curveCursor + 8;
    }
    printf(x3_gTiPartsAnimNotFoundFormat, partId);
    return 0;
}

/* The setters below take the part id and the package, as xrgObjectParts.c passes them. The original code forwarded the
 * two argument registers to xrgPartsFindState without naming them. */
void x3_XrgPartsSetFlags(s32 partId, TiMRPackage *pack, s32 bitsToSet) {
    XrgPartsState *animPartsState;

    animPartsState = x3_xrgPartsFindState(partId, pack);
    if (animPartsState != 0) {
        animPartsState->flagBits |= bitsToSet;
    }
}

void x3_XrgPartsClearFlags(s32 partId, TiMRPackage *pack, s32 bitsToClear) {
    XrgPartsState *animPartsState;

    animPartsState = x3_xrgPartsFindState(partId, pack);
    if (animPartsState != 0) {
        animPartsState->flagBits &= ~bitsToClear;
    }
}

void x3_XrgPartsResetFlags(s32 partId, TiMRPackage *pack) {
    XrgPartsState *animPartsState;

    animPartsState = x3_xrgPartsFindState(partId, pack);
    if (animPartsState != 0) {
        animPartsState->flagBits = 0;
    }
}

void x3_XrgPartsSetWeight(s32 partId, TiMRPackage *pack, f32 newWeight) {
    XrgPartsState *animPartsState;

    animPartsState = x3_xrgPartsFindState(partId, pack);
    if (animPartsState != 0) {
        animPartsState->weight = newWeight;
    }
}

void x3_XrgPartsSetTime(s32 partId, TiMRPackage *pack, f32 newTime) {
    XrgPartsState *animPartsState;

    animPartsState = x3_xrgPartsFindState(partId, pack);
    if (animPartsState != 0) {
        animPartsState->time = newTime;
    }
}

/* Resets every parts state of the package: flags cleared, time set to the record's start time, weight 1. */
void x3_xrgPartsResetStates(TiMRPackage *pPack) {
    f32 jointValues[24];
    u8 *curveCursor;
    f32 *startTimeSlot;
    u8 *endTimeSlot;
    f32 startTime;
    s32 animPartIndex;

    if (pPack->pamData == 0) {
        x3_assertFailed(x3_gTiPartsAnimPamDataAssertText, x3_gTiPartsAnimSourceFileName, 280);
    }
    startTimeSlot = (f32 *)(pPack->pamData->curves + 4);
    endTimeSlot = pPack->pamData->curves + 8;
    for (animPartIndex = 0; animPartIndex < pPack->pamData->animPartCount; animPartIndex++) {
        pPack->partsStates[animPartIndex].flagBits = 0;
        startTime = *startTimeSlot;
        pPack->partsStates[animPartIndex].time = startTime;
        pPack->partsStates[animPartIndex].weight = 1.0f;
        curveCursor = endTimeSlot + 4;
        x3_xacReadJointCurves24(jointValues, &curveCursor, startTime);
        startTimeSlot = (f32 *)(curveCursor + 4);
        endTimeSlot = curveCursor + 8;
    }
}

/* Reads one curve sample and builds the joint matrix into matrix, returning 1; returns 0 without building when bit 0 of
 * the [3][3] word is already set. Same steps as the rebuild in xrgPartsAdvance. */
s32 x3_xrgPartsBuildMatrix(Matrix4 matrix, u8 **ppJointHeader, f32 curveParam) {
    f32 jointValues[24];
    f32 negatedOffset[3];

    x3_xacReadJointCurves24(jointValues, ppJointHeader, curveParam);
    if (*(s32 *)&matrix[3][3] & 1) {
        return 0;
    }
    x3_tiVu0LoadIdentityMatrix();
    if (jointValues[0] != 0.0f || jointValues[1] != 0.0f || jointValues[2] != 0.0f) {
        x3_xglCurMulTranslate(jointValues);
    }
    x3_xglCurMulTranslate(&jointValues[9]);
    if (jointValues[6] != 0.0f || jointValues[7] != 0.0f || jointValues[8] != 0.0f) {
        /* kept: the negated pivot is stored here although this branch never reads it; dropping the stores changes the
         * code. */
        negatedOffset[0] = -jointValues[6];
        negatedOffset[1] = -jointValues[7];
        negatedOffset[2] = -jointValues[8];
        x3_xglCurMulTranslate(&jointValues[6]);
        if (jointValues[5] != 0.0f) {
            x3_xglCurMulRotateZ(jointValues[5]);
        }
        if (jointValues[4] != 0.0f) {
            x3_xglCurMulRotateY(jointValues[4]);
        }
        if (jointValues[3] != 0.0f) {
            x3_xglCurMulRotateX(jointValues[3]);
        }
    } else {
        if (jointValues[5] != 0.0f) {
            x3_xglCurMulRotateZ(jointValues[5]);
        }
        if (jointValues[4] != 0.0f) {
            x3_xglCurMulRotateY(jointValues[4]);
        }
        if (jointValues[3] != 0.0f) {
            x3_xglCurMulRotateX(jointValues[3]);
        }
    }
    x3_xglCurMulTranslate(&jointValues[18]);
    if (jointValues[15] != 0.0f || jointValues[16] != 0.0f || jointValues[17] != 0.0f) {
        negatedOffset[0] = -jointValues[15];
        negatedOffset[1] = -jointValues[16];
        negatedOffset[2] = -jointValues[17];
        x3_xglCurMulTranslate(&jointValues[15]);
        if (jointValues[21] + jointValues[22] + jointValues[23] != 0.0f) {
            x3_tiVu0CurMatrixMulShear(&jointValues[21]);
        }
        if (jointValues[14] != 1.0f || jointValues[13] != 1.0f || jointValues[12] != 1.0f) {
            x3_xglCurMulScaleXYZ(&jointValues[12]);
        }
        x3_xglCurMulTranslate(negatedOffset);
    } else {
        if (jointValues[21] + jointValues[22] + jointValues[23] != 0.0f) {
            x3_tiVu0CurMatrixMulShear(&jointValues[21]);
        }
        if (jointValues[14] != 1.0f || jointValues[13] != 1.0f || jointValues[12] != 1.0f) {
            x3_xglCurMulScaleXYZ(&jointValues[12]);
        }
    }
    x3_xglCurMatrixGet(matrix);
    return 1;
}

void x3_XrgReadJointCurves(u8 **curveCursorRef) {
    f32 jointCurveValues[0x18];

    x3_xacReadJointCurves24(jointCurveValues, curveCursorRef, 0.0f);
}

/* Four-component scale: dst = src * scale (same body as XrgScaleVector in X1 ov12). */
void x3_XrgScaleVector(Vector4 *scaledVector, Vector4 *inputVector, float scale) {
    scaledVector->x = inputVector->x * scale;
    scaledVector->y = inputVector->y * scale;
    scaledVector->z = inputVector->z * scale;
    scaledVector->w = inputVector->w * scale;
}

/* Componentwise product of two vectors, all four components. */
void x3_XrgMultiplyVector(Vector4 *productVector, Vector4 *leftVector, Vector4 *rightVector) {
    productVector->x = leftVector->x * rightVector->x;
    productVector->y = leftVector->y * rightVector->y;
    productVector->z = leftVector->z * rightVector->z;
    productVector->w = leftVector->w * rightVector->w;
}

/* In-place accumulate: dst += src, all four components. */
void x3_XrgAccumulateVector(Vector4 *accumulator, Vector4 *addendVector) {
    accumulator->x += addendVector->x;
    accumulator->y += addendVector->y;
    accumulator->z += addendVector->z;
    accumulator->w += addendVector->w;
}

/* Scales a quaternion to unit length into destination; a zero length is replaced by 1e-8f before the division. */
void x3_XrgQuaternionNormalize(Vector4 *normalizedQuat, Vector4 *inputQuat) {
    f32 length;

    length = __builtin_sqrtf(inputQuat->x * inputQuat->x + inputQuat->y * inputQuat->y + inputQuat->z * inputQuat->z +
                             inputQuat->w * inputQuat->w);
    if (length == 0.0f) {
        length = 0.00000001f;
    }
    length = 1.0f / length;
    normalizedQuat->x = inputQuat->x * length;
    normalizedQuat->y = inputQuat->y * length;
    normalizedQuat->z = inputQuat->z * length;
    normalizedQuat->w = inputQuat->w * length;
}

/* Quaternion from Euler angles (x, y, z in radians), halved; the product of the three axis rotations, normalised in
 * place. */
void x3_XrgEulerToQuaternion(Vector4 *quaternion, Vector4 *euler) {
    Vector4 half_angle;
    Vector4 cosine;
    Vector4 sine;
    f32 cos_x_cos_z;
    f32 cos_x_sin_z;
    f32 sin_x_cos_z;
    f32 sin_x_sin_z;

    half_angle.y = euler->y / 2.0f;
    half_angle.x = euler->x / 2.0f;
    half_angle.z = euler->z / 2.0f;
    cosine.x = cosf(half_angle.x);
    cosine.y = cosf(half_angle.y);
    cosine.z = cosf(half_angle.z);
    sine.x = sinf(half_angle.x);
    sine.y = sinf(half_angle.y);
    sine.z = sinf(half_angle.z);
    cos_x_cos_z = cosine.x * cosine.z;
    cos_x_sin_z = cosine.x * sine.z;
    sin_x_cos_z = sine.x * cosine.z;
    sin_x_sin_z = sine.x * sine.z;
    quaternion->x = cosine.y * sin_x_cos_z - sine.y * cos_x_sin_z;
    quaternion->y = -(cosine.y * sin_x_sin_z - sine.y * cos_x_cos_z);
    quaternion->z = cosine.y * cos_x_sin_z - sine.y * sin_x_cos_z;
    quaternion->w = cosine.y * cos_x_cos_z - sine.y * sin_x_sin_z;
    x3_XrgQuaternionNormalize(quaternion, quaternion);
}

/* Euler angles (radians) of a quaternion, through its rotation matrix; X2 homolog XrgQuaternionToEuler (xrg_rand_int.c)
 * with the 1/cosine division and the zero guard. */
void x3_XrgQuaternionToEuler(Vector4 *euler, Vector4 *quaternion) {
    f32 matrix[3][3];
    Vector4 cosine;
    Vector4 sine;
    f32 inverseCosine;

    matrix[0][0] = 1.0f - 2.0f * quaternion->y * quaternion->y - 2.0f * quaternion->z * quaternion->z;
    matrix[1][0] = 2.0f * quaternion->x * quaternion->y + 2.0f * quaternion->w * quaternion->z;
    matrix[2][0] = 2.0f * quaternion->x * quaternion->z - 2.0f * quaternion->w * quaternion->y;
    sine.y = -matrix[2][0];
    matrix[2][1] = 2.0f * quaternion->y * quaternion->z + 2.0f * quaternion->w * quaternion->x;
    matrix[2][2] = 1.0f - 2.0f * quaternion->x * quaternion->x + 2.0f * quaternion->y * quaternion->y;
    cosine.y = zgs_console_sqrt(1.0f - sine.y * sine.y);
    euler->y = atan2f(sine.y, cosine.y);
    if (__builtin_fabsf(cosine.y) > 0.0f) {
        inverseCosine = zgs_console_div(1.0f, cosine.y);
        if (inverseCosine == 0.0f) {
            inverseCosine = 0.00001f;
        }
        sine.x = matrix[2][1] * inverseCosine;
        cosine.x = matrix[2][2] * inverseCosine;
        euler->x = atan2f(sine.x, cosine.x);
        sine.z = matrix[1][0] * inverseCosine;
        cosine.z = matrix[0][0] * inverseCosine;
        euler->z = atan2f(sine.z, cosine.z);
    } else {
        matrix[1][1] = 1.0f - 2.0f * quaternion->x * quaternion->x - 2.0f * quaternion->z * quaternion->z;
        matrix[1][2] = 2.0f * quaternion->y * quaternion->z - 2.0f * quaternion->w * quaternion->x;
        euler->x = atan2f(-matrix[1][2], matrix[1][1]);
        euler->z = atan2f(0.0f, 1.0f);
    }
}

/* Axis-angle from a quaternion: angle is twice acosf(w); the axis is xyz divided by sin(angle / 2), with a zero
 * sine clamped to 1e-6. */
void x3_XrgQuaternionToAxisAngle(Vector4 *axis_angle, Vector4 *quaternion) {
    f32 angle;
    f32 divisor;

    angle = 2.0f * zgs_console_acos(quaternion->w);
    divisor = sinf(angle * 0.5f);
    if (divisor == 0.0f) {
        divisor = 0.000001f;
    }
    axis_angle->x = quaternion->x / divisor;
    axis_angle->y = quaternion->y / divisor;
    axis_angle->z = quaternion->z / divisor;
    axis_angle->w = angle;
}

/* Quaternion from axis-angle: w = cos(angle / 2), xyz = axis * sin(angle / 2). */
void x3_XrgAxisAngleToQuaternion(Vector4 *quaternion, Vector4 *axis_angle) {
    f32 half_angle;
    f32 sin_half_angle;

    half_angle = axis_angle->w * 0.5f;
    quaternion->w = cosf(half_angle);
    sin_half_angle = sinf(half_angle);
    quaternion->x = axis_angle->x * sin_half_angle;
    quaternion->y = axis_angle->y * sin_half_angle;
    quaternion->z = axis_angle->z * sin_half_angle;
}

/* Dot product of the xyz parts of two vectors. */
float x3_XrgInnerVector(Vector4 *leftVector, Vector4 *rightVector) {
    return leftVector->x * rightVector->x + leftVector->y * rightVector->y + leftVector->z * rightVector->z;
}

/* Cross product of the xyz parts: crossVector = leftVector x rightVector. */
void x3_XrgOuterVector(Vector4 *crossVector, Vector4 *leftVector, Vector4 *rightVector) {
    crossVector->x = leftVector->y * rightVector->z - leftVector->z * rightVector->y;
    crossVector->y = leftVector->z * rightVector->x - leftVector->x * rightVector->z;
    crossVector->z = leftVector->x * rightVector->y - leftVector->y * rightVector->x;
}

/* Combines two quaternions: the xyz parts are the w-scaled operands plus their cross product, and w is
 * leftQuat.w * rightQuat.w minus the dot product of the xyz parts. The sums are formed before the first store. */
void x3_XrgQuaternionCombine(Vector4 *combinedQuat, Vector4 *leftQuat, Vector4 *rightQuat) {
    Vector4 scaledLeft;
    Vector4 scaledRight;
    Vector4 crossVector;
    Vector4 sumVector;
    f32 dot;

    scaledLeft = *leftQuat;
    x3_XrgScaleVector(&scaledLeft, &scaledLeft, leftQuat->w);
    scaledRight = *rightQuat;
    x3_XrgScaleVector(&scaledRight, &scaledRight, rightQuat->w);
    x3_XrgOuterVector(&crossVector, rightQuat, leftQuat);
    sumVector.x = scaledLeft.x + scaledRight.x + crossVector.x;
    sumVector.y = scaledLeft.y + scaledRight.y + crossVector.y;
    sumVector.z = scaledLeft.z + scaledRight.z + crossVector.z;
    sumVector.w = scaledLeft.w + scaledRight.w + crossVector.w;
    dot = x3_XrgInnerVector(leftQuat, rightQuat);
    {
        f32 w = leftQuat->w * rightQuat->w - dot;
        combinedQuat->x = sumVector.x;
        combinedQuat->y = sumVector.y;
        combinedQuat->z = sumVector.z;
        combinedQuat->w = w;
    }
}

/* Hamilton product of two quaternions into result; both operands are copied before the first store, since result may
 * alias one of them. */
void x3_XrgQuaternionMultiply(Vector4 *productQuat, Vector4 *leftQuat, Vector4 *rightQuat) {
    Vector4 leftCopy;
    Vector4 rightCopy;

    leftCopy = *leftQuat;
    rightCopy = *rightQuat;
    productQuat->x =
        leftCopy.w * rightCopy.x + leftCopy.x * rightCopy.w + leftCopy.y * rightCopy.z - leftCopy.z * rightCopy.y;
    productQuat->y =
        leftCopy.w * rightCopy.y - leftCopy.x * rightCopy.z + leftCopy.y * rightCopy.w + leftCopy.z * rightCopy.x;
    productQuat->z =
        leftCopy.w * rightCopy.z + leftCopy.x * rightCopy.y - leftCopy.y * rightCopy.x + leftCopy.z * rightCopy.w;
    productQuat->w =
        leftCopy.w * rightCopy.w - leftCopy.x * rightCopy.x - leftCopy.y * rightCopy.y - leftCopy.z * rightCopy.z;
}

void x3_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right);

/* Spherical interpolation from one quaternion toward another, by the angle between them, falling back to a copy of from
 * when they are nearly equal. */
void x3_XrgQuaternionSlerp(Vector4 *slerpedQuat, Vector4 *startQuat, Vector4 *endQuat, f32 blend) {
    f32 dot;
    f32 theta;
    f32 endWeight;
    f32 startWeight;
    f32 inv_sin;

    x3_xglVectorInner(&dot, startQuat, endQuat);
    x3_XrgQuaternionNormalize(startQuat, startQuat);
    x3_XrgQuaternionNormalize(endQuat, endQuat);
    if (dot > 0.99999f) {
        QuadwordCopy(slerpedQuat, startQuat);
        return;
    }
    if (dot < -0.2f) {
        dot = -dot;
        startQuat->x = -startQuat->x;
        startQuat->y = -startQuat->y;
        startQuat->z = -startQuat->z;
        startQuat->w = -startQuat->w;
    }
    theta = zgs_console_acos(dot);
    inv_sin = sinf(theta);
    endWeight = sinf(theta * blend);
    startWeight = sinf(theta * (1.0f - blend));
    inv_sin = zgs_console_div(1.0f, inv_sin);
    slerpedQuat->x = (startQuat->x * startWeight + endQuat->x * endWeight) * inv_sin;
    slerpedQuat->y = (startQuat->y * startWeight + endQuat->y * endWeight) * inv_sin;
    slerpedQuat->z = (startQuat->z * startWeight + endQuat->z * endWeight) * inv_sin;
    slerpedQuat->w = (startQuat->w * startWeight + endQuat->w * endWeight) * inv_sin;
    x3_XrgQuaternionNormalize(slerpedQuat, slerpedQuat);
}

/* Normalised linear interpolation: result = from + blend * (to - from) on all four components,
 * then renormalised by XrgQuaternionNormalize. */
void x3_XrgQuaternionLerpNormalized(Vector4 *lerpedQuat, Vector4 *startQuat, Vector4 *endQuat, f32 blend) {
    lerpedQuat->x = startQuat->x + blend * (endQuat->x - startQuat->x);
    lerpedQuat->y = startQuat->y + blend * (endQuat->y - startQuat->y);
    lerpedQuat->z = startQuat->z + blend * (endQuat->z - startQuat->z);
    lerpedQuat->w = startQuat->w + blend * (endQuat->w - startQuat->w);
    x3_XrgQuaternionNormalize(lerpedQuat, lerpedQuat);
}

/* Unit quaternion (x, y, z, w) to a row-major rotation matrix; the last column is zero except m[3][3] = 1. */
void x3_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion) {
    matrix[0][0] = 1.0f - 2.0f * (quaternion->y * quaternion->y + quaternion->z * quaternion->z);
    matrix[0][1] = 2.0f * (quaternion->x * quaternion->y + quaternion->w * quaternion->z);
    matrix[0][2] = 2.0f * (quaternion->x * quaternion->z - quaternion->w * quaternion->y);
    matrix[0][3] = 0.0f;
    matrix[1][0] = 2.0f * (quaternion->x * quaternion->y - quaternion->w * quaternion->z);
    matrix[1][1] = 1.0f - 2.0f * (quaternion->x * quaternion->x + quaternion->z * quaternion->z);
    matrix[1][2] = 2.0f * (quaternion->y * quaternion->z + quaternion->w * quaternion->x);
    matrix[1][3] = 0.0f;
    matrix[2][0] = 2.0f * (quaternion->x * quaternion->z + quaternion->w * quaternion->y);
    matrix[2][1] = 2.0f * (quaternion->y * quaternion->z - quaternion->w * quaternion->x);
    matrix[2][2] = 1.0f - 2.0f * (quaternion->x * quaternion->x + quaternion->y * quaternion->y);
    matrix[2][3] = 0.0f;
    matrix[3][0] = 0.0f;
    matrix[3][1] = 0.0f;
    matrix[3][2] = 0.0f;
    matrix[3][3] = 1.0f;
}
