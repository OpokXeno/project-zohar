#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "main/TiDynamicsColl.h"
#include "main/TiMRPackage.h"
/* Address of a table at a byte offset read from the data at runtime (not a constant field). */
#define BYTE_OFFSET(base, offset) ((u8 *)(base) + (offset))
/* The hierarchy tables sit at byte offsets read from the hierarchy data; the record after a dynamics node
 * starts after its collision entries (sphereCount, then matrixCount, then capsuleCount). */
#define HRC_TABLE(hrcData, offsetField, type) ((type *)BYTE_OFFSET(hrcData, (hrcData)->offsetField))
/* The rotation limits of a dynamics node: a (lower, upper) pair per Euler axis, the pairs at +0xB0 of the node. */
typedef struct TiDynamicsLimitPair {
    float lower;
    float upper;
} TiDynamicsLimitPair;
#define DYNAMICS_LIMIT_PAIRS(node) ((TiDynamicsLimitPair *)((u8 *)(node) + 0xB0))
#define DYNAMICS_RECORD_NEXT(entries, record)                                                                          \
    ((TiHrcDynamics *)((entries) + ((record)->sphereCount + (record)->matrixCount + (record)->capsuleCount)))

typedef struct TiSolverState TiDynamicsOut;

void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglMatrixInverse(Matrix4 destination, Matrix4 source);
void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_tiMtnBlendLerpMatrix(Matrix4 dst, Matrix4 a, Matrix4 b, float t);
int x3_XrgQuaternionFromVectors(Vector4 *destination, const Vector4 *from, const Vector4 *to);
void x3_XrgQuaternionToEuler(Vector4 *euler, Vector4 *quaternion);
void x3_XrgEulerToQuaternion(Vector4 *quaternion, Vector4 *euler);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurMatrixMul(Matrix4 matrix);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_XrgQuaternionToMatrix(Matrix4 matrix, const Vector4 *quaternion);
void x3_tiDynamicsCollPushOutSphereList(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode, TiSolverState *solverBody);
void x3_tiDynamicsCollPushOutMatrixList(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode, TiSolverState *solverBody);
void x3_tiDynamicsCollPushOutCapsuleList(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode,
                                         TiSolverState *solverBody);
void x3_tiGlobalCollSolveBody(TiHrcDynamics *pNode, TiSolverState *context);
void x3_tiDynamicsCollClampHeightFloor(TiSolverState *solverBody);
void x3_tiDynamicsCollSolveSpherePair(TiSolverState *first, TiSolverState *second, TiMRPackage *world);
void x3_tiDynamicsCollSolveMatrixPair(TiSolverState *first, TiSolverState *second, TiMRPackage *world);
void x3_tiDynamicsCollSolveCapsulePair(TiSolverState *first, TiSolverState *second, TiMRPackage *world);
void x3_tiDynamicsNodeStep(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode, TiSolverState *solverBody);

/* TiSolverObject flag bit tested by tiDynamicsCollSolveNode: clamp the node scale. */
#define TI_OBJECT_FLAG_CLAMP_SCALE 0x80

typedef union {
    float matrixElement;
} FloatAlias;

/* A cell header of the link table: first node index and link count. */
typedef struct TiLinkCell {
    int firstNodeId;
    int linkedNodeCount;
    unsigned char unmodeled_08[0x8];
} TiLinkCell;

/* A link of the table: rest length and the node index of the other end. */
typedef struct TiDynamicsLink {
    float restLength;
    int otherNodeId;
    unsigned char unmodeled_08[0x8];
} TiDynamicsLink;

/* Subtracts the node bias (biasY) from the y accumulator of the solver body. */
void x3_tiDynamicsNodeSubtractBias(TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    solverBody->accumulator.vector.y -= dynamicsNode->biasY;
}

/* Integrates one solver body: adds the damped motion since its previous position to the accumulator, caps the
 * step at length 0.6 when it is longer, scales it by scale and damps the accumulator by 0.4. */
