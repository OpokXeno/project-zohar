#include <stdint.h>
#include <stdlib.h>

#include "common.h"
#include "shared.h"
#include "engine/zgs_vec.h"
#include "main/undulate.h"
#include "main/game_data.h"
#include "main/game_camera.h"
#include "main/TiGlobalColl.h"
#include "main/elevator.h"
#include "main/xgl_2.h"

/* Result of UnduCheckSubHeightCheck: no hit, a hit nearer the origin height than the best so far, or the first hit. */
enum MapHitStatus { MAP_HIT_NONE = 0, MAP_HIT_NEARER = 1, MAP_HIT_FIRST = 2 };

/* elvActiveMask bits that clamp the probe z to elevator 0 (low and high side), and its half span. */
#define MAP_ELV_CLAMP_Z_LOW 0x80
#define MAP_ELV_CLAMP_Z_HIGH 0x40
#define MAP_ELEVATOR_HALF_SPAN 7.0f

/* Octant bits of mapHeadingXZ: z negative, x negative, and x/z swapped (|x| < |z|). */
#define MAP_OCTANT_Z_NEG 1
#define MAP_OCTANT_X_NEG 2
#define MAP_OCTANT_SWAPPED 4

/* keepOffWord modes of mapPushOutOfKeepOff: 0 pushes onto the open edge, 1 keeps the probe radius off it. */
#define MAP_KEEP_OFF_MODE_EDGE 0
#define MAP_KEEP_OFF_MODE_RADIUS 1

/* The bits of a keep-off flag that hold its mode; the rest is the address of the group. */
#define MAP_KEEP_OFF_MODE_MASK 3

/* Clip flags of mapPointOutsideTriangle: an edge value above zero (bits 0, 2 and 4 of a clip judgement). */
#define MAP_CLIP_OUTSIDE 0x15

/*
 * Clip flags of mapEdgeClosestPoint after its two judgements of (edge.x * t, t, edge.z * t): bit 8, t above 1 in the
 * first judgement (against 1), and bit 3, t below 0 in the second (against 0).
 */
#define MAP_CLIP_EDGE_CLAMPED 0x108

/*
 * Heading of the XZ vector (x, z) in radians: atan2(x, z) from a polynomial in the
 * smaller/larger ratio, moved into the quadrant by the signs. Quirk kept
 * from the original: a zero x returns pi for either sign of z (and 0 when z is zero too).
 */
f32 x2_mapHeadingXZ(const Vector4 *direction) {
    f32 deltaX;
    f32 deltaZ;
    f32 numerator;
    f32 denominator;
    f32 ratio;
    f32 square;
    f32 term;
    f32 angle;
    unsigned char octant;
    const float *coeffs;

    deltaX = direction->x;
    deltaZ = direction->z;
    if (deltaX == 0.0f) {
        if (deltaZ == 0.0f) {
            return 0.0f;
        }
        return 3.1415927f;
    }
    if (deltaZ == 0.0f) {
        if (deltaX < 0.0f) {
            return -1.5707964f;
        }
        return 1.5707964f;
    }
    octant = 0;
    if (deltaZ < 0.0f) {
        deltaZ = -deltaZ;
        octant = MAP_OCTANT_Z_NEG;
    }
    if (deltaX < 0.0f) {
        deltaX = -deltaX;
        octant |= MAP_OCTANT_X_NEG;
    }
    if (deltaX < deltaZ) {
        numerator = deltaX;
        denominator = deltaZ;
    } else {
        numerator = deltaZ;
        denominator = deltaX;
        octant |= MAP_OCTANT_SWAPPED;
    }
    /* ratio * (c0 + r2 * (c1 + r2 * (... + r2 * c7))) with r2 = ratio * ratio, from the innermost term out. */
    coeffs = x2_mapHeadingCoefficients;
    ratio = 0.0f + zgs_vec_quotient(numerator, denominator);
    square = ratio * ratio;
    term = square * coeffs[7];
    term = (term + coeffs[6]) * square;
    term = (term + coeffs[5]) * square;
    term = (term + coeffs[4]) * square;
    term = (term + coeffs[3]) * square;
    term = (term + coeffs[2]) * square;
    term = (term + coeffs[1]) * square;
    angle = (term + coeffs[0]) * ratio;
    angle = (octant & MAP_OCTANT_SWAPPED) ? 1.5707964f - angle : angle;
    if (octant & MAP_OCTANT_Z_NEG) {
        angle = 3.1415927f - angle;
    }
    if (octant & MAP_OCTANT_X_NEG) {
        angle = -angle;
    }
    return angle;
}

/*
 * The side of point p against the line from a to b, seen from above:
 * (p.x * a.z + a.x * b.z + b.x * p.z) - (p.z * a.x + a.z * b.x + b.z * p.x), each sum of three products added from
 * left to right. Zero on the line; for a triangle wound as the map's records are, at most zero inside.
 */
static float mapEdgeSide(const Vector4 *p, const Vector4 *a, const Vector4 *b) {
    float positive = p->x * a->z + a->x * b->z + b->x * p->z;
    float negative = p->z * a->x + a->z * b->x + b->z * p->x;

    return positive - negative;
}

/*
 * The three edge values of the triangle vertex0, vertex1, vertex2 for point: edgePlanes[0] for the edge from vertex0
 * to vertex1, [1] from vertex1 to vertex2, [2] from vertex2 to vertex0. Values 1 and 2 are added to zero, as the
 * original moved them into place with a sum with its zero register. edgePlanes[3] receives point->x, which the
 * original's result register held in that lane.
 */
void x2_mapTriangleEdgePlanes(float edgePlanes[4], const Vector4 *vertex0, const Vector4 *vertex1,
                              const Vector4 *vertex2, const Vector4 *point) {
    float edge0 = mapEdgeSide(point, vertex0, vertex1);
    float edge1 = mapEdgeSide(point, vertex1, vertex2);
    float edge2 = mapEdgeSide(point, vertex2, vertex0);

    edgePlanes[0] = edge0;
    edgePlanes[1] = 0.0f + edge1;
    edgePlanes[2] = 0.0f + edge2;
    edgePlanes[3] = point->x;
}

/* Stores the three edge values of the triangle for point (mapTriangleEdgePlanes) into edgePlanes. */
void x2_mapStoreEdgePlanes(float edgePlanes[4], const Vector4 *vertex0, const Vector4 *vertex1, const Vector4 *vertex2,
                           const Vector4 *point) {
    x2_mapTriangleEdgePlanes(edgePlanes, vertex0, vertex1, vertex2, point);
}

/*
 * Clip flags of the point against the triangle: the edge values judged against zero, keeping bits 0, 2 and 4 (an
 * edge value above zero). Nonzero when the point is outside.
 */
int x2_mapPointOutsideTriangle(const Vector4 *point, const Vector4 *vertex0, const Vector4 *vertex1,
                               const Vector4 *vertex2) {
    float edgePlanes[4];

    x2_mapTriangleEdgePlanes(edgePlanes, vertex0, vertex1, vertex2, point);
    return (int)(zgs_vec_clip_judgement(zgs_vec_make(edgePlanes[0], edgePlanes[1], edgePlanes[2], 0.0f), 0.0f) &
                 MAP_CLIP_OUTSIDE);
}

