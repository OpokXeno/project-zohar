#include "common.h"
#include "main/Undulate.h"
#include "Undulate.h"
#include "main/game_loop_state.h"
#include "main/xgl_2.h"
#include "engine/zgs_console_float.h"

#include <float.h>

/* The side of point 0 against the edge from point 1 to point 2, by the console's adder (R8). */
#define UNDU_ORIENT(x0, z0, x1, z1, x2, z2) zgs_console_orient((x0), (z0), (x1), (z1), (x2), (z2))

/*
 * UnduColiBlob.tables.type: the kind in the low bits. The original set bit 0x80
 * in the loaded file once it had replaced the offsets by addresses. The file
 * is never written here, so the bit is only masked off.
 */
#define UNDU_COLI_KIND_MASK 0x7f
#define UNDU_COLI_KIND_HEAD 2

/* UnduDataGetHeader map_index: kind of header list in bits 8..15, selector in the low byte. */
#define UNDU_MAP_KIND_MASK 0xff00
#define UNDU_MAP_INDEX_MASK 0xff
enum {
    UNDU_MAP_KIND_DIRECT = 0x000, /* directHeaders */
    UNDU_MAP_KIND_SECOND = 0x100, /* secondHeaders */
    UNDU_MAP_KIND_GROUP = 0x200,  /* groups[low byte] */
    UNDU_MAP_KIND_RECORD = 0x300  /* records[low byte] */
};

/* UnduParamInit defaults: collision samples per axis. */
#define UNDU_CROSS_CHECK_COUNT 16

/* Collision triangles are 0x18 bytes apart in a header's sub-primitive list. */
#define UNDU_TRIANGLE_STRIDE 0x18

/* Wall attribute word: kind in the top bits, height-table slot in bits 8..12. */
#define UNDU_ATTR_KIND_MASK 0xe000
#define UNDU_ATTR_KIND_HEIGHT_TABLE 0x4000
#define UNDU_ATTR_HEIGHT_SLOT_MASK 0x1f00

/* UnduCheckSubCrossCheck status: which triangle edge the move crossed. */
enum {
    UNDU_EDGE_AB = 1,
    UNDU_EDGE_BC = 2,
    UNDU_EDGE_CA = 3,
    UNDU_CROSS_DONE = 4,       /* the move was resolved on this triangle */
    UNDU_EDGE_NEIGHBOR = 0x100 /* with an edge: the neighbouring triangle passes CheckWallAttr */
};
#define UNDU_EDGE_MASK 0xff
#define UNDU_EDGE_NEIGHBOR_MASK 0xff00

/* UnduQuery.output component meaning "no move vector". */
#define UNDU_NO_MOVE 0x7fffffff

/* IEEE bit pattern of -0.0f, compared by the slope solver. */
#define UNDU_NEGATIVE_ZERO_BITS 0x80000000

extern const float x1_unduInitialSlopeTable[];
extern const char x1_unduParamErrorMessage[];
extern const char x1_unduAssertFormat[];
extern const char x1_unduAssertExpression[];
extern const char x1_unduSourcePath[];

int x1_StudioEntrySkip = 0;

signed char x1_FLAG_FRAME_60 = 0;

const float x1_unduInitialSlopeTable[1] = {-0.0f};

/* The collision file of the current map, exactly as loaded. */
static const union UnduColiBlob *CurrentColiHead;

/* The built-in work area, whose first member is the built-in query block. */
static UnduWork unduDefaultWork;

/* The collision solver distinguishes positive and negative zero by their
 * 32-bit IEEE representation. */
static __inline__ unsigned int unduSlopeBits(const float *value) {
    unsigned int bits;

    __builtin_memcpy(&bits, value, 4);
    return bits;
}

/*
 * Accessors of the current file. A table reference in the file is a byte
 * offset from the file start, and 0 means "no table" as in the original,
 * which left a zero field zero.
 */
static __inline__ const void *unduAt(unsigned int offset) {
    if (offset == 0)
        return 0;
    return (const unsigned char *)CurrentColiHead + offset;
}

static __inline__ const UnduDataHeader *unduHeaders(unsigned int offset) {
    return unduAt(offset);
}

/* A type 2 head has a record table: its direct headers start after the `records` field. */
static __inline__ int unduHasRecords(const UnduColiHead *head) {
    return head->directHeaders != __builtin_offsetof(UnduColiHead, records);
}

/* The reference a query block keeps for a triangle: its offset in the file, 0 for none. */
static __inline__ int unduTriangleRef(const UnduTriangle *triangle) {
    if (triangle == 0)
        return 0;
    return (int)((const unsigned char *)triangle - (const unsigned char *)CurrentColiHead);
}

/* The triangle of a reference, or null when it is not a triangle of the work's mesh. */
static const UnduTriangle *unduTriangleAt(const UnduWork *work, int reference) {
    long long offset;

    if (reference == 0 || work->subList == 0)
        return 0;
    offset = (long long)reference - unduTriangleRef(work->subList);
    if (offset < 0 || offset >= (long long)work->subCount * UNDU_TRIANGLE_STRIDE ||
        offset % UNDU_TRIANGLE_STRIDE != 0)
        return 0;
    return (const UnduTriangle *)((const unsigned char *)work->subList + offset);
}

/* The neighbour of a triangle across an edge. The link is a byte offset in the mesh's triangle array. */
static __inline__ const UnduTriangle *unduNeighbor(const UnduWork *work, const UnduTriangle *triangle, int edge) {
    return (const UnduTriangle *)((const unsigned char *)work->subList + triangle->neighbor[edge]);
}

