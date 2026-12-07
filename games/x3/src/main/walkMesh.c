#include "common.h"
#include "shared.h"
#include "vu0_macro.h"
#include "main/undulate.h"
#include "x3_original_defect.h"

#include "main/xgl_2.h"
#include "main/walkMesh.h"
/* Turns currentAngle toward the heading of (deltaX, deltaY) by at most maxStep, the short way round the circle.
   Returns the heading itself when one step reaches it. Returns currentAngle unchanged when the delta is zero. */
float x3_angleTurnTowardHeading(float deltaY, float deltaX, float currentAngle, float maxStep) {
    float headingTarget;
    float fromWrapped;
    float toWrapped;
    float newAngle;

    newAngle = currentAngle;
    if (deltaY != 0.0f || deltaX != 0.0f) {
        headingTarget = atan2f(deltaY, deltaX);
        fromWrapped = headingTarget;
        toWrapped = currentAngle;
        if (headingTarget < 0.0f) {
            fromWrapped = headingTarget + 3.1415927f + 3.1415927f;
        }
        if (currentAngle < 0.0f) {
            toWrapped = currentAngle + 3.1415927f + 3.1415927f;
        }
        if (__builtin_fabsf(fromWrapped - toWrapped) < 3.1415927f) {
            if (toWrapped - fromWrapped < 0.0f) {
                toWrapped = toWrapped + maxStep;
                newAngle = currentAngle + maxStep;
                if (fromWrapped < toWrapped) {
                    newAngle = headingTarget;
                }
            } else {
                toWrapped = toWrapped - maxStep;
                newAngle = currentAngle - maxStep;
                if (toWrapped < fromWrapped) {
                    newAngle = headingTarget;
                }
            }
        } else if (toWrapped - fromWrapped < 0.0f) {
            newAngle = currentAngle - maxStep;
            toWrapped = toWrapped - maxStep;
            if (toWrapped < 0.0f) {
                toWrapped = toWrapped + 6.2831855f;
                if (toWrapped < fromWrapped) {
                    newAngle = headingTarget;
                }
            }
        } else {
            newAngle = currentAngle + maxStep;
            toWrapped = toWrapped + maxStep;
            if (6.2831855f < toWrapped) {
                toWrapped = toWrapped - 6.2831855f;
                if (fromWrapped < toWrapped) {
                    newAngle = headingTarget;
                }
            }
        }
    }
    return newAngle;
}

/* Moves fromAngle toward toAngle by at most maxStep, the short way round the circle, and returns the new angle. */
float x3_angleStepTowardTarget(float fromAngle, float toAngle, float maxStep) {
    float fromWrapped;
    float toWrapped;

    if (fromAngle == toAngle) {
        return toAngle;
    }
    fromWrapped = fromAngle;
    toWrapped = toAngle;
    if (fromAngle < 0.0f) {
        fromWrapped = fromAngle + 3.1415927f + 3.1415927f;
    }
    if (toAngle < 0.0f) {
        toWrapped = toAngle + 3.1415927f + 3.1415927f;
    }
    if (__builtin_fabsf(fromWrapped - toWrapped) < 3.1415927f) {
        if (toWrapped - fromWrapped < 0.0f) {
            toWrapped = toWrapped + maxStep;
            toAngle = toAngle + maxStep;
            if (fromWrapped < toWrapped) {
                toAngle = fromAngle;
            }
        } else {
            toWrapped = toWrapped - maxStep;
            toAngle = toAngle - maxStep;
            if (toWrapped < fromWrapped) {
                toAngle = fromAngle;
            }
        }
    } else if (toWrapped - fromWrapped < 0.0f) {
        toAngle = toAngle - maxStep;
        toWrapped = toWrapped - maxStep;
        if (toWrapped < 0.0f) {
            toWrapped = toWrapped + 6.2831855f;
            if (toWrapped < fromWrapped) {
                toAngle = fromAngle;
            }
        }
    } else {
        toAngle = toAngle + maxStep;
        toWrapped = toWrapped + maxStep;
        if (6.2831855f < toWrapped) {
            toWrapped = toWrapped - 6.2831855f;
            if (fromWrapped < toWrapped) {
                toAngle = fromAngle;
            }
        }
    }
    return toAngle;
}

