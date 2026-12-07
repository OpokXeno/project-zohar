#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/undulate.h"
/* One value of the scratchpad block at 0x70000000 (the work area of the path search). */
#define SPAD(type, offset) (*(type *)(0x70000000 + (offset)))

typedef float f32;

typedef short s16;

typedef int s32;

typedef unsigned char u8;

typedef long long s64;

static f32 gPointScratchX;
static f32 gPointScratchY;

/* One 0x10-byte path point: the position sits at +0x04. */
typedef struct PathPoint {
    s32 unk_00;
    f32 position;
    u8 unk_08[0x8];
} PathPoint;

/* The actor that a path agent walks for, at +0x30 of the agent (the owner). */
typedef struct PathAgentOwner {
    u8 unk_00[0x14];
    f32 radius; /* +0x14 */
    u8 unk_18[0x24 - 0x18];
    f32 center; /* +0x24 */
    u8 unk_28[0x6A0 - 0x28];
    s32 ownerValue; /* +0x6A0 */
    u8 unk_6A4[0x6CC - 0x6A4];
    f32 boundRadius; /* +0x6CC */
} PathAgentOwner;

/* Path agent. */
typedef struct PathAgentPathView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x4C - 0x34];
    PathPoint *pathPoints; /* +0x4C: PathPoint array */
    u8 unk_50[0x6A - 0x50];
    s16 steerFrames;         /* +0x6A */
    s16 pointCapacityLess20; /* +0x6C */
    s16 pointsAhead;         /* +0x6E */
    s16 nextWaypoint;        /* +0x70 */
    s16 lastWaypoint;        /* +0x72 */
    s16 framesSinceSearch;   /* +0x74 */
    u8 unk_76[0x78 - 0x76];
    s32 stateFlags; /* +0x78 */
    u8 unk_7C[0x80 - 0x7C];
    s32 agentBits;          /* +0x80 */
    s16 forwardCheckIndex;  /* +0x84 */
    s16 backwardCheckIndex; /* +0x86 */
} PathAgentPathView;

/* Path agent: record of 0xB0 bytes in the table at gPathAgentTable (the main view of the record; the other views below
 * name other fields). */
typedef struct PathAgent {
    Vector4 pendingVector; /* +0x00: copied in when the pending bit 0x400 is set */
    u8 unk_10[0x20 - 0x10];
    Vector4 heading; /* +0x20 */
    u8 unk_30[0x38 - 0x30];
    s32 walkerTriangle;  /* +0x38 */
    s32 goalTriangle;    /* +0x3C */
    s32 fromPoint;       /* +0x40 */
    s32 toPoint;         /* +0x44 */
    s32 pendingToPoint;  /* +0x48 */
    s32 linkedSegment;   /* +0x4C */
    s32 pathTriangles;   /* +0x50 */
    s32 avoidBlock;      /* +0x54 */
    s32 detourTriangles; /* +0x58 */
    u8 unk_5C[0x68 - 0x5C];
    s16 limit;               /* +0x68 */
    s16 steerFrames;         /* +0x6A */
    s16 pointCapacityLess20; /* +0x6C */
    s16 pointsAhead;         /* +0x6E */
    s16 nextWaypoint;        /* +0x70 */
    s16 lastWaypoint;        /* +0x72 */
    s16 framesSinceSearch;   /* +0x74 */
    s16 sideSign;            /* +0x76 */
    s32 avoidWord;           /* +0x78 */
    f32 scale;               /* +0x7C */
    s32 agentBits;           /* +0x80: read as a 64-bit word by the length and scale paths */
    s16 forwardCheckIndex;   /* +0x84 */
    s16 backwardCheckIndex;  /* +0x86 */
    u8 unk_88[0x90 - 0x88];
    u8 steerOutput[0x14]; /* +0x90 */
    s32 steerFlags;       /* +0xA4 */
    u8 unk_A8[0x08];
} PathAgent;

/* 0x40-byte obstacle entry in the table at gObstacleTable. */
typedef struct ObstacleEntry {
    u8 unk_00[0x2C];
    s32 active; /* +0x2C */
    u8 unk_30[0x10];
} ObstacleEntry;

/* Stores the scratch point (gPointScratchX, gPointScratchY) that bounds the XZ probes and flood fills. */
void x3_pointScratchSet(f32 x, f32 y) {
    gPointScratchX = x;
    gPointScratchY = y;
}

extern void x3_xglVectorScaleAddXYZ(Vector4 *destination, const Vector4 *source, float scale, const Vector4 *addend);

/*
 * Returns 1 when the probe segment (probeStart-probeEnd) crosses the edge
 * (edgeStart-edgeEnd) in the XZ plane, the edge crossing lies inside the
 * scratch window [gPointScratchX, gPointScratchY] and the crossing is on the probe.
 */
s32 x3_probeCrossesEdgeXZ(Vector4 *probeStart, Vector4 *probeEnd, Vector4 *edgeStart, Vector4 *edgeEnd) {
    Vector4 probeDir;
    Vector4 edgeDir;
    Vector4 crossing;
    f32 denominator;
    f32 edgeFraction;
    f32 probeFraction;
    double absProbeX;
    double absProbeZ;

    probeDir.x = probeEnd->x - probeStart->x;
    probeDir.z = probeEnd->z - probeStart->z;
    edgeDir.x = edgeEnd->x - edgeStart->x;
    edgeDir.z = edgeEnd->z - edgeStart->z;
    denominator = edgeDir.x * probeDir.z - edgeDir.z * probeDir.x;
    if (denominator == 0.0f) {
        return 0;
    }
    edgeFraction =
        (probeDir.x * (edgeStart->z - probeStart->z) - probeDir.z * (edgeStart->x - probeStart->x)) / denominator;
    if (!(gPointScratchX <= edgeFraction) || !(edgeFraction <= gPointScratchY)) {
        return 0;
    }

    x3_xglVectorScaleAddXYZ(&crossing, &edgeDir, edgeFraction, edgeStart);

    absProbeX = probeDir.x;
    if (absProbeX < 0.0) {
        absProbeX = 0.0 - absProbeX;
    }
    absProbeZ = probeDir.z;
    if (absProbeZ < 0.0) {
        absProbeZ = 0.0 - absProbeZ;
    }
    if (absProbeX > absProbeZ) {
        probeFraction = (crossing.x - probeStart->x) / probeDir.x;
    } else {
        probeFraction = (crossing.z - probeStart->z) / probeDir.z;
    }
    if (0.0f <= probeFraction && probeFraction <= 1.0f) {
        return 1;
    }
    return 0;
}

/*
 * Squared XZ distance from point to the segment start-end. The closest point
 * offset (point minus closest point) is written to offset.
 */
f32 x3_segmentPointDistanceSquaredXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, Vector4 *closestOffset) {
    Vector4 segment;
    Vector4 perpendicular;
    f32 segmentT;
    f32 deltaX;
    f32 deltaZ;
    f32 squaredDeltaX;

    segment.x = segmentEnd->x - segmentStart->x;
    segment.z = segmentEnd->z - segmentStart->z;
    perpendicular.x = -segment.z;
    perpendicular.z = segment.x;
    segmentT = (perpendicular.x * ((segmentStart->z - point->z) - segment.x * 0.5f) -
                segment.x * ((segmentStart->x - point->x) - perpendicular.x * 0.5f)) /
               (segment.x * segment.x - segment.z * perpendicular.x);
    if (0.0f <= segmentT && segmentT <= 1.0f) {
        closestOffset->x = point->x - (segmentStart->x + segment.x * segmentT);
        closestOffset->z = point->z - (segmentStart->z + segment.z * segmentT);
        return closestOffset->x * closestOffset->x + closestOffset->z * closestOffset->z;
    }
    if (segmentT > 0.0f) {
        deltaX = point->x - segmentEnd->x;
        closestOffset->x = deltaX;
        squaredDeltaX = deltaX * deltaX;
        deltaZ = point->z - segmentEnd->z;
    } else {
        deltaX = point->x - segmentStart->x;
        closestOffset->x = deltaX;
        squaredDeltaX = deltaX * deltaX;
        deltaZ = point->z - segmentStart->z;
    }
    closestOffset->z = deltaZ;
    return squaredDeltaX + deltaZ * deltaZ;
}

typedef struct PathTriangle {
    u8 unk_00[2];
    s16 tags[3]; /* +2: -1 when the edge is unused */
    u16 pointA;  /* +8 */
    u16 pointB;  /* +10 */
    u16 pointC;  /* +12 */
    u8 unk_0E[2];
} PathTriangle;

/* kept apart: +0x38 recordA, +0x40 fromPoint and the +0x6C..+0x72 index fields name other types or offsets than
 * PathAgentPathView */
typedef struct PathSearchView {
    u8 unk_00[0x38];
    PathTriangle *recordA; /* +0x38 */
    PathTriangle *recordB; /* +0x3C */
    Vector4 *fromPoint;    /* +0x40 */
    Vector4 *toPoint;      /* +0x44 */
    u8 unk_48[4];
    Vector4 *points; /* +0x4C */
    s16 *indices;    /* +0x50 */
    u8 unk_54[0x60 - 0x54];
    f32 scale; /* +0x60 */
    u8 unk_64[0x6C - 0x64];
    s16 maxNodes; /* +0x6C */
    u8 unk_6E[2];
    s16 index;  /* +0x70 */
    s16 index2; /* +0x72 */
} PathSearchView;

void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, f32 scale);
s32 x3_gSysHandle[9];

typedef struct ScratchWork {
    s16 *listA;            /* +0x00 */
    s16 *listB;            /* +0x04 */
    s16 *parentsInit;      /* +0x08 */
    s16 *countsInit;       /* +0x0C */
    u8 *visitedInit;       /* +0x10 */
    Vector4 *pathInit;     /* +0x14 */
    s32 visitedSize;       /* +0x18 */
    s16 mask;              /* +0x1C */
    s16 generation;        /* +0x1E */
    s16 *counts;           /* +0x20 */
    PathTriangle *records; /* +0x24 */
    Vector4 *points;       /* +0x28 */
    Vector4 *probeStart;   /* +0x2C */
    Vector4 *probeEnd;     /* +0x30 */
    u8 *visited;           /* +0x34 */
    s16 *lists[2];         /* +0x38 */
    s16 *parents;          /* +0x40 */
} ScratchWork;

typedef struct ScratchBody {
    u8 unk_00[48];
    s16 *lists[2];
} ScratchBody;

typedef union {
    Vector4 v;
    s32 words[4];
} Vector4Words;

Vector4 *x3_MMathNormalizeVector2(Vector4 *outVector, const Vector4 *inputVector);
s32 x3_probeSegmentBlocked();

/*
 * Breadth-first walk over the segment's edge records in the scratchpad work
 * area. movingFloorKeepId selects the start and end points (and whether the probe is
 * nudged sideways for a second pass). Each boundary edge is tested against the
 * probe with probeCrossesEdgeXZ; returns 1 on the first crossing, 0 when the walk ends.
 */
/* kept: the path agent record is the same block read as its PathSearchView view; every caller passes (PathSearchView *)
 * actor. */
s32 x3_probeSegmentBlocked(PathSearchView *segmentDesc, u32 probeFlags) {
    Vector4Words direction;
    Vector4Words probeEnd;
    Vector4Words probeStart;
    s32 *sysWords;
    PathTriangle *records;
    s32 pass;
    s16 targetNode;
    s16 startNode;
    s32 passCount;
    s32 pointIndex;
    s32 endIndex;
    s32 listRead;
    s32 listWrite;
    s32 found;
    s32 j;
    s16 *readCursor;
    PathTriangle *record;
    s16 *counts;
    ScratchBody *listView;
    ScratchWork *scratch;

    scratch = &SPAD(ScratchWork, 0x0);
    sysWords = (s32 *)x3_gSysHandle[0];
    records = (PathTriangle *)(sysWords + 4);
    scratch->records = records;
    scratch->points = (Vector4 *)sysWords[1];
    scratch->lists[0] = scratch->listA;
    scratch->lists[1] = scratch->listB;
    scratch->counts = scratch->countsInit;
    scratch->visited = scratch->visitedInit;

    if (probeFlags & 0x1000000) {
        scratch->probeStart = segmentDesc->points + segmentDesc->index;
        startNode = segmentDesc->recordA - records;
        targetNode = segmentDesc->indices[segmentDesc->index];
        scratch->probeEnd = segmentDesc->fromPoint;
    } else if (probeFlags & 0x2000000) {
        scratch->probeStart = segmentDesc->points + segmentDesc->index2;
        startNode = segmentDesc->recordB - records;
        targetNode = segmentDesc->indices[segmentDesc->index2];
        scratch->probeEnd = segmentDesc->toPoint;
    } else if (probeFlags & 0x4000000) {
        pointIndex = probeFlags & 0x7BFFFFFF;
        scratch->probeStart = segmentDesc->points + pointIndex;
        startNode = segmentDesc->recordA - records;
        targetNode = segmentDesc->indices[pointIndex];
        scratch->probeEnd = segmentDesc->fromPoint;
    } else if (probeFlags & 0x8000000) {
        pointIndex = probeFlags & 0x77FFFFFF;
        scratch->probeStart = segmentDesc->points + pointIndex;
        startNode = segmentDesc->recordB - records;
        targetNode = segmentDesc->indices[pointIndex];
        scratch->probeEnd = segmentDesc->toPoint;
    } else if (probeFlags & 0x10000000) {
        endIndex = probeFlags & 0x6FFFFFFF;
        scratch->probeStart = segmentDesc->points + segmentDesc->index;
        startNode = segmentDesc->indices[endIndex];
        endIndex <<= 4;
        scratch->probeEnd = (Vector4 *)((u8 *)segmentDesc->points + endIndex);
        targetNode = segmentDesc->indices[segmentDesc->index];
    } else if (probeFlags & 0x20000000) {
        scratch->probeStart = segmentDesc->toPoint;
        startNode = segmentDesc->recordB - records;
        targetNode = segmentDesc->recordA - records;
        scratch->probeEnd = segmentDesc->fromPoint;
    } else {
        scratch->probeStart = segmentDesc->fromPoint;
        startNode = segmentDesc->recordA - records;
        targetNode = segmentDesc->recordB - records;
        scratch->probeEnd = segmentDesc->toPoint;
    }

    passCount = 1;
    if ((s32)probeFlags >= 0) {
        passCount = 2;
        direction.v.x = -(scratch->probeEnd->z - scratch->probeStart->z);
        direction.v.z = scratch->probeEnd->x - scratch->probeStart->x;
        direction.v.y = 0.0f;
        x3_MMathNormalizeVector2(&direction.v, &direction.v);
        x3_xglVectorScaleXYZ(&direction.v, &direction.v, segmentDesc->scale);
    }

    for (pass = 0; pass < passCount; pass++) {
        if (scratch->generation < 8) {
            scratch->mask = 1 << scratch->generation;
            scratch->generation++;
        } else {
            scratch->mask = 1;
            scratch->generation = 1;
            memset(scratch->visitedInit, 0, scratch->visitedSize);
        }

        if ((s32)probeFlags < 0) {
            Vector4 *endPoint = scratch->probeEnd;
            Vector4 *startPoint = scratch->probeStart;

            probeEnd.v = *endPoint;
            probeStart.v = *startPoint;
        } else if (pass != 0) {
            probeEnd.v.x = scratch->probeEnd->x + direction.v.x;
            probeEnd.v.y = scratch->probeEnd->y;
            probeEnd.v.z = scratch->probeEnd->z + direction.v.z;
            probeStart.v.x = scratch->probeStart->x + direction.v.x;
            probeStart.v.y = scratch->probeStart->y;
            probeStart.v.z = scratch->probeStart->z + direction.v.z;
        } else {
            probeEnd.v.x = scratch->probeEnd->x - direction.v.x;
            probeEnd.v.y = scratch->probeEnd->y;
            probeEnd.v.z = scratch->probeEnd->z - direction.v.z;
            probeStart.v.x = scratch->probeStart->x - direction.v.x;
            probeStart.v.y = scratch->probeStart->y;
            probeStart.v.z = scratch->probeStart->z - direction.v.z;
        }

        listView = (ScratchBody *)scratch;
        counts = SPAD(s16 *, 32);
        counts[0] = 1;
        listRead = 0;
        listWrite = 1;
        SPAD(s16 *, 56)[0] = (s16)startNode;
        listView = (ScratchBody *)((u8 *)listView + 8);
        for (;;) {
            s16 *writeList;
            s16 *readCount = &counts[listRead];
            s16 *writeCount = &counts[listWrite];

            *writeCount = 0;
            found = 0;
            readCursor = listView->lists[listRead];
            writeList = listView->lists[listWrite];
            for (j = 0; j < *readCount; j++) {
                /* kept: the scratchpad is read through SPAD() derefs here; ScratchWork
                 * member access puts these loads in other alias sets and breaks the match. */
                record = &SPAD(PathTriangle *, 36)[*readCursor];
                if (record->tags[0] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart.v, &probeEnd.v, &SPAD(Vector4 *, 40)[record->pointA],
                                           &SPAD(Vector4 *, 40)[record->pointB])) {
                        return 1;
                    }
                } else if (!(SPAD(u8 *, 52)[record->tags[0]] & SPAD(s16, 28))) {
                    writeList[(*writeCount)++] = record->tags[0];
                    SPAD(u8 *, 52)[record->tags[0]] = (u8)SPAD(s16, 28);
                }
                if (record->tags[1] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart.v, &probeEnd.v, &SPAD(Vector4 *, 40)[record->pointB],
                                           &SPAD(Vector4 *, 40)[record->pointC])) {
                        return 1;
                    }
                } else if (!(SPAD(u8 *, 52)[record->tags[1]] & SPAD(s16, 28))) {
                    writeList[(*writeCount)++] = record->tags[1];
                    SPAD(u8 *, 52)[record->tags[1]] = (u8)SPAD(s16, 28);
                }
                if (record->tags[2] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart.v, &probeEnd.v, &SPAD(Vector4 *, 40)[record->pointC],
                                           &SPAD(Vector4 *, 40)[record->pointA])) {
                        return 1;
                    }
                } else if (!(SPAD(u8 *, 52)[record->tags[2]] & SPAD(s16, 28))) {
                    writeList[(*writeCount)++] = record->tags[2];
                    SPAD(u8 *, 52)[record->tags[2]] = (u8)SPAD(s16, 28);
                }
                if (*readCursor == targetNode) {
                    found = 1;
                }
                readCursor++;
            }
            if (found || *writeCount == 0) {
                break;
            }
            listWrite = listRead;
            listRead++;
            listRead &= 1;
            counts = SPAD(s16 *, 32);
        }
    }
    return 0;
}