/*
 * Height of the plane through point with the plane vector normal at the x and z of origin:
 * ((point.x - origin.x) * normal.x + (point.z - origin.z) * normal.z) + point.y.
 */
f32 x2_mapPlaneDistance(const Vector4 *origin, const Vector4 *point, const Vector4 *normal) {
    f32 deltaX = point->x - origin->x;
    f32 deltaZ = point->z - origin->z;
    f32 sum = deltaX * normal->x + deltaZ * normal->z;

    return sum + point->y;
}

/* The block of the map, as UnduInit installed it. */
static MapFixupBlock *mapCurrentBlock;
extern unsigned char x2_elvActiveMask;
extern unsigned char x2_elvNoOutMask;

/*
 * The entries of the groups of a block. The original replaced the offsets of the loaded block by addresses in place
 * (UnduInit), and the groups and the keep-off flags held the addresses of the entries inside the file. An address
 * does not fit the 32-bit words of the file here, so the file keeps its offsets and the MapFixupEntry records that
 * the rest of the game holds live in an index: one record per distinct entry of the file (an entry may belong to
 * several groups) and, group after group, the record of each entry of the group in file order.
 *
 * The index is built from the file alone, which nothing else changes, so it can be built again whenever it is
 * missing. Indexes of a few blocks are kept so that the records a block handed out stay valid while another block is
 * current, as the addresses inside a loaded file did. A block whose file is loaded again (its flags without
 * MAP_BLOCK_FIXED_UP) gets a new index.
 */
typedef struct MapBlockIndex {
    const MapFixupBlock *block;
    MapFixupEntry **groupEntries;
    MapFixupEntry *entries;
} MapBlockIndex;

#define MAP_BLOCK_INDEX_COUNT 4

static MapBlockIndex mapBlockIndices[MAP_BLOCK_INDEX_COUNT];
static int mapBlockIndexNext;

static const MapFixupGroup *mapBlockGroup(const MapFixupBlock *block, int groupIndex) {
    return (const MapFixupGroup *)((const unsigned char *)block + block->groupOffsets[groupIndex]);
}

/* The address of a block offset. The original added the block address to every offset, zero included. */
static void *mapBlockAt(const MapFixupBlock *block, unsigned int offset) {
    return (unsigned char *)block + offset;
}

static void mapBlockIndexRelease(MapBlockIndex *index) {
    free(index->groupEntries);
    free(index->entries);
    index->block = 0;
    index->groupEntries = 0;
    index->entries = 0;
}

/* Builds the index of a block whose flags are MAP_BLOCK_VALID or MAP_BLOCK_LOADED; 0 when out of memory. */
static MapBlockIndex *mapBlockIndexBuild(const MapFixupBlock *block) {
    MapBlockIndex *index = 0;
    const MapFixupGroup *group;
    const MapFixupEntryData *data;
    MapFixupEntry *entry;
    size_t slotCount = 0;
    size_t slot = 0;
    size_t entryCount = 0;
    size_t search;
    int groupIndex;
    int entryIndex;

    for (search = 0; search < MAP_BLOCK_INDEX_COUNT; search++) {
        if (mapBlockIndices[search].block == block) {
            index = &mapBlockIndices[search];
            break;
        }
    }
    if (index == 0) {
        index = &mapBlockIndices[mapBlockIndexNext];
        mapBlockIndexNext = (mapBlockIndexNext + 1) % MAP_BLOCK_INDEX_COUNT;
    }
    mapBlockIndexRelease(index);

    for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
        slotCount += mapBlockGroup(block, groupIndex)->entryCount;
    }
    index->groupEntries = calloc(slotCount != 0 ? slotCount : 1, sizeof(*index->groupEntries));
    index->entries = calloc(slotCount != 0 ? slotCount : 1, sizeof(*index->entries));
    if (index->groupEntries == 0 || index->entries == 0) {
        mapBlockIndexRelease(index);
        return 0;
    }
    for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
        group = mapBlockGroup(block, groupIndex);
        for (entryIndex = 0; entryIndex < group->entryCount; entryIndex++) {
            data = mapBlockAt(block, group->entryOffsets[entryIndex]);
            entry = 0;
            for (search = 0; search < entryCount; search++) {
                if (index->entries[search].records == data->records) {
                    entry = &index->entries[search];
                    break;
                }
            }
            if (entry == 0) {
                entry = &index->entries[entryCount++];
                entry->recordCount = data->recordCount;
                entry->keepId = data->keepId;
                entry->vertices = mapBlockAt(block, data->verticesOffset);
                entry->planes = mapBlockAt(block, data->planesOffset);
                entry->kindTable = mapBlockAt(block, data->kindTableOffset);
                entry->records = (MapRecord *)data->records;
            }
            index->groupEntries[slot++] = entry;
        }
    }
    index->block = block;
    return index;
}

/* The index of a block that UnduInit has fixed up: the one kept, or a new one. */
static MapBlockIndex *mapBlockIndexFind(const MapFixupBlock *block) {
    int search;

    for (search = 0; search < MAP_BLOCK_INDEX_COUNT; search++) {
        if (mapBlockIndices[search].block == block) {
            return &mapBlockIndices[search];
        }
    }
    return mapBlockIndexBuild(block);
}

/*
 * Installs the map block and, the first time a loaded block is seen, fixes it up: builds the entries of its groups
 * and stores each entry of a keep-off group in its keep-off flag when that flag is not 0. Marks the block with
 * MAP_BLOCK_FIXED_UP, as the original did.
 */
void x2_UnduInit(MapFixupBlock *block) {
    MapBlockIndex *index;
    MapFixupEntry **entrySlot;
    MapFixupEntry *entry;
    const MapFixupGroup *group;
    int groupIndex;
    int entryIndex;

    mapCurrentBlock = block;
    if (block == 0) {
        return;
    }
    if (block->flags & MAP_BLOCK_FIXED_UP) {
        return;
    }
    switch (block->flags) {
    default:
        /* JP: ====未知のバージョンのIDデータです====
         * EN: ====This ID data is of an unknown version==== */
        printf("\075\075\075\075\314\244\303\316\244\316\245\320\241\274\245\270\245\347\245\363\244\316\111\104\245"
               "\307\241\274\245\277\244\307\244\271\075\075\075\075");
        mapCurrentBlock = 0;
        break;
    case MAP_BLOCK_VALID:
        index = mapBlockIndexBuild(block);
        if (index == 0) {
            mapCurrentBlock = 0;
            break;
        }
        entrySlot = index->groupEntries;
        for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
            group = mapBlockGroup(block, groupIndex);
            for (entryIndex = 0; entryIndex < group->entryCount; entryIndex++) {
                entry = *entrySlot++;
                if ((group->typeWord & 0xFF00) == MAP_GROUP_KEEP_OFF) {
                    if (x2_elvKeepOffFlags[entry->keepId] != 0) {
                        x2_elvKeepOffFlags[entry->keepId] = (uintptr_t)entry | 1;
                    }
                }
            }
        }
        break;
    }
    block->flags |= MAP_BLOCK_FIXED_UP;
}

/* Loads the current block: clears the elevator masks, sets every keep-off flag to 1, then stores each entry of the 0x0B
 * groups in its keep-off flag. */
