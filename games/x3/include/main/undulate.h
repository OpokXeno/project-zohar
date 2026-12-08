/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_UNDULATE_H
#define INCLUDE_MAIN_UNDULATE_H

/*
 * Types of the map collision (undulate.c), shared with the other map files. The file layouts (the map block and the
 * entries in it) keep their original size, every table reference in them is a byte offset from the start of the block.
 * The host objects (MapFixupEntry, MapSweepBlock, MapMovingFloor, MapRecordSet, MapCollisionObject) hold real pointers.
 */

#include <stddef.h>
#include <stdint.h>

#include "shared.h"

/* Height of a probe before any record is hit: the start value of resultHeight and of collisionHeight. */
#define MAP_HEIGHT_NONE (-1000.0f)

/* Block flags: 0x80 fixed up, 3 valid before fixup, 0x83 loaded. Group types: 0x04xx camera areas, 0x05xx moving
 * floors, 0x0Bxx keep-off blocks, 0x0F00 the grid index. */
#define MAP_BLOCK_FIXED_UP 0x80
#define MAP_BLOCK_VALID 3
#define MAP_BLOCK_LOADED 0x83
#define MAP_GROUP_KEEP_OFF 0x0B00
#define MAP_GROUP_GRID_INDEX 0x0F00

/* Number of keep-off flags (x3_gKeepOffFlags). */
#define MAP_KEEP_OFF_COUNT 32

/* One collision triangle: three vertices, a plane vector and a kind. */
typedef struct MapRecord {
    unsigned short kind;
    short neighbour[3]; /* +0x02, -1 marks an open edge */
    unsigned short vertexIndex[3];
    unsigned short planeIndex;
} MapRecord;

/* Partial layouts: only the offsets the map files touch are named. */
typedef struct MapRecordKind {
    int kindCode;
    unsigned char unmodeled_04[4];
} MapRecordKind;

/*
 * The map block file as loaded. The original replaced the offsets in it by addresses in place (mapFixupBlockRelocate).
 * Here the file keeps its offsets and the relocation builds a host object for each entry (an index per block, see
 * undulate.c). The first four bytes of an entry, the record count and the keep id, are the same in every entry layout.
 *
 * Map block header: flags at +0x00 (0x80 = fixed up, 3 = valid), group count at +0x01, group offsets from +0x04.
 */
typedef struct MapFixupBlock {
    unsigned char flags;      /* +0x00 */
    unsigned char groupCount; /* +0x01 */
    unsigned short headerWord; /* +0x02: no code reads it */
    unsigned int groupOffsets[]; /* +0x04 */
} MapFixupBlock;

/* Group of entries: type word at +0x00, entry count at +0x02, relocation byte at +0x03 (0: mesh entries, 1 and the
 * others: nothing to relocate, 3: the word at +0x04 of each entry is an offset), entry offsets from +0x04. In the grid
 * index group the index header starts at +0x04 instead. */
typedef struct MapFixupGroup {
    unsigned short groupType;    /* +0x00 */
    unsigned char entryCount;    /* +0x02 */
    unsigned char relocated;     /* +0x03 */
    unsigned int entryOffsets[]; /* +0x04 */
} MapFixupGroup;

/* A mesh entry of the file: record count, keep id, the offsets of the vertex, plane and kind tables, then the records
 * from +0x10. */
typedef struct MapFixupEntryData {
    unsigned short recordCount;   /* +0x00 */
    unsigned short keepId;        /* +0x02 */
    unsigned int verticesOffset;  /* +0x04 */
    unsigned int planesOffset;    /* +0x08 */
    unsigned int kindTableOffset; /* +0x0C */
    MapRecord records[1];         /* +0x10 */
} MapFixupEntryData;

/* A keep-off block entry of the file (group 0x0Bxx): only the vertex offset is an offset, the words at +0x08 to +0x1C
 * are the bounding box, the records start at +0x20. */
typedef struct MapSweepEntryData {
    unsigned short recordCount;  /* +0x00 */
    unsigned short keepId;       /* +0x02 */
    unsigned int verticesOffset; /* +0x04 */
    float yMax;                  /* +0x08 */
    float yMin;                  /* +0x0C */
    float xMax;                  /* +0x10 */
    float xMin;                  /* +0x14 */
    float zMax;                  /* +0x18 */
    float zMin;                  /* +0x1C */
    MapRecord records[1];        /* +0x20 */
} MapSweepEntryData;

/* A moving floor entry of the file (group 0x05xx): the mesh entry words, then the bounds, the base position and the
 * moved position, the records start at +0x60. */
typedef struct MapMovingFloorData {
    unsigned short recordCount;   /* +0x00 */
    unsigned short keepId;        /* +0x02 */
    unsigned int verticesOffset;  /* +0x04 */
    unsigned int planesOffset;    /* +0x08 */
    unsigned int kindTableOffset; /* +0x0C */
    Vector4 maxBounds;            /* +0x10 */
    Vector4 minBounds;            /* +0x20 */
    Vector4 basePosition;         /* +0x30 */
    unsigned char unmodeled_40[0x10];
    Vector4 movedPosition; /* +0x50 */
    MapRecord records[1];  /* +0x60 */
} MapMovingFloorData;

/*
 * One mesh of a block group, which is also a collision group: record count, keep id, vertex array (vertices[0] gives the
 * Y range of the group), planes, kinds and records. The relocation builds one for each mesh entry of the file with the
 * addresses of its tables in the loaded block. For the camera area groups (0x04xx) planes points at two vectors, the
 * upper and the lower corner of the area. The tag keeps its fixup-entry name because xenoActor.h names it;
 * MapRecordGroup is the same type.
 */