static float UnduCheckSub(UnduWork *work, const UnduTriangle *triangle);
static int UnduCheckSubHeightCheck(UnduWork *work, const UnduTriangle *triangle, float height);
float x1_UnduCheck(float *sample, void *output, UnduParam *query);
static void UnduCheckSubCrossCheck(UnduWork *work, UnduParam *query, const UnduTriangle *start);

/*
 * Installs a map's collision file as the current one. The original replaced
 * every table offset of the file by an address here and marked the file as
 * done. The file is left as loaded and the accessors above add its address
 * at each use, so there is nothing to convert.
 */
void x1_UnduInit(union UnduColiBlob *data) {
    CurrentColiHead = data;
}

UnduParam *x1_UnduDefaultParam(void) {
    return &unduDefaultWork.query;
}

/* Finds a header in a list by direct index or by identifier. Returns null when none matches. */
static LayoutHeader *UnduDataGetHeaderSub(const UnduDataHeader *headers, unsigned int count, unsigned int identifier) {
    unsigned int index;
    const UnduDataHeader *header;

    if (headers == 0)
        return 0;

    if (identifier & UNDU_HEADER_DIRECT) {
        identifier &= UNDU_HEADER_INDEX_MASK;
        if (identifier < count)
            return (LayoutHeader *)&headers[identifier];
    } else {
        header = headers;
        for (index = 0; index < count; index++, header++) {
            if (header->identifier == identifier)
                return (LayoutHeader *)header;
        }
    }
    return 0;
}

/* Returns the collision header for a map index and unit index in the current blob, or null. */
LayoutHeader *x1_UnduDataGetHeader(int map_index, unsigned int unit_index) {
    const UnduColiHead *headerIndex;
    const UnduColiGroup *group;
    const UnduColiRecord *subList;
    const float (*header)[4];
    unsigned int group_index;
    unsigned int header_index;
    int entry_index;
    unsigned int identifier;

    if (CurrentColiHead == 0) {
        return 0;
    }
    headerIndex = &CurrentColiHead->head;
    if ((headerIndex->type & UNDU_COLI_KIND_MASK) != UNDU_COLI_KIND_HEAD) {
        return 0;
    }

    switch ((unsigned int)map_index & UNDU_MAP_KIND_MASK) {
    case UNDU_MAP_KIND_DIRECT:
        return UnduDataGetHeaderSub(unduHeaders(headerIndex->directHeaders), headerIndex->directCount, unit_index);
    case UNDU_MAP_KIND_SECOND:
        return UnduDataGetHeaderSub(unduHeaders(headerIndex->secondHeaders), headerIndex->secondCount, unit_index);
    case UNDU_MAP_KIND_GROUP:
        group_index = (unsigned int)map_index & UNDU_MAP_INDEX_MASK;
        group = unduAt(headerIndex->groups);
        if (group != 0 && group_index < headerIndex->groupCount) {
            group = &group[group_index];
            header = unduAt(group->locators);
            if (header == 0) {
                return 0;
            }
            if ((unit_index & UNDU_HEADER_DIRECT) != 0) {
                header_index = unit_index & UNDU_HEADER_INDEX_MASK;
                if (header_index < group->count) {
                    return (LayoutHeader *)&header[header_index];
                }
                return 0;
            }
            identifier = group->firstIdentifier;
            for (entry_index = 0; entry_index < group->count; entry_index++, header++, identifier++) {
                if (identifier == unit_index) {
                    return (LayoutHeader *)header;
                }
            }
        }
        break;
    case UNDU_MAP_KIND_RECORD:
        if (unduHasRecords(headerIndex)) {
            subList = unduAt(headerIndex->records);
            for (; subList != 0 && subList->count >= 0; subList++) {
                if (((unsigned int)map_index & UNDU_MAP_INDEX_MASK) == 0) {
                    return UnduDataGetHeaderSub(unduHeaders(subList->headers), subList->count, unit_index);
                }
                map_index--;
            }
        }
        break;
    default: break;
    }
    return 0;
}

/* Resets a query to its defaults: no triangle, the default cross-check counts and height limit, and the built-in
 * work area. */
void x1_UnduParamInit(UnduParam *query) {
    query->queryFlags = 0;
    query->queryCursor = 0;
    query->attrMask = 0;
    query->resultFlags = 0;
    query->crossCheckCountX = UNDU_CROSS_CHECK_COUNT;
    query->crossCheckCountZ = UNDU_CROSS_CHECK_COUNT;
    query->limit = 1.0f;
    query->height = UNDU_NO_HEIGHT;
    query->header = 0;
    query->exclude = &unduDefaultWork;
    query->attribute = 0;
    query->excluded_units = 0;
    query->query_mode = 1;
}

/*
 * Some collision files carry float words that the host reads as NaN and the console as numbers
 * (zgs_console_float.h, rules R1 to R3): every triangle of the camera zone layer of MC_UTK05.id
 * (list 0x302) has the normal (0xffc00000, 0xffc00000, 0xffc00000), which the console reads as
 * -1.5 * 2^128. Vertical faces have a normal y of 0.
 *
 * The height of a triangle's plane at (x, z): (planeOffset - nx * x - nz * z) / ny, the
 * expression of the three places of the original that compute it. For ordinary data it is
 * computed in floats in the original's order. When a normal component or the offset is such a
 * word, or ny is 0, it is computed as the console's unit computes it, in the console's whole
 * range, so the triangle gives a finite height there as it does on the console (with NaN the
 * height comparisons fail and the triangle is never a result). A result beyond the host's float
 * range is FLT_MAX with its sign (the console's largest magnitude is about twice FLT_MAX).
 */