typedef struct ProbeTriangle {
    s16 unk_00;
    s16 neighbor[3]; /* +0x02: -1 when the edge borders nothing */
    u16 vertex[3];   /* +0x08 */
    u8 unk_0E[2];
} ProbeTriangle;

typedef struct SysBlock {
    u8 unk_00[4];
    Vector4 *vertices; /* +0x04 */
    u8 unk_08[0x10 - 0x08];
    ProbeTriangle triangles[1]; /* +0x10 */
} SysBlock;

typedef union ProbePoint {
    void *pointer;
    s32 word;
} ProbePoint;

typedef struct ProbeWork {
    s16 *seedList0; /* +0x00 */
    s16 *seedList1; /* +0x04 */
    u8 unk_08[4];
    s16 *seedCounts; /* +0x0C */
    u8 *seedVisited; /* +0x10 */
    u8 unk_14[4];
    s32 visitedSize;          /* +0x18 */
    s16 mask;                 /* +0x1C */
    s16 generation;           /* +0x1E */
    s16 *counts;              /* +0x20 */
    ProbeTriangle *triangles; /* +0x24 */
    PathPoint *vertices;      /* +0x28 */
    ProbePoint probe;         /* +0x2C */
    Vector4 *origin;          /* +0x30 */
    u8 *visited;              /* +0x34 */
    s16 *frontier[2];         /* +0x38 */
} ProbeWork;

/* kept apart: this view reads the same record with other field types than PathAgentPathView */
typedef struct PathAgentDetourView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x38 - 0x34];
    ProbeTriangle *triangle; /* +0x38 */
    u8 unk_3C[0x4C - 0x3C];
    PathPoint *pathPoints; /* +0x4C: PathPoint array */
    u8 unk_50[0x54 - 0x50];
    Vector4 *position;     /* +0x54 */
    s16 *detourTriangle;   /* +0x58 */
    f32 bodyRadiusSquared; /* +0x5C */
    u8 unk_60[0x6A - 0x60];
    s16 steerFrames; /* +0x6A */
    u8 unk_6C[0x6E - 0x6C];
    s16 pointsAhead;  /* +0x6E */
    s16 nextWaypoint; /* +0x70 */
    u8 unk_72[0x86 - 0x72];
    s16 backwardCheckIndex; /* +0x86 */
} PathAgentDetourView;

/*
 * Flood fill over the probe triangles, starting at actor->triangle and looking
 * for detourTriangle. Returns 1.0f when a boundary edge lies within actor->bodyRadiusSquared
 * of the probe (segmentPointDistanceSquaredXZ), 0.0f when the fill ends first.
 */