void x2_mapLoadBlock(MapFixupBlock *block) {
    MapFixupBlock *current;
    MapBlockIndex *index;
    MapFixupEntry **entrySlot;
    const MapFixupGroup *group;
    int groupIndex;
    int entryIndex;
    int flagIndex;

    x2_mapRegisterBlock((MapBlockHeader *)block);
    x2_elvActiveMask = 0;
    x2_elvNoOutMask = 0;
    for (flagIndex = 0; flagIndex < MAP_KEEP_OFF_COUNT; flagIndex++) {
        x2_elvKeepOffFlags[flagIndex] = 1;
    }
    x2_UnduInit(block);
    current = mapCurrentBlock;
    if (current == 0) {
        return;
    }
    if (current->flags != MAP_BLOCK_LOADED) {
        return;
    }
    index = mapBlockIndexFind(current);
    if (index == 0) {
        return;
    }
    entrySlot = index->groupEntries;
    for (groupIndex = 0; groupIndex < current->groupCount; groupIndex++) {
        group = mapBlockGroup(current, groupIndex);
        for (entryIndex = 0; entryIndex < group->entryCount; entryIndex++) {
            if ((group->typeWord & 0xFF00) == MAP_GROUP_KEEP_OFF) {
                x2_elvKeepOffFlags[entrySlot[entryIndex]->keepId] = (uintptr_t)entrySlot[entryIndex] | 1;
            }
        }
        entrySlot += group->entryCount;
    }
}

/*
 * Entry of the current block's group whose type word is groupType; keepId < 0 selects the group's first entry,
 * otherwise the entry whose keep id is keepId. The original read the first entry slot of a group even when the group
 * had no entries (it then returned the word after the group); such a group gives 0 here.
 */
MapFixupEntry *x2_UnduDataGetHeader(int groupType, int keepId) {
    MapFixupBlock *block = mapCurrentBlock;
    MapBlockIndex *index;
    const MapFixupGroup *group;
    MapFixupEntry **entrySlot;
    MapFixupEntry **groupEntries;
    int groupIndex;
    int entryIndex;

    if (block == 0) {
        return 0;
    }
    if (!(block->flags & MAP_BLOCK_FIXED_UP)) {
        x2_UnduInit(block);
    }
    if (block->flags != MAP_BLOCK_LOADED) {
        return 0;
    }
    index = mapBlockIndexFind(block);
    if (index == 0) {
        return 0;
    }
    entrySlot = index->groupEntries;
    for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
        group = mapBlockGroup(block, groupIndex);
        groupEntries = entrySlot;
        entrySlot += group->entryCount;
        if (group->typeWord != groupType) {
            continue;
        }
        if (keepId < 0) {
            return group->entryCount != 0 ? groupEntries[0] : 0;
        }
        for (entryIndex = 0; entryIndex < group->entryCount; entryIndex++) {
            if (groupEntries[entryIndex]->keepId == keepId) {
                return groupEntries[entryIndex];
            }
        }
    }
    return 0;
}

/*
 * The work areas the original kept at the start of the scratchpad: the record set of a probe whose request names
 * none (UnduParamInit, mapSetupCollisionObject), and the probe request and record set that mapProbeScratchMove
 * runs. In the original that request lay over the start of the default record set; each one is only used for the
 * length of one probe.
 */
static MapRecordSet mapDefaultRecordSet;
static MapCollisionObject mapScratchMoveProbe;
static MapRecordSet mapScratchMoveRecordSet;

/* Resets a probe request to the default cross-check, height limit, the default record set and unit masks. */
void x2_UnduParamInit(MapCollisionObject *request) {
    request->record = 0;
    request->previousRecord = 0;
    request->flags = 0;
    request->bits = 0;
    request->count = 16;
    request->loopCount = 16;
    request->missCount = 0;
    request->probeEnabled = 0xFF;
    request->heightTolerance = 1.0f;
    request->distance = MAP_HEIGHT_NONE;
    request->block = 0;
    request->recordSet = &mapDefaultRecordSet;
    request->kind = 0;
    request->radius = 0.5f;
    request->keyMask = 0;
    request->keyValue = 1;
}

/*
 * Closest point of the edge edgeStart-edgeEnd to point, on x and z: with d = edgeEnd - edgeStart and
 * t = dot(point - edgeStart, d) / dot(d, d), writes (point - edgeStart) - d * t into offset (x and z, y = 0) and
 * returns its length. t itself is not clamped: when it is below 0 or above 1 (both judged with the clip flags of
 * (d.x * t, t, d.z * t)) the offset and the length are those of point - edgeStart instead, for either end. Lane w of
 * offset is left as it was: the original stored a register lane it had not written there.
 */
float x2_mapEdgeClosestPoint(Vector4 *offset, const Vector4 *point, const Vector4 *edgeStart, const Vector4 *edgeEnd) {
    float pointX = point->x - edgeStart->x;
    float pointZ = point->z - edgeStart->z;
    float edgeX = edgeEnd->x - edgeStart->x;
    float edgeZ = edgeEnd->z - edgeStart->z;
    float along = pointX * edgeX + pointZ * edgeZ;
    float lengthSquared = edgeX * edgeX + edgeZ * edgeZ;
    float t = zgs_vec_quotient(along, lengthSquared);
    Vector4 scaled = zgs_vec_make(edgeX * t, 1.0f * t, edgeZ * t, 0.0f);
    uint32_t clipFlags =
        zgs_vec_clip_push(zgs_vec_clip_judgement(scaled, 1.0f), zgs_vec_clip_judgement(scaled, 0.0f));
    float offsetX = pointX - scaled.x;
    float offsetZ = pointZ - scaled.z;
    float distance;

    offset->x = offsetX;
    offset->y = 0.0f;
    offset->z = offsetZ;
    distance = zgs_vec_root(offsetX * offsetX + offsetZ * offsetZ);
    if (clipFlags & MAP_CLIP_EDGE_CLAMPED) {
        distance = zgs_vec_root(pointX * pointX + pointZ * pointZ);
        offset->x = pointX;
        offset->z = pointZ;
    }
    return distance;
}

/*
 * Keeps the probe point off the open edges (neighbour -1) of the keep-off groups
 * in elvKeepOffFlags. First clamps z to the range of elevator 0 when elvActiveMask
 * has MAP_ELV_CLAMP_Z_LOW or MAP_ELV_CLAMP_Z_HIGH. Then, for each group whose Y range holds the point, a point
 * inside one of its triangles is moved past the nearest open edge (mode 1 by the
 * probe radius, mode 0 onto the edge); a point outside is pushed away from every
 * open edge nearer than the radius (mode 1 only; mode 0 has a zero limit).
 */