static float unduPlaneHeight(const UnduTriangle *triangle, const UnduVertex *normal, float x, float z) {
    double numerator;

    if (!zgs_console_is_wide(normal->x) && !zgs_console_is_wide(normal->y) && !zgs_console_is_wide(normal->z) &&
        !zgs_console_is_wide(triangle->planeOffset) && normal->y != 0.0f)
        return zgs_console_div(triangle->planeOffset - normal->x * x - normal->z * z, normal->y);
    numerator = zgs_console_wide_sub(zgs_console_value(triangle->planeOffset),
                                    zgs_console_wide_mul(zgs_console_value(normal->x), zgs_console_value(x)));
    numerator = zgs_console_wide_sub(numerator, zgs_console_wide_mul(zgs_console_value(normal->z), zgs_console_value(z)));
    return zgs_console_narrow(zgs_console_wide_div(numerator, zgs_console_value(normal->y)));
}

/*
 * The side of the point against the edge from first to second, seen from above:
 * px * first.z + first.x * second.z + second.x * pz - px * second.z - first.x * pz - second.x * first.z,
 * summed from left to right as the original does. A point on the edge gives a sum of terms
 * that cancel, so the sign of the result depends on the adder, and it is computed with the
 * console's adder (zgs_console_float.h, rule R8): an entrance locator that lies on the shared
 * edge of two triangles then belongs to the same triangle as on the console.
 */
static float unduEdge(const float *point, const UnduVertex *first, const UnduVertex *second) {
    return zgs_console_orient(point[0], point[2], first->x, first->z, second->x, second->z);
}

/*
 * Returns the height of the triangle at the hit point, or UNDU_NO_HEIGHT when the
 * point is outside the triangle or outside its vertex height range.
 */
static float UnduCheckSub(UnduWork *work, const UnduTriangle *triangle) {
    const UnduVertex *vertexA = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[0]);
    const UnduVertex *vertexB = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[1]);
    const UnduVertex *vertexC = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[2]);
    float *point = work->hitPoint;
    const UnduVertex *normal;
    float edgeAB;
    float edgeBC;
    float edgeCA;
    float height;
    float high;
    float low;
    float highLimit;
    unsigned int flags;
    int inside;
    float py;
    float margin;

    edgeAB = unduEdge(point, vertexA, vertexB);
    edgeBC = unduEdge(point, vertexB, vertexC);
    edgeCA = unduEdge(point, vertexC, vertexA);
    if (edgeAB <= 0.0f && edgeBC <= 0.0f && edgeCA <= 0.0f) {
        normal = (const UnduVertex *)(work->normalData + triangle->normalOffset);
        height = unduPlaneHeight(triangle, normal, point[0], point[2]);
        flags = (unsigned short)work->wallAttrHeader->attrMask;
        if (flags & UNDU_QUERY_VERTEX_RANGE) {
            inside = 0;
            low = vertexA->y;
            high = vertexA->y;
            if (vertexB->y < vertexA->y)
                low = vertexB->y;
            if (vertexC->y < low)
                low = vertexC->y;
            margin = work->heightTolerance;
            low += margin;
            if (high < vertexB->y)
                high = vertexB->y;
            if (high < vertexC->y)
                high = vertexC->y;
            highLimit = high - margin;
            py = point[1];
            if (flags & UNDU_QUERY_SAME_LEVEL) {
                if (highLimit < py) {
                    if (flags & UNDU_QUERY_FLOOR_BELOW)
                        inside = 1;
                    else if (py < low)
                        inside = 1;
                }
            } else {
                if (!(flags & UNDU_QUERY_FLOOR_BELOW))
                    inside = 1;
                else if (highLimit < py)
                    inside = 1;
            }
            if (inside == 0)
                return UNDU_NO_HEIGHT;
        }
        return height;
    }
    return UNDU_NO_HEIGHT;
}

/*
 * Compares a triangle's height with the current collision height under the query
 * flags, and records it as the new best when it wins. Returns 0 for no match,
 * 1 for a match, and 2 when it replaces the current best.
 */
static int UnduCheckSubHeightCheck(UnduWork *work, const UnduTriangle *triangle, float height) {
    unsigned short flags = (unsigned short)work->wallAttrHeader->attrMask;
    unsigned int attributes;
    float sampleHeight;
    float tolerance;
    float upperHeight;
    float boundedPreviousHeight;
    float previousHeight;
    int status;

    if (work->wallAttributeTable != 0)
        attributes = work->wallAttributeTable[triangle->wallAttributeIndex].words[0];
    else
        attributes = triangle->wallAttributeIndex;
    if ((flags & UNDU_QUERY_HEIGHT_TABLE) && (attributes & UNDU_ATTR_KIND_MASK) == UNDU_ATTR_KIND_HEIGHT_TABLE)
        height = x1_GameLoopState.attribute_heights[(attributes & UNDU_ATTR_HEIGHT_SLOT_MASK) >> 8];
    status = 0;
    if (flags & UNDU_QUERY_SAME_LEVEL) {
        sampleHeight = work->hitPoint[1];
        tolerance = work->heightTolerance;
        if (sampleHeight - tolerance < height && height < sampleHeight + tolerance) {
            upperHeight = sampleHeight + tolerance;
            status = 1;
            if (upperHeight < work->collisionHeight)
                status = 2;
        } else if (flags & UNDU_QUERY_FLOOR_BELOW) {
            boundedPreviousHeight = work->collisionHeight;
            if (boundedPreviousHeight == UNDU_NO_HEIGHT || height < sampleHeight + tolerance)
                status = 1;
            else if (height < boundedPreviousHeight)
                status = 1;
        }
    } else if (flags & UNDU_QUERY_FLOOR_BELOW) {
        if (height <= work->hitPoint[1] + work->heightTolerance)
            status = 1;
    } else {
        previousHeight = work->collisionHeight;
        if (previousHeight == UNDU_NO_HEIGHT || height < work->hitPoint[1] + work->heightTolerance)
            status = 1;
        else if (height < previousHeight)
            status = 2;
    }
    if (status != 0) {
        if (status == 2 || work->collisionHeight < height) {
            work->collisionHeight = height;
            work->collisionAttribute = triangle;
            status = 2;
        }
    }
    return status;
}