f32 x3_pathAgentDetourWallNear(PathAgentDetourView *actor) {
    s32 currentSlot;
    s32 nextSlot;
    s32 found;
    s32 processed;
    s32 goalTriangle;
    s16 oldGeneration;
    s16 *currentFrontier;
    s16 *nextFrontier;
    s16 *currentFrontierCount;
    s16 *nextFrontierCount;
    ProbeTriangle *triangle;
    Vector4 closestPoint;
    SysBlock *sysBlock;
    ProbeWork *scratch;

    scratch = &SPAD(ProbeWork, 0x0);
    sysBlock = (SysBlock *)x3_gSysHandle[0];
    oldGeneration = scratch->generation;
    /* kept: the scratch vertex block is the PathPoint view the probe walk reads */
    scratch->vertices = (PathPoint *)sysBlock->vertices;
    scratch->probe.pointer = actor->pathPoints + actor->nextWaypoint;
    scratch->triangles = sysBlock->triangles;
    scratch->frontier[0] = scratch->seedList0;
    scratch->frontier[1] = scratch->seedList1;
    scratch->counts = scratch->seedCounts;
    scratch->origin = actor->position;
    scratch->visited = scratch->seedVisited;
    if (oldGeneration < 8) {
        scratch->generation = scratch->generation + 1;
        scratch->mask = 1 << oldGeneration;
    } else {
        scratch->mask = 1;
        scratch->generation = 1;
        memset(scratch->seedVisited, 0, scratch->visitedSize);
    }
    goalTriangle = *actor->detourTriangle;
    scratch->counts[0] = 1;
    scratch->frontier[0][0] = (u32)((u8 *)actor->triangle - (u8 *)scratch->triangles) >> 4;
    currentSlot = 0;
    nextSlot = 1;
    for (;; currentSlot &= 1) {
        currentFrontierCount = &scratch->counts[currentSlot];
        nextFrontierCount = &scratch->counts[nextSlot];
        *nextFrontierCount = 0;
        processed = 0;
        found = 0;
        currentFrontier = scratch->frontier[currentSlot];
        nextFrontier = scratch->frontier[nextSlot];
        if (*currentFrontierCount > 0) {
            do {
                triangle = &scratch->triangles[*currentFrontier];
                if (triangle->neighbor[0] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[0]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[1]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ((Vector4 *)&scratch->vertices[triangle->vertex[0]],
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[1]],
                                                      scratch->origin, &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                } else if (!(scratch->visited[triangle->neighbor[0]] & scratch->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbor[0];
                    scratch->visited[triangle->neighbor[0]] = (u8)scratch->mask;
                }
                if (triangle->neighbor[1] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[1]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[2]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ((Vector4 *)&scratch->vertices[triangle->vertex[2]],
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[2]],
                                                      scratch->origin, &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                } else if (!(scratch->visited[triangle->neighbor[1]] & scratch->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbor[1];
                    scratch->visited[triangle->neighbor[1]] = (u8)scratch->mask;
                }
                if (triangle->neighbor[2] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[0]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(scratch->probe.pointer, scratch->origin,
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[2]],
                                                      &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ((Vector4 *)&scratch->vertices[triangle->vertex[0]],
                                                      (Vector4 *)&scratch->vertices[triangle->vertex[2]],
                                                      scratch->origin, &closestPoint) < actor->bodyRadiusSquared) {
                        return 1.0f;
                    }
                } else if (!(scratch->visited[triangle->neighbor[2]] & scratch->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbor[2];
                    scratch->visited[triangle->neighbor[2]] = (u8)scratch->mask;
                }
                processed++;
                if (*currentFrontier++ == goalTriangle) {
                    found = 1;
                }
            } while (processed < *currentFrontierCount);
        }
        if (found != 0) {
            break;
        }
        if (*nextFrontierCount == 0) {
            break;
        }
        nextSlot = currentSlot;
        currentSlot = currentSlot + 1;
    }
    return 0.0f;
}

void x3_pointScratchSet(f32 x, f32 y);

/* Forward waypoint step of the shortcut check: moves forwardCheckIndex through the nextWaypoint..lastWaypoint range,
 * and when the waypoint is inside the owner bound and probeSegmentBlocked finds the way clear (flag 0x4000000) returns
 * 1 after recording the hit. */
s32 x3_pathAgentShortcutForward(PathAgentPathView *actor) {
    PathAgentOwner *owner;
    f32 keyPosition;
    f32 boundCenter;
    f32 boundRadius;
    s32 hit;
    s32 rangeCount;

    x3_pointScratchSet(0.0f, 1.0f);
    hit = 0;
    if (actor->nextWaypoint <= actor->lastWaypoint) {
        rangeCount = actor->lastWaypoint - actor->nextWaypoint + 1;
    } else {
        rangeCount = actor->pointCapacityLess20 - actor->nextWaypoint + actor->lastWaypoint + 1;
    }
    if (rangeCount >= 2) {
        owner = actor->owner;
        boundCenter = owner->center;
        boundRadius = owner->radius;
        keyPosition = actor->pathPoints[actor->forwardCheckIndex].position;
        if (keyPosition <= boundCenter + boundRadius && boundCenter - boundRadius <= keyPosition) {
            if (x3_probeSegmentBlocked((PathSearchView *)actor, actor->forwardCheckIndex | 0x4000000) == 0) {
                hit = 1;
                actor->pointsAhead = rangeCount;
                actor->nextWaypoint = actor->forwardCheckIndex;
                actor->backwardCheckIndex = actor->forwardCheckIndex;
            }
        }
        if (actor->forwardCheckIndex == actor->lastWaypoint) {
            actor->forwardCheckIndex = actor->nextWaypoint;
        } else {
            actor->forwardCheckIndex = actor->forwardCheckIndex + 1;
            if (actor->forwardCheckIndex >= actor->pointCapacityLess20) {
                actor->forwardCheckIndex = 0;
            }
        }
    } else if (actor->pointsAhead != 0) {
        owner = actor->owner;
        boundCenter = owner->center;
        boundRadius = owner->radius;
        keyPosition = actor->pathPoints[actor->forwardCheckIndex].position;
        if (keyPosition <= boundCenter + boundRadius && boundCenter - boundRadius <= keyPosition) {
            if (x3_probeSegmentBlocked((PathSearchView *)actor, 0x40000000) == 0) {
                actor->pointsAhead = 0;
                hit = 1;
            } else {
                actor->pointsAhead = 1;
            }
        }
        actor->forwardCheckIndex = actor->nextWaypoint;
    }
    return hit;
}

/* Backward waypoint step, the mirror of pathAgentShortcutForward: moves backwardCheckIndex down through the range, flag
 * 0x08000000 for the test, 1 when the way is clear. */
s32 x3_pathAgentShortcutBackward(PathAgentPathView *actor) {
    PathAgentOwner *owner;
    f32 keyPosition;
    f32 boundCenter;
    f32 boundRadius;
    s32 hit;
    s32 rangeCount;

    x3_pointScratchSet(0.0f, 1.0f);
    hit = 0;
    if (actor->nextWaypoint <= actor->lastWaypoint) {
        rangeCount = actor->lastWaypoint - actor->nextWaypoint + 1;
    } else {
        rangeCount = actor->pointCapacityLess20 - actor->nextWaypoint + actor->lastWaypoint + 1;
    }
    if (rangeCount >= 2) {
        owner = actor->owner;
        boundCenter = owner->center;
        boundRadius = owner->radius;
        keyPosition = actor->pathPoints[actor->backwardCheckIndex].position;
        if (keyPosition <= boundCenter + boundRadius && boundCenter - boundRadius <= keyPosition) {
            if (x3_probeSegmentBlocked((PathSearchView *)actor, actor->backwardCheckIndex | 0x08000000) == 0) {
                hit = 1;
                actor->pointsAhead = rangeCount;
                actor->lastWaypoint = actor->backwardCheckIndex;
                actor->forwardCheckIndex = actor->backwardCheckIndex;
            }
        }
        if (actor->backwardCheckIndex == actor->nextWaypoint) {
            actor->backwardCheckIndex = actor->lastWaypoint;
        } else {
            actor->backwardCheckIndex = actor->backwardCheckIndex - 1;
            if (actor->backwardCheckIndex < 0) {
                actor->backwardCheckIndex = actor->pointCapacityLess20 - 1;
            }
        }
    } else if (actor->pointsAhead != 0) {
        owner = actor->owner;
        boundCenter = owner->center;
        boundRadius = owner->radius;
        keyPosition = actor->pathPoints[actor->backwardCheckIndex].position;
        if (keyPosition <= boundCenter + boundRadius && boundCenter - boundRadius <= keyPosition) {
            if (x3_probeSegmentBlocked((PathSearchView *)actor, 0x20000000) == 0) {
                actor->pointsAhead = 0;
                hit = 1;
            } else {
                actor->pointsAhead = 1;
            }
        }
        actor->backwardCheckIndex = actor->lastWaypoint;
    }
    return hit;
}

/* Resets both check indexes to 0 when the current waypoint lies inside the owner bound and the probe segment is clear
 * (flag 0x40000000): the path is dropped when the goal is in a straight line. */
void x3_pathAgentShortcutReset(PathAgentPathView *actor) {
    f32 position;
    f32 center;
    f32 radius;
    PathAgentOwner *owner;
    x3_pointScratchSet(0.0f, 1.0f);
    owner = actor->owner;
    center = owner->center;
    radius = owner->radius;
    position = actor->pathPoints[actor->backwardCheckIndex].position;
    if (((position <= (center + radius)) && ((center - radius) <= position)) &&
        (x3_probeSegmentBlocked((PathSearchView *)actor, 0x40000000) == 0)) {
        actor->pointsAhead = 0;
        actor->steerFrames = 0;
    }
}

/* Waypoint shortcut tick. Every 31 frames it flips the forward/backward phase in agentBits (0x200000 / 0x400000), steps
 * the check for that phase and resets the check indexes when pointsAhead is set. Before that it only counts
 * framesSinceSearch. */
void x3_pathAgentShortcutTick(PathAgentPathView *actor) {
    if (actor->framesSinceSearch >= 31) {
        if (actor->agentBits & 0x200000) {
            if (x3_pathAgentShortcutForward(actor) != 0) {
                actor->steerFrames = 0;
            }
            actor->agentBits = (actor->agentBits & ~0x200000) | 0x400000;
        } else if (actor->agentBits & 0x400000) {
            if (x3_pathAgentShortcutBackward(actor) != 0) {
                actor->steerFrames = 0;
            }
            actor->agentBits = (actor->agentBits & ~0x400000) | 0x200000;
        } else {
            actor->agentBits = actor->agentBits | 0x200000;
        }
        if (actor->pointsAhead != 0) {
            x3_pathAgentShortcutReset(actor);
        }
    } else {
        actor->framesSinceSearch = actor->framesSinceSearch + 1;
    }
}

typedef struct PathSysHeader {
    u16 nodeCount;
    u8 unmodeled_02[2];
    Vector4 *points;
    u8 unmodeled_08[8];
    PathTriangle records[1];
} PathSysHeader;

typedef union PathEdge {
    s16 value;
    u16 bits;
} PathEdge;

typedef struct PathScratch {
    s16 *listA;        /* +0x00 */
    s16 *listB;        /* +0x04 */
    s16 *parentsInit;  /* +0x08 */
    s16 *countsInit;   /* +0x0C */
    u8 *visitedInit;   /* +0x10 */
    Vector4 *pathInit; /* +0x14 */
    u8 unmodeled_18[8];
    s16 *counts;           /* +0x20 */
    PathTriangle *records; /* +0x24 */
    Vector4 *points;       /* +0x28 */
    Vector4 *path;         /* +0x2C */
    u8 unmodeled_30[4];
    u8 *visited;   /* +0x34 */
    s16 *lists[2]; /* +0x38 */
    s16 *parents;  /* +0x40 */
} PathScratch;

/* destination = midpoint of source and addend: (source - addend) * 0.5 + addend. */
static inline void setMidpoint(Vector4 *destination, Vector4 *source, Vector4 *addend) {
    Vu0SubVectorXYZ12(destination, source, addend);
    x3_xglVectorScaleAddXYZ(destination, destination, 0.5f, addend);
}

/*
 * Breadth-first search of the triangle graph from recordA to recordB in the
 * scratchpad, then the edge-midpoint path and XZ string pulling (probeCrossesEdgeXZ).
 * Writes the waypoints and node indices to outPoints and outNodes and returns their
 * count, or -1 when there is no path or the scratch overflows.
 */
s32 x3_pathAgentFindPath(PathSearchView *segment, Vector4 **outPoints, s16 **outNodes) {
    s32 *sysBase;
    PathTriangle *edgeRecords;
    s16 goalNode;
    s16 startNode;
    s16 *frontierList0;
    s16 *frontierList1;
    s32 listOrder[2];
    s32 frontierRead;
    s32 frontierWrite;
    s16 searchDepth;
    s16 edgeIndex;
    s16 j;
    s16 k;
    /* walkCount: next-frontier size during the search, then the last path index while pulling (kept: one variable, the
     * emitted order needs it) */
    s16 walkCount;
    s32 waypointCount;
    s16 headIndex;
    s32 maxDepth;
    s32 targetFound;
    s32 frontierEmpty;
    s16 *levelCounts;
    s16 *nodeParents;
    s16 *frontierCursor;
    PathTriangle *edgeRecord;
    s16 neighbourNode;
    ScratchBody *scratchBody;
    PathScratch *pathScratch;

    pathScratch = &SPAD(PathScratch, 0x0);
    sysBase = (s32 *)x3_gSysHandle[0];
    edgeRecords = (PathTriangle *)(sysBase + 4);
    pathScratch->records = edgeRecords;
    startNode = segment->recordA - edgeRecords;
    goalNode = segment->recordB - edgeRecords;
    pathScratch->points = (Vector4 *)sysBase[1];
    pathScratch->lists[0] = pathScratch->listA;
    pathScratch->lists[1] = pathScratch->listB;
    pathScratch->parents = pathScratch->parentsInit;
    pathScratch->counts = pathScratch->countsInit;
    pathScratch->visited = pathScratch->visitedInit;
    pathScratch->path = pathScratch->pathInit;

    for (j = 0; j < ((PathSysHeader *)x3_gSysHandle[0])->nodeCount; j++) {
        pathScratch->parents[j] = 1000;
    }

    levelCounts = pathScratch->counts;
    frontierList0 = pathScratch->lists[0];
    nodeParents = pathScratch->parents;
    listOrder[0] = 0;
    listOrder[1] = 1;
    levelCounts[0] = 1;
    frontierList0[0] = startNode;
    nodeParents[startNode] = 0;
    searchDepth = 1;
    maxDepth = ((u32)0x70004000 - (u32)pathScratch->path) >> 4;
    maxDepth -= 2;
    if (startNode != goalNode) {
        for (;;) {
            targetFound = 0;
            frontierEmpty = 1;
            scratchBody = (ScratchBody *)((u8 *)pathScratch + 8);
            frontierRead = listOrder[0];
            frontierWrite = listOrder[1];
            frontierCursor = scratchBody->lists[frontierRead];
            walkCount = 0;
            frontierList1 = scratchBody->lists[frontierWrite];
            for (j = 0; j < pathScratch->counts[frontierRead]; j++) {
                edgeRecord = &pathScratch->records[*frontierCursor];
                for (k = 0; k < 3; k++) {
                    neighbourNode = edgeRecord->tags[k];
                    if (neighbourNode != -1) {
                        if (searchDepth < nodeParents[neighbourNode]) {
                            nodeParents[neighbourNode] = searchDepth;
                            frontierList1[walkCount++] = edgeRecord->tags[k];
                            frontierEmpty = 0;
                            if (goalNode == edgeRecord->tags[k]) {
                                targetFound = 1;
                            }
                        }
                    }
                }
                frontierCursor++;
            }
            if (frontierEmpty || targetFound) {
                break;
            }
            if (maxDepth < searchDepth) {
                return -1;
            }
            searchDepth++;
            pathScratch->counts[listOrder[1]] = walkCount;
            listOrder[1] = listOrder[0];
            listOrder[0]++;
            listOrder[0] &= 1;
        }
        if (maxDepth < searchDepth || !targetFound) {
            return -1;
        }
        pathScratch->path[0] = *segment->fromPoint;
        levelCounts[0] = searchDepth + 1;
        frontierList0[0] = startNode;
        frontierList0[searchDepth] = goalNode;
        (pathScratch->path + searchDepth)[1] = *segment->toPoint;
        frontierList1 = pathScratch->lists[1];
        ((Vector4Words *)pathScratch->path)->v.w = 1.0f;
        (pathScratch->path + searchDepth)[1].w = 1.0f;
        while (searchDepth > 0) {
            edgeRecord = &pathScratch->records[frontierList0[searchDepth]];
            for (k = 0; k < 3; k++) {
                if (edgeRecord->tags[k] != -1 && nodeParents[edgeRecord->tags[k]] < searchDepth) {
                    PathEdge *edgeSlotPtr = (PathEdge *)frontierList1;
                    frontierList0[searchDepth - 1] = edgeRecord->tags[k];
                    edgeSlotPtr[searchDepth].value = k;
                    if (k == 0) {
                        setMidpoint(&pathScratch->path[searchDepth], &pathScratch->points[edgeRecord->pointA],
                                    &pathScratch->points[edgeRecord->pointB]);
                    } else if (k == 1) {
                        setMidpoint(&pathScratch->path[searchDepth], &pathScratch->points[edgeRecord->pointB],
                                    &pathScratch->points[edgeRecord->pointC]);
                    } else if (k == 2) {
                        setMidpoint(&pathScratch->path[searchDepth], &pathScratch->points[edgeRecord->pointC],
                                    &pathScratch->points[edgeRecord->pointA]);
                    }
                    pathScratch->path[searchDepth].w = 0.5f;
                    break;
                }
            }
            searchDepth--;
        }
        pathScratch->counts[0]++;
        x3_pointScratchSet(0.2f, 0.8f);
        if (pathScratch->counts[0] >= 3) {
            walkCount = pathScratch->counts[0] - 1;
            pathScratch->counts[1] = pathScratch->counts[0] - 1;
            if (walkCount > 0) {
                do {
                    for (searchDepth = walkCount - 2; searchDepth >= 0; searchDepth--) {
                        targetFound = 0;
                        for (j = walkCount - 1; j >= searchDepth; j--) {
                            edgeRecord = &pathScratch->records[frontierList0[j]];
                            edgeIndex = frontierList1[j];
                            if (edgeIndex == 0) {
                                if (!x3_probeCrossesEdgeXZ(&pathScratch->path[walkCount], &pathScratch->path[searchDepth],
                                                        &pathScratch->points[edgeRecord->pointA],
                                                        &pathScratch->points[edgeRecord->pointB])) {
                                    targetFound = 1;
                                    break;
                                }
                            } else if (edgeIndex == 1) {
                                if (!x3_probeCrossesEdgeXZ(&pathScratch->path[walkCount], &pathScratch->path[searchDepth],
                                                        &pathScratch->points[edgeRecord->pointB],
                                                        &pathScratch->points[edgeRecord->pointC])) {
                                    targetFound = 1;
                                    break;
                                }
                            } else if (edgeIndex == 2) {
                                if (!x3_probeCrossesEdgeXZ(&pathScratch->path[walkCount], &pathScratch->path[searchDepth],
                                                        &pathScratch->points[edgeRecord->pointC],
                                                        &pathScratch->points[edgeRecord->pointA])) {
                                    targetFound = 1;
                                    break;
                                }
                            }
                        }
                        if (targetFound) {
                            break;
                        }
                    }
                    if (targetFound) {
                        s16 idx;
                        pathScratch->counts[1]--;
                        idx = pathScratch->counts[1];
                        pathScratch->path[idx] = pathScratch->path[searchDepth + 1];
                        nodeParents[idx] = frontierList0[searchDepth + 1];
                    }
                    walkCount = searchDepth + 1;
                    targetFound = 0;
                } while (walkCount > 0);
            }
            pathScratch->counts[1]--;
            headIndex = pathScratch->counts[1];
            nodeParents[headIndex] = startNode;
            pathScratch->path[headIndex] = pathScratch->path[0];
            nodeParents[pathScratch->counts[0] - 1] = goalNode;
        } else {
            pathScratch->counts[1] = 0;
            nodeParents[0] = startNode;
            nodeParents[1] = goalNode;
        }
    } else {
        pathScratch->path[0] = *segment->fromPoint;
        pathScratch->path[1] = *segment->toPoint;
        frontierList0[0] = goalNode;
        frontierList0[1] = goalNode;
        ((Vector4Words *)pathScratch->path)->v.w = 1.0f;
        ((Vector4Words *)pathScratch->path)[1].v.w = 1.0f;
        pathScratch->parents[0] = goalNode;
        pathScratch->parents[1] = goalNode;
        pathScratch->counts[0] = 2;
        pathScratch->counts[1] = 0;
    }
    *outPoints = &pathScratch->path[pathScratch->counts[1]];
    *outNodes = &pathScratch->parents[pathScratch->counts[1]];
    waypointCount = pathScratch->counts[0] - pathScratch->counts[1];
    return (waypointCount > segment->maxNodes - 2) ? -1 : waypointCount;
}

/* kept apart: this view reads the same record with other field names and types than PathAgentPathView */
typedef struct PathAgentValidityView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x4C - 0x34];
    PathPoint *pathPoints; /* +0x4C: PathPoint array */
    u8 unk_50[0x6A - 0x50];
    s16 steerFrames; /* +0x6A */
    u8 unk_6C[0x6E - 0x6C];
    s16 pointsAhead; /* +0x6E */
    u8 unk_70[0x80 - 0x70];
    s32 stateFlags; /* +0x80 */
    u8 unk_84[0x86 - 0x84];
    s16 backwardCheckIndex; /* +0x86 */
} PathAgentValidityView;

/*
 * One step of the path validity check (stateFlags): in phase 0x20000000 it probes with probeSegmentBlocked
 * and sets 0x20000 when the path is blocked, then moves to phase 0x40000000; in
 * phase 0x40000000 it probes the other way and moves to 0x20000000 (the probe
 * flag depends on pointsAhead). With neither phase set it enters phase 0x20000000.
 */
void x3_pathAgentValidityCheck(PathAgentValidityView *actor) {
    x3_pointScratchSet(0.0f, 1.0f);
    if (actor->stateFlags & 0x20000000) {
        s32 mask = 0x01000000;
        if (actor->pointsAhead == 0) {
            mask = 0x40000000;
        }
        if (x3_probeSegmentBlocked((PathSearchView *)actor, 0x80000000 | mask) != 0) {
            actor->stateFlags |= 0x20000;
        }
        actor->stateFlags = (actor->stateFlags & ~0x20000000) | 0x40000000;
    } else if (actor->stateFlags & 0x40000000) {
        s32 mask = 0x02000000;
        if (actor->pointsAhead == 0) {
            mask = 0x20000000;
        }
        if (x3_probeSegmentBlocked((PathSearchView *)actor, 0x80000000 | mask) != 0) {
            actor->stateFlags |= 0x20000;
        }
        actor->stateFlags = (actor->stateFlags & ~0x40000000) | 0x20000000;
    } else {
        actor->stateFlags |= 0x20000000;
    }
}

typedef struct PathPointView {
    f32 x;
    f32 position;
    f32 z;
    f32 w;
} PathPointView;

