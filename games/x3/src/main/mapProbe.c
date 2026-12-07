#include "common.h"

#include "shared.h"
#include "main/undulate.h"

#define ANGLE_PI 3.1415904f
#define ANGLE_TAU 6.2831807f

/* Wraps the x and y angles of pos into [-pi, pi] by steps of 2*pi; a camera helper called from the camera code
 * (cameraWave.c, cameraTrack.c, cameraViewFit.c, battleCamShotState.c). */
void x3_cameraAnglesWrapPi(f32 *pos) {
    f32 angleX;
    f32 angleY;
    f32 xRunning;
    f32 xStepped;
    f32 yRunning;
    f32 yStepped;

    angleX = pos[0];
    xRunning = angleX;
    if (ANGLE_PI < angleX) {
        do {
            xStepped = xRunning - ANGLE_TAU;
            xRunning = xStepped;
        } while (ANGLE_PI < xStepped);
        angleX = xStepped;
        pos[0] = angleX;
    }
    xRunning = angleX;
    if (angleX < -ANGLE_PI) {
        do {
            xStepped = xRunning + ANGLE_TAU;
            xRunning = xStepped;
        } while (xStepped < -ANGLE_PI);
        angleX = xStepped;
        pos[0] = angleX;
    }
    angleY = pos[1];
    yRunning = angleY;
    if (ANGLE_PI < angleY) {
        do {
            yStepped = yRunning - ANGLE_TAU;
            yRunning = yStepped;
        } while (ANGLE_PI < yStepped);
        angleY = yStepped;
        pos[1] = angleY;
    }
    yRunning = angleY;
    if (angleY < -ANGLE_PI) {
        do {
            yStepped = yRunning + ANGLE_TAU;
            yRunning = yStepped;
        } while (yStepped < -ANGLE_PI);
        angleY = yStepped;
        pos[1] = angleY;
    }
}

/* The guide probe object. It binds a guide mesh (group 0x200) for the segment tests of this file. */
static MapCollisionObject gMapProbeObject;

/* The hits of one segment test. The original kept them at the start of the scratchpad. */
#define PROBE_HIT_LIMIT 80
static Vector4 gMapProbeHitBuffer[PROBE_HIT_LIMIT];

/* Clears the probe object at gMapProbeObjectStorage through mapCollisionObjectInit, then sets its previous record to 0,
 * its bits to 0x803, its height tolerance to 1000 and its hit record to 0. */
void x3_mapProbeObjectInit(void) {
    x3_mapCollisionObjectInit(&gMapProbeObject);
    gMapProbeObject.previousRecord = 0;
    gMapProbeObject.bits = 0x803;
    gMapProbeObject.heightTolerance = 1000.0f;
    gMapProbeObject.record = 0;
}

/* Binds the guide mesh with keep id recordId of record group 0x200 (512 is the group type, not a size) through
 * mapRecordGroupFind and stores it in gMapProbeObject.block; returns 0 when there is none. Nothing is allocated.
 */
s32 x3_mapGuideMeshSelect(s32 recordId) {
    MapRecordGroup *guideMesh = x3_mapRecordGroupFind(512, recordId);

    if (guideMesh == 0) {
        return 0;
    }
    gMapProbeObject.block = guideMesh;
    return 1;
}

u32 x3_mapCollisionGroupAllEdgeHits(Vector4 *probeStart, Vector4 *probeEnd, MapCollisionObject *probe, Vector4 *hitPoints,
                                    u32 maxHits);

/* Collects the crossings of the probe segment with the edges of the guide mesh of gMapProbeObject. It moves both ends
 * by -0.001 and tests; with fewer than two hits it moves them to +0.001 and tests again. Returns the hit count, or 0.
 */
s32 x3_mapProbeSegmentHits(Vector4 *hitBuffer, Vector4 *probeSegment, u32 hitLimit) {
    s32 hits;

    probeSegment[0].x -= 0.001f;
    probeSegment[1].x -= 0.001f;
    hits = x3_mapCollisionGroupAllEdgeHits(probeSegment, probeSegment + 1, &gMapProbeObject, hitBuffer, hitLimit);
    if (hits < 2) {
        probeSegment[0].x += 0.002f;
        probeSegment[1].x += 0.002f;
        hits =
            x3_mapCollisionGroupAllEdgeHits(probeSegment, probeSegment + 1, &gMapProbeObject, hitBuffer, hitLimit);
        if (hits < 2) {
            return 0;
        }
    }
    return hits;
}

/* Copies into nearestPoint the vertex of the guide mesh whose x offset from the line through centre at angle is
 * smallest. Returns 0 when there is no mesh or it is empty. */
s32 x3_mapProbeNearestPoint(Vector4 *nearestPoint, s32 recordId, Vector4 *centre, f32 angle) {
    MapRecordGroup *guideMesh;
    Vector4 *firstPoint;
    Vector4 *pointCursor;
    s32 pointCount;
    s32 i;
    s32 nearestIndex;
    f32 minDistance;
    f32 distance;

    nearestIndex = 0;
    minDistance = 99999.0f;
    guideMesh = x3_mapRecordGroupFind(512, recordId);
    if (guideMesh == 0) {
        return 0;
    }
    /* The point range of the guide mesh: the vertices up to the planes (the planes follow the vertices in the file). */
    firstPoint = guideMesh->vertices;
    pointCount = (s32)(guideMesh->planes - firstPoint);
    i = 0;
    if (pointCount > 0) {
        pointCursor = firstPoint;
        for (; i < pointCount; i++) {
            distance = __builtin_fabsf(centre->x + sinf(angle) * (pointCursor->z - centre->z) - pointCursor->x);
            /* kept: the empty then-branch is the shape the match needs. */
            if (minDistance <= distance) {
            } else {
                minDistance = distance;
                nearestIndex = i;
            }
            pointCursor++;
        }
    }
    if (minDistance == 99999.0) {
        return 0;
    }
    *nearestPoint = firstPoint[nearestIndex];
    return 1;
}