void x2_mapPushOutOfKeepOff(MapRecordSet *probe, Vector4 *point) {
    Vector4 elevatorPosition;
    Vector4 *vertices;
    Vector4 *triangleVertex[3];
    Vector4 *ringVertex[4];
    MapRecordGroup *group;
    MapRecord *candidate;
    MapRecord *edgeRecord;
    int insideTriangle;
    uintptr_t keepOffWord;
    int keepOffIndex;
    int recordIndex;
    int edgeRecordIndex;
    int edgeIndex;
    f32 pushLimit;
    f32 elevatorLimit;
    f32 edgeDistance;
    f32 pushScale;

    if (x2_elvActiveMask & (MAP_ELV_CLAMP_Z_LOW | MAP_ELV_CLAMP_Z_HIGH)) {
        x2_elvGetPosition(0, &elevatorPosition, 0);
        if (x2_elvActiveMask & MAP_ELV_CLAMP_Z_LOW) {
            elevatorLimit = (elevatorPosition.z - MAP_ELEVATOR_HALF_SPAN) + probe->radius;
            if (point->z < elevatorLimit) {
                point->z = elevatorLimit;
            }
        }
        if (x2_elvActiveMask & MAP_ELV_CLAMP_Z_HIGH) {
            elevatorLimit = (elevatorPosition.z + MAP_ELEVATOR_HALF_SPAN) - probe->radius;
            if (elevatorLimit < point->z) {
                point->z = elevatorLimit;
            }
        }
    }
    for (keepOffIndex = 0; keepOffIndex < MAP_KEEP_OFF_COUNT; keepOffIndex++) {
        keepOffWord = x2_elvKeepOffFlags[keepOffIndex];
        group = (MapRecordGroup *)(keepOffWord & ~(uintptr_t)MAP_KEEP_OFF_MODE_MASK);
        keepOffWord &= MAP_KEEP_OFF_MODE_MASK;
        if (group == 0) {
            continue;
        }
        if (!(point->y < group->vertices[0].y) && !(group->vertices[0].w < point->y)) {
            insideTriangle = 0;
            candidate = group->records;
            vertices = group->vertices;
            for (recordIndex = 0; recordIndex < group->recordCount; recordIndex++) {
                triangleVertex[0] = vertices + candidate->vertexIndex[0];
                triangleVertex[1] = vertices + candidate->vertexIndex[1];
                triangleVertex[2] = vertices + candidate->vertexIndex[2];
                if (!x2_mapPointOutsideTriangle(point, triangleVertex[0], triangleVertex[1], triangleVertex[2])) {
                    insideTriangle = 1;
                    break;
                }
                candidate++;
            }
            edgeRecord = group->records;
            probe->correction.vector.x = 0.0f;
            probe->correction.vector.w = 100.0f;
            probe->correction.vector.z = 0.0f;
            switch (keepOffWord) {
            default:
            case MAP_KEEP_OFF_MODE_EDGE: pushLimit = probe->correction.vector.x; break;
            case MAP_KEEP_OFF_MODE_RADIUS: pushLimit = probe->radius; break;
            }
            for (edgeRecordIndex = 0; edgeRecordIndex < group->recordCount; edgeRecordIndex++, edgeRecord++) {
                ringVertex[0] = vertices + edgeRecord->vertexIndex[0];
                ringVertex[3] = ringVertex[0];
                ringVertex[1] = vertices + edgeRecord->vertexIndex[1];
                ringVertex[2] = vertices + edgeRecord->vertexIndex[2];
                for (edgeIndex = 0; edgeIndex < 3; edgeIndex++) {
                    if (edgeRecord->neighbour[edgeIndex] == -1) {
                        edgeDistance = x2_mapEdgeClosestPoint(&probe->edgeOffset, point, ringVertex[edgeIndex],
                                                           ringVertex[edgeIndex + 1]);
                        if (insideTriangle) {
                            if (edgeDistance < probe->correction.vector.w) {
                                probe->correction.vector.x =
                                    probe->edgeOffset.x * (-1.0f - zgs_console_div(pushLimit, edgeDistance));
                                probe->correction.vector.z =
                                    probe->edgeOffset.z * (-1.0f - zgs_console_div(pushLimit, edgeDistance));
                                probe->correction.vector.w = edgeDistance;
                            }
                        } else if (edgeDistance < pushLimit) {
                            pushScale = zgs_console_div(pushLimit, edgeDistance) - 1.0f;
                            probe->correction.vector.x += probe->edgeOffset.x * pushScale;
                            probe->correction.vector.z += probe->edgeOffset.z * pushScale;
                        }
                    }
                }
            }
            point->x += probe->correction.vector.x;
            point->z += probe->correction.vector.z;
        }
    }
}

/* Plane distance of the probe origin to a record, or MAP_HEIGHT_NONE when the origin is outside the triangle. */
f32 x2_UnduCheckSub(const MapRecordSet *set, const MapRecord *record) {
    const Vector4 *origin = &set->origin;
    const Vector4 *vertices = set->vertices;
    const Vector4 *vertex0 = vertices + record->vertexIndex[0];
    const Vector4 *vertex1 = vertices + record->vertexIndex[1];
    const Vector4 *vertex2 = vertices + record->vertexIndex[2];

    if (x2_mapPointOutsideTriangle(origin, vertex0, vertex1, vertex2) == 0) {
        return x2_mapPlaneDistance(origin, vertex0, set->planes + record->planeIndex);
    }
    return MAP_HEIGHT_NONE;
}

/* Keeps a hit when it is nearer the origin height than the best hit so far; returns MAP_HIT_NONE, MAP_HIT_NEARER or
 * MAP_HIT_FIRST. */
int x2_UnduCheckSubHeightCheck(MapRecordSet *set, MapRecord *record, float height) {
    int hitStatus;
    float hitGap;
    float collisionGap;

    hitStatus = MAP_HIT_NONE;
    if (set->collisionHeight == MAP_HEIGHT_NONE) {
        hitStatus = MAP_HIT_FIRST;
    } else {
        hitGap = set->origin.y - height;
        if (hitGap < 0.0f) {
            hitGap = -hitGap;
        }
        collisionGap = set->origin.y - set->collisionHeight;
        if (collisionGap < 0.0f) {
            collisionGap = -collisionGap;
        }
        if (hitGap < collisionGap) {
            hitStatus = MAP_HIT_NEARER;
        }
    }
    switch (hitStatus) {
    case MAP_HIT_NEARER:
        if (set->origin.y + set->heightTolerance < height) {
            break;
        }
    case MAP_HIT_FIRST:
        set->collisionHeight = height;
        set->collisionRecord = record;
        break;
    default: break;
    }
    return hitStatus;
}

/* Scans the record table and passes each hit to UnduCheckSubHeightCheck unless its kind is 4. */
void x2_UnduCheckSubCheckAll(MapRecordSet *owner) {
    MapRecord *record;
    int recordIndex;
    float value;
    int kind;
    MapRecordSet *set = owner;

    record = set->records;
    if (x2_mapScanRegisteredNode(owner) == 0) {
        for (recordIndex = 0; recordIndex < set->recordCount; recordIndex++) {
            value = x2_UnduCheckSub(set, record);
            if (value != MAP_HEIGHT_NONE) {
                kind = record->kind;
                if (set->kindTable != 0) {
                    kind = set->kindTable[kind].kindCode;
                }
                if (kind != 4) {
                    x2_UnduCheckSubHeightCheck(set, record, value);
                }
            }
            record++;
        }
    }
}

/*
 * Tests the wall record against the probe key of the record set: the kind table or the key slot gives the key, which
 * is kept in hitKind; a masked compare returns 1 at once, and otherwise the request's flags and kind and the elevator
 * band decide. The elevator test compares the record set's origin height with the elevator position, which it keeps
 * in wallElevator.
 */
