#include "common.h"
#include "game_assert.h"
#include "shared.h"
#include "main/TiDynamicsColl.h"
#include "main/TiMRPackage.h"
#include "main/TiXacAnimCurve.h"
#include "main/TiMotionSolver.h"
void x3_xacEvalJointTransformCurves(f32 *jointValues, u8 *pJointHeader, f32 curveParam);

/* A byte offset read from a header (data-driven, not a field): the record starts at base + off bytes. */
#define BYTE_OFFSET(base, off) ((unsigned char *)(base) + (off))
/* The same record addressed as `type *`, so callers need no cast. */
#define BYTE_OFFSET_AS(type, base, off) ((type *)BYTE_OFFSET(base, off))
/* The 32-bit word of a bit set that holds bit `index` (the set is addressed by bytes). */
#define BIT_WORD(bits, nodeIndex) (*BYTE_OFFSET_AS(int, bits, ((nodeIndex) >> 5) << 2))

typedef struct TiMotionOffsetBlock {
    unsigned char jointBlockHead[0x30];
    int joint_header_offset;
} TiMotionOffsetBlock;

void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglCurSetRotateY(float angle);
float x3_xglAtan2Angle(float x, float y);
void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_xglMatrixInverse(Matrix4 *destination, Matrix4 *source);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);

/* Aims the place matrix at the target: solves the aim angles from the aim vector in place space, clamps and damps them,
 * then multiplies the rotation into destination. Returns early when the target is not aiming and has no rotation. */
void x3_tiMotionSolveAim(Matrix4 nodeMatrix, Matrix4 *placeMat, TiMRState *aimState, const float *aimRange) {
    Matrix4 placeInverse;
    Matrix4 placeMatrix;
    Vector4 aimLocal;
    float wrappedRotateX;
    /* kept: one shared scalar; a second float local changes the frame and the schedule */
    float aimValue;

    if (placeMat != 0) {
        if ((aimState->motionFlags & 0x10) != 0) {
            x3_xglMatrixMul(placeMatrix, *placeMat, nodeMatrix);
            x3_xglMatrixInverse(&placeInverse, &placeMatrix);
            x3_xglVectorMulMat(&aimLocal, placeInverse, &aimState->aimVector);
            if (aimRange[1] > aimRange[0]) {
                aimState->aimAngle = 1.5707964f - x3_xglAtan2Angle(aimLocal.x, aimLocal.z) + 6.2831855f;
                aimState->aimRotateX = 6.2831855f - x3_xglAtan2Angle(aimLocal.z, aimLocal.y);
                aimState->aimRotateZ = 0.0f;
                while (3.1415927f < aimState->aimAngle) {
                    aimState->aimAngle = aimState->aimAngle - 6.2831855f;
                }
                if (3.1415927f < aimState->aimRotateX) {
                    wrappedRotateX = aimState->aimRotateX;
                    do {
                        aimValue = wrappedRotateX - 6.2831855f;
                        wrappedRotateX = aimValue;
                    } while (3.1415927f < aimValue);
                    aimState->aimRotateX = aimValue;
                }
                if (aimState->aimAngle < -0.9f) {
                    aimState->aimAngle = -0.9f;
                }
                if (0.9f < aimState->aimAngle) {
                    aimState->aimAngle = 0.9f;
                }
                if (aimState->aimRotateX < -0.4f) {
                    aimState->aimRotateX = -0.4f;
                }
                if (0.4f < aimState->aimRotateX) {
                    aimState->aimRotateX = 0.4f;
                }
                aimState->aimAngle = (aimState->aimAngle - aimState->aimBounds[1]) * 0.15f + aimState->aimBounds[1];
                aimState->aimRotateX = (aimState->aimRotateX - aimState->aimBounds[0]) * 0.15f + aimState->aimBounds[0];
            } else {
                aimState->aimRotateZ = x3_xglAtan2Angle(aimLocal.x, aimLocal.y);
                aimState->aimAngle = 6.2831855f - x3_xglAtan2Angle(aimLocal.x, aimLocal.z);
                aimState->aimRotateX = 0.0f;
                while (3.1415927f < aimState->aimRotateZ) {
                    aimState->aimRotateZ = aimState->aimRotateZ - 6.2831855f;
                }
                while (3.1415927f < aimState->aimAngle) {
                    aimState->aimAngle = aimState->aimAngle - 6.2831855f;
                }
                if (aimState->aimRotateZ < -0.4f) {
                    aimState->aimRotateZ = -0.4f;
                }
                if (0.4f < aimState->aimRotateZ) {
                    aimState->aimRotateZ = 0.4f;
                }
                if (aimState->aimAngle < -0.9f) {
                    aimState->aimAngle = -0.9f;
                }
                if (0.9f < aimState->aimAngle) {
                    aimState->aimAngle = 0.9f;
                }
                aimState->aimAngle = (aimState->aimAngle - aimState->aimBounds[1]) * 0.15f + aimState->aimBounds[1];
                aimState->aimRotateZ = (aimState->aimRotateZ - aimState->aimBounds[2]) * 0.15f + aimState->aimBounds[2];
            }
        } else {
            aimValue = aimState->aimRotateX + aimState->aimAngle + aimState->aimRotateZ;
            if (aimValue == 0.0f) {
                return;
            }
            aimState->aimRotateX = aimState->aimRotateX * 0.8f;
            aimState->aimAngle = aimState->aimAngle * 0.8f;
            aimState->aimRotateZ = aimState->aimRotateZ * 0.8f;
        }
        x3_xglCurSetRotateY(aimState->aimAngle);
        if (aimRange[1] > aimRange[0]) {
            x3_xglCurMulRotateX(aimState->aimRotateX);
        } else {
            x3_xglCurMulRotateZ(aimState->aimRotateZ);
        }
        x3_xglCurMatrixGet(placeMatrix);
        x3_xglMatrixMul(nodeMatrix, nodeMatrix, placeMatrix);
    }
}

/* Resolves joint node `nodeIndex` to its record: locator nodes have no joint record; the joint table and the joint2
 * table follow. *tableFirstNode is -1 for the first table and the table's first index for the second; *jointRecord is
 * null when out of range. */
void x3_tiMotionFindJointRecord(TiMRPackage *pMRPack, int nodeIndex, TiHrcJoint **jointRecord, int *tableFirstNode) {
    TiHrcData *hrc;
    int locatorCount;
    unsigned int jointCount;

    hrc = pMRPack->hrcData;
    locatorCount = 2;
    if (hrc->flags & 0x8) {
        locatorCount = 1;
    }
    if (nodeIndex < 0 || nodeIndex < locatorCount) {
        *jointRecord = 0;
        return;
    }
    jointCount = hrc->jointCount;
    if ((unsigned int)nodeIndex < jointCount) {
        *tableFirstNode = -1;
        *jointRecord = &hrc->joints[nodeIndex - 2];
        return;
    }
    if ((unsigned int)nodeIndex < jointCount + hrc->joint2Count) {
        *jointRecord = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint2Offset) + (nodeIndex - jointCount);
        *tableFirstNode = jointCount;
        return;
    }
    *jointRecord = 0;
}

/* One transform: parent index, offset, rotation and scale. */
typedef struct TiMotionTransform {
    int parent;
    float translation[3];
    float rotation[3];
    float scale[3];
} TiMotionTransform;

void x3_tiVu0LoadIdentityMatrix(void);
void x3_xglCurMulTranslate(float *translation);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulScaleXYZ(const f32 scale[3]);
void x3_assertFailed(const char *message, const char *file, int line);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurMatrixMul(Matrix4 matrix);
TiHrcDynamics *x3_tiDynamicsNodeSolveStep(Matrix4 *localMat, TiMRPackage *pMRPack, TiHrcDynamics *record,
                                       TiSolverState *state);
void x3_tiDynamicsSolveCellPairs(TiMRPackage *pMRPack);
XacCurveKeyTable *x3_xacFindCurveKey(int *pFlag, XacCurveKeyTable *pTable, f32 curveParam);
extern const char x3_gTiMotionSolverFileName[];
extern const char x3_gTiMotionNullLocalMatMessage[];
extern const char x3_gTiMotionNullHrcDataMessage[];

/* Scale lookup for node `index` in the pMRPack table at +0xD0: locators, then joint tables, skip records and dynamics;
 * asserts "can not found parent scale" when the index is past the last node. */
