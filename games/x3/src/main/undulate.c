#include "common.h"
#include "shared.h"
#include "main/undulate.h"
#include "vu0_macro.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
/* Block flags: 0x80 fixed up, 3 valid before fixup, 0x83 loaded. Group types: 0x04xx camera areas, 0x05xx moving
 * floors, 0x0Bxx keep-off blocks, 0x0F00 the grid index. */
#define MAP_BLOCK_FIXED_UP 0x80
#define MAP_BLOCK_VALID 3
#define MAP_BLOCK_LOADED 0x83
#define MAP_GROUP_KEEP_OFF 0x0B00
#define MAP_GROUP_GRID_INDEX 0x0F00

/* Load-time view of a MapFixupEntry: its three pointer words as plain integers, which UnduInit relocates by the block
 * address. */
typedef struct MapFixupEntryWords {
    unsigned char unmodeled_00[2];
    unsigned short keepId;           /* +0x02 */
    unsigned int vertexArrayAddress; /* +0x04 */
    unsigned int planeArrayAddress;  /* +0x08 */
    unsigned int kindTableAddress;   /* +0x0C */
} MapFixupEntryWords;

/* Group of entries: type word at +0x00, entry count at +0x02, relocation flag at +0x03. */
typedef struct MapFixupGroup {
    unsigned short groupType;               /* +0x00 */
    unsigned char blockRelativeOffsetCount; /* +0x02 */
    unsigned char relocated;                /* +0x03 */
    unsigned int blockRelativeOffsets;      /* +0x04, entry array of block-relative offsets */
} MapFixupGroup;

MapFixupEntry *UnduDataGetHeader(int groupType, int keepId);
MapRecordSet *x3_mapSetupCollisionObject(Vector4 *position, const int *delta, MapCollisionObject *collisionObject);
void x3_mapBindAndSnapObject(Vector4 *position, MapCollisionObject *collisionObject);
extern void *mapCurrentBlock;
extern int elvKeepOffFlags[];
void UnduInit(MapFixupBlock *block);
void x3_mapSnapToNearestTriangle(Vector4 *position, MapCollisionObject *collisionObject);
f32 x3_UnduCheck(Vector4 *position, const Vector4 *delta, MapCollisionObject *object);

typedef int s32;

extern MapCollisionObject x3_gMapSoundAreaObject;
extern unsigned char x3_gKeepOffFlags[];

void x3_mapSoundAreaInit(void);

/* Resets the sound area object and binds it to the first entry of group type 0x700, the sound area mesh (keep id -1).
 */
void x3_mapSoundAreaInit(void) {
    x3_mapCollisionObjectInit(&x3_gMapSoundAreaObject);
    x3_gMapSoundAreaObject.bits = 0x4800;
    x3_gMapSoundAreaObject.block = x3_mapRecordGroupFind(0x700, -1);
}

/* Binds the sound area object to the group 0x700 entry with keep id probeIndex. */
void x3_mapSoundAreaSelect(s32 probeIndex) {
    MapRecordGroup *probeGroup;

    probeGroup = x3_mapRecordGroupFind(0x700, probeIndex);
    x3_gMapSoundAreaObject.block = probeGroup;
}

/* Probes the sound area object at position: on a hit writes the distance to outDistance and returns the hit kind + 1,
 * else -1. */
s32 x3_mapSoundAreaProbe(Vector4 *position, f32 *outDistance) {
    f32 distance;
    u8 hitKind;

    if (x3_gMapSoundAreaObject.block != 0) {
        distance = x3_UnduCheck(position, 0, &x3_gMapSoundAreaObject);
        if (distance != -1000.0f) {
            hitKind = x3_gMapSoundAreaObject.kind;
            *outDistance = distance;
            return hitKind + 1;
        }
    }
    return -1;
}

/* Kind of the last hit of the sound area object, or -9999 when it has no block. */
s32 x3_mapSoundAreaHitKind(void) {
    if (x3_gMapSoundAreaObject.block == 0) {
        return -9999;
    }
    return (u8)x3_gMapSoundAreaObject.kind;
}

/* Active-flag byte of flagNumber in gKeepOffFlags. */
u8 x3_undulateFlagQuery(s32 flagNumber) {
    return x3_gKeepOffFlags[flagNumber];
}

/* Bit 0 (the active bit) of the active-flag byte of flagNumber. */
s32 x3_undulateFlagActive(s32 flagNumber) {
    return x3_gKeepOffFlags[flagNumber] & 1;
}

extern s32 x3_gCameraAreaMask;

/* Nonzero when bit bitIndex of gCameraAreaMask is set. */
s32 x3_undulateMaskTestBit(s32 bitIndex) {
    return x3_gCameraAreaMask & (1 << bitIndex);
}

/* Edge planes of the triangle in vf16-vf18 seen from the point in vf19: XZ cross products into vf4-vf6, signs into
 * vf1-vf3. */
void x3_mapTriangleEdgePlanes(void) {
    __asm__ __volatile__("vmula.xz ACC, vf19, vf20\n"
                         "vmadda.xz ACC, vf16, vf21\n"
                         "vmadd.xz vf4, vf17, vf23\n"
                         "vmula.xz ACC, vf19, vf21\n"
                         "vmadda.xz ACC, vf17, vf22\n"
                         "vmadd.xz vf5, vf18, vf23\n"
                         "vmula.xz ACC, vf19, vf22\n"
                         "vmadda.xz ACC, vf18, vf20\n"
                         "vmadd.xz vf6, vf16, vf23\n"
                         "vsubz.x vf1, vf4, vf4z\n"
                         "vsubz.x vf2, vf5, vf5z\n"
                         "vsubz.x vf3, vf6, vf6z\n"
                         "vaddx.y vf1, vf0, vf2x\n"
                         "vaddx.z vf1, vf0, vf3x\n"
                         :
                         :
                         : "memory");
}

/* Computes the triangle edge planes (mapTriangleEdgePlanes) and stores the four words of vf1 at edgePlanes. */
void x3_mapStoreEdgePlanes(f32 *edgePlanes) {
    __asm__ __volatile__("jal mapTriangleEdgePlanes\n\t"
                         "sqc2 vf1, 0(%0)"
                         :
                         : "r"(edgePlanes)
                         : "$31", "memory");
}

/* Nonzero when the point lies outside the triangle set up in the vector registers: the edge-plane clip flags, masked
 * with 0x15. */
int x3_mapPointOutsideTriangle(const Vector4 *point) {
    int clipFlags;
    int outside;

    __asm__ __volatile__("lqc2 $vf19, 0(%0)\n\t"
                         "vmr32.xyzw $vf1, $vf19\n\t"
                         "vmr32.xyzw $vf23, $vf1\n\t"
                         :
                         : "r"(point)
                         : "memory");
    x3_mapTriangleEdgePlanes();
    __asm__ __volatile__("vsub.xyzw $vf2, $vf0, $vf0\n\t"
                         "vclipw.xyz $vf1, $vf2w\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "cfc2 %1, $vi18\n\t"
                         "nop\n\t"
                         "andi %0, %1, 0x15\n\t"
                         : "=r"(outside), "=r"(clipFlags)
                         :
                         : "memory");
    return outside;
}

/* Distance from the point origin to the plane through point with normal normal. */
f32 x3_mapPlaneDistance(const Vector4 *origin, const Vector4 *point, const Vector4 *normal) {
    f32 planeDistance;

    __asm__ __volatile__("lqc2 vf2, 0(%0)" : : "r"(origin) : "memory");
    __asm__ __volatile__("lqc2 vf3, 0(%0)" : : "r"(point) : "memory");
    __asm__ __volatile__("lqc2 vf4, 0(%0)" : : "r"(normal) : "memory");
    __asm__ __volatile__("vsub.xz vf1, vf3, vf2" : : : "memory");
    __asm__ __volatile__("vmul.xz vf5, vf1, vf4" : : : "memory");
    __asm__ __volatile__("vaddz.x vf1, vf5, vf5z" : : : "memory");
    __asm__ __volatile__("vaddy.x vf5, vf1, vf3y" : : : "memory");
    __asm__ __volatile__("qmfc2.ni %0, vf5" : "=r"(planeDistance) : : "memory");
    return planeDistance;
}

static u32 sCurrentFixupBlock;
static u16 sMapFixupBlockHeaderWord;
extern s32 x3_mapSweepBlockCount;

extern s32 x3_mapSweepBlockEntries;

extern s32 x3_mapCameraAreaCount;

extern s32 x3_mapCameraAreaTable;

extern s32 x3_mapMovingFloorCount;
extern s32 x3_mapMovingFloorTable;
extern int x3_mapGridIndex;

typedef struct MapGridIndexHeader {
    unsigned int arrayCount;    /* +0x00 */
    void **firstArray;          /* +0x04 */
    unsigned int *secondArray;  /* +0x08 */
    unsigned int recordsOffset; /* +0x0C */
    unsigned char unmodeled_10[4];
    unsigned int endOffset; /* +0x14 */
} MapGridIndexHeader;

typedef struct MapGridRecord {
    unsigned char unmodeled_00[0x18];
    float scaleA; /* +0x18 */
    float scaleB; /* +0x1C */
    unsigned char unmodeled_20[0x10];
} MapGridRecord;

typedef struct MapFixupGroupSlot {
    volatile MapFixupGroup *group;
} MapFixupGroupSlot;

void x3_mapFixupBlockRelocate(MapFixupBlock *block);

/*
 * Fixes up a map block once: rebases its block-relative pointers by the block address and records the first
 * group of each kind in the D_0055xxxx globals. Sets MAP_BLOCK_FIXED_UP when done.
 */