void x3_tiDynamicsNodeIntegrate(TiHrcDynamics *dynamicsNode, TiSolverState *solverBody, float scale) {
    AlignedVector4 velocity;
    TiVector3 *previousPosition = (TiVector3 *)solverBody;
    float lengthSquared;
    float velocityLength;

    solverBody->accumulator.vector.x += (solverBody->position.vector.x - previousPosition->x) * dynamicsNode->damping;
    solverBody->accumulator.vector.y += (solverBody->position.vector.y - previousPosition->y) * dynamicsNode->damping;
    solverBody->accumulator.vector.z += (solverBody->position.vector.z - previousPosition->z) * dynamicsNode->damping;
    previousPosition->x = solverBody->position.vector.x;
    previousPosition->y = solverBody->position.vector.y;
    previousPosition->z = solverBody->position.vector.z;

    QuadwordCopy(&velocity, &solverBody->accumulator.vector);
    /* kept: the same float holds the squared length, then 1/length (the reuse decides the emitted order). */
    lengthSquared = velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z;
    if (0.36f <= lengthSquared) {
        velocityLength = zgs_console_sqrt(lengthSquared);
        lengthSquared = zgs_console_div(1.0f, velocityLength);
        velocity.x = velocity.x * lengthSquared;
        velocity.y = velocity.y * lengthSquared;
        velocity.z = velocity.z * lengthSquared;
        velocity.x = velocity.x * 0.6f;
        velocity.y = velocity.y * 0.6f;
        velocity.z = velocity.z * 0.6f;
    }
    velocity.x = velocity.x * scale;
    velocity.y = velocity.y * scale;
    velocity.z = velocity.z * scale;

    solverBody->position.vector.x += velocity.x;
    solverBody->position.vector.y += velocity.y;
    solverBody->position.vector.z += velocity.z;
    solverBody->accumulator.vector.x *= 0.4f;
    solverBody->accumulator.vector.y *= 0.4f;
    solverBody->accumulator.vector.z *= 0.4f;
}

/* Collision pass for one node: the dynamics push-outs (sphere list, matrix list, capsule list), the
 * global collision body and, when object flag 0x80 is set, the scale clamp. Called twice per step. */
void x3_tiDynamicsCollSolveNode(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    x3_tiDynamicsCollPushOutSphereList(mrPackage, dynamicsNode, solverBody);
    x3_tiDynamicsCollPushOutMatrixList(mrPackage, dynamicsNode, solverBody);
    x3_tiDynamicsCollPushOutCapsuleList(mrPackage, dynamicsNode, solverBody);
    x3_tiGlobalCollSolveBody(dynamicsNode, solverBody);
    if (mrPackage->bodyAnimBlend.motionFlags & TI_OBJECT_FLAG_CLAMP_SCALE) {
        x3_tiDynamicsCollClampHeightFloor(solverBody);
    }
}

/* Pulls the node's point toward its matrix-transformed target, weighted by node->pullScale. */
void x3_tiDynamicsNodePullToTarget(float (*matrix)[4], TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    Vector4 transformed;

    if (dynamicsNode->pullScale != 0.0f) {
        x3_xglVectorMulMat(&transformed, matrix, &dynamicsNode->translationDefault);
        solverBody->accumulator.vector.x += (transformed.x - solverBody->position.vector.x) * dynamicsNode->pullScale;
        solverBody->accumulator.vector.y += (transformed.y - solverBody->position.vector.y) * dynamicsNode->pullScale;
        solverBody->accumulator.vector.z += (transformed.z - solverBody->position.vector.z) * dynamicsNode->pullScale;
    }
}

