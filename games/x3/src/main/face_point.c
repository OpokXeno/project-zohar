#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/xgl_2.h"
#include "quadword.h"

/*
 * One culling volume: the position, rotation and scale culling_matrix reads,
 * the transform it builds from them, and the four corners it derives; then
 * the five occlusion planes and the nearest corner depth setup_occlusion
 * builds and check_occlusion reads (0x160 bytes, the map's volume stride).
 */
typedef struct CullingVolume {
    Vector4 position;
    Vector4 rotation;
    Vector4Elements scale;
    Vector4 normalizedDirection;
    Matrix4 transform;
    Matrix4 inverseTransform;
    Vector4 cullingCorners[4];
    Vector4 occlusionPlanes[5];
    float occlusionDepth;
    unsigned char unmodeled_154[12];
} CullingVolume;

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackInverse(void);
void x3_xglMatrixStackTrans(const Vector4 *vector);
void x3_xglMatrixStackScale(const Vector4 *vector);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
extern const AlignedVector4 x3_cullingForwardAxisVector;
extern const AlignedVector4 x3_cullingCornerLowerLeftVector;
extern const AlignedVector4 x3_cullingCornerLowerRightVector;
extern const AlignedVector4 x3_cullingCornerUpperRightVector;
extern const AlignedVector4 x3_cullingCornerUpperLeftVector;

/* xglCullingVolumeSetup: builds the volume transform from its position, rotation and scale, then the four corners. */
void x3_xglCullingVolumeSetup(CullingVolume *volume) {
    AlignedVector4 forwardAxis;
    AlignedVector4 lowerLeft;
    AlignedVector4 lowerRight;
    AlignedVector4 upperRight;
    AlignedVector4 upperLeft;

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackTrans(&volume->position);
    x3_xglMatrixStackRotZ(volume->rotation.z);
    x3_xglMatrixStackRotY(volume->rotation.y);
    x3_xglMatrixStackRotX(volume->rotation.x);
    x3_xglMatrixStackScale(&volume->scale.vector);
    x3_xglMatrixStackSave(volume->transform);
    x3_xglMatrixStackInverse();
    x3_xglMatrixStackSave(volume->inverseTransform);
    forwardAxis = x3_cullingForwardAxisVector;
    Vu0ApplyMatrix33XYZ(&volume->normalizedDirection, &volume->transform, &forwardAxis);
    x3_xglVectorNormal(&volume->normalizedDirection, &volume->normalizedDirection);
    lowerLeft = x3_cullingCornerLowerLeftVector;
    lowerRight = x3_cullingCornerLowerRightVector;
    upperRight = x3_cullingCornerUpperRightVector;
    upperLeft = x3_cullingCornerUpperLeftVector;
    Vu0ApplyMatrixXYZ(&volume->cullingCorners[0], &volume->transform, &lowerLeft);
    Vu0ApplyMatrixXYZ(&volume->cullingCorners[1], &volume->transform, &lowerRight);
    Vu0ApplyMatrixXYZ(&volume->cullingCorners[2], &volume->transform, &upperRight);
    Vu0ApplyMatrixXYZ(&volume->cullingCorners[3], &volume->transform, &upperLeft);
}

typedef int s32;

/* Per-volume display hook: its body is empty; xglCullingMapDisp passes each volume record to it. */
void x3_xglCullingVolumeDisplay(void *volumeRecord) {}

/* VU0 line-plane intersection: stores in hitPoint where the line lineStart..lineEnd meets the plane through planePoint
 * with normal planeNormal. */