int x2_CheckWallAttr(MapRecordSet *set, const unsigned short *keySlot) {
    unsigned int recordKey;
    unsigned int keyKindBits;

    if (set->kindTable != 0) {
        recordKey = (unsigned int)set->kindTable[*keySlot].kindCode;
    } else {
        recordKey = *keySlot;
    }
    set->hitKind = (int)recordKey;
    if (((recordKey & set->keyMask) ^ set->keyValue) == 0) {
        return 1;
    }
    if (!(set->object->flags & 0x800) && (recordKey & 0xFFFFFF0F) == 3) {
        keyKindBits = (unsigned short)set->hitKind & 0xF0;

        if (keyKindBits == 0 || keyKindBits == ((unsigned int)set->object->probeEnabled << 4)) {
            return 1;
        }
    }
    if ((unsigned int)set->object->kind == 512) {
        if (set->hitKind == 0) {
            if ((x2_elvNoOutMask >> (set->hitKind & 7)) & 1) {
                return 1;
            }
        }
    } else if (((unsigned int)set->hitKind & 0xFFFFFF00) == 512) {
        if (((x2_elvActiveMask >> (set->hitKind & 7)) & 1) == 0) {
            return 1;
        }
        x2_elvGetPosition(set->hitKind & 7, &set->wallElevator, 0);
        if (set->origin.y < set->wallElevator.y - 0.5f || set->wallElevator.y + 0.5f < set->origin.y) {
            return 1;
        }
    }
    return 0;
}

/*
 * Walks the triangle record from point from toward point to. Returns 4 when to lies inside the triangle, the edge
 * number (1 to 3) of an open edge the segment leaves by, the edge number plus 256 when the neighbour across that edge
 * fails CheckWallAttr, 0 when no edge is crossed, and otherwise the address of the neighbour record: a result of 512
 * or more is a record.
 */
intptr_t x2_mapStepRecord(MapRecordSet *set, MapRecord *record, Vector4 *from, Vector4 *to) {
    int i;
    f32 zero;
    int nextVertex;
    int recordKind;
    int neighbour;
    MapRecord *neighbourRecord;
    MapRecordKind *kindTable;
    Vector4 *vertices;
    Vector4 *vertex0;
    Vector4 *vertex1;
    Vector4 *vertex2;
    Vector4 *edgeStart;
    Vector4 *edgeEnd;

    vertices = set->vertices;
    vertex0 = vertices + record->vertexIndex[0];
    vertex1 = vertices + record->vertexIndex[1];
    vertex2 = vertices + record->vertexIndex[2];
    set->triangleVertex[0] = vertex0;
    set->triangleVertex[1] = vertex1;
    set->triangleVertex[2] = vertex2;
    x2_mapStoreEdgePlanes(set->planeA, vertex0, vertex1, vertex2, to);
    if (set->planeA[0] <= 0.0f) {
        if (set->planeA[1] <= 0.0f) {
            if (set->planeA[2] <= 0.0f) {
                return 4;
            }
        }
    }
    x2_mapStoreEdgePlanes(set->planeB, vertex0, vertex1, vertex2, from);
    zero = 0.0f;
    for (i = 0; i < 3; i++) {
        if (!(set->planeB[i] <= zero && zero <= set->planeA[i] && (set->planeB[i] != zero || set->planeA[i] != zero))) {
            continue;
        }
        {
            f32 sideStart;
            f32 sideEnd;
            nextVertex = i + 1;
            if (nextVertex >= 3) {
                nextVertex = 0;
            }
            edgeStart = set->triangleVertex[i];
            edgeEnd = set->triangleVertex[nextVertex];
            /* The sides of the two ends of the edge against the segment from from to to. */
            sideStart = mapEdgeSide(edgeStart, from, to);
            sideEnd = mapEdgeSide(edgeEnd, from, to);
            if ((sideStart <= zero && zero <= sideEnd) || (zero <= sideStart && sideEnd <= zero)) {
                neighbour = record->neighbour[i];
                if (neighbour == -1) {
                    recordKind = record->kind;
                    kindTable = set->kindTable;
                    if (kindTable != 0) {
                        recordKind = kindTable[recordKind].kindCode;
                    }
                    set->hitKind = recordKind;
                    return i + 1;
                } else {
                    neighbourRecord = set->records + neighbour;
                    if (x2_CheckWallAttr(set, &neighbourRecord->kind) != 0) {
                        return i + 257;
                    }
                    return (intptr_t)neighbourRecord;
                }
            }
        }
    }
    return 0;
}

/* -0.0f: the slope marker for an edge parallel to the x axis. */
extern float x2_mapHorizontalSlope[];

/* The slopes are told apart by their bits: 0.0f for a vertical line, -0.0f for a horizontal one. */
#define FLOAT_BITS(x) zgs_vec_float_bits(x)

