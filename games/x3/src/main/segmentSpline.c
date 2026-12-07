#include "common.h"
#include "engine/zgs_vec.h"
#include "main/find_native_method.h"
#include "main/sb_vm.h"
#include "shared.h"
#include "main/gs_packet_setup.h"
#include "main/xgl_2.h"

/* Read-only data of this file. */
const char x3_gSegmentDebugTag[8] = "Dmy3";

/* The path table: a 0x20 byte header followed by one Vector4 per point (x, y, z and the key in w). The table is a
 * file image, so rows are reached as Vector4 rows counted from the start of the table (the header is rows 0 and 1). */
typedef struct SegmentTable {
    s32 count;        /* 0x00 */
    s32 state;        /* 0x04: 2 builds the rows, 131 is printed */
    f32 lowKey;       /* 0x08 */
    f32 highKey;      /* 0x0C */
    s32 rowStep;      /* 0x10 */
    signed char kind; /* 0x14: 2 closes the loop */
    u8 unmodeled_15[0xB];
    Vector4 points[1]; /* 0x20, more rows follow */
} SegmentTable;

typedef enum SegmentState { SEGMENT_STATE_BUILD = 2, SEGMENT_STATE_PRINT = 131 } SegmentState;

/* The current path table, and its Vector4 row i counted from the start of the table. */
static SegmentTable *gSegmentTable;
#define SEGMENT_ROW(i) (((Vector4 *)gSegmentTable)[i])

/* Makes table the current path table. A table in state 2 is compacted in place (state becomes 131), a table in state
 * 131 prints the "Dmy3" debug tag. A table of kind 0 becomes closed (2) when its first and last points are equal, open
 * (1) otherwise. */
void x3_segmentTableSelect(SegmentTable *table) {
    s32 rowIndex;
    s32 sampleStep;
    SegmentTable *source;
    s32 tableState;

    gSegmentTable = table;
    if (table->state == SEGMENT_STATE_BUILD) {
        rowIndex = 1;
        if ((s32)table->highKey > 0) {
            source = gSegmentTable;
            do {
                sampleStep = source->rowStep - 1;
                table->points[rowIndex] = source->points[rowIndex * sampleStep];
                rowIndex++;
            } while ((s32)source->highKey >= rowIndex);
        }
        table->count = rowIndex;
        table->state = 131;
    }
    tableState = table->state;
    if (tableState == 131) {
        x3_xglFontDebugPrintAt(420, 350, x3_gSegmentDebugTag);
        table = gSegmentTable;
    }
    if (table->kind == 0) {
        Vector4 *rows = (Vector4 *)table;
        Vector4 *last = rows + table->count;

        if (rows[2].x == last[1].x && rows[2].y == last[1].y) {
            if (rows[2].z == last[1].z) {
                table->kind = 2;
            } else {
                table->kind = 1;
            }
        } else {
            table->kind = 1;
        }
    }
}

void x3_xglVectorScaleXYZ(Vector4 *scaledVector, const Vector4 *vector, float scale);
void x3_segmentHermitePoint(Vector4 *destination, const Vector4 *startPoint, const Vector4 *startTangent,
                            const Vector4 *endPoint, const Vector4 *endTangent, float t);

/* destination = left - right, all four lanes. */
static inline void segmentVectorSub(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    zgs_vec_store(destination, zgs_vec_sub(zgs_vec_load(left), zgs_vec_load(right)));
}

/* destination = left + right, all four lanes. */
static inline void segmentVectorAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    zgs_vec_store(destination, zgs_vec_add(zgs_vec_load(left), zgs_vec_load(right)));
}

/* Samples the Catmull-Rom path table at key: finds the row pair that brackets key, returns the exact row when key hits
 * an end, else the Hermite point with end tangents. */