void x3__FacePoint(void *hitPoint, void *lineStart, void *lineEnd, void *planeNormal, void *planePoint) {
    __asm__ __volatile__("lqc2 vf22, 0(%0)" : : "r"(planeNormal) : "memory");
    __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(lineStart) : "memory");
    __asm__ __volatile__("lqc2 vf21, 0(%0)" : : "r"(lineEnd) : "memory");
    __asm__ __volatile__("lqc2 vf23, 0(%0)" : : "r"(planePoint) : "memory");
    __asm__ __volatile__("vmulw.xyz vf14, vf22, vf22w" : : : "memory");
    __asm__ __volatile__("vmulw.xyz vf14, vf14, vf20w" : : : "memory");
    __asm__ __volatile__("vadd.xyz vf23, vf23, vf14" : : : "memory");
    __asm__ __volatile__("vaddx.x vf10, vf0, vf22x" : : : "memory");
    __asm__ __volatile__("vaddy.x vf11, vf0, vf22y" : : : "memory");
    __asm__ __volatile__("vaddz.x vf12, vf0, vf22z" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf19, vf21, vf20" : : : "memory");
    __asm__ __volatile__("vmulax.x ACC, vf10, vf21x" : : : "memory");
    __asm__ __volatile__("vmadday.x ACC, vf11, vf21y" : : : "memory");
    __asm__ __volatile__("vmaddz.x vf17, vf12, vf21z" : : : "memory");
    __asm__ __volatile__("vmulax.x ACC, vf10, vf19x" : : : "memory");
    __asm__ __volatile__("vmadday.x ACC, vf11, vf19y" : : : "memory");
    __asm__ __volatile__("vmaddz.x vf18, vf12, vf19z" : : : "memory");
    __asm__ __volatile__("vmulax.x ACC, vf10, vf23x" : : : "memory");
    __asm__ __volatile__("vmadday.x ACC, vf11, vf23y" : : : "memory");
    __asm__ __volatile__("vmaddz.x vf16, vf12, vf23z" : : : "memory");
    __asm__ __volatile__("vdiv Q, vf0w, vf18x" : : : "memory");
    __asm__ __volatile__("vsub.x vf16, vf17, vf16" : : : "memory");
    __asm__ __volatile__("vwaitq" : : : "memory");
    __asm__ __volatile__("vmulq.x vf16, vf16, Q" : : : "memory");
    __asm__ __volatile__("vmulx.xyz vf15, vf19, vf16x" : : : "memory");
    __asm__ __volatile__("vsub.xyz vf15, vf21, vf15" : : : "memory");
    __asm__ __volatile__("sqc2 vf15, 0(%0)" : : "r"(hitPoint) : "memory");
}

void x3_xglVectorScaleXYZ(Vector4 *scaledVector, const Vector4 *vector, float scale);

/* Side test of a line against planePoint: the line is offset by the plane normal (scaled by the w components), then the
 * dot product of its delta with the point offset from its start is returned. */
float x3__CheckLine(const Vector4 *offsetStart, const Vector4 *offsetEnd, const Vector4 *endpointStart,
                 const Vector4 *endpointEnd, const Vector4 *planePoint, const Vector4 *planeNormal) {
    Vector4 adjustedStart;
    Vector4 adjustedEnd;
    Vector4 endpointDelta;
    Vector4 pointFromStart;
    Vector4 normalOffset;

    x3_xglVectorScaleXYZ(&normalOffset, planeNormal, planeNormal->w * planePoint->w * 0.5f);
    x3_xglVectorScaleXYZ(&adjustedStart, offsetStart, planePoint->w * 0.5f);
    x3_xglVectorScaleXYZ(&adjustedEnd, offsetEnd, planePoint->w * 0.5f);
    Vu0SubVectorXYZ(&adjustedStart, endpointStart, &adjustedStart);
    Vu0SubVectorXYZ(&adjustedEnd, endpointEnd, &adjustedEnd);
    Vu0AddVectorXYZ(&adjustedStart, &adjustedStart, &normalOffset);
    Vu0AddVectorXYZ(&adjustedEnd, &adjustedEnd, &normalOffset);
    Vu0SubVectorXYZ(&endpointDelta, &adjustedEnd, &adjustedStart);
    Vu0SubVectorXYZ(&pointFromStart, planePoint, &adjustedStart);
    return endpointDelta.x * pointFromStart.x + endpointDelta.y * pointFromStart.y + endpointDelta.z * pointFromStart.z;
}