void x2_UnduCheckSubCrossCheck(MapRecordSet *set, MapCollisionObject *object, MapRecord *record) {
    Vector4 edgeVector;
    Vector4 *startPtr;
    Vector4 *endPtr;
    MapRecord *current;
    Vector4 *edgeStart;
    Vector4 *edgeEnd;
    Vector4 *crossStart;
    Vector4 *crossEnd;
    Vector4 *motionVec;
    float edgeAngle;
    float slideLength;
    float motionAngle;
    float moveX;
    float moveZ;
    float edgeVecX;
    float edgeVecZ;
    float moveSlope;
    float edgeSlope;
    float angleDelta;
    float hitX;
    float hitZ;
    float offsetX;
    float offsetZ;
    float motionLength;
    float reversedDelta;
    float wallDistance;
    float reachFraction;
    float startX;
    float startZ;
    float crossStartX;
    float crossStartZ;
    int exitCode;
    intptr_t stepResult;
    int nextIndex;

    endPtr = &set->origin;
    startPtr = &set->probeStart;
    current = record;
    set->blockCount = object->count;
    if (set->blockCount != 0) {
        for (;;) {
            set->triangleVertex[2] = 0;
            set->triangleVertex[1] = 0;
            set->triangleVertex[0] = 0;
            exitCode = 0;
            set->loopCount = object->loopCount;
            if (set->loopCount != 0) {
                do {
                    stepResult = x2_mapStepRecord(set, current, startPtr, endPtr);
                    if (stepResult < 512) {
                        if (stepResult == 4) {
                            x2_UnduCheckSubHeightCheck(
                                set, current,
                                x2_mapPlaneDistance(endPtr, set->triangleVertex[0], set->planes + current->planeIndex));
                        }
                        exitCode = (int)stepResult;
                        break;
                    }
                    current = (MapRecord *)stepResult;
                    set->loopCount--;
                } while (set->loopCount != 0);
            }
            exitCode = (exitCode < 512) ? exitCode : 0;
            if (set->hitKind == 4) {
                object->bits |= 0x10;
                set->collisionRecord = 0;
                set->collisionHeight = -1000.0f;
                x2_UnduCheckSubCheckAll(set);
                if (set->collisionRecord != 0) {
                    break;
                }
            }
            if (exitCode == 0) {
                break;
            }
            if (exitCode == 4) {
                break;
            }
            set->mask = exitCode;
            /* An edge code plus 256 (a wall neighbour) becomes the edge code. */
            exitCode = (unsigned char)exitCode;
            switch (object->flags & 7) {
            case 2: {
                slideLength = 0.0f;
                motionAngle = 0.0f;
                motionVec = set->motion;
                if (motionVec != 0) {
                    motionAngle = x2_mapHeadingXZ(motionVec);
                    slideLength = __builtin_sqrtf(motionVec->x * motionVec->x + motionVec->z * motionVec->z);
                }
                nextIndex = (exitCode < 3) ? exitCode : 0;
                edgeStart = set->triangleVertex[exitCode - 1];
                edgeEnd = set->triangleVertex[nextIndex];
                edgeVector.x = edgeEnd->x - edgeStart->x;
                edgeVector.z = edgeEnd->z - edgeStart->z;
                edgeAngle = x2_mapHeadingXZ(&edgeVector);
                angleDelta = edgeAngle - motionAngle;
                if (angleDelta < -1.5707964f) {
                    angleDelta += 6.2831855f;
                    while (angleDelta < -1.5707964f) {
                        angleDelta += 6.2831855f;
                    }
                }
                reversedDelta = angleDelta - 3.1415927f;
                if (angleDelta < 0.0f) {
                    angleDelta = -angleDelta;
                }
                if (reversedDelta < 0.0f) {
                    reversedDelta = -reversedDelta;
                }
                if (reversedDelta < angleDelta) {
                    edgeAngle += 3.1415927f;
                    angleDelta = reversedDelta;
                }
                slideLength *= x2_xglCos(angleDelta);
                if (set->motion != 0) {
                    endPtr->x = set->probeStart.x + x2_xglSin(edgeAngle) * slideLength;
                    endPtr->z = set->probeStart.z + x2_xglCos(edgeAngle) * slideLength;
                }
                current = record;
                exitCode = 0;
            } break;
            case 3: {
                int nextVertexIndex;

                nextVertexIndex = (exitCode < 3) ? exitCode : 0;
                crossStart = set->triangleVertex[exitCode - 1];
                crossEnd = set->triangleVertex[nextVertexIndex];
                crossStartX = crossStart->x;
                crossStartZ = crossStart->z;
                startX = startPtr->x;
                startZ = startPtr->z;
                moveX = endPtr->x - startX;
                moveZ = endPtr->z - startZ;
                if (-0.01f < moveX && moveX < 0.01f) {
                    moveSlope = 0.0f;
                } else if (-0.01f < moveZ && moveZ < 0.01f) {
                    moveSlope = x2_mapHorizontalSlope[0];
                } else {
                    moveSlope = zgs_console_div(moveZ, moveX);
                }
                edgeVecX = crossEnd->x - crossStartX;
                edgeVecZ = crossEnd->z - crossStartZ;
                if (-0.01f < edgeVecX && edgeVecX < 0.01f) {
                    edgeSlope = 0.0f;
                } else if (-0.01f < edgeVecZ && edgeVecZ < 0.01f) {
                    edgeSlope = x2_mapHorizontalSlope[0];
                } else {
                    edgeSlope = zgs_console_div(edgeVecZ, edgeVecX);
                }
                if (FLOAT_BITS(moveSlope) == 0) {
                    if (FLOAT_BITS(edgeSlope) == 0) {
                        float rangeHi;

                        hitZ = endPtr->z;
                        rangeHi = crossStartZ;
                        hitX = crossStartX;
                        if (crossStartZ < endPtr->z) {
                            rangeHi = endPtr->z;
                            hitZ = crossStartZ;
                        }
                        if (crossEnd->z < rangeHi) {
                            rangeHi = crossEnd->z;
                        }
                        if (rangeHi < hitZ) {
                            rangeHi = hitZ;
                        }
                        hitZ = rangeHi;
                    } else {
                        hitX = startPtr->x;
                        hitZ = edgeSlope * (hitX - crossStartX) + crossStartZ;
                    }
                } else if (FLOAT_BITS(edgeSlope) == 0) {
                    hitX = crossStartX;
                    hitZ = moveSlope * (hitX - startPtr->x) + startPtr->z;
                } else if (FLOAT_BITS(moveSlope) == 0x80000000) {
                    if (FLOAT_BITS(edgeSlope) == 0x80000000) {
                        float rangeLo;
                        float rangeHi;

                        rangeLo = endPtr->x;
                        rangeHi = crossStartX;
                        if (crossStartX < endPtr->x) {
                            rangeHi = endPtr->x;
                            rangeLo = crossStartX;
                        }
                        if (crossEnd->x < rangeHi) {
                            rangeHi = crossEnd->x;
                        }
                        if (rangeHi < rangeLo) {
                            rangeHi = rangeLo;
                        }
                        hitX = rangeHi;
                        hitZ = crossStartZ;
                    } else {
                        hitX = zgs_console_div(startPtr->z - crossStartZ, edgeSlope) + crossStartX;
                        hitZ = startPtr->z;
                    }
                } else if (FLOAT_BITS(edgeSlope) == 0x80000000) {
                    hitX = zgs_console_div(crossStartZ - startPtr->z, moveSlope) + startPtr->x;
                    hitZ = crossStartZ;
                } else {
                    hitX =
                        zgs_console_div((edgeSlope * crossStartX - crossStartZ) - moveSlope * startPtr->x + startPtr->z,
                                        edgeSlope - moveSlope);
                    hitZ = moveSlope * (hitX - startPtr->x) + startPtr->z;
                }
                offsetX = hitX - startPtr->x;
                offsetZ = hitZ - startPtr->z;
                wallDistance = __builtin_sqrtf(offsetX * offsetX + offsetZ * offsetZ);
                offsetX = endPtr->x - startPtr->x;
                offsetZ = endPtr->z - startPtr->z;
                wallDistance -= 0.001f;
                motionLength = __builtin_sqrtf(offsetX * offsetX + offsetZ * offsetZ);
                reachFraction = zgs_console_div(wallDistance, motionLength);
                hitX = startPtr->x + offsetX * reachFraction;
                hitZ = startPtr->z + offsetZ * reachFraction;
                set->origin.z = hitZ;
                set->origin.x = hitX;
                set->origin.y = set->collisionHeight =
                    x2_mapPlaneDistance(endPtr, set->triangleVertex[0], set->planes + current->planeIndex);
                set->collisionRecord = current;
                exitCode = 4;
            } break;
            case 1:
            default: {
                exitCode = 4;
            } break;
            }
            if (exitCode == 4) {
                break;
            }
            if (--set->blockCount == 0) {
                break;
            }
        }
    }
    if (set->blockCount == 0) {
        set->collisionRecord = record;
        set->collisionHeight = object->distance;
        set->origin.x = set->probeStart.x;
        set->origin.y = set->probeStart.y;
        set->origin.z = set->probeStart.z;
    }
}

int x2_mapWalkSegment(MapRecordSet *set, MapRecord *record, Vector4 *from, Vector4 *to) {
    int exitCode;
    intptr_t stepResult;

    exitCode = 0;
    set->triangleVertex[2] = 0;
    set->triangleVertex[1] = 0;
    set->triangleVertex[0] = 0;
    set->recordCursor = record;
    set->loopCount = set->object->loopCount;
    while (set->loopCount != 0) {
        stepResult = x2_mapStepRecord(set, record, from, to);
        record = (MapRecord *)stepResult;
        if (stepResult < 512) {
            exitCode = (int)stepResult;
            break;
        }
        set->recordCursor = record;
        set->loopCount--;
    }
    return exitCode < 512 ? exitCode : 0;
}