s32 x3_segmentSplineSample(Vector4 *outPoint, f32 key) {
    Vector4 *bounds[2];
    Vector4 previousDelta;
    Vector4 currentDelta;
    Vector4 nextDelta;
    Vector4 startTangent;
    Vector4 endTangent;
    s32 i;
    f32 fraction;

    if (key < gSegmentTable->lowKey) {
        key = gSegmentTable->lowKey;
    }
    if (gSegmentTable->highKey < key) {
        key = gSegmentTable->highKey;
    }
    for (i = 1; i < gSegmentTable->count; i++) {
        bounds[0] = &SEGMENT_ROW(i + 1);
        bounds[1] = bounds[0] + 1;
        if (key < bounds[0]->w) {
            continue;
        }
        if (bounds[1]->w < key) {
            continue;
        }
        if (bounds[0]->w == key) {
            *outPoint = *bounds[0];
            return 1;
        }
        if (bounds[1]->w == key) {
            *outPoint = *bounds[1];
            return 1;
        }
        fraction = zgs_console_div((key - bounds[0]->w), (bounds[1]->w - bounds[0]->w));
        segmentVectorSub(&currentDelta, bounds[1], bounds[0]);
        if (i >= 2) {
            segmentVectorSub(&previousDelta, bounds[0], bounds[0] - 1);
        } else {
            if (gSegmentTable->kind == 2) {
                segmentVectorSub(&previousDelta, &SEGMENT_ROW(gSegmentTable->count + 1),
                                 &SEGMENT_ROW(gSegmentTable->count));
            } else {
                previousDelta = currentDelta;
            }
        }
        if (i < gSegmentTable->count - 1) {
            segmentVectorSub(&nextDelta, bounds[1] + 1, bounds[1]);
        } else if (gSegmentTable->kind == 2) {
            segmentVectorSub(&nextDelta, &SEGMENT_ROW(3), &SEGMENT_ROW(2));
        } else {
            nextDelta = currentDelta;
        }
        segmentVectorAdd(&startTangent, &currentDelta, &previousDelta);
        x3_xglVectorScaleXYZ(&startTangent, &startTangent, 0.5f);
        segmentVectorAdd(&endTangent, &nextDelta, &currentDelta);
        x3_xglVectorScaleXYZ(&endTangent, &endTangent, 0.5f);
        x3_segmentHermitePoint(outPoint, bounds[0], &startTangent, bounds[1], &endTangent, fraction);
        return 1;
    }
    return 0;
}

void x3_xglPointClampToSegment(Vector4 *out, const Vector4 *a, const Vector4 *b, Vector4 *point);
void x3_segmentRecordSetPoint(Vector4 *point);
void x3_segmentKeepTwoNearest(Vector4 *source, s32 index, f32 distance);
s32 x3_segmentEndpointKey(f32 *result, s32 which, s32 allowEnd);
float x3_xglPointLength(Vector4 *a, Vector4 *b);

/* Projects point onto each segment of the table (distance kept by segmentKeepTwoNearest), then returns
 * segmentEndpointKey's result for the three (first, second) pairs. */
s32 x3_segmentFindKeyOfPoint(f32 *self, Vector4 *point) {
    Vector4 closestPoint;
    s32 lastRow;
    s32 i;
    float segmentDistance;

    lastRow = gSegmentTable->count - 1;
    x3_segmentRecordSetPoint(point);
    for (i = 1; i <= lastRow; i++) {
        x3_xglPointClampToSegment(&closestPoint, &SEGMENT_ROW(i + 1), &SEGMENT_ROW(i + 2), point);
        segmentDistance = x3_xglPointLength(&closestPoint, point);
        x3_segmentKeepTwoNearest(&closestPoint, i, segmentDistance);
    }
    if (x3_segmentEndpointKey(self, 0, 0)) {
        return 1;
    }
    if (x3_segmentEndpointKey(self, 1, 0)) {
        return 1;
    }
    return x3_segmentEndpointKey(self, 0, 1) != 0;
}

void x3_xglVectorLength(float *destination, const Vector4 *vector);
void x3_xglVectorInner(float *destination, const Vector4 *left, const Vector4 *right);

/* Writes out = end + offset * ratio, where ratio is the solved coefficient of the direction line, returns 0 when its
 * denominator is zero. */
s32 x3_segmentSolveOffsetPoint(Vector4 *outPoint, Vector4 *origin, Vector4 *direction, Vector4 *endPoint,
                               Vector4 *offsetVector) {
    Vector4 delta;
    Vector4 scaled;
    float lengthDirection;
    float lengthOffset;
    float dotDirectionOffset;
    float dotDeltaDirection;
    float dotDeltaOffset;
    float numerator;
    float denominator;

    segmentVectorSub(&delta, endPoint, origin);
    x3_xglVectorLength(&lengthDirection, direction);
    x3_xglVectorLength(&lengthOffset, offsetVector);
    x3_xglVectorInner(&dotDirectionOffset, direction, offsetVector);
    x3_xglVectorInner(&dotDeltaDirection, &delta, direction);
    x3_xglVectorInner(&dotDeltaOffset, &delta, offsetVector);
    numerator = dotDirectionOffset * dotDeltaDirection - lengthDirection * lengthDirection * dotDeltaOffset;
    denominator =
        lengthDirection * lengthDirection * lengthOffset * lengthOffset - dotDirectionOffset * dotDirectionOffset;
    if (denominator == 0.0f) {
        return 0;
    }
    scaled = *offsetVector;
    x3_xglVectorScaleXYZ(&scaled, &scaled, numerator / denominator);
    segmentVectorAdd(outPoint, endPoint, &scaled);
    return 1;
}