/* kept apart: +0x4C pathPoints is PathPointView * here and PathPoint * in PathAgentPathView */
typedef struct PathAgentReplanView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x40 - 0x34];
    Vector4 *position; /* +0x40 */
    u8 unk_44[0x4C - 0x44];
    PathPointView *pathPoints; /* +0x4C: PathPointView array */
    u16 *keyIndices;           /* +0x50 */
    Vector4 *target;           /* +0x54 */
    u8 unk_58[0x5C - 0x58];
    f32 rangeSquared; /* +0x5C */
    u8 unk_60[0x6A - 0x60];
    s16 steerFrames;         /* +0x6A */
    s16 pointCapacityLess20; /* +0x6C */
    s16 pointsAhead;         /* +0x6E */
    u16 nextWaypoint;        /* +0x70 */
    s16 lastWaypoint;        /* +0x72 */
    s16 framesSinceSearch;   /* +0x74 */
    u8 unk_76[0x78 - 0x76];
    u32 flags; /* +0x78 */
    u8 unk_7C[0x80 - 0x7C];
    u32 stateFlags;         /* +0x80 */
    s16 forwardCheckIndex;  /* +0x84 */
    s16 backwardCheckIndex; /* +0x86 */
    u8 unk_88[0xA4 - 0x88];
    u32 steerFlags; /* +0xA4 */
} PathAgentReplanView;

/* * Breadth-first pathfinder over the triangle graph in the scratchpad work * area, followed by edge-midpoint path
 * construction and XZ string-pulling with * probeCrossesEdgeXZ. Writes the resulting point and node pointers to
 * outPoints * and outNodes and returns the waypoint count (or -1 on failure / overflow). */ s32 x3_pathAgentFindPath(PathSearchView *segment, Vector4 **outPoints, s16 **outNodes);

/* Replans the path when stateFlags 0x20000 is set: copies the points that pathAgentFindPath returns, resets the check
 * indexes and runs the shortcut tick six times. When the search fails (-1) it drops the path and sets steerFlags 0x800.
 * Always returns 1. */
s32 x3_pathAgentReplan(PathAgentReplanView *actor) {
    struct {
        PathPointView *keys;
        u16 *indices;
    } keyLookup;
    s32 pointCapacityLess20;
    s32 i;
    u32 newExtraFlags;

    pointCapacityLess20 = 0;
    if (actor->stateFlags & 0x20000) {
        actor->nextWaypoint = 0;
        actor->lastWaypoint = 0;
        actor->pointsAhead = 0;
        pointCapacityLess20 = x3_pathAgentFindPath(actor, &keyLookup.keys, &keyLookup.indices);
        if (pointCapacityLess20 != -1) {
            for (i = 0; i < pointCapacityLess20; i++) {
                actor->pathPoints[i] = keyLookup.keys[i];
                actor->keyIndices[i] = keyLookup.indices[i];
            }
            /* kept: removing this self-cast changes the object code (checked) */
            actor->flags = (u16)actor->flags;
            actor->stateFlags &= ~0x20000;
            actor->nextWaypoint = 0;
            actor->lastWaypoint = pointCapacityLess20 - 1;
            actor->pointsAhead = pointCapacityLess20;
            actor->steerFrames = 0;
            actor->framesSinceSearch = 0;
            actor->backwardCheckIndex = pointCapacityLess20 - 1;
            actor->forwardCheckIndex = 0;
            x3_pathAgentShortcutReset((PathAgentPathView *)actor);
            for (i = 0; i < 6; i++) {
                x3_pathAgentShortcutTick((PathAgentPathView *)actor);
            }
            actor->stateFlags &= ~4;
        }
    }
    if (pointCapacityLess20 == -1) {
        newExtraFlags = actor->steerFlags | 0x800;
        actor->stateFlags &= ~0xE0000;
        actor->stateFlags |= 4;
        actor->steerFlags = newExtraFlags;
        actor->nextWaypoint = 0;
        actor->lastWaypoint = 0;
        actor->pointsAhead = 0;
        actor->steerFrames = 0;
        actor->framesSinceSearch = 0;
        actor->forwardCheckIndex = 0;
        actor->backwardCheckIndex = 0;
        actor->flags = 0;
    }
    return 1;
}

typedef struct PathAgentOwnerView {
    u8 unk_00[0x14];
    f32 radius; /* +0x14 */
    u8 unk_18[0x24 - 0x18];
    f32 center; /* +0x24 */
    u8 unk_28[0x54 - 0x28];
    f32 angle; /* +0x54 */
    u8 unk_58[0x6A0 - 0x58];
    s32 ownerValue; /* +0x6A0 */
    u8 unk_6A4[0x6CC - 0x6A4];
    f32 boundRadius; /* +0x6CC */
} PathAgentOwnerView;

/* kept apart: +0x28 pathKey, the union at +0x10 and +0x30 owner use other types than PathAgentPathView */
typedef struct PathAgentGoalView PathAgentGoalView;

struct PathAgentGoalView {
    DoublewordAlignedVector4 origin; /* +0x00: w is the owner radius */
    union {
        Vector4 vector;
        f32 values[4];
    } point;                   /* +0x10: y receives the lookup result, w the squared radius */
    s32 syncedValue;           /* +0x20 */
    s32 id;                    /* +0x24 */
    PathPointView *pathKey;    /* +0x28 */
    s32 actorFlags;            /* +0x2C */
    PathAgentOwnerView *owner; /* +0x30 */
    union {
        PathAgentOwnerView *owner;
        PathAgentGoalView *actor;
    } link;                    /* +0x34 */
    s32 walkerTriangle;        /* +0x38 */
    s32 goalTriangle;          /* +0x3C */
    Vector4 *position;         /* +0x40 */
    Vector4 *anchor;           /* +0x44 */
    Vector4 *source;           /* +0x48 */
    PathPointView *pathPoints; /* +0x4C: PathPointView array */
    u16 *keyIndices;           /* +0x50 */
    Vector4 *target;           /* +0x54 */
    u8 unk_58[0x5C - 0x58];
    f32 rangeSquared; /* +0x5C */
    f32 radius;       /* +0x60 */
    u8 unk_64[0x6A - 0x64];
    s16 steerFrames;         /* +0x6A */
    s16 pointCapacityLess20; /* +0x6C */
    s16 pointsAhead;         /* +0x6E */
    u16 nextWaypoint;        /* +0x70 */
    s16 lastWaypoint;        /* +0x72 */
    s16 framesSinceSearch;   /* +0x74 */
    u8 unk_76[0x78 - 0x76];
    u32 flags; /* +0x78 */
    u8 unk_7C[0x80 - 0x7C];
    u32 stateFlags;         /* +0x80 */
    s16 forwardCheckIndex;  /* +0x84 */
    s16 backwardCheckIndex; /* +0x86 */
    u8 unk_88[0xA4 - 0x88];
    u32 steerFlags; /* +0xA4 */
};

static s32 sPathCollision[7];
void x3_UnduCheck();
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackMulVector(Vector4 *result, Vector4 *vector);

/*
 * Refreshes the value fields of a PathAgentGoalView from its owner or linked actor.
 * The bound (owner->boundRadius) is copied first; then the stateFlags mode
 * (flags & 0xF0: 0x10..0x50) selects walkerTriangle and goalTriangle, using UnduCheck
 * lookups when 0x400 is set. steerFlags is cleared at the end.
 */
typedef f32 (*LookupFn)();

/*
 * Per-tick update of the goal of a path agent (PathAgentGoalView): range and radius from the owner bound, then
 * walkerTriangle and goalTriangle chosen by the link kind (stateFlags & 0xF0 = 0x10 .. 0x50); lookups go
 * through UnduCheck with the path collision block sPathCollision; steerFlags is cleared at the end.
 */
void x3_pathAgentGoalUpdate(PathAgentGoalView *actor) {
    DoublewordAlignedVector4 localOrigin;
    PathAgentGoalView *linked;
    PathAgentOwnerView *owner;
    s32 *lookupBlock;
    s32 linkedFlags;
    Vector4 *sourcePosition;
    Vector4 *lookupFromPoint;
    PathAgentGoalView *lookupToPoint;
    u32 linkFlags;

    owner = actor->owner;
    if (owner != 0) {
        actor->rangeSquared = owner->boundRadius * owner->boundRadius;
        actor->radius = owner->boundRadius;
    }
    linkFlags = actor->stateFlags;
    if ((linkFlags & 0xF0) == 0x10) {
        actor->walkerTriangle = owner->ownerValue;
    } else if ((linkFlags & 0xF0) == 0x20) {
        actor->walkerTriangle = owner->ownerValue;
        if (linkFlags & 0x400) {
            if (linkFlags & 0x800) {
                x3_xglMatrixStackUnit();
                x3_xglMatrixStackRotY(actor->link.owner->angle);
                x3_xglMatrixStackMulVector(&localOrigin, &actor->origin);
            } else {
                localOrigin = actor->origin;
            }
            actor->point.vector = *actor->source;
            ((LookupFn)x3_UnduCheck)(&actor->point.vector, &localOrigin, sPathCollision);
            actor->goalTriangle = sPathCollision[0];
        } else if (actor->link.owner != 0) {
            actor->goalTriangle = actor->link.owner->ownerValue;
        } else {
            actor->goalTriangle = 0;
        }
    } else if ((linkFlags & 0xF0) == 0x40) {
        linked = actor->link.actor;
        actor->walkerTriangle = owner->ownerValue;
        if (linkFlags & 0x400) {
            if (linkFlags & 0x800) {
                x3_xglMatrixStackUnit();
                x3_xglMatrixStackRotY(linked->owner->angle);
                x3_xglMatrixStackMulVector(&localOrigin, &actor->origin);
            } else {
                localOrigin = actor->origin;
            }
            sourcePosition = linked->position;
            actor->point.vector = *sourcePosition;
            actor->source = sourcePosition;
            actor->point.values[1] = ((LookupFn)x3_UnduCheck)(&actor->point.vector, &localOrigin, sPathCollision);
            actor->goalTriangle = sPathCollision[0];
        } else {
            actor->anchor = linked->position;
            actor->goalTriangle = linked->owner->ownerValue;
        }
    } else if ((linkFlags & 0xF0) == 0x30) {
        lookupBlock = sPathCollision;
        actor->walkerTriangle = owner->ownerValue;
        x3_UnduCheck(actor->position, 0, lookupBlock);
        actor->walkerTriangle = lookupBlock[0];
        if (actor->stateFlags & 0x400) {
            actor->point.vector = *actor->source;
            lookupFromPoint = &actor->point.vector;
            lookupToPoint = actor;
        } else {
            lookupFromPoint = actor->anchor;
            lookupToPoint = 0;
        }
        ((LookupFn)x3_UnduCheck)(lookupFromPoint, lookupToPoint, lookupBlock);
        actor->goalTriangle = lookupBlock[0];
    } else if ((linkFlags & 0xF0) == 0x50) {
        linked = actor->link.actor;
        linkedFlags = linked->actorFlags;
        actor->walkerTriangle = owner->ownerValue;
        if (linkedFlags != 0) {
            if (linkFlags & 0x400) {
                if (linkFlags & 0x800) {
                    x3_xglMatrixStackUnit();
                    x3_xglMatrixStackRotY(linked->pathKey->position);
                    x3_xglMatrixStackMulVector(&localOrigin, &actor->origin);
                } else {
                    localOrigin = actor->origin;
                }
                actor->point.vector = *actor->source;
                ((LookupFn)x3_UnduCheck)(&actor->point.vector, &localOrigin, sPathCollision);
                actor->goalTriangle = sPathCollision[0];
            } else {
                actor->goalTriangle = linked->syncedValue;
            }
        } else {
            actor->goalTriangle = 0;
        }
    }
    actor->steerFlags = 0;
}

/* Syncs an obstacle with its owner: flag 0x200 copies the owner value and the plain and squared bound radius; flag
 * 0x100 finds the triangle of actor->id through UnduCheck into sPathCollision. */
void x3_obstacleSync(PathAgentPathView *actor) {
    f32 radius;
    f32 radiusSquared;
    f32 radiusCopy;
    s32 actorFlags;
    s32 ownerValue;
    s32 lookedUpSyncValue;
    PathAgentOwner *owner;

    actorFlags = actor->actorFlags;
    if (actorFlags & 0x200) {
        owner = actor->owner;
        if (owner != 0) {
            radius = owner->boundRadius;
            ownerValue = owner->ownerValue;
            radiusSquared = radius * radius;
            actor->syncedValue = ownerValue;
            actor->radiusSquared = radiusSquared;
            radiusCopy = owner->boundRadius;
            actor->radiusCopy = radiusCopy;
        }
    } else if (actorFlags & 0x100) {
        x3_UnduCheck(actor->id, 0, sPathCollision);
        lookedUpSyncValue = sPathCollision[0];
        actor->syncedValue = lookedUpSyncValue;
    }
}

typedef struct PathCollisionBlock {
    s32 lookup[7];                      /* +0x00 */
    unsigned short *groupTriangleCount; /* +0x1C */
    s32 pathAreaAddr;                   /* +0x20 */
    u8 unmodeled_24[0x30 - 0x24];
    s32 searchCounter; /* +0x30: search counter, 0..31 */
    u8 unmodeled_34[0x38 - 0x34];
    s32 agentCount;    /* +0x38: number of path agents (32), copied to the scratchpad at +0x50 */
    s32 obstacleCount; /* +0x3C: number of obstacles, copied to the scratchpad at +0x54 */
} PathCollisionBlock;

typedef union ScratchHalf {
    short value;
    unsigned short bits;
} ScratchHalf;

/*
 * Sets up the scratchpad work area of the path search and advances the search counter (state in sPathCollision, a
 * PathCollisionBlock): searchCounter wraps modulo 32, and when a triangle group is set the table of pointers at
 * 0x70000000 is written for it. Returns 1 when the work area was set up, 0 when no group is set. No stream is
 * scheduled.
 */
s32 x3_pathScratchSetup(void) {
    s32 nextIndex;
    unsigned short cursorValue;
    s32 cursorOffset;
    s32 pathAreaAddr;
    s32 slotTableBase;
    s32 srcDAddr;
    s32 srcEAddr;
    nextIndex = (*(PathCollisionBlock *)&sPathCollision).searchCounter + 1;
    (*(PathCollisionBlock *)&sPathCollision).searchCounter = nextIndex;
    if (nextIndex >= 32) {
        (*(PathCollisionBlock *)&sPathCollision).searchCounter = nextIndex - 32;
    }
    if ((*(PathCollisionBlock *)&sPathCollision).groupTriangleCount != 0) {
        slotTableBase = 0x70000508;
        cursorValue = *(*(PathCollisionBlock *)&sPathCollision).groupTriangleCount;
        cursorOffset = cursorValue * 2;
        srcDAddr = slotTableBase + cursorOffset;
        srcEAddr = 0x7000050C + cursorOffset;
        pathAreaAddr = (0x7000051B + cursorOffset) & -16;
        SPAD(s32, 0x00) = 0x70000058;
        SPAD(s32, 0x04) = 0x700002B0;
        SPAD(s32, 0x0C) = srcDAddr;
        SPAD(s32, 0x10) = srcEAddr;
        SPAD(s32, 0x18) = (cursorValue + 15) & -16;
        SPAD(ScratchHalf, 0x1E).bits = 0xFF;
        SPAD(s32, 0x50) = (*(PathCollisionBlock *)&sPathCollision).agentCount;
        SPAD(s32, 0x54) = (*(PathCollisionBlock *)&sPathCollision).obstacleCount;
        SPAD(s32, 0x08) = slotTableBase;
        SPAD(s32, 0x14) = pathAreaAddr;
        (*(PathCollisionBlock *)&sPathCollision).pathAreaAddr = pathAreaAddr;
        return 1;
    }
    return 0;
}