void x3_mapFixupBlockRelocate(MapFixupBlock *block) {
    MapFixupGroupSlot *groupSlots;
    volatile MapFixupEntryWords **entryWords;
    volatile MapFixupEntryWords *blockEntry;
    MapFixupEntryWords *entryRecord;
    volatile MapFixupGroup *group;
    int groupIndex;
    int entryIndex;
    volatile MapFixupEntryWords **entrySlot;

    *(MapFixupBlock **)&sCurrentFixupBlock = block;
    if (block == 0) {
        return;
    }
    /* kept: the volatile read keeps the flag load before the switch (the match needs it). */
    if (((volatile MapFixupBlock *)block)->flags & MAP_BLOCK_FIXED_UP) {
        return;
    }
    switch (block->flags) {
    default: {
        *(MapFixupBlock **)&sCurrentFixupBlock = 0;
        x3_mapGridIndex = 0;
        x3_mapSweepBlockEntries = 0;
        x3_mapSweepBlockCount = 0;
        x3_mapCameraAreaTable = 0;
        x3_mapCameraAreaCount = 0;
        x3_mapMovingFloorTable = 0;
        x3_mapMovingFloorCount = 0;
        return;
    }
    case MAP_BLOCK_VALID:
        groupSlots = (MapFixupGroupSlot *)&block->firstGroup;
        groupIndex = block->groupCount;
        if (groupIndex == 0) {
            groupIndex = 0;
        }
        sMapFixupBlockHeaderWord = block->unmodeled_02;
        x3_mapGridIndex = 0;
        x3_mapSweepBlockEntries = 0;
        x3_mapSweepBlockCount = 0;
        x3_mapCameraAreaTable = 0;
        x3_mapCameraAreaCount = 0;
        x3_mapMovingFloorTable = 0;
        x3_mapMovingFloorCount = 0;
        for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
            groupSlots[groupIndex].group =
                (volatile MapFixupGroup *)((unsigned int)groupSlots[groupIndex].group + (unsigned int)block);
            if (groupSlots[groupIndex].group->groupType == MAP_GROUP_GRID_INDEX) {
                MapGridIndexHeader *gridIndex =
                    (MapGridIndexHeader *)&groupSlots[groupIndex].group->blockRelativeOffsets;
                MapGridRecord *records;
                int recordIndex;
                unsigned int arrayCount = gridIndex->arrayCount;
                int recordCount;

                gridIndex->firstArray = (void **)((uintptr_t)gridIndex->firstArray + (uintptr_t)block);
                gridIndex->secondArray = (unsigned int *)((uintptr_t)gridIndex->secondArray + (uintptr_t)block);
                for (entryIndex = 0; entryIndex < arrayCount; entryIndex++) {
                    gridIndex->firstArray[entryIndex] =
                        (void *)((uintptr_t)gridIndex->firstArray[entryIndex] + (uintptr_t)block);
                    gridIndex->secondArray[entryIndex] += (unsigned int)block;
                }
                records = (MapGridRecord *)((char *)gridIndex + gridIndex->recordsOffset);
                recordCount = (gridIndex->endOffset - gridIndex->recordsOffset) / (int)sizeof(MapGridRecord);
                for (recordIndex = 0; recordIndex < recordCount; recordIndex++) {
                    if (records[recordIndex].scaleA != 0.0f) {
                        records[recordIndex].scaleA = 1.0f / records[recordIndex].scaleA;
                    }
                    if (records[recordIndex].scaleB != 0.0f) {
                        records[recordIndex].scaleB = 1.0f / records[recordIndex].scaleB;
                    }
                }
                x3_mapGridIndex = (int)gridIndex;
            } else if (entryWords = (volatile MapFixupEntryWords **)&groupSlots[groupIndex].group->blockRelativeOffsets,
                       (groupSlots[groupIndex].group->groupType & 0xFF00) == MAP_GROUP_KEEP_OFF) {
                group = groupSlots[groupIndex].group;
                if (x3_mapSweepBlockEntries == 0) {
                    x3_mapSweepBlockEntries = (int)entryWords;
                    x3_mapSweepBlockCount = group->blockRelativeOffsetCount;
                }
                for (entryIndex = 0; entryIndex < groupSlots[groupIndex].group->blockRelativeOffsetCount;
                     entryIndex++) {
                    entryRecord = (MapFixupEntryWords *)((unsigned int)entryWords[entryIndex] + (unsigned int)block);
                    entryWords[entryIndex] = (volatile MapFixupEntryWords *)entryRecord;
                    entryRecord->vertexArrayAddress += (unsigned int)block;
                }
            } else if ((groupSlots[groupIndex].group->groupType & 0xFF00) == 0x0500) {
                group = groupSlots[groupIndex].group;
                if (x3_mapMovingFloorTable == 0) {
                    x3_mapMovingFloorTable = (int)entryWords;
                    x3_mapMovingFloorCount = group->blockRelativeOffsetCount;
                }
                for (entryIndex = 0; entryIndex < groupSlots[groupIndex].group->blockRelativeOffsetCount;
                     entryIndex++) {
                    volatile MapFixupEntryWords *entryRecord =
                        (volatile MapFixupEntryWords *)((unsigned int)entryWords[entryIndex] + (unsigned int)block);
                    entryWords[entryIndex] = entryRecord;
                    entryRecord->vertexArrayAddress += (unsigned int)block;
                    entryRecord->planeArrayAddress += (unsigned int)block;
                    entryRecord->kindTableAddress += (unsigned int)block;
                }
            } else if ((groupSlots[groupIndex].group->groupType & 0xFF00) == 0x0400) {
                group = groupSlots[groupIndex].group;
                if (x3_mapCameraAreaTable == 0) {
                    x3_mapCameraAreaTable = (int)entryWords;
                    x3_mapCameraAreaCount = group->blockRelativeOffsetCount;
                }
                for (entryIndex = 0; entryIndex < groupSlots[groupIndex].group->blockRelativeOffsetCount;
                     entryIndex++) {
                    volatile MapFixupEntryWords *entryRecord =
                        (volatile MapFixupEntryWords *)((unsigned int)entryWords[entryIndex] + (unsigned int)block);
                    entryWords[entryIndex] = entryRecord;
                    entryRecord->vertexArrayAddress += (unsigned int)block;
                    entryRecord->planeArrayAddress += (unsigned int)block;
                    entryRecord->kindTableAddress += (unsigned int)block;
                }
            } else {
                for (entryIndex = 0; entryIndex < groupSlots[groupIndex].group->blockRelativeOffsetCount;
                     entryIndex++) {
                    unsigned int *caseSlots = (unsigned int *)&groupSlots[groupIndex].group->blockRelativeOffsets;

                    blockEntry =
                        (volatile MapFixupEntryWords *)((unsigned int)entryWords[entryIndex] + (unsigned int)block);
                    entryWords[entryIndex] = blockEntry;
                    switch (groupSlots[groupIndex].group->relocated) {
                    case 0:
                        blockEntry->vertexArrayAddress += (unsigned int)block;
                        blockEntry->planeArrayAddress += (unsigned int)block;
                        blockEntry->kindTableAddress += (unsigned int)block;
                        break;
                    case 1: break;
                    case 3:
                        ((volatile MapFixupEntryWords *)caseSlots[entryIndex])->vertexArrayAddress +=
                            (unsigned int)block;
                        break;
                    }
                }
            }
        }
        break;
    }
    block->flags |= MAP_BLOCK_FIXED_UP;
}

void x3_keepOffSetAll(void);
void x3_slopeResetAll(void);
void x3_elevatorTableReset(void);
void x3_cameraAreaMaskSetAll(void);
void x3_mapFloorLightInit(void);

/*
 * Initialises the map collision state: fixes up the block, resets the flags and vectors and the probe defaults,
 * then binds the sound area object.
 */
void x3_mapCollisionInit(void) {
    /* kept: called through a no-argument type; the block that the callers pass to mapCollisionInit stays in the
     * argument register and goes on unchanged. */
    ((void (*)(void))x3_mapFixupBlockRelocate)();
    x3_keepOffSetAll();
    x3_slopeResetAll();
    x3_elevatorTableReset();
    x3_cameraAreaMaskSetAll();
    x3_mapFloorLightInit();
    x3_mapSoundAreaInit();
}

/*
 * Finds an entry of the current block with the given group type and keep id.
 * keepId -1 takes the first entry; for relocated type-3 groups it returns the entry's vertices.
 */
MapRecordGroup *x3_mapRecordGroupFind(int groupType, int keepId) {
    MapFixupBlock *block = *(MapFixupBlock **)&sCurrentFixupBlock;
    MapFixupGroup **groupSlot;
    MapFixupGroup *group;
    MapFixupEntry **entrySlot;
    MapFixupEntry *entry;
    int groupIndex;
    int entryIndex;

    if (block == 0) {
        return 0;
    }
    if (!(block->flags & MAP_BLOCK_FIXED_UP)) {
        x3_mapFixupBlockRelocate(block);
    }
    if (block->flags != MAP_BLOCK_LOADED) {
        return 0;
    }
    groupSlot = (MapFixupGroup **)&block->firstGroup;
    for (groupIndex = 0; groupIndex < block->groupCount; groupIndex++) {
        group = *groupSlot++;
        if (group->groupType != groupType) {
            continue;
        }
        entrySlot = (MapFixupEntry **)&group->blockRelativeOffsets;
        if (keepId < 0 && group->relocated != 3) {
            return *entrySlot;
        }
        for (entryIndex = 0; entryIndex < group->blockRelativeOffsetCount; entryIndex++, entrySlot++) {
            if (group->relocated == 0) {
                if ((*entrySlot)->keepId == keepId) {
                    return *entrySlot;
                }
            } else if (group->relocated == 3) {
                entry = *entrySlot;
                if (keepId == -1) {
                    return (MapRecordGroup *)entry->vertices;
                }
                return entry;
            } else {
                if ((*entrySlot)->keepId == keepId) {
                    return *entrySlot;
                }
            }
        }
    }
    return 0;
}

/*
 * Writes the default state of a collision object: no hit, unit weight 1.0, radius 0.5,
 * and the scratchpad record set (0x70000000).
 */
void x3_mapCollisionObjectInit(MapCollisionObject *collisionObject) {
    unsigned char count = 4;

    collisionObject->stepLimit = -56;
    collisionObject->wallClass = -1;
    collisionObject->distance = -1000.0f;
    collisionObject->recordSet = &SEF_SCRATCHPAD(MapRecordSet, 0x0);
    collisionObject->radius = 0.5f;
    collisionObject->movingFloorKeepId = 0;
    collisionObject->record = 0;
    collisionObject->previousRecord = 0;
    collisionObject->bits = 0;
    collisionObject->hitEdge = 0;
    collisionObject->missCount = 0;
    collisionObject->heightTolerance = 1.0f;
    collisionObject->block = 0;
    collisionObject->kind = 0;
    collisionObject->unitWeight = 1.0f;
    collisionObject->passCount = count;
}

/*
 * Squared XZ distance from point to the segment segmentStart-segmentEnd.
 * closestOffset gets the offset from the closest point; its w is 0 inside the segment, 1 past its end, 2 before its
 * start.
 */
f32 x3_mapEdgeClosestPoint(Vector4 *segmentStart, Vector4 *segmentEnd, Vector4 *point, Vector4 *closestOffset) {
    f32 segmentX;
    f32 segmentZ;
    f32 perpendicularX;
    f32 segmentT;
    f32 deltaX;
    f32 deltaZ;

    segmentX = segmentEnd->x - segmentStart->x;
    segmentZ = segmentEnd->z - segmentStart->z;
    perpendicularX = -segmentZ;
    segmentT = (perpendicularX * ((segmentStart->z - point->z) - segmentX) -
                segmentX * ((segmentStart->x - point->x) - perpendicularX)) /
               (segmentX * segmentX - segmentZ * perpendicularX);
    if (0.0f <= segmentT && segmentT <= 1.0f) {
        f32 insideX;
        f32 insideZ;
        insideX = point->x - (segmentStart->x + segmentX * segmentT);
        closestOffset->x = insideX;
        insideZ = point->z - (segmentStart->z + segmentZ * segmentT);
        closestOffset->z = insideZ;
        closestOffset->w = 0.0f;
        return insideX * insideX + insideZ * insideZ;
    }
    if (segmentT > 0.0f) {
        f32 endX;
        f32 endZ;
        endX = point->x - segmentEnd->x;
        closestOffset->x = endX;
        endZ = point->z - segmentEnd->z;
        closestOffset->z = endZ;
        closestOffset->w = 1.0f;
        return endX * endX + endZ * endZ;
    }
    {
        f32 startX;
        f32 startZ;
        startX = point->x - segmentStart->x;
        closestOffset->x = startX;
        startZ = point->z - segmentStart->z;
        closestOffset->z = startZ;
        closestOffset->w = 2.0f;
        return startX * startX + startZ * startZ;
    }
}

/*
 * Ray rayStart->rayEnd against the segment segStart->segEnd in XZ. On a crossing returns 1 and writes hit:
 * x and z pulled back from the segment, y the fraction along the segment, w the fraction along the ray.
 */
int x3_mapRaySegmentXZ(Vector4 *segStart, Vector4 *segEnd, Vector4 *rayStart, Vector4 *rayEnd, Vector4 *hit) {
    Vector4 segDelta;
    Vector4 rayDelta;
    f32 denominator;
    f32 numerator;
    f32 rayT;
    double absDeltaX;
    double absDeltaZ;

    segDelta.x = segEnd->x - segStart->x;
    segDelta.z = segEnd->z - segStart->z;
    rayDelta.x = rayEnd->x - rayStart->x;
    rayDelta.z = rayEnd->z - rayStart->z;
    denominator = rayDelta.x * segDelta.z - rayDelta.z * segDelta.x;
    if (denominator == 0.0f) {
        return 0;
    }
    numerator = segDelta.x * (rayStart->z - segStart->z) - segDelta.z * (rayStart->x - segStart->x);
    rayT = numerator / denominator;
    hit->w = rayT;
    if (!(0.0f <= rayT)) {
        return 0;
    }
    if (!(rayT <= 1.0f)) {
        return 0;
    }
    absDeltaX = segDelta.x;
    if (absDeltaX < 0.0) {
        absDeltaX = 0.0 - absDeltaX;
    }
    absDeltaZ = segDelta.z;
    if (absDeltaZ < 0.0) {
        absDeltaZ = 0.0 - absDeltaZ;
    }
    if (absDeltaX > absDeltaZ) {
        hit->y = ((rayStart->x + rayDelta.x * rayT) - segStart->x) / segDelta.x;
    } else {
        hit->y = ((rayStart->z + rayDelta.z * rayT) - segStart->z) / segDelta.z;
    }
    if (0.0f <= hit->y && hit->y <= 1.0f) {
        hit->x = segEnd->x - segDelta.x * (1.0f - hit->y) * 0.8f;
        hit->z = segEnd->z - segDelta.z * (1.0f - hit->y) * 0.8f;
        return 1;
    }
    return 0;
}

/* Probe state of the collision probes: the anchor is the collision object here (MapRecordSetProbe types that offset as
 * a vector). kept apart: the field types decide the emitted order. */
typedef struct MapRecordSetProbeState {
    unsigned char unmodeled_00[0x40];
    Vector4 motion; /* +0x40: origin minus probeStart */
    unsigned char unmodeled_50[0x08];
    MapCollisionObject *anchor; /* +0x58 */
    unsigned char unmodeled_5C[0x04];
    Vector4 *vertices; /* +0x60 */
    Vector4 *planes;   /* +0x64 */
    unsigned char unmodeled_68[0x0C];
    f32 collisionHeight;        /* +0x74 */
    MapRecord *collisionRecord; /* +0x78 */
    unsigned char unmodeled_7C[0x04];
    unsigned char blockCount; /* +0x80 */
    unsigned char loopCount;  /* +0x81 */
    unsigned char unmodeled_82[0x02];
    int hitKind;          /* +0x84 */
    unsigned int hitEdge; /* +0x88: vertex indices of the hit edge, low | high << 16 */
    unsigned char unmodeled_8C[0x14];
    f32 probeRadius; /* +0xA0 */
    unsigned char unmodeled_A4[0x2C];
    Vector4 *triangleVertex[3]; /* +0xD0 */
    unsigned char unmodeled_DC[0x04];
    Vector4 hit; /* +0xE0 */
    f32 passX;   /* +0xF0 */
    unsigned char unmodeled_F4[0x04];
    f32 passZ; /* +0xF8 */
    unsigned char unmodeled_FC[0x44];
    Vector4 *probeStart;       /* +0x140 */
    DoublewordVector4 *origin; /* +0x144 */
} MapRecordSetProbeState;

