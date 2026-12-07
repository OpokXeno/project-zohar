#include "common.h"
#include "x3_original_defect.h"
#include "shared.h"
#include "main/TiDynamicsColl.h"
#include "main/TiGlobalColl.h"
#include "main/TiMRPackage.h"
#include "main/TiMotionSolver.h"

/* Sample block written by tiMotionReadAnimatedValues: the x and z of the scale and the blend, then the translate and
 * the three rotation angles. The tail is written by the callee and not read here. */
typedef struct TiSampleBlock {
    f32 scaleX;          /* +0x00 */
    f32 scaleZ;          /* +0x04 */
    f32 blend;           /* +0x08 */
    TiVector3 translate; /* +0x0c */
    TiVector3 rotate;    /* +0x18 */
    unsigned char unmodeled_24[0x0c];
} TiSampleBlock;

/* Transform cell written by tiTransformCellBuild: unit weight, blend, zero, then the matrix and its inverse. */
typedef struct TiTransformCell {
    f32 unitWeight;   /* +0x00: set to 1.0f */
    f32 blend;        /* +0x04 */
    f32 reservedZero; /* +0x08 */
    unsigned char unmodeled_0C[0x4];
    Matrix4 matrix;  /* +0x10 */
    Matrix4 inverse; /* +0x50 */
} TiTransformCell;

void x3_xglCurSetTranslate(f32 *translate);
void x3_xglCurMulRotateX(f32 angle);
void x3_xglCurMulRotateY(f32 angle);
void x3_xglCurMulRotateZ(f32 angle);
void x3_xglCurMulScaleXYZ(f32 *scale);
void x3_xglCurMatrixGet(Matrix4 matrix);
void x3_xglMatrixInverse(Matrix4 destination, Matrix4 source);
void x3_xglCurMatrixSet(Matrix4 matrix);
void x3_xglCurApplyVector(Vector4 *dst, Vector4 *src);
void x3_xglVectorMulMat(Vector4 *dst, Matrix4 matrix, const Vector4 *src);
void x3_xglCurMulTranslate(f32 *translate);
void x3_tiVu0LoadIdentityMatrix(void);

/* Below this threshold the node slots are indexed by key; otherwise the keyed entries are searched. */
#define TI_NODE_INDEXED_THRESHOLD 1.1f

/* Builds the current matrix of the node entry for key: the entry's global matrix when useGlobalMatrix is set (else the
 * identity), then its translate and its rotations Z, Y and X, stored into nodeMatrix. Below the threshold the slots are
 * indexed by key; otherwise the first keyed entry with that id is used. */
int x3_tiMRPackageGetNodeMatrix(TiMRPackage *pMRPack, u32 key, Matrix4 nodeMatrix, int useGlobalMatrix) {
    struct TiNodeTable *nodePointTable;
    TiNodeSlot *indexedEntries;
    TiNodeKey *keyedEntries;
    TiNodeKey *found;
    u32 keyedNodeIndex;
    int isNodeFound;

    isNodeFound = 0;
    nodePointTable = pMRPack->nodeTable;
    if (nodePointTable == 0) {
        return isNodeFound;
    }
    if (nodePointTable->version < TI_NODE_INDEXED_THRESHOLD) {
        indexedEntries = nodePointTable->slots;
        if (key >= nodePointTable->count) {
            return isNodeFound;
        }
        if (useGlobalMatrix != 0) {
            x3_xglCurMatrixSet(pMRPack->globalMat[indexedEntries[key].matrixIndex]);
        } else {
            x3_tiVu0LoadIdentityMatrix();
        }
        if (indexedEntries[key].offset[0] != 0.0f || indexedEntries[key].offset[1] != 0.0f ||
            indexedEntries[key].offset[2] != 0.0f) {
            x3_xglCurMulTranslate(indexedEntries[key].offset);
        }
        if (indexedEntries[key].rotation[2] != 0.0f) {
            x3_xglCurMulRotateZ(indexedEntries[key].rotation[2]);
        }
        if (indexedEntries[key].rotation[1] != 0.0f) {
            x3_xglCurMulRotateY(indexedEntries[key].rotation[1]);
        }
        if (indexedEntries[key].rotation[0] != 0.0f) {
            x3_xglCurMulRotateX(indexedEntries[key].rotation[0]);
        }
        x3_xglCurMatrixGet(nodeMatrix);
        isNodeFound = 1;
    } else {
        keyedEntries = (TiNodeKey *)nodePointTable->slots;
        found = 0;
        for (keyedNodeIndex = 0; keyedNodeIndex < pMRPack->nodeTable->count; keyedNodeIndex++) {
            if (keyedEntries[keyedNodeIndex].id == key) {
                found = &keyedEntries[keyedNodeIndex];
                break;
            }
        }
        if (found == 0) {
            return isNodeFound;
        }
        if (useGlobalMatrix != 0) {
            x3_xglCurMatrixSet(pMRPack->globalMat[found->matrixIndex]);
        } else {
            x3_tiVu0LoadIdentityMatrix();
        }
        if (found->offset[0] != 0.0f || found->offset[1] != 0.0f || found->offset[2] != 0.0f) {
            x3_xglCurMulTranslate(found->offset);
        }
        if (found->rotation[2] != 0.0f) {
            x3_xglCurMulRotateZ(found->rotation[2]);
        }
        if (found->rotation[1] != 0.0f) {
            x3_xglCurMulRotateY(found->rotation[1]);
        }
        if (found->rotation[0] != 0.0f) {
            x3_xglCurMulRotateX(found->rotation[0]);
        }
        x3_xglCurMatrixGet(nodeMatrix);
        isNodeFound = 1;
    }
    return isNodeFound;
}