float *x3_tiMotionFindParentScale(TiMRPackage *pMRPack, int scaleNodeIndex) {
    TiHrcData *hrc;
    TiHrcSkip *skipRecords;
    TiHrcDynamics *dynamics;
    TiCollEntry *collEntries;
    int collisionEntryCount;
    int dynamicsIndex;
    unsigned int skipEnd;
    int dynamicsSteps;
    int tableStart;
    unsigned int thirdJointEnd;
    unsigned int jointCount;

    hrc = pMRPack->hrcData;
    tableStart = 2;
    if (hrc->flags & 0x8) {
        tableStart = 1;
    }
    if (scaleNodeIndex < 0) {
        return 0;
    }
    if (scaleNodeIndex < tableStart) {
        return hrc->locators[scaleNodeIndex].scale;
    }
    if ((unsigned int)scaleNodeIndex < hrc->jointCount) {
        return hrc->joints[scaleNodeIndex - 2].scale;
    }
    jointCount = hrc->jointCount;
    tableStart = jointCount;
    if ((unsigned int)scaleNodeIndex < tableStart + hrc->joint2Count) {
        TiHrcJoint *secondJointTable = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint2Offset);
        return secondJointTable[scaleNodeIndex - tableStart].scale;
    } else {
        tableStart += hrc->joint2Count;
        thirdJointEnd = tableStart + hrc->joint3Count;
        if (scaleNodeIndex < thirdJointEnd) {
            TiHrcJoint *thirdJointTable = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint3Offset);
            return thirdJointTable[scaleNodeIndex - tableStart].scale;
        } else {
            tableStart = thirdJointEnd;
            skipEnd = tableStart + hrc->skipCount;
            if (scaleNodeIndex < skipEnd) {
                skipRecords = BYTE_OFFSET_AS(TiHrcSkip, hrc, hrc->skipOffset);
                return skipRecords[scaleNodeIndex - thirdJointEnd].scale;
            }
        }
    }
    tableStart = skipEnd;
    if ((unsigned int)scaleNodeIndex < tableStart + hrc->dynamicsCount) {
        skipEnd = tableStart + hrc->dynamicsCount;
        dynamicsIndex = scaleNodeIndex - tableStart;
        dynamics = BYTE_OFFSET_AS(TiHrcDynamics, hrc, hrc->dynamicsOffset);
        if (dynamicsIndex > 0) {
            dynamicsSteps = dynamicsIndex;
            do {
                collisionEntryCount = dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount;
                collEntries = dynamics->entries;
                dynamics = (TiHrcDynamics *)(collEntries + collisionEntryCount);
            } while (--dynamicsSteps != 0);
        }
        return dynamics->scale;
    }
    ASSERT(!"can not found parent scale", x3_gTiMotionSolverFileName, 204);
    return 0;
}

const char x3_gTiMotionSolverFileName[24] = "TiMotionSolver.euc.c";

const char x3_gTiMotionNullLocalMatMessage[24] = "pMRPack->pLocalMat";

const char x3_gTiMotionNullHrcDataMessage[24] = "pMRPack->pHrcData";

const char x3_gTiMotionGlobalMatMessage[24] = "pMRPack->pGlobalMat";

void x3_tiWordSetBits(unsigned int *bits, int count);
void x3_xglCurMulInvScaleXYZ(float *scale);
void x3_xacEvalTransLocator(float *animatedValues, TiHrcLocator *locator, unsigned char **ppCursor, float position);
void x3_xacEvalTransJoint(float *animatedValues, TiHrcJoint *joint, unsigned char **ppCursor, float position);
void x3_xacEvalTransDynamics(float *animatedValues, TiHrcDynamics *dynamics, unsigned char **ppCursor, float position);
unsigned char *x3_xacReadJointValueAndStart(float *sample, void *curveBlock, unsigned char **ppCursor, float position);

/* The curve block that tiMotionSampleCurve samples: its end time at +0x3C. */
typedef struct TiMotionCurveBlock {
    unsigned char curveBlockHead[0x3C];
    f32 endTime;
} TiMotionCurveBlock;

/* The sampled result written by tiMotionSampleCurve: the value at +0x4 and the duration (end minus start) at +0xC. */
typedef struct TiMotionCurveDest {
    f32 untouchedFirstWord;
    f32 sampledValue;
    f32 untouchedThirdWord;
    f32 duration;
} TiMotionCurveDest;

/* The start and value pair that xacReadJointValueAndStart fills. */
typedef struct TiMotionCurveSample {
    f32 sampledValue;
    f32 startTime;
} TiMotionCurveSample;

/* The curve tail of second-format animation data (inside the `tables` union of TiOffsetEntry): the curve count at
 * +0x28 and the curve offset at +0x48. */
typedef struct TiXacCurveRef {
    unsigned char entryHeader[0x10];
    union {
        struct {
            unsigned char jointTables[0x18];
            unsigned int curveCount;
            unsigned char dynamicsTables[0x1C];
            int curveOffset;
        } secondFormat;
    } tables;
} TiXacCurveRef;

/* The curve block of the hierarchy: present when the count at +0x60 is not zero, at the offset at +0x64. */
typedef struct TiHrcCurveRef {
    unsigned char hrcCountsAndTables[0x60];
    int curveCount;
    int curveOffset;
} TiHrcCurveRef;

/* The two sampled curves of the package at +0x110. */
typedef struct TiMRPackageCurves {
    unsigned char packageHead[0x110];
    TiMotionCurveDest curves[2];
} TiMRPackageCurves;

/* One static node of the hierarchy (0x40 bytes): its fixed transform. */
typedef struct TiHrcStatic {
    TiMotionTransform transform;
    unsigned char staticTail[0x18];
} TiHrcStatic;

/* A scale outside [0.999, 1.001) on any axis. */
#define TI_SCALE_NOT_UNIT(scale)                                                                                       \
    ((scale)[0] < 0.999f || (scale)[0] >= 1.001f || (scale)[1] < 0.999f || (scale)[1] >= 1.001f ||                     \
     (scale)[2] < 0.999f || (scale)[2] >= 1.001f)
/* Translation animatedValues[0..2], applied when any is not zero. */
#define TI_MUL_TRANSLATE(animatedValues)                                                                               \
    if ((animatedValues)[0] != 0.0f || (animatedValues)[1] != 0.0f || (animatedValues)[2] != 0.0f) {                   \
        x3_xglCurMulTranslate(animatedValues);                                                                            \
    }
/* Undo the parent's scale when the node asks for it (flag 2). */
#define TI_MUL_PARENT_INV_SCALE(pMRPack, node)                                                                         \
    if ((node)->flags & 2) {                                                                                           \
        float *parentScale = x3_tiMotionFindParentScale(pMRPack, (node)->parent);                                         \
        if (parentScale != 0 && (parentScale[0] != 1.0f || parentScale[1] != 1.0f || parentScale[2] != 1.0f)) {        \
            x3_xglCurMulInvScaleXYZ(parentScale);                                                                         \
        }                                                                                                              \
    }
/* Rotation Z, Y then X, each applied when it is not zero. */
#define TI_MUL_ROTATE(rotation)                                                                                        \
    if ((rotation)[2] != 0.0f) {                                                                                       \
        x3_xglCurMulRotateZ((rotation)[2]);                                                                               \
    }                                                                                                                  \
    if ((rotation)[1] != 0.0f) {                                                                                       \
        x3_xglCurMulRotateY((rotation)[1]);                                                                               \
    }                                                                                                                  \
    if ((rotation)[0] != 0.0f) {                                                                                       \
        x3_xglCurMulRotateX((rotation)[0]);                                                                               \
    }