/* kept apart: +0x4C pathPoints is PathPointView *, +0x70 nextWaypoint is u16 and +0x78 flags is u32 */
typedef struct PathAgentWaypointView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x40 - 0x34];
    Vector4 *position; /* +0x40 */
    u8 unk_44[0x4C - 0x44];
    PathPointView *pathPoints; /* +0x4C: PathPointView array */
    u8 unk_50[0x54 - 0x50];
    Vector4 *target; /* +0x54 */
    u8 unk_58[0x5C - 0x58];
    f32 rangeSquared; /* +0x5C */
    u8 unk_60[0x6A - 0x60];
    s16 steerFrames;         /* +0x6A */
    s16 pointCapacityLess20; /* +0x6C */
    s16 pointsAhead;         /* +0x6E */
    u16 nextWaypoint;        /* +0x70 */
    s16 lastWaypoint;        /* +0x72 */
    u8 unk_74[0x78 - 0x74];
    u32 flags; /* +0x78 */
    u8 unk_7C[0x84 - 0x7C];
    s16 forwardCheckIndex;  /* +0x84 */
    s16 backwardCheckIndex; /* +0x86 */
} PathAgentWaypointView;

/*
 * Advances the nextWaypoint of a PathAgentWaypointView along its pathPoints. With flags 0x20000
 * set it clears the flag once the target is within rangeSquared. Otherwise, with
 * pointsAhead set, it measures the current pathPoints key against the position (VU0 sub)
 * and steps nextWaypoint, wrapping at pointCapacityLess20. The nextWaypoint step ends at lastWaypoint.
 */
void x3_pathAgentWaypointStep(PathAgentWaypointView *actor) {
    Vector4 delta;
    f32 distanceSquared;
    u32 flags;

    flags = actor->flags;
    if (flags & 0x20000) {
        Vu0SubVectorXYZ12(&delta, actor->target, actor->position);
        delta.x *= 0.5f;
        delta.z *= 0.5f;
        distanceSquared = delta.x * delta.x + delta.z * delta.z;
        if (distanceSquared < actor->rangeSquared) {
            actor->flags = flags & 0xFFFF;
        }
    } else if (actor->pointsAhead != 0) {
        s16 nextWaypoint = actor->nextWaypoint;
        u16 savedCursor = actor->nextWaypoint;
        __asm__ __volatile__("lqc2 vf1, %1\n"
                             "lqc2 vf2, 0(%2)\n"
                             "vsub.xyz vf1, vf1, vf2\n"
                             "sqc2 vf1, 0(%0)\n"
                             :
                             : "r"(&delta), "m"(actor->pathPoints[nextWaypoint]), "r"(actor->position)
                             : "memory");
        distanceSquared = delta.x * delta.x + delta.z * delta.z;
        if (distanceSquared < actor->rangeSquared) {
            if (actor->lastWaypoint != nextWaypoint) {
                s32 nextCursor = savedCursor + 1;

                actor->nextWaypoint = nextCursor;
                if (!((s16)nextCursor < actor->pointCapacityLess20)) {
                    actor->nextWaypoint = 0;
                }
                actor->backwardCheckIndex = actor->forwardCheckIndex = actor->nextWaypoint;
            } else {
                actor->pointsAhead = 0;
            }
            actor->flags = flags & 0xFFFF;
        }
    }
}

/* Detour room check for stateFlags 0x80000: runs pathAgentDetourWallNear once. The result sets 0x20000 (and clears
 * 0x10000) when it returns 0.0f, otherwise 0x40000. */
void x3_pathAgentDetourCheck(PathAgentPathView *actor) {
    s32 stateFlags;

    x3_pointScratchSet(0.0f, 1.0f);
    stateFlags = actor->stateFlags;
    if (stateFlags & 0x80000) {
        actor->stateFlags = stateFlags & ~0x80000;
        /* kept: the detour room check reads the agent through PathAgentDetourView */
        if (x3_pathAgentDetourWallNear((PathAgentDetourView *)actor) == 0.0f) {
            actor->stateFlags = (actor->stateFlags & ~0x10000) | 0x20000;
        } else {
            actor->stateFlags |= 0x40000;
        }
    }
}

typedef struct MotionPoint {
    union {
        f32 x;
        u8 xBytes[4];
    };
    union {
        f32 y;
        u8 yBytes[4];
    };
    union {
        f32 z;
        u8 zBytes[4];
    };
    union {
        f32 w;
        u8 wBytes[4];
    };
} MotionPoint;

typedef struct SidestepMotion {
    MotionPoint origin; /* +0x00 */
    MotionPoint anchor; /* +0x10 */
    u8 unmodeled_20[0xC];
    union {
        f32 mode; /* +0x2C */
        s32 modeWord;
    };
    f32 dirX; /* +0x30 */
    u8 unmodeled_34[4];
    f32 dirZ; /* +0x38 */
    union {
        f32 sign; /* +0x3C */
        s32 signWord;
    };
    MotionPoint current; /* +0x40: w is the step timer */
} SidestepMotion;

typedef struct PathAgentSidestepView {
    u8 unmodeled_00[0x30];
    PathAgentOwnerView *owner; /* +0x30 */
    u8 unmodeled_34[0xC];
    MotionPoint *position; /* +0x40 */
    u8 unmodeled_44[0x10];
    SidestepMotion *motion; /* +0x54 */
    s16 *keyOut;            /* +0x58 */
    u8 unmodeled_5C[0x1C];
    union {
        s32 flags;
        u32 flagBits;
    }; /* +0x78 */
} PathAgentSidestepView;

typedef struct CollisionRequest {
    s32 value;
    u8 unmodeled_04[6];
    s16 mode;
    u8 unmodeled_0C[0x10];
    s32 base;
} CollisionRequest;

/*
 * One step of a pathPoints probe actor: moves its motion point along the signed direction,
 * probes the ground under it with UnduCheck (groundY, -1000 when nothing is hit) and
 * updates keyOut and the flags, then flips the sign and advances the mode and step counter.
 */
void x3_pathAgentSidestepStep(PathAgentSidestepView *actor) {
    DoublewordAlignedVector4 moveStep;
    f32 groundY;
    s32 keyBase;
    s32 flagWord;

    keyBase = ((CollisionRequest *)sPathCollision)->base + 0x10;
    if (actor->motion->mode == 3.0f) {
        actor->motion->current.x -= actor->motion->dirX * actor->motion->sign * (16.0f - actor->motion->current.w);
        actor->motion->current.z -= actor->motion->dirZ * actor->motion->sign * (16.0f - actor->motion->current.w);
    } else if (actor->motion->mode == 1.0f) {
        actor->motion->current.x +=
            actor->motion->dirX * actor->motion->sign * (2.0f * (7.0f - actor->motion->current.w));
        actor->motion->current.z +=
            actor->motion->dirZ * actor->motion->sign * (2.0f * (7.0f - actor->motion->current.w));
    } else {
        actor->motion->current.x += actor->motion->dirX * actor->motion->sign * actor->motion->current.w;
        actor->motion->current.z += actor->motion->dirZ * actor->motion->sign * actor->motion->current.w;
    }
    moveStep = (DoublewordAlignedVector4){actor->motion->current.x - actor->position->x, 0.0f,
                                          actor->motion->current.z - actor->position->z, 1.0f};
    {
        DoublewordAlignedVector4 probe;
        probe = (DoublewordAlignedVector4){actor->position->x, actor->position->y, actor->position->z, 1.0f};
        ((CollisionRequest *)sPathCollision)->mode = 0x4001;
        ((CollisionRequest *)sPathCollision)->value = actor->owner->ownerValue;
        groundY = ((LookupFn)x3_UnduCheck)(&probe, &moveStep, sPathCollision);
        ((CollisionRequest *)sPathCollision)->mode = 0x4003;
    }
    if (groundY != -1000.0f) {
        actor->motion->current.y = groundY;
        actor->motion->origin = actor->motion->current;
        flagWord = actor->flags;
        *actor->keyOut = (u32)(((CollisionRequest *)sPathCollision)->value - keyBase) >> 4;
        actor->flags = (flagWord | 0x10000) & ~0x40000;
    } else {
        actor->flags |= 0x40000;
    }
    if (actor->motion->mode == 2.0f) {
        if ((s32)actor->motion->current.w & 1) {
            if (!(actor->flags & 0x40000000) && groundY != -1000.0f) {
                actor->flags |= 0x40000000;
            }
        } else if (actor->flags >= 0 && groundY != -1000.0f) {
            actor->flags |= 0x80000000;
        }
    }
    actor->motion->sign = -actor->motion->sign;
    actor->motion->current.w += 1.0f;
    if (actor->motion->current.w > 10.0f) {
        if (actor->motion->mode == 1.0f) {
            actor->motion->current = actor->motion->anchor;
            actor->motion->mode = 2.0f;
            actor->motion->current.w = 1.0f;
        } else if (actor->motion->mode == 2.0f) {
            actor->motion->current.x = actor->position->x + actor->motion->dirX * -5.0f;
            actor->motion->current.y = actor->position->y;
            actor->motion->current.z = actor->position->z + actor->motion->dirZ * -5.0f;
            actor->motion->mode = 3.0f;
            actor->motion->current.w = 6.0f;
            actor->flags = (actor->flags & ~0xFFF) | ((actor->flags & 0xFFF) + 1);
        } else if (actor->motion->mode == 3.0f) {
            actor->motion->current.w = 1.0f;
            actor->flags |= 0x200000;
        }
    }
}

/* Block the avoidance writes into: contact point, direction, offset and normal vectors. */
typedef union ScratchView {
    Vector4 vector;
    s32 words[4];
} ScratchView;

typedef struct ContactOutput {
    u8 unk_00[0x10];
    Vector4 contact;       /* +0x10 */
    ScratchView direction; /* +0x20 */
    ScratchView offset;    /* +0x30 */
    ScratchView normal;    /* +0x40 */
} ContactOutput;

/* kept apart: the contact pass reads +0x30 as the owner and +0x54/+0x58 as the output and writeback blocks */
typedef struct PathAgentAvoidView {
    u8 unk_00[0x20];
    f32 headingX; /* +0x20 */
    u8 unk_24[0x4];
    f32 headingZ; /* +0x28 */
    u8 unk_2C[0x4];
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x4];
    Vector4 *pointRef; /* +0x38 */
    u8 unk_3C[0x4];
    Vector4 *fromPoint; /* +0x40 */
    Vector4 *toPoint;   /* +0x44 */
    u8 unk_48[0x4];
    Vector4 *linkedPoints; /* +0x4C */
    u8 unk_50[0x4];
    ContactOutput *output; /* +0x54 */
    s16 *writeback;        /* +0x58 */
    u8 unk_5C[0x4];
    f32 radius; /* +0x60 */
    u8 unk_64[0x6E - 0x64];
    s16 pointsAhead;  /* +0x6E */
    s16 nextWaypoint; /* +0x70 */
    u8 unk_72[0x76 - 0x72];
    s16 sideSign; /* +0x76 */
    u32 flags;    /* +0x78 */
    u8 unk_7C[0x4];
    s32 agentBits; /* +0x80 */
    u8 unk_84[0xB0 - 0x84];
} PathAgentAvoidView;

typedef struct ObstacleAvoidView {
    u8 unk_00[0x0C];
    f32 radius; /* +0x0C */
    u8 unk_10[0x20 - 0x10];
    s32 pointCount;  /* +0x20 */
    Vector4 *points; /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 active; /* +0x2C */
    u8 unk_30[0x10];
} ObstacleAvoidView;

static PathAgent *gPathAgentTable;
static ObstacleEntry *gObstacleTable;

#define avoidAgentAt(index) ((PathAgentAvoidView *)((index) * sizeof(PathAgentAvoidView) + (s32)gPathAgentTable))
#define avoidAgentIn(table, index) ((PathAgentAvoidView *)((index) * sizeof(PathAgentAvoidView) + (s32)(table)))
#define avoidObstacleAt(index) ((ObstacleAvoidView *)((index) * sizeof(ObstacleAvoidView) + (s32)gObstacleTable))

typedef struct PathAgentTableView {
    PathAgent *records;
} PathAgentTableView;

#define pathAgentTableView() (((PathAgentTableView *)&gPathAgentTable)->records)

/* libgcc double-to-float truncation (dptofp), called by address in the original */

extern f32 dptofp(double);

/*
 * Finds the nearest contact segment or channel of a PathAgentAvoidView node within
 * its radius, writes the node output (normal, direction, offset, contact point) and the
 * writeback slot, then applies the flag transitions and calls the sidestep search pathAgentSidestepStep for a contact.
 */