/* Writes the position of the node entry for key into nodePoint with w = 1. Below the threshold the slots are indexed by
 * key; otherwise the first keyed entry with that id is used. With useGlobalMatrix set, nodePoint is then transformed by
 * the global matrix that the entry names. */
int x3_tiMRPackageGetNodePoint(TiMRPackage *pMRPack, u32 key, Vector4 *nodePoint, int useGlobalMatrix) {
    struct TiNodeTable *nodePointTable;
    TiNodeSlot *indexedEntries;
    TiNodeKey *keyedEntries;
    TiNodeKey *found;
    u32 keyedNodeIndex;

    nodePointTable = pMRPack->nodeTable;
    if (nodePointTable == 0) {
        return 0;
    }
    if (nodePointTable->version < TI_NODE_INDEXED_THRESHOLD) {
        indexedEntries = nodePointTable->slots;
        if (key >= nodePointTable->count) {
            return 0;
        }
        nodePoint->x = indexedEntries[key].offset[0];
        nodePoint->y = indexedEntries[key].offset[1];
        nodePoint->z = indexedEntries[key].offset[2];
        nodePoint->w = 1.0f;
        if (useGlobalMatrix != 0) {
            x3_xglCurMatrixSet(pMRPack->globalMat[indexedEntries[key].matrixIndex]);
            x3_xglCurApplyVector(nodePoint, nodePoint);
            return 1;
        }
        return 1;
    } else {
        keyedEntries = (TiNodeKey *)nodePointTable->slots;
        found = 0;
        for (keyedNodeIndex = 0; keyedNodeIndex < pMRPack->nodeTable->count; keyedNodeIndex++) {
            if (keyedEntries[keyedNodeIndex].id == key) {
                found = &keyedEntries[keyedNodeIndex];
                break;
            }
        }
        if (found == 0) {
            return 0;
        }
        nodePoint->x = found->offset[0];
        nodePoint->y = found->offset[1];
        nodePoint->z = found->offset[2];
        nodePoint->w = 1.0f;
        if (useGlobalMatrix != 0) {
            x3_xglCurMatrixSet(pMRPack->globalMat[found->matrixIndex]);
            x3_xglCurApplyVector(nodePoint, nodePoint);
        }
        return 1;
    }
}

/* Sphere entry of a global collision set (0x20 bytes): the radius at +0x00 and the centre at +0x10. */
typedef struct TiGlobalCollSphere {
    float radius; /* +0x00 */
    unsigned char unmodeled_04[12];
    Vector4 centre; /* +0x10 */
} TiGlobalCollSphere;

typedef struct TiGlobalCollPlane {
    Matrix4 toWorld; /* +0x00 */
    Matrix4 toLocal; /* +0x40 */
} TiGlobalCollPlane;

typedef int s32;

/* The global collision state: the sphere, plane and cylinder counts, then the sphere entries (10), the plane entries
 * (10) and the cylinder records (12, 0x90 bytes each, the transform cells of tiTransformCellBuild are the same
 * records). It is built each frame from the collision sets by tiGlobalCollBuildTables. */
