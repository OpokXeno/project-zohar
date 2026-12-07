#include "common.h"
#include "main/find_native_method.h"
#include "shared.h"

/* Read-only data of the asm functions of this file, in address order. */
const char x3_gSegmentDebugTag[8] = "Dmy3";

typedef int s32;

static s32 gSegmentPointTable;

typedef float f32;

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

void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *text);

typedef struct SegmentPointCell {
    s32 value;
} SegmentPointCell;

/* A sampled row written through a union of its vector and words (alias set 0). */
typedef union SegmentRow {
    Vector4 vector;
    s32 words[4];
} SegmentRow;

/* Makes table the current path table. A table in state 2 is compacted in place (state becomes 131); a table in state
 * 131 prints the "Dmy3" debug tag. A table of kind 0 becomes closed (2) when its first and last points are equal, open
 * (1) otherwise. */
void x3_segmentTableSelect(SegmentTable *table) {
    s32 rowIndex;
    s32 sampleStep;
    SegmentTable *source;
    s32 tableState;

    ((SegmentPointCell *)&gSegmentPointTable)->value = (s32)table;
    if (*(SegmentState *)&table->state == SEGMENT_STATE_BUILD) {
        rowIndex = 1;
        if ((s32)table->highKey > 0) {
            source = (SegmentTable *)gSegmentPointTable;
            do {
                sampleStep = source->rowStep - 1;
                ((SegmentRow *)table->points)[rowIndex].vector = source->points[rowIndex * sampleStep];
                rowIndex++;
            } while ((s32)source->highKey >= rowIndex);
        }
        table->count = rowIndex;
        table->state = 131;
    }
    tableState = table->state;
    if (tableState == 131) {
        x3_xglFontDebugPrintAt(420, 350, x3_gSegmentDebugTag);
        table = (SegmentTable *)gSegmentPointTable;
    }
    if (table->kind == 0) {
        Vector4 *rows = (Vector4 *)table;
        Vector4 *last;

        tableState = table->count;
        tableState <<= 4;
        last = (Vector4 *)(tableState + (s32)rows);

        if (rows[2].x == last[1].x && rows[2].y == last[1].y) {
            f32 startZ = rows[2].z;
            /* kept: the empty do/while(0) decides the emitted order */
            do {
            } while (0);
            if (startZ == last[1].z) {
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
void x3_segmentHermitePoint(Vector4 *destination, const Vector4 *p0, const Vector4 *m0, const Vector4 *p1,
                         const Vector4 *m1, float t);

/* destination = left - right, computed in vf20 by lqc2, vsub and sqc2. */
static inline void segmentVectorSub(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvsub.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"((void *)left), "r"((void *)right), "r"((void *)destination)
                         : "memory");
}

/* destination = left + right, computed in vf20 by lqc2, vadd and sqc2. */
static inline void segmentVectorAdd(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvadd.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"((void *)left), "r"((void *)right), "r"((void *)destination)
                         : "memory");
}

typedef union BoundSlot {
    Vector4 *rowPointer;
    s32 rowWord;
} BoundSlot;

/* Samples the Catmull-Rom path table at key: finds the row pair that brackets key; returns the exact row when key hits
 * an end, else the Hermite point with end tangents. */
s32 x3_segmentSplineSample(Vector4 *outPoint, f32 key) {
    BoundSlot bounds[2];
    Vector4 previousDelta;
    Vector4 currentDelta;
    Vector4 nextDelta;
    Vector4 startTangent;
    Vector4 endTangent;
    Vector4 *lowerRow;
    Vector4 *upperRow;
    s32 i;
    f32 fraction;

    if (key < ((SegmentTable *)gSegmentPointTable)->lowKey) {
        key = ((SegmentTable *)gSegmentPointTable)->lowKey;
    }
    if (((SegmentTable *)gSegmentPointTable)->highKey < key) {
        key = ((SegmentTable *)gSegmentPointTable)->highKey;
    }
    memset(bounds, 0, 8);
    for (i = 1; i < ((SegmentTable *)gSegmentPointTable)->count; i++) {
        lowerRow = &((Vector4 *)gSegmentPointTable)[i];
        upperRow = lowerRow + 2;
        lowerRow++;
        bounds[0].rowPointer = lowerRow;
        bounds[1].rowPointer = upperRow;
        if (key < bounds[0].rowPointer->w) {
            continue;
        }
        if (bounds[1].rowPointer->w < key) {
            continue;
        }
        if (bounds[0].rowPointer->w == key) {
            *outPoint = *bounds[0].rowPointer;
            return 1;
        }
        if (bounds[1].rowPointer->w == key) {
            *outPoint = *bounds[1].rowPointer;
            return 1;
        }
        fraction = (key - bounds[0].rowPointer->w) / (bounds[1].rowPointer->w - bounds[0].rowPointer->w);
        segmentVectorSub(&currentDelta, bounds[1].rowPointer, bounds[0].rowPointer);
        if (i >= 2) {
            segmentVectorSub(&previousDelta, bounds[0].rowPointer, bounds[0].rowPointer - 1);
        } else {
            if (((SegmentTable *)gSegmentPointTable)->kind == 2) {
                segmentVectorSub(&previousDelta,
                                 &((Vector4 *)gSegmentPointTable)[((SegmentTable *)gSegmentPointTable)->count + 1],
                                 &((Vector4 *)gSegmentPointTable)[((SegmentTable *)gSegmentPointTable)->count]);
            } else {
                previousDelta = currentDelta;
            }
        }
        if (i < ((SegmentTable *)gSegmentPointTable)->count - 1) {
            segmentVectorSub(&nextDelta, bounds[1].rowPointer + 1, bounds[1].rowPointer);
        } else if (((SegmentTable *)gSegmentPointTable)->kind == 2) {
            segmentVectorSub(&nextDelta, &((Vector4 *)gSegmentPointTable)[3], &((Vector4 *)gSegmentPointTable)[2]);
        } else {
            nextDelta = currentDelta;
        }
        segmentVectorAdd(&startTangent, &currentDelta, &previousDelta);
        x3_xglVectorScaleXYZ(&startTangent, &startTangent, 0.5f);
        segmentVectorAdd(&endTangent, &nextDelta, &currentDelta);
        x3_xglVectorScaleXYZ(&endTangent, &endTangent, 0.5f);
        ((void (*)(Vector4 *outPoint, float t, const Vector4 *start, const Vector4 *startTangent, const Vector4 *end,
                   const Vector4 *endTangent))x3_segmentHermitePoint)(outPoint, fraction, bounds[0].rowPointer,
                                                                   &startTangent, bounds[1].rowPointer, &endTangent);
        return 1;
    }
    return 0;
}

void x3_xglPointClampToSegment(Vector4 *out, const Vector4 *a, const Vector4 *b, Vector4 *point);
void x3_segmentRecordSetPoint(Vector4 *point);
void x3_segmentKeepTwoNearest(Vector4 *source, s32 index, f32 distance);
s32 x3_segmentEndpointKey(f32 *result, s32 which, s32 allowEnd);
float x3_xglPointLength(Vector4 *a, Vector4 *b);

typedef struct SegmentTableView {
    s32 count; /* 0x00 */
    u8 unmodeled_04[4];
    f32 lowKey;  /* 0x08 */
    f32 highKey; /* 0x0C */
    u8 unmodeled_10[4];
    signed char kind; /* 0x14: 2 closes the loop */
    u8 unmodeled_15[0xB];
    Vector4 points[1]; /* 0x20, more rows follow */
} SegmentTableView;

/* Projects point onto each segment of the table (distance kept by segmentKeepTwoNearest), then returns
 * segmentEndpointKey's result for the three (first, second) pairs. */
s32 x3_segmentFindKeyOfPoint(void *self, Vector4 *point) {
    Vector4 closestPoint;
    s32 lastRow;
    s32 i;
    float segmentDistance;

    lastRow = ((SegmentTableView *)gSegmentPointTable)->count - 1;
    x3_segmentRecordSetPoint(point);
    for (i = 1; i <= lastRow; i++) {
        x3_xglPointClampToSegment(&closestPoint, &((Vector4 *)gSegmentPointTable)[i + 1],
                               &((Vector4 *)gSegmentPointTable)[i + 2], point);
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

/* Writes out = end + offset * ratio, where ratio is the solved coefficient of the direction line; returns 0 when its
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

    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvsub.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"((void *)endPoint), "r"((void *)origin), "r"((void *)&delta)
                         : "memory");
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
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvadd.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"((void *)endPoint), "r"((void *)&scaled), "r"((void *)outPoint)
                         : "memory");
    return 1;
}

/* Ratio of the origin-to-testPoint distance over the origin-to-end distance; a zero end distance is replaced by 0.0001.
 */
float x3_segmentRatioToEnd(Vector4 *origin, Vector4 *end, Vector4 *testPoint) {
    float distanceToTest = x3_xglPointLength(origin, testPoint);
    float distanceToEnd = x3_xglPointLength(origin, end);

    if (distanceToEnd == 0.0f) {
        distanceToEnd = 0.0001f;
    }
    return distanceToTest / distanceToEnd;
}

extern unsigned int x3_gSegmentKeySearchRecord[20];

typedef struct PlanarNormal {
    f32 x; /* 0x0 */
    union {
        s32 word;
        f32 value;
    } y;   /* 0x4 */
    f32 z; /* 0x8 */
    f32 w; /* 0xC */
} PlanarNormal;

typedef struct SegmentRecord {
    Vector4 point;       /* 0x00 */
    PlanarNormal normal; /* 0x10 */
    u8 unmodeled_20[4];
    union {
        u16 value;
        s16 signedValue;
    } nearestRow0; /* 0x24 */
    union {
        u16 value;
        s16 signedValue;
    } nearestRow1;        /* 0x26 */
    f32 nearestDistance0; /* 0x28 */
    f32 nearestDistance1; /* 0x2C */
    Vector4 slot[2];      /* 0x30 */
    Vector4 edgeStart;    /* 0x50 */
    Vector4 edgeEnd;      /* 0x60 */
    Vector4 startNormal;  /* 0x70 */
    Vector4 endNormal;    /* 0x80 */
    Vector4 hitPoint;     /* 0x90 */
    Vector4 probePoint;   /* 0xA0 */
} SegmentRecord;

/* Resets the shared search record around point: the planar point (x, 0, z, 1) and the two nearest-distance
 * slots (9999, row -1). */
void x3_segmentRecordSetPoint(Vector4 *point) {
    SegmentRecord *record = (SegmentRecord *)x3_gSegmentKeySearchRecord;
    PlanarNormal *normal;

    memset(record, 0, sizeof(SegmentRecord));
    record->point = *point;
    normal = &record->normal;
    normal->x = point->x;
    normal->y.word = 0;
    normal->z = point->z;
    normal->w = 1.0f;
    record->nearestDistance1 = 9999.0f;
    record->nearestRow1.value = -1;
    record->nearestDistance0 = 9999.0f;
    record->nearestRow0.value = -1;
}

/* Keeps the two smallest distances (nearestDistance0 first, nearestDistance1 second) with their rows and source points.
 */
void x3_segmentKeepTwoNearest(Vector4 *sourcePoint, s32 sourceRow, f32 distance) {
    SegmentRecord *nearestRecord = (SegmentRecord *)x3_gSegmentKeySearchRecord;
    u16 previous;

    if (nearestRecord->nearestDistance1 < distance) {
        return;
    }
    if (nearestRecord->nearestDistance0 < distance) {
        nearestRecord->nearestDistance1 = distance;
        nearestRecord->nearestRow1.value = sourceRow;
        nearestRecord->slot[1] = *sourcePoint;
        return;
    }
    nearestRecord->nearestDistance1 = nearestRecord->nearestDistance0;
    previous = nearestRecord->nearestRow0.value;
    nearestRecord->slot[1] = nearestRecord->slot[0];
    nearestRecord->nearestRow0.value = sourceRow;
    nearestRecord->nearestDistance0 = distance;
    nearestRecord->slot[0] = *sourcePoint;
    nearestRecord->nearestRow1.value = previous;
}

float x3_segmentRatioToEnd(Vector4 *origin, Vector4 *end, Vector4 *testPoint);
s32 x3_xglVectorNormal();
s32 x3_segmentVertexNormal(Vector4 *outPoint, s32 rowIndex);
s32 x3_segmentPlanarNormalXZ(PlanarNormal *segmentNormal, s32 segmentRow);
extern unsigned int x3_gSegmentBandLow[4];
extern unsigned int x3_gSegmentHitScratchRow[4];
extern unsigned int x3_gSegmentBandVertices[12];
extern unsigned int x3_gSegmentBandKey[4];

/* Copies the planar part of source (x and z) into destination as a point (y 0, w 1). */
static inline void segmentPlanarPoint(Vector4 *destination, const Vector4 *source) {
    destination->x = source->x;
    destination->y = 0;
    destination->z = source->z;
    destination->w = 1.0f;
}

/* Band test of one axis: the probe key lies between the start key and the end key, in either order. */
static inline s32 segmentInsideBand(f32 *low, f32 *key, f32 *band, s32 axis) {
    if ((low[axis] <= key[axis] && key[axis] <= band[axis]) || (band[axis] <= key[axis] && key[axis] <= low[axis])) {
        return 1;
    }
    return 0;
}

/* Computes the key of the segment table at endpointIndex (0 or 1): the ratio along the edge between rows
 * previousRow and row, mapped between the start and end keys and clamped to them. Returns 0 when no edge is
 * crossed and allowEnd is 0; returns 1 once *result is set. */
s32 x3_segmentEndpointKey(f32 *result, s32 endpointIndex, s32 allowEnd) {
    SegmentRecord *record = (SegmentRecord *)x3_gSegmentKeySearchRecord;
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
    Vector4 *probeDest;
    f32 *startKey;
    s32 startOffset;
    s32 endOffset;
    f32 *endKey;

    row = ((s16 *)&record->nearestRow0.signedValue)[endpointIndex];
    previousRow = row - 1;
    segmentPlanarPoint(edgeStart, &((SegmentTable *)gSegmentPointTable)->points[previousRow]);
    segmentPlanarPoint(edgeEnd, &((SegmentTable *)gSegmentPointTable)->points[row]);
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
        Vector4 *slotBase = record->slot;
        segmentPlanarPoint(probeTarget, &slotBase[endpointIndex]);
        ratio = x3_segmentRatioToEnd(edgeStart, edgeEnd, probeTarget);
    } else {
        Vector4 *hitRow = (Vector4 *)x3_gSegmentHitScratchRow;
        Vector4 *rowStart = hitRow - 4;
        Vector4 *rowEnd = hitRow - 3;
        Vector4 *hitProbe;

        if (x3_segmentSolveOffsetPoint(hitRow, rowStart, hitRow - 2, rowEnd, hitRow - 1) == 0) {
            return 0;
        }
        segmentVectorSub(&hitDirection, hitRow - 8, hitRow);
        x3_xglVectorNormal(&hitDirection, &hitDirection);
        hitProbe = hitRow + 1;
        segmentVectorSub(&edgeDirection, rowEnd, rowStart);
        x3_xglVectorNormal(&edgeDirection, &edgeDirection);
        found = x3_segmentSolveOffsetPoint(hitProbe, hitRow, &hitDirection, rowStart, &edgeDirection);
        inside = 0;
        if (found != 0) {
            delta[0] = __builtin_fabsf(rowStart->x - rowEnd->x);
            delta[1] = __builtin_fabsf(rowStart->z - rowEnd->z);
            axis = 0;
            if (!(delta[1] < delta[0])) {
                axis = 2;
            }
            inside =
                segmentInsideBand((f32 *)x3_gSegmentBandLow, (f32 *)x3_gSegmentBandKey, (f32 *)x3_gSegmentBandVertices, axis);
        }
        if (inside == 0) {
            if (allowEnd == 0) {
                return 0;
            }
            probeDest = (Vector4 *)x3_gSegmentBandKey;
            segmentPlanarPoint(probeDest, &((Vector4 *)x3_gSegmentBandKey - 7)[endpointIndex]);
            ratio = x3_segmentRatioToEnd((Vector4 *)x3_gSegmentBandKey - 5, (Vector4 *)x3_gSegmentBandKey - 4, probeDest);
        } else {
            ratio = x3_segmentRatioToEnd((Vector4 *)x3_gSegmentBandLow, (Vector4 *)x3_gSegmentBandLow + 1,
                                      (Vector4 *)x3_gSegmentBandLow + 5);
        }
    }
    endOffset = row * 16 + 0x2C;
    startOffset = previousRow * 16 + 0x2C;
    endKey = (f32 *)((char *)gSegmentPointTable + endOffset);
    startKey = (f32 *)((char *)gSegmentPointTable + startOffset);
    *result = (*endKey - *startKey) * ratio + *startKey;
    if (*result < *startKey) {
        *result = *startKey;
    }
    if (*endKey < *result) {
        *result = *endKey;
    }
    return 1;
}

typedef struct SegmentTableAlt {
    s32 count; /* 0x00 */
    u8 unmodeled_04[0x10];
    signed char flag; /* 0x14 */
    u8 unmodeled_15[0xB];
    Vector4 head;    /* 0x20 */
    Vector4 slot[1]; /* 0x30 */
} SegmentTableAlt;

/* Typed view of gSegmentPointTable as the segment table header and its rows. */
static inline SegmentTableAlt *segmentTable(void) {
    return (SegmentTableAlt *)gSegmentPointTable;
}

/* Same as segmentVectorSub, on the SegmentTableAlt views: destination = left - right. */
static inline void segmentVectorSubView(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvsub.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"(left), "r"(right), "r"(destination)
                         : "memory");
}

/* Same as segmentVectorAdd, on the SegmentTableAlt views: destination = left + right. */
static inline void segmentVectorAddView(Vector4 *destination, const Vector4 *left, const Vector4 *right) {
    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvadd.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"(left), "r"(right), "r"(destination)
                         : "memory");
}

/* Vertex normal at index: the normalized XZ directions to the previous and next rows, summed; returns 0 when they
 * cancel or a row end is missing. */
s32 x3_segmentVertexNormal(Vector4 *outPoint, s32 rowIndex) {
    Vector4 previousDirection;
    Vector4 nextDirection;
    s32 previousIndex = rowIndex - 1;
    s32 nextRow = rowIndex + 1;

    if (previousIndex >= 0) {
        segmentVectorSubView(&previousDirection, &segmentTable()->head + rowIndex,
                             &segmentTable()->head + previousIndex);
    } else {
        if (segmentTable()->flag == 2) {
            segmentVectorSubView(&previousDirection, (Vector4 *)segmentTable() + (segmentTable()->count + 1),
                                 (Vector4 *)segmentTable() + segmentTable()->count);
        } else {
            return 0;
        }
    }
    previousDirection.y = 0.0f;
    x3_xglVectorNormal(&previousDirection, &previousDirection);

    if (nextRow < segmentTable()->count) {
        segmentVectorSubView(&nextDirection, &segmentTable()->head + rowIndex, &segmentTable()->head + nextRow);
    } else {
        if (segmentTable()->flag == 2) {
            segmentVectorSubView(&nextDirection, &segmentTable()->head, &segmentTable()->slot[0]);
        } else {
            return 0;
        }
    }
    nextDirection.y = 0.0f;
    x3_xglVectorNormal(&nextDirection, &nextDirection);
    segmentVectorAddView(outPoint, &previousDirection, &nextDirection);

    if (outPoint->x > -0.0125 && outPoint->x < 0.0125 && outPoint->z > -0.0125 && outPoint->z < 0.0125) {
        return 0;
    }
    x3_xglVectorNormal(outPoint, outPoint);
    return 1;
}

/* Output of segmentPlanarNormalXZ: the XZ normal of a segment, stored as x, 0, z, 1. */
s32 x3_segmentPlanarNormalXZ(PlanarNormal *segmentNormal, s32 segmentRow) {
    /* Kept as an integer offset: the typed row-pointer spellings change the emitted address code. */
    f32(*segment)[4] = (f32(*)[4])(segmentRow * 0x10 + gSegmentPointTable);
    f32 direction[4];
    f32 negated_z;
    f32 x;

    __asm__ __volatile__("lqc2 vf20, 0(%0)\n\tlqc2 vf21, 0(%1)\n\tvsub.xyzw vf20, vf20, vf21\n\tsqc2 vf20, 0(%2)"
                         :
                         : "r"((void *)segment[2]), "r"((void *)segment[1]), "r"(direction)
                         : "memory");
    direction[1] = 0.0f;
    direction[3] = 1.0f;
    x3_xglVectorNormal(&direction[0], &direction[0]);
    x = direction[0];
    negated_z = -direction[2];
    segmentNormal->w = 1.0f;
    segmentNormal->z = x;
    segmentNormal->y.word = 0;
    segmentNormal->x = negated_z;
    return 1;
}

void x3_xglVectorScaleAddXYZ(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *addend);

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
    x3_xglVectorScaleAddXYZ(hermitePoint, startTangent, weight[1], hermitePoint);
    x3_xglVectorScaleAddXYZ(hermitePoint, endTangent, weight[2], hermitePoint);
    x3_xglVectorScaleAddXYZ(hermitePoint, endPoint, weight[3], hermitePoint);
}

/* .data: scaffold tables of the asm functions of this file, in address order. */
unsigned int x3_gSegmentKeySearchRecord[20] = {0};

unsigned int x3_gSegmentBandLow[4] = {0};

unsigned int x3_gSegmentBandVertices[12] = {0};

unsigned int x3_gSegmentHitScratchRow[4] = {0};

unsigned int x3_gSegmentBandKey[4] = {0};

extern char x3_gCameraOffsetNativeName[];
int x3_scriptInvSetFalloffFractions();

/* The native table of this module: one row and the null end row (sbNativeOwnerAdd walks 12-byte rows). */
SbNativeMethod x3_gCameraOffsetNativeMethods[2] = {
    {x3_gCameraOffsetNativeName, x3_scriptInvSetFalloffFractions, 2},
    {0, 0, 0},
};