void x3_xglVectorOuter(Vector4 *destination, const Vector4 *left, const Vector4 *right);

/* Plane through origin, firstPoint and secondPoint: the unit normal of (first - origin) x (second - origin), and w =
 * -dot(normal, origin). */
void x3_plane_from_points(const Vector4 *origin, const Vector4 *firstPoint, const Vector4 *secondPoint, Vector4 *plane) {
    Vector4 originToFirst;
    Vector4 originToSecond;
    Vector4 normal;

    originToFirst.x = firstPoint->x - origin->x;
    originToFirst.y = firstPoint->y - origin->y;
    originToFirst.z = firstPoint->z - origin->z;
    originToSecond.x = secondPoint->x - origin->x;
    originToSecond.y = secondPoint->y - origin->y;
    originToSecond.z = secondPoint->z - origin->z;
    x3_xglVectorOuter(&normal, &originToFirst, &originToSecond);
    x3_xglVectorNormal(&normal, &normal);
    plane->x = normal.x;
    plane->y = normal.y;
    plane->z = normal.z;
    plane->w = -(normal.x * origin->x + normal.y * origin->y + normal.z * origin->z);
}

/* Moves the volume corners into camera space, keeps the nearest depth and builds the five occlusion planes
 * (front face, then the four sides through the eye), wound so the front plane faces the camera. */
void x3_setup_occlusion(CullingVolume *volume, XglCamera *camera) {
    AlignedVector4 lowerLeftCamera;
    AlignedVector4 lowerRightCamera;
    AlignedVector4 upperRightCamera;
    AlignedVector4 upperLeftCamera;
    AlignedVector4 eye;

    Vu0ApplyMatrixXYZ(&lowerLeftCamera, &camera->travel.inverseTransform, &volume->cullingCorners[0]);
    Vu0ApplyMatrixXYZ(&lowerRightCamera, &camera->travel.inverseTransform, &volume->cullingCorners[1]);
    Vu0ApplyMatrixXYZ(&upperRightCamera, &camera->travel.inverseTransform, &volume->cullingCorners[2]);
    Vu0ApplyMatrixXYZ(&upperLeftCamera, &camera->travel.inverseTransform, &volume->cullingCorners[3]);

    lowerLeftCamera.z = lowerLeftCamera.z * -1.0f;
    lowerRightCamera.z = lowerRightCamera.z * -1.0f;
    upperRightCamera.z = upperRightCamera.z * -1.0f;
    upperLeftCamera.z = upperLeftCamera.z * -1.0f;

    volume->occlusionDepth = lowerLeftCamera.z;
    if (lowerRightCamera.z < volume->occlusionDepth) {
        volume->occlusionDepth = lowerRightCamera.z;
    }
    if (upperRightCamera.z < volume->occlusionDepth) {
        volume->occlusionDepth = upperRightCamera.z;
    }
    if (upperLeftCamera.z < volume->occlusionDepth) {
        volume->occlusionDepth = upperLeftCamera.z;
    }

    QuadwordZero(&eye);
    x3_plane_from_points(&lowerLeftCamera, &lowerRightCamera, &upperRightCamera, &volume->occlusionPlanes[0]);
    if (0.0f < volume->occlusionPlanes[0].w) {
        x3_plane_from_points(&eye, &lowerLeftCamera, &lowerRightCamera, &volume->occlusionPlanes[1]);
        x3_plane_from_points(&eye, &lowerRightCamera, &upperRightCamera, &volume->occlusionPlanes[2]);
        x3_plane_from_points(&eye, &upperRightCamera, &upperLeftCamera, &volume->occlusionPlanes[3]);
        x3_plane_from_points(&eye, &upperLeftCamera, &lowerLeftCamera, &volume->occlusionPlanes[4]);
    } else {
        x3_plane_from_points(&upperRightCamera, &lowerRightCamera, &lowerLeftCamera, &volume->occlusionPlanes[0]);
        x3_plane_from_points(&eye, &lowerRightCamera, &lowerLeftCamera, &volume->occlusionPlanes[1]);
        x3_plane_from_points(&eye, &upperRightCamera, &lowerRightCamera, &volume->occlusionPlanes[2]);
        x3_plane_from_points(&eye, &upperLeftCamera, &upperRightCamera, &volume->occlusionPlanes[3]);
        x3_plane_from_points(&eye, &lowerLeftCamera, &upperLeftCamera, &volume->occlusionPlanes[4]);
    }
}