/* Moves the node point onto the matrix origin plus normalScale times the unit direction from the origin. */
void x3_tiDynamicsNodeConstrainNormal(Matrix4 matrix, TiHrcDynamics *dynamicsNode, TiSolverState *solverBody,
                                      TiSolverState *unusedBody) {
    Vector4 delta;
    Vector4 normalDirection;
    float positionX;
    float positionY;
    float positionZ;

    delta.x = solverBody->position.vector.x - matrix[3][0];
    delta.y = solverBody->position.vector.y - matrix[3][1];
    delta.z = solverBody->position.vector.z - matrix[3][2];
    x3_xglVectorNormal(&normalDirection, &delta);
    positionX = normalDirection.x * dynamicsNode->normalScale + matrix[3][0];
    positionY = normalDirection.y * dynamicsNode->normalScale + matrix[3][1];
    positionZ = normalDirection.z * dynamicsNode->normalScale + matrix[3][2];
    solverBody->position.vector.x = positionX;
    solverBody->position.vector.y = positionY;
    solverBody->position.vector.z = positionZ;
}

/* Normalizes the xyz part of the first three rows of a matrix in place; a zero length is replaced by 1e-7. */
void x3_tiMatrixNormalizeRows(float (*matrix)[4]) {
    int i = 0;
    float *row_z = matrix[0] + 2;
    while (i < 3) {
        float length;

        length = __builtin_sqrtf(row_z[-2] * row_z[-2] + row_z[-1] * row_z[-1] + row_z[0] * row_z[0]);
        if (length == 0.0f) {
            length = 1.0e-7f;
        }
        length = 1.0f / length;
        row_z[-2] = row_z[-2] * length;
        /* kept: the union member is alias set 0; a direct float access emits the scale loads in another order. */
        ((FloatAlias *)row_z)[-1].matrixElement = ((FloatAlias *)row_z)[-1].matrixElement * length;
        ((FloatAlias *)row_z)[0].matrixElement = ((FloatAlias *)row_z)[0].matrixElement * length;
        row_z = row_z + 4;
        i++;
    }
}

/* Writes the rest rotation of node nodeIndex into outVector and returns 1, or returns 0 when the node has none
 * (index 0 and the skip range). The index runs over the joint, joint2 and dynamics tables in that order. */
int x3_tiDynamicsNodeRestRotation(TiMRPackage *mrPackage, int nodeIndex, Vector4 *outVector) {
    TiHrcData *hrcData;
    TiHrcJoint *joint;
    TiHrcJoint *secondJoint;
    TiHrcDynamics *dynamicsRecord;
    TiCollEntry *recordEntries;
    unsigned int tableStart;
    int stepsLeft;
    unsigned int secondJointEnd;
    unsigned int skipTableEnd;

    if (nodeIndex <= 0) {
        return 0;
    }
    hrcData = mrPackage->hrcData;
    if ((unsigned int)nodeIndex < hrcData->jointCount) {
        joint = &hrcData->joints[nodeIndex - 2];
        outVector->x = joint->rotationDefault[0];
        outVector->y = joint->rotationDefault[1];
        outVector->z = joint->rotationDefault[2];
        return 1;
    }
    tableStart = hrcData->jointCount;
    if ((unsigned int)nodeIndex < tableStart + hrcData->joint2Count) {
        secondJoint = HRC_TABLE(hrcData, joint2Offset, TiHrcJoint) + (nodeIndex - tableStart);
        outVector->x = secondJoint->rotationDefault[0];
        outVector->y = secondJoint->rotationDefault[1];
        outVector->z = secondJoint->rotationDefault[2];
        return 1;
    }
    secondJointEnd = tableStart + hrcData->joint2Count;
    skipTableEnd = secondJointEnd + hrcData->skipCount;
    if ((unsigned int)nodeIndex < skipTableEnd) {
        return 0;
    }
    if ((unsigned int)nodeIndex < skipTableEnd + hrcData->dynamicsCount) {
        tableStart = nodeIndex - skipTableEnd;
        dynamicsRecord = HRC_TABLE(hrcData, dynamicsOffset, TiHrcDynamics);
        if ((int)tableStart > 0) {
            stepsLeft = tableStart;
            do {
                recordEntries = dynamicsRecord->entries;
                dynamicsRecord = DYNAMICS_RECORD_NEXT(recordEntries, dynamicsRecord);
                stepsLeft--;
            } while (stepsLeft != 0);
        }
        QuadwordCopy(outVector, BYTE_OFFSET(dynamicsRecord, 0x50));
        return 1;
    }
    return 0;
}

