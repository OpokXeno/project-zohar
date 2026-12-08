#include "common.h"
#include "shared.h"
#include <math.h>
#include <string.h>
#include "main/vu0_matrix.h"
#include "engine/zgs_vec.h"

float x3_srsAtan2(float x, float y);

float x3_vu0CopyMatrixWithTranslation(Vector4 *dstMatrix, Matrix4 srcMatrix, Vector4 *translationRow, Vector4 *direction);
float x3_MMathCalcDist(const Vector4 *first, const Vector4 *second);

/* Copies a matrix: rows 0 to 2 from srcMatrix, row 3 from translationRow. The copy goes through the current matrix of
 * vu0_matrix.c, which keeps it. Returns the distance from translationRow to direction. */
float x3_vu0CopyMatrixWithTranslation(Vector4 *dstMatrix, Matrix4 srcMatrix, Vector4 *translationRow, Vector4 *direction) {
    float distance = x3_MMathCalcDist(translationRow, direction);

    memcpy(x3_vu0CurrentMatrix, srcMatrix, sizeof(Vector4) * 3);
    zgs_vec_store(x3_vu0CurrentMatrix[3], zgs_vec_load(translationRow));
    memcpy(dstMatrix, x3_vu0CurrentMatrix, sizeof(Matrix4));
    return distance;
}

#include "vu0_macro.h"
#include "main/m_math.h"

/* A key of a Hermite track: the point, then the key time (signed short at +12) and the curve-and-ease byte (curve type
 * in the low nibble, ease index in the high nibble) at +15. A time of MMATH_HERMITE_END ends the track. */
typedef struct MMathHermiteKey {
    float x;
    float y;
    float z;
    short time;
    unsigned char unmodeled_0E;
    unsigned char curveAndEase;
} MMathHermiteKey;

#define MMATH_HERMITE_END 0x1000

float x3_sefEaseCurve(int easeMode, float time, float duration);
void x3_MMathHermiteKeyNeighbors(const MMathHermiteKey *key, Vector4 **first, Vector4 **second, Vector4 **third,
                              Vector4 **fourth);
void x3_MMathCalcHermitePrm(Vector4 *tangent_start, Vector4 *tangent_end, const Vector4 *point_prev,
                         const Vector4 *point_start, const Vector4 *point_end, const Vector4 *point_next);
float *x3_MMathCalcHermite(float *outPoint, Vector4 *tangent_first, Vector4 *tangent_second, Vector4 *endpoint_first,
                        Vector4 *endpoint_second, float parameter);

/* The point of the Hermite track `keys` at `time`: the origin without keys, the first or last key's point outside
 * the keys, else the curve between the two keys around `time`. */
void x3_MMathEvalHermiteKeys(Vector4 *outPoint, MMathHermiteKey *keys, float time) {
    Vector4 tangent[2];
    Vector4 *points[4];
    MMathHermiteKey *trackStart;
    MMathHermiteKey *firstKey;
    MMathHermiteKey *nextKey;
    float parameter;
    int frame;
    int keySegment;
    int keyCount;
    int keyIndex;

    frame = time;
    trackStart = keys;
    keySegment = -1;
    keyIndex = 0;
    keyCount = 0;
    for (; *&keys[keyIndex].time != MMATH_HERMITE_END; keyIndex++) {
        if (frame < keys[keyIndex].time && keySegment < 0) {
            keySegment = keyIndex - 1;
        }
        keyCount++;
    }
    if (keyCount <= 0) {
        Vu0SetOrigin(outPoint);
        return;
    }
    if (keyCount == 1) {
        Vu0MMathCopyPoint(outPoint, trackStart);
        return;
    }
    if (frame < keys[0].time) {
        keyCount = 1;
    }
    if (keySegment < 0 || keySegment == keyCount - 1) {
        Vu0MMathCopyPoint(outPoint, &keys[keyCount - 1]);
        return;
    }
    parameter = x3_sefEaseCurve(keys[keySegment].curveAndEase >> 4, time - keys[keySegment].time,
                                keys[keySegment + 1].time - keys[keySegment].time);
    firstKey = &keys[keySegment];
    nextKey = firstKey + 1;
    switch (firstKey->curveAndEase & 0xf) {
    case 0:
    default: x3_MMathLerpKeyPoint(outPoint, (const Vector4 *)firstKey, (const Vector4 *)nextKey, parameter); break;
    case 1:
        x3_MMathHermiteKeyNeighbors(firstKey, &points[0], &points[1], &points[2], &points[3]);
        x3_MMathCalcHermitePrm(&tangent[0], &tangent[1], points[0], points[1], points[2], points[3]);
        x3_MMathCalcHermite(&outPoint->x, &tangent[0], &tangent[1], points[1], points[2], parameter);
        break;
    }
}

void x3_vu0DirectionToAngles(Vector4 *angles, Vector4 *direction, int unusedArg2, int unusedArg3) {
    float negatedY;
    float horizontalLength;
    float pitch;
    float yaw;

    negatedY = -direction->y;
    /* The length of the direction in the xz plane: sqrt(x * x + z * z). */
    horizontalLength = sqrtf(direction->x * direction->x + direction->z * direction->z);
    /* The angles start as (0, 0, 0, 1), stored before the angles are computed as the original does. */
    angles->x = 0.0f;
    angles->y = 0.0f;
    angles->z = 0.0f;
    angles->w = 1.0f;
    pitch = x3_srsAtan2(negatedY, horizontalLength);
    angles->x = pitch;
    yaw = x3_srsAtan2(direction->x, direction->z);
    angles->y = yaw;
}