/* Tests every sub-primitive of the work's list and passes each hit height to UnduCheckSubHeightCheck. */
static void UnduCheckSubCheckAll(UnduWork *work) {
    const UnduTriangle *triangle;
    int i;
    float height;

    triangle = work->subList;
    for (i = 0; i < work->subCount; i++, triangle++) {
        height = UnduCheckSub(work, triangle);
        if (height != UNDU_NO_HEIGHT) {
            UnduCheckSubHeightCheck(work, triangle, height);
        }
    }
}

/* Loads a triangle's wall attributes and returns 1 when they block the move under the query's mask and mode. */
static int CheckWallAttr(UnduWork *work, const UnduTriangle *triangle) {
    unsigned short attributeIndex;
    unsigned long long attributes;
    int wallMode;
    unsigned int wallModeMask;
    const UnduWallAttributes *attributeTable;
    const UnduWallAttributes *tableEntry;
    UnduWallAttributes *selectedAttributes;

    attributeTable = work->wallAttributeTable;
    if (attributeTable != 0) {
        attributeIndex = triangle->wallAttributeIndex;
        selectedAttributes = &work->wallAttributes;
        tableEntry = &attributeTable[attributeIndex];
        selectedAttributes->words[0] = tableEntry->words[0];
        selectedAttributes->words[1] = tableEntry->words[1];
    } else {
        work->wallAttributes.bits = triangle->wallAttributeIndex;
    }
    attributes = work->wallAttributes.bits;
    if ((attributes & work->wallAttributeMask) == work->wallAttributeValue) {
        return 1;
    }
    if ((attributes & 7) != 0) {
        wallModeMask = 0;
        wallMode = (unsigned short)work->wallAttrHeader->attrMask & 0x300;
        switch (wallMode) {
        case 0x100: wallModeMask = 1; break;
        case 0x200: wallModeMask = 2; break;
        case 0x300: wallModeMask = 4; break;
        default: break;
        }
        if ((attributes & wallModeMask) != 0) {
            return 1;
        }
    }
    return 0;
}

/*
 * Follows the move from the collision point across the triangle edges it crosses,
 * stepping into neighbor triangles while their wall attributes allow it. The
 * crossing is then resolved by the query mode and recorded in the work state.
 */