/* Returns the parent index of node nodeIndex, looked up in the joint, joint2 and dynamics tables: 0 for index 0,
 * -1 when it is in the skip range or past the dynamics table. */
int x3_tiDynamicsNodeParentIndex(TiMRPackage *mrPackage, int nodeIndex) {
    TiHrcData *hrcData;
    TiHrcJoint *joint;
    TiHrcDynamics *dynamicsRecord;
    TiCollEntry *recordEntries;
    unsigned int tableStart;
    int stepsLeft;
    unsigned int secondJointEnd;
    unsigned int skipTableEnd;

    if (nodeIndex <= 0) {
        return 0;
    }
    hrcData = mrPackage->hrcData;
    if ((unsigned int)nodeIndex < hrcData->jointCount) {
        joint = &hrcData->joints[nodeIndex - 2];
        return joint->parent;
    }
    tableStart = hrcData->jointCount;
    if ((unsigned int)nodeIndex < tableStart + hrcData->joint2Count) {
        joint = HRC_TABLE(hrcData, joint2Offset, TiHrcJoint) + (nodeIndex - tableStart);
        return joint->parent;
    }
    secondJointEnd = tableStart + hrcData->joint2Count;
    skipTableEnd = secondJointEnd + hrcData->skipCount;
    if (skipTableEnd > (unsigned int)nodeIndex) {
        return -1;
    }
    if ((unsigned int)nodeIndex < skipTableEnd + hrcData->dynamicsCount) {
        tableStart = nodeIndex - skipTableEnd;
        dynamicsRecord = HRC_TABLE(hrcData, dynamicsOffset, TiHrcDynamics);
        if ((int)tableStart > 0) {
            stepsLeft = tableStart;
            do {
                recordEntries = dynamicsRecord->entries;
                dynamicsRecord = DYNAMICS_RECORD_NEXT(recordEntries, dynamicsRecord);
                stepsLeft--;
            } while (stepsLeft != 0);
        }
        return dynamicsRecord->parent;
    }
    return -1;
}

/* Writes the orientation of node nodeIndex into outVector and returns 1; returns 0 for index 0, for the skip range
 * and when the absolute sum of the orientation is below the threshold of its table (0.0001f). */
int x3_tiDynamicsNodeOrientation(TiMRPackage *mrPackage, int nodeIndex, Vector4 *outVector) {
    TiHrcData *hrcData;
    TiHrcJoint *joint;
    TiHrcJoint *secondJoint;
    TiHrcDynamics *dynamicsRecord;
    TiCollEntry *recordEntries;
    unsigned int tableStart;
    int stepsLeft;
    unsigned int secondJointEnd;
    unsigned int skipTableEnd;

    if (nodeIndex <= 0) {
        return 0;
    }
    hrcData = mrPackage->hrcData;
    if ((unsigned int)nodeIndex < hrcData->jointCount) {
        joint = &hrcData->joints[nodeIndex - 2];
        if (__builtin_fabsf(joint->orient[0]) + __builtin_fabsf(joint->orient[1]) + __builtin_fabsf(joint->orient[2]) <
            0.0001f) {
            return 0;
        }
        outVector->x = joint->orient[0];
        outVector->y = joint->orient[1];
        outVector->z = joint->orient[2];
        return 1;
    }
    tableStart = hrcData->jointCount;
    if ((unsigned int)nodeIndex < tableStart + hrcData->joint2Count) {
        secondJoint = HRC_TABLE(hrcData, joint2Offset, TiHrcJoint) + (nodeIndex - tableStart);
        if (__builtin_fabsf(secondJoint->orient[0]) + __builtin_fabsf(secondJoint->orient[1]) +
                __builtin_fabsf(secondJoint->orient[2]) <
            0.0001f) {
            return 0;
        }
        outVector->x = secondJoint->orient[0];
        outVector->y = secondJoint->orient[1];
        outVector->z = secondJoint->orient[2];
        return 1;
    }
    secondJointEnd = tableStart + hrcData->joint2Count;
    skipTableEnd = secondJointEnd + hrcData->skipCount;
    if (skipTableEnd > (unsigned int)nodeIndex) {
        return 0;
    }
    if ((unsigned int)nodeIndex < skipTableEnd + hrcData->dynamicsCount) {
        tableStart = nodeIndex - skipTableEnd;
        dynamicsRecord = HRC_TABLE(hrcData, dynamicsOffset, TiHrcDynamics);
        if ((int)tableStart > 0) {
            stepsLeft = tableStart;
            do {
                recordEntries = dynamicsRecord->entries;
                dynamicsRecord = DYNAMICS_RECORD_NEXT(recordEntries, dynamicsRecord);
                stepsLeft--;
            } while (stepsLeft != 0);
        }
        if (__builtin_fabsf(dynamicsRecord->orient[0]) + __builtin_fabsf(dynamicsRecord->orient[1]) +
                __builtin_fabsf(dynamicsRecord->orient[2]) <
            0.0001f) {
            return 0;
        }
        outVector->x = dynamicsRecord->orient[0];
        outVector->y = dynamicsRecord->orient[1];
        outVector->z = dynamicsRecord->orient[2];
        return 1;
    }
    return 0;
}