#define TI_GLOBAL_COLL_SPHERE_MAX 10
#define TI_GLOBAL_COLL_PLANE_MAX 10
#define TI_GLOBAL_COLL_CYLINDER_MAX 12

typedef struct TiGlobalCollState {
    s32 sphereCount;
    s32 planeCount;
    s32 cylinderCount;
    s32 unmodeled_0C;
    TiGlobalCollSphere spheres[TI_GLOBAL_COLL_SPHERE_MAX];
    TiGlobalCollPlane planes[TI_GLOBAL_COLL_PLANE_MAX];
    union {
        TiGlobalCollCylinder
            cylinders[TI_GLOBAL_COLL_CYLINDER_MAX];         /* collision cylinders (tiGlobalCollPushOutCylinders) */
        TiTransformCell cells[TI_GLOBAL_COLL_CYLINDER_MAX]; /* transform cells (tiTransformCellBuild) */
    } records;
} TiGlobalCollState;

_Static_assert(sizeof(TiGlobalCollSphere) == 0x20, "sphere entry size");
_Static_assert(sizeof(TiGlobalCollPlane) == 0x80, "plane entry size");
_Static_assert(sizeof(TiGlobalCollCylinder) == 0x90, "cylinder record size");
_Static_assert(sizeof(TiTransformCell) == 0x90, "transform cell size");

extern TiGlobalCollState x3_gTiGlobalCollState;

#define TI_GLOBAL_COLL_STATE (&x3_gTiGlobalCollState)

/* Resets the sphere, plane and cylinder counts (words 0, 1 and 2) of the global collision state. */
void x3_tiGlobalCollClearCounters(void) {
    TI_GLOBAL_COLL_STATE->sphereCount = 0;
    TI_GLOBAL_COLL_STATE->planeCount = 0;
    TI_GLOBAL_COLL_STATE->cylinderCount = 0;
}

void x3_assertFailed(const char *message, const char *file, int line);
TiGlobalCollSet *x3_tiGlobalCollGetHandle(void);
void x3_tiGlobalCollPushOutSpheres(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                   TiSolverState *solverBody);
void x3_tiGlobalCollPushOutPlanes(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                  TiSolverState *solverBody);
void x3_tiGlobalCollPushOutCylinders(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                     TiSolverState *solverBody);

/* Pushes the body out of one sphere: inside the sphere the body moves to its surface along the unit direction
 * from the centre, and its accumulator gains the push scaled by the penetration depth. */
void x3_tiGlobalCollPushOutSphere(TiGlobalCollSphere *sphere, void *unused1, TiSolverState *solverBody) {
    Vector4 centreToBody;
    float lengthSquared;
    float distance;
    float depth;

    centreToBody.x = solverBody->position.vector.x - sphere->centre.x;
    centreToBody.y = solverBody->position.vector.y - sphere->centre.y;
    centreToBody.z = solverBody->position.vector.z - sphere->centre.z;
    if (__builtin_fabsf(centreToBody.x) < sphere->radius) {
        if (__builtin_fabsf(centreToBody.y) < sphere->radius) {
            if (__builtin_fabsf(centreToBody.z) < sphere->radius) {
                lengthSquared =
                    centreToBody.x * centreToBody.x + centreToBody.y * centreToBody.y + centreToBody.z * centreToBody.z;
                distance = zgs_console_sqrt(lengthSquared);
                if (distance == 0.0f) {
                    distance = 0.000001f;
                }
                if (distance < sphere->radius) {
                    depth = sphere->radius - distance;
                    distance = 1.0f / distance;
                    centreToBody.x = centreToBody.x * distance;
                    centreToBody.y = centreToBody.y * distance;
                    centreToBody.z = centreToBody.z * distance;
                    solverBody->accumulator.vector.x =
                        solverBody->accumulator.vector.x + centreToBody.x * sphere->radius * depth;
                    solverBody->accumulator.vector.y =
                        solverBody->accumulator.vector.y + centreToBody.y * sphere->radius * depth;
                    solverBody->accumulator.vector.z =
                        solverBody->accumulator.vector.z + centreToBody.z * sphere->radius * depth;
                    solverBody->position.vector.x = centreToBody.x * sphere->radius + sphere->centre.x;
                    solverBody->position.vector.y = centreToBody.y * sphere->radius + sphere->centre.y;
                    solverBody->position.vector.z = centreToBody.z * sphere->radius + sphere->centre.z;
                }
            }
        }
    }
}

