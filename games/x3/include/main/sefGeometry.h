/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SEFGEOMETRY_H
#define INCLUDE_MAIN_SEFGEOMETRY_H

/* Types owned by main/sefGeometry and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets
 * measured with the compiler). */

#include "shared.h"
#include "main/sdv.h"
#include "main/sdvFlare.h"
#include "main/seft.h"

/* The object a live effect record belongs to; only its position (+0x20, an xyz vector) is read here. */
typedef struct SefRecordOwner {
    unsigned char unmodeled_00[0x20];
    Vector4 position; /* +0x20 */
} SefRecordOwner;

struct XenoActor;

/*
 * One effect record, 0x150 bytes in the original (the offsets in the comments are the original's): one running
 * effect with its position, rotation, scale and colour, the actors it is attached to, its time, its speed, the sdv
 * sequences and the 32 slot handles. The pool is x3_sefEffectRecords (40 records). The pointers are real pointers, so
 * the record grows on a 64-bit host.
 */
typedef struct SefEffectRecord {
    int handleClass; /* +0x00: 0 in a record (a group has 1) */
    union {
        unsigned int flags;           /* +0x04: record flags (sef.md) */
        unsigned int ownerGroupFlags; /* 0x8000000 keeps the record out of the owner-group counts */
    };
    short mapper; /* +0x08: image list of the script file, the record holds one reference on it */
    short gate;   /* +0x0A: zero skips the record in the time scale scan */
    int time;     /* +0x0C: time since the start in thousandths of a frame */
    AlignedVector4 position; /* +0x10 */
    AlignedVector4 rotation; /* +0x20 */
    AlignedVector4 scale;    /* +0x30 */
    AlignedVector4 color;    /* +0x40: w is the alpha */
    union {
        const unsigned short *slotList; /* +0x50: slot list of the script, not null while the record is in use */
        const void *inUse;
    };
    const void *scriptBase; /* +0x54: base of the script */
    union {
        struct XenoActor *actors[6]; /* +0x58: the source, the target, then up to four more */
        SdvSefRequest request;       /* the same six actors as the alter sequences read them */
        struct {
            struct XenoActor *sourceActor;
            struct SefRecordOwner *ownedObject; /* +0x5C: the object (actor) the record follows */
        };
    };
    int effectKey;  /* +0x70 */
    float speed;    /* +0x74: a request speed of 0 becomes 1.0 */
    int word78;     /* +0x78 */
    SdvSequence effectSeq;      /* +0x7C */
    SdvSequence alter;          /* +0x88 */
    SdvCameraSchedule camera;   /* +0x94 */
    SdvSlotOwner special;       /* +0xC0: the specials of the record and their slots */
    SdvSequence wind;           /* +0xD8 */
    SdvFlareOwner tail;         /* +0xE4: the flare owner, its head ids at +0xF0 (main/sdvFlare.h) */
    float floatF4;              /* +0xF4 */
    float cullRadius;           /* +0xF8 */
    short slotIds[32];          /* +0xFC: indices of the record slots, -1 for none */
    unsigned short createdStep; /* +0x13C: step counter value (gSefExecSteps) at which the record was created */
    short recordIndex;          /* +0x13E: index of the record itself, the key of a linked group */
    unsigned short scalePercent; /* +0x140: scale in 0.01 units, 0 = use the entry scale */
    signed char delayFrames;    /* +0x142: frames left before the record starts */
    signed char linkValue;      /* +0x143 */
    signed char bytes144[6];    /* +0x144 */
    unsigned char liveSlotCount; /* +0x14A */
    unsigned char unmodeled_14B[0x150 - 0x14B];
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
 * battle-only): the actors and the key of the request being started, the matrices of the kinds and of the actors, the
 * line the step is on, and the tables of the battle (the kind 1 table holds the linked objects; the kind tables hold
 * 64-byte matrices from +0x00, 16-byte slot vectors from +0xCC0 and flag bytes from +0x155C). The offsets in the
 * comments are the original's. sevInitPtAllocator clears the block up to +0x2E0. */