extern int x3_tiDynamicsNodeLimitFlagMask;

/* Applies the rotation limits of a node: the body position goes into the rest frame of sourceMatrix, the Euler
 * angles are clamped to the limits enabled in solverFlags, and the solved position is written back. Runs only
 * when a flag of tiDynamicsNodeLimitFlagMask (1008, 0x3F0) is set in solverFlags. */
void x3_tiDynamicsNodeApplyLimits(Matrix4 curMatrix, TiMRPackage *mrPackage, Matrix4 sourceMatrix,
                                  TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    Vector4 quaternion;
    Vector4 localPosition;
    Vector4 localDirection;
    Vector4 restDirection;
    Matrix4 solvedMatrix;
    Matrix4 limitRotation;
    Matrix4 inverseSource;
    Vector4 eulerVector; /* the Euler angles are the x, y and z members, indexed through euler */
    float *euler = &eulerVector.x;
    DoublewordAlignedVector4 lowerLimit;
    int nodeFlags;
    int hasParentOffset;

    if ((dynamicsNode->solverFlags & x3_tiDynamicsNodeLimitFlagMask) != 0) {
        x3_xglMatrixInverse(inverseSource, sourceMatrix);
        x3_xglVectorMulMat(&localPosition, inverseSource, &solverBody->position.vector);
        x3_xglVectorNormal(&localDirection, &localPosition);
        x3_xglVectorNormal(&restDirection, &dynamicsNode->translationDefault);
        x3_XrgQuaternionFromVectors(&quaternion, &restDirection, &localDirection);

        {
            float homogeneousW = 1.0f;
            lowerLimit = (DoublewordAlignedVector4){DYNAMICS_LIMIT_PAIRS(dynamicsNode)[0].lower,
                                                    DYNAMICS_LIMIT_PAIRS(dynamicsNode)[1].lower,
                                                    DYNAMICS_LIMIT_PAIRS(dynamicsNode)[2].lower, homogeneousW};
        }
        {
            DoublewordAlignedVector4 upperLimit;

            upperLimit = (DoublewordAlignedVector4){DYNAMICS_LIMIT_PAIRS(dynamicsNode)[0].upper,
                                                    DYNAMICS_LIMIT_PAIRS(dynamicsNode)[1].upper,
                                                    DYNAMICS_LIMIT_PAIRS(dynamicsNode)[2].upper, 1.0f};
            {
                DoublewordAlignedVector4 nodeOffset;

                hasParentOffset = x3_tiDynamicsNodeRestRotation(mrPackage, dynamicsNode->parent, &nodeOffset);
                if (hasParentOffset != 0) {
                    x3_XrgQuaternionToEuler(&eulerVector, &quaternion);
                    euler[0] += nodeOffset.x;
                    euler[1] += nodeOffset.y;
                    euler[2] += nodeOffset.z;

                    nodeFlags = dynamicsNode->solverFlags;
                    if ((nodeFlags & 0x1) != 0) {
                        euler[0] = dynamicsNode->rotationDefault[0];
                    } else {
                        if ((nodeFlags & 0x10) != 0 && lowerLimit.x > euler[0]) {
                            euler[0] = lowerLimit.x;
                        }
                        if ((nodeFlags & 0x20) != 0 && upperLimit.x < euler[0]) {
                            euler[0] = upperLimit.x;
                        }
                    }
                    if ((nodeFlags & 0x2) != 0) {
                        euler[1] = dynamicsNode->rotationDefault[1];
                    } else {
                        if ((nodeFlags & 0x40) != 0 && lowerLimit.y > euler[1]) {
                            euler[1] = lowerLimit.y;
                        }
                        if ((nodeFlags & 0x80) != 0 && upperLimit.y < euler[1]) {
                            euler[1] = upperLimit.y;
                        }
                    }
                    if ((nodeFlags & 0x4) != 0) {
                        euler[2] = dynamicsNode->rotationDefault[2];
                    } else {
                        if ((nodeFlags & 0x100) != 0 && lowerLimit.z > euler[2]) {
                            euler[2] = lowerLimit.z;
                        }
                        if ((nodeFlags & 0x200) != 0 && upperLimit.z < euler[2]) {
                            euler[2] = upperLimit.z;
                        }
                    }

                    euler[0] -= nodeOffset.x;
                    euler[1] -= nodeOffset.y;
                    euler[2] -= nodeOffset.z;
                    x3_XrgEulerToQuaternion(&quaternion, &eulerVector);
                }

                x3_XrgQuaternionToMatrix(limitRotation, &quaternion);
                x3_xglCurMatrixSet(sourceMatrix);
                x3_xglCurMatrixMul(limitRotation);
                x3_xglCurMatrixMul(curMatrix);
                x3_xglCurMatrixGet(solvedMatrix);
                solverBody->position.vector.x = solvedMatrix[3][0];
                solverBody->position.vector.y = solvedMatrix[3][1];
                solverBody->position.vector.z = solvedMatrix[3][2];
            }
        }
    }
}