void x3_pathAgentAvoid(PathAgentAvoidView *node) {
    s32 contactFound = 0;
    s32 bestSegment = -1;
    s32 bestChannel = -1;
    s32 index;
    f32 bestScore;
    f32 bestDot;
    f32 pointDistSq = 0.0f;
    u32 flags;
    PathAgent *table;
    ContactOutput *output;
    PathAgentAvoidView *segment;
    ObstacleAvoidView *channel;
    Vector4 scratch;
    f32 deltaZ;
    f32 heightDist;
    f32 headingDot;
    f32 radiusSq;
    double absYDelta;
    Vector4 *other;
    Vector4 *from;
    u32 phaseBits;

    x3_pointScratchSet(0.0f, 1.0f);
    bestScore = 10000.0f;
    if (!(node->agentBits & 0x1000)) {
        return;
    }
    flags = node->flags;
    if (flags & 0x100000) {
        return;
    }
    if (flags & 0x40000) {
        contactFound = 1;
    } else {
        bestDot = 0.0f;
        for (index = 0; index < 32; index++) {
            f32 deltaX;
            f32 planarDistSq;

            table = gPathAgentTable;
            segment = avoidAgentIn(table, index);
            if (!(segment->agentBits & 0x1000)) {
                continue;
            }
            if (node == segment) {
                continue;
            }
            if (node->toPoint == segment->fromPoint) {
                continue;
            }
            other = segment->fromPoint;
            from = node->fromPoint;
            deltaX = other->x - from->x;
            absYDelta = other->y - from->y;
            if (absYDelta < 0.0) {
                absYDelta = 0.0 - absYDelta;
            }
            heightDist = dptofp(absYDelta);
            deltaZ = other->z - from->z;
            planarDistSq = deltaX * deltaX + deltaZ * deltaZ;
            if (node->owner->radius + segment->owner->radius < heightDist) {
                continue;
            }
            if (!(planarDistSq < 64.0f)) {
                continue;
            }
            headingDot = node->headingX * segment->headingX + node->headingZ * segment->headingZ;
            if (bestDot < headingDot) {
                continue;
            }
            radiusSq = (node->radius + segment->radius) * (node->radius + segment->radius);
            flags = node->flags;
            if (flags & 0x20000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ((Vector4 *)node->output, from, other, &scratch);
                if (pointDistSq < radiusSq) {
                    node->flags = (u16)node->flags;
                    flags = node->flags;
                    table = pathAgentTableView();
                } else {
                    flags = node->flags;
                    table = gPathAgentTable;
                }
                from = node->fromPoint;
            }
            if (flags & 0x10000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ((Vector4 *)node->output, from,
                                                            avoidAgentIn(table, index)->fromPoint, &scratch);
            } else if (node->pointsAhead != 0) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&node->linkedPoints[node->nextWaypoint], from,
                                                            avoidAgentIn(table, index)->fromPoint, &scratch);
            } else {
                pointDistSq =
                    x3_segmentPointDistanceSquaredXZ(node->toPoint, from, avoidAgentIn(table, index)->fromPoint, &scratch);
            }
            if (!(pointDistSq < radiusSq)) {
                continue;
            }
            flags = node->flags;
            if (!(flags & 0x30000) && planarDistSq < bestScore) {
                bestSegment = index;
                bestScore = planarDistSq;
                node->output->normal.vector.x = deltaX;
                node->output->normal.vector.z = deltaZ;
                node->output->normal.words[1] = 0;
                if (pointDistSq == bestDot) {
                    node->output->direction.vector.x = -deltaZ;
                    node->output->direction.vector.z = deltaX;
                } else {
                    node->output->direction.vector.x = scratch.x;
                    node->output->direction.vector.z = scratch.z;
                }
            }
            contactFound = 1;
        }
        for (index = 0; (u32)index < (u32)sPathCollision[15]; index++) {
            f32 deltaX;
            f32 planarDistSq;
            Vector4 *other;

            channel = avoidObstacleAt(index);
            if (!(channel->active & 0x1000)) {
                continue;
            }
            if (node->toPoint == channel->points) {
                continue;
            }
            other = channel->points;
            from = node->fromPoint;
            deltaX = other->x - from->x;
            deltaZ = other->z - from->z;
            planarDistSq = deltaX * deltaX + deltaZ * deltaZ;
            if (!(planarDistSq < 64.0f)) {
                continue;
            }
            radiusSq = (node->radius + channel->radius) * (node->radius + channel->radius);
            flags = node->flags;
            if (flags & 0x20000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ((Vector4 *)node->output, from, other, &scratch);
                if (pointDistSq < radiusSq) {
                    node->flags = (u16)node->flags;
                    flags = node->flags;
                    from = node->fromPoint;
                } else {
                    flags = node->flags;
                    from = node->fromPoint;
                }
            }
            if (flags & 0x10000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ((Vector4 *)node->output, from,
                                                            avoidObstacleAt(index)->points, &scratch);
            } else if (node->pointsAhead != 0) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&node->linkedPoints[node->nextWaypoint], from,
                                                            avoidObstacleAt(index)->points, &scratch);
            } else {
                pointDistSq =
                    x3_segmentPointDistanceSquaredXZ(node->toPoint, from, avoidObstacleAt(index)->points, &scratch);
            }
            if (!(pointDistSq < radiusSq)) {
                continue;
            }
            flags = node->flags;
            if (!(flags & 0x30000) && planarDistSq < bestScore) {
                bestChannel = index;
                bestScore = planarDistSq;
                node->output->normal.vector.x = deltaX;
                node->output->normal.vector.z = deltaZ;
                output = node->output;
                output->normal.words[1] = 0;
                if (pointDistSq == output->normal.vector.y) {
                    node->output->direction.vector.x = -deltaZ;
                    node->output->direction.vector.z = deltaX;
                } else {
                    node->output->direction.vector.x = scratch.x;
                    node->output->direction.vector.z = scratch.z;
                }
            }
            contactFound = 1;
        }
        if (bestChannel != -1) {
            ObstacleAvoidView *best = avoidObstacleAt(bestChannel);

            node->output->contact = *best->points;
            if (best->pointCount == 0) {
                s32 firstPoint = sPathCollision[7] + 16;

                node->writeback[1] = (u32)-firstPoint >> 4;
            } else {
                node->writeback[1] = 30000;
            }
            node->output->direction.words[1] = 0;
            x3_MMathNormalizeVector2(&scratch, &node->output->direction.vector);
            node->output->direction.vector.x = scratch.x;
            node->output->direction.vector.z = scratch.z;
            node->output->direction.vector.w = 1.0f;
            x3_xglVectorScaleXYZ(&scratch, &scratch, node->radius * 1.2f);
            node->output->offset.vector.x = scratch.x;
            node->output->offset.vector.z = ((ScratchView *)&scratch)->vector.z;
            node->output->offset.vector.w = node->sideSign;
            node->sideSign = -node->sideSign;
            x3_MMathNormalizeVector2(&node->output->normal.vector, &node->output->normal.vector);
            node->output->normal.vector.x = avoidObstacleAt(bestChannel)->points->x;
            node->output->normal.vector.y = avoidObstacleAt(bestChannel)->points->y;
            node->output->normal.vector.z = avoidObstacleAt(bestChannel)->points->z;
            node->output->normal.vector.w = 6.0f;
        } else if (bestSegment != -1) {
            PathAgentAvoidView *best = avoidAgentAt(bestSegment);
            s32 firstPoint;

            node->output->contact = *best->fromPoint;
            firstPoint = sPathCollision[7] + 16;
            node->writeback[1] = ((u32)best->pointRef - firstPoint) >> 4;
            node->output->direction.words[1] = 0;
            x3_MMathNormalizeVector2(&scratch, &node->output->direction.vector);
            node->output->direction.vector.x = scratch.x;
            node->output->direction.vector.z = scratch.z;
            node->output->direction.vector.w = 1.0f;
            x3_xglVectorScaleXYZ(&scratch, &scratch, node->radius * 1.2f);
            node->output->offset.vector.x = scratch.x;
            node->output->offset.vector.z = ((ScratchView *)&scratch)->vector.z;
            node->output->offset.vector.w = node->sideSign;
            node->sideSign = -node->sideSign;
            x3_MMathNormalizeVector2(&node->output->normal.vector, &node->output->normal.vector);
            node->output->normal.vector.x = avoidAgentAt(bestSegment)->fromPoint->x;
            node->output->normal.vector.y = avoidAgentAt(bestSegment)->fromPoint->y;
            node->output->normal.vector.z = avoidAgentAt(bestSegment)->fromPoint->z;
            node->output->normal.vector.w = 6.0f;
        }
        flags = node->flags;
    }
    if (contactFound) {
        if (!(flags & 0x20000)) {
            x3_pathAgentSidestepStep((PathAgentSidestepView *)node);
            flags = node->flags;
        }
    } else if (flags & 0x10000) {
        node->flags = flags | 0x80000;
        flags = node->flags;
    } else if (flags & 0x20000) {
        node->flags = flags & 0xF000;
        flags = node->flags;
    }
    phaseBits = flags & 0xFFF;
    if (flags & 0xFFFF0000) {
        if (phaseBits >= 2) {
            node->flags = (flags | 0x100000) & 0xFFFFF000;
            flags = node->flags;
        }
    } else {
        node->flags = flags & 0xF000;
        flags = node->flags;
    }
    if (flags & 0x200000) {
        node->flags = flags & 0xFFFF;
    }
}

typedef struct PathAgentPose {
    DoublewordAlignedVector4 position;
} PathAgentPose;

/* kept apart: +0x6A steerFrames is u16 here, not s16 as in PathAgentPathView */
typedef struct PathAgentSteerView {
    u8 unk_00[0xC];
    f32 radiusCopy; /* +0x0C */
    u8 unk_10[0x1C - 0x10];
    f32 radiusSquared; /* +0x1C */
    s32 syncedValue;   /* +0x20 */
    s32 id;            /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 actorFlags;        /* +0x2C */
    PathAgentOwner *owner; /* +0x30 */
    u8 unk_34[0x40 - 0x34];
    Vector4 *fromVector; /* +0x40 */
    Vector4 *toVector;   /* +0x44 */
    u8 unk_48[0x4C - 0x48];
    PathPoint *pathPoints; /* +0x4C: PathPoint array */
    u8 unk_50[0x54 - 0x50];
    Vector4 *targetVector; /* +0x54 */
    u8 unk_58[0x64 - 0x58];
    f32 threshold; /* +0x64 */
    u8 unk_68[0x6A - 0x68];
    u16 steerFrames; /* +0x6A */
    u8 unk_6C[0x6E - 0x6C];
    s16 pointsAhead;  /* +0x6E */
    s16 nextWaypoint; /* +0x70 */
    u8 unk_72[0x78 - 0x72];
    s32 stateFlags;  /* +0x78 */
    f32 scale;       /* +0x7C */
    s32 motionFlags; /* +0x80 */
    u8 unk_84[0x86 - 0x84];
    s16 backwardCheckIndex; /* +0x86 */
    u8 unk_88[0x90 - 0x88];
    DoublewordAlignedVector4 scratch; /* +0x90 */
    Vector4 *selectedVector;          /* +0xA0 */
    s32 cursorFlags;                  /* +0xA4 */
} PathAgentSteerView;

/* VU0 helper: difference = minuend - subtrahend on the xyz lanes (vsub.xyz), one lqc2 pair and one sqc2. */
static inline void vu0SubVectorXYZ12(Vector4 *difference, const Vector4 *minuend, const Vector4 *subtrahend) {
    __asm__ __volatile__("lqc2 vf1, 0(%4)\n\tlqc2 vf2, 0(%5)\n\tvsub.xyz vf1, vf1, vf2\n\tsqc2 vf1, 0(%6)"
                         : "=m"(difference->x), "=m"(difference->y), "=m"(difference->z), "=m"(difference->w)
                         : "r"(minuend), "r"(subtrahend), "r"(difference));
}

/*
 * Per-tick steering update of a PathAgentSteerView: computes the unit direction in
 * scratch from the from/target/pathPoints vectors (VU0 sub, then normalize), zeroes
 * the stored position when stateFlags bit 4 is set, and copies scratch to the
 * position record unless motion (motionFlags 0x4000) asks for a blended step.
 */
void x3_pathAgentSteer(PathAgentSteerView *actor) {
    f32 dotProduct;
    f32 scratchLengthSquared;
    f32 zeroDot;
    f32 scale;
    f32 zeroAtStop;
    f32 zeroScratch;
    Vector4 *toVector;
    s32 motionFlagSet;
    s32 stateFlagsCopy;

    actor->steerFrames = actor->steerFrames + 1;
    if ((s16)actor->steerFrames >= 1000) {
        actor->steerFrames = 1000;
        actor->cursorFlags |= 0x1000;
    }
    if (actor->stateFlags & 4) {
        zeroAtStop = 0.0f;
        ((PathAgentPose *)&actor->syncedValue)->position.z = zeroAtStop;
        ((PathAgentPose *)&actor->syncedValue)->position.y = zeroAtStop;
        ((PathAgentPose *)&actor->syncedValue)->position.x = zeroAtStop;
        ((DoublewordVector4 *)&actor->scratch)->words[1] = ((DoublewordVector4 *)&actor->syncedValue)->words[1];
        ((DoublewordVector4 *)&actor->scratch)->words[0] = ((DoublewordVector4 *)&actor->syncedValue)->words[0];
        return;
    }
    if (actor->stateFlags & 0x20000) {
        vu0SubVectorXYZ12(&actor->scratch, actor->targetVector, actor->fromVector);
        x3_MMathNormalizeVector2(&actor->scratch, &actor->scratch);
        actor->selectedVector = actor->targetVector;
        actor->motionFlags &= 0xFFFBFFFF;
    } else if (actor->pointsAhead == 0) {
        toVector = actor->toVector;
        vu0SubVectorXYZ12(&actor->scratch, toVector, actor->fromVector);
        actor->selectedVector = toVector;
        scratchLengthSquared = actor->scratch.x * actor->scratch.x + actor->scratch.z * actor->scratch.z;
        ((union {
             u16 value;
             s32 alias;
         } *)&actor->steerFrames)
            ->value = 0;
        if (actor->motionFlags & 0x40000) {
            dotProduct = actor->scratch.x * ((PathAgentPose *)&actor->syncedValue)->position.x +
                         actor->scratch.z * ((PathAgentPose *)&actor->syncedValue)->position.z;
            zeroDot = 0.0f;
            if (dotProduct < zeroDot) {
                ((PathAgentPose *)&actor->syncedValue)->position.z = zeroDot;
                actor->cursorFlags |= 0x2000;
                ((PathAgentPose *)&actor->syncedValue)->position.y = zeroDot;
                ((PathAgentPose *)&actor->syncedValue)->position.x = zeroDot;
            }
        } else {
            actor->motionFlags |= 0x40000;
        }
        if (scratchLengthSquared < actor->threshold) {
            zeroScratch = 0.0f;
            actor->scratch.w = zeroScratch;
            actor->scratch.z = zeroScratch;
            actor->scratch.y = zeroScratch;
            actor->scratch.x = zeroScratch;
            ((DoublewordVector4 *)&actor->syncedValue)->words[0] = ((DoublewordVector4 *)&actor->scratch)->words[0];
            ((DoublewordVector4 *)&actor->syncedValue)->words[1] = ((DoublewordVector4 *)&actor->scratch)->words[1];
            actor->cursorFlags |= 0x200;
            return;
        }
        x3_MMathNormalizeVector2(&actor->scratch, &actor->scratch);
    } else {
        vu0SubVectorXYZ12(&actor->scratch, &((DoublewordAlignedVector4 *)actor->pathPoints)[actor->nextWaypoint],
                          actor->fromVector);
        x3_MMathNormalizeVector2(&actor->scratch, &actor->scratch);
        actor->selectedVector = &((DoublewordAlignedVector4 *)actor->pathPoints)[actor->nextWaypoint];
        actor->motionFlags &= 0xFFFBFFFF;
    }
    stateFlagsCopy = actor->stateFlags;
    /* kept: the empty do/while(0) orders the two loads below (checked) */
    do {
    } while (0);
    motionFlagSet = actor->motionFlags & 0x4000;
    /* kept: both arms below are the same blend (the match needs the two copies) */
    if (stateFlagsCopy < 0) {
        if (motionFlagSet != 0) {
            scale = actor->scale;
            vu0SubVectorXYZ12(&actor->scratch, &actor->scratch, &((PathAgentPose *)&actor->syncedValue)->position);
            x3_xglVectorScaleAddXYZ(&((PathAgentPose *)&actor->syncedValue)->position, &actor->scratch, scale,
                                 &((PathAgentPose *)&actor->syncedValue)->position);
            x3_MMathNormalizeVector2(&((PathAgentPose *)&actor->syncedValue)->position,
                                  &((PathAgentPose *)&actor->syncedValue)->position);
            ((DoublewordVector4 *)&actor->scratch)->words[0] = ((DoublewordVector4 *)&actor->syncedValue)->words[0];
            ((DoublewordVector4 *)&actor->scratch)->words[1] = ((DoublewordVector4 *)&actor->syncedValue)->words[1];
            return;
        }
        ((DoublewordVector4 *)&actor->syncedValue)->words[0] = ((DoublewordVector4 *)&actor->scratch)->words[0];
        ((DoublewordVector4 *)&actor->syncedValue)->words[1] = ((DoublewordVector4 *)&actor->scratch)->words[1];
    } else {
        if (motionFlagSet != 0) {
            scale = actor->scale;
            vu0SubVectorXYZ12(&actor->scratch, &actor->scratch, &((PathAgentPose *)&actor->syncedValue)->position);
            x3_xglVectorScaleAddXYZ(&((PathAgentPose *)&actor->syncedValue)->position, &actor->scratch, scale,
                                 &((PathAgentPose *)&actor->syncedValue)->position);
            x3_MMathNormalizeVector2(&((PathAgentPose *)&actor->syncedValue)->position,
                                  &((PathAgentPose *)&actor->syncedValue)->position);
            ((DoublewordVector4 *)&actor->scratch)->words[0] = ((DoublewordVector4 *)&actor->syncedValue)->words[0];
            ((DoublewordVector4 *)&actor->scratch)->words[1] = ((DoublewordVector4 *)&actor->syncedValue)->words[1];
            return;
        }
        ((DoublewordVector4 *)&actor->syncedValue)->words[0] = ((DoublewordVector4 *)&actor->scratch)->words[0];
        ((DoublewordVector4 *)&actor->syncedValue)->words[1] = ((DoublewordVector4 *)&actor->scratch)->words[1];
    }
}