/* Ratio of the origin-to-testPoint distance over the origin-to-end distance, a zero end distance is replaced by 0.0001.
 */
float x3_segmentRatioToEnd(Vector4 *origin, Vector4 *end, Vector4 *testPoint) {
    float distanceToTest = x3_xglPointLength(origin, testPoint);
    float distanceToEnd = x3_xglPointLength(origin, end);

    if (distanceToEnd == 0.0f) {
        distanceToEnd = 0.0001f;
    }
    return distanceToTest / distanceToEnd;
}

/* The planar normal of a segment: x, then a zero word, then z and w. */
typedef struct PlanarNormal {
    f32 x; /* 0x0 */
    f32 y; /* 0x4: kept zero */
    f32 z; /* 0x8 */
    f32 w; /* 0xC */
} PlanarNormal;

/* The shared search record: the probe point, the two nearest rows with their distances and points, the edge being
 * tested and the band scratch rows of segmentEndpointKey. The scratch rows follow the record in this order. */
typedef struct SegmentRecord {
    Vector4 point;       /* 0x00 */
    PlanarNormal normal; /* 0x10 */
    u8 unmodeled_20[4];
    s16 nearestRow0;       /* 0x24 */
    s16 nearestRow1;       /* 0x26 */
    f32 nearestDistance0;  /* 0x28 */
    f32 nearestDistance1;  /* 0x2C */
    Vector4 slot[2];       /* 0x30 */
    Vector4 edgeStart;     /* 0x50 */
    Vector4 edgeEnd;       /* 0x60 */
    Vector4 startNormal;   /* 0x70 */
    Vector4 endNormal;     /* 0x80 */
    Vector4 hitPoint;      /* 0x90 */
    Vector4 probePoint;    /* 0xA0 */
    Vector4 bandLow;       /* 0xB0: the start of the edge for the band test */
    Vector4 bandEnd;       /* 0xC0: the end of the edge */
    Vector4 bandDirection; /* 0xD0 */
    Vector4 bandOffset;    /* 0xE0 */
    Vector4 hitScratch;    /* 0xF0 */
    Vector4 bandKey;       /* 0x100 */
} SegmentRecord;

static SegmentRecord gSegmentRecord;

/* Resets the shared search record around point: the planar point (x, 0, z, 1) and the two nearest-distance
 * slots (9999, row -1). */
void x3_segmentRecordSetPoint(Vector4 *point) {
    SegmentRecord *record = &gSegmentRecord;
    PlanarNormal *normal;

    memset(record, 0, sizeof(*record));
    record->point = *point;
    normal = &record->normal;
    normal->x = point->x;
    normal->y = 0.0f;
    normal->z = point->z;
    normal->w = 1.0f;
    record->nearestDistance1 = 9999.0f;
    record->nearestRow1 = -1;
    record->nearestDistance0 = 9999.0f;
    record->nearestRow0 = -1;
}

/* Keeps the two smallest distances (nearestDistance0 first, nearestDistance1 second) with their rows and source points.
 */
void x3_segmentKeepTwoNearest(Vector4 *sourcePoint, s32 sourceRow, f32 distance) {
    SegmentRecord *nearestRecord = &gSegmentRecord;
    s16 previous;

    if (nearestRecord->nearestDistance1 < distance) {
        return;
    }
    if (nearestRecord->nearestDistance0 < distance) {
        nearestRecord->nearestDistance1 = distance;
        nearestRecord->nearestRow1 = sourceRow;
        nearestRecord->slot[1] = *sourcePoint;
        return;
    }
    nearestRecord->nearestDistance1 = nearestRecord->nearestDistance0;
    previous = nearestRecord->nearestRow0;
    nearestRecord->slot[1] = nearestRecord->slot[0];
    nearestRecord->nearestRow0 = sourceRow;
    nearestRecord->nearestDistance0 = distance;
    nearestRecord->slot[0] = *sourcePoint;
    nearestRecord->nearestRow1 = previous;
}