/* Solves one node's palette matrix: the node point in palette space, the rotation that aligns the node's rest
 * direction with it, and the palette multiplied by that rotation, blended by node->weight below 1. */
void x3_tiDynamicsNodeSolvePalette(TiMRPackage *unused_object, Matrix4 matrix, TiHrcDynamics *dynamicsNode,
                                   TiSolverState *solverBody) {
    Matrix4 blended;
    Matrix4 rotation;
    Vector4 local_position;
    Vector4 local_direction;
    Vector4 target_direction;
    Matrix4 inverse;
    Vector4 align_quat;

    if (1.0f <= dynamicsNode->weight) {
        return;
    }
    x3_xglMatrixInverse(inverse, matrix);
    x3_xglVectorMulMat(&local_position, inverse, &solverBody->position.vector);
    x3_xglVectorNormal(&local_direction, &local_position);
    x3_xglVectorNormal(&target_direction, &dynamicsNode->translationDefault);
    x3_XrgQuaternionFromVectors(&align_quat, &target_direction, &local_direction);
    x3_XrgQuaternionToMatrix(rotation, &align_quat);
    if (dynamicsNode->weight != 0.0f) {
        x3_xglMatrixMul(blended, matrix, rotation);
        x3_tiMtnBlendLerpMatrix(matrix, blended, matrix, dynamicsNode->weight);
        x3_tiMatrixNormalizeRows(matrix);
    } else {
        x3_xglMatrixMul(matrix, matrix, rotation);
    }
}

