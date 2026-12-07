#include "common.h"
#include "shared.h"

#include "main/undulate.h"
typedef unsigned char u8;

typedef int s32;

typedef float f32;

#include "main/mapProbeCollision.h"

unsigned char x3_gMapFloorLightObject[48];

/* The floor light object at gMapFloorLightObject, typed by MapCollisionObject of include/main/undulate.h. */
#define gFloorLightObject (*(MapCollisionObject *)x3_gMapFloorLightObject)

/* Resets the floor light object (behaviour bits 0x4800) and binds it to the first floor light mesh (record group 0xA00,
 * keep id -1). */
void x3_mapFloorLightInit(void) {
    MapRecordGroup *floorLightMesh;

    x3_mapCollisionObjectInit(&gFloorLightObject);
    gFloorLightObject.bits = 0x4800;
    floorLightMesh = x3_mapRecordGroupFind(0xA00, -1);
    gFloorLightObject.block = floorLightMesh;
}

/* Unpacks the four 8-bit channels of colour (top byte first, into x) into dst, each scaled to 0..1. */
void x3_mapUnpackVertexColour(Vector4 *outColour, unsigned int colour) {
    float scale = 1.0f / 255.0f;

    outColour->x = ((colour >> 24) & 0xff) * scale;
    outColour->y = ((colour >> 16) & 0xff) * scale;
    outColour->z = ((colour >> 8) & 0xff) * scale;
    outColour->w = (colour & 0xff) * scale;
}

/* A point in world space; mapSegmentProjectRatio reads x and z only. */
typedef struct SegmentPoint {
    f32 x; /* +0x0 */
    f32 y; /* +0x4 */
    f32 z; /* +0x8 */
} SegmentPoint;

/* Ratio t in 0..1 of the projection of point onto the segment start -> end (x and z at +0 and +8). */
f32 x3_mapSegmentProjectRatio(SegmentPoint *segmentStartPoint, SegmentPoint *segmentEndPoint, SegmentPoint *point) {
    f32 startX;
    f32 startZ;
    f32 dx;
    f32 dz;
    f32 segmentRatio;

    startX = segmentStartPoint->x;
    startZ = segmentStartPoint->z;
    dx = segmentEndPoint->x - startX;
    dz = segmentEndPoint->z - startZ;
    segmentRatio = ((dx * (point->x - startX)) + (dz * (point->z - startZ))) / ((dx * dx) + (dz * dz));
    if (segmentRatio < 0.0f) {
        segmentRatio = 0.0f;
    }
    if (segmentRatio > 1.0f) {
        segmentRatio = 1.0f;
    }
    return segmentRatio;
}

/* Same setup as mapFloorLightInit with the keep id of the floor light mesh taken from the caller (native
 * setFloorLightID). */
void x3_mapFloorLightSelect(s32 keepId) {
    MapRecordGroup *floorLightMesh;

    x3_mapCollisionObjectInit(&gFloorLightObject);
    gFloorLightObject.bits = 0x4800;
    floorLightMesh = x3_mapRecordGroupFind(0xA00, keepId);
    gFloorLightObject.block = floorLightMesh;
}

typedef struct MapColouredVertex {
    float x;
    float y;
    float z;
    unsigned int colour;
} MapColouredVertex;

f32 x3_UnduCheck(void *, s32, void *);
void x3_xglVectorScaleAdd(Vector4 *, const Vector4 *, float, const Vector4 *);

/* A vertex offset from the probe point: the vector view, or its four floats. */
typedef union VertexOffset {
    Vector4 v;
    f32 f[4];
} VertexOffset;

/* Blends the three vertex colours of the triangle of the floor light mesh under point into out, weighted by the x/z
 * offsets of point. Returns (kind & 0xF) + 1 on a hit, -1 when there is none. */