void x3_UnduCheckSubCrossCheck(MapRecordSetProbeState *set, MapCollisionObject *object, MapRecord *record);

typedef struct MapRecordBlock {
    unsigned short recordCount; /* +0x00 */
    unsigned short keepId;      /* +0x02 */
    Vector4 *vertices;          /* +0x04 */
    f32 yMax;                   /* +0x08 */
    f32 yMin;                   /* +0x0C */
    f32 xMax;                   /* +0x10 */
    f32 xMin;                   /* +0x14 */
    f32 zMax;                   /* +0x18 */
    f32 zMin;                   /* +0x1C */
    MapRecord records[1];       /* +0x20 */
} MapRecordBlock;

/* Reads the record count of a block at +0x00 through its own view (the count alone, kept apart: the loop bound decides
 * the emitted order). */
typedef union MapRecordBlockCount {
    MapRecordBlock block;
    unsigned short count;
} MapRecordBlockCount;

/*
 * Pushes the probe origin out of the open edges (neighbour -1) of a record block, five passes, and on a push
 * sets the collision height and runs UnduCheckSubCrossCheck.
 */
void x3_mapPushOriginOutOfOpenEdges(MapRecordSetProbeState *set, MapRecordBlock *block, MapRecord *result) {
    int passIndex;
    int recordIndex;
    int edgeIndex;
    MapRecord *record;
    MapRecord *records;
    Vector4 *edgeA;
    Vector4 *edgeB;
    Vector4 *vertices;
    f32 radiusSq;
    f32 distance;
    f32 zeroValue;
    int hitFlag;

    hitFlag = 0;
    records = block->records;
    radiusSq = set->probeRadius * set->probeRadius;
    vertices = block->vertices;
    for (passIndex = 4; passIndex >= 0; passIndex--) {
        zeroValue = 0.0f;
        set->passZ = zeroValue;
        set->passX = zeroValue;
        record = records;
        for (recordIndex = 0; recordIndex < ((MapRecordBlockCount *)block)->count; recordIndex++, record++) {
            for (edgeIndex = 0; edgeIndex < 3; edgeIndex++) {
                if (record->neighbour[edgeIndex] != -1) {
                    continue;
                }
                if (edgeIndex == 0) {
                    edgeA = vertices + record->vertexIndex[0];
                    edgeB = vertices + record->vertexIndex[1];
                } else if (edgeIndex == 1) {
                    edgeA = vertices + record->vertexIndex[1];
                    edgeB = vertices + record->vertexIndex[2];
                } else {
                    edgeA = vertices + record->vertexIndex[0];
                    edgeB = vertices + record->vertexIndex[2];
                }
                distance = x3_mapEdgeClosestPoint(edgeA, edgeB, &set->origin->vector, &set->hit);
                if (!(distance <= radiusSq)) {
                    continue;
                }
                distance = __builtin_sqrtf(distance);
                if (distance != zeroValue) {
                    set->hit.x = set->hit.x * (1.0f / distance);
                    set->hit.z = set->hit.z * (1.0f / distance);
                } else {
                    set->hit.x = 0.5f;
                    set->hit.z = 0.5f;
                }
                distance = set->probeRadius - distance;
                set->origin->vector.x = set->origin->vector.x + set->hit.x * distance;
                set->origin->vector.z = set->origin->vector.z + set->hit.z * distance;
                hitFlag = 1;
            }
        }
    }
    if (hitFlag != 0) {
        set->collisionHeight = -1000.0f;
        x3_UnduCheckSubCrossCheck(set, set->anchor, result);
    }
}

typedef struct MapRecordSetProbe {
    unsigned char unmodeled_00[0x58];
    Vector4 *anchor; /* +0x58 */
    unsigned char unmodeled_5C[0x18];
    f32 collisionHeight;        /* +0x74 */
    MapRecord *collisionRecord; /* +0x78 */
    unsigned char unmodeled_7C[0x24];
    f32 probeRadius; /* +0xA0 */
    unsigned char unmodeled_A4[0x3C];
    Vector4 hit; /* +0xE0 */
    f32 passX;   /* +0xF0 */
    unsigned char unmodeled_F4[0x04];
    f32 passZ; /* +0xF8 */
    unsigned char unmodeled_FC[0x44];
    Vector4 *probeStart;       /* +0x140 */
    DoublewordVector4 *origin; /* +0x144 */
} MapRecordSetProbe;

/*
 * Sweeps the open edges of a record block against the probe segment; each crossing moves the origin to the hit
 * and runs UnduCheckSubCrossCheck.
 */
void x3_mapSweepOpenEdges(MapRecordSetProbeState *set, MapRecordBlock *block, MapRecord *result) {
    int recordIndex;
    int edge;
    MapRecord *record;
    Vector4 *edgeA;
    Vector4 *edgeB;
    Vector4 *vertices;

    vertices = block->vertices;
    record = block->records;
    for (recordIndex = 0; recordIndex < block->recordCount; recordIndex++, record++) {
        for (edge = 0; edge < 3; edge++) {
            if (record->neighbour[edge] != -1) {
                continue;
            }
            if (edge == 0) {
                edgeA = vertices + record->vertexIndex[0];
                edgeB = vertices + record->vertexIndex[1];
            } else if (edge == 1) {
                edgeA = vertices + record->vertexIndex[1];
                edgeB = vertices + record->vertexIndex[2];
            } else {
                edgeA = vertices + record->vertexIndex[0];
                edgeB = vertices + record->vertexIndex[2];
            }
            if (x3_mapRaySegmentXZ(&set->origin->vector, set->probeStart, edgeA, edgeB, &set->hit)) {
                set->origin->vector.x = set->hit.x;
                set->origin->vector.z = set->hit.z;
                set->collisionHeight = -1000.0f;
                x3_UnduCheckSubCrossCheck(set, set->anchor, result);
            }
        }
    }
}

double fptodp(float value);
double dpAdd(double lhs, double rhs);
float dptofp(double value);

/*
 * Sweeps the probe's block list. Blocks whose flag (keep id - 1) is off are skipped. For the others, up to three
 * attempts move the sample fraction by 0.35 until the probe is inside the block box; then mapSweepOpenEdges runs, and
 * mapPushOriginOutOfOpenEdges too when the block's flag bit is active.
 */
void x3_mapSweepBlockList(MapRecordSetProbeState *set, MapRecord *result) {
    unsigned int blockCount;
    MapRecordBlock **blockTable;
    unsigned int blockIndex;
    int attemptIndex;
    MapRecordBlock *block;
    DoublewordVector4 *origin;
    Vector4 *probeStart;
    f32 sampleFraction;

    blockTable = (MapRecordBlock **)x3_mapSweepBlockEntries;
    blockCount = x3_mapSweepBlockCount;
    if (set->collisionRecord == 0) {
        return;
    }
    for (blockIndex = 0; blockIndex < blockCount; blockIndex++) {
        sampleFraction = 0.0f;
        if (!x3_undulateFlagQuery(blockTable[blockIndex]->keepId - 1)) {
            continue;
        }
        origin = set->origin;
        probeStart = set->probeStart;
        for (attemptIndex = 2; attemptIndex >= 0; attemptIndex--) {
            block = blockTable[blockIndex];
            set->passX = origin->vector.x + (probeStart->x - origin->vector.x) * sampleFraction;
            set->passZ = origin->vector.z + (probeStart->z - origin->vector.z) * sampleFraction;
            if (origin->vector.y < block->yMin - 0.01f || block->yMax + 0.01f < origin->vector.y ||
                set->passZ < block->zMin - set->probeRadius || block->zMax + set->probeRadius < set->passZ ||
                set->passX < block->xMin - set->probeRadius || block->xMax + set->probeRadius < set->passX) {
                sampleFraction = dptofp(dpAdd(fptodp(sampleFraction), 0.35));
                continue;
            }
            if (!x3_undulateFlagActive(blockIndex)) {
                x3_mapSweepOpenEdges(set, block, result);
            } else {
                x3_mapSweepOpenEdges(set, block, result);
                x3_mapPushOriginOutOfOpenEdges(set, block, result);
            }
            break;
        }
    }
}

/* .rodata named by the table in the other units (the strings are not read here); they follow
 * mapSweepBlockList, whose 0.35 double is the first item of this unit's .rodata. */
const char x3_gNameSeidText[8] = "seid";

const char x3_gNameCamxidText[8] = "camxid";

const char x3_gNameKeepoffText[8] = "keepoff";

const char x3_gNameSlopeoffText[16] = "slopeoff";

const char x3_gNameSlopeSpeedText[16] = "slopeSpeed";

const char x3_gNameSlopeSetText[16] = "slopeSet";

const char x3_gNameElvSetBoxText[16] = "elvSetBox";

const char x3_gNameElvMoveText[8] = "elvMove";

const char x3_gNameElvNoOutText[16] = "elvNoOut";

const char x3_gNameElvActiveText[16] = "elvActive";

/* Camera areas (group 0x04xx): sets the object kind (the camera code) from the kind table of the first triangle, in a
 * camera area mesh whose bit is switched on, that contains the probe origin. */
void x3_mapSetKindFromCameraAreas(MapRecordSet *set) {
    unsigned int groupCount = x3_mapCameraAreaCount;
    MapRecordGroup **groupTable = (MapRecordGroup **)x3_mapCameraAreaTable;
    unsigned int groupIndex;

    for (groupIndex = 0; groupIndex < groupCount; groupIndex++) {
        MapRecordGroup *group;
        MapRecord *record;
        Vector4 *vertices;
        Vector4 *upperCorner;
        Vector4 *lowerCorner;
        Vector4 *corner[3];
        int recordIndex;
        int found;

        if (x3_undulateMaskTestBit(groupTable[groupIndex]->keepId - 1) == 0) {
            continue;
        }
        group = groupTable[groupIndex];
        vertices = group->vertices;
        upperCorner = group->planes;
        lowerCorner = upperCorner + 1;
        if (set->origin->y < lowerCorner->y - 0.01f || upperCorner->y + 0.01f < set->origin->y ||
            set->origin->z < lowerCorner->z || upperCorner->z < set->origin->z || set->origin->x < lowerCorner->x ||
            upperCorner->x < set->origin->x) {
            continue;
        }
        found = 0;
        record = group->records;
        for (recordIndex = 0; recordIndex < group->recordCount; recordIndex++, record++) {
            corner[0] = vertices + record->vertexIndex[0];
            corner[1] = vertices + record->vertexIndex[1];
            corner[2] = vertices + record->vertexIndex[2];
            __asm__ __volatile__("lqc2 vf16, 0(%0)\n"
                                 "lqc2 vf17, 0(%1)\n"
                                 "lqc2 vf18, 0(%2)\n"
                                 "vmr32.xyzw vf1, vf16\n"
                                 "vmr32.xyzw vf2, vf17\n"
                                 "vmr32.xyzw vf3, vf18\n"
                                 "vmr32.xyzw vf20, vf1\n"
                                 "vmr32.xyzw vf21, vf2\n"
                                 "vmr32.xyzw vf22, vf3\n"
                                 :
                                 : "r"(corner[0]), "r"(corner[1]), "r"(corner[2])
                                 : "memory");
            if (x3_mapPointOutsideTriangle(set->origin) == 0) {
                found = 1;
                break;
            }
        }
        if (found) {
            set->collisionObject->kind = group->kindTable[record->kind].kindCode;
        }
    }
}

#define MAP_HEIGHT_NONE -1000.0f