f32 x2_UnduCheckResultCheck(MapRecordSet *set, MapCollisionObject *object, Vector4 *normal) {
    unsigned short flags;
    int kind;

    flags = object->flags & 0xefff;
    object->flags = flags;
    object->bits = object->bits | (set->mask & 3);
    object->distance = set->collisionHeight;
    if (set->collisionRecord != 0) {
        object->previousRecord = object->record;
        object->record = set->collisionRecord;
        if (set->kindTable != 0) {
            kind = set->kindTable[set->collisionRecord->kind].kindCode;
        } else {
            kind = set->collisionRecord->kind;
        }
        object->kind = kind;
        if ((kind & ~0xff) == 0x200) {
            x2_elvGetPosition(kind & 0xf, &set->elv, 0);
            set->collisionHeight = set->elv.y;
        }
    } else {
        object->record = 0;
        object->kind = 0;
        if ((flags & 7) != 1) {
            return set->collisionHeight;
        }
    }
    if (set->motion != 0) {
        normal->x = set->origin.x;
        normal->y = set->origin.y;
        normal->z = set->origin.z;
    }
    return set->collisionHeight;
}

/*
 * Binds the object to its record set (or the default one) and stores the probe bounds; returns the set, or 0 when no
 * block is available. A delta with a lane whose bits are 0x7FFFFFFF means no motion. The original read the flags of
 * the current block before testing it for 0 (mapBindAndSnapObject can call this without a block); without a block that
 * read could only lead to UnduInit(0), which changes nothing, so it is skipped.
 */
MapRecordSet *x2_mapSetupCollisionObject(Vector4 *position, const Vector4 *delta, MapCollisionObject *object) {
    unsigned short recordCount;
    MapRecordSet *set;
    MapRecordGroup *block;

    set = object->recordSet;
    if (mapCurrentBlock != 0 && (mapCurrentBlock->flags & MAP_BLOCK_FIXED_UP) == 0) {
        x2_UnduInit(mapCurrentBlock);
    }
    block = object->block;
    if (set == 0) {
        set = &mapDefaultRecordSet;
    }
    if (block == 0) {
        if (mapCurrentBlock != 0) {
            if ((mapCurrentBlock->flags & 0x7f) == MAP_BLOCK_VALID) {
                block = x2_UnduDataGetHeader(256, -1);
                if (block == 0) {
                    return 0;
                }
            } else {
                return 0;
            }
        } else {
            return 0;
        }
    }
    set->vertices = block->vertices;
    recordCount = block->recordCount;
    set->recordCount = recordCount;
    set->heightTolerance = object->heightTolerance;
    set->collisionHeight = -1000.0f;
    set->planes = block->planes;
    set->records = block->records;
    set->kindTable = block->kindTable;
    set->object = object;
    set->collisionRecord = 0;
    object->bits = 0;
    set->probeStart.x = position->x;
    set->probeStart.y = position->y;
    set->probeStart.z = position->z;
    set->mask = 0;
    set->unmodeled_53 = 0;
    set->motion = (Vector4 *)delta;
    set->keyMask = object->keyMask;
    set->radius = object->radius;
    set->keyValue = object->keyValue;
    if (delta != 0 && (zgs_vec_float_bits(delta->x) == 0x7fffffff || zgs_vec_float_bits(delta->y) == 0x7fffffff ||
                       zgs_vec_float_bits(delta->z) == 0x7fffffff)) {
        set->motion = 0;
    }
    return set;
}

/* Moves the position to the centroid of the record triangle nearest to it in the object's record set. */
void x2_mapSnapToNearestTriangle(Vector4 *position, MapCollisionObject *object) {
    MapRecordSet *set = object->recordSet;
    const MapRecord *record;
    int i;
    float startX = position->x;
    float startZ;

    set->probeStart.x = startX;
    set->origin.x = startX;
    startZ = position->z;
    record = set->records;
    set->origin.w = 1000000.0f;
    set->probeStart.z = startZ;
    set->origin.z = startZ;
    for (i = 0; i < set->recordCount; i++) {
        const Vector4 *vertex0 = set->vertices + record->vertexIndex[0];
        const Vector4 *vertex1 = set->vertices + record->vertexIndex[1];
        const Vector4 *vertex2 = set->vertices + record->vertexIndex[2];
        float offsetX = (vertex0->x + vertex1->x + vertex2->x) / 3.0f - set->probeStart.x;
        float offsetZ = (vertex0->z + vertex1->z + vertex2->z) / 3.0f - set->probeStart.z;
        float distSq = offsetX * offsetX + offsetZ * offsetZ;
        if (distSq < set->origin.w) {
            set->origin.w = distSq;
            set->origin.x = offsetX;
            set->origin.z = offsetZ;
        }
        record++;
    }
    position->x = set->origin.x + set->probeStart.x;
    position->z = set->origin.z + set->probeStart.z;
}

void x2_mapBindAndSnapObject(Vector4 *position, MapCollisionObject *object) {
    if (x2_mapSetupCollisionObject(position, 0, object) != 0) {
        x2_mapSnapToNearestTriangle(position, object);
    }
}