static void UnduCheckSubCrossCheck(UnduWork *work, UnduParam *query, const UnduTriangle *start) {
    const UnduTriangle *triangle = start;
    UnduParam *parameters = query;
    const UnduTriangle *neighbor;
    const UnduVertex *vertexA;
    const UnduVertex *vertexB;
    const UnduVertex *vertexC;
    const UnduVertex *edgeStart;
    const UnduVertex *edgeEnd;
    float moveSlope;
    float edgeSlope;
    const UnduVertex *normal;
    float *move;
    float edgeAB;
    float edgeBC;
    float edgeCA;
    float edgeQ;
    float sideStart;
    float sideEnd;
    float low;
    float high;
    float margin;
    float py;
    float highLimit;
    float lowZ;
    float highZ;
    float lowX;
    float highX;
    float dx;
    float moveDx;
    float dz;
    float moveDz;
    float edgeDx;
    float edgeDz;
    float crossX;
    float crossZ;
    float moveDistance;
    float distance;
    float scale;
    float crossLength;
    float angle;
    float moveAngle;
    float turn;
    float flipped;
    float *hitPoint = work->hitPoint;
    float *collisionPoint = work->collisionPoint;
    float cx;
    float cz;
    float startX;
    float startZ;
    int status;
    int inside;
    int mode;
    unsigned int flags;

    work->crossCheckCountX = parameters->crossCheckCountX;
    if (work->crossCheckCountX != 0) {
        float nearZeroMax;
        float nearZeroMin;

        nearZeroMin = -0.01f;
        nearZeroMax = 0.01f;

        do {
            vertexC = 0;
            vertexB = 0;
            vertexA = 0;
            status = 0;
            work->crossCheckCountZ = parameters->crossCheckCountZ;
            if (work->crossCheckCountZ != 0) {
                do {
                    vertexA = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[0]);
                    vertexB = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[1]);
                    vertexC = (const UnduVertex *)(work->vertexData + triangle->vertexOffset[2]);
                    edgeAB = UNDU_ORIENT(hitPoint[0], hitPoint[2], vertexA->x, vertexA->z, vertexB->x, vertexB->z);
                    edgeBC = UNDU_ORIENT(hitPoint[0], hitPoint[2], vertexB->x, vertexB->z, vertexC->x, vertexC->z);
                    edgeCA = UNDU_ORIENT(hitPoint[0], hitPoint[2], vertexC->x, vertexC->z, vertexA->x, vertexA->z);
                    if (edgeAB <= 0.0f && edgeBC <= 0.0f && edgeCA <= 0.0f) {
                        flags = (unsigned short)parameters->attrMask;
                        inside = 0;
                        if (flags & UNDU_QUERY_VERTEX_RANGE) {
                            low = vertexA->y;
                            high = vertexA->y;
                            if (vertexA->y > vertexB->y)
                                low = vertexB->y;
                            if (vertexC->y < low)
                                low = vertexC->y;
                            margin = work->heightTolerance;
                            low += margin;
                            if (high < vertexB->y)
                                high = vertexB->y;
                            if (high < vertexC->y)
                                high = vertexC->y;
                            py = hitPoint[1];
                            highLimit = high - margin;
                            if (flags & UNDU_QUERY_SAME_LEVEL) {
                                if (highLimit < py) {
                                    if (flags & UNDU_QUERY_FLOOR_BELOW)
                                        inside = 1;
                                    else if (low > py)
                                        inside = 1;
                                }
                            } else {
                                if (!(flags & UNDU_QUERY_FLOOR_BELOW) || highLimit < py)
                                    inside = 1;
                            }
                        } else {
                            inside = 1;
                        }
                        if (inside == 1) {
                            normal = (const UnduVertex *)(work->normalData + triangle->normalOffset);
                            status = UNDU_CROSS_DONE;
                            UnduCheckSubHeightCheck(work, triangle,
                                                    unduPlaneHeight(triangle, normal, work->hitPoint[0],
                                                                    work->hitPoint[2]));
                            break;
                        }
                    }
                    edgeQ = UNDU_ORIENT(collisionPoint[0], collisionPoint[2], vertexA->x, vertexA->z, vertexB->x,
                                        vertexB->z);
                    if (edgeQ <= 0.0f && edgeAB >= 0.0f && (edgeQ != 0.0f || edgeAB != 0.0f)) {
                        sideStart = UNDU_ORIENT(vertexA->x, vertexA->z, collisionPoint[0], collisionPoint[2],
                                                hitPoint[0], hitPoint[2]);
                        sideEnd = UNDU_ORIENT(vertexB->x, vertexB->z, collisionPoint[0], collisionPoint[2], hitPoint[0],
                                              hitPoint[2]);
                        if ((sideStart <= 0.0f && sideEnd >= 0.0f) || (sideStart >= 0.0f && sideEnd <= 0.0f)) {
                            if (triangle->neighbor[0] == -1) {
                                status = UNDU_EDGE_AB;
                                break;
                            }
                            neighbor = unduNeighbor(work, triangle, 0);
                            if (CheckWallAttr(work, neighbor) != 0) {
                                status = UNDU_EDGE_NEIGHBOR | UNDU_EDGE_AB;
                                break;
                            }
                            triangle = neighbor;
                            continue;
                        }
                    }
                    edgeQ = UNDU_ORIENT(collisionPoint[0], collisionPoint[2], vertexB->x, vertexB->z, vertexC->x,
                                        vertexC->z);
                    if (edgeQ <= 0.0f && edgeBC >= 0.0f && (edgeQ != 0.0f || edgeBC != 0.0f)) {
                        sideStart = UNDU_ORIENT(vertexB->x, vertexB->z, collisionPoint[0], collisionPoint[2],
                                                hitPoint[0], hitPoint[2]);
                        sideEnd = UNDU_ORIENT(vertexC->x, vertexC->z, collisionPoint[0], collisionPoint[2], hitPoint[0],
                                              hitPoint[2]);
                        if ((sideStart <= 0.0f && sideEnd >= 0.0f) || (sideStart >= 0.0f && sideEnd <= 0.0f)) {
                            if (triangle->neighbor[1] == -1) {
                                status = UNDU_EDGE_BC;
                                break;
                            }
                            neighbor = unduNeighbor(work, triangle, 1);
                            if (CheckWallAttr(work, neighbor) != 0) {
                                status = UNDU_EDGE_NEIGHBOR | UNDU_EDGE_BC;
                                break;
                            }
                            triangle = neighbor;
                            continue;
                        }
                    }
                    edgeQ = UNDU_ORIENT(collisionPoint[0], collisionPoint[2], vertexC->x, vertexC->z, vertexA->x,
                                        vertexA->z);
                    if (edgeQ <= 0.0f && edgeCA >= 0.0f && (edgeQ != 0.0f || edgeCA != 0.0f)) {
                        sideStart = UNDU_ORIENT(vertexC->x, vertexC->z, collisionPoint[0], collisionPoint[2],
                                                hitPoint[0], hitPoint[2]);
                        sideEnd = UNDU_ORIENT(vertexA->x, vertexA->z, collisionPoint[0], collisionPoint[2], hitPoint[0],
                                              hitPoint[2]);
                        if ((sideStart <= 0.0f && sideEnd >= 0.0f) || (sideStart >= 0.0f && sideEnd <= 0.0f)) {
                            if (triangle->neighbor[2] == -1) {
                                status = UNDU_EDGE_CA;
                                break;
                            }
                            neighbor = unduNeighbor(work, triangle, 2);
                            if (CheckWallAttr(work, neighbor) != 0) {
                                status = UNDU_EDGE_NEIGHBOR | UNDU_EDGE_CA;
                                break;
                            }
                            triangle = neighbor;
                            continue;
                        }
                    }
                    break;
                } while (--work->crossCheckCountZ != 0);
            }
            if (status == 0 || status == UNDU_CROSS_DONE)
                break;
            work->collisionType = status;
            if ((status & UNDU_EDGE_NEIGHBOR_MASK) == 0) {
                if (parameters->attrMask & 0x28) {
                    UnduCheckSubCheckAll(work);
                    if (work->collisionAttribute != 0) {
                        if (CheckWallAttr(work, work->collisionAttribute) == 0) {
                            if (parameters->attrMask & 8) {
                                if (work->hitPoint[1] > work->collisionHeight)
                                    break;
                            } else if (work->collisionHeight > work->hitPoint[1] - work->heightTolerance &&
                                       work->collisionHeight < work->hitPoint[1] + work->heightTolerance) {
                                break;
                            }
                        }
                        work->collisionAttribute = 0;
                        work->collisionHeight = UNDU_NO_HEIGHT;
                    }
                }
            }
            mode = parameters->attrMask & UNDU_QUERY_MODE_MASK;
            status &= UNDU_EDGE_MASK;
            /* Slide along the crossed edge, clip the move at it, or block it. */
            switch (mode) {
            case UNDU_QUERY_MODE_SLIDE:
                moveDistance = 0.0f;
                moveAngle = 0.0f;
                angle = 0.0f;
                move = work->output;
                if (move != 0) {
                    moveAngle = atan2f(move[0], move[2]);
                    moveDistance = __builtin_sqrtf(move[0] * move[0] + move[2] * move[2]);
                }
                switch (status) {
                case UNDU_EDGE_AB: angle = atan2f(vertexB->x - vertexA->x, vertexB->z - vertexA->z); break;
                case UNDU_EDGE_BC: angle = atan2f(vertexC->x - vertexB->x, vertexC->z - vertexB->z); break;
                case UNDU_EDGE_CA: angle = atan2f(vertexA->x - vertexC->x, vertexA->z - vertexC->z); break;
                }
                turn = angle - moveAngle;
                while (turn < -1.5707964f)
                    turn += 6.2831855f;
                flipped = turn - 3.1415927f;
                if (0.0f > turn)
                    turn = -turn;
                if (0.0f > flipped)
                    flipped = -flipped;
                if (turn > flipped) {
                    angle += 3.1415927f;
                    turn = flipped;
                }
                distance = moveDistance * x1_xglCos(turn);
                if (work->output != 0) {
                    hitPoint[0] = work->collisionPoint[0] + x1_xglSin(angle) * distance;
                    hitPoint[2] = work->collisionPoint[2] + x1_xglCos(angle) * distance;
                }
                triangle = start;
                status = 0;
                break;
            case UNDU_QUERY_MODE_CLIP:
                edgeStart = 0;
                edgeEnd = 0;
                switch (status) {
                case UNDU_EDGE_AB:
                    edgeStart = vertexA;
                    edgeEnd = vertexB;
                    break;
                case UNDU_EDGE_BC:
                    edgeStart = vertexB;
                    edgeEnd = vertexC;
                    break;
                case UNDU_EDGE_CA:
                    edgeStart = vertexC;
                    edgeEnd = vertexA;
                    break;
                }
                cx = collisionPoint[0];
                cz = collisionPoint[2];
                startX = edgeStart->x;
                startZ = edgeStart->z;
                moveDx = hitPoint[0] - cx;
                highZ = hitPoint[2];
                moveDz = hitPoint[2] - cz;
                if (moveDx > nearZeroMin && moveDx < nearZeroMax)
                    moveSlope = 0.0f;
                else if (nearZeroMin < moveDz && moveDz < nearZeroMax)
                    moveSlope = x1_unduInitialSlopeTable[0];
                else
                    moveSlope = zgs_console_div(moveDz, moveDx);
                edgeDx = edgeEnd->x - startX;
                edgeDz = edgeEnd->z - startZ;
                if (nearZeroMin < edgeDx && edgeDx < nearZeroMax)
                    edgeSlope = 0.0f;
                else if (nearZeroMin < edgeDz && edgeDz < nearZeroMax)
                    edgeSlope = x1_unduInitialSlopeTable[0];
                else
                    edgeSlope = zgs_console_div(edgeDz, edgeDx);
                if (unduSlopeBits(&moveSlope) == 0) {
                    if (unduSlopeBits(&edgeSlope) == 0) {
                        lowZ = highZ;
                        highZ = startZ;
                        crossX = startX;
                        if (startZ < lowZ) {
                            highZ = lowZ;
                            lowZ = startZ;
                        }
                        if (edgeEnd->z < highZ)
                            highZ = edgeEnd->z;
                        if (highZ < lowZ)
                            highZ = lowZ;
                        crossZ = highZ;
                    } else {
                        crossX = collisionPoint[0];
                        crossZ = edgeSlope * (collisionPoint[0] - startX) + startZ;
                    }
                } else if (unduSlopeBits(&edgeSlope) == 0) {
                    crossX = startX;
                    crossZ = moveSlope * (startX - collisionPoint[0]) + collisionPoint[2];
                } else if (unduSlopeBits(&moveSlope) == UNDU_NEGATIVE_ZERO_BITS) {
                    if (unduSlopeBits(&edgeSlope) == UNDU_NEGATIVE_ZERO_BITS) {
                        highX = startX;
                        lowX = hitPoint[0];
                        if (startX < hitPoint[0]) {
                            highX = hitPoint[0];
                            lowX = startX;
                        }
                        if (highX > edgeEnd->x)
                            highX = edgeEnd->x;
                        if (highX < lowX)
                            highX = lowX;
                        crossX = highX;
                        crossZ = startZ;
                    } else {
                        crossX = zgs_console_div(collisionPoint[2] - startZ, edgeSlope) + startX;
                        crossZ = collisionPoint[2];
                    }
                } else if (unduSlopeBits(&edgeSlope) == UNDU_NEGATIVE_ZERO_BITS) {
                    crossX = zgs_console_div(startZ - collisionPoint[2], moveSlope) + collisionPoint[0];
                    crossZ = startZ;
                } else {
                    crossX =
                        zgs_console_div(edgeSlope * startX - startZ - moveSlope * collisionPoint[0] + collisionPoint[2],
                                        edgeSlope - moveSlope);
                    crossZ = moveSlope * (crossX - collisionPoint[0]) + collisionPoint[2];
                }
                dx = crossX - collisionPoint[0];
                dz = crossZ - collisionPoint[2];
                crossLength = __builtin_sqrtf(dx * dx + dz * dz);
                dx = hitPoint[0] - collisionPoint[0];
                dz = hitPoint[2] - collisionPoint[2];
                scale = zgs_console_div(crossLength - 0.001f, __builtin_sqrtf(dx * dx + dz * dz));
                status = UNDU_CROSS_DONE;
                work->collisionAttribute = triangle;
                normal = (const UnduVertex *)(work->normalData + triangle->normalOffset);
                crossX = collisionPoint[0] + dx * scale;
                crossZ = collisionPoint[2] + dz * scale;
                work->hitPoint[2] = crossZ;
                work->hitPoint[0] = crossX;
                work->hitPoint[1] = work->collisionHeight =
                    unduPlaneHeight(triangle, normal, work->hitPoint[0], work->hitPoint[2]);
                break;
            case UNDU_QUERY_MODE_BLOCK:
            default: status = UNDU_CROSS_DONE; break;
            }
            if (status == UNDU_CROSS_DONE)
                break;
        } while (--work->crossCheckCountX != 0);
    }
    if (work->crossCheckCountX == 0) {
        work->collisionAttribute = start;
        work->collisionHeight = parameters->height;
        work->hitPoint[0] = work->collisionPoint[0];
        work->hitPoint[1] = work->collisionPoint[1];
        work->hitPoint[2] = work->collisionPoint[2];
    }
}