/* Plane distance of the probe origin to a record, or MAP_HEIGHT_NONE when the origin is outside the triangle. */
f32 x3_mapRecordPlaneDistance(const MapRecordSet *triangleSet, const MapRecord *candidateTriangle) {
    const Vector4 *origin = triangleSet->origin;
    const Vector4 *vertices = triangleSet->vertices;
    const Vector4 *firstCorner = vertices + candidateTriangle->vertexIndex[0];
    const Vector4 *secondCorner = vertices + candidateTriangle->vertexIndex[1];
    const Vector4 *thirdCorner = vertices + candidateTriangle->vertexIndex[2];
    __asm__ __volatile__("lqc2 vf16, 0(%0)" : : "r"(firstCorner) : "memory");
    __asm__ __volatile__("lqc2 vf17, 0(%0)" : : "r"(secondCorner) : "memory");
    __asm__ __volatile__("lqc2 vf18, 0(%0)" : : "r"(thirdCorner) : "memory");
    __asm__ __volatile__("vmr32.xyzw vf1, vf16" : : : "memory");
    __asm__ __volatile__("vmr32.xyzw vf2, vf17" : : : "memory");
    __asm__ __volatile__("vmr32.xyzw vf3, vf18" : : : "memory");
    __asm__ __volatile__("vmr32.xyzw vf20, vf1" : : : "memory");
    __asm__ __volatile__("vmr32.xyzw vf21, vf2" : : : "memory");
    __asm__ __volatile__("vmr32.xyzw vf22, vf3" : : : "memory");
    if (x3_mapPointOutsideTriangle(origin) == 0) {
        return x3_mapPlaneDistance(origin, firstCorner, triangleSet->planes + candidateTriangle->planeIndex);
    }
    return MAP_HEIGHT_NONE;
}

f32 x3_mapSegmentDistanceXZ(const Vector4 *start, const Vector4 *end, const Vector4 *point);

/* XZ distance from point to the segment start-end, the projection clamped to the segment. */
f32 x3_mapSegmentDistanceXZ(const Vector4 *start, const Vector4 *end, const Vector4 *point) {
    f32 segmentX = end->x - start->x;
    f32 segmentZ = end->z - start->z;
    f32 offsetX = point->x - start->x;
    f32 offsetZ = point->z - start->z;
    f32 projection = (segmentX * offsetX + segmentZ * offsetZ) / (segmentX * segmentX + segmentZ * segmentZ);

    if (projection < 0.0f) {
        projection = 0.0f;
    }
    if (projection > 1.0f) {
        projection = 1.0f;
    }
    offsetX = point->x - (segmentX * projection + start->x);
    offsetZ = point->z - (segmentZ * projection + start->z);
    return __builtin_sqrtf(offsetX * offsetX + offsetZ * offsetZ);
}

f32 x3_UnduCheckSub(MapRecordSet *triangleSet, MapRecord *candidateTriangle);

/* Plane distance of the origin to a record when the origin is within 0.02 of one of its edges, else MAP_HEIGHT_NONE. */
f32 x3_UnduCheckSub(MapRecordSet *triangleSet, MapRecord *candidateTriangle) {
    Vector4 *origin = triangleSet->origin;
    Vector4 *first = triangleSet->vertices + candidateTriangle->vertexIndex[0];
    Vector4 *second = triangleSet->vertices + candidateTriangle->vertexIndex[1];
    Vector4 *third = triangleSet->vertices + candidateTriangle->vertexIndex[2];

    if (x3_mapSegmentDistanceXZ(first, second, origin) <= 0.02f) {
        return x3_mapPlaneDistance(origin, first, triangleSet->planes + candidateTriangle->planeIndex);
    }
    if (x3_mapSegmentDistanceXZ(second, third, origin) <= 0.02f) {
        return x3_mapPlaneDistance(origin, first, triangleSet->planes + candidateTriangle->planeIndex);
    }
    if (x3_mapSegmentDistanceXZ(first, third, origin) <= 0.02f) {
        return x3_mapPlaneDistance(origin, first, triangleSet->planes + candidateTriangle->planeIndex);
    }
    return MAP_HEIGHT_NONE;
}

/* Height status of a record set probe: no hit, a hit nearer the origin height than the best so far, or the first hit.
 */
#define MAP_HIT_NONE 0
#define MAP_HIT_NEARER 1
#define MAP_HIT_FIRST 2

/* Keeps candidateTriangle as the collision record when its height is nearer the origin height than the best hit so far.
 * Returns MAP_HIT_NONE, MAP_HIT_NEARER or MAP_HIT_FIRST. */
int x3_mapCheckSubHeightCheck(MapRecordSet *triangleSet, MapRecord *candidateTriangle, float height) {
    int hitStatus;
    float hitGap;
    float collisionGap;

    hitStatus = MAP_HIT_NONE;
    if (triangleSet->collisionHeight == MAP_HEIGHT_NONE) {
        hitStatus = MAP_HIT_FIRST;
    } else {
        hitGap = triangleSet->origin->y - height;
        if (hitGap < 0.0f) {
            hitGap = -hitGap;
        }
        collisionGap = triangleSet->origin->y - triangleSet->collisionHeight;
        if (collisionGap < 0.0f) {
            collisionGap = -collisionGap;
        }
        if (hitGap < collisionGap) {
            hitStatus = MAP_HIT_NEARER;
        }
    }
    switch (hitStatus) {
    case MAP_HIT_NEARER:
        if (triangleSet->origin->y + triangleSet->heightTolerance < height) {
            break;
        }
    case MAP_HIT_FIRST:
        triangleSet->collisionHeight = height;
        triangleSet->collisionRecord = candidateTriangle;
        break;
    default: break;
    }
    return hitStatus;
}

f32 x3_mapRecordPlaneDistance(const MapRecordSet *triangleSet, const MapRecord *candidateTriangle);
int x3_mapCheckGridCells(MapRecordSet *set, int flag);
int x3_mapCheckSubHeightCheck(MapRecordSet *triangleSet, MapRecord *candidateTriangle, float height);

/* Walks the record set and passes each hit record to mapCheckSubHeightCheck unless its kind is 4. */
void x3_mapCheckAll(MapRecordSet *owner) {
    MapRecord *candidateTriangle;
    int triangleIndex;
    int triangleKind;
    f32 planeDistance;
    MapRecordSet *triangleSet = owner;

    candidateTriangle = triangleSet->records;
    if (x3_mapGridIndex != 0 && x3_mapCheckGridCells(triangleSet, 0) != 0) {
        return;
    }
    for (triangleIndex = 0; triangleIndex < triangleSet->triangleCount; triangleIndex++) {
        planeDistance = x3_mapRecordPlaneDistance(triangleSet, candidateTriangle);
        if (planeDistance != MAP_HEIGHT_NONE) {
            triangleKind = candidateTriangle->kind;
            if (triangleSet->kindTable != 0) {
                triangleKind = triangleSet->kindTable[triangleKind].kindCode;
            }
            if (triangleKind != 4) {
                x3_mapCheckSubHeightCheck(triangleSet, candidateTriangle, planeDistance);
            }
        }
        candidateTriangle++;
    }
}

/* Like mapCheckAll, but takes each record's distance from UnduCheckSub (edge proximity); runs unless mapCheckGridCells
 * handled the set. */
void x3_mapCheckAllByProbeDistance(MapRecordSet *triangleSet) {
    MapRecord *candidateTriangle;
    MapRecordKind *recordKinds;
    MapRecordSet *owner;
    f32 distance;
    s32 triangleIndex;
    s32 triangleKind;

    owner = triangleSet;
    candidateTriangle = owner->records;
    if (x3_mapGridIndex == 0 || x3_mapCheckGridCells(triangleSet, 1) == 0) {
        triangleIndex = 0;
        if (owner->triangleCount > 0) {
            do {
                distance = x3_UnduCheckSub(owner, candidateTriangle);
                if (distance != MAP_HEIGHT_NONE) {
                    recordKinds = owner->kindTable;
                    triangleKind = candidateTriangle->kind;
                    if (recordKinds != 0) {
                        triangleKind = recordKinds[triangleKind].kindCode;
                    }
                    if (triangleKind != 4) {
                        x3_mapCheckSubHeightCheck(owner, candidateTriangle, distance);
                    }
                }
                triangleIndex += 1;
                candidateTriangle += 1;
            } while (triangleIndex < owner->triangleCount);
        }
    }
}

typedef union MapFloat {
    float asFloat;
    int asInt;
} MapFloat;

int x3_elevatorTestActive(int elevatorIndex);
int x3_elevatorTestExitOpen(int elevatorIndex);
void x3_elevatorModelPositionWords(int elevatorIndex, MapFloat *out);

/*
 * Returns 1 when the record blocks the probe, 0 otherwise: a kind-3 record whose attribute matches the object, or the
 * 0x200 map-flag cases with a height step of 0.5 or more.
 */
int x3_mapRecordBlocksProbe(MapRecordSet *set, MapRecord *record) {
    MapCollisionObject *object;
    int hitKind;
    int objectKind;
    double offset;

    if (set->kindTable != 0) {
        hitKind = set->kindTable[record->kind].kindCode;
    } else {
        hitKind = record->kind;
    }
    set->hitKind = hitKind;
    object = set->collisionObject;
    if ((object->bits & 0x800) == 0 && (hitKind & 0xffffff0f) == 3) {
        int attribute = (unsigned short)set->hitKind & 0xf0;

        if (attribute == 0 || attribute == (object->wallClass << 4)) {
            return 1;
        }
    }
    objectKind = object->kind;
    if ((objectKind & 0xffffff00) == 0x200) {
        if ((set->hitKind & 0xffffff00) != 0x200) {
            if (x3_elevatorTestExitOpen(objectKind & 0xf) == 0) {
                return 1;
            }
            offset = (set->edgeStart->y + set->edgeEnd->y) * 0.5f - set->origin->y;
            if (offset < 0.0) {
                offset = 0.0 - offset;
            }
            if (offset >= 0.5) {
                return 1;
            }
        }
    } else if ((set->hitKind & 0xffffff00) == 0x200) {
        int elevatorIndex = set->hitKind & 0xf;

        if (x3_elevatorTestActive(elevatorIndex) == 0) {
            return 1;
        }
        x3_elevatorModelPositionWords(elevatorIndex, (MapFloat *)set->probePoint);
        offset = set->probePoint[1] - set->origin->y;
        if (offset < 0.0) {
            offset = 0.0 - offset;
        }
        if (offset >= 0.5) {
            return 1;
        }
    }
    return 0;
}

float x3_MMathCalcLength(const Vector4 *vector);
void x3_slopeApplyPush(Vector4 *dst, Vector4 *src, unsigned int index);

/*
 * Edge test of a flagged record against the probe segment: returns 1 when the segment is parallel or its crossing falls
 * outside the edge, 0 when it crosses inside (or the flag gate fails).
 */
int x3_mapRecordEdgeMissesSegment(MapRecordSet *set, MapRecord *record) {
    DoublewordAlignedVector4 side;
    unsigned int flags;
    unsigned int sideIndex;
    float cross;
    float edgeParam;
    Vector4 *probe;

    flags = set->hitKind;
    if ((flags & 0xffff0000) == 0x10000 && set->collisionObject->kind != flags && (flags & 0xf00) == 0 &&
        (flags & 0xf) >= 4) {
        sideIndex = (flags >> 4) & 0xf;
        side = (DoublewordAlignedVector4){set->pointX, 0.0f, set->pointZ, 1.0f};
        side.w = x3_MMathCalcLength((Vector4 *)&side);
        x3_slopeApplyPush(&side, &side, sideIndex);
        {
            DoublewordAlignedVector4 recordEdge;

            {
                DoublewordAlignedVector4 edgeTemp;
                Vector4 *end = set->edgeEnd;
                Vector4 *start = set->edgeStart;

                edgeTemp.x = start->x - end->x;
                edgeTemp.y = 0.0f;
                edgeTemp.z = start->z - end->z;
                edgeTemp.w = 1.0f;
                recordEdge = edgeTemp;
            }
            cross = side.x * recordEdge.z - side.z * recordEdge.x;
            if (cross == 0.0f) {
                return 1;
            }
            probe = set->probeStart;
            edgeParam =
                (recordEdge.x * (probe->z - set->edgeEnd->z) - recordEdge.z * (probe->x - set->edgeEnd->x)) / cross;
            if (0.0f <= edgeParam && edgeParam <= 1.0f) {
                return 0;
            }
            return 1;
        }
    }
    return 0;
}

/*
 * Finds the edge of the record that the probe move crosses: returns 4 when the probe stays inside, i + 1 for an open
 * edge i, i + 257 when the neighbour blocks, otherwise the neighbour record to continue from (0 when none).
 */