/* Pushes the body out of every sphere of the collision set (its own sphere entries), then of the global
 * spheres in gTiGlobalCollState: their count is word 0 and the entries start at word 4. */
void x3_tiGlobalCollPushOutSpheres(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                   TiSolverState *solverBody) {
    TiGlobalCollSphere *sphere;
    TiGlobalCollSphere *globalSphereEntries;
    u32 sphereIndex;

    if (collisionSet != 0) {
        sphere = (TiGlobalCollSphere *)((unsigned char *)collisionSet + collisionSet->sphereEntriesOffset);
        sphereIndex = 0;
        if (collisionSet->sphereCount != 0) {
            do {
                x3_tiGlobalCollPushOutSphere(sphere, dynamicsNode, solverBody);
                sphere++;
                sphereIndex++;
            } while (sphereIndex < collisionSet->sphereCount);
        }
    }
    sphereIndex = 0;
    if (TI_GLOBAL_COLL_STATE->sphereCount != 0) {
        globalSphereEntries = TI_GLOBAL_COLL_STATE->spheres;
        sphere = globalSphereEntries;
        do {
            x3_tiGlobalCollPushOutSphere(sphere, dynamicsNode, solverBody);
            sphere++;
            sphereIndex++;
        } while (sphereIndex < (u32)TI_GLOBAL_COLL_STATE->sphereCount);
    }
}

/* Pushes the body onto a plane: a point below the plane (y < 0 in plane space) is clamped to y = 0, a zero x and z
 * get 0.0001 in x, and the point is mapped back to world space. */
void x3_tiGlobalCollPushOutPlane(TiGlobalCollPlane *plane, void *unused1, TiSolverState *solverBody) {
    Vector4 localPoint;

    localPoint.x = solverBody->position.vector.x;
    localPoint.y = solverBody->position.vector.y;
    localPoint.z = solverBody->position.vector.z;
    localPoint.w = 1.0f;
    x3_xglVectorMulMat(&localPoint, plane->toLocal, &localPoint);
    if (localPoint.y < 0.0f) {
        localPoint.y = 0.0f;
        if (localPoint.x == 0.0f && localPoint.z == 0.0f) {
            localPoint.x = 0.0001f;
        }
        x3_xglVectorMulMat(&localPoint, plane->toWorld, &localPoint);
        solverBody->position.vector.x = localPoint.x;
        solverBody->position.vector.y = localPoint.y;
        solverBody->position.vector.z = localPoint.z;
    }
}

/* Pushes the body out of every plane of the collision set (its own plane entries), then of the global planes:
 * their count is word 1 and the entries start at word 84. */
void x3_tiGlobalCollPushOutPlanes(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                  TiSolverState *solverBody) {
    TiGlobalCollPlane *plane;
    u32 planeIndex;

    if (collisionSet != 0) {
        plane = (TiGlobalCollPlane *)((unsigned char *)collisionSet + collisionSet->planeEntriesOffset);
        planeIndex = 0;
        if (collisionSet->planeCount != 0) {
            do {
                x3_tiGlobalCollPushOutPlane(plane, dynamicsNode, solverBody);
                plane++;
                planeIndex++;
            } while (planeIndex < collisionSet->planeCount);
        }
    }
    planeIndex = 0;
    if (TI_GLOBAL_COLL_STATE->planeCount != 0) {
        do {
            x3_tiGlobalCollPushOutPlane(TI_GLOBAL_COLL_STATE->planes + planeIndex, dynamicsNode, solverBody);
            planeIndex++;
        } while (planeIndex < TI_GLOBAL_COLL_STATE->planeCount);
    }
}

/* Pushes the body out of one cylinder: its position is taken into the cylinder space with toLocal; inside the half
 * height and the radius, the horizontal distance is pulled back to the radius and the point is mapped back with
 * toWorld. */