/* check_occlusion: tests a point against the volume's depth bound and its five occlusion planes. */
s32 x3_check_occlusion(CullingVolume *volume, XglCamera *camera, const Vector4 *point) {
    float distance;
    AlignedVector4 cameraPoint;

    Vu0ApplyMatrixXYZ(&cameraPoint, &camera->travel.inverseTransform, point);
    cameraPoint.z = cameraPoint.z * -1.0f;
    distance = cameraPoint.z - cameraPoint.w;
    if (volume->occlusionDepth > distance) {
        return 0;
    }
    if (cameraPoint.x * volume->occlusionPlanes[0].x + cameraPoint.y * volume->occlusionPlanes[0].y +
            cameraPoint.z * volume->occlusionPlanes[0].z + volume->occlusionPlanes[0].w >
        -cameraPoint.w) {
        return 0;
    }
    if (cameraPoint.x * volume->occlusionPlanes[1].x + cameraPoint.y * volume->occlusionPlanes[1].y +
            cameraPoint.z * volume->occlusionPlanes[1].z + volume->occlusionPlanes[1].w >
        -cameraPoint.w) {
        return 0;
    }
    if (cameraPoint.x * volume->occlusionPlanes[2].x + cameraPoint.y * volume->occlusionPlanes[2].y +
            cameraPoint.z * volume->occlusionPlanes[2].z + volume->occlusionPlanes[2].w >
        -cameraPoint.w) {
        return 0;
    }
    if (cameraPoint.x * volume->occlusionPlanes[3].x + cameraPoint.y * volume->occlusionPlanes[3].y +
            cameraPoint.z * volume->occlusionPlanes[3].z + volume->occlusionPlanes[3].w >
        -cameraPoint.w) {
        return 0;
    }
    if (cameraPoint.x * volume->occlusionPlanes[4].x + cameraPoint.y * volume->occlusionPlanes[4].y +
            cameraPoint.z * volume->occlusionPlanes[4].z + volume->occlusionPlanes[4].w >
        -cameraPoint.w) {
        return 0;
    }
    return 1;
}

extern s32 x3_gCullingSuspended;

typedef struct CullingMapRecord {
    unsigned char unmodeled_00[0x8];
    s32 volumeFlags;
    unsigned char unmodeled_0C[0x4];
    char query[0x100 - 0x10]; /* +0x10: the map name strcmp compares and the load copies */
    s32 volumeBlockOffset;    /* +0x100: the CullingVolumeBlock, from the record start */
    s32 volumeBlockPresent;   /* +0x104: nonzero when the record has one */
    unsigned char unmodeled_108[0x160 - 0x108];
} CullingMapRecord;

/* The volumes of a culling map record: the count, then the volumes in the map's layout. */
typedef struct CullingVolumeBlock {
    unsigned char unmodeled_00[0x8];
    s32 volumeCount; /* +0x08 */
    unsigned char unmodeled_0C[0x4];
    CullingVolume volumes[1]; /* +0x10: volumeCount of them */
} CullingVolumeBlock;