static PathAgent *gPathAgentTable;
static ObstacleEntry *gObstacleTable;
u8 *x3_auxBufferGet();

/* Clears the path agent table (32 records) and the obstacle table (32 entries) in the aux buffer, then initialises the
 * path collision block sPathCollision for 32 obstacles. */
void x3_pathAgentSystemInit(void) {
    s32 i;
    ObstacleEntry *channels;

    gPathAgentTable = (PathAgent *)x3_auxBufferGet();
    channels = (ObstacleEntry *)((u8 *)gPathAgentTable + 0x1600);
    gObstacleTable = channels;
    for (i = 31; i >= 0; i--) {
        gPathAgentTable[i].agentBits = 0;
    }
    channels = gObstacleTable;
    for (i = 31; i >= 0; i--) {
        channels[i].active = 0;
    }
    i = 0x20;
    sPathCollision[12] = -1;
    sPathCollision[14] = i;
    sPathCollision[15] = i;
    /* kept: sPathCollision is the static s32[7] block; the callee reads it as the MapCollisionObject it was set up as
     */
    x3_mapCollisionObjectInit((MapCollisionObject *)sPathCollision);
    *(s16 *)((u8 *)sPathCollision + 0xA) = 0x4000;
}

/*
 * Buffer variant of pathAgentSystemInit: 32 path agents, 128 obstacle entries, and
 * the path collision block for 128 obstacles. Returns the end of the obstacle table.
 */
ObstacleEntry *x3_pathAgentSystemInitBuffer(u8 *auxBuffer) {
    s32 i;
    ObstacleEntry *channels;

    gPathAgentTable = (PathAgent *)auxBuffer;
    channels = (ObstacleEntry *)(auxBuffer + 0x1600);
    gObstacleTable = channels;
    for (i = 31; i >= 0; i--) {
        gPathAgentTable[i].agentBits = 0;
    }
    channels = gObstacleTable;
    for (i = 127; i >= 0; i--) {
        channels[i].active = 0;
    }
    i = 0x80;
    sPathCollision[12] = -1;
    sPathCollision[14] = 0x20;
    sPathCollision[15] = i;
    /* kept: sPathCollision is the static s32[7] block; the callee reads it as the MapCollisionObject it was set up as
     */
    x3_mapCollisionObjectInit((MapCollisionObject *)sPathCollision);
    *(s16 *)((u8 *)sPathCollision + 0xA) = 0x4000;
    return gObstacleTable + 128;
}

/*
 * Allocates the first free path agent (agentBits == 0), links it to
 * linkedSegment (the path buffer) and sets the path, avoidance and detour pointers from anchorIndex. Returns the slot,
 * or -1.
 */
s32 x3_pathAgentAllocate(s32 linkedSegment, s32 anchorIndex) {
    s32 i;
    PathAgent *segment;

    for (i = 0; i < 32; i++) {
        segment = &((PathAgent *)gPathAgentTable)[i];
        if (segment->agentBits == 0) {
            if (linkedSegment == 0) {
                segment->linkedSegment = 0;
                segment->pathTriangles = 0;
                segment->avoidBlock = 0;
                segment->detourTriangles = 0;
            } else {
                segment->linkedSegment = linkedSegment;
                segment->avoidBlock = linkedSegment + anchorIndex * 16 - 160;
                segment->pathTriangles = linkedSegment + anchorIndex * 16;
                segment->detourTriangles = linkedSegment + (anchorIndex << 4) + (anchorIndex << 1) - 20;
            }
            segment->pointCapacityLess20 = (unsigned int)anchorIndex - 20;
            segment->scale = 0.5f;
            segment->agentBits = 0x20006;
            segment->limit = i + 1;
            segment->nextWaypoint = 0;
            segment->lastWaypoint = 0;
            segment->pointsAhead = 0;
            segment->framesSinceSearch = 0;
            segment->forwardCheckIndex = 0;
            segment->backwardCheckIndex = 0;
            segment->avoidWord = 0;
            segment->steerFrames = 0;
            segment->heading.x = segment->heading.y = segment->heading.w = 0.0f;
            segment->heading.z = 1.0f;
            return i;
        }
    }
    return -1;
}

/* Resets one path agent to the default state (sideSign 1, agentBits 0x20002, heading zeroed, scale 0.5). */
void x3_pathAgentReset(s32 pointSegmentIndex) {
    f32 zeroAnchor = 0.0f;
    s32 offset = pointSegmentIndex * sizeof(PathAgent);
    PathAgent *segment = (PathAgent *)(offset + (s32)((PathAgent *)gPathAgentTable));
    segment->sideSign = 1;
    segment->agentBits = 0x20002;
    segment->nextWaypoint = 0;
    segment->lastWaypoint = 0;
    segment->pointsAhead = 0;
    segment->avoidWord = 0;
    segment->steerFrames = 0;
    segment->framesSinceSearch = 0;
    segment->forwardCheckIndex = 0;
    segment->backwardCheckIndex = 0;
    segment->heading.z = zeroAnchor;
    segment->heading.w = zeroAnchor;
    segment->heading.y = zeroAnchor;
    segment->heading.x = zeroAnchor;
    segment->steerFlags = 0;
    segment->scale = 0.5f;
}

/* Zeroes the agentBits of a path agent. */
void x3_pathAgentRelease(s32 pointSegmentIndex) {
    gPathAgentTable[pointSegmentIndex].agentBits = 0;
}

void x3_pathAgentAvoid(PathAgentAvoidView *node);

/* One tick of the path agent table: syncs the owner state of the obstacles, then advances each live agent (replan,
 * shortcut tick, flags) and runs the avoidance pathAgentAvoid, the steering and the waypoint step on the live list. */
void x3_pathAgentsTick(void) {
    s16 liveList[32];
    s16 liveCount;
    s32 i;

    if (x3_pathScratchSetup() == 0) {
        return;
    }
    for (i = 0; i < (u32)sPathCollision[15]; i++) {
        x3_obstacleSync((PathAgentPathView *)&gObstacleTable[i]);
    }
    for (i = 0, liveCount = 0; i < 32; i++) {
        PathAgent *segment = &gPathAgentTable[i];

        if (!(segment->agentBits & 2)) {
            continue;
        }
        if (!(segment->agentBits & 1)) {
            continue;
        }
        x3_pathAgentGoalUpdate((PathAgentGoalView *)segment);
        if (segment->walkerTriangle == 0 || segment->goalTriangle == 0) {
            continue;
        }
        if (segment->agentBits & 0x20000) {
            if (sPathCollision[12] >= i) {
                x3_pathAgentReplan((PathAgentReplanView *)segment);
                sPathCollision[12] += 32;
            } else {
                segment->steerFlags |= 0x4000;
                continue;
            }
        } else {
            if (segment->agentBits & 0x10000000) {
                x3_pathAgentValidityCheck((PathAgentValidityView *)segment);
            }
            if (segment->agentBits & 0x100000) {
                x3_pathAgentShortcutTick((PathAgentPathView *)segment);
            }
        }
        x3_pathAgentDetourCheck((PathAgentPathView *)segment);
        if (segment->avoidWord & 0x100000) {
            segment->avoidWord = segment->avoidWord & 0xFFFF;
            segment->agentBits |= 0x20000;
        }
        liveCount++;
        liveList[liveCount - 1] = i;
    }
    for (i = 0; i < liveCount; i++) {
        PathAgent *segment = &gPathAgentTable[liveList[i]];

        x3_pathAgentAvoid(segment);
        x3_pathAgentSteer((PathAgentSteerView *)segment);
        x3_pathAgentWaypointStep((PathAgentWaypointView *)segment);
    }
}

typedef struct TrackOwnerFull {
    u8 unk_00[0x20];
    f32 positionX; /* +0x20 */
    u8 unk_24[0x6A0 - 0x24];
    s32 ownerValue; /* +0x6A0 */
    u8 unk_6A4[0x6CC - 0x6A4];
    f32 boundRadius; /* +0x6CC */
} TrackOwnerFull;

typedef struct PathAgentFull {
    Vector4 origin; /* +0x00 */
    u8 unk_10[0x20 - 0x10];
    f32 resetValues[4];      /* +0x20 */
    TrackOwnerFull *owner;   /* +0x30 */
    Vector4 *link;           /* +0x34 */
    s32 walkerTriangle;      /* +0x38 */
    s32 goalTriangle;        /* +0x3C */
    Vector4 *fromPoint;      /* +0x40 */
    Vector4 *toPoint;        /* +0x44 */
    Vector4 *pendingToPoint; /* +0x48 */
    s32 linkedSegment;       /* +0x4C */
    u8 unk_50[0x5C - 0x50];
    f32 rangeSquared;  /* +0x5C */
    f32 radius;        /* +0x60 */
    f32 radiusSquared; /* +0x64 */
    s16 limit;         /* +0x68 */
    s16 steerFrames;   /* +0x6A */
    u8 unk_6C[0x6E - 0x6C];
    s16 pointsAhead;        /* +0x6E */
    s16 nextWaypoint;       /* +0x70 */
    s16 lastWaypoint;       /* +0x72 */
    s16 framesSinceSearch;  /* +0x74 */
    s16 sideSign;           /* +0x76 */
    s32 flags;              /* +0x78 */
    f32 scale;              /* +0x7C */
    s32 agentBits;          /* +0x80 */
    s16 forwardCheckIndex;  /* +0x84 */
    s16 backwardCheckIndex; /* +0x86 */
    u8 unk_88[0x90 - 0x88];
    struct {
        f32 x; /* +0x90 */
        f32 y; /* +0x94 */
        f32 z; /* +0x98 */
        u8 unk_0C[0x14 - 0x0C];
        s32 flags; /* +0xA4 */
        u8 unk_18[0x20 - 0x18];
    } steerOutput; /* +0x90 */
} PathAgentFull;

typedef struct ObstacleEntryFull {
    u8 unk_00[0x20];
    s32 linkedValue;      /* +0x20 */
    Vector4 *linkedPoint; /* +0x24 */
    u8 unk_28[0x2C - 0x28];
    s32 active; /* +0x2C */
    u8 unk_30[0x10];
} ObstacleEntryFull;

typedef struct PathAgentPoolView {
    PathAgentFull *records;
} PathAgentPoolView;

/* The PathAgent table viewed as its full records (see PathAgentFull). */
static inline PathAgentFull *pathAgentRecords(void) {
    return ((PathAgentPoolView *)&gPathAgentTable)->records;
}

typedef union PathAgentGoalSource {
    s32 index;
    struct {
        Vector4 *point;
        s32 value;
    } link;
} PathAgentGoalSource;

/*
 * Fills path agent index from owner. The high nibble of kind selects how the
 * goal is read from linkArg: 0x10 a point copied to the origin, 0x20 an optional owner, 0x30 a
 * point pair, 0x40 a linked agent index, 0x50 an obstacle entry.
 */
void x3_pathAgentSetGoal(s32 index, TrackOwnerFull *owner, void *linkArg, u32 kind, f32 radius) {
    PathAgentFull *linked;
    TrackOwnerFull *otherOwner;
    f32 zero;
    PathAgentFull *table;
    ObstacleEntryFull *channel;

    if ((kind & 0xF0) == 0x10) {
        pathAgentRecords()[index].rangeSquared = owner->boundRadius * owner->boundRadius;
        pathAgentRecords()[index].fromPoint = (Vector4 *)&owner->positionX;
        pathAgentRecords()[index].owner = owner;
        pathAgentRecords()[index].radius = owner->boundRadius;
        x3_UnduCheck(linkArg, 0, sPathCollision);
        table = pathAgentRecords();
        table[index].goalTriangle = sPathCollision[0];
        table[index].origin = *(Vector4 *)linkArg;
        table[index].radiusSquared = radius * radius;
        table[index].toPoint = (Vector4 *)&table[index];
        table[index].walkerTriangle = owner->ownerValue;
    } else if ((kind & 0xF0) == 0x20) {
        pathAgentRecords()[index].rangeSquared = owner->boundRadius * owner->boundRadius;
        pathAgentRecords()[index].fromPoint = (Vector4 *)&owner->positionX;
        pathAgentRecords()[index].walkerTriangle = owner->ownerValue;
        pathAgentRecords()[index].radius = owner->boundRadius;
        pathAgentRecords()[index].owner = owner;
        otherOwner = linkArg;
        if (otherOwner != 0) {
            pathAgentRecords()[index].link = (Vector4 *)otherOwner;
            pathAgentRecords()[index].toPoint = (Vector4 *)&otherOwner->positionX;
            pathAgentRecords()[index].goalTriangle = otherOwner->ownerValue;
        } else {
            pathAgentRecords()[index].link = 0;
        }
        pathAgentRecords()[index].radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x40) {
        table = pathAgentRecords();
        linked = &table[*(s32 *)linkArg];
        pathAgentRecords()[index].fromPoint = (Vector4 *)&owner->positionX;
        pathAgentRecords()[index].rangeSquared = owner->boundRadius * owner->boundRadius;
        pathAgentRecords()[index].walkerTriangle = owner->ownerValue;
        pathAgentRecords()[index].radius = owner->boundRadius;
        pathAgentRecords()[index].toPoint = linked->fromPoint;
        pathAgentRecords()[index].goalTriangle = linked->walkerTriangle;
        pathAgentRecords()[index].owner = owner;
        *(s32 *)&pathAgentRecords()[index].link = (s32)linked;
        pathAgentRecords()[index].radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x30) {
        pathAgentRecords()[index].fromPoint = (Vector4 *)&owner->positionX;
        pathAgentRecords()[index].owner = owner;
        pathAgentRecords()[index].toPoint = ((PathAgentGoalSource *)linkArg)->link.point;
        pathAgentRecords()[index].goalTriangle = (s32)((Vector4 **)linkArg)[1];
        pathAgentRecords()[index].rangeSquared = owner->boundRadius * owner->boundRadius;
        pathAgentRecords()[index].radius = owner->boundRadius;
        pathAgentRecords()[index].walkerTriangle = owner->ownerValue;
        pathAgentRecords()[index].radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x50) {
        channel = &((ObstacleEntryFull *)gObstacleTable)[(s32) * (Vector4 **)linkArg];
        pathAgentRecords()[index].fromPoint = (Vector4 *)&owner->positionX;
        pathAgentRecords()[index].rangeSquared = owner->boundRadius * owner->boundRadius;
        pathAgentRecords()[index].goalTriangle = channel->linkedValue;
        pathAgentRecords()[index].radius = owner->boundRadius;
        pathAgentRecords()[index].toPoint = channel->linkedPoint;
        pathAgentRecords()[index].walkerTriangle = owner->ownerValue;
        pathAgentRecords()[index].owner = owner;
        *(s32 *)&pathAgentRecords()[index].link = (s32)channel;
        pathAgentRecords()[index].radiusSquared = radius * radius;
    }
    pathAgentRecords()[index].sideSign = 1;
    pathAgentRecords()[index].agentBits = kind | 0x20002;
    pathAgentRecords()[index].steerOutput.flags = 0x4000;
    zero = 0.0f;
    pathAgentRecords()[index].nextWaypoint = 0;
    pathAgentRecords()[index].lastWaypoint = 0;
    pathAgentRecords()[index].pointsAhead = 0;
    pathAgentRecords()[index].flags = 0;
    pathAgentRecords()[index].steerFrames = 0;
    pathAgentRecords()[index].framesSinceSearch = 0;
    pathAgentRecords()[index].forwardCheckIndex = 0;
    pathAgentRecords()[index].backwardCheckIndex = 0;
    pathAgentRecords()[index].resetValues[2] = zero;
    pathAgentRecords()[index].resetValues[3] = zero;
    pathAgentRecords()[index].resetValues[1] = zero;
    pathAgentRecords()[index].resetValues[0] = zero;
    pathAgentRecords()[index].steerOutput.z = zero;
    pathAgentRecords()[index].steerOutput.y = zero;
    pathAgentRecords()[index].steerOutput.x = zero;
    pathAgentRecords()[index].scale = 0.5f;
}