float x3_xglSin(float angle);
float x3_xglCos(float angle);

/* Writes src moved by radius in XZ along a random direction (whole degrees from xglSRand) into dst. */
void x3_vectorRandomOffsetXZ(Vector4 *dst, const Vector4 *src, float radius) {
    float angle;

    angle = (float)(int)(x3_xglSRand() % 360) * 3.1415927f / 180.0f;
    *dst = *src;
    dst->x += radius * x3_xglSin(angle);
    dst->z += radius * x3_xglCos(angle);
}

/* The mesh of a walk is a map mesh (MapRecordGroup): the triangles are its records and the vertices its vertex array. */
Vector4 *x3_MMathNormalizeVector2(Vector4 *destination, const Vector4 *source);
s32 x3_isOutsideRadiusXZ(const Vector4 *target, const Vector4 *origin, f32 radius);
void x3_xglVectorScale(Vector4 *destination, const Vector4 *source, float scale);

/* Picks a random triangle of list, sums its three vertices and scales the sum by 0.33333f (its centroid), and writes it
   to dst when it is not outside the radius of origin. Tries each triangle once and writes nothing when every try
   is outside. */
void x3_walkMeshRandomCentroid(Vector4 *dst, const Vector4 *origin, MapRecordGroup *list, float radius) {
    AlignedVector4 scaled;
    MapRecord *triangle;
    Vector4 *vertexTable;
    int triangleIndex;
    int tryCount;
    int isOutside;

    if (list != 0) {
        if (list->recordCount == 0) {
            /* B17: a triangle list with no triangles made the random pick divide by zero */
            X3_ORIGINAL_DEFECT(B17, "empty triangle list in the random centroid pick");
            return;
        }
        tryCount = 0;
        triangleIndex = (u16)(x3_xglSRand() % list->recordCount);
        do {
            triangle = list->records + triangleIndex;
            vertexTable = list->vertices;
            scaled = *(const AlignedVector4 *)(vertexTable + triangle->vertexIndex[0]);
            Vu0SefAddVectorXYZ(&scaled, &scaled, vertexTable + triangle->vertexIndex[1]);
            Vu0SefAddVectorXYZ(&scaled, &scaled, vertexTable + triangle->vertexIndex[2]);
            triangleIndex = triangleIndex + 1;
            x3_xglVectorScale(&scaled, &scaled, 0.33333f);
            tryCount += 1;
            isOutside = x3_isOutsideRadiusXZ(&scaled, origin, radius);
            if (isOutside == 0) {
                *dst = scaled;
                return;
            }
            triangleIndex = triangleIndex % list->recordCount;
        } while (tryCount < list->recordCount);
    }
}

s32 x3_segmentsCrossXZ(Vector4 *start, Vector4 *end, Vector4 *otherStart, Vector4 *otherEnd);

/* The visited bits and the queue of the walk-mesh searches. The original kept them on the scratchpad. A mesh has at
 * most 65535 triangles, so these sizes hold any mesh. The two searches never run inside each other. */
#define WALK_MESH_LIMIT 0x10000
static u32 walkMeshVisited[(WALK_MESH_LIMIT >> 5) + 1];
static s16 walkMeshQueue[WALK_MESH_LIMIT];
static s8 walkMeshEnteredFrom[WALK_MESH_LIMIT];

/* Walks the walk mesh from the triangle *cursor toward the triangle of walker across the edges that the XZ segment
 * segmentFrom->segmentTo crosses. Returns 1 when the walk reaches walker->record, 0 when a crossed edge is a
 * border (neighbour -1). */