typedef struct CullingMap {
    char name[0x20]; /* the loaded map's name (empty after xglCullingMapClear) */
    CullingVolume volumes[10];
    s32 volumeCount;
    s32 *volumeIndexList; /* +0xDE4: a list of up to 12 indices ended by a negative one (xglCullingIndexListScan) */
    unsigned char unmodeled_0DE8[8];
} CullingMap;

extern CullingMap x3_gCullingVolumeTable[];

/* Nonzero when the point is hidden behind one of the map's culling volumes (0 while culling is suspended,
 * gCullingSuspended set). */
s32 x3_xglCullingCheck(XglCamera *camera, const Vector4 *point) {
    s32 index = 0;
    s32 result = 0;

    if (x3_gCullingSuspended == 0) {
        index = 0;
        while (index < x3_gCullingVolumeTable->volumeCount) {
            x3_setup_occlusion(&x3_gCullingVolumeTable->volumes[index], camera);
            result = x3_check_occlusion(&x3_gCullingVolumeTable->volumes[index], camera, point);
            if (result != 0) {
                break;
            }
            index++;
        }
    }
    return result;
}

/* Returns the number of culling volumes of the loaded map (not a setting). */
s32 x3_xglCullingVolumeCount(void) {
    return x3_gCullingVolumeTable->volumeCount;
}

/* Walks the index list at +0xDE4 up to its first negative entry (at most 12); the loop has no effect. */
void x3_xglCullingIndexListScan(void) {
    s32 index;

    if (x3_gCullingVolumeTable->volumeIndexList != 0) {
        for (index = 0; index < 12; index++) {
            if (x3_gCullingVolumeTable->volumeIndexList[index] < 0) {
                break;
            }
        }
    }
}

/* Clears the loaded map: culling off, no volumes, an empty name and no index list. */
void x3_xglCullingMapClear(void) {
    CullingMap *map = x3_gCullingVolumeTable;

    x3_gCullingSuspended = 0;
    map->volumeCount = 0;
    map->name[0] = 0;
    map->volumeIndexList = 0;
}

typedef struct CullingMapEntry {
    const char *name;
    /* The loop tests these pointer fields only for nullness. */
    const float *entryCount;
    const s32 *source;
    unsigned char unmodeled_00C[4];
} CullingMapEntry;

/*
 * Declared as an incomplete array, not a scalar: a plain scalar extern would
 * be classified as small data and emit a single gp-relative load, but the
 * original site is two absolute hi/lo instructions.
 */
extern const CullingMapEntry x3_gCullingMapNameTable[];

/*
 * Finds a named culling-map entry in the current map table and returns its
 * index or minus one. The table ends at the first row with entryCount and
 * source both zero.
 */
s32 x3_check_culling_map(const char *name) {
    s32 foundRowIndex = -1;
    s32 rowIndex;

    for (rowIndex = 0; x3_gCullingMapNameTable[rowIndex].entryCount != 0 || x3_gCullingMapNameTable[rowIndex].source != 0;
         rowIndex++) {
        if (strcmp((void *)x3_gCullingMapNameTable[rowIndex].name, (void *)name) == 0) {
            foundRowIndex = rowIndex;
            break;
        }
    }
    return foundRowIndex;
}

/* volumeFlags bits of a record whose map is loaded (the record query tests the same bits). */
#define CULLING_RECORD_LOADABLE 0x81

/* Returns the record flags test (CULLING_RECORD_LOADABLE). When the loaded map name equals the record query, the map is
 * cleared through xglCullingMapClear, and the returned value is then whatever that void call leaves. */
s32 x3_xglCullingRecordQuery(CullingMapRecord *volumeRecord) {
    s32 queryResult;

    queryResult = volumeRecord->volumeFlags & CULLING_RECORD_LOADABLE;
    if (queryResult != 0) {
        queryResult = strcmp(x3_gCullingVolumeTable, volumeRecord->query);
        if (queryResult == 0) {
            /* xglCullingMapClear returns void; the call through this type is what the original emits. */
            queryResult = ((s32 (*)())x3_xglCullingMapClear)();
        }
    }
    return queryResult;
}