/* Evaluates the locator into `matrix`. */
static inline void tiMotionSolveLocator(TiMRPackage *pMRPack, Matrix4 matrix, TiHrcLocator *locator,
                                        unsigned char **ppCursor) {
    float animatedValues[9];

    x3_xacEvalTransLocator(animatedValues, locator, ppCursor, pMRPack->bodyAnimBlend.position);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_PARENT_INV_SCALE(pMRPack, locator);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (TI_SCALE_NOT_UNIT(&animatedValues[6])) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    locator->scale[0] = animatedValues[6];
    locator->scale[1] = animatedValues[7];
    locator->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Evaluates one joint into `matrix`: the joint's orientation, then the animated rotation. */
static inline void tiMotionSolveJoint(TiMRPackage *pMRPack, Matrix4 matrix, TiHrcJoint *joint,
                                      unsigned char **ppCursor) {
    float animatedValues[9];

    x3_xacEvalTransJoint(animatedValues, joint, ppCursor, pMRPack->bodyAnimBlend.position);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_PARENT_INV_SCALE(pMRPack, joint);
    TI_MUL_ROTATE(joint->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (TI_SCALE_NOT_UNIT(&animatedValues[6])) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    joint->scale[0] = animatedValues[6];
    joint->scale[1] = animatedValues[7];
    joint->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Evaluates one dynamics node into `matrix`. */
static inline void tiMotionSolveDynamics(TiMRPackage *pMRPack, Matrix4 matrix, TiHrcDynamics *dynamics,
                                         unsigned char **ppCursor) {
    float animatedValues[9];

    x3_xacEvalTransDynamics(animatedValues, dynamics, ppCursor, pMRPack->bodyAnimBlend.position);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(dynamics->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    dynamics->scale[0] = animatedValues[6];
    dynamics->scale[1] = animatedValues[7];
    dynamics->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Identity, then offset, rotation Z/Y/X and scale, each applied only when it is not zero (or one for scale);
 * stores the result in `matrix`. */
static inline void tiMotionApplyTransform(Matrix4 matrix, TiMotionTransform *transform) {
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(transform->translation);
    TI_MUL_ROTATE(transform->rotation);
    if (transform->scale[0] != 1.0f || transform->scale[1] != 1.0f || transform->scale[2] != 1.0f) {
        x3_xglCurMulScaleXYZ(transform->scale);
    }
    x3_xglCurMatrixGet(matrix);
}

/* Samples one curve of the block at the package position: the value and the time left to the block's end. */
static inline void tiMotionSampleCurveAt(TiMRPackage *pMRPack, TiMotionCurveBlock *curveBlock, unsigned char **ppCursor,
                                         TiMotionCurveDest *sampledCurve) {
    TiMotionCurveSample sample;
    f32 curveParam;
    f32 duration;

    x3_xacReadJointValueAndStart(&sample.sampledValue, curveBlock, ppCursor, pMRPack->bodyAnimBlend.position);
    curveParam = sample.sampledValue;
    sampledCurve->sampledValue = curveParam;
    duration = curveBlock->endTime - sample.startTime;
    sampledCurve->duration = duration;
}

/* Evaluates the animation of every node of the hierarchy (one locator here) and stores its local matrix in
 * pMRPack->localMat, in node order: the locator, the joints, the second and third joint tables, the dynamics
 * nodes after the skip nodes, and the static nodes; then samples the two package curves. */
void x3_tiMotionSolveLocalMatrices(TiMRPackage *pMRPack) {
    unsigned char *cursor = 0;
    TiHrcData *hrc;
    TiHrcLocator *locators;
    TiHrcJoint *joints;
    TiHrcJoint *secondJoints;
    TiHrcJoint *thirdJoints;
    TiHrcDynamics *dynamics;
    TiHrcStatic *statics;
    TiMotionCurveBlock *curveBlock;
    TiOffsetEntry *anim;
    unsigned int transformIndex;
    unsigned int i;
    int collisionBytes;
    unsigned char *collisionEntries;
    TiMRPackageCurves *curveSlots;

    hrc = pMRPack->hrcData;
    locators = hrc->locators;
    joints = (TiHrcJoint *)&hrc->locators[1];
    secondJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint2Offset);
    thirdJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint3Offset);
    dynamics = BYTE_OFFSET_AS(TiHrcDynamics, hrc, hrc->dynamicsOffset);
    statics = BYTE_OFFSET_AS(TiHrcStatic, hrc, hrc->staticOffset);
    curveBlock = BYTE_OFFSET_AS(TiMotionCurveBlock, hrc, ((TiHrcCurveRef *)hrc)->curveOffset);
    anim = pMRPack->bodyAnimEntry;
    if (pMRPack->localMat == 0) {
        x3_assertFailed(x3_gTiMotionNullLocalMatMessage, x3_gTiMotionSolverFileName, 0x1F2);
    }
    if (pMRPack->hrcData == 0) {
        x3_assertFailed(x3_gTiMotionNullHrcDataMessage, x3_gTiMotionSolverFileName, 0x1F3);
    }

    transformIndex = 0;
    if (anim != 0) {
        cursor = BYTE_OFFSET(anim, anim->tables.second.jointOffset);
    } else {
        cursor = 0;
    }
    for (i = 0; i < 1; i++, transformIndex++) {
        tiMotionSolveLocator(pMRPack, pMRPack->localMat[transformIndex], &locators[i], &cursor);
    }
    pMRPack->localMat[1][3][0] *= pMRPack->scale[0];
    pMRPack->localMat[1][3][1] *= pMRPack->scale[1];
    pMRPack->localMat[1][3][2] *= pMRPack->scale[2];

    for (i = 0; i < pMRPack->hrcData->jointCount - 1; i++, transformIndex++) {
        if (cursor != 0 && i >= anim->tables.second.jointCount - 1) {
            cursor = 0;
        }
        tiMotionSolveJoint(pMRPack, pMRPack->localMat[transformIndex], &joints[i], &cursor);
    }

    if (anim != 0) {
        cursor = BYTE_OFFSET(anim, anim->tables.second.joint2Offset);
    } else {
        cursor = 0;
    }
    for (i = 0; i < pMRPack->hrcData->joint2Count; i++, transformIndex++) {
        if (cursor != 0 && i >= anim->tables.second.joint2Count) {
            cursor = 0;
        }
        tiMotionSolveJoint(pMRPack, pMRPack->localMat[transformIndex], &secondJoints[i], &cursor);
    }

    if (anim != 0) {
        cursor = BYTE_OFFSET(anim, anim->tables.second.joint3Offset);
    } else {
        cursor = 0;
    }
    for (i = 0; i < pMRPack->hrcData->joint3Count; i++, transformIndex++) {
        if (cursor != 0 && i >= anim->tables.second.joint3Count) {
            cursor = 0;
        }
        tiMotionSolveJoint(pMRPack, pMRPack->localMat[transformIndex], &thirdJoints[i], &cursor);
    }

    transformIndex += pMRPack->hrcData->skipCount;
    if (anim != 0) {
        cursor = BYTE_OFFSET(anim, anim->tables.second.dynamicsOffset);
    } else {
        cursor = 0;
    }
    for (i = 0; i < pMRPack->hrcData->dynamicsCount; i++) {
        collisionBytes = (dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount) * 16;
        if (cursor != 0 && i >= anim->tables.second.dynamicsCount) {
            cursor = 0;
        }
        tiMotionSolveDynamics(pMRPack, pMRPack->localMat[transformIndex], dynamics, &cursor);
        transformIndex++;
        collisionEntries = (unsigned char *)dynamics->entries;
        dynamics = (TiHrcDynamics *)(collisionEntries + collisionBytes);
    }

    if (pMRPack->hrcData->staticCount != 0) {
        for (i = 0; i < pMRPack->hrcData->staticCount; i++, transformIndex++) {
            tiMotionApplyTransform(pMRPack->localMat[transformIndex], &statics[i].transform);
        }
    }

    if (anim != 0) {
        if (((TiXacCurveRef *)anim)->tables.secondFormat.curveCount != 0 &&
            ((TiHrcCurveRef *)pMRPack->hrcData)->curveCount != 0 &&
            ((TiXacCurveRef *)anim)->tables.secondFormat.curveCount == 2) {
            cursor = BYTE_OFFSET(anim, ((TiXacCurveRef *)anim)->tables.secondFormat.curveOffset);
            i = 0;
            /* The curve slot is reached by stepping the package base one curve at a time. */
            curveSlots = (TiMRPackageCurves *)pMRPack;
            do {
                i++;
                tiMotionSampleCurveAt(pMRPack, curveBlock, &cursor, curveSlots->curves);
                curveSlots = (TiMRPackageCurves *)((TiMotionCurveDest *)curveSlots + 1);
            } while (i < ((TiXacCurveRef *)anim)->tables.secondFormat.curveCount);
        }
    } else {
        cursor = 0;
    }
}

void x3_xacEvalTransFace(float *animatedValues, TiHrcSkip *skip, unsigned char **cursor, float position);

/* Solves the face (skip) nodes: each skip record takes its value from the face animation, has its limits clamped and
 * its matrix stored in localMat after the joint tables. */
void x3_tiMotionSolveFaceNodes(TiMRPackage *pMRPack) {
    TiOffsetEntry *anim;
    TiHrcSkip *skipRecords;
    TiHrcSkip *skip;
    unsigned char *cursor = 0;
    unsigned char **ppCursor;
    unsigned int nodeIndex;
    unsigned int i;
    float animatedValues[9];
    Matrix4 *matrix;
    unsigned int matrixOffset;

    anim = pMRPack->faceAnimEntry;
    skipRecords = BYTE_OFFSET_AS(TiHrcSkip, pMRPack->hrcData, pMRPack->hrcData->skipOffset);
    if (pMRPack->localMat == 0) {
        x3_assertFailed(x3_gTiMotionNullLocalMatMessage, x3_gTiMotionSolverFileName, 593);
    }
    if (pMRPack->hrcData == 0) {
        x3_assertFailed(x3_gTiMotionNullHrcDataMessage, x3_gTiMotionSolverFileName, 594);
    }

    nodeIndex = pMRPack->hrcData->jointCount + pMRPack->hrcData->joint2Count + pMRPack->hrcData->joint3Count;
    if (anim != 0) {
        cursor = BYTE_OFFSET(anim, anim->tables.second.faceOffset);
    } else {
        cursor = 0;
    }
    if (pMRPack->hrcData->skipOffset != 0) {
        for (i = 0; i < pMRPack->hrcData->skipCount; i++, nodeIndex++) {
            ppCursor = &cursor;
            if (cursor != 0 && i >= anim->tables.second.skipCount) {
                cursor = 0;
            }
            /* kept: the unsigned byte offset of the 64-byte matrix decides the emitted addressing */
            matrixOffset = nodeIndex << 6;
            matrix = (Matrix4 *)(matrixOffset + (unsigned int)pMRPack->localMat);
            x3_xacEvalTransFace(animatedValues, &skipRecords[i], ppCursor, pMRPack->faceAnimBlend.position);
            x3_tiVu0LoadIdentityMatrix();
            skip = &skipRecords[i];
            if (skip->translationDefault[0] != 0.0f || skip->translationDefault[1] != 0.0f ||
                skip->translationDefault[2] != 0.0f) {
                x3_xglCurMulTranslate(animatedValues);
            }
            if (skip->flags & 0x2) {
                TI_MUL_PARENT_INV_SCALE(pMRPack, skip);
            }
            TI_MUL_ROTATE(skip->orient);
            TI_MUL_ROTATE(&animatedValues[3]);
            if (skip->limitFlags & 0x1) {
                if (animatedValues[3] < skip->limit[0]) {
                    animatedValues[3] = skip->limit[0];
                }
            }
            if (skip->limitFlags & 0x2) {
                if (skip->limit[1] < animatedValues[3]) {
                    animatedValues[3] = skip->limit[1];
                }
            }
            if (skip->limitFlags & 0x4) {
                if (animatedValues[4] < skip->limit[2]) {
                    animatedValues[4] = skip->limit[2];
                }
            }
            if (skip->limitFlags & 0x8) {
                if (skip->limit[3] < animatedValues[4]) {
                    animatedValues[4] = skip->limit[3];
                }
            }
            if (skip->limitFlags & 0x10) {
                if (animatedValues[5] < skip->limit[4]) {
                    animatedValues[5] = skip->limit[4];
                }
            }
            if (skip->limitFlags & 0x20) {
                if (skip->limit[5] < animatedValues[5]) {
                    animatedValues[5] = skip->limit[5];
                }
            }
            if (TI_SCALE_NOT_UNIT(animatedValues + 6)) {
                x3_tiWordSetBits(&pMRPack->faceAnimBlend.motionFlags, 32);
                x3_xglCurMulScaleXYZ(&animatedValues[6]);
            }
            skip->scale[0] = animatedValues[6];
            skip->scale[1] = animatedValues[7];
            skip->scale[2] = animatedValues[8];
            x3_xglCurMatrixGet(*matrix);
        }
    }
}

/* Solves the dynamics nodes of the package from dynamics on: each node takes its step, then its global matrix is the
 * parent's global matrix times its local matrix (identity for a root). Ends with the cell pairs. */
void x3_tiMotionChainDynamics(TiMRPackage *pMRPack, TiHrcDynamics *dynamics) {
    TiHrcData *hrc;
    unsigned int hierarchyNodeIndex;
    unsigned int dynamicsIndex;
    int parent;
    int leadingNodeCount;

    hrc = pMRPack->hrcData;
    leadingNodeCount = hrc->jointCount + hrc->skipCount;
    hierarchyNodeIndex = leadingNodeCount + (hrc->joint3Count + hrc->joint2Count);
    dynamicsIndex = 0;
    if (hrc->dynamicsCount != 0) {
        do {
            parent = dynamics->parent;
            dynamics = x3_tiDynamicsNodeSolveStep(&pMRPack->localMat[hierarchyNodeIndex], pMRPack, dynamics,
                                               &pMRPack->dynMat[dynamicsIndex]);
            if (parent >= 0) {
                x3_xglCurMatrixSet(pMRPack->globalMat[parent]);
            } else {
                x3_tiVu0LoadIdentityMatrix();
            }
            x3_xglCurMatrixMul(pMRPack->localMat[hierarchyNodeIndex]);
            x3_xglCurMatrixGet(pMRPack->globalMat[hierarchyNodeIndex]);
            hierarchyNodeIndex++;
            dynamicsIndex++;
        } while (dynamicsIndex < pMRPack->hrcData->dynamicsCount);
    }
    x3_tiDynamicsSolveCellPairs(pMRPack);
}

/* Solves the dynamics chain from firstDynamicsNode: each node's matrix and world position, then the parent joint's
 * matrix is recomputed from its record (tiMotionFindJointRecord resolves it); ends with the cell pairs. */
void x3_tiMotionSolveDynamicsChain(TiMRPackage *pMRPack, TiHrcDynamics *firstDynamicsNode) {
    TiHrcData *hrc;
    TiHrcDynamics *dynamics;
    TiHrcJoint *parentJoint;
    unsigned int dynamicsIndex;
    unsigned int hierarchyNodeIndex;
    int parent;
    int parentTableFirstNode;
    int leadingNodeCount;

    hrc = pMRPack->hrcData;
    leadingNodeCount = hrc->jointCount + hrc->skipCount;
    hierarchyNodeIndex = leadingNodeCount + (hrc->joint3Count + hrc->joint2Count);
    dynamics = firstDynamicsNode;
    dynamicsIndex = 0;
    if (hrc->dynamicsCount != 0) {
        do {
            parent = dynamics->parent;
            dynamics = x3_tiDynamicsNodeSolveStep(&pMRPack->localMat[hierarchyNodeIndex], pMRPack, dynamics,
                                               &pMRPack->dynMat[dynamicsIndex]);
            if (parent >= 0) {
                x3_xglCurMatrixSet(pMRPack->globalMat[parent]);
            } else {
                x3_tiVu0LoadIdentityMatrix();
            }
            x3_xglCurMatrixMul(pMRPack->localMat[hierarchyNodeIndex]);
            x3_xglCurMatrixGet(pMRPack->globalMat[hierarchyNodeIndex]);
            pMRPack->dynMat[dynamicsIndex].position.vector.x = pMRPack->globalMat[hierarchyNodeIndex][3][0];
            pMRPack->dynMat[dynamicsIndex].position.vector.y = pMRPack->globalMat[hierarchyNodeIndex][3][1];
            pMRPack->dynMat[dynamicsIndex].position.vector.z = pMRPack->globalMat[hierarchyNodeIndex][3][2];
            parentTableFirstNode = 0;
            parentJoint = 0;
            x3_tiMotionFindJointRecord(pMRPack, parent, &parentJoint, &parentTableFirstNode);
            if (parentJoint != 0) {
                if (parentJoint->parent >= 0) {
                    x3_xglCurMatrixSet(pMRPack->globalMat[parentJoint->parent]);
                } else {
                    x3_tiVu0LoadIdentityMatrix();
                }
                x3_xglCurMatrixMul(pMRPack->localMat[parent]);
                x3_xglCurMatrixGet(pMRPack->globalMat[parent]);
            }
            hierarchyNodeIndex++;
            dynamicsIndex++;
        } while (dynamicsIndex < pMRPack->hrcData->dynamicsCount);
    }
    x3_tiDynamicsSolveCellPairs(pMRPack);
}

TiHrcDynamics *x3_tiDynamicsNodeSolveNoStep(Matrix4 *localMat, TiMRPackage *pMRPack, TiHrcDynamics *record,
                                         TiSolverState *state);
TiHrcDynamics *x3_tiDynamicsNodeSolveNext(TiMRPackage *object, TiHrcDynamics *solveNode, TiSolverState *state);

/* Solves the dynamics chain twice: the node solver for every body, the cell pairs, then the chained world matrices
 * from the dynamics records (tiDynamicsNodeSolveNoStep), as tiMotionSolveDynamicsChain does. */
void x3_tiMotionSolveDynamicsWorld(TiMRPackage *pMRPack, TiHrcDynamics *firstDynamicsNode) {
    TiHrcData *hrc;
    TiHrcDynamics *dynamics;
    unsigned int dynamicsIndex;
    unsigned int hierarchyNodeIndex;
    int parent;
    int leadingNodeCount;

    hrc = pMRPack->hrcData;
    leadingNodeCount = hrc->jointCount + hrc->skipCount;
    hierarchyNodeIndex = leadingNodeCount + (hrc->joint3Count + hrc->joint2Count);
    dynamics = firstDynamicsNode;
    dynamicsIndex = 0;
    if (hrc->dynamicsCount != 0) {
        do {
            dynamics = x3_tiDynamicsNodeSolveNext(pMRPack, dynamics, pMRPack->dynMat + dynamicsIndex);
            dynamicsIndex++;
        } while (dynamicsIndex < pMRPack->hrcData->dynamicsCount);
    }
    x3_tiDynamicsSolveCellPairs(pMRPack);
    dynamics = firstDynamicsNode;
    dynamicsIndex = 0;
    if (pMRPack->hrcData->dynamicsCount != 0) {
        do {
            parent = dynamics->parent;
            dynamics = x3_tiDynamicsNodeSolveNoStep(&pMRPack->localMat[hierarchyNodeIndex], pMRPack, dynamics,
                                                 &pMRPack->dynMat[dynamicsIndex]);
            if (parent >= 0) {
                x3_xglCurMatrixSet(pMRPack->globalMat[parent]);
            } else {
                x3_tiVu0LoadIdentityMatrix();
            }
            x3_xglCurMatrixMul(pMRPack->localMat[hierarchyNodeIndex]);
            x3_xglCurMatrixGet(pMRPack->globalMat[hierarchyNodeIndex]);
            hierarchyNodeIndex++;
            dynamicsIndex++;
        } while (dynamicsIndex < pMRPack->hrcData->dynamicsCount);
    }
}

typedef int s32;

/* The solver bodies are 0x40 bytes each, so body i is pMRPack->dynMat + i. */
void x3_tiMotionSolveDynamicNodes(TiMRPackage *pMRPack, TiHrcDynamics *firstDynamicsNode) {
    s32 dynamicsCount;
    TiHrcDynamics *solveNode;
    u32 dynamicsIndex;

    solveNode = firstDynamicsNode;
    dynamicsIndex = 0;
    if (pMRPack->hrcData->dynamicsCount != 0) {
        do {
            solveNode = x3_tiDynamicsNodeSolveNext(pMRPack, solveNode, pMRPack->dynMat + dynamicsIndex);
            dynamicsIndex += 1;
            dynamicsCount = pMRPack->hrcData->dynamicsCount;
        } while (dynamicsIndex < dynamicsCount);
    }
    x3_tiDynamicsSolveCellPairs(pMRPack);
}


/* Lifts every global matrix's height by the difference of the two reference joints (globalMat 5 and 9) to their blended
 * copy heights; does nothing unless the body animation has its copy entries set. */
void x3_tiMotionApplyCopyHeight(TiMRPackage *pMRPack) {
    TiHrcData *hrc;
    float blendWeight;
    float heightA;
    float heightB;
    float groundOffset;
    unsigned int i;
    Matrix4 *matrix;

    if (pMRPack->bodyAnimEntry == 0) {
        return;
    }
    hrc = pMRPack->hrcData;
    /* kept: the int at +0x60 of TiHrcData has no proven role (no field name). */
    if (*(int *)hrc->unmodeled_60 == 0) {
        return;
    }
    if (pMRPack->bodyAnimEntry->tables.first.unmodeled_18 == 0) {
        return;
    }
    /* kept: the float at +0x12C of the package has no proven role (no field name). */
    if (pMRPack->copyCurveADuration == 0.0f && *(float *)&pMRPack->unmodeled_128[4] == 0.0f) {
        return;
    }
    if (pMRPack->bodyAnimBlend.motionFlags & 0x2) {
        blendWeight = (pMRPack->bodyAnimBlend.position - (float)pMRPack->bodyAnimBlend.rangeMin) /
                      pMRPack->bodyAnimBlend.channelValue;
        blendWeight = sinf(blendWeight * 3.1415927f * 0.5f);
        heightA = pMRPack->copyDst110 * (1.0f - blendWeight) + pMRPack->copySrc114 * blendWeight;
        heightB = pMRPack->copyDst120 * (1.0f - blendWeight) + pMRPack->copySrc124 * blendWeight;
        heightA -= pMRPack->globalMat[5][3][1];
        heightB -= pMRPack->globalMat[9][3][1];
    } else {
        heightA = pMRPack->copySrc114 - pMRPack->globalMat[5][3][1];
        heightB = pMRPack->copySrc124 - pMRPack->globalMat[9][3][1];
    }
    groundOffset = heightA;
    if (!(pMRPack->globalMat[5][3][1] < pMRPack->globalMat[9][3][1])) {
        groundOffset = heightB;
    }
    groundOffset = groundOffset + pMRPack->copyCurveADuration;
    for (i = 0; i < pMRPack->hrcData->transformCount; i++) {
        matrix = pMRPack->globalMat + i;
        (*matrix)[3][1] = (*matrix)[3][1] + groundOffset;
    }
}

typedef struct TiMotionNode {
    int parent;
    unsigned char unmodeled_04[0x48];
    float displacement[3];
    unsigned char unmodeled_58[0x8];
} TiMotionNode;

/* Adds delta to the node's displacement and to every ancestor's; parent indices are stored plus one, 0 ends the chain.
 */
void x3_tiMotionAddNodeOffset(TiMotionNode *motionNodes, int nodeIndex, const float *delta) {
    int parentIndex;

    do {
        motionNodes[nodeIndex].displacement[0] += delta[0];
        motionNodes[nodeIndex].displacement[1] += delta[1];
        motionNodes[nodeIndex].displacement[2] += delta[2];
        parentIndex = motionNodes[nodeIndex].parent;
        nodeIndex = parentIndex - 1;
    } while (parentIndex > 0);
}

/* When motion flag 0x200 is set, adds the root translation x and z to every dynamics body position, then clears the
 * flag. */
void x3_tiMotionApplyRootTranslation(TiMRPackage *pMRPack) {
    u32 i;

    if (pMRPack->bodyAnimBlend.motionFlags & 0x200) {
        i = 0;
        if (pMRPack->hrcData->dynamicsCount != 0) {
            do {
                pMRPack->dynMat[i].position.vector.x += pMRPack->globalMat[1][3][0];
                pMRPack->dynMat[i].position.vector.z += pMRPack->globalMat[1][3][2];
                i++;
            } while (i < pMRPack->hrcData->dynamicsCount);
        }
        pMRPack->bodyAnimBlend.motionFlags &= ~0x200;
    }
}

/* Multiplies a node's local matrix onto its parent's global matrix (identity for a root) into its global matrix. */
static inline void tiMotionChainNode(TiMRPackage *pMRPack, int parentIndex, unsigned int nodeIndex) {
    if (parentIndex >= 0) {
        x3_xglCurMatrixSet(pMRPack->globalMat[parentIndex]);
    } else {
        x3_tiVu0LoadIdentityMatrix();
    }
    x3_xglCurMatrixMul(pMRPack->localMat[nodeIndex]);
    x3_xglCurMatrixGet(pMRPack->globalMat[nodeIndex]);
}

void x3_tiMtnBlendUpdateGlobal(TiMRPackage *pMRPack);
void x3_tiDynamicsCollTransformVectors(TiMRPackage *pMRPack);
void x3_tiDynamicsCollBuildInverseMatrices(TiMRPackage *pMRPack);
void x3_tiDynamicsCollBuildWideInverseMatrices(TiMRPackage *pMRPack);

/* Chains every node's global matrix from its parent (locators, joints, joint2, joint3, skipRecords, statics), then runs
 * the blend, collision and dynamics passes; the dynamics chain runs stepCount times, and only its last pass is the full
 * chain. */
void x3_tiMotionSolveGlobalMatrices(TiMRPackage *pMRPack) {
    TiHrcData *hrc;
    TiHrcLocator *locators;
    TiHrcJoint *joints;
    TiHrcJoint *secondJoints;
    TiHrcJoint *thirdJoints;
    TiHrcSkip *skipRecords;
    TiHrcDynamics *dynamics;
    TiHrcStatic *statics;
    unsigned int nodeIndex;
    unsigned int i;
    unsigned int stepCount;
    unsigned int solvePass;

    hrc = pMRPack->hrcData;
    locators = hrc->locators;
    joints = (TiHrcJoint *)&hrc->locators[1];
    secondJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint2Offset);
    thirdJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint3Offset);
    skipRecords = BYTE_OFFSET_AS(TiHrcSkip, hrc, hrc->skipOffset);
    dynamics = BYTE_OFFSET_AS(TiHrcDynamics, hrc, hrc->dynamicsOffset);
    statics = BYTE_OFFSET_AS(TiHrcStatic, hrc, hrc->staticOffset);
    if (pMRPack->globalMat == 0) {
        x3_assertFailed(x3_gTiMotionGlobalMatMessage, x3_gTiMotionSolverFileName, 858);
    }
    if (pMRPack->hrcData == 0) {
        x3_assertFailed(x3_gTiMotionNullHrcDataMessage, x3_gTiMotionSolverFileName, 859);
    }

    for (nodeIndex = 0, i = 0; i < 1; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, locators[i].parent, nodeIndex);
    }
    nodeIndex = 1;
    for (i = 0; i < pMRPack->hrcData->jointCount - 1; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, joints[i].parent, nodeIndex);
        if (nodeIndex == pMRPack->targetNode) {
            x3_tiMotionSolveAim(pMRPack->globalMat[nodeIndex], *BYTE_OFFSET_AS(Matrix4 *, pMRPack, 0x100),
                             &pMRPack->bodyAnimBlend, joints[i].translationDefault);
        }
    }
    nodeIndex = pMRPack->hrcData->jointCount;
    for (i = 0; i < pMRPack->hrcData->joint2Count; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, secondJoints[i].parent, nodeIndex);
    }
    nodeIndex = pMRPack->hrcData->jointCount + pMRPack->hrcData->joint2Count;
    for (i = 0; i < pMRPack->hrcData->joint3Count; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, thirdJoints[i].parent, nodeIndex);
    }
    nodeIndex = pMRPack->hrcData->jointCount + pMRPack->hrcData->joint2Count + pMRPack->hrcData->joint3Count;
    for (i = 0; i < pMRPack->hrcData->skipCount; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, skipRecords[i].parent, nodeIndex);
    }
    nodeIndex = pMRPack->hrcData->jointCount + pMRPack->hrcData->joint2Count + pMRPack->hrcData->joint3Count +
                pMRPack->hrcData->skipCount;
    nodeIndex += pMRPack->hrcData->dynamicsCount;
    for (i = 0; i < pMRPack->hrcData->staticCount; i++, nodeIndex++) {
        tiMotionChainNode(pMRPack, statics[i].transform.parent, nodeIndex);
    }
    x3_tiMtnBlendUpdateGlobal(pMRPack);
    x3_tiDynamicsCollTransformVectors(pMRPack);
    x3_tiDynamicsCollBuildInverseMatrices(pMRPack);
    x3_tiDynamicsCollBuildWideInverseMatrices(pMRPack);
    if (!(pMRPack->bodyAnimBlend.motionFlags & 0x100)) {
        x3_tiMotionApplyRootTranslation(pMRPack);
        if (!(pMRPack->bodyAnimBlend.motionFlags & 0x100)) {
            stepCount = (unsigned int)pMRPack->solverPassCount;
            if ((int)stepCount >= 2) {
                solvePass = 0;
                while (solvePass < stepCount) {
                    if (solvePass != stepCount - 1) {
                        x3_tiMotionSolveDynamicsChain(pMRPack, dynamics);
                    } else {
                        x3_tiMotionChainDynamics(pMRPack, dynamics);
                    }
                    stepCount = (unsigned int)pMRPack->solverPassCount;
                    solvePass++;
                }
            } else {
                if (!(pMRPack->bodyAnimBlend.motionFlags & 0x100)) {
                    x3_tiMotionChainDynamics(pMRPack, dynamics);
                }
            }
        }
    }
    x3_tiMotionApplyCopyHeight(pMRPack);
}