void x3_tiGlobalCollPushOutCylinder(TiGlobalCollCylinder *cylinder, void *unused1, TiSolverState *solverBody) {
    Vector4 localPoint;
    float radialDistance;

    localPoint.x = solverBody->position.vector.x;
    localPoint.y = solverBody->position.vector.y;
    localPoint.z = solverBody->position.vector.z;
    localPoint.w = 1.0f;
    x3_xglVectorMulMat(&localPoint, cylinder->toLocal, &localPoint);
    if (__builtin_fabsf(localPoint.y) < cylinder->halfHeight) {
        radialDistance = localPoint.x;
        radialDistance = radialDistance * localPoint.x;
        radialDistance = radialDistance + localPoint.z * localPoint.z;
        radialDistance = zgs_console_sqrt(radialDistance);
        if (radialDistance < cylinder->radius) {
            if (radialDistance == 0.0f) {
                radialDistance = 0.0000001f;
            }
            radialDistance = 1.0f / radialDistance;
            localPoint.x = localPoint.x * radialDistance * cylinder->radius;
            localPoint.z = localPoint.z * radialDistance * cylinder->radius;
            x3_xglVectorMulMat(&localPoint, cylinder->toWorld, &localPoint);
            solverBody->position.vector.x = localPoint.x;
            solverBody->position.vector.y = localPoint.y;
            solverBody->position.vector.z = localPoint.z;
        }
    }
}

/* Pushes the body out of every cylinder of the collision set (its own cylinder entries), then of the global
 * cylinders: their count is word 2 and the entries start at word 404. */
void x3_tiGlobalCollPushOutCylinders(TiGlobalCollSet *collisionSet, TiHrcDynamics *dynamicsNode,
                                     TiSolverState *solverBody) {
    TiGlobalCollCylinder *cylinder;
    u32 cylinderIndex;

    if (collisionSet != 0) {
        cylinder = (TiGlobalCollCylinder *)((unsigned char *)collisionSet + collisionSet->cylinderEntriesOffset);
        cylinderIndex = 0;
        if (collisionSet->cylinderCount != 0) {
            do {
                x3_tiGlobalCollPushOutCylinder(cylinder, dynamicsNode, solverBody);
                cylinder++;
                cylinderIndex++;
            } while (cylinderIndex < collisionSet->cylinderCount);
        }
    }
    cylinderIndex = 0;
    if (TI_GLOBAL_COLL_STATE->cylinderCount != 0) {
        do {
            x3_tiGlobalCollPushOutCylinder(TI_GLOBAL_COLL_STATE->records.cylinders + cylinderIndex, dynamicsNode,
                                           solverBody);
            cylinderIndex++;
        } while (cylinderIndex < TI_GLOBAL_COLL_STATE->cylinderCount);
    }
}

/* Solves one body against the shapes of the current collision set: the three solver passes take the handle, the
 * node and the body in turn. */
void x3_tiGlobalCollSolveBody(TiHrcDynamics *dynamicsNode, TiSolverState *solverBody) {
    TiGlobalCollSet *collisionSet;

    collisionSet = x3_tiGlobalCollGetHandle();
    if (dynamicsNode == 0) {
        x3_assertFailed("pNode", "TiGlobalColl.euc.c", 197);
    }
    x3_tiGlobalCollPushOutSpheres(collisionSet, dynamicsNode, solverBody);
    x3_tiGlobalCollPushOutPlanes(collisionSet, dynamicsNode, solverBody);
    x3_tiGlobalCollPushOutCylinders(collisionSet, dynamicsNode, solverBody);
}

/* Reads one sphere record from the sample stream: the radius, then the centre (four sampled words). */
static void tiGlobalCollSampleSphere(int sampleMode, unsigned char *sampleParam, TiGlobalCollSphere *sphere) {
    f32 sampledBlock[4];

    x3_tiMotionReadAnimatedValues(sampledBlock, &sampleParam, sampleMode, 4);
    sphere->centre.x = sampledBlock[1];
    sphere->centre.y = sampledBlock[2];
    sphere->centre.z = sampledBlock[3];
    sphere->radius = sampledBlock[0];
}

/* Reads one transform record from the sample stream: the translate, then the rotations Z, Y and X; matrices[0]
 * receives the current matrix and matrices[1] its inverse. */
static void tiGlobalCollSamplePlane(int sampleMode, unsigned char *sampleParam, Matrix4 *matrices) {
    f32 sampledBlock[8];

    x3_tiMotionReadAnimatedValues(sampledBlock, &sampleParam, sampleMode, 6);
    x3_xglCurSetTranslate(&sampledBlock[0]);
    x3_xglCurMulRotateZ(sampledBlock[5]);
    x3_xglCurMulRotateY(sampledBlock[4]);
    x3_xglCurMulRotateX(sampledBlock[3]);
    x3_xglCurMatrixGet(matrices[0]);
    x3_xglMatrixInverse(matrices[1], matrices[0]);
}