/* Copies the collision outcome into the query result and, when a move was given, into point. Returns the height. */
static float UnduCheckResultCheck(UnduWork *work, UnduParam *result, float *point) {
    result->attrMask &= ~0x1000;
    result->resultFlags = work->collisionType & 3;
    result->height = work->collisionHeight;
    if (work->collisionAttribute != 0) {
        result->queryCursor = result->queryFlags;
        result->queryFlags = unduTriangleRef(work->collisionAttribute);
        if (work->wallAttributeTable != 0) {
            const UnduWallAttributes *entry = &work->wallAttributeTable[work->collisionAttribute->wallAttributeIndex];

            result->attribute = (unsigned long long)entry->words[0] | ((unsigned long long)entry->words[1] << 32);
        } else {
            result->attribute = work->collisionAttribute->wallAttributeIndex;
        }
        if (work->output != 0) {
            point[0] = work->hitPoint[0];
            point[1] = work->hitPoint[1];
            point[2] = work->hitPoint[2];
        }
    } else {
        result->queryFlags = 0;
        result->attribute = 0;
        if ((result->attrMask & UNDU_QUERY_MODE_MASK) == 1 && work->output != 0) {
            point[0] = work->hitPoint[0];
            point[1] = work->hitPoint[1];
            point[2] = work->hitPoint[2];
        }
    }
    return work->collisionHeight;
}