typedef struct PathAgentLocal {
    u8 unk_00[0x40];
    s32 fromPoint;      /* +0x40 */
    s32 toPoint;        /* +0x44 */
    s32 pendingToPoint; /* +0x48 */
    s32 linkedSegment;  /* +0x4C */
    u8 unk_50[0x68 - 0x50];
    s16 limit; /* +0x68 */
    u8 unk_6A[0x6C - 0x6A];
    s16 pointCount;  /* +0x6C */
    s16 pointsAhead; /* +0x6E */
    u16 pointBegin;  /* +0x70 */
    s16 pointEnd;    /* +0x72 */
    u8 unk_74[0x7C - 0x74];
    f32 scale;     /* +0x7C */
    s32 agentBits; /* +0x80: read as a 64-bit word by the length and scale paths */
    u8 unk_84[0x90 - 0x84];
    u8 steerOutput[0x20]; /* +0x90 */
} PathAgentLocal;

f32 x3_xglPointLength();

/*
 * Length of a path agent when its low agentBits are 3: the sum of the ring
 * edges (pointsAhead set) plus the two end links, or the from-to distance. 0 otherwise.
 */
f32 x3_pathAgentRemainingLength(s32 pointSegmentIndex) {
    PathAgentLocal *pointSegment;
    f32 lengthSum;
    s32 ringCount;
    s32 pointIndex;
    s32 k;

    lengthSum = 0.0f;
    pointSegment = &((PathAgentLocal *)gPathAgentTable)[pointSegmentIndex];
    if ((*(s64 *)&pointSegment->agentBits & 3) == 3) {
        if (pointSegment->pointsAhead != 0) {
            if (pointSegment->pointEnd >= (s16)pointSegment->pointBegin) {
                ringCount = pointSegment->pointEnd - (s16)pointSegment->pointBegin + 1;
            } else {
                ringCount = pointSegment->pointCount - (s16)pointSegment->pointBegin + pointSegment->pointEnd + 1;
            }
            pointIndex = (s16)pointSegment->pointBegin;
            for (k = 0; k < ringCount - 1; k++, pointIndex++) {
                lengthSum += x3_xglPointLength(&((Vector4 *)pointSegment->linkedSegment)[pointIndex],
                                            &((Vector4 *)pointSegment->linkedSegment)[pointIndex + 1]);
            }
            lengthSum += x3_xglPointLength(pointSegment->fromPoint,
                                        &((Vector4 *)pointSegment->linkedSegment)[(s16)pointSegment->pointBegin]);
            lengthSum += x3_xglPointLength(pointSegment->toPoint,
                                        &((Vector4 *)pointSegment->linkedSegment)[pointSegment->pointEnd]);
        } else {
            lengthSum = x3_xglPointLength(pointSegment->fromPoint, pointSegment->toPoint);
        }
    }
    return lengthSum;
}

/* Length of the path agent link (fromPoint to toPoint) when its low agentBits are 3, otherwise 0. */
f32 x3_pathAgentGoalDistance(s32 pointSegmentIndex) {
    f32 pointDistance;
    f32 linkLength;
    PathAgent *pointSegment;

    linkLength = 0.0f;
    pointSegment = &gPathAgentTable[pointSegmentIndex];
    if ((*(s64 *)&pointSegment->agentBits & 3) == 3) {
        pointDistance = x3_xglPointLength(pointSegment->fromPoint, pointSegment->toPoint);

        linkLength = pointDistance;
    }
    return linkLength;
}

typedef enum ObstacleFlags { CHANNEL_FLAGS_NONE = 0 } ObstacleFlags;

typedef struct ObstacleVec {
    f32 x;
    f32 y;
    f32 z;
    union {
        f32 f;
        ObstacleFlags bits;
    } w;
} ObstacleVec;

typedef struct ObstacleLink {
    ObstacleVec *positionRef;  /* +0x00 */
    ObstacleVec *directionRef; /* +0x04 */
    ObstacleVec *value;        /* +0x08 */
    ObstacleVec *target;       /* +0x0C */
} ObstacleLink;

typedef struct ObstacleSource {
    ObstacleVec position;      /* +0x00 */
    ObstacleVec direction;     /* +0x10 */
    ObstacleVec ownerPosition; /* +0x20 */
    u8 unk_30[0x50 - 0x30];
    ObstacleVec ownerVector; /* +0x50 */
    u8 unk_60[0x6A0 - 0x60];
    s32 ownerValue; /* +0x6A0 */
    u8 unk_6A4[0x6CC - 0x6A4];
    f32 boundRadius; /* +0x6CC */
} ObstacleSource;

typedef struct ObstacleEntryView {
    ObstacleVec position;      /* +0x00: w holds the radius */
    ObstacleVec direction;     /* +0x10: w holds the squared radius */
    s32 syncedValue;           /* +0x20 */
    ObstacleVec *positionRef;  /* +0x24 */
    ObstacleVec *directionRef; /* +0x28 */
    ObstacleFlags active;      /* +0x2C */
    ObstacleSource *owner;     /* +0x30 */
    u8 unk_34[0xC];
} ObstacleEntryView;

/* Claims the first free entry of the obstacle table (count sPathCollision[15]) for a source with flags kind 0x60 or
 * 0x70 and fills it from the source. Returns the obstacle index, or -1 when every entry is in use. */
s32 x3_obstacleClaim(ObstacleSource *source, s32 flags) {
    unsigned int i;
    ObstacleEntryView *entry;
    f32 squared;
    ObstacleVec *value;
    ObstacleLink *link = (ObstacleLink *)source;
    unsigned int offset;

    i = 0;
    if (sPathCollision[15] != 0) {
        entry = ((ObstacleEntryView *)gObstacleTable);
        do {
            offset = i << 6;
            if (entry->active == 0) {
                if ((flags & 0xF0) == 0x70) {
                    if (flags & 0x100) {
                        entry->active = flags;
                        entry->positionRef = link->positionRef;
                        entry->directionRef = link->directionRef;
                        value = link->value;
                        entry->direction = *link->target;
                        entry->syncedValue = (s32)value;
                        squared = link->target->x * link->target->x + link->target->z * link->target->z;
                        entry->direction.w.f = squared;
                        entry->position.w.f = __builtin_sqrtf(squared);
                    } else {
                        entry->active = flags;
                        x3_UnduCheck(source, 0, sPathCollision);
                        entry = (ObstacleEntryView *)(offset + (int)((ObstacleEntryView *)gObstacleTable));
                        entry->position = source->position;
                        entry->direction = source->direction;
                        squared = source->direction.x * source->direction.x + source->direction.z * source->direction.z;
                        entry->direction.w.f = squared;
                        entry->position.w.f = __builtin_sqrtf(squared);
                        ((ObstacleEntryView *)gObstacleTable)[i].syncedValue = sPathCollision[0];
                        ((ObstacleEntryView *)gObstacleTable)[i].directionRef =
                            &((ObstacleEntryView *)gObstacleTable)[i].direction;
                        ((ObstacleEntryView *)gObstacleTable)[i].positionRef =
                            &((ObstacleEntryView *)gObstacleTable)[i].position;
                    }
                } else if ((flags & 0xF0) == 0x60) {
                    if (flags & 0x100) {
                        entry->active = flags;
                        entry->positionRef = link->positionRef;
                        entry->directionRef = link->directionRef;
                        entry->syncedValue = (s32)link->value;
                        entry->direction.w.f = link->target->w.f * link->target->w.f;
                        entry->position.w.f = link->target->w.f;
                    } else if (flags & 0x200) {
                        entry->active = flags;
                        entry->syncedValue = source->ownerValue;
                        entry->positionRef = &source->ownerPosition;
                        entry->direction.w.f = source->boundRadius * source->boundRadius;
                        entry->directionRef = &source->ownerVector;
                        entry->position.w.f = source->boundRadius;
                        entry->owner = source;
                    } else {
                        ObstacleEntryView *slot;

                        x3_UnduCheck(source, 0, sPathCollision);
                        slot = (ObstacleEntryView *)(offset + (int)((ObstacleEntryView *)gObstacleTable));
                        slot->active = flags;
                        slot->syncedValue = sPathCollision[0];
                        slot->position = source->position;
                        slot->direction.w.f = source->position.w.f * source->position.w.f;
                        slot->positionRef = &slot->position;
                    }
                }
                return i;
            }
            i++;
            entry++;
        } while (i < sPathCollision[15]);
    }
    return -1;
}

/* Clears the active flag of obstacle channelIndex. */
void x3_obstacleRelease(s32 channelIndex) {
    gObstacleTable[channelIndex].active = 0;
}

/* Returns the sub-record pointer of a path agent. */
u8 *x3_pathAgentSteerOutput(s32 pointSegmentIndex) {
    return gPathAgentTable[pointSegmentIndex].steerOutput;
}

/*
 * Queues a pending vector on a path agent whose kind (agentBits & 0xF0) is
 * 0x20, 0x30, 0x40 or 0x50: copies source to pendingVector, saves toPoint into
 * pendingToPoint and sets the pending bits 0x20C00.
 */
void x3_pathAgentQueueOffset(s32 pointSegmentIndex, Vector4 *newVector) {
    s32 offset = pointSegmentIndex * sizeof(PathAgent);
    s32 kind = ((PathAgent *)(offset + (s32)((PathAgent *)gPathAgentTable)))->agentBits & 0xF0;
    if (kind == 0x20 || kind == 0x40 || kind == 0x30 || kind == 0x50) {
        PathAgent *segment = (PathAgent *)(pointSegmentIndex * sizeof(PathAgent) + (s32)((PathAgent *)gPathAgentTable));
        ((DoublewordVector4 *)&segment->pendingVector)->vector = ((DoublewordVector4 *)newVector)->vector;
        segment->pendingToPoint = segment->toPoint;
        segment->agentBits |= 0x20C00;
        segment->toPoint = (s32)((Vector4 *)segment + 1);
    }
}

/* Sets (isEnabled != 0) or clears bit 0x800 of a path agent's agentBits. */
void x3_pathAgentSetOffsetTurns(s32 pointSegmentIndex, s32 isEnabled) {
    if (isEnabled != 0) {
        gPathAgentTable[pointSegmentIndex].agentBits |= 0x800;
        return;
    }
    gPathAgentTable[pointSegmentIndex].agentBits &= ~0x800;
}

/* When bit 0x400 is set, clears the pending bits 0xC00 and copies pendingToPoint into toPoint. */
void x3_pathAgentEndOffset(s32 pointSegmentIndex) {
    s32 remainingBits;
    s32 committedTo;
    s32 agentBits;
    agentBits = gPathAgentTable[pointSegmentIndex].agentBits;
    if (agentBits & 0x400) {
        committedTo = gPathAgentTable[pointSegmentIndex].pendingToPoint;
        remainingBits = agentBits & ~0xC00;
        gPathAgentTable[pointSegmentIndex].agentBits = remainingBits;
        gPathAgentTable[pointSegmentIndex].toPoint = committedTo;
    }
}

/* Copies source into pendingVector when the pending bit 0x400 is set. */
void x3_pathAgentStoreOffset(s32 pointSegmentIndex, Vector4 *newVector) {
    s32 offset = pointSegmentIndex * sizeof(PathAgent);
    PathAgent *segment = (PathAgent *)(offset + (s32)((PathAgent *)gPathAgentTable));
    if (segment->agentBits & 0x400) {
        segment->pendingVector = *newVector;
    }
}

/* Stores limit on the path agent when its bit 2 is set. */
void x3_pathAgentSetLimit(s32 pointSegmentIndex, s16 limit) {
    if (gPathAgentTable[pointSegmentIndex].agentBits & 2) {
        gPathAgentTable[pointSegmentIndex].limit = limit;
    }
}

/* Sets bit 0x20000 on a path agent whose low agentBits are 3. */
void x3_pathAgentRequestReplan(s32 pointSegmentIndex) {
    s32 offset = pointSegmentIndex * sizeof(PathAgent);
    PathAgent *segment = (PathAgent *)(offset + (s32)((PathAgent *)gPathAgentTable));
    if ((*(s64 *)&segment->agentBits & 3) == 3) {
        segment->agentBits |= 0x20000;
    }
}

/* Stores scale on the path agent when its low agentBits are 3. */
void x3_pathAgentSetScale(s32 pointSegmentIndex, f32 scale) {
    if ((*(s64 *)&gPathAgentTable[pointSegmentIndex].agentBits & 3) == 3) {
        gPathAgentTable[pointSegmentIndex].scale = scale;
    }
}

/* Returns the linked segment index of a path agent. */
s32 x3_pointSegmentGetLinkedSegment(s32 pointSegmentIndex) {
    return gPathAgentTable[pointSegmentIndex].linkedSegment;
}
