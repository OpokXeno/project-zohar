#include <stdint.h>
#include <string.h>

#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "engine/zgs_console_float.h"
#include "main/pathAgent.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "x3_original_defect.h"

#include "main/xgl_2.h"
/* The path agents keep away from the owner's body: the actor's collision object (the first of its array), its radius
 * and its triangle, and the vertical bound that the actor keeps at +0x14 (the y of its extents). */
#define OWNER_RECORD(actor) ((actor)->collision[0].record)
#define OWNER_BOUND(actor) ((actor)->collision[0].radius)
#define OWNER_HEIGHT(actor) ((actor)->extents.y)

/* Probe flag: the probe runs from the way point nextWaypoint to the way point numbered in the low bits. Agent bit: the
 * path validity check is on. Both are bit 28. */
#define PATH_PROBE_FROM_INDEX (1u << 28)
#define PATH_AGENT_VALIDITY_CHECK (1u << 28)

static f32 gPointScratchX;
static f32 gPointScratchY;

/* The state of the path collision object: the collision object the path lookups probe with, then the search counter
 * (0..31) and the numbers of agents and obstacles. The mesh the agents walk is its block. */
typedef struct PathCollision {
    MapCollisionObject object;
    s32 searchCounter;
    s32 agentCount;
    s32 obstacleCount;
} PathCollision;

static PathCollision sPathCollision;
static MapRecordSet sPathRecordSet;

/* The path agents and the obstacles. */
static PathAgent gPathAgentTable[PATH_AGENT_COUNT];
static ObstacleEntry gObstacleTable[PATH_OBSTACLE_LIMIT];

/* Bytes the tables took in the caller's buffer on the console: 32 agents of 0xB0 and obstacles of 0x40 each. The tables
 * are static here, the area stays reserved so that what the caller puts after it does not move. */
#define PATH_BUFFER_AGENT_BYTES 0x1600
#define PATH_BUFFER_OBSTACLE_BYTES 0x40

/* The work area of the path search. The console kept it on the scratchpad, after tables sized by the triangle count of
 * the mesh. The frontier lists, the parent and visit tables and the path points that the search builds are static
 * here, sized for the largest mesh (a triangle number is 16 bits). */
#define PATH_WORK_NODES 0x10000
#define PATH_WORK_POINTS 1024
typedef struct PathWork {
    s16 listA[PATH_WORK_NODES];
    s16 listB[PATH_WORK_NODES];
    s16 parents[PATH_WORK_NODES];
    s16 counts[2];
    u8 visited[PATH_WORK_NODES];
    Vector4 path[PATH_WORK_POINTS];
    s32 visitedSize;
    s16 mask;
    s16 generation;
    s32 maxDepth; /* the longest path the scratchpad had room for, from the size of the mesh */
} PathWork;

static PathWork sPathWork;

/* Where the console's work tables began and ended, only to keep the longest path the same (see pathScratchSetup). */
#define PATH_SCRATCH_TABLES_END 0x51B
#define PATH_SCRATCH_SIZE 0x4000

/* Stores the scratch point (gPointScratchX, gPointScratchY) that bounds the XZ probes and flood fills. */
void x3_pointScratchSet(f32 x, f32 y) {
    gPointScratchX = x;
    gPointScratchY = y;
}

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
    edgeFraction = zgs_console_div(
        probeDir.x * (edgeStart->z - probeStart->z) - probeDir.z * (edgeStart->x - probeStart->x), denominator);
    if (!(gPointScratchX <= edgeFraction) || !(edgeFraction <= gPointScratchY)) {
        return 0;
    }

    x3_xglVectorScaleAddXYZ(&crossing, &edgeDir, edgeStart, edgeFraction);

    absProbeX = probeDir.x;
    if (absProbeX < 0.0) {
        absProbeX = ZGS_DOUBLE(0.0 - absProbeX);
    }
    absProbeZ = probeDir.z;
    if (absProbeZ < 0.0) {
        absProbeZ = ZGS_DOUBLE(0.0 - absProbeZ);
    }
    if (absProbeX > absProbeZ) {
        probeFraction = zgs_console_div(crossing.x - probeStart->x, probeDir.x);
    } else {
        probeFraction = zgs_console_div(crossing.z - probeStart->z, probeDir.z);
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
f32 x3_segmentPointDistanceSquaredXZ(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point,
                                     Vector4 *closestOffset) {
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
    segmentT = zgs_console_div(perpendicular.x * ((segmentStart->z - point->z) - segment.x * 0.5f) -
                                   segment.x * ((segmentStart->x - point->x) - perpendicular.x * 0.5f),
                               segment.x * segment.x - segment.z * perpendicular.x);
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

void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, f32 scale);
Vector4 *x3_MMathNormalizeVector2(Vector4 *outVector, const Vector4 *inputVector);

/* The mesh the agents walk and the other state the path lookups share. */
void x3_pathSystemSetBlock(MapRecordGroup *group) {
    sPathCollision.object.block = group;
}

MapRecordGroup *x3_pathSystemBlock(void) {
    return sPathCollision.object.block;
}

/*
 * Breadth-first walk over the segment's edge records in the work area. movingFloorKeepId selects the start and
 * end points (and whether the probe is nudged sideways for a second pass). Each boundary edge is tested against the
 * probe with probeCrossesEdgeXZ. Returns 1 on the first crossing, 0 when the walk ends.
 */
s32 x3_probeSegmentBlocked(PathAgent *segmentDesc, u32 probeFlags) {
    Vector4 direction;
    Vector4 probeEnd;
    Vector4 probeStart;
    MapRecord *records;
    Vector4 *vertices;
    Vector4 *probeStartPoint;
    Vector4 *probeEndPoint;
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
    MapRecord *record;
    s16 *counts;
    s16 *lists[2];
    PathWork *work = &sPathWork;
    MapRecordGroup *block = sPathCollision.object.block;

    records = block->records;
    vertices = block->vertices;
    lists[0] = work->listA;
    lists[1] = work->listB;
    counts = work->counts;

    if (probeFlags & 0x1000000) {
        probeStartPoint = segmentDesc->pathPoints + segmentDesc->nextWaypoint;
        startNode = segmentDesc->walkerTriangle - records;
        targetNode = segmentDesc->keyIndices[segmentDesc->nextWaypoint];
        probeEndPoint = segmentDesc->fromPoint;
    } else if (probeFlags & 0x2000000) {
        probeStartPoint = segmentDesc->pathPoints + segmentDesc->lastWaypoint;
        startNode = segmentDesc->goalTriangle - records;
        targetNode = segmentDesc->keyIndices[segmentDesc->lastWaypoint];
        probeEndPoint = segmentDesc->toPoint;
    } else if (probeFlags & 0x4000000) {
        pointIndex = probeFlags & 0x7BFFFFFF;
        probeStartPoint = segmentDesc->pathPoints + pointIndex;
        startNode = segmentDesc->walkerTriangle - records;
        targetNode = segmentDesc->keyIndices[pointIndex];
        probeEndPoint = segmentDesc->fromPoint;
    } else if (probeFlags & 0x8000000) {
        pointIndex = probeFlags & 0x77FFFFFF;
        probeStartPoint = segmentDesc->pathPoints + pointIndex;
        startNode = segmentDesc->goalTriangle - records;
        targetNode = segmentDesc->keyIndices[pointIndex];
        probeEndPoint = segmentDesc->toPoint;
    } else if (probeFlags & PATH_PROBE_FROM_INDEX) {
        endIndex = probeFlags & 0x6FFFFFFF;
        probeStartPoint = segmentDesc->pathPoints + segmentDesc->nextWaypoint;
        startNode = segmentDesc->keyIndices[endIndex];
        probeEndPoint = segmentDesc->pathPoints + endIndex;
        targetNode = segmentDesc->keyIndices[segmentDesc->nextWaypoint];
    } else if (probeFlags & 0x20000000) {
        probeStartPoint = segmentDesc->toPoint;
        startNode = segmentDesc->goalTriangle - records;
        targetNode = segmentDesc->walkerTriangle - records;
        probeEndPoint = segmentDesc->fromPoint;
    } else {
        probeStartPoint = segmentDesc->fromPoint;
        startNode = segmentDesc->walkerTriangle - records;
        targetNode = segmentDesc->goalTriangle - records;
        probeEndPoint = segmentDesc->toPoint;
    }

    passCount = 1;
    if ((s32)probeFlags >= 0) {
        passCount = 2;
        direction.x = -(probeEndPoint->z - probeStartPoint->z);
        direction.z = probeEndPoint->x - probeStartPoint->x;
        direction.y = 0.0f;
        x3_MMathNormalizeVector2(&direction, &direction);
        x3_xglVectorScaleXYZ(&direction, &direction, segmentDesc->radius);
    }

    for (pass = 0; pass < passCount; pass++) {
        if (work->generation < 8) {
            work->mask = 1 << work->generation;
            work->generation++;
        } else {
            work->mask = 1;
            work->generation = 1;
            memset(work->visited, 0, work->visitedSize);
        }

        if ((s32)probeFlags < 0) {
            probeEnd = *probeEndPoint;
            probeStart = *probeStartPoint;
        } else if (pass != 0) {
            probeEnd.x = probeEndPoint->x + direction.x;
            probeEnd.y = probeEndPoint->y;
            probeEnd.z = probeEndPoint->z + direction.z;
            probeStart.x = probeStartPoint->x + direction.x;
            probeStart.y = probeStartPoint->y;
            probeStart.z = probeStartPoint->z + direction.z;
        } else {
            probeEnd.x = probeEndPoint->x - direction.x;
            probeEnd.y = probeEndPoint->y;
            probeEnd.z = probeEndPoint->z - direction.z;
            probeStart.x = probeStartPoint->x - direction.x;
            probeStart.y = probeStartPoint->y;
            probeStart.z = probeStartPoint->z - direction.z;
        }

        counts[0] = 1;
        listRead = 0;
        listWrite = 1;
        lists[0][0] = (s16)startNode;
        for (;;) {
            s16 *writeList;
            s16 *readCount = &counts[listRead];
            s16 *writeCount = &counts[listWrite];

            *writeCount = 0;
            found = 0;
            readCursor = lists[listRead];
            writeList = lists[listWrite];
            for (j = 0; j < *readCount; j++) {
                record = &records[*readCursor];
                if (record->neighbour[0] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart, &probeEnd, &vertices[record->vertexIndex[0]],
                                              &vertices[record->vertexIndex[1]])) {
                        return 1;
                    }
                } else if (!(work->visited[record->neighbour[0]] & work->mask)) {
                    writeList[(*writeCount)++] = record->neighbour[0];
                    work->visited[record->neighbour[0]] = (u8)work->mask;
                }
                if (record->neighbour[1] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart, &probeEnd, &vertices[record->vertexIndex[1]],
                                              &vertices[record->vertexIndex[2]])) {
                        return 1;
                    }
                } else if (!(work->visited[record->neighbour[1]] & work->mask)) {
                    writeList[(*writeCount)++] = record->neighbour[1];
                    work->visited[record->neighbour[1]] = (u8)work->mask;
                }
                if (record->neighbour[2] == -1) {
                    if (x3_probeCrossesEdgeXZ(&probeStart, &probeEnd, &vertices[record->vertexIndex[2]],
                                              &vertices[record->vertexIndex[0]])) {
                        return 1;
                    }
                } else if (!(work->visited[record->neighbour[2]] & work->mask)) {
                    writeList[(*writeCount)++] = record->neighbour[2];
                    work->visited[record->neighbour[2]] = (u8)work->mask;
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
        }
    }
    return 0;
}

