#include "common.h"

#include "shared.h"
#include "main/undulate.h"

/* Intersects segment probeStart-probeEnd with segment edgeStart-edgeEnd in the XZ plane; writes the 3D hit (Y from
 * segment B) and returns 1 when both fractions lie in [0, 1]. */
int x3_mapCollisionSegmentIntersectXZ(Vector4 *probeStart, Vector4 *probeEnd, Vector4 *edgeStart, Vector4 *edgeEnd,
                                   Vector4 *hit) {
    Vector4 dirA;
    Vector4 dirB;
    f32 denom;
    f32 fractionB;
    f32 fractionA;
    double absX;
    double absZ;

    dirA.x = probeEnd->x - probeStart->x;
    dirA.z = probeEnd->z - probeStart->z;
    dirB.x = edgeEnd->x - edgeStart->x;
    dirB.z = edgeEnd->z - edgeStart->z;
    denom = dirB.x * dirA.z - dirB.z * dirA.x;
    if (denom == 0.0f) {
        return 0;
    }
    fractionB = (dirA.x * (edgeStart->z - probeStart->z) - dirA.z * (edgeStart->x - probeStart->x)) / denom;
    if (!(0.0f <= fractionB) || !(fractionB <= 1.0f)) {
        return 0;
    }

    absX = dirA.x;
    if (absX < 0.0) {
        absX = 0.0 - absX;
    }
    absZ = dirA.z;
    if (absZ < 0.0) {
        absZ = 0.0 - absZ;
    }
    if (absX > absZ) {
        fractionA = (edgeStart->x + dirB.x * fractionB - probeStart->x) / dirA.x;
    } else {
        fractionA = (edgeStart->z + dirB.z * fractionB - probeStart->z) / dirA.z;
    }
    if (0.0f <= fractionA && fractionA <= 1.0f) {
        hit->x = probeStart->x + dirA.x * fractionA;
        hit->y = edgeStart->y + (edgeEnd->y - edgeStart->y) * fractionB;
        hit->z = probeStart->z + dirA.z * fractionA;
        return 1;
    }
    return 0;
}

/* The collision object at the probe: its group pointer sits at +0x1C (the block of MapCollisionObject). */
typedef struct MapCollisionProbe {
    unsigned char unmodeled_00[0x1C];
    MapFixupEntry *collisionGroup;
} MapCollisionProbe;

/* Walks the triangles of probe->collisionGroup and tests every open edge (neighbour -1) against the probe segment
 * probeStart-probeEnd; writes up to maxHits hits to hitPoints and returns their count. */
u32 x3_mapCollisionGroupOpenEdgeHits(Vector4 *probeStart, Vector4 *probeEnd, MapCollisionProbe *probe, Vector4 *hitPoints,
                                  u32 maxHits) {
    MapFixupEntry *collisionGroup = probe->collisionGroup;
    MapRecord *triangles = collisionGroup->records;
    u16 triangleCount = collisionGroup->recordCount;
    Vector4 *vertices = collisionGroup->vertices;
    u32 hits = 0;
    u32 k;

    for (k = 0; k < triangleCount; k++) {
        if (triangles[k].neighbour[0] == -1) {
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangles[k].vertexIndex[0]],
                                               &vertices[triangles[k].vertexIndex[1]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
        }
        if (triangles[k].neighbour[1] == -1) {
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangles[k].vertexIndex[1]],
                                               &vertices[triangles[k].vertexIndex[2]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
        }
        if (triangles[k].neighbour[2] == -1) {
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangles[k].vertexIndex[2]],
                                               &vertices[triangles[k].vertexIndex[0]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
        }
    }
    return hits;
}

/* Tests all three edges of every triangle of probe->collisionGroup against the probe segment (not only the open edges,
 * unlike mapCollisionGroupOpenEdgeHits), as a pointer walk with a do-while; writes up to maxHits hits to hitPoints and
 * returns their count. mapProbeSegmentHits in mapProbe.c calls this one. */
u32 x3_mapCollisionGroupAllEdgeHits(Vector4 *probeStart, Vector4 *probeEnd, MapCollisionProbe *probe, Vector4 *hitPoints,
                                 u32 maxHits) {
    MapFixupEntry *collisionGroup;
    MapRecord *triangles;
    MapRecord *triangle;
    u16 triangleCount;
    Vector4 *vertices;
    u32 hits;
    u32 k;

    hits = 0;
    collisionGroup = probe->collisionGroup;
    triangles = collisionGroup->records;
    triangleCount = collisionGroup->recordCount;
    vertices = collisionGroup->vertices;

    k = 0;
    if (triangleCount != 0) {
        triangle = triangles;
        do {
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangle->vertexIndex[0]],
                                               &vertices[triangle->vertexIndex[1]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangle->vertexIndex[1]],
                                               &vertices[triangle->vertexIndex[2]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
            if (x3_mapCollisionSegmentIntersectXZ(probeStart, probeEnd, &vertices[triangle->vertexIndex[2]],
                                               &vertices[triangle->vertexIndex[0]], &hitPoints[hits])) {
                hits++;
                if (hits >= maxHits) {
                    return hits;
                }
            }
            triangle++;
            k++;
        } while (k < triangleCount);
    }
    return hits;
}

/* Copies the three vertices of the first triangle of probe->collisionGroup into cornerPoints[0..2]. */
void x3_mapCollisionTriangleCorners(MapCollisionProbe *probe, Vector4 *cornerPoints) {
    MapFixupEntry *collisionGroup = probe->collisionGroup;
    MapRecord *triangle = collisionGroup->records;

    cornerPoints[0] = collisionGroup->vertices[triangle->vertexIndex[0]];
    cornerPoints[1] = collisionGroup->vertices[triangle->vertexIndex[1]];
    cornerPoints[2] = collisionGroup->vertices[triangle->vertexIndex[2]];
}