int x3_mapStepRecord(MapRecordSet *set, MapRecord *record, Vector4 *probeStart, Vector4 *probeEnd) {
    s32 i;
    s32 j;
    s32 neighbourIndex;
    s32 kindValue;
    MapRecord *neighbourRecord;
    Vector4 *edgeStart;
    Vector4 *edgeEnd;
    f32 crossStart;
    f32 crossEnd;

    set->triangleVertex[0] = set->vertices + record->vertexIndex[0];
    set->triangleVertex[1] = set->vertices + record->vertexIndex[1];
    set->triangleVertex[2] = set->vertices + record->vertexIndex[2];
    __asm__ __volatile__("lqc2 $vf16, 0(%0)\n\t"
                         "lqc2 $vf17, 0(%1)\n\t"
                         "lqc2 $vf18, 0(%2)\n\t"
                         "vmr32.xyzw $vf1, $vf16\n\t"
                         "vmr32.xyzw $vf2, $vf17\n\t"
                         "vmr32.xyzw $vf3, $vf18\n\t"
                         "vmr32.xyzw $vf20, $vf1\n\t"
                         "vmr32.xyzw $vf21, $vf2\n\t"
                         "vmr32.xyzw $vf22, $vf3\n\t"
                         "lqc2 $vf19, 0(%3)\n\t"
                         "vmr32.xyzw $vf1, $vf19\n\t"
                         "vmr32.xyzw $vf23, $vf1\n\t"
                         :
                         : "r"(set->triangleVertex[0]), "r"(set->triangleVertex[1]), "r"(set->triangleVertex[2]),
                           "r"(probeEnd)
                         : "memory");
    x3_mapStoreEdgePlanes(set->planeA);
    if (set->planeA[0] <= 0.0f && set->planeA[1] <= 0.0f && set->planeA[2] <= 0.0f) {
        return 4;
    }
    __asm__ __volatile__("lqc2 $vf19, 0(%0)\n\t"
                         "vmr32.xyzw $vf1, $vf19\n\t"
                         "vmr32.xyzw $vf23, $vf1\n\t"
                         :
                         : "r"(probeStart)
                         : "memory");
    x3_mapStoreEdgePlanes(set->planeB);
    __asm__ __volatile__("lqc2 $vf25, 0(%0)\n\t"
                         "lqc2 $vf26, 0(%1)\n\t"
                         "vmr32.xyzw $vf1, $vf25\n\t"
                         "vmr32.xyzw $vf2, $vf26\n\t"
                         "vmr32.xyzw $vf28, $vf1\n\t"
                         "vmr32.xyzw $vf29, $vf2\n\t"
                         :
                         : "r"(probeStart), "r"(probeEnd)
                         : "memory");
    for (i = 0; i < 3; i++) {
        if (!(set->planeB[i] <= 0.0f && 0.0f <= set->planeA[i] &&
              !(set->planeB[i] == 0.0f && set->planeA[i] == 0.0f))) {
            continue;
        }
        edgeStart = set->triangleVertex[i];
        set->edgeStart = edgeStart;
        j = i + 1;
        if (j >= 3) {
            j = 0;
        }
        edgeEnd = set->triangleVertex[j];
        set->edgeEnd = edgeEnd;
        __asm__ __volatile__("lqc2 $vf3, 0(%2)\n\t"
                             "lqc2 $vf24, 0(%3)\n\t"
                             "vmr32.xyzw $vf1, $vf3\n\t"
                             "vmr32.xyzw $vf2, $vf24\n\t"
                             "vmr32.xyzw $vf4, $vf1\n\t"
                             "vmr32.xyzw $vf27, $vf2\n\t"
                             "vmula.xz ACC, vf3, vf28\n\t"
                             "vmadda.xz ACC, vf25, vf29\n\t"
                             "vmadd.xz vf2, vf26, vf4\n\t"
                             "vmula.xz ACC, vf24, vf28\n\t"
                             "vmadda.xz ACC, vf25, vf29\n\t"
                             "vmadd.xz vf4, vf26, vf27\n\t"
                             "vsubz.x vf1, vf2, vf2z\n\t"
                             "vsubz.x vf3, vf4, vf4z\n\t"
                             "qmfc2.ni %0, vf1\n\t"
                             "qmfc2.ni %1, vf3\n\t"
                             : "=r"(crossStart), "=r"(crossEnd)
                             : "r"(edgeStart), "r"(edgeEnd)
                             : "memory");
        if ((crossStart <= 0.0f && 0.0f <= crossEnd) || (0.0f <= crossStart && crossEnd <= 0.0f)) {
            neighbourIndex = record->neighbour[i];
            if (neighbourIndex == -1) {
                kindValue = record->kind;
                if (set->kindTable != 0) {
                    kindValue = set->kindTable[record->kind].kindCode;
                }
                set->hitKind = kindValue;
                return i + 1;
            }
            neighbourRecord = set->records + neighbourIndex;
            if (x3_mapRecordBlocksProbe(set, neighbourRecord) != 0) {
                return i + 257;
            }
            if (x3_mapRecordEdgeMissesSegment(set, neighbourRecord) != 0) {
                return i + 257;
            }
            return (int)neighbourRecord;
        }
    }
    return 0;
}

/*
 * Slides the probe along the walls of the record set: up to blockCount passes of mapStepRecord, recording the collision
 * record and height and moving the origin to the wall contact.
 */
/* kept: the record-set callers pass their MapRecordSet view of the same object, cast to this probe-state view (and
 * MapRecordSet to the record helpers). */
void x3_UnduCheckSubCrossCheck(MapRecordSetProbeState *set, MapCollisionObject *object, MapRecord *record) {
    Vector4 *probeStart;
    DoublewordVector4 *origin;
    MapRecord *currentRecord;
    MapRecord *hitRecord;
    Vector4 *edgeStart;
    Vector4 *edgeEnd;
    Vector4 *wallStart;
    Vector4 *wallEnd;
    int stepResult;
    int exitCode;
    int nextIndex;
    int wallNext;
    f32 bestAlign;
    f32 alignment;
    f32 edgeLength;
    f32 edgeX;
    f32 edgeZ;
    f32 moveX;
    f32 moveZ;
    int flipped;
    f32 pathX;
    f32 pathZ;
    f32 motionX;
    f32 motionZ;
    f32 hitT;
    f32 wallT;
    f32 inverseLength;
    f32 wallZ;
    f32 wallX;
    f32 pathInverse;
    f32 planeDistance;

    probeStart = set->probeStart;
    origin = set->origin;
    set->motion.x = origin->vector.x - probeStart->x;
    set->motion.z = origin->vector.z - probeStart->z;
    bestAlign = 0.0f;
    currentRecord = record;
    set->blockCount = object->passCount;
    if (set->blockCount != 0) {
        do {
            set->triangleVertex[2] = 0;
            set->triangleVertex[1] = 0;
            set->triangleVertex[0] = 0;
            exitCode = 0;
            set->loopCount = object->stepLimit;
            if (set->loopCount != 0) {
                do {
                    stepResult =
                        x3_mapStepRecord((MapRecordSet *)set, currentRecord, set->probeStart, &set->origin->vector);
                    if (stepResult < 512) {
                        if (stepResult == 4) {
                            planeDistance = x3_mapPlaneDistance(&set->origin->vector, set->triangleVertex[0],
                                                             set->planes + currentRecord->planeIndex);
                            x3_mapCheckSubHeightCheck((MapRecordSet *)set, currentRecord, planeDistance);
                        }
                        exitCode = stepResult;
                        break;
                    }
                    currentRecord = (MapRecord *)stepResult;
                    set->loopCount--;
                } while (set->loopCount != 0);
            }
            exitCode = (exitCode < 512) ? exitCode : 0;
            if (set->hitKind == 4) {
                set->collisionRecord = 0;
                set->collisionHeight = -1000.0f;
                x3_mapCheckAll((MapRecordSet *)set);
                if (set->collisionRecord != 0) {
                    break;
                }
            }
            if (exitCode == 0 || exitCode == 4) {
                break;
            }
            hitRecord = set->collisionRecord;
            if (hitRecord != 0) {
                if (exitCode == 1) {
                    set->hitEdge = hitRecord->vertexIndex[0] | (hitRecord->vertexIndex[1] << 16);
                } else if (exitCode == 2) {
                    set->hitEdge = hitRecord->vertexIndex[1] | (hitRecord->vertexIndex[2] << 16);
                } else if (exitCode == 3) {
                    set->hitEdge = hitRecord->vertexIndex[0] | (hitRecord->vertexIndex[2] << 16);
                }
            }
            exitCode = (unsigned char)exitCode;
            switch (object->bits & 7) {
            case 0:
            case 1:
            default: exitCode = 4; break;
            case 2:
                nextIndex = (exitCode < 3) ? exitCode : 0;
                edgeStart = set->triangleVertex[exitCode - 1];
                edgeEnd = set->triangleVertex[nextIndex];
                flipped = 0;
                edgeX = edgeStart->x - edgeEnd->x;
                edgeZ = edgeStart->z - edgeEnd->z;
                moveX = origin->vector.x - probeStart->x;
                moveZ = origin->vector.z - probeStart->z;
                motionX = set->motion.x;
                motionZ = set->motion.z;
                hitT = __builtin_sqrtf(motionX * motionX + motionZ * motionZ);
                edgeLength = __builtin_sqrtf(edgeX * edgeX + edgeZ * edgeZ);
                alignment = (edgeX * motionX + edgeZ * motionZ) / (edgeLength * hitT);
                if (set->blockCount == object->passCount) {
                    bestAlign = alignment;
                } else if (set->blockCount != 1) {
                    if (bestAlign < 0.0f) {
                        if (alignment > 0.0f) {
                            flipped = 1;
                        }
                    } else if (bestAlign > 0.0f && alignment < 0.0f) {
                        flipped = 2;
                    }
                }
                if (alignment != 0.0f && set->blockCount >= 3 && flipped == 0) {
                    currentRecord = record;
                    moveX = -edgeZ;
                    moveZ = edgeX;
                    alignment = (moveX * edgeZ) - (moveZ * moveZ);
                    hitT = ((edgeX * (origin->vector.z - set->triangleVertex[nextIndex]->z)) -
                            (edgeZ * (origin->vector.x - set->triangleVertex[nextIndex]->x))) /
                           alignment;
                    hitT += 0.001f;
                    origin->vector.x = origin->vector.x + moveX * hitT;
                    origin->vector.z = origin->vector.z + moveZ * hitT;
                    exitCode = 0;
                } else {
                    alignment = (moveX * edgeZ) - (moveZ * edgeX);
                    hitT = ((edgeX * (probeStart->z - set->triangleVertex[nextIndex]->z)) -
                            (edgeZ * (probeStart->x - set->triangleVertex[nextIndex]->x))) /
                           alignment;
                    if (hitT > 0.0f && hitT <= 1.0f && set->blockCount != 1) {
                        inverseLength = 1.0f / __builtin_sqrtf(moveX * moveX + moveZ * moveZ);
                        currentRecord = record;
                        origin->vector.x = (probeStart->x + moveX * hitT) - moveX * inverseLength * 0.01f;
                        origin->vector.z = (probeStart->z + moveZ * hitT) - moveZ * inverseLength * 0.01f;
                    } else {
                        currentRecord = record;
                        origin->vector.x = probeStart->x;
                        origin->vector.z = probeStart->z;
                    }
                    if (set->blockCount == 1) {
                        exitCode = 4;
                        planeDistance = x3_mapPlaneDistance(&set->origin->vector, set->triangleVertex[0],
                                                         set->planes + record->planeIndex);
                        set->collisionRecord = record;
                        goto storeHeight;
                    } else {
                        exitCode = 0;
                    }
                }
                break;
            case 3:
                wallNext = (exitCode < 3) ? exitCode : 0;
                wallStart = set->triangleVertex[exitCode - 1];
                wallEnd = set->triangleVertex[wallNext];
                pathX = origin->vector.x - probeStart->x;
                pathZ = origin->vector.z - probeStart->z;
                wallX = wallStart->x - wallEnd->x;
                wallZ = wallStart->z - wallEnd->z;
                wallT = ((wallX * (probeStart->z - wallEnd->z)) - (wallZ * (probeStart->x - wallEnd->x))) /
                        ((pathX * wallZ) - (pathZ * wallX));
                pathInverse = 1.0f / __builtin_sqrtf(pathX * pathX + pathZ * pathZ);
                origin->vector.x = (probeStart->x + pathX * wallT) - pathX * pathInverse * 0.01f;
                origin->vector.z = (probeStart->z + pathZ * wallT) - pathZ * pathInverse * 0.01f;
                exitCode = 4;
                planeDistance = x3_mapPlaneDistance(&set->origin->vector, set->triangleVertex[0],
                                                 set->planes + currentRecord->planeIndex);
                set->collisionRecord = currentRecord;
            storeHeight:
                set->collisionHeight = planeDistance;
                set->origin->vector.y = planeDistance;
                break;
            }
        } while (exitCode != 4 && --set->blockCount != 0);
    }
    if (set->blockCount == 0) {
        set->collisionRecord = record;
        set->collisionHeight = object->distance;
        set->origin->vector.x = set->probeStart->x;
        set->origin->vector.y = set->probeStart->y;
        set->origin->vector.z = set->probeStart->z;
    }
}

/* Work copies of the probe start and origin, written through these fields (MapRecordSet types origin as a plain vector
 * pointer). kept apart: the field types decide the emitted order. */