int x3_walkMeshSegmentClear(Vector4 *segmentFrom, Vector4 *segmentTo, MapCollisionObject *walker, MapRecord **cursor) {
    MapRecordGroup *mesh;
    MapRecord *triangles;
    MapRecord *triangle;
    Vector4 *vertices;
    u32 *visited;
    u32 startIndex;
    u32 curIndex;
    u32 words;
    u32 visitedBit;
    int prevIndex;
    Vector4 *vertexA;
    Vector4 *vertexB;
    int edge;
    s16 nextIndex;
    u32 *visitedWord;
    u16 savedField;

    if (*cursor == 0) {
        return 0;
    }
    if (walker->record == 0) {
        savedField = walker->bits;
        walker->bits = 0;
        x3_UnduCheck(segmentFrom, 0, walker);
        walker->bits = savedField;
        if (walker->record == 0) {
            return 0;
        }
    }
    if (walker->record == *cursor) {
        return 1;
    }
    prevIndex = -2;
    mesh = walker->block;
    triangles = mesh->records;
    triangle = *cursor;
    /* A record of another mesh gives an index far outside the mesh, which the range test below rejects. */
    if (triangle < triangles || walker->record < triangles) {
        return 0;
    }
    curIndex = (u32)(triangle - triangles);
    startIndex = (u32)(walker->record - triangles);
    words = (mesh->recordCount >> 5) + 1;
    vertices = mesh->vertices;
    if (mesh->recordCount < curIndex || mesh->recordCount < startIndex) {
        return 0;
    }
    visited = walkMeshVisited;
    memset(visited, 0, words * 4);
    visited[curIndex >> 5] |= 1u << (curIndex & 31);
    for (;;) {
        for (edge = 0; edge < 3; edge++) {
            if (prevIndex == triangle->neighbour[edge]) {
                continue;
            }
            if (edge == 0) {
                vertexA = &vertices[triangle->vertexIndex[0]];
                vertexB = &vertices[triangle->vertexIndex[1]];
            } else if (edge == 1) {
                vertexA = &vertices[triangle->vertexIndex[1]];
                vertexB = &vertices[triangle->vertexIndex[2]];
            } else {
                vertexA = &vertices[triangle->vertexIndex[0]];
                vertexB = &vertices[triangle->vertexIndex[2]];
            }
            if (x3_segmentsCrossXZ(segmentFrom, segmentTo, vertexA, vertexB) == 0) {
                continue;
            }
            nextIndex = triangle->neighbour[edge];
            if (nextIndex == -1) {
                return 0;
            }
            if (nextIndex == (int)startIndex) {
                return 1;
            }
            visitedWord = &visited[nextIndex >> 5];
            visitedBit = 1 << ((u16)triangle->neighbour[edge] & 31);
            if (*visitedWord & visitedBit) {
                continue;
            }
            prevIndex = curIndex;
            curIndex = nextIndex;
            *visitedWord |= visitedBit;
            triangle = triangles + nextIndex;
            edge = 100;
            break;
        }
        if (edge != 100) {
            return 1;
        }
    }
}

/* Breadth-first search of the walk mesh from the triangle of walker for a border triangle whose centroid lies
 * beyond radius from segmentFrom in the segmentFrom->segmentTo direction. Stores it in *centroidOut and returns 1, else
 * 0. */