s32 x3_segmentVertexNormal(Vector4 *outPoint, s32 rowIndex);
s32 x3_segmentPlanarNormalXZ(PlanarNormal *segmentNormal, s32 segmentRow);

/* Copies the planar part of source (x and z) into destination as a point (y 0, w 1). */
static inline void segmentPlanarPoint(Vector4 *destination, const Vector4 *source) {
    destination->x = source->x;
    destination->y = 0;
    destination->z = source->z;
    destination->w = 1.0f;
}

/* Band test of one axis: the probe key lies between the start key and the end key, in either order. */
static inline s32 segmentInsideBand(const f32 *low, const f32 *key, const f32 *band, s32 axis) {
    if ((low[axis] <= key[axis] && key[axis] <= band[axis]) || (band[axis] <= key[axis] && key[axis] <= low[axis])) {
        return 1;
    }
    return 0;
}

/* Computes the key of the segment table at endpointIndex (0 or 1): the ratio along the edge between rows
 * previousRow and row, mapped between the start and end keys and clamped to them. Returns 0 when no edge is
 * crossed and allowEnd is 0, returns 1 once *result is set. */
s32 x3_segmentEndpointKey(f32 *result, s32 endpointIndex, s32 allowEnd) {
    SegmentRecord *record = &gSegmentRecord;
    s32 row;
    s32 previousRow;
    s32 normalFound[2];
    Vector4 hitDirection;
    Vector4 edgeDirection;
    f32 delta[2];
    s32 inside;
    s32 found;
    s32 axis;
    f32 ratio;
    Vector4 *edgeStart = &record->edgeStart;
    Vector4 *edgeEnd = &record->edgeEnd;
    Vector4 *normal;
    f32 startKey;
    f32 endKey;

    row = (endpointIndex == 0) ? record->nearestRow0 : record->nearestRow1;
    previousRow = row - 1;
    segmentPlanarPoint(edgeStart, &gSegmentTable->points[previousRow]);
    segmentPlanarPoint(edgeEnd, &gSegmentTable->points[row]);
    normal = &record->startNormal;
    normalFound[0] = x3_segmentVertexNormal(normal, previousRow);
    if (normalFound[0] == 0) {
        x3_segmentPlanarNormalXZ((PlanarNormal *)normal, row);
    }
    normal = &record->endNormal;
    normalFound[1] = x3_segmentVertexNormal(normal, row);
    if (normalFound[1] == 0) {
        x3_segmentPlanarNormalXZ((PlanarNormal *)normal, row);
    }
    if (normalFound[1] == 0 && normalFound[0] == 0) {
        Vector4 *probeTarget = &record->probePoint;

        segmentPlanarPoint(probeTarget, &record->slot[endpointIndex]);
        ratio = x3_segmentRatioToEnd(edgeStart, edgeEnd, probeTarget);
    } else {
        Vector4 *rowStart = &record->bandLow;
        Vector4 *rowEnd = &record->bandEnd;

        if (x3_segmentSolveOffsetPoint(&record->hitScratch, rowStart, &record->bandDirection, rowEnd,
                                       &record->bandOffset) == 0) {
            return 0;
        }
        segmentVectorSub(&hitDirection, &record->startNormal, &record->hitScratch);
        x3_xglVectorNormal(&hitDirection, &hitDirection);
        segmentVectorSub(&edgeDirection, rowEnd, rowStart);
        x3_xglVectorNormal(&edgeDirection, &edgeDirection);
        found =
            x3_segmentSolveOffsetPoint(&record->bandKey, &record->hitScratch, &hitDirection, rowStart, &edgeDirection);
        inside = 0;
        if (found != 0) {
            delta[0] = __builtin_fabsf(rowStart->x - rowEnd->x);
            delta[1] = __builtin_fabsf(rowStart->z - rowEnd->z);
            axis = 0;
            if (!(delta[1] < delta[0])) {
                axis = 2;
            }
            inside = segmentInsideBand((const f32 *)&record->bandLow, (const f32 *)&record->bandKey,
                                       (const f32 *)&record->bandEnd, axis);
        }
        if (inside == 0) {
            if (allowEnd == 0) {
                return 0;
            }
            segmentPlanarPoint(&record->bandKey, (endpointIndex == 0) ? &record->hitPoint : &record->probePoint);
            ratio = x3_segmentRatioToEnd(&record->bandLow, &record->bandEnd, &record->bandKey);
        } else {
            ratio = x3_segmentRatioToEnd(&record->bandLow, &record->bandEnd, &record->bandKey);
        }
    }
    endKey = gSegmentTable->points[row].w;
    startKey = gSegmentTable->points[previousRow].w;
    *result = (endKey - startKey) * ratio + startKey;
    if (*result < startKey) {
        *result = startKey;
    }
    if (endKey < *result) {
        *result = endKey;
    }
    return 1;
}