/* Sets or clears part-mask bit visibilityIndex from its visibility table (a non-zero value clears the bit, so the part
 * is shown; a set bit hides it); the tables exist from version 1.4. */
void x3_tiMotionUpdateVisibility(TiMRPackage *pMRPack, unsigned char *visibilityBits) {
    TiOffsetEntry *bodyAnimEntry;
    XacCurveKeyTable *visibilityTable;
    int isVisible;
    int visibilityIndex;

    if (pMRPack == 0) {
        x3_assertFailed("pMRPack", x3_gTiMotionSolverFileName, 993);
    }
    if (visibilityBits == 0) {
        x3_assertFailed("pVisible", x3_gTiMotionSolverFileName, 994);
    }
    bodyAnimEntry = pMRPack->bodyAnimEntry;
    if (bodyAnimEntry == 0 || bodyAnimEntry->version < 1.4f) {
        return;
    }
    visibilityIndex = 0;
    visibilityTable = BYTE_OFFSET_AS(XacCurveKeyTable, bodyAnimEntry, bodyAnimEntry->tables.second.visibilityOffset);
    if (bodyAnimEntry->tables.second.visibilityCount != 0) {
        do {
            /* The next table follows the keys of this one. */
            visibilityTable = x3_xacFindCurveKey(&isVisible, visibilityTable, pMRPack->bodyAnimBlend.position);
            if (isVisible != 0) {
                BIT_WORD(visibilityBits, visibilityIndex) &= ~(1 << (visibilityIndex & 0x1F));
            } else {
                BIT_WORD(visibilityBits, visibilityIndex) |= 1 << (visibilityIndex & 0x1F);
            }
            visibilityIndex++;
            /* kept: the count is reloaded through pMRPack; reading it through anim changes the code. */
        } while (visibilityIndex < pMRPack->bodyAnimEntry->tables.second.visibilityCount);
    }
}