int x3_walkMeshFindHidingCentroid(Vector4 *centroidOut, Vector4 *segmentFrom, Vector4 *segmentTo,
                                  MapCollisionObject *walker, float radius) {
    Vector4 segmentDir;
    Vector4 toCentroid;
    AlignedVector4 centroid;
    s16 *neighbours;
    Vector4 *toCentroidPtr;
    Vector4 *centroidPtr;
    MapRecordGroup *mesh;
    MapRecord *triangles;
    MapRecord *triangle;
    Vector4 *vertices;
    s16 *queue;
    s8 *enteredFrom;
    u32 *visited;
    u32 startIndex;
    u32 words;
    int levelHead;
    int levelTail;
    int nextTail;
    int i;
    int edge;
    int neighbourSlotIndex;
    s16 *neighbourSlot;
    int nextIndex;
    u32 visitedBit;
    Vector4 *vertexA;
    Vector4 *vertexB;
    Vector4 *vertexC;

    if (walker->record == 0) {
        return 0;
    }
    mesh = walker->block;
    triangles = mesh->records;
    queue = walkMeshQueue;
    startIndex = (u32)(walker->record - triangles);
    words = (mesh->recordCount >> 5) + 1;
    enteredFrom = walkMeshEnteredFrom;
    visited = walkMeshVisited;
    vertices = mesh->vertices;
    Vu0SefSubVectorXYZ(&segmentDir, segmentFrom, segmentTo);
    x3_MMathNormalizeVector2(&segmentDir, &segmentDir);
    memset(visited, 0, words * 4);
    queue[0] = startIndex;
    visited[(s16)startIndex >> 5] |= 1u << (startIndex & 31);
    enteredFrom[0] = 4;
    levelTail = 1;
    levelHead = 0;
    nextTail = 1;
    for (;;) {
        for (i = levelHead; i < levelTail; i++) {
            triangle = triangles + queue[i];
            for (edge = 0; edge < 3; edge++) {
                if (enteredFrom[i] == edge) {
                    continue;
                }
                nextIndex = (s16)triangle->neighbour[edge];
                if (nextIndex == -1) {
                    if (edge == 0) {
                        vertexA = &vertices[triangle->vertexIndex[0]];
                        vertexB = &vertices[triangle->vertexIndex[1]];
                        vertexC = &vertices[triangle->vertexIndex[2]];
                    } else if (edge == 1) {
                        vertexA = &vertices[triangle->vertexIndex[1]];
                        vertexB = &vertices[triangle->vertexIndex[2]];
                        vertexC = &vertices[triangle->vertexIndex[0]];
                    } else {
                        vertexA = &vertices[triangle->vertexIndex[0]];
                        vertexB = &vertices[triangle->vertexIndex[2]];
                        vertexC = &vertices[triangle->vertexIndex[1]];
                    }
                    centroidPtr = &centroid;
                    /* The centroid is the sum of the three vertices times 0.3333333. The vector unit leaves the w lane
                     * at the w of the first vertex. */
                    centroid.w = vertexA->w;
                    centroid.x = (vertexA->x + vertexB->x + vertexC->x) * 0.3333333f;
                    centroid.y = (vertexA->y + vertexB->y + vertexC->y) * 0.3333333f;
                    centroid.z = (vertexA->z + vertexB->z + vertexC->z) * 0.3333333f;
                    if (x3_isOutsideRadiusXZ(centroidPtr, segmentFrom, radius) == 0) {
                        continue;
                    }
                    toCentroidPtr = &toCentroid;
                    Vu0SefSubVectorXYZ(toCentroidPtr, centroidPtr, segmentTo);
                    if (!(toCentroid.x * segmentDir.x + toCentroid.z * segmentDir.z <= 0.0f)) {
                        continue;
                    }
                    if (x3_segmentsCrossXZ(segmentFrom, centroidPtr, vertexA, vertexB) == 0) {
                        continue;
                    }
                    *centroidOut = centroid;
                    return 1;
                }
                visitedBit = 1u << ((u16)triangle->neighbour[edge] & 31);
                if (visited[nextIndex >> 5] & visitedBit) {
                    continue;
                }
                visited[nextIndex >> 5] |= visitedBit;
                queue[nextTail] = triangle->neighbour[edge];
                neighbours = triangles[nextIndex].neighbour;
                for (neighbourSlotIndex = 0; neighbourSlotIndex < 3; neighbourSlotIndex++) {
                    neighbourSlot = &neighbours[neighbourSlotIndex];
                    if (*neighbourSlot == queue[i]) {
                        enteredFrom[nextTail] = neighbourSlotIndex;
                        break;
                    }
                }
                nextTail++;
            }
        }
        if (nextTail == levelTail) {
            break;
        }
        levelHead = levelTail;
        levelTail = nextTail;
    }
    return 0;
}