/* The load turns each record volume about x by a quarter turn and halves its scale, the record's
 * y and z scales swapped. */
#define CULLING_LOAD_ROTATION_X 1.5707964f /* pi / 2 */
#define CULLING_LOAD_ROTATION_Y 0.0f
#define CULLING_LOAD_ROTATION_Z 0.0f
#define CULLING_LOAD_SCALE 0.5f


/* Loads the map of an active record: its name, then each of its volumes (rotated and scaled for the
 * map) appended to the map and set up. */
void x3_xglCullingMapLoad(CullingMapRecord *mapRecord) {
    CullingVolumeBlock *volumeBlock;
    CullingVolume *volumes;
    CullingVolume *volume;
    s32 index;

    if (mapRecord->volumeFlags & CULLING_RECORD_LOADABLE) {
        x3_gCullingVolumeTable->volumeCount = 0;
        strcpy(x3_gCullingVolumeTable->name, mapRecord->query);
        if (mapRecord->volumeBlockPresent != 0) {
            volumeBlock = (CullingVolumeBlock *)((unsigned char *)mapRecord + mapRecord->volumeBlockOffset);
            volumes = volumeBlock->volumes;
            for (index = 0; index < volumeBlock->volumeCount; index++) {
                volume = &x3_gCullingVolumeTable->volumes[x3_gCullingVolumeTable->volumeCount];
                volume->position.x = volumes[index].position.x;
                volume->position.y = volumes[index].position.y;
                volume->position.z = volumes[index].position.z;
                volume->position.w = 1.0f;
                volume->rotation.x = volumes[index].rotation.x + CULLING_LOAD_ROTATION_X;
                volume->rotation.y = volumes[index].rotation.y + CULLING_LOAD_ROTATION_Y;
                volume->rotation.z = volumes[index].rotation.z + CULLING_LOAD_ROTATION_Z;
                volume->scale.vector.x = volumes[index].scale.vector.x * CULLING_LOAD_SCALE;
                volume->scale.vector.y = volumes[index].scale.vector.z * CULLING_LOAD_SCALE;
                volume->scale.vector.z = volumes[index].scale.vector.y * CULLING_LOAD_SCALE;
                volume->scale.vector.w = 1.0f;
                x3_xglCullingVolumeSetup(&x3_gCullingVolumeTable->volumes[x3_gCullingVolumeTable->volumeCount]);
                x3_gCullingVolumeTable->volumeCount++;
            }
        }
    }
}

extern const float x3_cullingBaseVolume[9];

/* Appends the base volume (cullingBaseVolume: position 0, rotation 0, scale 1) to the map while there is room. */
void x3_xglCullingMapCreate(void) {
    CullingMap *map = x3_gCullingVolumeTable;
    const float *baseValues = x3_cullingBaseVolume;
    CullingVolume *volumes = map->volumes;
    CullingVolume *volume = &volumes[map->volumeCount];

    if (map->volumeCount < 10) {
        volume->position.x = baseValues[0];
        volume->position.y = baseValues[1];
        volume->position.z = baseValues[2];
        volume->position.w = 1.0f;
        volume->rotation.x = baseValues[3];
        volume->rotation.y = baseValues[4];
        volume->rotation.z = baseValues[5];
        volume->scale.vector.x = baseValues[6];
        volume->scale.vector.y = baseValues[7];
        volume->scale.vector.z = baseValues[8];
        volume->scale.vector.w = 1.0f;
        x3_xglCullingVolumeSetup(volume);
        map->volumeCount++;
    }
}

