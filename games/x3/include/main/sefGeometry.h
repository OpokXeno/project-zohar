/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SEFGEOMETRY_H
#define INCLUDE_MAIN_SEFGEOMETRY_H

/* Types owned by main/sefGeometry and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets
 * measured with the compiler). */

#include "shared.h"

/* The object a live effect record belongs to; only its position (+0x20, an xyz vector) is read here. */
typedef struct SefRecordOwner {
    unsigned char unmodeled_00[0x20];
    Vector4 position; /* +0x20 */
} SefRecordOwner;

/*
 * One effect record of the table sefGetScheduler returns, 0x150 bytes apart (the stride the owner-group loops step by).
 * Only the fields those loops read are named.
 */
typedef struct SefEffectRecord {
    int unmodeled_00;    /* +0x00 */
    int ownerGroupFlags; /* +0x04: 0x8000000 keeps the record out of the owner-group counts */
    unsigned char unmodeled_08[0x10 - 0x08];
    Vector4 unmodeled_10; /* +0x10 */
    Vector4 unmodeled_20; /* +0x20 */
    Vector4 unmodeled_30; /* +0x30 */
    unsigned char unmodeled_40[0x50 - 0x40];
    int inUse; /* +0x50: zero for a free record */
    unsigned char unmodeled_54[0x5C - 0x54];
    struct SefRecordOwner *ownedObject; /* +0x5C: the object (actor) the record follows */
    unsigned char unmodeled_60[0x70 - 0x60];
    int effectKey; /* +0x70: effect key the group functions compare */
    unsigned char unmodeled_74[0x13C - 0x74];
    unsigned short createdStep; /* +0x13C: step counter value (gSefExecSteps) at which the record was created; the group
                                   functions compare it */
    unsigned char unmodeled_13e[0x150 - 0x13E];
} SefEffectRecord;

/* Types owned by main/sefGeometry and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets
 * measured with the compiler). */

#include "main/sdv.h"
#include "main/sefEffectRuntime.h"

/* A special (X1's SdvSpecial, which also starts with its sequence): the sequence it runs, then its slot ids.
   sequence.position counts the rows reached; slotIds[i] (i < position) is the special record row i took, 0 once
   that record is freed or when no record was free. */
typedef struct SdvSpecial {
    SdvSequence sequence; /* +0x00 */
    unsigned char unmodeled_0C[6];
} SdvSpecial;

typedef struct SefEffectEntry {
    signed char lineIndex[32]; /* +0x00: 32 line indices, negative means none (sv_get_image_item.c's view) */
    signed char sortKey[32];   /* +0x20: the second byte of each line */
    int state;
    int flags;
    short key;
    unsigned char unmodeled_04a[1];
    signed char signal;
} SefEffectEntry;

/* The request key block sefGetRequestKeys returns (sefRequestKeyBlock; field effects use it too, it is not
 * battle-only). X3 layout measured from the asm of the sef, sdv and effect-entry code: the source and target actors of
 * the request at +0x00/+0x04, the hit-wait byte at +0x20, two kind matrices (kind 0x100 at +0x70, kind 0x200 at +0xB0)
 * and, from +0x2C8, one table word per kind (kinds 1, 0, 2, 3, 4, 6; the kind tables hold 64-byte matrices from +0x00,
 * 16-byte slot vectors from +0xCC0 and flag bytes from +0x155C). */
typedef struct SefLinkedContext {
    struct XenoActor *source; /* +0x000 */
    struct XenoActor *target; /* +0x004 */
    unsigned char unmodeled_008[0x20 - 0x08];
    unsigned char waitHit; /* +0x020 */
    unsigned char unmodeled_021[0x70 - 0x21];
    float kind256Matrix[4][4]; /* +0x070 */
    float kind512Matrix[4][4]; /* +0x0B0 */
    unsigned char unmodeled_0F0[0x2C4 - 0xF0];
    float kind1VectorY;     /* +0x2C4: stored into the slot vector's y when not 0 */
    int objectOffset;       /* +0x2C8: address of the kind 1 table (the linked object table) */
    int kindTableOffset[5]; /* +0x2CC: tables of kinds 0, 2, 3, 4 and 6 */
    unsigned char unmodeled_2E0[0x340 - 0x2E0];
} SefLinkedContext;

SefLinkedContext *x3_sefGetRequestKeys(void);
void *x3_sefGetActiveTableSlot(int index);
extern Matrix4 x3_sefCameraMatrix[1];

/* Partial local effect record: the point handles and the count of handles still held. The offsets of direction (+0x80),
 * noise
 * (+0xA0), position (+0xB0) and the vectors after them are 0x30 higher than in SefLineData of seft.c (+0x50, +0x70,
 * +0x80); only the fields from +0x67E on agree with it. */