typedef struct MapRecordSetWorkState {
    Vector4 workStart;            /* +0x00 */
    DoublewordVector4 workOrigin; /* +0x10 */
    Vector4 position;             /* +0x20 */
    Vector4 positionEnd;          /* +0x30 */
    unsigned char unmodeled_40[0x14];
    Vector4 *motion;            /* +0x54 */
    MapCollisionObject *object; /* +0x58 */
    int triangleCount;          /* +0x5C */
    unsigned char unmodeled_60[0x28];
    int contactFlags; /* +0x88 */
    unsigned char unmodeled_8C[0x14];
    f32 radius; /* +0xA0 */
    unsigned char unmodeled_A4[8];
    int activeKeepId; /* +0xAC */
    unsigned char unmodeled_B0[0x60];
    Vector4 probeShift; /* +0x110 */
    unsigned char unmodeled_120[0x20];
    DoublewordVector4 *probeStart; /* +0x140 */
    DoublewordVector4 *origin;     /* +0x144 */
} MapRecordSetWorkState;

/* Copies one Vector4. kept: a static inline copy, the match needs it. */
/* Scratch arrays after a record set in the scratchpad: the frontier records at +0x150 and their edge flags at +0x3A8.
 */
/* kept apart: the arrays lie past the 0x1A0 record set, which mapRegisterBlock keeps on the stack, so they cannot join
 * MapRecordSet. */
typedef struct MapRecordSetScratch {
    unsigned char unmodeled_00[0x150];
    short frontier[300];
    signed char frontierEdges[300];
} MapRecordSetScratch;

/* A record-count word read as an int, or as a float when the same slot holds a float. */
typedef union MapCountWord {
    int count;
    f32 value;
} MapCountWord;

/* Copies one Vector4 as a whole struct. */
static inline void mapCopyVector(Vector4 *destination, const Vector4 *source) {
    *destination = *source;
}

/*
 * Pushes the probe origin out of the triangles that touch the collision record: a flood over neighbouring records
 * collects the edges close to the probe, up to ten push steps move the origin, then UnduCheckSubCrossCheck runs again.
 */
void x3_mapPushOriginOutOfRecordEdges(MapRecordSet *set, MapCollisionObject *object, MapRecord *record) {
    MapRecordSetWorkState *view = (MapRecordSetWorkState *)set;
    Vector4 closestOffset;
    DoublewordVector4 savedStart;
    f32 pushX;
    f32 pushZ;
    Vector4 stepVector;
    f32 distance;
    f32 stepScale;
    f32 oneValue = 1.0f;
    f32 radiusSquared;
    f32 snapSquared;
    short *frontier;
    signed char *frontierEdges;
    unsigned int *visitedBits;
    short *contactVertices;
    unsigned int visitedByteCount;
    int visitedWordCount;
    int triangleCount;
    MapRecord *frontierRecord;
    MapRecord *neighbourRecord;
    MapRecord *savedRecord;
    int iteration;
    int frontierCount;
    /* kept: the BFS scan start, then the contact count of the step loop (one variable, two roles). */
    int frontierMark;
    int scanEnd;
    int contactVertexCount;
    int scanIndex;
    int edge;
    int edgeSlot;
    int firstVertex;
    int secondVertex;
    unsigned int visitedBit;
    short neighbourIndex;

    mapCopyVector(&savedStart.vector, set->probeStart);
    triangleCount = ((MapCountWord *)&view->triangleCount)->count;
    *set->probeStart = *set->origin;
    radiusSquared = view->radius * view->radius;
    snapSquared = view->radius * 1.2f * view->radius * 1.2f;
    frontier = ((MapRecordSetScratch *)object->recordSet)->frontier;
    visitedWordCount = (triangleCount >> 5) + 1;
    visitedByteCount = visitedWordCount * 4;
    frontierEdges = ((MapRecordSetScratch *)object->recordSet)->frontierEdges;
    visitedBits = (unsigned int *)((((uintptr_t)frontierEdges + triangleCount) + 15) & ~(uintptr_t)15);
    contactVertices = (short *)((((uintptr_t)visitedBits + visitedByteCount) + 15) & ~(uintptr_t)15);
    for (iteration = 0; iteration < 10; iteration++) {
        frontier[0] = (unsigned int)((char *)set->collisionRecord - (char *)set->records) >> 4;
        frontierMark = 0;
        memset(visitedBits, 0, visitedByteCount);
        visitedBits[frontier[0] >> 5] |= 1 << (frontier[0] & 0x1F);
        frontierEdges[0] = 4;
        scanEnd = 1;
        frontierCount = 1;
        contactVertexCount = 0;
        for (;;) {
            for (scanIndex = frontierMark; scanIndex < scanEnd; scanIndex++) {
                frontierRecord = &set->records[frontier[scanIndex]];
                for (edge = 0; edge < 3; edge++) {
                    if (frontierEdges[scanIndex] == edge) {
                        continue;
                    }
                    if (edge == 0) {
                        firstVertex = frontierRecord->vertexIndex[0];
                        secondVertex = frontierRecord->vertexIndex[1];
                    } else {
                        if (edge == 1) {
                            firstVertex = frontierRecord->vertexIndex[1];
                        } else {
                            firstVertex = frontierRecord->vertexIndex[0];
                        }
                        secondVertex = frontierRecord->vertexIndex[2];
                    }
                    set->edgeStart = set->vertices + firstVertex;
                    set->edgeEnd = set->vertices + secondVertex;
                    if (x3_mapEdgeClosestPoint(set->edgeStart, set->edgeEnd, set->origin, &closestOffset) <= snapSquared) {
                        if (frontierRecord->neighbour[edge] == -1) {
                            contactVertices[contactVertexCount++] = firstVertex;
                            contactVertices[contactVertexCount++] = secondVertex;
                            continue;
                        }
                        if (x3_mapRecordBlocksProbe(set, &set->records[frontierRecord->neighbour[edge]]) != 0) {
                            contactVertices[contactVertexCount++] = firstVertex;
                            contactVertices[contactVertexCount++] = secondVertex;
                            continue;
                        }
                        neighbourIndex = frontierRecord->neighbour[edge];
                        visitedBit = 1 << (frontierRecord->neighbour[edge] & 0x1F);
                        if ((visitedBits[neighbourIndex >> 5] & visitedBit) != 0) {
                            continue;
                        }
                        frontier[frontierCount] = frontierRecord->neighbour[edge];
                        visitedBits[neighbourIndex >> 5] |= visitedBit;
                        neighbourRecord = &set->records[neighbourIndex];
                        for (edgeSlot = 0; edgeSlot < 3; edgeSlot++) {
                            if (neighbourRecord->neighbour[edgeSlot] == frontier[scanIndex]) {
                                frontierEdges[frontierCount] = edgeSlot;
                                break;
                            }
                        }
                        frontierCount++;
                        if (frontierCount > 300) {
                            return;
                        }
                    }
                }
            }
            frontierMark = scanEnd;
            if (frontierCount == scanEnd) {
                break;
            }
            scanEnd = frontierCount;
        }
        if (contactVertexCount == 0) {
            return;
        }
        pushX = view->origin->vector.x - savedStart.vector.x;
        pushZ = view->origin->vector.z - savedStart.vector.z;
        stepScale = __builtin_sqrtf(pushX * pushX + pushZ * pushZ);
        stepVector.x = pushX;
        stepVector.z = pushZ;
        scanEnd = 1;
        if (contactVertexCount != 2) {
            scanEnd = (unsigned int)(stepScale / (view->radius * 0.04f)) + 1;
            if (scanEnd > 10) {
                scanEnd = 10;
            }
        }
        pushX = scanEnd;
        pushZ = oneValue / pushX;
        stepVector.x *= pushZ;
        stepVector.z *= pushZ;
        *view->origin = savedStart;
        edge = 0;
        for (scanIndex = 0; scanIndex < scanEnd; scanIndex++) {
            view->origin->vector.x += stepVector.x;
            view->origin->vector.z += stepVector.z;
            frontierCount = 0;
            frontierMark = 0;
            pushX = 0.0f;
            pushZ = 0.0f;
            for (edgeSlot = 0; edgeSlot < contactVertexCount; edgeSlot += 2) {
                distance =
                    x3_mapEdgeClosestPoint(&set->vertices[contactVertices[edgeSlot]],
                                        &set->vertices[contactVertices[edgeSlot + 1]], set->origin, &closestOffset);
                if (distance <= radiusSquared) {
                    edge++;
                    view->contactFlags = contactVertices[edgeSlot] | (contactVertices[edgeSlot + 1] << 16);
                    if (closestOffset.w == 0.0f) {
                        distance = __builtin_sqrtf(distance);
                        if (distance != 0.0f) {
                            closestOffset.x *= 1.0f / distance;
                            closestOffset.z *= 1.0f / distance;
                        } else {
                            closestOffset.x = 0.5f;
                            closestOffset.z = 0.5f;
                        }
                        frontierCount++;
                        distance = (view->radius - distance) + 0.001f;
                        pushX += closestOffset.x * distance;
                        pushZ += closestOffset.z * distance;
                    } else if (closestOffset.w == 1.0f) {
                        frontier[frontierMark++] = edgeSlot + 1;
                    } else {
                        frontier[frontierMark++] = edgeSlot;
                    }
                }
            }
            if (frontierCount != 0) {
                stepScale = oneValue / (f32)frontierCount;
                view->origin->vector.x += pushX * stepScale;
                view->origin->vector.z += pushZ * stepScale;
            }
            for (edgeSlot = 0; edgeSlot < frontierMark; edgeSlot++) {
                int vertex = contactVertices[frontier[edgeSlot]];

                pushX = view->origin->vector.x - set->vertices[vertex].x;
                pushZ = view->origin->vector.z - set->vertices[vertex].z;
                distance = pushX * pushX + pushZ * pushZ;
                if (distance <= radiusSquared) {
                    distance = __builtin_sqrtf(distance);
                    if (distance != 0.0f) {
                        stepScale = oneValue / distance;
                        pushX *= stepScale;
                        pushZ *= stepScale;
                    } else {
                        pushX = 0.5f;
                        pushZ = 0.5f;
                    }
                    distance = (view->radius - distance) + 0.001f;
                    view->origin->vector.x += pushX * distance;
                    view->origin->vector.z += pushZ * distance;
                }
            }
        }
        if (edge == 0) {
            return;
        }
        pushX = set->collisionHeight;
        set->collisionHeight = MAP_HEIGHT_NONE;
        savedRecord = set->collisionRecord;
        x3_UnduCheckSubCrossCheck((MapRecordSetProbeState *)set, object, record);
        if (set->collisionHeight == MAP_HEIGHT_NONE) {
            set->collisionRecord = savedRecord;
            set->collisionHeight = pushX;
        }
    }
}

double __divdf3(double lhs, double rhs);

typedef union MapWordFloat {
    s32 word;
    f32 value;
} MapWordFloat;

/*
 * Writes the hit state of the object (record, kind, distance, unit weight, flags) from the record set and returns
 * the collision height.
 */
f32 x3_UnduCheckResultCheck(MapRecordSet *set, MapCollisionObject *object, Vector4 *position) {
    Vector4 delta;
    Vector4 *plane;
    unsigned int kind;
    unsigned short bits;
    f32 length;
    f32 product;
    double heightOffset;
    f32 scale;
    f32 deltaX;

    bits = object->bits & 0xefff;
    object->bits = bits;
    object->hitEdge = set->countWord;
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
        if (set->planes == 0 || set->motion == 0) {
            object->unitWeight = 1.0f;
        } else if (object->bits & 0x10) {
            object->unitWeight = 1.0f;
            if ((kind & 0xffff0000) == 0x10000) {
                if ((kind & 0xf00) == 0 && (kind & 0xf) < 4) {
                    plane = set->planes + set->collisionRecord->planeIndex;
                    deltaX = position->x - set->origin->x;
                    ((MapWordFloat *)&delta.y)->value = 0.0f;
                    delta.x = deltaX;
                    delta.z = position->z - set->origin->z;
                    delta.w = 1.0f;
                    length = x3_MMathCalcLength(&delta);
                    delta.x = 0.0f - plane->x * plane->y;
                    delta.y = 1.0f - plane->y;
                    delta.z = 0.0f - plane->z * plane->y;
                    product = length * x3_MMathCalcLength(&delta);
                    if (product == 0.0f) {
                        object->unitWeight = 1.0f;
                    } else {
                        heightOffset = (double)(set->heightBase - set->collisionHeight);
                        if (heightOffset < 0.0) {
                            heightOffset = 0.0 - heightOffset;
                        }
                        scale = dptofp(__divdf3(heightOffset, (double)product));
                        object->unitWeight = scale;
                        if (1.0f < scale) {
                            object->unitWeight = 1.0f;
                        }
                    }
                }
            } else {
                delta.x = position->x - set->origin->x;
                delta.y = set->heightBase - set->collisionHeight;
                delta.z = position->z - set->origin->z;
                delta.w = 1.0f;
                {
                    f32 span = x3_MMathCalcLength(&delta);
                    if (0.001f <= span) {
                        delta.x = position->x - set->origin->x;
                        delta.y = 0.0f;
                        delta.z = position->z - set->origin->z;
                        object->unitWeight = x3_MMathCalcLength(&delta) / span;
                    }
                }
            }
        }
        if ((object->kind & ~0xff) == 0x200) {
            /* kept: elv is the Vector4 view of the two MapFloat words the entry writes */
            x3_elevatorModelPositionWords(object->kind & 0xf, (MapFloat *)&set->elv);
            set->collisionHeight = set->elv.y;
            object->unitWeight = 1.0f;
        }
        object->movingFloorKeepId = set->mask;
        if (set->motion != 0) {
            ((DoublewordVector4 *)position)->vector.x = set->origin->x;
            ((DoublewordVector4 *)position)->vector.z = set->origin->z;
        }
    } else {
        object->record = 0;
        object->kind = 0;
        if ((bits & 7) == 1 && set->motion != 0) {
            ((DoublewordVector4 *)position)->vector.x = set->origin->x;
            ((DoublewordVector4 *)position)->vector.z = set->origin->z;
        }
    }
    return set->collisionHeight;
}

