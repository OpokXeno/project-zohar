/*
 * Declarations local to src/main/Undulate.c: the disc layout of a map's
 * collision and layout file (.id) and the work area of a query.
 *
 * The file is disc-layout data. Every table reference in it is a 32-bit byte
 * offset from the start of the file and stays one: nothing is written into
 * the file after loading, and each use adds the file's address.
 */
#ifndef SRC_MAIN_UNDULATE_H
#define SRC_MAIN_UNDULATE_H

#include "main/Undulate.h"

/* The 64-bit view of an attribute entry. The table lies in the collision file at 4-byte
 * alignment, so the view asks for no more than that. The layout of Windows ignores a type's
 * lower alignment, so the member of the union is packed as well: the words give the union its
 * alignment of 4 on every system. */
typedef unsigned long long UnduWallAttributeBits __attribute__((aligned(4)));

/* An attribute table entry is 8 bytes, read as two words. */
typedef union UnduWallAttributes {
    unsigned int words[2];
    UnduWallAttributeBits bits __attribute__((packed));
} UnduWallAttributes;

typedef struct UnduVertex {
    float x;
    float y;
    float z;
} UnduVertex;

/* A triangle. Its offsets are relative to the tables of its own mesh. */
typedef struct UnduTriangle {
    unsigned short wallAttributeIndex;
    unsigned short unmodeled_02;
    float planeOffset;
    unsigned short vertexOffset[3];
    unsigned short normalOffset;
    short neighbor[3];
    unsigned char unmodeled_16[2];
} UnduTriangle;

/* A locator group: `count` locators (x, y, z, yaw) numbered from firstIdentifier. */
typedef struct UnduColiGroup {
    unsigned short firstIdentifier;
    unsigned short count;
    unsigned int locators; /* file offset of float[count][4] */
} UnduColiGroup;

typedef struct UnduColiRecord {
    short count; /* The list ends at the first negative count. */
    unsigned char unmodeled_02[2];
    unsigned int headers; /* file offset of UnduDataHeader[count] */
} UnduColiRecord;

/* File type 0: five table offsets. No query reads them. */
typedef struct UnduColiTables {
    unsigned char type;
    unsigned char unmodeled_01[3];
    unsigned int tables[5];
} UnduColiTables;

/* File types 1 and 2. Type 1 has no record table. */
typedef struct UnduColiHead {
    unsigned char type;
    unsigned char directCount;
    unsigned char secondCount;
    unsigned char groupCount;
    unsigned int directHeaders; /* file offset of UnduDataHeader[directCount] */
    unsigned int secondHeaders; /* file offset of UnduDataHeader[secondCount] */
    unsigned int groups;        /* file offset of UnduColiGroup[groupCount] */
    unsigned int records;       /* file offset of UnduColiRecord[], type 2 only */
} UnduColiHead;

/* The collision blob is one of these kinds. Its type byte is the first byte of each. */
typedef union UnduColiBlob {
    UnduColiTables tables;
    UnduColiHead head;
} UnduColiBlob;

/* A mesh header is 20 bytes. Its identifier is compared by the search. */
typedef struct UnduDataHeader {
    unsigned short subCount;
    unsigned short identifier;       /* +0x02 */
    unsigned int vertexData;         /* file offset of the vertices */
    unsigned int normalData;         /* file offset of the normals */
    unsigned int subList;            /* file offset of UnduTriangle[subCount] */
    unsigned int wallAttributeTable; /* file offset of the attribute table */
} UnduDataHeader;

_Static_assert(sizeof(UnduTriangle) == 0x18, "collision triangle layout");
_Static_assert(sizeof(UnduColiGroup) == 8, "collision group layout");
_Static_assert(sizeof(UnduColiRecord) == 8, "collision record layout");
_Static_assert(sizeof(UnduColiTables) == 0x18, "collision type 0 layout");
_Static_assert(sizeof(UnduColiHead) == 0x14, "collision head layout");
_Static_assert(sizeof(UnduDataHeader) == 0x14, "collision mesh header layout");
_Static_assert(sizeof(UnduWallAttributes) == 8, "collision attribute layout");
_Static_assert(_Alignof(UnduWallAttributes) == 4, "collision attribute alignment");


/*
 * Work area of one query. The original kept it in the scratchpad, where its
 * first bytes were also the query block used when the caller passed none.
 * The mesh tables are real pointers into the file, resolved from the mesh
 * header at the start of each query.
 */
typedef struct UnduWork {
    UnduParam query; /* the built-in query block */
    float sample[3];
    UnduParam *wallAttrHeader; /* the query being answered */
    int subCount;              /* number of triangles to test */
    const unsigned char *vertexData;
    const unsigned char *normalData;
    const UnduTriangle *subList; /* the first triangle */
    const UnduWallAttributes *wallAttributeTable;
    float collisionPoint[3];
    float hitPoint[3];
    float *output; /* the caller's move vector, null when none was given */
    float heightTolerance;
    float collisionHeight;
    const UnduTriangle *collisionAttribute; /* the triangle of the result, null = none */
    unsigned char crossCheckCountX;
    unsigned char crossCheckCountZ;
    unsigned char collisionType;
    UnduWallAttributes wallAttributes;
    unsigned long long wallAttributeMask;
    unsigned long long wallAttributeValue;
} UnduWork;

#endif /* SRC_MAIN_UNDULATE_H */