/* Fills two points 1000 units from centre along the direction at angle (the sin and cos of angle), with w = 1. */
void x3_mapProbeSegmentEndpoints(Vector4 *points, const Vector4 *centre, f32 angle) {
    points[0].x = sinf(angle) * 1000.0f + centre->x;
    points[0].y = centre->y;
    points[0].z = cosf(angle) * 1000.0f + centre->z;
    points[0].w = 1.0f;
    points[1].x = sinf(angle) * -1000.0f + centre->x;
    points[1].y = centre->y;
    points[1].z = cosf(angle) * -1000.0f + centre->z;
    points[1].w = 1.0f;
}

void x3_mapProbeObjectInit();

/* Resets the guide probe object by running mapProbeObjectInit again. */
void x3_mapProbeObjectReset(void) {
    x3_mapProbeObjectInit();
}

s32 x3_mapProbeSegmentTest(Vector4 *pickedPoint, s32 recordId, f32 radius, Vector4 *probeSegment, Vector4 *origin,
                        f32 angle);
void x3_xglPointProjectOnLine(Vector4 *pickedPoint, Vector4 *pointsBegin, Vector4 *dir, Vector4 *origin);
extern Vector4 x3_gMapProbeForwardAxis;

typedef struct ProbeSpan {
    unsigned char unmodeled_00[0x4];
    f32 angle;
} ProbeSpan;

/* Span hit test: tests the picked point along the span angle (mapProbeSegmentTest) and, when the first test misses,
 * again from the centre at angle 0 with the origin moved along gMapProbeForwardAxis. Returns 1 on a hit, 0 otherwise.
 */
s32 x3_mapProbeSpanHit(Vector4 *centre, s32 recordId, Vector4 *origin, ProbeSpan *probeSpan, f32 radius) {
    Vector4 points[2];
    s32 hitResults[2];
    Vector4 scaledOrigin;
    f32 angle;
    s32 firstHit;
    s32 secondHit;

    angle = probeSpan->angle;
    memset(hitResults, 0, sizeof(hitResults));
    x3_mapProbeSegmentEndpoints(points, origin, angle);
    hitResults[0] = x3_mapProbeSegmentTest(centre, recordId, radius, points, origin, angle);
    firstHit = hitResults[0];
    if (firstHit == 2) {
        return 1;
    }
    if (firstHit == -2) {
        return 1;
    }
    if (firstHit == -1) {
        if (x3_mapProbeNearestPoint(centre, recordId, origin, angle) == 0) {
            return 0;
        }
    }
    radius = radius * cosf(angle);
    angle = 0.0f;
    x3_mapProbeSegmentEndpoints(points, centre, angle);
    x3_xglPointProjectOnLine(&scaledOrigin, points, &x3_gMapProbeForwardAxis, origin);
    scaledOrigin.y = origin->y;
    scaledOrigin.z = origin->z;
    secondHit = x3_mapProbeSegmentTest(centre, recordId, radius, points, &scaledOrigin, angle);
    /* kept: the store to hitResults[1] is part of the match. */
    hitResults[1] = secondHit;
    if (secondHit > 0 || hitResults[0] > 0) {
        return 1;
    }
    return 0;
}

#define PROBE_HIT_BUFFER gMapProbeHitBuffer

void x3_xglSegmentSelectAxis(Vector4 *probeSegment);
s32 x3_xglSegmentSphereHit(Vector4 *pickedPoint, Vector4 *hitBuffer, s32 hits, Vector4 *origin, f32 radius);
s32 x3_xglPointListFindDistance(Vector4 *pickedPoint, Vector4 *hitBuffer, s32 hits, Vector4 *origin, f32 radius);
s32 x3_xglPointListFindAxisExtreme(Vector4 *pickedPoint, Vector4 *hitBuffer, s32 hits);

/* Probe test of one segment against the guide mesh with keep id recordId. Returns 2 for a sphere hit, 1 for a distance
 * or axis-extreme hit, -1 when the probe finds no hit and -2 when there is no guide mesh. */
s32 x3_mapProbeSegmentTest(Vector4 *pickedPoint, s32 recordId, f32 radius, Vector4 *probeSegment, Vector4 *origin,
                        f32 angle) {
    s32 hitCount;
    s32 sphereHit;

    if (x3_mapGuideMeshSelect(recordId) == 0) {
        return -2;
    }
    hitCount = x3_mapProbeSegmentHits(PROBE_HIT_BUFFER, probeSegment, PROBE_HIT_LIMIT);
    if (hitCount == 0) {
        return -1;
    }
    x3_xglSegmentSelectAxis(probeSegment);
    sphereHit = x3_xglSegmentSphereHit(pickedPoint, PROBE_HIT_BUFFER, hitCount, origin, radius);
    if (sphereHit != 0) {
        return 2;
    }
    if (x3_xglPointListFindDistance(pickedPoint, PROBE_HIT_BUFFER, hitCount, origin, radius) != 0) {
        return 1;
    }
    if (x3_xglPointListFindAxisExtreme(pickedPoint, PROBE_HIT_BUFFER, hitCount) != 0) {
        return 1;
    }
    return -1;
}

Vector4 x3_gMapProbeForwardAxis = {0.0f, 0.0f, 1.0f, 1.0f};