/*
 * Returns the collision height under sample. A move vector in output shifts the
 * test point, and the move is then checked against the mesh. The result is kept in query.
 */
float x1_UnduCheck(float *sample, void *output, UnduParam *query) {
    UnduWork *work = query->exclude;
    const UnduDataHeader *header;
    const UnduTriangle *triangle;
    int reference;
    int moveBits[3];
    float *offset;
    float height;
    float x;
    float y;
    float z;

    if (work == 0)
        work = &unduDefaultWork;
    if (CurrentColiHead == 0)
        return 0.0f;
    header = (const UnduDataHeader *)query->header;
    if (header == 0) {
        if ((CurrentColiHead->tables.type & UNDU_COLI_KIND_MASK) != UNDU_COLI_KIND_HEAD)
            return 0.0f;
        header = unduHeaders(CurrentColiHead->head.directHeaders);
        if (header == 0)
            return 0.0f;
    }
    work->heightTolerance = query->limit;
    work->collisionHeight = UNDU_NO_HEIGHT;
    work->vertexData = unduAt(header->vertexData);
    work->collisionPoint[0] = sample[0];
    work->collisionPoint[1] = sample[1];
    work->subCount = header->subCount;
    work->normalData = unduAt(header->normalData);
    work->subList = unduAt(header->subList);
    work->wallAttributeTable = unduAt(header->wallAttributeTable);
    work->collisionPoint[2] = sample[2];
    work->collisionType = 0;
    work->wallAttributeMask = query->excluded_units;
    work->wallAttributeValue = query->query_mode;
    work->wallAttrHeader = query;
    work->collisionAttribute = 0;
    work->output = output;
    if (output != 0) {
        /* A move whose component holds this bit pattern means "no move". */
        __builtin_memcpy(moveBits, output, sizeof(moveBits));
        if (moveBits[0] == UNDU_NO_MOVE || moveBits[1] == UNDU_NO_MOVE || moveBits[2] == UNDU_NO_MOVE)
            work->output = 0;
    }
    /* Search every sub-primitive unless the previous triangle can be reused. */
    if (query->queryCursor == 0 || (query->attrMask & 0x5000) || (x1_GameLoopState.flags & 0x20)) {
        work->hitPoint[0] = work->collisionPoint[0];
        work->hitPoint[1] = work->collisionPoint[1];
        work->hitPoint[2] = work->collisionPoint[2];
        UnduCheckSubCheckAll(work);
        height = UnduCheckResultCheck(work, query, sample);
        if (height == UNDU_NO_HEIGHT || work->output == 0)
            return height;
        work->collisionHeight = UNDU_NO_HEIGHT;
        work->collisionAttribute = 0;
    }
    if (query->queryFlags != 0)
        reference = query->queryFlags;
    else
        reference = query->queryCursor;
    triangle = unduTriangleAt(work, reference);
    x = work->collisionPoint[0];
    y = work->collisionPoint[1];
    z = work->collisionPoint[2];
    offset = work->output;
    if (offset != 0) {
        x += offset[0];
        y += offset[1];
        z += offset[2];
    }
    work->hitPoint[0] = x;
    work->hitPoint[1] = y;
    work->hitPoint[2] = z;
    if (triangle == 0) {
        /*
         * The query's triangle is not one of this mesh: the block was kept
         * across a change of map or of mesh header. The original had a check
         * for this whose two conditions excluded each other, so it went on
         * and read the stale triangle. Here the whole mesh is searched at the
         * moved point instead.
         */
        printf("\nUnduCheck() call from %p\n", __builtin_return_address(0));
        if (x1_unduParamErrorMessage[0] != 0)
            printf(x1_unduAssertFormat, x1_unduAssertExpression, x1_unduSourcePath, 1269);
        UnduCheckSubCheckAll(work);
        return UnduCheckResultCheck(work, query, sample);
    }
    height = UnduCheckSub(work, triangle);
    if (height != UNDU_NO_HEIGHT)
        UnduCheckSubHeightCheck(work, triangle, height);
    else if (work->output == 0)
        UnduCheckSubCheckAll(work);
    else
        UnduCheckSubCrossCheck(work, query, triangle);
    height = UnduCheckResultCheck(work, query, sample);
    return height;
}

