/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_UNDULATE_H
#define INCLUDE_MAIN_UNDULATE_H

/* Types of the map collision (undulate.c), shared with the other map files (unified 2026-11-20 from the TU-local
 * copies; offsets measured with the compiler). */

#include "shared.h"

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
 * One mesh of a block group, which is also a collision group: record count at +0x00, keep id at +0x02, vertex array at
 * +0x04 (vertices[0] gives the Y range of the group), planes, kinds, records from +0x10. UnduInit relocates the three
 * pointers through MapFixupEntryWords. The tag keeps its fixup-entry name because xenoActor.h names it; MapRecordGroup
 * is the same type.
 */
typedef struct MapFixupEntry {
    unsigned short recordCount; /* +0x00 */
    unsigned short keepId;      /* +0x02 */
    Vector4 *vertices;          /* +0x04 */
    Vector4 *planes;            /* +0x08 */
    MapRecordKind *kindTable;   /* +0x0C: the wall edge touched last, two vertex numbers */
    MapRecord records[1];       /* +0x10, recordCount entries */
} MapFixupEntry;

typedef MapFixupEntry MapRecordGroup;

struct MapCollisionObject;

/*
 * The probe state (record set) a probe works in, 0x1A0 bytes, on the scratchpad by default; the mapRegisterBlock set is
 * built on its stack. The X3 layout is measured from the asm (mapRecordPlaneDistance, UnduCheckSubCrossCheck,
 * UnduCheck): the vertex and plane arrays at +0x60/+0x64 and the two point pointers at +0x140/+0x144; the remaining
 * fields keep unmodeled names until read.
 */
typedef struct MapRecordSet {
    unsigned char unmodeled_00[0x40];
    f32 pointX; /* +0x40 */
    unsigned char unmodeled_44[0x4];
    f32 pointZ; /* +0x48 */
    unsigned char unmodeled_4C[0x8];
    Vector4 *motion;                            /* +0x54: displacement the probe moves by, or 0 */
    struct MapCollisionObject *collisionObject; /* +0x58 */
    int triangleCount;                          /* +0x5C */
    Vector4 *vertices;                          /* +0x60 */
    Vector4 *planes;                            /* +0x64 */
    MapRecord *records;                         /* +0x68 */
    MapRecordKind *kindTable;                   /* +0x6C */
    f32 heightTolerance;                        /* +0x70 */
    f32 collisionHeight;                        /* +0x74: MAP_HEIGHT_NONE until a record is hit */
    MapRecord *collisionRecord;                 /* +0x78 */
    unsigned char unmodeled_7C[0x8];
    int hitKind;            /* +0x84 */
    unsigned int countWord; /* +0x88 */
    unsigned char unmodeled_8C[0x4];
    Vector4 *edgeStart; /* +0x90 */
    Vector4 *edgeEnd;   /* +0x94 */
    unsigned char unmodeled_98[0xC];
    f32 heightBase; /* +0xA4 */
    unsigned char unmodeled_A8[0x4];
    unsigned short mask; /* +0xAC */
    unsigned char unmodeled_AE[0x2];
    f32 planeA[4];              /* +0xB0 */
    f32 planeB[4];              /* +0xC0 */
    Vector4 *triangleVertex[3]; /* +0xD0 */
    unsigned char unmodeled_DC[0x24];
    float probePoint[3]; /* +0x100 */
    unsigned char unmodeled_10C[0x4];
    Vector4 elv; /* +0x110: elevator position of the hit record */
    unsigned char unmodeled_120[0x20];
    Vector4 *probeStart; /* +0x140 */
    Vector4 *origin;     /* +0x144 */
    unsigned char unmodeled_148[0x58];
} MapRecordSet;

int x3_mapRecordBlocksProbe(MapRecordSet *set, MapRecord *record);
int x3_mapRecordEdgeMissesSegment(MapRecordSet *set, MapRecord *record);

/*
 * Collision object (48 bytes), also the request block of the map probes: it remembers the triangle under its owner from
 * frame to frame (the current and previous record), the keep id of the moving floor, the behaviour bits of the probe,
 * the walk counts, the floor height of the last probe, the mesh to probe, the record set and the kind of the triangle.
 * mapCollisionObjectInit stores the defaults at +0x00..+0x2C. Actors carry one at +0x6A0; the 48-byte storages of
 * mapProbe.c, mapProbeCollision.c and undulate.c are objects of their own.
 */
typedef struct MapCollisionObject {
    MapRecord *record;                /* +0x00: the hit record, 0 for none */
    MapRecord *previousRecord;        /* +0x04 */
    unsigned short movingFloorKeepId; /* +0x08: the keep id of the moving floor the owner stands on, 0 for none */
    unsigned short bits;     /* +0x0A: the behaviour bits of the probe (slide mode, steepness, retry, wall push, full
                                search, probing off) */
    unsigned int hitEdge;    /* +0x0C */
    unsigned char passCount; /* +0x10: number of passes of the triangle walk (default 4) */
    unsigned char stepLimit; /* +0x11: number of triangles one pass may cross (default 200) */
    unsigned char missCount; /* +0x12: probes in a row without a triangle */
    unsigned char wallClass; /* +0x13: the class of the owner for class walls, 0xFF matches no wall */
    float heightTolerance;   /* +0x14: how far above the owner a floor may be and still be taken */
    float distance;          /* +0x18: the floor height of the last probe, MAP_HEIGHT_NONE for no floor */
    MapRecordGroup *block;   /* +0x1C: the mesh to probe, 0 means the first mesh of group 0x100 */
    MapRecordSet *recordSet; /* +0x20: where the probe keeps its work state, the scratchpad by default */
    int kind;                /* +0x24: the kind code of the triangle under the owner */
    float unitWeight;        /* +0x28: a movement factor computed from the steepness of the step */
    float radius;            /* +0x2C: radius of the owner for the push out of walls */
} MapCollisionObject;

/* Map block header: flags at +0x00 (0x80 = fixed up, 3 = valid), group count at +0x01, group offsets from +0x04. */
typedef struct MapFixupBlock {
    unsigned char flags;         /* +0x00 */
    unsigned char groupCount;    /* +0x01 */
    unsigned short unmodeled_02; /* +0x02 */
    unsigned int firstGroup;     /* +0x04 */
} MapFixupBlock;

/* Map collision entry points defined in undulate.c. */
MapRecordGroup *x3_mapRecordGroupFind(int groupType, int keepId);
void x3_mapCollisionObjectInit(MapCollisionObject *collisionObject);

#endif