/* Thin wrapper: the joint header sits at block + block->joint_header_offset. */
void x3_tiMotionSampleJoint(float *jointValues, TiMotionOffsetBlock *jointBlock, float curveParam) {
    x3_xacEvalJointTransformCurves(jointValues, BYTE_OFFSET(jointBlock, jointBlock->joint_header_offset), curveParam);
}

/* Reads animatedValueCount animated values from the cursor: each word is a mode; mode 1 is one float that follows, mode
 * 0 writes -99999 (no value), and a mode of 2 or more reads the word at frameIndex in the table after the mode word. */
void x3_tiMotionReadAnimatedValues(float *animatedValues, unsigned char **ppCursor, int frameIndex,
                                int animatedValueCount) {
    int i;
    int valueMode;

    for (i = 0; i < animatedValueCount; i++, animatedValues++) {
        valueMode = *(int *)*ppCursor;
        *ppCursor += 4;
        if (valueMode != 1) {
            if ((unsigned)valueMode >= 2) {
                *animatedValues = *(float *)(*ppCursor + frameIndex * 4);
            } else {
                *animatedValues = -99999.0f;
                continue;
            }
        } else {
            *animatedValues = *(float *)*ppCursor;
        }
        *ppCursor += valueMode * 4;
    }
}

/* Evaluates one locator into `matrix`: its animatedValues, then translate, rotate Z/Y/X and scale. */
void x3_tiMotionSolveLocatorOutOfLine(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcLocator *locator,
                                   unsigned char **ppCursor) {
    float locatorValues[9];

    x3_tiMotionReadAnimatedValues(locatorValues, ppCursor, pMRPack->unmodeled_e8, 9);
    x3_tiVu0LoadIdentityMatrix();
    if (locatorValues[0] != 0.0f || locatorValues[1] != 0.0f || locatorValues[2] != 0.0f) {
        x3_xglCurMulTranslate(locatorValues);
    }
    if (locatorValues[5] != 0.0f) {
        x3_xglCurMulRotateZ(locatorValues[5]);
    }
    if (locatorValues[4] != 0.0f) {
        x3_xglCurMulRotateY(locatorValues[4]);
    }
    if (locatorValues[3] != 0.0f) {
        x3_xglCurMulRotateX(locatorValues[3]);
    }
    if (locatorValues[6] != 1.0f || locatorValues[7] != 1.0f || locatorValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&locatorValues[6]);
    }
    locator->scale[0] = locatorValues[6];
    locator->scale[1] = locatorValues[7];
    locator->scale[2] = locatorValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Solves a locator with no animation: its default translation, rotation and scale go into matrix. */