/* Builds the cell's current matrix from the sampled translate, rotation and scale, then its inverse. */
static void tiTransformCellBuild(int sampleMode, unsigned char *sampleParam, TiTransformCell *cell) {
    TiSampleBlock sampledBlock;
    TiVector3 scale;
    TiVector3 sample;

    x3_tiMotionReadAnimatedValues(&sampledBlock.scaleX, &sampleParam, sampleMode, 9);
    x3_xglCurSetTranslate(&sampledBlock.translate.x);
    x3_xglCurMulRotateZ(sampledBlock.rotate.z);
    x3_xglCurMulRotateY(sampledBlock.rotate.y);
    x3_xglCurMulRotateX(sampledBlock.rotate.x);
    sample.x = sampledBlock.scaleX;
    sample.y = 1.0f;
    sample.z = sampledBlock.scaleZ;
    scale = sample;
    x3_xglCurMulScaleXYZ(&scale.x);
    x3_xglCurMatrixGet(cell->matrix);
    x3_xglMatrixInverse(cell->inverse, cell->matrix);
    cell->unitWeight = 1.0f;
    cell->reservedZero = 0.0f;
    cell->blend = sampledBlock.blend;
}

/* The head of a collision file (collision set of an actor): the entry count at +0xC, the entry kinds from +0x10 and the
 * byte offsets of the entry data from the file start from +0x90. The bytes stay as loaded, the offsets are added to the
 * file start. */
typedef struct TiGlobalCollFileHead {
    unsigned char unmodeled_00[12];
    int entryCount;      /* +0x0C */
    int entryKinds[32];  /* +0x10 */
    int entryOffsets[1]; /* +0x90 */
} TiGlobalCollFileHead;

/* Fills the global tables from the entries of the collision set: the three counts are reset, then kind 54 appends a
 * sphere, 55 a plane and 56 a transform cell, in entry order. A table that is full ignores further entries (the
 * original wrote past the end of the table into the next one). */
void x3_tiGlobalCollBuildTables(unsigned char *collisionSet, int sampleMode) {
    TiGlobalCollState *globalState;
    const TiGlobalCollFileHead *head;
    int entryIndex;
    unsigned char *entryData;

    globalState = TI_GLOBAL_COLL_STATE;
    globalState->sphereCount = 0;
    globalState->planeCount = 0;
    globalState->cylinderCount = 0;
    if (collisionSet == 0) {
        return;
    }
    head = (const TiGlobalCollFileHead *)collisionSet;
    for (entryIndex = 0; entryIndex < head->entryCount; entryIndex++) {
        entryData = collisionSet + head->entryOffsets[entryIndex];
        switch (head->entryKinds[entryIndex]) {
        case 54:
            /* The original wrote an eleventh sphere into the plane table. */
            if (globalState->sphereCount < TI_GLOBAL_COLL_SPHERE_MAX) {
                tiGlobalCollSampleSphere(sampleMode, entryData, &globalState->spheres[globalState->sphereCount++]);
            } else {
                X3_ORIGINAL_DEFECT(B2, "global collision sphere table full, entry left out");
            }
            break;
        case 55:
            /* The original wrote an eleventh plane into the cylinder table. */
            if (globalState->planeCount < TI_GLOBAL_COLL_PLANE_MAX) {
                tiGlobalCollSamplePlane(sampleMode, entryData,
                                        (Matrix4 *)&globalState->planes[globalState->planeCount++]);
            } else {
                X3_ORIGINAL_DEFECT(B2, "global collision plane table full, entry left out");
            }
            break;
        case 56:
            /* The original wrote a thirteenth cylinder past the state block. */
            if (globalState->cylinderCount < TI_GLOBAL_COLL_CYLINDER_MAX) {
                tiTransformCellBuild(sampleMode, entryData, &globalState->records.cells[globalState->cylinderCount++]);
            } else {
                X3_ORIGINAL_DEFECT(B2, "global collision cylinder table full, entry left out");
            }
            break;
        }
    }
}

/* The global collision state: zero at load. */
TiGlobalCollState x3_gTiGlobalCollState;

/* Handle of the global collision set, read by tiGlobalCollGetHandle in src/main/TiDynamicsColl.c. */
TiGlobalCollSet *x3_tiGlobalCollHandle = 0;