/*
 * Returns the terrain height at (x, z) for an undulation query. Without collision
 * data it returns the query's last height. A null query uses the built-in query.
 */
float x1_UnduGet2(void *queryAddress, float x, float z) {
    UnduParam *query;
    UnduWork *work;
    int type;
    int hasCollisionData;

    if (CurrentColiHead == 0)
        return 0.0f;
    if (queryAddress == 0) {
        x1_UnduParamInit(&unduDefaultWork.query);
        queryAddress = &unduDefaultWork.query;
    }
    query = queryAddress;
    work = query->exclude;
    type = CurrentColiHead->tables.type & UNDU_COLI_KIND_MASK;
    if (work == 0)
        work = &unduDefaultWork;
    if (type < 3) {
        hasCollisionData = type != 0;
        if (hasCollisionData) {
            work->sample[0] = x;
            work->sample[2] = z;
            work->sample[1] = 0.0f;
            return x1_UnduCheck(work->sample, 0, query);
        }
    }
    return query->height;
}

float x1_UnduGet(float x, float z) {
    return x1_UnduGet2(0, x, z);
}

/*
 * Read access for the debug drawing of the port (games/x1/port/x1_debug_world.c): hands each
 * triangle of a mesh header of the current file to visit, with its corners, its attribute and
 * those of its neighbours. A triangle owns an edge when the edge is open or its neighbour comes
 * later in the triangle array, so that each edge is owned once. Nothing is written. Returns
 * the number of triangles visited.
 */
int x1_UnduDebugMesh(const LayoutHeader *mesh, void (*visit)(void *user, const UnduDebugTriangle *triangle),
                     void *user) {
    const UnduDataHeader *header = (const UnduDataHeader *)mesh;
    const unsigned char *vertexData;
    const unsigned char *normalData;
    const UnduTriangle *triangles;
    const UnduWallAttributes *table;
    UnduDebugTriangle out;
    int index;
    int edge;
    int corner;

    if (CurrentColiHead == 0 || header == 0 || visit == 0) {
        return 0;
    }
    vertexData = unduAt(header->vertexData);
    normalData = unduAt(header->normalData);
    triangles = unduAt(header->subList);
    table = unduAt(header->wallAttributeTable);
    if (vertexData == 0 || triangles == 0 || table == 0) {
        return 0;
    }
    for (index = 0; index < header->subCount; index++) {
        const UnduTriangle *triangle = &triangles[index];
        const UnduWallAttributes *entry = &table[triangle->wallAttributeIndex];

        __builtin_memset(&out, 0, sizeof(out));
        for (corner = 0; corner < 3; corner++) {
            const UnduVertex *vertex = (const UnduVertex *)(vertexData + triangle->vertexOffset[corner]);
            out.corner[corner][0] = vertex->x;
            out.corner[corner][1] = vertex->y;
            out.corner[corner][2] = vertex->z;
        }
        if (normalData != 0) {
            const UnduVertex *normal = (const UnduVertex *)(normalData + triangle->normalOffset);
            out.normal[0] = normal->x;
            out.normal[1] = normal->y;
            out.normal[2] = normal->z;
        }
        out.attribute = (unsigned long long)entry->words[0] | ((unsigned long long)entry->words[1] << 32);
        out.index = index;
        for (edge = 0; edge < 3; edge++) {
            int link = triangle->neighbor[edge];
            if (link < 0 || link % UNDU_TRIANGLE_STRIDE != 0 || link / UNDU_TRIANGLE_STRIDE >= header->subCount) {
                out.open |= (unsigned char)(1 << edge);
                out.owned |= (unsigned char)(1 << edge);
            } else {
                const UnduTriangle *neighbor = &triangles[link / UNDU_TRIANGLE_STRIDE];
                const UnduWallAttributes *other = &table[neighbor->wallAttributeIndex];
                out.neighbor_attribute[edge] =
                    (unsigned long long)other->words[0] | ((unsigned long long)other->words[1] << 32);
                if (link / UNDU_TRIANGLE_STRIDE > index) {
                    out.owned |= (unsigned char)(1 << edge);
                }
            }
        }
        visit(user, &out);
    }
    return header->subCount;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_unduParamErrorMessage[24] = "sUnduParam->undu error";

const char x1_unduAssertFormat[96] =
    "\n\n************************\n\nAssert(%s)\n    file = %s  line = %d\n\n************************\n\n\n";

const char x1_unduAssertExpression[32] = "!\"sUnduParam->undu error\"";

const char x1_unduSourcePath[24] = "../Undulate.euc.c";