struct SefLineData;
typedef struct SefLinkedContext {
    struct XenoActor *source;    /* +0x000 */
    struct XenoActor *target;    /* +0x004 */
    struct XenoActor *actors[4]; /* +0x008: the children of a large unit */
    int effectKey;               /* +0x018 */
    float scale;                 /* +0x01C */
    union {
        unsigned char waitHit; /* +0x020 */
        unsigned short word20;
    };
    unsigned short word22; /* +0x022 */
    int word24;            /* +0x024 */
    int word28;            /* +0x028 */
    int word2C;            /* +0x02C */
    unsigned char unmodeled_030[0x70 - 0x30];
    float kind256Matrix[4][4];    /* +0x070 */
    float kind512Matrix[4][4];    /* +0x0B0 */
    float actorMatrices[4][4][4]; /* +0x0F0: one matrix per child actor */
    float directionMatrix[4][4];  /* +0x1F0: set from the slot direction, row 3 from kind512 */
    unsigned char unmodeled_230[0x2B0 - 0x230];
    struct SefLineData *activeLine; /* +0x2B0: the line being stepped when its flags have 0x40, else null */
    int word2B4;                    /* +0x2B4 */
    int flags;                      /* +0x2B8 */
    int word2BC;                    /* +0x2BC */
    float float2C0;                 /* +0x2C0 */
    float kind1VectorY;             /* +0x2C4: stored into the slot vector's y when not 0 */
    struct SefEntry *objectTable;   /* +0x2C8: the entry of the source (the kind 1 table) */
    struct SefEntry *kindTables[5]; /* +0x2CC: the entries of the target and the four children (kinds 0, 2, 3, 4, 6) */
    unsigned char unmodeled_2E0[0x340 - 0x2E0];
} SefLinkedContext;

SefLinkedContext *x3_sefGetRequestKeys(void);
void *x3_sefGetActiveTableSlot(int index);
extern Matrix4 x3_sefCameraMatrix[1];

/* The line record SefLocalData is SefLineData of main/seft.h. */

/* Shared by src/main/seft.c and src/main/sefGeometry.c (one object until the cut at 0x203B18, 2026-11-24). */

/* The work area of the effect step (seft.c). The original kept it in the processor's scratchpad memory: the line step
 * copies the previous emission points of a line to its start, then stores the line there, and the point step keeps
 * its matrices, its work vectors and the switches of the line behind them. The offsets are the original's, the
 * pointers it holds (the line at +0x0, the drift at +0x26C) take eight bytes on a 64-bit host and nothing else lies
 * within them. SEF_SCRATCHPAD(type, offset) is one value of it. */
typedef union SefScratchpad {
    unsigned char bytes[0x400];
    AlignedVector4 vectors[0x40];
} SefScratchpad;

extern SefScratchpad x3_sefScratchpad;

/* The pointers of the work area: the line being stepped (+0x0 in the original), the key lists of its point tracks
 * (+0x250 to +0x264), its drift vector (+0x268) and its drift (+0x26C). They live beside the work area, so that the
 * values around them keep their offsets on every host. */
typedef struct SefStepRefs {
    struct SefLineData *line;
    SefTrackKey16 *scaleKeys;     /* +0x250 */
    SefTrackKey16 *angleKeys;     /* +0x254 */
    SefTrackKey *speedKeys;       /* +0x258 */
    SefTrackKey *alphaKeys;       /* +0x25C */
    SefTrackKey16 *colorKeys;     /* +0x260 */
    SefTrackKey16 *directionKeys; /* +0x264 */
    AlignedVector4 *driftVector;  /* +0x268: the line's constant drift vector */
    AlignedVector4 *drift;        /* +0x26C: the line's drift of this frame */
} SefStepRefs;

extern SefStepRefs x3_sefStepRefs;

/* The header shorts in front of a key list: index -1 is the tag, -2 the kind of the list. */
#define SEF_KEY_HEADER(keys, index) (((const short *)(const void *)(keys))[index])
#define SEF_SCRATCHPAD(type, offset) (*(type *)(void *)(x3_sefScratchpad.bytes + (offset)))
/* A key of a vector track read as a curve key (SefTrackKey16 of main/seft.h): curveFlags has the curve kind in the low
 * nibble and the ease mode in the high nibble. */
typedef SefTrackKey16 SefHermiteKey;
typedef struct SefEffectEntryRecord {
    unsigned char unmodeled_00[0x08];
    short entryId; /* +0x08 */
} SefEffectEntryRecord;
typedef struct SefEntryTableShort {
    SefEntry effectEntries[24];
    AlignedVector4 originVector; /* +0x20700 */
    int effectEntryCount;        /* +0x20710 */
} SefEntryTableShort;

extern SefEntryTableShort x3_sefEffectEntryTable;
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