typedef struct MapFixupEntry {
    unsigned short recordCount;
    unsigned short keepId;
    Vector4 *vertices;
    Vector4 *planes;
    MapRecordKind *kindTable;
    MapRecord *records;
} MapFixupEntry;

typedef MapFixupEntry MapRecordGroup;

/* A keep-off block (group 0x0Bxx) as the relocation builds it: the entry with its bounding box. */
typedef struct MapSweepBlock {
    unsigned short recordCount;
    unsigned short keepId;
    Vector4 *vertices;
    float yMax;
    float yMin;
    float xMax;
    float xMin;
    float zMax;
    float zMin;
    MapRecord *records;
} MapSweepBlock;

/* A moving floor mesh (group 0x05xx) as the relocation builds it. movedPosition is state: the elevator code sets it
 * through mapMovingFloorSetOrigin. */
typedef struct MapMovingFloor {
    unsigned short recordCount;
    unsigned short keepId;
    Vector4 *vertices;
    Vector4 *planes;
    MapRecordKind *kindTable;
    Vector4 maxBounds;
    Vector4 minBounds;
    Vector4 basePosition;
    Vector4 movedPosition;
    MapRecord *records;
} MapMovingFloor;

struct MapCollisionObject;

/*
 * The probe state (record set) a probe works in. The original kept it, 0x1A0 bytes, on the scratchpad by default.
 * start and end are the probe's two end points (probeStart and origin point at them or at the work copies of the
 * moving floor probe), step is the end minus the start in x and z.
 */
typedef struct MapRecordSet {
    Vector4 workStart;  /* the moving floor probe's copy of the start, in the frame of the floor */
    Vector4 workOrigin; /* and of the end */
    Vector4 start;
    Vector4 end;
    Vector4 step;               /* x and z: end minus start, set by the triangle walk */
    const Vector4 *motion;      /* displacement the probe moves by, or 0 */
    struct MapCollisionObject *collisionObject;
    int triangleCount;
    Vector4 *vertices;
    Vector4 *planes;
    MapRecord *records;
    MapRecordKind *kindTable;
    f32 heightTolerance;
    f32 collisionHeight; /* MAP_HEIGHT_NONE until a record is hit */
    MapRecord *collisionRecord;
    unsigned char blockCount;
    unsigned char loopCount;
    int hitKind;
    unsigned int hitEdge; /* vertex numbers of the hit edge, low | high << 16 */
    Vector4 *edgeStart;
    Vector4 *edgeEnd;
    f32 radius;
    f32 heightBase;
    unsigned short activeKeepId;
    f32 planeA[4];
    f32 planeB[4];
    Vector4 *triangleVertex[3];
    Vector4 hit;
    f32 passX;
    f32 passZ;
    Vector4 elevatorPosition;
    Vector4 elv; /* elevator position of the hit record */
    Vector4 *probeStart;
    Vector4 *origin;
} MapRecordSet;

int x3_mapRecordBlocksProbe(MapRecordSet *set, MapRecord *record);
int x3_mapRecordEdgeMissesSegment(MapRecordSet *set, MapRecord *record);

/*
 * Collision object, also the request block of the map probes: it remembers the triangle under its owner from frame to
 * frame (the current and previous record), the keep id of the moving floor, the behaviour bits of the probe, the walk
 * counts, the floor height of the last probe, the mesh to probe, the record set and the kind of the triangle.
 * mapCollisionObjectInit stores the defaults. Actors carry one by value. The 32-bit original was 48 bytes, this one
 * holds real pointers.
 */
typedef struct MapCollisionObject {
    MapRecord *record;                /* the hit record, 0 for none */
    MapRecord *previousRecord;
    unsigned short movingFloorKeepId; /* the keep id of the moving floor the owner stands on, 0 for none */
    unsigned short bits;     /* the behaviour bits of the probe (slide mode, steepness, retry, wall push, full
                                search, probing off) */
    unsigned int hitEdge;
    unsigned char passCount; /* number of passes of the triangle walk (default 4) */
    unsigned char stepLimit; /* number of triangles one pass may cross (default 200) */
    unsigned char missCount; /* probes in a row without a triangle */
    unsigned char wallClass; /* the class of the owner for class walls, 0xFF matches no wall */
    float heightTolerance;   /* how far above the owner a floor may be and still be taken */
    float distance;          /* the floor height of the last probe, MAP_HEIGHT_NONE for no floor */
    MapRecordGroup *block;   /* the mesh to probe, 0 means the first mesh of group 0x100 */
    MapRecordSet *recordSet; /* where the probe keeps its work state */
    int kind;                /* the kind code of the triangle under the owner */
    float unitWeight;        /* a movement factor computed from the steepness of the step */
    float radius;            /* radius of the owner for the push out of walls */
} MapCollisionObject;

/* Map collision entry points defined in undulate.c. */
MapRecordGroup *x3_mapRecordGroupFind(int groupType, int keepId);
void x3_mapCollisionObjectInit(MapCollisionObject *collisionObject);
void x3_mapCollisionInit(MapFixupBlock *block);
void x3_mapFixupBlockRelocate(MapFixupBlock *block);
f32 x3_UnduCheck(Vector4 *position, const Vector4 *delta, MapCollisionObject *object);
f32 x3_mapProbeScratchMove(Vector4 *position);
void x3_mapBindAndSnapObject(Vector4 *position, MapCollisionObject *collisionObject);
void x3_mapMovingFloorSetOrigin(s32 keepId, Vector4 *delta);

#endif