s32 x3_mapFloorLightColourAt(Vector4 *outColour, SegmentPoint *point) {
    MapRecordGroup *floorLightMesh;
    MapColouredVertex *vertices;
    MapColouredVertex *vertex;
    MapRecord *hitRecord;
    f32 vertexWeight[3];
    Vector4 vertexColour[3];
    VertexOffset vertexOffset[3];
    f32 segmentRatioFirst;
    f32 segmentRatioSecond;
    f32 segmentRatioThird;
    f32 weightSum;
    /* kept: always 0; the 0 store on the last branch and this index decide the emitted order. */
    s32 firstWeight = 0;

    if (gFloorLightObject.block == 0) {
        outColour->x = 0.0f;
        outColour->y = 0.0f;
        outColour->z = 0.0f;
        outColour->w = 0.0f;
        return -1;
    }
    if (x3_UnduCheck(point, 0, &gFloorLightObject) == -1000.0f) {
        outColour->x = 0.0f;
        outColour->y = 0.0f;
        outColour->z = 0.0f;
        outColour->w = 0.0f;
        return -1;
    }
    hitRecord = gFloorLightObject.record;
    if (hitRecord == 0) {
        outColour->x = 0.0f;
        outColour->y = 0.0f;
        outColour->z = 0.0f;
        outColour->w = 0.0f;
    } else {
        floorLightMesh = gFloorLightObject.block;
        vertices = (MapColouredVertex *)floorLightMesh->vertices;
        vertex = &vertices[hitRecord->vertexIndex[0]];
        x3_mapUnpackVertexColour(&vertexColour[0], vertex->colour);
        vertex = &vertices[hitRecord->vertexIndex[1]];
        x3_mapUnpackVertexColour(&vertexColour[1], vertex->colour);
        vertex = &vertices[hitRecord->vertexIndex[2]];
        x3_mapUnpackVertexColour(&vertexColour[2], vertex->colour);
        vertexOffset[0].v.x = vertices[hitRecord->vertexIndex[0]].x - point->x;
        vertexOffset[0].v.z = vertices[hitRecord->vertexIndex[0]].z - point->z;
        vertexOffset[1].v.x = vertices[hitRecord->vertexIndex[1]].x - point->x;
        vertexOffset[1].v.z = vertices[hitRecord->vertexIndex[1]].z - point->z;
        vertexOffset[2].v.x = vertices[hitRecord->vertexIndex[2]].x - point->x;
        vertexOffset[2].v.z = vertices[hitRecord->vertexIndex[2]].z - point->z;
        vertexWeight[0] = vertexOffset[0].v.z * vertexOffset[1].v.x - vertexOffset[0].v.x * vertexOffset[1].v.z;
        vertexWeight[1] = vertexOffset[1].v.z * vertexOffset[2].v.x - vertexOffset[1].v.x * vertexOffset[2].v.z;
        vertexWeight[2] = vertexOffset[2].v.z * vertexOffset[0].v.x - vertexOffset[2].v.x * vertexOffset[0].v.z;
        /* kept: the vertices are read as SegmentPoint (x and z at +0 and +8); the point prototype of
         * main/mapProbeCollision.h takes SegmentPoint, so one typedef cannot serve both. */
        segmentRatioFirst = x3_mapSegmentProjectRatio((SegmentPoint *)&vertices[hitRecord->vertexIndex[0]],
                                                   (SegmentPoint *)&vertices[hitRecord->vertexIndex[1]], point);
        segmentRatioSecond = x3_mapSegmentProjectRatio((SegmentPoint *)&vertices[hitRecord->vertexIndex[1]],
                                                    (SegmentPoint *)&vertices[hitRecord->vertexIndex[2]], point);
        segmentRatioThird = x3_mapSegmentProjectRatio((SegmentPoint *)&vertices[hitRecord->vertexIndex[2]],
                                                   (SegmentPoint *)&vertices[hitRecord->vertexIndex[0]], point);
        if (vertexWeight[0] != 0.0f) {
            vertexWeight[0] = 1.0f / vertexWeight[0];
        }
        if (vertexWeight[1] != 0.0f) {
            vertexWeight[1] = 1.0f / vertexWeight[1];
        }
        if (vertexWeight[2] != 0.0f) {
            vertexWeight[2] = 1.0f / vertexWeight[2];
            firstWeight = 0;
        }
        weightSum = vertexWeight[0] + vertexWeight[1] + vertexWeight[2];
        vertexWeight[0] = vertexWeight[firstWeight] / weightSum;
        vertexWeight[1] = vertexWeight[1] / weightSum;
        vertexWeight[2] = vertexWeight[2] / weightSum;
        outColour->w = 0.0f;
        outColour->z = 0.0f;
        outColour->y = 0.0f;
        outColour->x = 0.0f;
        x3_xglVectorScaleAdd(outColour, &vertexColour[0], vertexWeight[0] * (1.0f - segmentRatioFirst), outColour);
        x3_xglVectorScaleAdd(outColour, &vertexColour[1], vertexWeight[0] * segmentRatioFirst, outColour);
        x3_xglVectorScaleAdd(outColour, &vertexColour[1], vertexWeight[1] * (1.0f - segmentRatioSecond), outColour);
        x3_xglVectorScaleAdd(outColour, &vertexColour[2], vertexWeight[1] * segmentRatioSecond, outColour);
        x3_xglVectorScaleAdd(outColour, &vertexColour[2], vertexWeight[2] * (1.0f - segmentRatioThird), outColour);
        x3_xglVectorScaleAdd(outColour, &vertexColour[0], vertexWeight[2] * segmentRatioThird, outColour);
        return (gFloorLightObject.kind & 0xf) + 1;
    }
    return -1;
}