typedef struct SefLocalData {
    float matrix[4][4]; /* +0x000 */
    unsigned char unmodeled_040[0x80 - 0x40];
    Vector4 direction; /* +0x080 */
    unsigned char unmodeled_090[0xa0 - 0x90];
    Vector4 noise;    /* +0x0a0 */
    Vector4 position; /* +0x0b0 */
    Vector4 drift;    /* +0x0c0 */
    unsigned char unmodeled_0d0[0xd8 - 0xd0];
    float scaleTime; /* +0x0d8 */
    unsigned char unmodeled_0dc[0xe0 - 0xdc];
    Vector4 positionValue; /* +0x0e0 */
    unsigned char unmodeled_0f0[0xf8 - 0xf0];
    short directionMode; /* +0x0f8 */
    unsigned char unmodeled_0fa[0x100 - 0xfa];
    Vector4 velocityValue; /* +0x100 */
    unsigned char unmodeled_110[0x118 - 0x110];
    int constantKeys; /* +0x118 */
    unsigned char unmodeled_11c[0x140 - 0x11c];
    Vector4 rotationValue; /* +0x140 */
    unsigned char unmodeled_150[0x160 - 0x150];
    Vector4 scaleValue; /* +0x160 */
    unsigned char unmodeled_170[0x67E - 0x170];
    short allocScanFlag; /* +0x67E: zero takes the one-slot check (sefAllocLocalData) */
    unsigned char unmodeled_680[0x694 - 0x680];
    int inUse; /* +0x694 */
    unsigned char unmodeled_698[0x69C - 0x698];
    short pointHandles[0x100];                  /* +0x69C */
    short cursor;                               /* +0x89C: the next slot the allocator tries */
    unsigned short pointCount;                  /* +0x89E: incremented on alloc, decremented when a handle is freed */
    unsigned char unmodeled_8A0[0x8B0 - 0x8A0]; /* the record stride is 0x8B0 (sefAllocEffectData) */
} SefLocalData;

/* Shared by src/main/seft.c and src/main/sefGeometry.c (one object until the cut at 0x203B18, 2026-11-24). */

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
typedef struct SefHermiteKey {
    unsigned char unmodeled_00[12];
    short key;                /* +12 */
    signed char nextKeyIndex; /* +14 */
    unsigned char curveFlags; /* +15: high nibble the ease mode, low nibble the curve kind */
} SefHermiteKey;
typedef struct SefEffectEntryRecord {
    unsigned char unmodeled_00[0x08];
    short entryId; /* +0x08 */
} SefEffectEntryRecord;
typedef struct SefEntryTableShort {
    SefEntry effectEntries[24];
    AlignedVector4 originVector; /* +0x20700 */
    int effectEntryCount;        /* +0x20710 */
} SefEntryTableShort;
typedef struct SefPartPlacement {
    Matrix4 matrix; /* +0x000 */
    unsigned char unmodeled_040[0xA0 - 0x40];
    Vector4 translation; /* +0x0A0 */
    unsigned char unmodeled_0B0[0xC0 - 0xB0];
    Vector4 scale; /* +0x0C0 */
    unsigned char unmodeled_0D0[0x200 - 0xD0];
    Vector4 point; /* +0x200 */
} SefPartPlacement;
typedef struct SefGlobalTransform {
    Matrix4 matrix;   /* +0x00 */
    Vector4 position; /* +0x40 */
    float scale;      /* +0x50 */
    short scaled;     /* +0x54: nonzero when scale applies */
    short kind;       /* +0x56 */
} SefGlobalTransform;
typedef signed char s8;
typedef int s32;
typedef struct SefMotionObject {
    unsigned char unmodeled_0000[0x50];
    Vector4 angles; /* +0x50 */
    unsigned char unmodeled_0060[0x70 - 0x60];
    Vector4 origin;     /* +0x70 */
    Vector4 quaternion; /* +0x80 */
    unsigned char unmodeled_0090[0xA0 - 0x90];
    Vector4 previousTarget; /* +0xA0 */
    Vector4 target;         /* +0xB0 */
    unsigned char unmodeled_00C0[0xE0 - 0xC0];
    Vector4 delta; /* +0xE0 */
    unsigned char unmodeled_00F0[0x178 - 0xF0];
    float speedA; /* +0x178 */
    unsigned char unmodeled_017C[0x1C0 - 0x17C];
    Vector4 basis; /* +0x1C0 */
    unsigned char unmodeled_01D0[0x1DC - 0x1D0];
    float time; /* +0x1DC */
    unsigned char unmodeled_01E0[0x1F8 - 0x1E0];
    int flags; /* +0x1F8 */
    unsigned char unmodeled_01FC[0x224 - 0x1FC];
    float speedB; /* +0x224 */
} SefMotionObject;
typedef struct M4 {
    AlignedVector4 r[4];
} M4;
typedef struct SefRunEntry {
    unsigned char unmodeled_00[0xC];
    short threshold;
    short payload;
} SefRunEntry;
typedef struct SefSearchOwner {
    unsigned char unmodeled_00[264];
    s32 tableOffset;
} SefSearchOwner;
typedef struct SefCameraMatrixBlock {
    M4 m0;
    M4 m40;
    AlignedVector4 v80;
    void *p90;
    int w94;
} SefCameraMatrixBlock;

#endif