/* Passes each volume of the loaded map (CULLING_VOLUME_STRIDE bytes apart) to xglCullingVolumeDisplay. */
#define CULLING_VOLUME_STRIDE 0x160
void x3_xglCullingMapDisp(void) {
    CullingMap *map = x3_gCullingVolumeTable;
    unsigned char *volumeRecord;
    s32 remaining;

    if (map->volumeCount > 0) {
        volumeRecord = (unsigned char *)map->volumes;
        for (remaining = map->volumeCount; remaining != 0; remaining--) {
            x3_xglCullingVolumeDisplay(volumeRecord);
            volumeRecord += CULLING_VOLUME_STRIDE;
        }
    }
}

/* Suspends culling: sets gCullingSuspended to 1, and xglCullingCheck returns 0 (nothing hidden) while it is set. */
void x3_xglCullingSuspend(void) {
    x3_gCullingSuspended = 1;
}

/* Resumes culling: sets gCullingSuspended to 0. */
void x3_xglCullingResume(void) {
    x3_gCullingSuspended = 0;
}

/* Empty; nml_model_set.c calls it. */
void x3_xglCullingIdleHook(void) {}

/* nml_model_set_045.c's visibility test: hidden behind a culling volume (see xglCullingCheck). The OR with a
 * zero result keeps the call a jal with its own return, as the original has it (episode II's
 * nmlModelCalcClipCulling); a plain return becomes a tail jump. */
int x3_xglCullingPollCheck(XglCamera *camera, Vector4 *sphere) {
    int result;

    result = 0;
    result = result | x3_xglCullingCheck(camera, sphere);
    return result;
}

/* VU0: rotates vector by the 3x3 part of matrix and stores the result in rotatedVector. */
void x3__ApplyMatrix33(void *rotatedVector, void *matrix, void *vector) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)" : : "r"(vector) : "memory");
    __asm__ __volatile__("lqc2 vf27, 0(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf28, 16(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf29, 32(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf30, 48(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("vmulax.xyz ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyz ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddz.xyz vf31, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("sqc2 vf31, 0(%0)" : : "r"(rotatedVector) : "memory");
}