void x3_tiDynamicsNodeIntegrate(TiHrcDynamics *, TiDynamicsOut *, f32);
void x3_tiWindApplyAll(TiHrcDynamics *, TiDynamicsOut *);

/* One step of a dynamics node: wind, then the bias subtraction, then the integration scaled by the time scale. */
void x3_tiDynamicsNodeStep(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode, TiDynamicsOut *solverBody) {
    x3_tiWindApplyAll(dynamicsNode, solverBody);
    x3_tiDynamicsNodeSubtractBias(dynamicsNode, solverBody);
    x3_tiDynamicsNodeIntegrate(dynamicsNode, solverBody, mrPackage->timeScale);
}

/* Solves one dynamics node for a step: pull to target, integration, collision, rotation limits, normal constraint
 * and palette matrix. Returns the record that follows the node. */
TiHrcDynamics *x3_tiDynamicsNodeSolveStep(Matrix4 *localMat, TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode,
                                          TiSolverState *solverBody) {
    TiHrcData *hrcData;
    int firstDynamicsIndex;
    unsigned int passCount;
    unsigned int sphereCount;
    unsigned int matrixCount;
    unsigned int capsuleCount;
    TiCollEntry *recordEntries;

    mrPackage->timeScale = 1.0f;
    hrcData = mrPackage->hrcData;
    firstDynamicsIndex = (hrcData->jointCount + hrcData->joint3Count) + (hrcData->skipCount + hrcData->joint2Count);
    passCount = 0;
    /* kept: the loop runs once; the do-while shape decides the emitted loop notes. */
    do {
        passCount++;
        x3_tiDynamicsNodePullToTarget(mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody);
        x3_tiDynamicsNodeStep(mrPackage, dynamicsNode, solverBody);
        x3_tiDynamicsNodeApplyLimits(*localMat, mrPackage, mrPackage->globalMat[dynamicsNode->parent], dynamicsNode,
                                     solverBody);
        x3_tiDynamicsCollSolveNode(mrPackage, dynamicsNode, solverBody);
        x3_tiDynamicsNodeConstrainNormal(mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody,
                                         &mrPackage->dynMat[dynamicsNode->parent - firstDynamicsIndex]);
    } while (passCount == 0);
    x3_tiDynamicsNodeSolvePalette(mrPackage, mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody);
    sphereCount = dynamicsNode->sphereCount;
    matrixCount = dynamicsNode->matrixCount;
    recordEntries = dynamicsNode->entries;
    capsuleCount = dynamicsNode->capsuleCount;
    return (TiHrcDynamics *)(recordEntries + (sphereCount + matrixCount + capsuleCount));
}

/* Runs one dynamics step on the node (the do-while runs it once) and returns the record that follows its collision
 * entries. */
TiHrcDynamics *x3_tiDynamicsNodeSolveNext(TiMRPackage *mrPackage, TiHrcDynamics *dynamicsNode,
                                          TiSolverState *solverBody) {
    unsigned int stepsRun;
    TiCollEntry *collisionEntries;

    mrPackage->timeScale = 1.0f;
    stepsRun = 0;
    do {
        stepsRun++;
        x3_tiDynamicsNodeStep(mrPackage, dynamicsNode, solverBody);
    } while (stepsRun == 0);
    collisionEntries = dynamicsNode->entries;
    return DYNAMICS_RECORD_NEXT(collisionEntries, dynamicsNode);
}

/* Solves one dynamics node without the integration step: pull to target, normal constraint and palette matrix.
 * Returns the record that follows the node. */
TiCollEntry *x3_tiDynamicsNodeSolveNoStep(TiMRPackage *unused_object, TiMRPackage *mrPackage,
                                          TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    TiHrcData *hrcData;
    TiCollEntry *recordEntries;
    int firstDynamicsIndex;
    int entryCount;

    x3_tiDynamicsNodePullToTarget(mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody);
    hrcData = mrPackage->hrcData;
    firstDynamicsIndex = hrcData->jointCount + hrcData->joint2Count + hrcData->joint3Count + hrcData->skipCount;
    x3_tiDynamicsNodeConstrainNormal(mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody,
                                     &mrPackage->dynMat[dynamicsNode->parent - firstDynamicsIndex]);
    x3_tiDynamicsNodeSolvePalette(mrPackage, mrPackage->globalMat[dynamicsNode->parent], dynamicsNode, solverBody);
    entryCount = dynamicsNode->sphereCount + dynamicsNode->matrixCount + dynamicsNode->capsuleCount;
    recordEntries = dynamicsNode->entries;
    return recordEntries + entryCount;
}