typedef struct MapRecordSetSetup {
    unsigned char unmodeled_00[0x20];
    Vector4 start;  /* +0x20 */
    Vector4 origin; /* +0x30 */
    unsigned char unmodeled_40[0x14];
    const int *motion;          /* +0x54 */
    MapCollisionObject *object; /* +0x58 */
    int recordCount;            /* +0x5C */
    Vector4 *vertices;          /* +0x60 */
    Vector4 *planes;            /* +0x64 */
    MapRecord *records;         /* +0x68 */
    MapRecordKind *kindTable;   /* +0x6C */
    f32 heightTolerance;        /* +0x70 */
    f32 collisionHeight;        /* +0x74 */
    MapRecord *collisionRecord; /* +0x78 */
    unsigned char unmodeled_7C[7];
    unsigned char hitByte; /* +0x83 */
    unsigned char unmodeled_84[4];
    int hitWord; /* +0x88 */
    unsigned char unmodeled_8C[0x14];
    f32 radius; /* +0xA0 */
    f32 startY; /* +0xA4 */
    unsigned char unmodeled_A8[4];
    int flags; /* +0xAC */
    unsigned char unmodeled_B0[0x90];
    Vector4 *probeStart;    /* +0x140 */
    Vector4 *originPointer; /* +0x144 */
} MapRecordSetSetup;

/*
 * Binds the record set of a collision object to its block group for a probe (the scratchpad set when none is given).
 * Returns 0 when there is no block to probe.
 */
MapRecordSet *x3_mapSetupCollisionObject(Vector4 *position, const int *delta, MapCollisionObject *collisionObject) {
    MapRecordSetSetup *setup;
    MapRecordGroup *group;
    MapFixupBlock *block;
    DoublewordVector4 *positionVector = (DoublewordVector4 *)position;

    block = *(MapFixupBlock **)&sCurrentFixupBlock;
    setup = (MapRecordSetSetup *)collisionObject->recordSet;
    if (!(block->flags & MAP_BLOCK_FIXED_UP)) {
        x3_mapFixupBlockRelocate(block);
        block = *(MapFixupBlock **)&sCurrentFixupBlock;
        if (block == 0) {
            return 0;
        }
    }
    group = collisionObject->block;
    if (setup == 0) {
        setup = &SEF_SCRATCHPAD(MapRecordSetSetup, 0x0);
    }
    if (group == 0) {
        if (block != 0) {
            if ((block->flags & 0x7F) == MAP_BLOCK_VALID) {
                group = x3_mapRecordGroupFind(256, -1);
                if (group == 0) {
                    return 0;
                }
            } else {
                return 0;
            }
        } else {
            return 0;
        }
    }
    setup->vertices = group->vertices;
    setup->recordCount = group->recordCount;
    setup->heightTolerance = collisionObject->heightTolerance;
    setup->collisionHeight = -1000.0f;
    setup->planes = group->planes;
    setup->records = group->records;
    setup->kindTable = group->kindTable;
    setup->object = collisionObject;
    setup->collisionRecord = 0;
    collisionObject->hitEdge = 0;
    setup->start.x = positionVector->vector.x;
    setup->start.y = positionVector->vector.y;
    setup->start.z = positionVector->vector.z;
    setup->hitByte = 0;
    setup->motion = delta;
    setup->hitWord = 0;
    setup->radius = collisionObject->radius;
    setup->startY = positionVector->vector.y;
    setup->flags = collisionObject->movingFloorKeepId;
    setup->probeStart = &setup->start;
    setup->originPointer = &setup->origin;
    if (delta != 0 && (delta[0] == 0x7FFFFFFF || delta[1] == 0x7FFFFFFF || delta[2] == 0x7FFFFFFF)) {
        setup->motion = 0;
    }
    return (MapRecordSet *)setup;
}

typedef struct MapRecordSetScan {
    unsigned char unmodeled_00[0x5C];
    int triangleCount; /* +0x5C */
    Vector4 *vertices; /* +0x60 */
    unsigned char unmodeled_64[0x4];
    MapRecord *records; /* +0x68 */
    unsigned char unmodeled_6C[0xD4];
    DoublewordVector4 *probeStart; /* +0x140 */
    DoublewordVector4 *origin;     /* +0x144 */
} MapRecordSetScan;

/* Snaps the position in XZ to the nearest triangle centroid of the record set, starting from the origin. */
void x3_mapSnapToNearestTriangle(Vector4 *position, MapCollisionObject *collisionObject) {
    DoublewordVector4 *snapped = (DoublewordVector4 *)position;
    MapRecordSetScan *set = (MapRecordSetScan *)collisionObject->recordSet;
    MapRecord *record = set->records;
    int recordIndex;

    set->origin->vector.x = set->probeStart->vector.x = snapped->vector.x;
    set->origin->vector.z = set->probeStart->vector.z = snapped->vector.z;
    set->origin->vector.w = 1000000.0f;
    for (recordIndex = 0; recordIndex < set->triangleCount; recordIndex++) {
        Vector4 *vertex0 = set->vertices + record->vertexIndex[0];
        Vector4 *vertex1 = set->vertices + record->vertexIndex[1];
        Vector4 *vertex2 = set->vertices + record->vertexIndex[2];
        f32 offsetX = (vertex0->x + vertex1->x + vertex2->x) / 3.0f - set->probeStart->vector.x;
        f32 offsetZ = (vertex0->z + vertex1->z + vertex2->z) / 3.0f - set->probeStart->vector.z;
        f32 distanceSquared = offsetX * offsetX + offsetZ * offsetZ;

        if (distanceSquared < set->origin->vector.w) {
            set->origin->vector.w = distanceSquared;
            set->origin->vector.x = offsetX;
            set->origin->vector.z = offsetZ;
        }
        record++;
    }
    snapped->vector.x = set->origin->vector.x + set->probeStart->vector.x;
    snapped->vector.z = set->origin->vector.z + set->probeStart->vector.z;
}

typedef struct MapMovingFloorMotion {
    unsigned short recordCount; /* +0x00 */
    unsigned short keepId;      /* +0x02 */
    unsigned char unmodeled_04[0x2C];
    Vector4 basePosition; /* +0x30 */
    unsigned char unmodeled_40[0x10];
    Vector4 movedPosition; /* +0x50 */
} MapMovingFloorMotion;

/* Sets the moved position of the moving floor mesh (group 0x05xx) with keep id keepId to its base position minus delta.
 */
void x3_mapMovingFloorSetOrigin(s32 keepId, Vector4 *delta) {
    unsigned int groupCount = x3_mapMovingFloorCount;
    MapMovingFloorMotion **groupTable = (MapMovingFloorMotion **)x3_mapMovingFloorTable;
    unsigned int groupIndex;

    for (groupIndex = 0; groupIndex < groupCount; groupIndex++) {
        MapMovingFloorMotion *group = groupTable[groupIndex];

        if (group->keepId == keepId) {
            Vu0SefSubVectorXYZ(&group->movedPosition, &group->basePosition, delta);
            return;
        }
    }
}

/* Moving floor mesh entry (group 0x05xx): a record block with its moved position (the same first fields as
 * MapRecordBlock). */
typedef struct MapMovingFloorGroup {
    unsigned short recordCount; /* +0x00 */
    unsigned short keepId;      /* +0x02 */
    Vector4 *vertices;          /* +0x04 */
    Vector4 *planes;            /* +0x08 */
    MapRecordKind *kindTable;   /* +0x0C */
    Vector4 maxBounds;          /* +0x10 */
    Vector4 minBounds;          /* +0x20 */
    Vector4 basePosition;       /* +0x30 */
    unsigned char unmodeled_40[0x10];
    Vector4 movedPosition; /* +0x50 */
    MapRecord records[1];  /* +0x60 */
} MapMovingFloorGroup;

s32 x3_elevatorTestMoving(s32 elevatorIndex);
void x3_elevatorStepWords(s32 elevatorIndex, Vector4 *shift);

/*
 * Moving floor probe: tests the moving floor meshes (group 0x05xx) against the probe position shifted by the moved
 * position of each mesh. On a hit it runs the triangle probe and returns 1.
 */
int x3_mapMovingFloorProbe(MapRecordSet *set) {
    MapRecordSetWorkState *view = (MapRecordSetWorkState *)set;
    MapMovingFloorGroup **groupTable = (MapMovingFloorGroup **)x3_mapMovingFloorTable;
    unsigned int groupCount = x3_mapMovingFloorCount;
    unsigned int groupIndex;
    Vector4 shift;
    Vector4 *triangle[3];
    MapMovingFloorGroup *group;
    MapRecord *record;
    MapRecord *firstRecord;
    Vector4 *vertices;
    int found;
    int triangleIndex;
    int elevatorIndex;
    int kind;
    f32 distance;

    kind = view->object->kind;
    if ((kind & ~0xFF) == 0x200 && x3_elevatorTestMoving(elevatorIndex = kind & 0xF) != 0) {
        x3_elevatorStepWords(elevatorIndex, &view->probeShift);
        view->probeStart->vector.x += view->probeShift.x;
        view->probeStart->vector.z += view->probeShift.z;
    }
    for (groupIndex = 0; groupIndex < groupCount; groupIndex++) {
        group = groupTable[groupIndex];
        if (x3_elevatorTestActive(group->keepId - 1) != 0) {
            continue;
        }
        if (x3_elevatorTestExitOpen(group->keepId - 1) != 0) {
            continue;
        }
        vertices = group->vertices;
        x3_elevatorModelPositionWords(group->keepId - 1, (MapFloat *)&shift);
        Vu0SefAddVectorXYZ(&shift, &shift, &group->movedPosition);
        view->probeStart = (DoublewordVector4 *)&view->workStart;
        view->origin = (DoublewordVector4 *)&view->workOrigin;
        view->probeStart->vector.x = view->position.x - shift.x;
        view->probeStart->vector.y = view->position.y - shift.y;
        view->probeStart->vector.z = view->position.z - shift.z;
        if (view->probeStart->vector.z < group->minBounds.z) {
            continue;
        }
        if (group->maxBounds.z < view->probeStart->vector.z) {
            continue;
        }
        if (view->probeStart->vector.x < group->minBounds.x) {
            continue;
        }
        if (group->maxBounds.x < view->probeStart->vector.x) {
            continue;
        }
        record = group->records;
        found = 0;
        firstRecord = record;
        triangleIndex = 0;
    scan:
        if (triangleIndex < group->recordCount) {
            triangle[0] = vertices + record->vertexIndex[0];
            triangle[1] = vertices + record->vertexIndex[1];
            triangle[2] = vertices + record->vertexIndex[2];
            __asm__ __volatile__("lqc2 vf16, 0(%0)\n"
                                 "lqc2 vf17, 0(%1)\n"
                                 "lqc2 vf18, 0(%2)\n"
                                 "vmr32.xyzw vf1, vf16\n"
                                 "vmr32.xyzw vf2, vf17\n"
                                 "vmr32.xyzw vf3, vf18\n"
                                 "vmr32.xyzw vf20, vf1\n"
                                 "vmr32.xyzw vf21, vf2\n"
                                 "vmr32.xyzw vf22, vf3\n"
                                 :
                                 : "r"(triangle[0]), "r"(triangle[1]), "r"(triangle[2])
                                 : "memory");
            triangleIndex++;
            if (x3_mapPointOutsideTriangle(&view->probeStart->vector) == 0) {
                found = 1;
            } else {
                record++;
                goto scan;
            }
        }
        if (found == 0) {
            continue;
        }
        set->vertices = group->vertices;
        view->triangleCount = group->recordCount;
        set->planes = group->planes;
        set->records = firstRecord;
        set->kindTable = group->kindTable;
        set->collisionRecord = record;
        if (view->motion != 0) {
            view->origin->vector.x = view->probeStart->vector.x + view->motion->x;
            view->origin->vector.y = view->probeStart->vector.y;
            view->origin->vector.z = view->probeStart->vector.z + view->motion->z;
            distance = x3_mapRecordPlaneDistance(set, record);
            if (distance != MAP_HEIGHT_NONE) {
                x3_mapCheckSubHeightCheck(set, record, distance);
            } else {
                x3_UnduCheckSubCrossCheck((MapRecordSetProbeState *)set, view->object, record);
            }
        } else {
            view->origin->vector.x = view->probeStart->vector.x;
            view->origin->vector.y = view->probeStart->vector.y;
            view->origin->vector.z = view->probeStart->vector.z;
            distance = x3_mapPlaneDistance(&view->origin->vector, set->vertices + record->vertexIndex[0],
                                        set->planes + record->planeIndex);
            x3_mapCheckSubHeightCheck(set, record, distance);
        }
        if ((view->object->bits & 0x100) != 0 && set->collisionRecord != 0) {
            x3_mapPushOriginOutOfRecordEdges(set, view->object, set->collisionRecord);
        }
        view->origin->vector.x += shift.x;
        view->origin->vector.y += shift.y;
        view->origin->vector.z += shift.z;
        view->contactFlags = 0;
        set->collisionHeight += shift.y;
        view->activeKeepId = group->keepId;
        return 1;
    }
    view->probeStart = (DoublewordVector4 *)&view->position;
    view->origin = (DoublewordVector4 *)&view->positionEnd;
    if (view->activeKeepId != 0) {
        view->activeKeepId = 0;
        view->object->record = 0;
    }
    return 0;
}