/* VU0: transforms vector as a point by the 4x4 matrix and stores the result in transformedPoint. */
void x3_applyMatrixPoint(void *transformedPoint, void *matrix, void *vector) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)" : : "r"(vector) : "memory");
    __asm__ __volatile__("lqc2 vf27, 0(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf28, 16(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf29, 32(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("lqc2 vf30, 48(%0)" : : "r"(matrix) : "memory");
    __asm__ __volatile__("vmulax.xyz ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyz ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddaz.xyz ACC, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("vmaddw.xyz vf31, vf30, vf0w" : : : "memory");
    __asm__ __volatile__("sqc2 vf31, 0(%0)" : : "r"(transformedPoint) : "memory");
}

/* VU0: transforms vector by firstMatrix, then by secondMatrix, and stores the result in transformedPoint. */
void x3__ApplyMatrix2Mat(void *transformedPoint, void *firstMatrix, void *secondMatrix, void *vector) {
    __asm__ __volatile__("lqc2 vf31, 0(%0)" : : "r"(vector) : "memory");
    __asm__ __volatile__("lqc2 vf27, 0(%0)" : : "r"(firstMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf28, 16(%0)" : : "r"(firstMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf29, 32(%0)" : : "r"(firstMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf30, 48(%0)" : : "r"(firstMatrix) : "memory");
    __asm__ __volatile__("vmulax.xyz ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyz ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddaz.xyz ACC, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("vmaddw.xyz vf31, vf30, vf0w" : : : "memory");
    __asm__ __volatile__("lqc2 vf27, 0(%0)" : : "r"(secondMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf28, 16(%0)" : : "r"(secondMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf29, 32(%0)" : : "r"(secondMatrix) : "memory");
    __asm__ __volatile__("lqc2 vf30, 48(%0)" : : "r"(secondMatrix) : "memory");
    __asm__ __volatile__("vmulax.xyz ACC, vf27, vf31x" : : : "memory");
    __asm__ __volatile__("vmadday.xyz ACC, vf28, vf31y" : : : "memory");
    __asm__ __volatile__("vmaddaz.xyz ACC, vf29, vf31z" : : : "memory");
    __asm__ __volatile__("vmaddw.xyz vf31, vf30, vf0w" : : : "memory");
    __asm__ __volatile__("sqc2 vf31, 0(%0)" : : "r"(transformedPoint) : "memory");
}

/* Data of this file, in the order of the original sections. */
extern s32 x3_gCullingMapNameTerminator;
extern const char x3_packetFullMessage[];
extern const char x3_gCullingMapNames[13][16];

/* The names of the Episode II maps that have culling volumes (E2_*, the previous game's maps); each entry's two
   pointers only tell whether the row is empty, their targets are not data of this table. */
const CullingMapEntry x3_gCullingMapNameTable[] = {
    {&x3_gCullingMapNames[12][0], (const float *)(x3_packetFullMessage + 0x30), (const s32 *)(x3_packetFullMessage + 0x630)},
    {&x3_gCullingMapNames[11][0], (const float *)(x3_packetFullMessage + 0xa0), 0},
    {&x3_gCullingMapNames[10][0], (const float *)(x3_packetFullMessage + 0xe8), 0},
    {&x3_gCullingMapNames[9][0], (const float *)(x3_packetFullMessage + 0x130), 0},
    {&x3_gCullingMapNames[8][0], (const float *)(x3_packetFullMessage + 0x1c0), 0},
    {&x3_gCullingMapNames[7][0], (const float *)(x3_packetFullMessage + 0x208), 0},
    {&x3_gCullingMapNames[6][0], (const float *)(x3_packetFullMessage + 0x250), 0},
    {&x3_gCullingMapNames[5][0], (const float *)(x3_packetFullMessage + 0x298), 0},
    {&x3_gCullingMapNames[4][0], (const float *)(x3_packetFullMessage + 0x350), 0},
    {&x3_gCullingMapNames[3][0], (const float *)(x3_packetFullMessage + 0x408), 0},
    {&x3_gCullingMapNames[2][0], (const float *)(x3_packetFullMessage + 0x508), 0},
    {&x3_gCullingMapNames[1][0], (const float *)(x3_packetFullMessage + 0x578), 0},
    {&x3_gCullingMapNames[0][0], (const float *)(x3_packetFullMessage + 0x5e8), 0},
    {(const char *)&x3_gCullingMapNameTerminator, 0, 0}};

const char x3_gCullingMapNames[13][16] = {"E2_ELS04", "E2_SUI02", "E2_EXB06", "E2_EXB05", "E2_EXB02",
                                       "E2_RAV03", "E2_MID02", "E2_MIL02", "E2_VEC02", "E2_UMN01",
                                       "E2_DYU01", "E2_KUK06", "E2_MIL06"};

const float x3_cullingBaseVolume[9] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
const AlignedVector4 x3_cullingForwardAxisVector = {0.0f, 0.0f, 1.0f, 1.0f};
const AlignedVector4 x3_cullingCornerLowerLeftVector = {-1.0f, -1.0f, 0.0f, 1.0f};
const AlignedVector4 x3_cullingCornerLowerRightVector = {1.0f, -1.0f, 0.0f, 1.0f};
const AlignedVector4 x3_cullingCornerUpperRightVector = {1.0f, 1.0f, 0.0f, 1.0f};
const AlignedVector4 x3_cullingCornerUpperLeftVector = {-1.0f, 1.0f, 0.0f, 1.0f};
const float x3_gCullingPresetBoundsTable[10] = {0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 10.0f, 10.0f, 10.0f, 0.0f};

s32 x3_gCullingSuspended = 0;

/* The map: its name, then the volumes; volumeCount and volumeIndexList follow, and the last 8 bytes are not read. */
CullingMap x3_gCullingVolumeTable[1];