void x3_tiMotionSolveLocatorDefault(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcLocator *locator) {
    float locatorValues[9];

    locatorValues[0] = locator->translationDefault[0];
    locatorValues[1] = locator->translationDefault[1];
    locatorValues[2] = locator->translationDefault[2];
    locatorValues[3] = locator->rotationDefault[0];
    locatorValues[4] = locator->rotationDefault[1];
    locatorValues[5] = locator->rotationDefault[2];
    locatorValues[6] = locator->scaleDefault[0];
    locatorValues[7] = locator->scaleDefault[1];
    locatorValues[8] = locator->scaleDefault[2];
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(locatorValues);
    TI_MUL_ROTATE(&locatorValues[3]);
    if (locatorValues[6] != 1.0f || locatorValues[7] != 1.0f || locatorValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&locatorValues[6]);
    }
    locator->scale[0] = locatorValues[6];
    locator->scale[1] = locatorValues[7];
    locator->scale[2] = locatorValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Solves one joint from the animation cursor: its values, then translate, orient and animated rotation, and the scale.
 */
void x3_tiMotionSolveJointValues(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcJoint *joint, unsigned char **ppCursor) {
    float animatedValues[9];

    x3_tiMotionReadAnimatedValues(animatedValues, ppCursor, pMRPack->unmodeled_e8, 9);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(joint->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    joint->scale[0] = animatedValues[6];
    joint->scale[1] = animatedValues[7];
    joint->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Solves one joint without animation: its default translation, orient and rotation, then the scale. */
void x3_tiMotionSolveJointDefault(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcJoint *joint) {
    float animatedValues[9];

    animatedValues[0] = joint->translationDefault[0];
    animatedValues[1] = joint->translationDefault[1];
    animatedValues[2] = joint->translationDefault[2];
    animatedValues[3] = joint->rotationDefault[0];
    animatedValues[4] = joint->rotationDefault[1];
    animatedValues[5] = joint->rotationDefault[2];
    animatedValues[6] = joint->scaleDefault[0];
    animatedValues[7] = joint->scaleDefault[1];
    animatedValues[8] = joint->scaleDefault[2];
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(joint->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->bodyAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    joint->scale[0] = animatedValues[6];
    joint->scale[1] = animatedValues[7];
    joint->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Solves one face (skip) node without animation: its defaults, orient and scale; sets the face blend's scale flag. */
void x3_tiMotionSolveFaceDefault(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcSkip *skip) {
    float animatedValues[9];

    animatedValues[0] = skip->translationDefault[0];
    animatedValues[1] = skip->translationDefault[1];
    animatedValues[2] = skip->translationDefault[2];
    animatedValues[3] = skip->rotationDefault[0];
    animatedValues[4] = skip->rotationDefault[1];
    animatedValues[5] = skip->rotationDefault[2];
    animatedValues[6] = skip->scaleDefault[0];
    animatedValues[7] = skip->scaleDefault[1];
    animatedValues[8] = skip->scaleDefault[2];
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(skip->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->faceAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    skip->scale[0] = animatedValues[6];
    skip->scale[1] = animatedValues[7];
    skip->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Solves one dynamics node without animation: its default translation and rotation, weight 0, unit scale. */
void x3_tiMotionSolveDynamicsDefault(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcDynamics *dynamics) {
    float animatedValues[7];

    animatedValues[0] = dynamics->translationDefault.x;
    animatedValues[1] = dynamics->translationDefault.y;
    animatedValues[2] = dynamics->translationDefault.z;
    animatedValues[3] = dynamics->rotationDefault[0];
    animatedValues[4] = dynamics->rotationDefault[1];
    animatedValues[5] = dynamics->rotationDefault[2];
    animatedValues[6] = 0.0f;
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(dynamics->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    dynamics->weight = animatedValues[6];
    dynamics->scale[0] = 1.0f;
    dynamics->scale[1] = 1.0f;
    dynamics->scale[2] = 1.0f;
    x3_xglCurMatrixGet(matrix);
}

typedef struct TiXstElement {
    unsigned char unmodeled_00[0xC];
    unsigned int locatorCount;  /* +0xC */
    int locatorCursorOffset;    /* +0x10 */
    unsigned int dynamicsCount; /* +0x14 */
    int dynamicsCursorOffset;   /* +0x18 */
    unsigned char unmodeled_1C[0x1C];
    unsigned int joint2Count; /* +0x38 */
    int joint2CursorOffset;   /* +0x3C */
    unsigned int joint3Count; /* +0x40 */
    int joint3CursorOffset;   /* +0x44 */
    unsigned int skipCount;   /* +0x48 */
    int skipCursorOffset;     /* +0x4C */
    unsigned char unmodeled_50[0x30];
    unsigned char alternateCursorBlock[0x40]; /* +0x80 */
} TiXstElement;

/* Evaluates a face skip record from the cursor: translate and rotate, the values clamped to its limits, and the scale.
 */
static inline void tiMotionSolveSkipRecord(TiMRPackage *pMRPack, Matrix4 matrix, TiHrcSkip *skip,
                                           unsigned char **ppCursor) {
    float animatedValues[9];
    unsigned int limitFlags;

    x3_tiMotionReadAnimatedValues(animatedValues, ppCursor, pMRPack->unmodeled_e8, 9);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(skip->orient);
    limitFlags = skip->limitFlags;
    if (limitFlags & 0x1) {
        if (animatedValues[3] < skip->limit[0]) {
            animatedValues[3] = skip->limit[0];
        }
    }
    if (limitFlags & 0x2) {
        if (skip->limit[1] < animatedValues[3]) {
            animatedValues[3] = skip->limit[1];
        }
    }
    if (limitFlags & 0x4) {
        if (animatedValues[4] < skip->limit[2]) {
            animatedValues[4] = skip->limit[2];
        }
    }
    if (limitFlags & 0x8) {
        if (skip->limit[3] < animatedValues[4]) {
            animatedValues[4] = skip->limit[3];
        }
    }
    if (limitFlags & 0x10) {
        if (animatedValues[5] < skip->limit[4]) {
            animatedValues[5] = skip->limit[4];
        }
    }
    if (limitFlags & 0x20) {
        if (skip->limit[5] < animatedValues[5]) {
            animatedValues[5] = skip->limit[5];
        }
    }
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->faceAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    skip->scale[0] = animatedValues[6];
    skip->scale[1] = animatedValues[7];
    skip->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

#define TI_SET_UNIT_SCALE(scale)                                                                                       \
    do {                                                                                                               \
        (scale)[0] = 1.0f;                                                                                             \
        (scale)[1] = 1.0f;                                                                                             \
        (scale)[2] = 1.0f;                                                                                             \
    } while (0)

/* Evaluates a dynamics record from the cursor: translate and rotate, unit scale, and the weight (0 while flag 0x400 is
 * set). */
static inline void tiMotionSolveDynamicsRecord(TiMRPackage *pMRPack, Matrix4 matrix, TiHrcDynamics *dynamics,
                                               unsigned char **ppCursor) {
    float animatedValues[7];

    x3_tiMotionReadAnimatedValues(animatedValues, ppCursor, pMRPack->unmodeled_e8, 7);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(dynamics->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    TI_SET_UNIT_SCALE(dynamics->scale);
    if (pMRPack->bodyAnimBlend.motionFlags & 0x400) {
        dynamics->weight = 0.0f;
    } else {
        dynamics->weight = animatedValues[6];
    }
    x3_xglCurMatrixGet(matrix);
}

/* Solves the local matrices of every node from a pose record: when the record's counts match the package, each table is
 * read from its own cursor; otherwise its nodes take their defaults. A record without joint2 uses alternateCursorBlock.
 */
void x3_tiMotionSolvePoseRecord(TiMRPackage *pMRPack, TiXstElement *poseRecord) {
    TiHrcData *hrc;
    TiHrcLocator *locators;
    TiHrcJoint *joints;
    TiHrcJoint *secondJoints;
    TiHrcJoint *thirdJoints;
    TiHrcSkip *skips;
    TiHrcDynamics *dynamics;
    unsigned char *locatorCursor;
    unsigned char *secondJointCursor;
    unsigned char *thirdJointCursor;
    unsigned char *skipCursor;
    unsigned char *dynamicsCursor;
    unsigned char *alternateCursor;
    unsigned int nodeIndex;
    unsigned int i;
    unsigned int dynamicsBytes;
    unsigned char *poseEntries;
    unsigned char *alternateEntries;
    unsigned int alternateBytes;
    unsigned int collisionBytes;
    TiCollEntry *defaultCollEntries;

    hrc = pMRPack->hrcData;
    locators = hrc->locators;
    joints = (TiHrcJoint *)&hrc->locators[1];
    secondJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint2Offset);
    thirdJoints = BYTE_OFFSET_AS(TiHrcJoint, hrc, hrc->joint3Offset);
    dynamics = BYTE_OFFSET_AS(TiHrcDynamics, hrc, hrc->dynamicsOffset);
    skips = BYTE_OFFSET_AS(TiHrcSkip, hrc, hrc->skipOffset);
    if (pMRPack->localMat == 0) {
        x3_assertFailed(x3_gTiMotionNullLocalMatMessage, x3_gTiMotionSolverFileName, 1440);
    }
    if (pMRPack->hrcData == 0) {
        x3_assertFailed(x3_gTiMotionNullHrcDataMessage, x3_gTiMotionSolverFileName, 1441);
    }

    nodeIndex = 0;
    if (poseRecord->joint2Count != 0) {
        locatorCursor = BYTE_OFFSET(poseRecord, poseRecord->locatorCursorOffset);
        secondJointCursor = BYTE_OFFSET(poseRecord, poseRecord->joint2CursorOffset);
        thirdJointCursor = BYTE_OFFSET(poseRecord, poseRecord->joint3CursorOffset);
        skipCursor = BYTE_OFFSET(poseRecord, poseRecord->skipCursorOffset);
        dynamicsCursor = BYTE_OFFSET(poseRecord, poseRecord->dynamicsCursorOffset);

        if (poseRecord->locatorCount == pMRPack->hrcData->jointCount) {
            for (i = 0; i < 1; i++) {
                x3_tiMotionSolveLocatorOutOfLine(pMRPack->localMat[nodeIndex], pMRPack, &locators[i], &locatorCursor);
                nodeIndex++;
            }
            for (i = 0; i < poseRecord->locatorCount - 1; i++) {
                x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &joints[i], &locatorCursor);
                nodeIndex++;
            }
        } else {
            for (i = 0; i < 1; i++) {
                x3_tiMotionSolveLocatorDefault(pMRPack->localMat[nodeIndex], pMRPack, &locators[i]);
                nodeIndex++;
            }
            for (i = 0; i < pMRPack->hrcData->jointCount - 1; i++) {
                x3_tiMotionSolveJointDefault(pMRPack->localMat[nodeIndex], pMRPack, &joints[i]);
                nodeIndex++;
            }
        }

        if (poseRecord->joint2Count == pMRPack->hrcData->joint2Count) {
            for (i = 0; i < poseRecord->joint2Count; i++) {
                x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &secondJoints[i], &secondJointCursor);
                nodeIndex++;
            }
        } else {
            for (i = 0; i < pMRPack->hrcData->joint2Count; i++) {
                x3_tiMotionSolveJointDefault(pMRPack->localMat[nodeIndex], pMRPack, &secondJoints[i]);
                nodeIndex++;
            }
        }

        if (poseRecord->joint3Count == pMRPack->hrcData->joint3Count) {
            for (i = 0; i < poseRecord->joint3Count; i++) {
                x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &thirdJoints[i], &thirdJointCursor);
                nodeIndex++;
            }
        } else {
            for (i = 0; i < pMRPack->hrcData->joint3Count; i++) {
                x3_tiMotionSolveJointDefault(pMRPack->localMat[nodeIndex], pMRPack, &thirdJoints[i]);
                nodeIndex++;
            }
        }

        if (poseRecord->skipCount == pMRPack->hrcData->skipCount) {
            for (i = 0; i < poseRecord->skipCount; i++, nodeIndex++) {
                tiMotionSolveSkipRecord(pMRPack, pMRPack->localMat[nodeIndex], &skips[i], &skipCursor);
            }
        } else {
            for (i = 0; i < pMRPack->hrcData->skipCount; i++) {
                x3_tiMotionSolveFaceDefault(pMRPack->localMat[nodeIndex], pMRPack, &skips[i]);
                nodeIndex++;
            }
        }

        if (poseRecord->dynamicsCount == pMRPack->hrcData->dynamicsCount) {
            for (i = 0; i < poseRecord->dynamicsCount; i++) {
                dynamicsBytes = (dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount) * 16;
                tiMotionSolveDynamicsRecord(pMRPack, pMRPack->localMat[nodeIndex], dynamics, &dynamicsCursor);
                poseEntries = (unsigned char *)dynamics->entries;
                dynamics = (TiHrcDynamics *)(poseEntries + dynamicsBytes);
                nodeIndex++;
            }
        } else {
            for (i = 0; i < pMRPack->hrcData->dynamicsCount; i++) {
                collisionBytes = dynamics->sphereCount + dynamics->matrixCount;
                collisionBytes += dynamics->capsuleCount;
                collisionBytes *= 16;
                x3_tiMotionSolveDynamicsDefault(pMRPack->localMat[nodeIndex], pMRPack, dynamics);
                defaultCollEntries = dynamics->entries;
                dynamics = (TiHrcDynamics *)((unsigned char *)defaultCollEntries + collisionBytes);
                nodeIndex++;
            }
        }
    } else {
        alternateCursor = poseRecord->alternateCursorBlock;
        for (i = 0; i < 1; i++) {
            x3_tiMotionSolveLocatorOutOfLine(pMRPack->localMat[nodeIndex], pMRPack, &locators[i], &alternateCursor);
            nodeIndex++;
        }
        for (i = 0; i < pMRPack->hrcData->jointCount - 1; i++) {
            x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &joints[i], &alternateCursor);
            nodeIndex++;
        }
        for (i = 0; i < pMRPack->hrcData->joint2Count; i++) {
            x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &secondJoints[i], &alternateCursor);
            nodeIndex++;
        }
        for (i = 0; i < pMRPack->hrcData->joint3Count; i++) {
            x3_tiMotionSolveJointValues(pMRPack->localMat[nodeIndex], pMRPack, &thirdJoints[i], &alternateCursor);
            nodeIndex++;
        }
        if (pMRPack->hrcData->skipOffset != 0) {
            nodeIndex = pMRPack->hrcData->jointCount + pMRPack->hrcData->joint2Count + pMRPack->hrcData->joint3Count;
            for (i = 0; i < pMRPack->hrcData->skipCount; i++) {
                tiMotionSolveSkipRecord(pMRPack, pMRPack->localMat[nodeIndex], &skips[i], &alternateCursor);
                nodeIndex++;
            }
        }
        for (i = 0; i < pMRPack->hrcData->dynamicsCount; i++) {
            alternateBytes = (dynamics->sphereCount + dynamics->matrixCount + dynamics->capsuleCount) * 16;
            tiMotionSolveDynamicsRecord(pMRPack, pMRPack->localMat[nodeIndex], dynamics, &alternateCursor);
            alternateEntries = (unsigned char *)dynamics->entries;
            dynamics = (TiHrcDynamics *)(alternateEntries + alternateBytes);
            nodeIndex++;
        }
    }
}

/* Thin wrapper: solves a locator from the cursor. */
void x3_tiMotionSolveLocatorFromCursor(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcLocator *locator,
                                    unsigned char **ppCursor) {
    tiMotionSolveLocator(pMRPack, matrix, locator, ppCursor);
}

/* Thin wrapper: solves a joint from the cursor. */
void x3_tiMotionSolveJointFromCursor(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcJoint *joint, unsigned char **ppCursor) {
    tiMotionSolveJoint(pMRPack, matrix, joint, ppCursor);
}

/* Solves one face node from the face animation: translate, orient, rotation clamped to its limits, then the scale. */
void x3_tiMotionSolveFaceFromAnimation(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcSkip *skip, unsigned char **ppCursor) {
    float animatedValues[9];

    x3_xacEvalTransFace(animatedValues, skip, ppCursor, pMRPack->faceAnimBlend.position);
    x3_tiVu0LoadIdentityMatrix();
    if (skip->translationDefault[0] != 0.0f || skip->translationDefault[1] != 0.0f ||
        skip->translationDefault[2] != 0.0f) {
        x3_xglCurMulTranslate(animatedValues);
    }
    TI_MUL_PARENT_INV_SCALE(pMRPack, skip);
    TI_MUL_ROTATE(skip->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    if (skip->limitFlags & 0x1) {
        if (animatedValues[3] < skip->limit[0]) {
            animatedValues[3] = skip->limit[0];
        }
    }
    if (skip->limitFlags & 0x2) {
        if (skip->limit[1] < animatedValues[3]) {
            animatedValues[3] = skip->limit[1];
        }
    }
    if (skip->limitFlags & 0x4) {
        if (animatedValues[4] < skip->limit[2]) {
            animatedValues[4] = skip->limit[2];
        }
    }
    if (skip->limitFlags & 0x8) {
        if (skip->limit[3] < animatedValues[4]) {
            animatedValues[4] = skip->limit[3];
        }
    }
    if (skip->limitFlags & 0x10) {
        if (animatedValues[5] < skip->limit[4]) {
            animatedValues[5] = skip->limit[4];
        }
    }
    if (skip->limitFlags & 0x20) {
        if (skip->limit[5] < animatedValues[5]) {
            animatedValues[5] = skip->limit[5];
        }
    }
    if (TI_SCALE_NOT_UNIT(&animatedValues[6])) {
        x3_tiWordSetBits(&pMRPack->faceAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    skip->scale[0] = animatedValues[6];
    skip->scale[1] = animatedValues[7];
    skip->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* Out-of-line copy of tiMotionSolveDynamics. */
void x3_tiMotionSlotToMatrix(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcDynamics *dynamics, unsigned char **ppCursor) {
    tiMotionSolveDynamics(pMRPack, matrix, dynamics, ppCursor);
}

/* Identity, then offset, rotation Z/Y/X and scale, each applied only when it is not zero (or one for scale);
 * stores the result in `matrix`. */
void x3_tiMotionTransformToMatrix(Matrix4 matrix, TiMotionTransform *transform) {
    tiMotionApplyTransform(matrix, transform);
}

/* Samples one curve block into sampledCurve, reading its values from the cursor (tiMotionSampleCurveAt). */
void x3_tiMotionSampleCurve(TiMRPackage *pMRPack, TiMotionCurveBlock *curveBlock, unsigned char **ppCursor,
                         TiMotionCurveDest *sampledCurve) {
    tiMotionSampleCurveAt(pMRPack, curveBlock, ppCursor, sampledCurve);
}

/* Solves one face node from the animation values read by tiMotionReadAnimatedValues: the rotation is clamped to its
 * limits, then scaled. */
void x3_tiMotionSolveFaceValues(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcSkip *skip, unsigned char **ppCursor) {
    float animatedValues[9];

    x3_tiMotionReadAnimatedValues(animatedValues, ppCursor, pMRPack->unmodeled_e8, 9);
    x3_tiVu0LoadIdentityMatrix();
    if (animatedValues[0] != 0.0f || animatedValues[1] != 0.0f || animatedValues[2] != 0.0f) {
        x3_xglCurMulTranslate(animatedValues);
    }
    TI_MUL_ROTATE(skip->orient);
    if (skip->limitFlags & 0x1) {
        if (animatedValues[3] < skip->limit[0]) {
            animatedValues[3] = skip->limit[0];
        }
    }
    if (skip->limitFlags & 0x2) {
        if (skip->limit[1] < animatedValues[3]) {
            animatedValues[3] = skip->limit[1];
        }
    }
    if (skip->limitFlags & 0x4) {
        if (animatedValues[4] < skip->limit[2]) {
            animatedValues[4] = skip->limit[2];
        }
    }
    if (skip->limitFlags & 0x8) {
        if (skip->limit[3] < animatedValues[4]) {
            animatedValues[4] = skip->limit[3];
        }
    }
    if (skip->limitFlags & 0x10) {
        if (animatedValues[5] < skip->limit[4]) {
            animatedValues[5] = skip->limit[4];
        }
    }
    if (skip->limitFlags & 0x20) {
        if (skip->limit[5] < animatedValues[5]) {
            animatedValues[5] = skip->limit[5];
        }
    }
    TI_MUL_ROTATE(&animatedValues[3]);
    if (animatedValues[6] != 1.0f || animatedValues[7] != 1.0f || animatedValues[8] != 1.0f) {
        x3_tiWordSetBits(&pMRPack->faceAnimBlend.motionFlags, 32);
        x3_xglCurMulScaleXYZ(&animatedValues[6]);
    }
    skip->scale[0] = animatedValues[6];
    skip->scale[1] = animatedValues[7];
    skip->scale[2] = animatedValues[8];
    x3_xglCurMatrixGet(matrix);
}

/* kept: the union view reads the body flags word as int, which keeps its alias set (decides the store order). */
typedef union FlagWordView {
    int bits;
    float asFloat;
} FlagWordView;

/* Solves a dynamics node from the values read by tiMotionReadAnimatedValues: translate and rotate, unit scale, and the
 * weight (0 while flag 0x400 is set). */
void x3_tiMotionSolveDynamicsValues(Matrix4 matrix, TiMRPackage *pMRPack, TiHrcDynamics *dynamics,
                                 unsigned char **ppCursor) {
    float animatedValues[7];

    x3_tiMotionReadAnimatedValues(animatedValues, ppCursor, pMRPack->unmodeled_e8, 7);
    x3_tiVu0LoadIdentityMatrix();
    TI_MUL_TRANSLATE(animatedValues);
    TI_MUL_ROTATE(dynamics->orient);
    TI_MUL_ROTATE(&animatedValues[3]);
    dynamics->scale[0] = 1.0f;
    dynamics->scale[1] = 1.0f;
    dynamics->scale[2] = 1.0f;
    if (((FlagWordView *)&pMRPack->bodyAnimBlend.motionFlags)->bits & 0x400) {
        dynamics->weight = 0.0f;
    } else {
        dynamics->weight = animatedValues[6];
    }
    x3_xglCurMatrixGet(matrix);
}