/*
 * Flood fill over the walk mesh, starting at the actor's triangle and looking for the goal triangle. Returns 1.0f when
 * a boundary edge lies within actor->rangeSquared of the probe (segmentPointDistanceSquaredXZ), 0.0f when the fill ends
 * first.
 */
f32 x3_pathAgentDetourWallNear(PathAgent *actor) {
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
    MapRecord *triangle;
    Vector4 closestPoint;
    Vector4 *probePoint;
    Vector4 *origin;
    s16 *frontier[2];
    PathWork *work = &sPathWork;
    MapRecordGroup *block = sPathCollision.object.block;
    MapRecord *triangles = block->records;
    Vector4 *vertices = block->vertices;

    oldGeneration = work->generation;
    probePoint = actor->pathPoints + actor->nextWaypoint;
    frontier[0] = work->listA;
    frontier[1] = work->listB;
    origin = &actor->avoidBlock->target;
    if (oldGeneration < 8) {
        work->generation = work->generation + 1;
        work->mask = 1 << oldGeneration;
    } else {
        work->mask = 1;
        work->generation = 1;
        memset(work->visited, 0, work->visitedSize);
    }
    goalTriangle = actor->detourTriangles[0];
    work->counts[0] = 1;
    frontier[0][0] = (s16)(actor->walkerTriangle - triangles);
    currentSlot = 0;
    nextSlot = 1;
    for (;; currentSlot &= 1) {
        currentFrontierCount = &work->counts[currentSlot];
        nextFrontierCount = &work->counts[nextSlot];
        *nextFrontierCount = 0;
        processed = 0;
        found = 0;
        currentFrontier = frontier[currentSlot];
        nextFrontier = frontier[nextSlot];
        if (*currentFrontierCount > 0) {
            do {
                triangle = &triangles[*currentFrontier];
                if (triangle->neighbour[0] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[0]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[1]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(&vertices[triangle->vertexIndex[0]],
                                                         &vertices[triangle->vertexIndex[1]], origin,
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                } else if (!(work->visited[triangle->neighbour[0]] & work->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbour[0];
                    work->visited[triangle->neighbour[0]] = (u8)work->mask;
                }
                if (triangle->neighbour[1] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[1]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[2]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    /* The original tests the edge from vertex 2 to vertex 2 here, not 1 to 2, and so it is kept. */
                    if (x3_segmentPointDistanceSquaredXZ(&vertices[triangle->vertexIndex[2]],
                                                         &vertices[triangle->vertexIndex[2]], origin,
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                } else if (!(work->visited[triangle->neighbour[1]] & work->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbour[1];
                    work->visited[triangle->neighbour[1]] = (u8)work->mask;
                }
                if (triangle->neighbour[2] == -1) {
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[0]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(probePoint, origin, &vertices[triangle->vertexIndex[2]],
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                    if (x3_segmentPointDistanceSquaredXZ(&vertices[triangle->vertexIndex[0]],
                                                         &vertices[triangle->vertexIndex[2]], origin,
                                                         &closestPoint) < actor->rangeSquared) {
                        return 1.0f;
                    }
                } else if (!(work->visited[triangle->neighbour[2]] & work->mask)) {
                    nextFrontier[(*nextFrontierCount)++] = triangle->neighbour[2];
                    work->visited[triangle->neighbour[2]] = (u8)work->mask;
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

/* True when keyPosition lies in the vertical range of the owner: its y plus or minus its bound. */
static int pathKeyInOwnerBound(const PathAgent *actor, f32 keyPosition) {
    f32 boundCenter = actor->owner->position.y;
    f32 boundRadius = OWNER_HEIGHT(actor->owner);

    return keyPosition <= boundCenter + boundRadius && boundCenter - boundRadius <= keyPosition;
}

/* Forward waypoint step of the shortcut check: moves forwardCheckIndex through the nextWaypoint..lastWaypoint range,
 * and when the waypoint is inside the owner bound and probeSegmentBlocked finds the way clear (flag 0x4000000) returns
 * 1 after recording the hit. */
s32 x3_pathAgentShortcutForward(PathAgent *actor) {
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
        if (pathKeyInOwnerBound(actor, actor->pathPoints[actor->forwardCheckIndex].y)) {
            if (x3_probeSegmentBlocked(actor, actor->forwardCheckIndex | 0x4000000) == 0) {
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
        if (pathKeyInOwnerBound(actor, actor->pathPoints[actor->forwardCheckIndex].y)) {
            if (x3_probeSegmentBlocked(actor, 0x40000000) == 0) {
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
s32 x3_pathAgentShortcutBackward(PathAgent *actor) {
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
        if (pathKeyInOwnerBound(actor, actor->pathPoints[actor->backwardCheckIndex].y)) {
            if (x3_probeSegmentBlocked(actor, actor->backwardCheckIndex | 0x08000000) == 0) {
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
        if (pathKeyInOwnerBound(actor, actor->pathPoints[actor->backwardCheckIndex].y)) {
            if (x3_probeSegmentBlocked(actor, 0x20000000) == 0) {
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
void x3_pathAgentShortcutReset(PathAgent *actor) {
    x3_pointScratchSet(0.0f, 1.0f);
    if (pathKeyInOwnerBound(actor, actor->pathPoints[actor->backwardCheckIndex].y) &&
        (x3_probeSegmentBlocked(actor, 0x40000000) == 0)) {
        actor->pointsAhead = 0;
        actor->steerFrames = 0;
    }
}

/* Waypoint shortcut tick. Every 31 frames it flips the forward/backward phase in agentBits (0x200000 / 0x400000), steps
 * the check for that phase and resets the check indexes when pointsAhead is set. Before that it only counts
 * framesSinceSearch. */
void x3_pathAgentShortcutTick(PathAgent *actor) {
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

/* destination = midpoint of source and addend: (source - addend) * 0.5 + addend. */
static inline void setMidpoint(Vector4 *destination, Vector4 *source, Vector4 *addend) {
    Vu0SubVectorXYZ12(destination, source, addend);
    x3_xglVectorScaleAddXYZ(destination, destination, addend, 0.5f);
}

/*
 * Breadth-first search of the triangle graph from the agent's walker triangle to its goal triangle in the work area,
 * then the edge-midpoint path and XZ string pulling (probeCrossesEdgeXZ). Writes the waypoints and node indices to
 * outPoints and outNodes and returns their count, or -1 when there is no path or the work area overflows.
 */
s32 x3_pathAgentFindPath(PathAgent *segment, Vector4 **outPoints, s16 **outNodes) {
    MapRecordGroup *block = sPathCollision.object.block;
    MapRecord *edgeRecords;
    Vector4 *points;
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
    /* walkCount: next-frontier size during the search, then the last path index while pulling */
    s16 walkCount;
    s32 waypointCount;
    s16 headIndex;
    s32 maxDepth;
    s32 targetFound;
    s32 frontierEmpty;
    s16 *levelCounts;
    s16 *nodeParents;
    s16 *frontierCursor;
    MapRecord *edgeRecord;
    s16 neighbourNode;
    PathWork *pathScratch = &sPathWork;
    Vector4 *path;

    edgeRecords = block->records;
    points = block->vertices;
    startNode = segment->walkerTriangle - edgeRecords;
    goalNode = segment->goalTriangle - edgeRecords;
    path = pathScratch->path;

    for (j = 0; j < block->recordCount; j++) {
        pathScratch->parents[j] = 1000;
    }

    levelCounts = pathScratch->counts;
    frontierList0 = pathScratch->listA;
    nodeParents = pathScratch->parents;
    listOrder[0] = 0;
    listOrder[1] = 1;
    levelCounts[0] = 1;
    frontierList0[0] = startNode;
    nodeParents[startNode] = 0;
    searchDepth = 1;
    maxDepth = pathScratch->maxDepth;
    if (startNode != goalNode) {
        for (;;) {
            targetFound = 0;
            frontierEmpty = 1;
            frontierRead = listOrder[0];
            frontierWrite = listOrder[1];
            frontierCursor = frontierRead == 0 ? pathScratch->listA : pathScratch->listB;
            walkCount = 0;
            frontierList1 = frontierWrite == 0 ? pathScratch->listA : pathScratch->listB;
            for (j = 0; j < pathScratch->counts[frontierRead]; j++) {
                edgeRecord = &edgeRecords[*frontierCursor];
                for (k = 0; k < 3; k++) {
                    neighbourNode = edgeRecord->neighbour[k];
                    if (neighbourNode != -1) {
                        if (searchDepth < nodeParents[neighbourNode]) {
                            nodeParents[neighbourNode] = searchDepth;
                            frontierList1[walkCount++] = edgeRecord->neighbour[k];
                            frontierEmpty = 0;
                            if (goalNode == edgeRecord->neighbour[k]) {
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
        path[0] = *segment->fromPoint;
        levelCounts[0] = searchDepth + 1;
        frontierList0[0] = startNode;
        frontierList0[searchDepth] = goalNode;
        (path + searchDepth)[1] = *segment->toPoint;
        frontierList1 = pathScratch->listB;
        path[0].w = 1.0f;
        (path + searchDepth)[1].w = 1.0f;
        while (searchDepth > 0) {
            edgeRecord = &edgeRecords[frontierList0[searchDepth]];
            for (k = 0; k < 3; k++) {
                if (edgeRecord->neighbour[k] != -1 && nodeParents[edgeRecord->neighbour[k]] < searchDepth) {
                    frontierList0[searchDepth - 1] = edgeRecord->neighbour[k];
                    frontierList1[searchDepth] = k;
                    if (k == 0) {
                        setMidpoint(&path[searchDepth], &points[edgeRecord->vertexIndex[0]],
                                    &points[edgeRecord->vertexIndex[1]]);
                    } else if (k == 1) {
                        setMidpoint(&path[searchDepth], &points[edgeRecord->vertexIndex[1]],
                                    &points[edgeRecord->vertexIndex[2]]);
                    } else if (k == 2) {
                        setMidpoint(&path[searchDepth], &points[edgeRecord->vertexIndex[2]],
                                    &points[edgeRecord->vertexIndex[0]]);
                    }
                    path[searchDepth].w = 0.5f;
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
                            edgeRecord = &edgeRecords[frontierList0[j]];
                            edgeIndex = frontierList1[j];
                            if (edgeIndex == 0) {
                                if (!x3_probeCrossesEdgeXZ(&path[walkCount], &path[searchDepth],
                                                           &points[edgeRecord->vertexIndex[0]],
                                                           &points[edgeRecord->vertexIndex[1]])) {
                                    targetFound = 1;
                                    break;
                                }
                            } else if (edgeIndex == 1) {
                                if (!x3_probeCrossesEdgeXZ(&path[walkCount], &path[searchDepth],
                                                           &points[edgeRecord->vertexIndex[1]],
                                                           &points[edgeRecord->vertexIndex[2]])) {
                                    targetFound = 1;
                                    break;
                                }
                            } else if (edgeIndex == 2) {
                                if (!x3_probeCrossesEdgeXZ(&path[walkCount], &path[searchDepth],
                                                           &points[edgeRecord->vertexIndex[2]],
                                                           &points[edgeRecord->vertexIndex[0]])) {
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
                        path[idx] = path[searchDepth + 1];
                        nodeParents[idx] = frontierList0[searchDepth + 1];
                    }
                    walkCount = searchDepth + 1;
                    targetFound = 0;
                } while (walkCount > 0);
            }
            pathScratch->counts[1]--;
            headIndex = pathScratch->counts[1];
            nodeParents[headIndex] = startNode;
            path[headIndex] = path[0];
            nodeParents[pathScratch->counts[0] - 1] = goalNode;
        } else {
            pathScratch->counts[1] = 0;
            nodeParents[0] = startNode;
            nodeParents[1] = goalNode;
        }
    } else {
        path[0] = *segment->fromPoint;
        path[1] = *segment->toPoint;
        frontierList0[0] = goalNode;
        frontierList0[1] = goalNode;
        path[0].w = 1.0f;
        path[1].w = 1.0f;
        pathScratch->parents[0] = goalNode;
        pathScratch->parents[1] = goalNode;
        pathScratch->counts[0] = 2;
        pathScratch->counts[1] = 0;
    }
    *outPoints = &path[pathScratch->counts[1]];
    *outNodes = &pathScratch->parents[pathScratch->counts[1]];
    waypointCount = pathScratch->counts[0] - pathScratch->counts[1];
    return (waypointCount > segment->pointCapacityLess20 - 2) ? -1 : waypointCount;
}

/*
 * One step of the path validity check (agentBits): in phase 0x20000000 it probes with probeSegmentBlocked
 * and sets 0x20000 when the path is blocked, then moves to phase 0x40000000. In
 * phase 0x40000000 it probes the other way and moves to 0x20000000 (the probe
 * flag depends on pointsAhead). With neither phase set it enters phase 0x20000000.
 */
void x3_pathAgentValidityCheck(PathAgent *actor) {
    x3_pointScratchSet(0.0f, 1.0f);
    if (actor->agentBits & 0x20000000) {
        s32 mask = 0x01000000;
        if (actor->pointsAhead == 0) {
            mask = 0x40000000;
        }
        if (x3_probeSegmentBlocked(actor, 0x80000000 | mask) != 0) {
            actor->agentBits |= 0x20000;
        }
        actor->agentBits = (actor->agentBits & ~0x20000000) | 0x40000000;
    } else if (actor->agentBits & 0x40000000) {
        s32 mask = 0x02000000;
        if (actor->pointsAhead == 0) {
            mask = 0x20000000;
        }
        if (x3_probeSegmentBlocked(actor, 0x80000000 | mask) != 0) {
            actor->agentBits |= 0x20000;
        }
        actor->agentBits = (actor->agentBits & ~0x40000000) | 0x20000000;
    } else {
        actor->agentBits |= 0x20000000;
    }
}

/* Replans the path when agentBits 0x20000 is set: copies the points that pathAgentFindPath returns, resets the check
 * indexes and runs the shortcut tick six times. When the search fails (-1) it drops the path and sets steerFlags 0x800.
 * Always returns 1. */
s32 x3_pathAgentReplan(PathAgent *actor) {
    Vector4 *keys;
    s16 *indices;
    s32 pointCapacityLess20;
    s32 i;
    u32 newExtraFlags;

    pointCapacityLess20 = 0;
    if (actor->agentBits & 0x20000) {
        actor->nextWaypoint = 0;
        actor->lastWaypoint = 0;
        actor->pointsAhead = 0;
        pointCapacityLess20 = x3_pathAgentFindPath(actor, &keys, &indices);
        if (pointCapacityLess20 != -1) {
            for (i = 0; i < pointCapacityLess20; i++) {
                actor->pathPoints[i] = keys[i];
                actor->keyIndices[i] = indices[i];
            }
            actor->avoidWord = (u16)actor->avoidWord;
            actor->agentBits &= ~0x20000;
            actor->nextWaypoint = 0;
            actor->lastWaypoint = pointCapacityLess20 - 1;
            actor->pointsAhead = pointCapacityLess20;
            actor->steerFrames = 0;
            actor->framesSinceSearch = 0;
            actor->backwardCheckIndex = pointCapacityLess20 - 1;
            actor->forwardCheckIndex = 0;
            x3_pathAgentShortcutReset(actor);
            for (i = 0; i < 6; i++) {
                x3_pathAgentShortcutTick(actor);
            }
            actor->agentBits &= ~4;
        }
    }
    if (pointCapacityLess20 == -1) {
        newExtraFlags = actor->steerOutput.flags | 0x800;
        actor->agentBits &= ~0xE0000;
        actor->agentBits |= 4;
        actor->steerOutput.flags = newExtraFlags;
        actor->nextWaypoint = 0;
        actor->lastWaypoint = 0;
        actor->pointsAhead = 0;
        actor->steerFrames = 0;
        actor->framesSinceSearch = 0;
        actor->forwardCheckIndex = 0;
        actor->backwardCheckIndex = 0;
        actor->avoidWord = 0;
    }
    return 1;
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotY(f32 angle);
void x3_xglMatrixStackMulVector(Vector4 *result, Vector4 *vector);

/* The local origin of a goal: the agent's origin offset, turned by the angle when bit 0x800 is set. */
static void pathGoalLocalOrigin(PathAgent *actor, f32 angle, Vector4 *localOrigin) {
    if (actor->agentBits & 0x800) {
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotY(angle);
        x3_xglMatrixStackMulVector(localOrigin, &actor->origin);
    } else {
        *localOrigin = actor->origin;
    }
}

/*
 * Per-tick update of the goal of a path agent: range and radius from the owner bound, then walkerTriangle and
 * goalTriangle chosen by the link kind (agentBits & 0xF0 = 0x10 .. 0x50). The lookups go through UnduCheck with the
 * path collision object. steerOutput.flags is cleared at the end.
 */
void x3_pathAgentGoalUpdate(PathAgent *actor) {
    DoublewordAlignedVector4 localOrigin;
    PathAgent *linked;
    XenoActor *owner;
    Vector4 *sourcePosition;
    Vector4 *lookupFromPoint;
    Vector4 *lookupToPoint;
    u32 linkFlags;
    MapCollisionObject *lookup = &sPathCollision.object;

    owner = actor->owner;
    if (owner != 0) {
        actor->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        actor->radius = OWNER_BOUND(owner);
    }
    linkFlags = actor->agentBits;
    if ((linkFlags & 0xF0) == 0x10) {
        actor->walkerTriangle = OWNER_RECORD(owner);
    } else if ((linkFlags & 0xF0) == 0x20) {
        actor->walkerTriangle = OWNER_RECORD(owner);
        if (linkFlags & 0x400) {
            pathGoalLocalOrigin(actor, actor->link.actor->rotation.y, &localOrigin);
            actor->point = *actor->pendingToPoint;
            x3_UnduCheck(&actor->point, &localOrigin, lookup);
            actor->goalTriangle = lookup->record;
        } else if (actor->link.actor != 0) {
            actor->goalTriangle = OWNER_RECORD(actor->link.actor);
        } else {
            actor->goalTriangle = 0;
        }
    } else if ((linkFlags & 0xF0) == 0x40) {
        linked = actor->link.agent;
        actor->walkerTriangle = OWNER_RECORD(owner);
        if (linkFlags & 0x400) {
            pathGoalLocalOrigin(actor, linked->owner->rotation.y, &localOrigin);
            sourcePosition = linked->fromPoint;
            actor->point = *sourcePosition;
            actor->pendingToPoint = sourcePosition;
            actor->point.y = x3_UnduCheck(&actor->point, &localOrigin, lookup);
            actor->goalTriangle = lookup->record;
        } else {
            actor->toPoint = linked->fromPoint;
            actor->goalTriangle = OWNER_RECORD(linked->owner);
        }
    } else if ((linkFlags & 0xF0) == 0x30) {
        actor->walkerTriangle = OWNER_RECORD(owner);
        x3_UnduCheck(actor->fromPoint, 0, lookup);
        actor->walkerTriangle = lookup->record;
        if (actor->agentBits & 0x400) {
            actor->point = *actor->pendingToPoint;
            lookupFromPoint = &actor->point;
            lookupToPoint = &actor->origin;
        } else {
            lookupFromPoint = actor->toPoint;
            lookupToPoint = 0;
        }
        x3_UnduCheck(lookupFromPoint, lookupToPoint, lookup);
        actor->goalTriangle = lookup->record;
    } else if ((linkFlags & 0xF0) == 0x50) {
        ObstacleEntry *obstacle = actor->link.obstacle;

        actor->walkerTriangle = OWNER_RECORD(owner);
        if (obstacle->active != 0) {
            if (linkFlags & 0x400) {
                pathGoalLocalOrigin(actor, obstacle->directionRef->y, &localOrigin);
                actor->point = *actor->pendingToPoint;
                x3_UnduCheck(&actor->point, &localOrigin, lookup);
                actor->goalTriangle = lookup->record;
            } else {
                actor->goalTriangle = obstacle->record;
            }
        } else {
            actor->goalTriangle = 0;
        }
    }
    actor->steerOutput.flags = 0;
}

/* Syncs an obstacle with its owner: flag 0x200 copies the owner triangle and the plain and squared bound radius, flag
 * 0x100 finds the triangle of its position through UnduCheck with the path collision object. */
void x3_obstacleSync(ObstacleEntry *actor) {
    f32 radius;
    unsigned int actorFlags;
    XenoActor *owner;

    actorFlags = actor->active;
    if (actorFlags & 0x200) {
        owner = actor->owner;
        if (owner != 0) {
            radius = OWNER_BOUND(owner);
            actor->record = OWNER_RECORD(owner);
            actor->direction.w = radius * radius;
            actor->position.w = OWNER_BOUND(owner);
        }
    } else if (actorFlags & 0x100) {
        x3_UnduCheck(actor->positionRef, 0, &sPathCollision.object);
        actor->record = sPathCollision.object.record;
    }
}

/*
 * Sets up the work area of the path search and advances the search counter: searchCounter wraps modulo 32, and when a
 * mesh is set the tables are reset for it. Returns 1 when the work area was set up, 0 when no mesh is set. No stream is
 * scheduled. The console sized its tables by the triangle count, only the longest path it had room for depends on
 * it, so that one number is kept.
 */
s32 x3_pathScratchSetup(void) {
    s32 nextIndex;
    unsigned short triangleCount;
    s32 pathOffset;

    nextIndex = sPathCollision.searchCounter + 1;
    sPathCollision.searchCounter = nextIndex;
    if (nextIndex >= 32) {
        sPathCollision.searchCounter = nextIndex - 32;
    }
    if (sPathCollision.object.block != 0) {
        triangleCount = sPathCollision.object.block->recordCount;
        pathOffset = (PATH_SCRATCH_TABLES_END + triangleCount * 2) & -16;
        sPathWork.visitedSize = (triangleCount + 15) & -16;
        sPathWork.generation = 0xFF;
        sPathWork.maxDepth = ((PATH_SCRATCH_SIZE - pathOffset) >> 4) - 2;
        if (sPathWork.maxDepth > PATH_WORK_POINTS - 3) {
            sPathWork.maxDepth = PATH_WORK_POINTS - 3;
        }
        sPathCollision.object.recordSet = &sPathRecordSet;
        return 1;
    }
    return 0;
}

/*
 * Advances the nextWaypoint of an agent along its pathPoints. With avoidWord 0x20000
 * set it clears the flag once the target is within rangeSquared. Otherwise, with
 * pointsAhead set, it measures the current pathPoints key against the position (VU0 sub)
 * and steps nextWaypoint, wrapping at pointCapacityLess20. The nextWaypoint step ends at lastWaypoint.
 */
void x3_pathAgentWaypointStep(PathAgent *actor) {
    Vector4 delta;
    f32 distanceSquared;
    u32 flags;

    flags = actor->avoidWord;
    if (flags & 0x20000) {
        Vu0SubVectorXYZ12(&delta, &actor->avoidBlock->target, actor->fromPoint);
        delta.x *= 0.5f;
        delta.z *= 0.5f;
        distanceSquared = delta.x * delta.x + delta.z * delta.z;
        if (distanceSquared < actor->rangeSquared) {
            actor->avoidWord = flags & 0xFFFF;
        }
    } else if (actor->pointsAhead != 0) {
        s16 nextWaypoint = actor->nextWaypoint;
        u16 savedCursor = actor->nextWaypoint;

        Vu0SubVectorXYZ12(&delta, &actor->pathPoints[nextWaypoint], actor->fromPoint);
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
            actor->avoidWord = flags & 0xFFFF;
        }
    }
}

/* Detour room check for avoidWord 0x80000: runs pathAgentDetourWallNear once. The result sets 0x20000 (and clears
 * 0x10000) when it returns 0.0f, otherwise 0x40000. */
void x3_pathAgentDetourCheck(PathAgent *actor) {
    u32 avoidWord;

    x3_pointScratchSet(0.0f, 1.0f);
    avoidWord = actor->avoidWord;
    if (avoidWord & 0x80000) {
        actor->avoidWord = avoidWord & ~0x80000;
        if (x3_pathAgentDetourWallNear(actor) == 0.0f) {
            actor->avoidWord = (actor->avoidWord & ~0x10000) | 0x20000;
        } else {
            actor->avoidWord |= 0x40000;
        }
    }
}

/*
 * One step of the sidestep search: moves the motion point (the avoidance block's normal) along the signed direction,
 * probes the ground under it with UnduCheck (groundY, -1000 when nothing is hit) and updates the key and the flags,
 * then flips the sign and advances the mode and step counter. The block's direction.w is the mode, offset.x and
 * offset.z the direction, offset.w the sign.
 */
void x3_pathAgentSidestepStep(PathAgent *actor) {
    DoublewordAlignedVector4 moveStep;
    f32 groundY;
    s32 flagWord;
    PathContact *motion = actor->avoidBlock;
    Vector4 *position = actor->fromPoint;
    MapCollisionObject *lookup = &sPathCollision.object;

    if (motion->direction.w == 3.0f) {
        motion->normal.x -= motion->offset.x * motion->offset.w * (16.0f - motion->normal.w);
        motion->normal.z -= motion->offset.z * motion->offset.w * (16.0f - motion->normal.w);
    } else if (motion->direction.w == 1.0f) {
        motion->normal.x += motion->offset.x * motion->offset.w * (2.0f * (7.0f - motion->normal.w));
        motion->normal.z += motion->offset.z * motion->offset.w * (2.0f * (7.0f - motion->normal.w));
    } else {
        motion->normal.x += motion->offset.x * motion->offset.w * motion->normal.w;
        motion->normal.z += motion->offset.z * motion->offset.w * motion->normal.w;
    }
    moveStep = (DoublewordAlignedVector4){motion->normal.x - position->x, 0.0f, motion->normal.z - position->z, 1.0f};
    {
        DoublewordAlignedVector4 probe;
        probe = (DoublewordAlignedVector4){position->x, position->y, position->z, 1.0f};
        lookup->bits = 0x4001;
        lookup->record = OWNER_RECORD(actor->owner);
        groundY = x3_UnduCheck(&probe, &moveStep, lookup);
        lookup->bits = 0x4003;
    }
    if (groundY != MAP_HEIGHT_NONE) {
        motion->normal.y = groundY;
        motion->target = motion->normal;
        flagWord = actor->avoidWord;
        /* The triangle number of the ground under the point, in the table of the mesh. */
        *actor->detourTriangles = (s16)(lookup->record - lookup->block->records);
        actor->avoidWord = (flagWord | 0x10000) & ~0x40000;
    } else {
        actor->avoidWord |= 0x40000;
    }
    if (motion->direction.w == 2.0f) {
        if ((s32)motion->normal.w & 1) {
            if (!(actor->avoidWord & 0x40000000) && groundY != MAP_HEIGHT_NONE) {
                actor->avoidWord |= 0x40000000;
            }
        } else if ((s32)actor->avoidWord >= 0 && groundY != MAP_HEIGHT_NONE) {
            actor->avoidWord |= 0x80000000;
        }
    }
    motion->offset.w = -motion->offset.w;
    motion->normal.w += 1.0f;
    if (motion->normal.w > 10.0f) {
        if (motion->direction.w == 1.0f) {
            motion->normal = motion->contact;
            motion->direction.w = 2.0f;
            motion->normal.w = 1.0f;
        } else if (motion->direction.w == 2.0f) {
            motion->normal.x = position->x + motion->offset.x * -5.0f;
            motion->normal.y = position->y;
            motion->normal.z = position->z + motion->offset.z * -5.0f;
            motion->direction.w = 3.0f;
            motion->normal.w = 6.0f;
            actor->avoidWord = (actor->avoidWord & ~0xFFF) | ((actor->avoidWord & 0xFFF) + 1);
        } else if (motion->direction.w == 3.0f) {
            motion->normal.w = 1.0f;
            actor->avoidWord |= 0x200000;
        }
    }
}

/*
 * Finds the nearest contact agent or obstacle of a path agent within its radius, writes the avoidance block (normal,
 * direction, offset, contact point) and the contact triangle slot, then applies the flag transitions and calls the
 * sidestep search pathAgentSidestepStep for a contact.
 */
void x3_pathAgentAvoid(PathAgent *node) {
    s32 contactFound = 0;
    s32 bestSegment = -1;
    s32 bestChannel = -1;
    s32 index;
    f32 bestScore;
    f32 bestDot;
    f32 pointDistSq = 0.0f;
    u32 flags;
    PathAgent *segment;
    ObstacleEntry *channel;
    PathContact *output = node->avoidBlock;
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
    flags = node->avoidWord;
    if (flags & 0x100000) {
        return;
    }
    if (flags & 0x40000) {
        contactFound = 1;
    } else {
        bestDot = 0.0f;
        for (index = 0; index < PATH_AGENT_COUNT; index++) {
            f32 deltaX;
            f32 planarDistSq;

            segment = &gPathAgentTable[index];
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
                absYDelta = ZGS_DOUBLE(0.0 - absYDelta);
            }
            heightDist = ZGS_DOUBLE_TO_FLOAT(absYDelta);
            deltaZ = other->z - from->z;
            planarDistSq = deltaX * deltaX + deltaZ * deltaZ;
            if (OWNER_HEIGHT(node->owner) + OWNER_HEIGHT(segment->owner) < heightDist) {
                continue;
            }
            if (!(planarDistSq < 64.0f)) {
                continue;
            }
            headingDot = node->heading.x * segment->heading.x + node->heading.z * segment->heading.z;
            if (bestDot < headingDot) {
                continue;
            }
            radiusSq = (node->radius + segment->radius) * (node->radius + segment->radius);
            flags = node->avoidWord;
            if (flags & 0x20000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&output->target, from, other, &scratch);
                if (pointDistSq < radiusSq) {
                    node->avoidWord = (u16)node->avoidWord;
                    flags = node->avoidWord;
                } else {
                    flags = node->avoidWord;
                }
                from = node->fromPoint;
            }
            if (flags & 0x10000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&output->target, from, segment->fromPoint, &scratch);
            } else if (node->pointsAhead != 0) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&node->pathPoints[node->nextWaypoint], from,
                                                               segment->fromPoint, &scratch);
            } else {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(node->toPoint, from, segment->fromPoint, &scratch);
            }
            if (!(pointDistSq < radiusSq)) {
                continue;
            }
            flags = node->avoidWord;
            if (!(flags & 0x30000) && planarDistSq < bestScore) {
                bestSegment = index;
                bestScore = planarDistSq;
                output->normal.x = deltaX;
                output->normal.z = deltaZ;
                output->normal.y = 0.0f;
                if (pointDistSq == bestDot) {
                    output->direction.x = -deltaZ;
                    output->direction.z = deltaX;
                } else {
                    output->direction.x = scratch.x;
                    output->direction.z = scratch.z;
                }
            }
            contactFound = 1;
        }
        for (index = 0; (u32)index < (u32)sPathCollision.obstacleCount; index++) {
            f32 deltaX;
            f32 planarDistSq;

            channel = &gObstacleTable[index];
            if (!(channel->active & 0x1000)) {
                continue;
            }
            if (node->toPoint == channel->positionRef) {
                continue;
            }
            other = channel->positionRef;
            from = node->fromPoint;
            deltaX = other->x - from->x;
            deltaZ = other->z - from->z;
            planarDistSq = deltaX * deltaX + deltaZ * deltaZ;
            if (!(planarDistSq < 64.0f)) {
                continue;
            }
            radiusSq = (node->radius + channel->position.w) * (node->radius + channel->position.w);
            flags = node->avoidWord;
            if (flags & 0x20000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&output->target, from, other, &scratch);
                if (pointDistSq < radiusSq) {
                    node->avoidWord = (u16)node->avoidWord;
                    flags = node->avoidWord;
                    from = node->fromPoint;
                } else {
                    flags = node->avoidWord;
                    from = node->fromPoint;
                }
            }
            if (flags & 0x10000) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&output->target, from, channel->positionRef, &scratch);
            } else if (node->pointsAhead != 0) {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(&node->pathPoints[node->nextWaypoint], from,
                                                               channel->positionRef, &scratch);
            } else {
                pointDistSq = x3_segmentPointDistanceSquaredXZ(node->toPoint, from, channel->positionRef, &scratch);
            }
            if (!(pointDistSq < radiusSq)) {
                continue;
            }
            flags = node->avoidWord;
            if (!(flags & 0x30000) && planarDistSq < bestScore) {
                bestChannel = index;
                bestScore = planarDistSq;
                output->normal.x = deltaX;
                output->normal.z = deltaZ;
                output->normal.y = 0.0f;
                if (pointDistSq == output->normal.y) {
                    output->direction.x = -deltaZ;
                    output->direction.z = deltaX;
                } else {
                    output->direction.x = scratch.x;
                    output->direction.z = scratch.z;
                }
            }
            contactFound = 1;
        }
        if (bestChannel != -1) {
            ObstacleEntry *best = &gObstacleTable[bestChannel];

            output->contact = *best->positionRef;
            /* The original stored 30000 here for an obstacle that has a triangle and the triangle's number from the
             * start of the table for one that has none. The number of a missing triangle depended on where the console
             * had loaded the mesh, so 30000 (no triangle) is stored for both. */
            node->detourTriangles[1] = 30000;
            output->direction.y = 0.0f;
            x3_MMathNormalizeVector2(&scratch, &output->direction);
            output->direction.x = scratch.x;
            output->direction.z = scratch.z;
            output->direction.w = 1.0f;
            x3_xglVectorScaleXYZ(&scratch, &scratch, node->radius * 1.2f);
            output->offset.x = scratch.x;
            output->offset.z = scratch.z;
            output->offset.w = node->sideSign;
            node->sideSign = -node->sideSign;
            x3_MMathNormalizeVector2(&output->normal, &output->normal);
            output->normal.x = best->positionRef->x;
            output->normal.y = best->positionRef->y;
            output->normal.z = best->positionRef->z;
            output->normal.w = 6.0f;
        } else if (bestSegment != -1) {
            PathAgent *best = &gPathAgentTable[bestSegment];

            output->contact = *best->fromPoint;
            if (best->walkerTriangle != 0) {
                node->detourTriangles[1] = (s16)(best->walkerTriangle - sPathCollision.object.block->records);
            } else {
                /* B23: an agent without a triangle gave a number from a null pointer, 30000 (no triangle) is stored */
                X3_ORIGINAL_DEFECT(B23, "path agent contact without a triangle");
                node->detourTriangles[1] = 30000;
            }
            output->direction.y = 0.0f;
            x3_MMathNormalizeVector2(&scratch, &output->direction);
            output->direction.x = scratch.x;
            output->direction.z = scratch.z;
            output->direction.w = 1.0f;
            x3_xglVectorScaleXYZ(&scratch, &scratch, node->radius * 1.2f);
            output->offset.x = scratch.x;
            output->offset.z = scratch.z;
            output->offset.w = node->sideSign;
            node->sideSign = -node->sideSign;
            x3_MMathNormalizeVector2(&output->normal, &output->normal);
            output->normal.x = best->fromPoint->x;
            output->normal.y = best->fromPoint->y;
            output->normal.z = best->fromPoint->z;
            output->normal.w = 6.0f;
        }
        flags = node->avoidWord;
    }
    if (contactFound) {
        if (!(flags & 0x20000)) {
            x3_pathAgentSidestepStep(node);
            flags = node->avoidWord;
        }
    } else if (flags & 0x10000) {
        node->avoidWord = flags | 0x80000;
        flags = node->avoidWord;
    } else if (flags & 0x20000) {
        node->avoidWord = flags & 0xF000;
        flags = node->avoidWord;
    }
    phaseBits = flags & 0xFFF;
    if (flags & 0xFFFF0000) {
        if (phaseBits >= 2) {
            node->avoidWord = (flags | 0x100000) & 0xFFFFF000;
            flags = node->avoidWord;
        }
    } else {
        node->avoidWord = flags & 0xF000;
        flags = node->avoidWord;
    }
    if (flags & 0x200000) {
        node->avoidWord = flags & 0xFFFF;
    }
}

/*
 * Per-tick steering update of an agent: computes the unit direction in steerOutput.direction from the from, target and
 * pathPoints vectors (VU0 sub, then normalize), zeroes the stored heading when avoidWord bit 4 is set, and blends it
 * into the heading when the motion flag 0x4000 asks for a blended step.
 */
void x3_pathAgentSteer(PathAgent *actor) {
    f32 dotProduct;
    f32 scratchLengthSquared;
    f32 zeroDot;
    f32 scale;
    f32 zeroAtStop;
    f32 zeroScratch;
    Vector4 *toVector;
    s32 motionFlagSet;
    Vector4 *pose = &actor->heading;
    DoublewordAlignedVector4 *scratchVector = &actor->steerOutput.direction;

    actor->steerFrames = actor->steerFrames + 1;
    if (actor->steerFrames >= 1000) {
        actor->steerFrames = 1000;
        actor->steerOutput.flags |= 0x1000;
    }
    if (actor->avoidWord & 4) {
        zeroAtStop = 0.0f;
        pose->z = zeroAtStop;
        pose->y = zeroAtStop;
        pose->x = zeroAtStop;
        *scratchVector = *(DoublewordAlignedVector4 *)pose;
        return;
    }
    if (actor->avoidWord & 0x20000) {
        Vu0SubVectorXYZ12(scratchVector, &actor->avoidBlock->target, actor->fromPoint);
        x3_MMathNormalizeVector2(scratchVector, scratchVector);
        actor->steerOutput.selected = &actor->avoidBlock->target;
        actor->agentBits &= 0xFFFBFFFF;
    } else if (actor->pointsAhead == 0) {
        toVector = actor->toPoint;
        Vu0SubVectorXYZ12(scratchVector, toVector, actor->fromPoint);
        actor->steerOutput.selected = toVector;
        scratchLengthSquared = scratchVector->x * scratchVector->x + scratchVector->z * scratchVector->z;
        actor->steerFrames = 0;
        if (actor->agentBits & 0x40000) {
            dotProduct = scratchVector->x * pose->x + scratchVector->z * pose->z;
            zeroDot = 0.0f;
            if (dotProduct < zeroDot) {
                pose->z = zeroDot;
                actor->steerOutput.flags |= 0x2000;
                pose->y = zeroDot;
                pose->x = zeroDot;
            }
        } else {
            actor->agentBits |= 0x40000;
        }
        if (scratchLengthSquared < actor->radiusSquared) {
            zeroScratch = 0.0f;
            scratchVector->w = zeroScratch;
            scratchVector->z = zeroScratch;
            scratchVector->y = zeroScratch;
            scratchVector->x = zeroScratch;
            *(DoublewordAlignedVector4 *)pose = *scratchVector;
            actor->steerOutput.flags |= 0x200;
            return;
        }
        x3_MMathNormalizeVector2(scratchVector, scratchVector);
    } else {
        Vu0SubVectorXYZ12(scratchVector, &actor->pathPoints[actor->nextWaypoint], actor->fromPoint);
        x3_MMathNormalizeVector2(scratchVector, scratchVector);
        actor->steerOutput.selected = &actor->pathPoints[actor->nextWaypoint];
        actor->agentBits &= 0xFFFBFFFF;
    }
    motionFlagSet = actor->agentBits & 0x4000;
    /* The original had one copy of this blend for each sign of avoidWord, the two are the same. */
    if (motionFlagSet != 0) {
        scale = actor->scale;
        Vu0SubVectorXYZ12(scratchVector, scratchVector, pose);
        x3_xglVectorScaleAddXYZ(pose, scratchVector, pose, scale);
        x3_MMathNormalizeVector2(pose, pose);
        *scratchVector = *(DoublewordAlignedVector4 *)pose;
        return;
    }
    *(DoublewordAlignedVector4 *)pose = *scratchVector;
}

/* Clears the path agent table and the obstacle table and initialises the path collision object for the given number of
 * obstacles. */
static void pathSystemReset(s32 obstacleCount) {
    s32 i;

    for (i = PATH_AGENT_COUNT - 1; i >= 0; i--) {
        gPathAgentTable[i].agentBits = 0;
    }
    for (i = obstacleCount - 1; i >= 0; i--) {
        gObstacleTable[i].active = 0;
    }
    sPathCollision.searchCounter = -1;
    sPathCollision.agentCount = PATH_AGENT_COUNT;
    sPathCollision.obstacleCount = obstacleCount;
    x3_mapCollisionObjectInit(&sPathCollision.object);
    sPathCollision.object.bits = 0x4000;
}

/* Clears the path agent table (32 agents) and the obstacle table (32 entries), then initialises the path collision
 * object for 32 obstacles. */
void x3_pathAgentSystemInit(void) {
    pathSystemReset(32);
}

/*
 * Buffer variant of pathAgentSystemInit: 32 path agents, 128 obstacle entries, and
 * the path collision object for 128 obstacles. Returns the end of the area the tables take in the caller's buffer.
 */
ObstacleEntry *x3_pathAgentSystemInitBuffer(u8 *auxBuffer) {
    pathSystemReset(PATH_OBSTACLE_LIMIT);
    return (ObstacleEntry *)(auxBuffer + PATH_BUFFER_AGENT_BYTES + PATH_OBSTACLE_LIMIT * PATH_BUFFER_OBSTACLE_BYTES);
}

/*
 * Allocates the first free path agent (agentBits == 0), links it to the path buffer linkedSegment and sets the path,
 * avoidance and detour pointers from anchorIndex. The buffer holds the way points (16 bytes each, anchorIndex of
 * them), then the triangle numbers of the way points, and the contact triangles in the bytes 20 before the end of
 * 18 bytes per point. Returns the slot, or -1.
 */
s32 x3_pathAgentAllocate(void *linkedSegment, s32 anchorIndex) {
    s32 i;
    PathAgent *segment;

    for (i = 0; i < PATH_AGENT_COUNT; i++) {
        segment = &gPathAgentTable[i];
        if (segment->agentBits == 0) {
            if (linkedSegment == 0) {
                segment->pathPoints = 0;
                segment->keyIndices = 0;
                segment->avoidBlock = 0;
                segment->detourTriangles = 0;
            } else {
                segment->pathPoints = linkedSegment;
                segment->avoidBlock = (PathContact *)((u8 *)linkedSegment + anchorIndex * 16 - 160);
                segment->keyIndices = (unsigned short *)((u8 *)linkedSegment + anchorIndex * 16);
                segment->detourTriangles =
                    (short *)((u8 *)linkedSegment + (anchorIndex << 4) + (anchorIndex << 1) - 20);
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
    PathAgent *segment = &gPathAgentTable[pointSegmentIndex];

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
    segment->steerOutput.flags = 0;
    segment->scale = 0.5f;
}

/* Zeroes the agentBits of a path agent. */
void x3_pathAgentRelease(s32 pointSegmentIndex) {
    gPathAgentTable[pointSegmentIndex].agentBits = 0;
}

/* One tick of the path agent table: syncs the owner state of the obstacles, then advances each live agent (replan,
 * shortcut tick, flags) and runs the avoidance pathAgentAvoid, the steering and the waypoint step on the live list. */
void x3_pathAgentsTick(void) {
    s16 liveList[PATH_AGENT_COUNT];
    s16 liveCount;
    s32 i;

    if (x3_pathScratchSetup() == 0) {
        return;
    }
    for (i = 0; i < (u32)sPathCollision.obstacleCount; i++) {
        x3_obstacleSync(&gObstacleTable[i]);
    }
    for (i = 0, liveCount = 0; i < PATH_AGENT_COUNT; i++) {
        PathAgent *segment = &gPathAgentTable[i];

        if (!(segment->agentBits & 2)) {
            continue;
        }
        if (!(segment->agentBits & 1)) {
            continue;
        }
        x3_pathAgentGoalUpdate(segment);
        if (segment->walkerTriangle == 0 || segment->goalTriangle == 0) {
            continue;
        }
        if (segment->agentBits & 0x20000) {
            if (sPathCollision.searchCounter >= i) {
                x3_pathAgentReplan(segment);
                sPathCollision.searchCounter += 32;
            } else {
                segment->steerOutput.flags |= 0x4000;
                continue;
            }
        } else {
            if (segment->agentBits & PATH_AGENT_VALIDITY_CHECK) {
                x3_pathAgentValidityCheck(segment);
            }
            if (segment->agentBits & 0x100000) {
                x3_pathAgentShortcutTick(segment);
            }
        }
        x3_pathAgentDetourCheck(segment);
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
        x3_pathAgentSteer(segment);
        x3_pathAgentWaypointStep(segment);
    }
}

/*
 * Fills path agent index from owner. The high nibble of kind selects how the
 * goal is read from linkArg: 0x10 a point copied to the origin, 0x20 an optional owner, 0x30 a
 * point pair, 0x40 a linked agent index, 0x50 an obstacle entry.
 */
void x3_pathAgentSetGoal(s32 index, XenoActor *owner, void *linkArg, u32 kind, f32 radius) {
    PathAgent *agent = &gPathAgentTable[index];
    PathAgent *linked;
    XenoActor *otherOwner;
    ObstacleEntry *channel;
    f32 zero;

    if ((kind & 0xF0) == 0x10) {
        agent->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        agent->fromPoint = &owner->position;
        agent->owner = owner;
        agent->radius = OWNER_BOUND(owner);
        x3_UnduCheck(linkArg, 0, &sPathCollision.object);
        agent->goalTriangle = sPathCollision.object.record;
        agent->origin = *(Vector4 *)linkArg;
        agent->radiusSquared = radius * radius;
        agent->toPoint = &agent->origin;
        agent->walkerTriangle = OWNER_RECORD(owner);
    } else if ((kind & 0xF0) == 0x20) {
        agent->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        agent->fromPoint = &owner->position;
        agent->walkerTriangle = OWNER_RECORD(owner);
        agent->radius = OWNER_BOUND(owner);
        agent->owner = owner;
        otherOwner = linkArg;
        if (otherOwner != 0) {
            agent->link.actor = otherOwner;
            agent->toPoint = &otherOwner->position;
            agent->goalTriangle = OWNER_RECORD(otherOwner);
        } else {
            agent->link.actor = 0;
        }
        agent->radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x40) {
        linked = &gPathAgentTable[*(s32 *)linkArg];
        agent->fromPoint = &owner->position;
        agent->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        agent->walkerTriangle = OWNER_RECORD(owner);
        agent->radius = OWNER_BOUND(owner);
        agent->toPoint = linked->fromPoint;
        agent->goalTriangle = linked->walkerTriangle;
        agent->owner = owner;
        agent->link.agent = linked;
        agent->radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x30) {
        PathGoalPair *pair = linkArg;

        agent->fromPoint = &owner->position;
        agent->owner = owner;
        agent->toPoint = pair->point;
        agent->goalTriangle = pair->triangle;
        agent->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        agent->radius = OWNER_BOUND(owner);
        agent->walkerTriangle = OWNER_RECORD(owner);
        agent->radiusSquared = radius * radius;
    } else if ((kind & 0xF0) == 0x50) {
        channel = &gObstacleTable[*(s32 *)linkArg];
        agent->fromPoint = &owner->position;
        agent->rangeSquared = OWNER_BOUND(owner) * OWNER_BOUND(owner);
        agent->goalTriangle = channel->record;
        agent->radius = OWNER_BOUND(owner);
        agent->toPoint = channel->positionRef;
        agent->walkerTriangle = OWNER_RECORD(owner);
        agent->owner = owner;
        agent->link.obstacle = channel;
        agent->radiusSquared = radius * radius;
    }
    agent->sideSign = 1;
    agent->agentBits = kind | 0x20002;
    agent->steerOutput.flags = 0x4000;
    zero = 0.0f;
    agent->nextWaypoint = 0;
    agent->lastWaypoint = 0;
    agent->pointsAhead = 0;
    agent->avoidWord = 0;
    agent->steerFrames = 0;
    agent->framesSinceSearch = 0;
    agent->forwardCheckIndex = 0;
    agent->backwardCheckIndex = 0;
    agent->heading.z = zero;
    agent->heading.w = zero;
    agent->heading.y = zero;
    agent->heading.x = zero;
    agent->steerOutput.direction.z = zero;
    agent->steerOutput.direction.y = zero;
    agent->steerOutput.direction.x = zero;
    agent->scale = 0.5f;
}

f32 x3_xglPointLength(const Vector4 *from, const Vector4 *to);

/*
 * Length of a path agent when its low agentBits are 3: the sum of the ring
 * edges (pointsAhead set) plus the two end links, or the from-to distance. 0 otherwise.
 */
f32 x3_pathAgentRemainingLength(s32 pointSegmentIndex) {
    PathAgent *pointSegment;
    f32 lengthSum;
    s32 ringCount;
    s32 pointIndex;
    s32 k;

    lengthSum = 0.0f;
    pointSegment = &gPathAgentTable[pointSegmentIndex];
    if ((pointSegment->agentBits & 3) == 3) {
        if (pointSegment->pointsAhead != 0) {
            if (pointSegment->lastWaypoint >= pointSegment->nextWaypoint) {
                ringCount = pointSegment->lastWaypoint - pointSegment->nextWaypoint + 1;
            } else {
                ringCount =
                    pointSegment->pointCapacityLess20 - pointSegment->nextWaypoint + pointSegment->lastWaypoint + 1;
            }
            pointIndex = pointSegment->nextWaypoint;
            for (k = 0; k < ringCount - 1; k++, pointIndex++) {
                lengthSum +=
                    x3_xglPointLength(&pointSegment->pathPoints[pointIndex], &pointSegment->pathPoints[pointIndex + 1]);
            }
            lengthSum +=
                x3_xglPointLength(pointSegment->fromPoint, &pointSegment->pathPoints[pointSegment->nextWaypoint]);
            lengthSum +=
                x3_xglPointLength(pointSegment->toPoint, &pointSegment->pathPoints[pointSegment->lastWaypoint]);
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
    if ((pointSegment->agentBits & 3) == 3) {
        pointDistance = x3_xglPointLength(pointSegment->fromPoint, pointSegment->toPoint);

        linkLength = pointDistance;
    }
    return linkLength;
}

/* Claims the first free entry of the obstacle table (count sPathCollision.obstacleCount) for a source with flags kind
 * 0x60 or 0x70 and fills it from the source. Returns the obstacle index, or -1 when every entry is in use. */
s32 x3_obstacleClaim(void *source, s32 flags) {
    unsigned int i;
    ObstacleEntry *entry;
    f32 squared;

    i = 0;
    if (sPathCollision.obstacleCount != 0) {
        entry = gObstacleTable;
        do {
            if (entry->active == 0) {
                if ((flags & 0xF0) == 0x70) {
                    if (flags & 0x100) {
                        PathObstacleLink *link = source;

                        entry->active = flags;
                        entry->positionRef = link->positionRef;
                        entry->directionRef = link->directionRef;
                        entry->direction = *link->target;
                        entry->record = link->value;
                        squared = link->target->x * link->target->x + link->target->z * link->target->z;
                        entry->direction.w = squared;
                        entry->position.w = zgs_console_sqrt(squared);
                    } else {
                        PathObstacleVectors *vectors = source;

                        entry->active = flags;
                        x3_UnduCheck(&vectors->position, 0, &sPathCollision.object);
                        entry->position = vectors->position;
                        entry->direction = vectors->direction;
                        squared =
                            vectors->direction.x * vectors->direction.x + vectors->direction.z * vectors->direction.z;
                        entry->direction.w = squared;
                        entry->position.w = zgs_console_sqrt(squared);
                        entry->record = sPathCollision.object.record;
                        entry->directionRef = &entry->direction;
                        entry->positionRef = &entry->position;
                    }
                } else if ((flags & 0xF0) == 0x60) {
                    if (flags & 0x100) {
                        PathObstacleLink *link = source;

                        entry->active = flags;
                        entry->positionRef = link->positionRef;
                        entry->directionRef = link->directionRef;
                        entry->record = link->value;
                        entry->direction.w = link->target->w * link->target->w;
                        entry->position.w = link->target->w;
                    } else if (flags & 0x200) {
                        XenoActor *actor = source;

                        entry->active = flags;
                        entry->record = OWNER_RECORD(actor);
                        entry->positionRef = &actor->position;
                        entry->direction.w = OWNER_BOUND(actor) * OWNER_BOUND(actor);
                        entry->directionRef = &actor->rotation;
                        entry->position.w = OWNER_BOUND(actor);
                        entry->owner = actor;
                    } else {
                        Vector4 *position = source;

                        x3_UnduCheck(position, 0, &sPathCollision.object);
                        entry->active = flags;
                        entry->record = sPathCollision.object.record;
                        entry->position = *position;
                        entry->direction.w = position->w * position->w;
                        entry->positionRef = &entry->position;
                    }
                }
                return i;
            }
            i++;
            entry++;
        } while (i < (u32)sPathCollision.obstacleCount);
    }
    return -1;
}

/* Clears the active flag of obstacle channelIndex. */
void x3_obstacleRelease(s32 channelIndex) {
    gObstacleTable[channelIndex].active = 0;
}

/* Returns the steering output of a path agent. */
PathSteerOutput *x3_pathAgentSteerOutput(s32 pointSegmentIndex) {
    return &gPathAgentTable[pointSegmentIndex].steerOutput;
}

/*
 * Queues a pending vector on a path agent whose kind (agentBits & 0xF0) is
 * 0x20, 0x30, 0x40 or 0x50: copies source to the origin (the pending vector), saves toPoint into
 * pendingToPoint and sets the pending bits 0x20C00.
 */
void x3_pathAgentQueueOffset(s32 pointSegmentIndex, Vector4 *newVector) {
    PathAgent *segment = &gPathAgentTable[pointSegmentIndex];
    s32 kind = segment->agentBits & 0xF0;

    if (kind == 0x20 || kind == 0x40 || kind == 0x30 || kind == 0x50) {
        segment->origin = *newVector;
        segment->pendingToPoint = segment->toPoint;
        segment->agentBits |= 0x20C00;
        segment->toPoint = &segment->point;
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
    PathAgent *segment = &gPathAgentTable[pointSegmentIndex];
    u32 agentBits = segment->agentBits;

    if (agentBits & 0x400) {
        Vector4 *committedTo = segment->pendingToPoint;

        segment->agentBits = agentBits & ~0xC00;
        segment->toPoint = committedTo;
    }
}

/* Copies source into the pending vector when the pending bit 0x400 is set. */
void x3_pathAgentStoreOffset(s32 pointSegmentIndex, Vector4 *newVector) {
    PathAgent *segment = &gPathAgentTable[pointSegmentIndex];

    if (segment->agentBits & 0x400) {
        segment->origin = *newVector;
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
    PathAgent *segment = &gPathAgentTable[pointSegmentIndex];

    if ((segment->agentBits & 3) == 3) {
        segment->agentBits |= 0x20000;
    }
}

/* Stores scale on the path agent when its low agentBits are 3. */
void x3_pathAgentSetScale(s32 pointSegmentIndex, f32 scale) {
    if ((gPathAgentTable[pointSegmentIndex].agentBits & 3) == 3) {
        gPathAgentTable[pointSegmentIndex].scale = scale;
    }
}

/* Returns the path buffer (the way points) of a path agent. */
Vector4 *x3_pointSegmentGetLinkedSegment(s32 pointSegmentIndex) {
    return gPathAgentTable[pointSegmentIndex].pathPoints;
}