int x2_mapPushOutByRadius(MapRecordSet *set, MapCollisionObject *object) {
    MapRecord *record;
    float angleStep;
    float distance;
    int i;
    int sampleCount;
    MapRecord *objectRecord;
    Vector4 *probeStartPtr;
    int vertexIndex0;
    int vertexIndex1;
    int vertexIndex2;

    if (1.0f < set->radius) {
        sampleCount = x2_F2I((set->radius * 2.0f) * 3.1415927f * 3.0f) / 4 * 4;
    } else {
        sampleCount = x2_F2I((set->radius * 2.0f) * 3.1415927f * 10.0f) / 4 * 4;
    }
    angleStep = zgs_console_div(6.2831855f, x2_I2F(sampleCount));
    record = set->collisionRecord;
    if (!record) {
        return 0;
    }
    set->savedProbeStart = set->probeStart;
    set->savedOrigin = set->origin;
    set->probeStart.x = set->origin.x;
    set->probeStart.y = set->origin.y;
    set->probeStart.z = set->origin.z;
    set->deltaX = 0.0f;
    set->deltaZ = 0.0f;
    set->hitFlag = 0.0f;
    for (i = 0; sampleCount > i; i++) {
        float sampleAngle;
        Vector4 *edgeStart;
        Vector4 *edgeEnd;
        int exitCode;
        int nextVertex;
        float edgeVecX;
        float edgeVecZ;
        float originOffsetX;
        float originOffsetZ;
        float lenSq;
        float projection;
        float offsetX;
        float offsetZ;
        float absX;
        float absZ;
        Vector4 *vertex0;
        Vector4 *vertex1;
        Vector4 *vertex2;
        Vector4 *savedOriginPtr;

        sampleAngle = x2_I2F(i) * angleStep;
        set->origin.x = set->probeStart.x + x2_xglCos(sampleAngle) * set->radius;
        set->origin.y = set->probeStart.y;
        set->origin.z = set->probeStart.z + x2_xglSin(sampleAngle) * set->radius;
        vertexIndex0 = record->vertexIndex[0];
        vertexIndex1 = record->vertexIndex[1];
        vertexIndex2 = record->vertexIndex[2];
        vertex2 = set->vertices + vertexIndex2;
        vertex1 = set->vertices + vertexIndex1;
        vertex0 = set->vertices + vertexIndex0;
        if (x2_mapPointOutsideTriangle(&set->origin, vertex0, vertex1, vertex2) == 0) {
            continue;
        }
        exitCode = x2_mapWalkSegment(set, record, &set->probeStart, &set->origin) & 0xff;
        if ((unsigned int)(exitCode - 1) >= 3) {
            continue;
        }
        nextVertex = (exitCode < 3) ? exitCode : 0;
        edgeEnd = set->triangleVertex[nextVertex];
        edgeStart = set->triangleVertex[exitCode - 1];
        edgeVecX = edgeEnd->x - edgeStart->x;
        set->edgeDx = edgeVecX;
        edgeVecZ = edgeEnd->z - edgeStart->z;
        set->edgeDz = edgeVecZ;
        lenSq = edgeVecX * edgeVecX + edgeVecZ * edgeVecZ;
        originOffsetX = set->origin.x - edgeStart->x;
        set->edgeSx = originOffsetX;
        originOffsetZ = set->origin.z - edgeStart->z;
        set->edgeSz = originOffsetZ;
        projection = zgs_console_div(originOffsetX * edgeVecX + originOffsetZ * edgeVecZ, lenSq);
        offsetX = originOffsetX - projection * edgeVecX;
        offsetZ = originOffsetZ - projection * edgeVecZ;
        absX = __builtin_fabsf(offsetX);
        absZ = __builtin_fabsf(offsetZ);
        if (absX >= 0.001f || absZ >= 0.001f) {
            set->probeStart.x -= offsetX;
            set->probeStart.z -= offsetZ;
            savedOriginPtr = &set->savedOrigin;
            probeStartPtr = &set->probeStart;
            x2_mapWalkSegment(set, record, savedOriginPtr, probeStartPtr);
            record = set->recordCursor;
            set->deltaX = -(set->probeStart.x - set->savedOrigin.x);
            set->deltaZ = -(set->probeStart.z - set->savedOrigin.z);
        }
    }
    set->collisionRecord = 0;
    set->collisionHeight = -1000.0f;
    if (record != 0) {
        set->origin.x = set->savedOrigin.x - set->deltaX;
        set->origin.y = set->savedOrigin.y;
        set->origin.z = set->savedOrigin.z - set->deltaZ;
        objectRecord = object->record;
        set->probeStart = set->savedProbeStart;
        if (objectRecord != 0) {
            record = objectRecord;
        } else {
            record = object->previousRecord;
        }
        distance = x2_UnduCheckSub(set, record);
        if (-1000.0f != distance) {
            x2_UnduCheckSubHeightCheck(set, record, distance);
        } else if (set->motion == 0) {
            x2_UnduCheckSubCheckAll(set);
        } else {
            x2_UnduCheckSubCrossCheck(set, object, record);
        }
    }
    return set->hitFlag != 0.0f;
}

/* Moves the probe: without a block it offsets the position by the bounds; otherwise it probes the record set and
 * returns the hit distance. */
f32 x2_UnduCheck(Vector4 *position, const Vector4 *delta, MapCollisionObject *object) {
    MapRecordSet *set;
    MapRecord *record;
    float distance;
    float recordDistance;
    float endX;
    float endY;
    float endZ;
    int pushOutCount;

    /* The failure block precedes the test in the original layout (b start; failed: ...; start:); it is the shared exit
     * of three paths (no block, no record set) and has no structured form: an if/else or early returns put it after the
     * main path. */
    goto start;
failed:
    object->distance = 0.0f;
    object->record = 0;
    object->kind = 0;
    return object->distance;
start: {
    if (mapCurrentBlock == 0) {
        if (delta != 0) {
            position->x += delta->x;
            position->y += delta->y;
            position->z += delta->z;
        }
        goto failed;
    }
    set = x2_mapSetupCollisionObject(position, delta, object);
    if (set == 0) {
        goto failed;
    }
    if ((object->flags & 0x200) != 0) {
        if (object->record == 0) {
            if (object->missCount >= 61) {
                x2_mapSnapToNearestTriangle(position, object);
                object->previousRecord = 0;
            } else {
                object->missCount++;
            }
        } else {
            object->missCount = 0;
        }
    }
    if (object->record == 0 || (object->flags & 0x5000) != 0 || (x2_gameWork.control & CONTROL_MAP_LOADED) != 0 ||
        (object->kind & ~0xff) == 0x200) {
        set->origin.x = set->probeStart.x;
        set->origin.y = set->probeStart.y;
        set->origin.z = set->probeStart.z;
        x2_UnduCheckSubCheckAll(set);
        distance = x2_UnduCheckResultCheck(set, object, position);
        if (distance == -1000.0f) {
            return distance;
        }
        if (set->motion == 0) {
            if ((object->flags & 0x100) != 0 && set->collisionRecord != 0) {
                return set->collisionHeight;
            }
            return distance;
        } else {
            set->collisionRecord = 0;
            set->collisionHeight = -1000.0f;
        }
    }
    if (object->record != 0) {
        record = object->record;
    } else {
        record = object->previousRecord;
    }
    endX = set->probeStart.x;
    endY = set->probeStart.y;
    endZ = set->probeStart.z;
    if (set->motion != 0) {
        endX += set->motion->x;
        endY += set->motion->y;
        endZ += set->motion->z;
    }
    set->origin.x = endX;
    set->origin.y = endY;
    set->origin.z = endZ;
    recordDistance = x2_UnduCheckSub(set, record);
    if (recordDistance != -1000.0f) {
        x2_UnduCheckSubHeightCheck(set, record, recordDistance);
    } else if (set->motion == 0) {
        x2_UnduCheckSubCheckAll(set);
    } else {
        x2_UnduCheckSubCrossCheck(set, object, record);
    }
    if ((object->flags & 0x100) != 0) {
        pushOutCount = 0;
        if (set->collisionRecord != 0) {
            while (pushOutCount < 32 && x2_mapPushOutByRadius(set, object) != 0) {
                pushOutCount++;
            }
        }
    }
    if ((set->object->flags & 0x800) == 0) {
        f32 hitDistance = x2_UnduCheckResultCheck(set, object, position);
        x2_mapPushOutOfKeepOff(set, position);
        return hitDistance;
    }
    return x2_UnduCheckResultCheck(set, object, position);
}
}

/* Runs a probe without motion at position with the scratch probe request and record set. */
void x2_mapProbeScratchMove(Vector4 *position) {
    MapCollisionObject *probe = &mapScratchMoveProbe;

    x2_UnduParamInit(probe);
    probe->recordSet = &mapScratchMoveRecordSet;
    x2_UnduCheck(position, 0, probe);
}

void x2_uwamonoPlayerUpdateDummy(void) {}

int x2_mapDummy(void) {
    return 0;
}

float x2_mapHorizontalSlope[1] = {-0.0f};
