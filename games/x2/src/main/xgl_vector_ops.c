#include "common.h"
#include "main/xgl_vector_ops.h"
#include "main/xenoActor.h"
#include "main/TiMRPackage.h"
#include "shared.h"
#include "quadword.h"

/* One dynamics record of the HRC data: 0xB0 bytes, then 16 bytes per vector counted by vectorCount (the sphere,
 * matrix and capsule counts of TiHrcDynamics). */
typedef struct TiHrcDynamicsRecord {
    unsigned char unmodeled_00[0x1C];
    int vectorCount[3];
    unsigned char unmodeled_28[0x80 - 0x28];
    Vector4 rows[3]; /* +0x80..+0xB0: copied into each node */
} TiHrcDynamicsRecord;

/* Builds the node list of the package from its HRC data; nodes is the output buffer, stored at +0xEC (dynMat). */
void x2_tiMRPackageFillNodes(TiMRPackage *pMRPackage, TiDynamicsOut *nodes) {
    TiHrcData *hrc;
    TiHrcDynamicsRecord *dynamics;
    TiDynamicsOut *node;
    unsigned int i;
    Vector4 *vectorBlock;

    pMRPackage->dynMat = nodes;
    if (nodes != 0) {
        hrc = pMRPackage->hrcData;
        i = 0;
        dynamics = (TiHrcDynamicsRecord *)((unsigned char *)hrc + hrc->dynamicsOffset);
        if (hrc->dynamicsCount != 0) {
            node = nodes;
            do {
                QuadwordCopy(&node->position, &dynamics->rows[1]);
                QuadwordCopy(node->previous_position, &dynamics->rows[0]);
                QuadwordCopy(&node->velocity, &dynamics->rows[2]);
                i++;
                node->node = (TiHrcDynamics *)dynamics;
                node->gust = 1.0f;
                node++;
                vectorBlock = (Vector4 *)(dynamics + 1);
                dynamics = (TiHrcDynamicsRecord *)(vectorBlock + (dynamics->vectorCount[0] + dynamics->vectorCount[1] +
                                                                  dynamics->vectorCount[2]));
            } while (i < pMRPackage->hrcData->dynamicsCount);
        }
    }
}

#include "main/xgl_cur_matrix.h"

/* Converts the source value (range[0]) of a motion state to the float at +8 of the state. */
void x2_XenoActorConvertSourceRecord(XenoMotionState *record) {
    record->frame = (f32)record->range[0];
}

void x2_xglVectorCopy_00292E28(Vector4 *destination, const Vector4 *source) {
    *destination = *source;
}

/* Adds the xyz parts of two vectors; w is taken from the first operand. */
void x2_xglVectorAddXYZ_00292E38(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 result;

    result.x = first->x + second->x;
    result.y = first->y + second->y;
    result.z = first->z + second->z;
    result.w = first->w;
    *destination = result;
}

/* Subtracts the xyz parts of two vectors; w is taken from the minuend. */
void x2_xglVectorSubXYZ_00292E58(Vector4 *destination, const Vector4 *minuend, const Vector4 *subtrahend) {
    Vector4 result;

    result.x = minuend->x - subtrahend->x;
    result.y = minuend->y - subtrahend->y;
    result.z = minuend->z - subtrahend->z;
    result.w = minuend->w;
    *destination = result;
}

/* Component-wise product of two vectors. */
void x2_xglVectorMul_00292E78(Vector4 *destination, const Vector4 *first, const Vector4 *second) {
    Vector4 result;

    result.x = first->x * second->x;
    result.y = first->y * second->y;
    result.z = first->z * second->z;
    result.w = first->w * second->w;
    *destination = result;
}

/* The vector's x, y and z scaled to length 1. w stays. */
void x2_xglVectorNormal_00292E90(Vector4 *destination, const Vector4 *source) {
    Vector4 result = *source;
    float square = source->x * source->x;
    float scale;

    square = square + source->y * source->y;
    square = square + source->z * source->z;
    scale = zgs_console_div(1.0f, zgs_console_library_sqrt(square));
    result.x = result.x * scale;
    result.y = result.y * scale;
    result.z = result.z * scale;
    *destination = result;
}

/* Copies four vectors (a 4x4 matrix). */
void x2_xglMatrixCopy_00292EB8(Vector4 *destination, const Vector4 *source) {
    memmove(destination, source, 4 * sizeof(Vector4));
}

extern Matrix4 x2_tiVu0IdentityMatrix;

/* Makes the data matrix tiVu0IdentityMatrix the current matrix. */
void x2_tiVu0LoadIdentityMatrix(void) {
    x2_xglCurMatrixSet(x2_tiVu0IdentityMatrix);
}

Matrix4 x2_tiVu0IdentityMatrix = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