/* Vertex normal at index: the normalized XZ directions to the previous and next rows, summed, returns 0 when they
 * cancel or a row end is missing. */
s32 x3_segmentVertexNormal(Vector4 *outPoint, s32 rowIndex) {
    Vector4 previousDirection;
    Vector4 nextDirection;
    s32 previousIndex = rowIndex - 1;
    s32 nextRow = rowIndex + 1;
    Vector4 *head = &gSegmentTable->points[0];

    if (previousIndex >= 0) {
        segmentVectorSub(&previousDirection, head + rowIndex, head + previousIndex);
    } else {
        if (gSegmentTable->kind == 2) {
            segmentVectorSub(&previousDirection, &SEGMENT_ROW(gSegmentTable->count + 1),
                             &SEGMENT_ROW(gSegmentTable->count));
        } else {
            return 0;
        }
    }
    previousDirection.y = 0.0f;
    x3_xglVectorNormal(&previousDirection, &previousDirection);

    if (nextRow < gSegmentTable->count) {
        segmentVectorSub(&nextDirection, head + rowIndex, head + nextRow);
    } else {
        if (gSegmentTable->kind == 2) {
            segmentVectorSub(&nextDirection, head, head + 1);
        } else {
            return 0;
        }
    }
    nextDirection.y = 0.0f;
    x3_xglVectorNormal(&nextDirection, &nextDirection);
    segmentVectorAdd(outPoint, &previousDirection, &nextDirection);

    if (outPoint->x > -0.0125 && outPoint->x < 0.0125 && outPoint->z > -0.0125 && outPoint->z < 0.0125) {
        return 0;
    }
    x3_xglVectorNormal(outPoint, outPoint);
    return 1;
}

/* Output of segmentPlanarNormalXZ: the XZ normal of a segment, stored as x, 0, z, 1. */
s32 x3_segmentPlanarNormalXZ(PlanarNormal *segmentNormal, s32 segmentRow) {
    Vector4 direction;
    f32 negated_z;
    f32 x;

    segmentVectorSub(&direction, &SEGMENT_ROW(segmentRow + 2), &SEGMENT_ROW(segmentRow + 1));
    direction.y = 0.0f;
    direction.w = 1.0f;
    x3_xglVectorNormal(&direction, &direction);
    x = direction.x;
    negated_z = -direction.z;
    segmentNormal->w = 1.0f;
    segmentNormal->z = x;
    segmentNormal->y = 0.0f;
    segmentNormal->x = negated_z;
    return 1;
}

/* Cubic Hermite point: destination = weighted sum of startPoint, startTangent, endPoint and endTangent at splineT. */
void x3_segmentHermitePoint(Vector4 *hermitePoint, const Vector4 *startPoint, const Vector4 *startTangent,
                            const Vector4 *endPoint, const Vector4 *endTangent, float splineT) {
    float weight[4];
    float oneMinusT = 1.0f - splineT;

    weight[0] = (splineT + splineT + 1.0f) * (oneMinusT * oneMinusT);
    weight[1] = splineT * (oneMinusT * oneMinusT);
    weight[2] = -(splineT * splineT) * oneMinusT;
    weight[3] = (splineT * splineT) * (3.0f - (splineT + splineT));

    x3_xglVectorScaleXYZ(hermitePoint, startPoint, weight[0]);
    x3_xglVectorScaleAddXYZ(hermitePoint, startTangent, hermitePoint, weight[1]);
    x3_xglVectorScaleAddXYZ(hermitePoint, endTangent, hermitePoint, weight[2]);
    x3_xglVectorScaleAddXYZ(hermitePoint, endPoint, hermitePoint, weight[3]);
}

extern char x3_gCameraOffsetNativeName[];
int x3_scriptInvSetFalloffFractions(SbThread *thread, int *status);

/* The native table of this module: one row and the null end row. */
SbNativeMethod x3_gCameraOffsetNativeMethods[2] = {
    {x3_gCameraOffsetNativeName, x3_scriptInvSetFalloffFractions, 2},
    {0, 0, 0},
};