/* Sets up the collision object at position and, when a record set is found, snaps position to the nearest triangle. */
void x3_mapBindAndSnapObject(Vector4 *position, MapCollisionObject *collisionObject) {
    if (x3_mapSetupCollisionObject(position, 0, collisionObject) != 0) {
        x3_mapSnapToNearestTriangle(position, collisionObject);
    }
}

/* The counted sweep state: MapRecordSet fields, except that origin is read as the DoublewordVector4 view.
 * kept apart: the field types decide the emitted order. */
typedef struct MapRecordSetSweepState {
    unsigned char unmodeled_00[0x54];
    Vector4 *motion;            /* +0x54 */
    MapCollisionObject *object; /* +0x58 */
    int triangleCount;          /* +0x5C */
    unsigned char unmodeled_60[0xE0];
    Vector4 *probeStart;       /* +0x140 */
    DoublewordVector4 *origin; /* +0x144 */
} MapRecordSetSweepState;

/*
 * Probes the collision object along delta, updating position and the object's hit state. Returns the collision height,
 * or MAP_HEIGHT_NONE when nothing was hit.
 */
f32 x3_UnduCheck(Vector4 *position, const Vector4 *delta, MapCollisionObject *object) {
    MapRecordSet *set;
    MapRecordSetSweepState *view;
    MapRecord *record;
    f32 distance;
    f32 recordDistance;
    f32 endX;
    f32 endY;
    f32 endZ;
    f32 unitWeight = 1.0f;

    /* kept: the failure exit is laid out before the main path; the do-while(0) keeps that order. */
    do {
        goto start;
    failed:
        object->unitWeight = unitWeight;
        object->record = 0;
        object->kind = 0;
        object->distance = 0.0f;
        return MAP_HEIGHT_NONE;
    } while (0);
start:
    if (sCurrentFixupBlock == 0 || (object->bits & 0x8000) != 0) {
        if (delta != 0) {
            position->x += delta->x;
            position->y += delta->y;
            position->z += delta->z;
        }
        goto failed;
    }
    set = x3_mapSetupCollisionObject(position, (const int *)delta, object);
    if (set == 0) {
        goto failed;
    }
    view = (MapRecordSetSweepState *)set;
    if ((object->bits & 0x200) != 0) {
        if (object->record == 0) {
            if (object->missCount >= 61) {
                x3_mapSnapToNearestTriangle(position, object);
                object->previousRecord = 0;
            } else {
                object->missCount++;
            }
        } else {
            object->missCount = 0;
        }
    }
    if ((object->bits & 0x2000) != 0 && x3_mapMovingFloorProbe(set) != 0) {
        return x3_UnduCheckResultCheck(set, object, position);
    }
    if (object->record == 0 || (*(unsigned int *)&object->movingFloorKeepId & 0x50000000) != 0 ||
        (object->kind & ~0xff) == 0x200) {
        unitWeight = MAP_HEIGHT_NONE;
        view->origin->vector.x = view->probeStart->x;
        view->origin->vector.y = view->probeStart->y;
        view->origin->vector.z = view->probeStart->z;
        x3_mapCheckAll(set);
        distance = x3_UnduCheckResultCheck(set, object, position);
        if (distance == unitWeight) {
            if ((view->object->bits & 0x20) != 0) {
                x3_mapCheckAllByProbeDistance(set);
            }
            distance = x3_UnduCheckResultCheck(set, object, position);
            if (distance == unitWeight) {
                return distance;
            }
        }
        set->collisionRecord = 0;
        set->collisionHeight = MAP_HEIGHT_NONE;
    }
    if (object->record != 0) {
        record = object->record;
    } else {
        record = object->previousRecord;
    }
    if ((unsigned int)((char *)record - (char *)set->records) > (unsigned int)view->triangleCount * 16) {
        record = set->records;
    }
    endX = view->probeStart->x;
    endY = view->probeStart->y;
    endZ = view->probeStart->z;
    if (view->motion != 0) {
        endX += view->motion->x;
        endY += view->motion->y;
        endZ += view->motion->z;
    }
    view->origin->vector.x = endX;
    view->origin->vector.y = endY;
    view->origin->vector.z = endZ;
    recordDistance = x3_mapRecordPlaneDistance(set, record);
    if (recordDistance != MAP_HEIGHT_NONE) {
        x3_mapCheckSubHeightCheck(set, record, recordDistance);
    } else if (view->motion == 0) {
        x3_mapCheckAll(set);
    } else {
        x3_UnduCheckSubCrossCheck((MapRecordSetProbeState *)set, object, record);
    }
    if ((view->object->bits & 0x800) == 0) {
        x3_mapSweepBlockList((MapRecordSetProbeState *)set, record);
    }
    if ((view->object->bits & 0x100) != 0 && set->collisionRecord != 0) {
        x3_mapPushOriginOutOfRecordEdges(set, view->object, set->collisionRecord);
    }
    if ((view->object->bits & 0x400) != 0) {
        distance = x3_UnduCheckResultCheck(set, object, position);
        x3_mapSetKindFromCameraAreas(set);
        return distance;
    }
    return x3_UnduCheckResultCheck(set, object, position);
}

/* Resets the scratchpad probe at 0x70000000, points its record set at 0x70000030 and runs the move check on it. */
f32 x3_mapProbeScratchMove(Vector4 *position) {
    MapCollisionObject *probe = &SEF_SCRATCHPAD(MapCollisionObject, 0x0);

    x3_mapCollisionObjectInit(probe);
    probe->recordSet = &SEF_SCRATCHPAD(MapRecordSet, 0x30);
    return x3_UnduCheck(position, 0, probe);
}

/* Does nothing. */
void x3_mapHookNoop(void) {}

/* Returns 0. */
s32 x3_mapHookReturnZero(void) {
    return 0;
}

typedef struct MapGrid {
    unsigned int cellsOffset;   /* +0x00 */
    unsigned int entriesOffset; /* +0x04 */
    float minX;                 /* +0x08 */
    float minZ;                 /* +0x0C */
    unsigned char unmodeled_10[8];
    float scaleX;         /* +0x18 */
    float scaleZ;         /* +0x1C */
    unsigned short width; /* +0x20 */
    unsigned short depth; /* +0x22 */
} MapGrid;

typedef struct MapBlockIndex {
    unsigned int recordSetCount; /* +0x00 */
    MapRecord **recordTables;    /* +0x04 */
    MapGrid **gridTables;        /* +0x08 */
    unsigned int subGridBase;    /* +0x0C */
    unsigned int listBase;       /* +0x10 */
    unsigned int dataBase;       /* +0x14 */
} MapBlockIndex;

/* Address of the grid index (mapGridIndex holds it as an integer, 0 when the map has none). */
#define MAP_BLOCK_BASE ((unsigned int)x3_mapGridIndex)

/*
 * Walks the grid of the record set's block (through its sub-grids) and tests the records of the cell the probe is in.
 * Returns 1 when the cell was handled, 0 when the set has no grid.
 */
int x3_mapCheckGridCells(MapRecordSet *set, int flag) {
    MapBlockIndex *block;
    MapGrid *grid;
    MapGrid *subGrid;
    unsigned char *cells;
    unsigned int *entries;
    unsigned int entryOffset;
    unsigned char cellKind;
    s16 *list;
    MapRecord *record;
    f32 distance;
    int setIndex;
    int cellX;
    int cellZ;
    int cellIndex;
    int listIndex;
    int kind;

    block = (MapBlockIndex *)x3_mapGridIndex;
    for (setIndex = 0; setIndex < block->recordSetCount; setIndex++) {
        if (set->records == block->recordTables[setIndex]) {
            grid = block->gridTables[setIndex];
            cellX = (int)((set->origin->x - grid->minX) * grid->scaleX);
            cellZ = (int)((set->origin->z - grid->minZ) * grid->scaleZ);
            if (cellX < 0 || cellZ < 0 || cellX >= grid->width || cellZ >= grid->depth) {
                return 1;
            }
            for (;;) {
                cells = (unsigned char *)(grid->cellsOffset + MAP_BLOCK_BASE + block->dataBase);
                entries = (unsigned int *)((unsigned char *)(grid->entriesOffset + MAP_BLOCK_BASE + block->dataBase));
                cellIndex = cellX * grid->depth + cellZ;
                cellKind = cells[cellIndex];
                if (cellKind == 0xFF) {
                    subGrid = (MapGrid *)((unsigned char *)(entries[cellIndex] + MAP_BLOCK_BASE + block->subGridBase));
                    grid = subGrid;
                    cellX = (int)((set->origin->x - grid->minX) * grid->scaleX);
                    cellZ = (int)((set->origin->z - grid->minZ) * grid->scaleZ);
                    if (cellX < 0) {
                        cellX = 0;
                    }
                    if (cellX >= grid->width) {
                        cellX = grid->width - 1;
                    }
                    if (cellZ < 0) {
                        cellZ = 0;
                    }
                    if (cellZ >= grid->depth) {
                        cellZ = grid->depth - 1;
                    }
                } else {
                    entryOffset = entries[cellIndex];
                    list = (s16 *)((unsigned char *)(entryOffset + MAP_BLOCK_BASE + block->listBase));
                    if (flag != 0) {
                        for (listIndex = 0; listIndex < cellKind; listIndex++, list++) {
                            record = set->records + *list;
                            distance = x3_UnduCheckSub(set, record);
                            if (distance != MAP_HEIGHT_NONE) {
                                kind = record->kind;
                                if (set->kindTable != 0) {
                                    kind = set->kindTable[kind].kindCode;
                                }
                                if (kind != 4) {
                                    x3_mapCheckSubHeightCheck(set, record, distance);
                                }
                            }
                        }
                    } else {
                        for (listIndex = 0; listIndex < cellKind; listIndex++, list++) {
                            record = set->records + *list;
                            distance = x3_mapRecordPlaneDistance(set, record);
                            if (distance != MAP_HEIGHT_NONE) {
                                kind = record->kind;
                                if (set->kindTable != 0) {
                                    kind = set->kindTable[kind].kindCode;
                                }
                                if (kind != 4) {
                                    x3_mapCheckSubHeightCheck(set, record, distance);
                                }
                            }
                        }
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

MapCollisionObject x3_gMapSoundAreaObject;
u64 x3_sbBaseBlockStorage[1296];

/* .sdata: the words read by the asm functions, then the flag and the module name. */
s32 x3_mapSweepBlockCount = 0;

s32 x3_mapSweepBlockEntries = 0;

s32 x3_mapCameraAreaCount = 0;

s32 x3_mapCameraAreaTable = 0;

s32 x3_mapMovingFloorCount = 0;

s32 x3_mapMovingFloorTable = 0;

int x3_mapGridIndex = 0;

char x3_gIdModuleName[4] = "id";

/* .sbss, autobss: the uninitialized data of this file, in address order. */

s32 x3_gCameraAreaMask;