/* Moves the solver body toward the rest length of its link to the matrix other (its translation row). */
void x3_tiDynamicsSolveLink(TiSolverState *solverBody, Matrix4 linkedMatrix, const float *restLength) {
    TiVector3 dir;
    float length;
    float correction;

    dir = (TiVector3){linkedMatrix[3][0] - solverBody->position.vector.x,
                      linkedMatrix[3][1] - solverBody->position.vector.y,
                      linkedMatrix[3][2] - solverBody->position.vector.z};
    length = __builtin_sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    correction = (*restLength - length) * 0.9f;
    solverBody->accumulator.vector.x -= dir.x * correction;
    solverBody->accumulator.vector.y -= dir.y * correction;
    solverBody->accumulator.vector.z -= dir.z * correction;
    solverBody->position.vector.x -= dir.x * correction * 0.1f;
    solverBody->position.vector.y -= dir.y * correction * 0.1f;
    solverBody->position.vector.z -= dir.z * correction * 0.1f;
}

/* Solves every link of the link table: each cell names its first node and its link count, and each link is solved
 * against its other node (length constraint, then the sphere, matrix and capsule pairs). */
void x3_tiDynamicsSolveCellPairs(TiMRPackage *world) {
    TiSolverState *solverBodies;
    int leftStart;
    int rightStart;
    int dynamicsNodeBase;
    TiLinkCell *cell;
    TiDynamicsLink *restLink;
    unsigned int linksDone;
    unsigned int cellIndex;

    solverBodies = world->dynMat;
    leftStart = world->hrcData->jointCount + world->hrcData->skipCount;
    rightStart = world->hrcData->joint3Count + world->hrcData->joint2Count;
    dynamicsNodeBase = leftStart + rightStart;
    /* the link table sits at a byte offset read from the hrc data at runtime */
    cell = HRC_TABLE(world->hrcData, linkCellOffset, TiLinkCell);
    cellIndex = 0;
    if (world->hrcData->linkCellCount != 0) {
        do {
            /* kept: the cell header and the link are two views of one 16-byte table entry. */
            restLink = (TiDynamicsLink *)(cell + 1);
            linksDone = 0;
            if (cell->linkedNodeCount != 0) {
                do {
                    linksDone++;
                    x3_tiDynamicsSolveLink(&solverBodies[cell->firstNodeId - dynamicsNodeBase],
                                           world->globalMat[restLink->otherNodeId], &restLink->restLength);
                    x3_tiDynamicsCollSolveSpherePair(&solverBodies[cell->firstNodeId - dynamicsNodeBase],
                                                     &solverBodies[restLink->otherNodeId - dynamicsNodeBase], world);
                    x3_tiDynamicsCollSolveMatrixPair(&solverBodies[cell->firstNodeId - dynamicsNodeBase],
                                                     &solverBodies[restLink->otherNodeId - dynamicsNodeBase], world);
                    x3_tiDynamicsCollSolveCapsulePair(&solverBodies[cell->firstNodeId - dynamicsNodeBase],
                                                      &solverBodies[restLink->otherNodeId - dynamicsNodeBase], world);
                    restLink++;
                } while (linksDone < cell->linkedNodeCount);
            }
            cell = (TiLinkCell *)restLink;
        } while (++cellIndex < world->hrcData->linkCellCount);
    }
}

int x3_tiDynamicsNodeLimitFlagMask = 1008;

int x3_tiDynamicsNodeLimitFlagMaskExtended = 1015;
