/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_NML_MODEL_SET_H
#define INCLUDE_MAIN_NML_MODEL_SET_H

/* Types owned by main/tu045 and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_2.h"
#include "x3_draw.h"

/* Bits of the model flag words. A name tells the behaviour the code shows; FLAG_n bits are not understood yet.
 * STATUS: PxyPacket.renderStatus (nmlRenderStatus). LEVEL: PxyPacket.renderLevel (pxyRenderLevel). PACKET:
 * PxyPacket.stateFlags3E4. DRAW: the draw flag word of the model render state. BATCH, PART and HEADER: the flag words of a
 * batch, PxyPart and PxyModelHeader. */
#define PXY_STATUS_FOG 0x1
#define PXY_STATUS_FORCE_VISIBLE 0x2
#define PXY_STATUS_TRANSLUCENT 0x4
#define PXY_STATUS_ZWRITE 0x8
#define PXY_STATUS_HIDDEN 0x10
#define PXY_STATUS_POINT_LIGHTS 0x40
#define PXY_STATUS_CONSTANTS_3DB 0x80
#define PXY_STATUS_FLAG_100 0x100
#define PXY_STATUS_FLAG_800 0x800
#define PXY_STATUS_FLAG_2000 0x2000
#define PXY_STATUS_FLAG_4000 0x4000
#define PXY_STATUS_BREAKUP                                                                                             \
    0x8000 /* the break-up effect (reflect* fields are its mode, progress, scale, push and mask) */
#define PXY_STATUS_FLAG_10000 0x10000
#define PXY_STATUS_TRANSLUCENT_FIRST 0x40000
#define PXY_STATUS_FLAG_200000 0x200000
#define PXY_STATUS_SHADOW_MAP 0x1000000
#define PXY_STATUS_SHADOW_CAMERA (1u << 28) /* the model is drawn as a shadow caster */
#define PXY_STATUS_FLAG_20000000 0x20000000

#define PXY_LEVEL_FLAG_1 0x1
#define PXY_LEVEL_FLAG_8 0x8
#define PXY_LEVEL_ALL_VISIBLE_SORT_FIRST 0x10
#define PXY_LEVEL_SEPARATE_BATCH 0x40
#define PXY_LEVEL_FLAG_200 0x200
#define PXY_LEVEL_FLAG_800 0x800

#define PXY_PACKET_NO_TRANSLUCENT_PASS 0x1
#define PXY_PACKET_FLAG_8 0x8

#define PXY_DRAW_GLOW_PENDING 0x4
#define PXY_DRAW_FLAG_8 0x8
#define PXY_DRAW_NO_FOG 0x80
#define PXY_DRAW_TEX_MAP_DROP_ALL 0x400

#define PXY_BATCH_SEPARATE 0x100000
#define PXY_BATCH_FLAG_2000000 0x2000000
#define PXY_BATCH_ZWRITE 0x8000000

#define PXY_PART_BONE_LOCAL 0x8
#define PXY_PART_OPAQUE_ONLY 0x10
#define PXY_PART_FLAG_20 0x20
#define PXY_PART_FLAG_40 0x40

#define PXY_HEADER_FLAG_1 0x1
#define PXY_HEADER_TRACK_VALUES 0x4
#define PXY_HEADER_FLAG_8 0x8
#define PXY_HEADER_BEST_RECORDS 0x10
#define PXY_HEADER_ZWRITE 0x20
#define PXY_HEADER_FLAG_80 0x80
#define PXY_HEADER_FLAG_100 0x100

/* Header flags that put a batch in the overlay list. */
#define PXY_HEADER_OVERLAY_FLAGS (PXY_HEADER_FLAG_80 | PXY_HEADER_FLAG_1)

/* The clip planes of a packet (five quadwords): two planes, then the rotation rows pxySetClipPlaneWithAngle fills. The
 * first angle row's x and y are also read as the clip depth and range. */
typedef struct PxyClipPlanes {
    AlignedVector4 plane[2]; /* +0x00: plane normal and distance */
    AlignedVector4 angle[2]; /* +0x20: rotX, rotY, then the next rotX, rotY */
} PxyClipPlanes;

/* The "pxy" model file header. */
typedef struct PxyModelHeader {
    char magic[4];     /* "pxy" */
    float version;     /* +0x04 */
    u32 flags;         /* +0x08: bit 0x2000 = per-geometry shadow mask */
    u32 fileSize[1];   /* +0x0c, a one-word array, read as *h->fileSize */
    char name[0x20];   /* +0x10 */
    int layerCount;    /* +0x30 */
    int hideMaskCount; /* +0x34: the map code clears one hide-mask bit for each */
    u8 unmodeled_38[4];
    int offset3C;   /* +0x3c */
    int partOffset; /* +0x40 */
    u8 unmodeled_44[4];
    int partCount; /* +0x48 */
    u8 unmodeled_4C[8];
    int rangeOffset;       /* +0x54 */
    int offset58;          /* +0x58 */
    int nJointMatrix;      /* +0x5c: number of global part matrices (pPxyHead->nJointMatrix in the original asserts) */
    int geometryCount;     /* +0x60 */
    int jointMatrixOffset; /* +0x64: offset of the joint matrices */
    int entryMatrixOffset; /* +0x68: offset of the 0x40-byte entry matrices (the default part matrices) */
    int geometryOffset;    /* +0x6c: offset of the 0x70-byte geometry array */
    int offset70;          /* +0x70 */
    int offset74;          /* +0x74 */
    int offset78;          /* +0x78 */
    u8 unmodeled_7C[0x80 - 0x7C];
    AlignedVector4 sphere; /* +0x80: bounding sphere centre, radius in w */
    float minX;            /* +0x90 */
    u8 unmodeled_94[0x98 - 0x94];
    float minZ; /* +0x98 */
    u8 unmodeled_9C[0xA0 - 0x9C];
    float maxX; /* +0xA0 */
    u8 unmodeled_A4[0xA8 - 0xA4];
    float maxZ; /* +0xA8 */
    u8 unmodeled_AC[0xC0 - 0xAC];
    int waterFlag; /* +0xc0: nonzero runs tiWaterObjectUpdate */
    u8 unmodeled_C4[0xC8 - 0xC4];
    int trackOffset;   /* +0xc8: offset of the PxyTrack of the flags-0x10 entries */
    int entryOffsets;  /* +0xcc: offset of the int table of entry offsets */
    int subPackOffset; /* +0xd0: offset of a second pack, 0 if none */
    u8 unmodeled_D4[0xE8 - 0xD4];
    int sortEntryOffset; /* +0xe8 */
} PxyModelHeader;

typedef struct PxyHideMask {
    u32 bits[1];
} PxyHideMask;

/* A 0x60-byte part of a pxy model (the record the scratchpad word at 0x7000001C points at while it is drawn). */
typedef struct PxyPart {
    u8 unmodeled_00[4];
    s16 entryIndex; /* +0x04: index into the model's entry table */
    u8 unmodeled_06[2];
    signed char layer; /* +0x08: layer, also the texture channel */
    u8 unmodeled_09[7];
    s16 matrixIndex; /* +0x10: index of the part matrix, also the bit of the pxyHideMask hide mask */
    u8 unmodeled_12[2];
    s16 index; /* +0x14: index into the per-part flag bytes */
    u8 unmodeled_16[2];
    u32 flags;              /* +0x18 */
    signed char styleLevel; /* +0x1C */
    u8 unmodeled_1D[3];
    Vector4 boundsMin;     /* +0x20 */
    Vector4 boundsMax;     /* +0x30 */
    AlignedVector4 sphere; /* +0x40: centre and radius */
    u8 unmodeled_50[0x60 - 0x50];
} PxyPart;

/* A 0x20-byte range of parts: [0] opaque, [1] translucent. */
typedef struct PxyDrawPartRange {
    u8 unk00[0x14];
    int first; /* +0x14 */
    int count; /* +0x18 */
    u8 unk1C[4];
} PxyDrawPartRange;

/* The 0x180-byte light block of a shadow projector, cleared for each model: the XglLightSet layout with the first
 * direction as a Vector4 (the matrix multiply and the w store take a vector) and the first colour as three floats. */
typedef struct PxyShadowLight {
    Vector4 direction; /* +0x00: directions[0] */
    u8 unmodeled_10[0x70 - 0x10];
    float color[3]; /* +0x70: colors[0] */
    u8 unmodeled_7C[0x180 - 0x7C];
} PxyShadowLight;

/* The shadow projector pxyCurrentShadow points to (0x36 quadwords). */
typedef union PxyVector {
    AlignedVector4 vector;
    u32 words[4];
} PxyVector;
/* The texture-coordinate vector of a shadow, uploaded as one 128-bit VIF datum. */
typedef union PxyShadowUv {
    Vector4 vector;
    XglMatrixQuadword quadword;
} PxyShadowUv;
typedef struct PxyShadow {
    Matrix light;            /* +0x000: light space to world */
    Matrix textureInverse;   /* +0x040 */
    Matrix view;             /* +0x080: world to light space */
    Matrix project;          /* +0x0c0: world to shadow texture */
    PxyShadowLight lighting; /* +0x100 */
    int x;                   /* +0x280: texture rectangle */
    int y;                   /* +0x284 */
    int width;               /* +0x288 */
    int height;              /* +0x28c */
    s16 repeatU;             /* +0x290: REGION_REPEAT instead of REGION_CLAMP */
    s16 repeatV;             /* +0x292 */
    s16 psm;                 /* +0x294 */
    s16 frameBase;           /* +0x296 */
    int clutOffset;          /* +0x298 */
    u8 unk29C[4];
    PxyVector scale;   /* +0x2a0: x, y = texture scale */
    u64 tex0;          /* +0x2b0 */
    u64 clamp;         /* +0x2b8 */
    PxyShadowUv uv;    /* +0x2c0: offset u, scale u, offset v, scale v */
    Vector4 unk2D0;    /* +0x2d0 */
    Vector4 direction; /* +0x2e0 */
    Vector4 center;    /* +0x2f0 */
    Vector4 min;       /* +0x300 */
    Vector4 max;       /* +0x310 */
    Vector4 bounds;    /* +0x320: centre and radius */
    void *unk330;      /* +0x330: cleared when the projector is set up */
    u8 unk334[4];
    u64 alphaData; /* +0x338: GS ALPHA_1 data (0x42 or 0x89) */
} PxyShadow;

/* One 0x20-byte record of a model's entry table: the offset and size of its data in the model file. */
typedef struct PxyTableEntry {
    u32 offset; /* +0x00 */
    u32 count;  /* +0x04 */
    u8 unmodeled_08[0x18];
} PxyTableEntry;

/* A "txy" texture block: the magic, the set table and the flag word. nmlModelSetTexture walks its bytes from +0x10 up
 * to size; the packet code reads the offsets of the texture sets from +0x10. */
typedef struct TxyBlock {
    char magic[4];    /* "txy" */
    int setCount;     /* +0x04 */
    u32 size;         /* +0x08 */
    u32 flags;        /* +0x0c: bit 31 set while the table is pending */
    int setOffset[8]; /* +0x10: one offset per index, to a packet set */
} TxyBlock;

typedef struct XglPacket XglPacket;

void x3_pxySetDrawCallback(void (*drawCallback)(int));
/* Init of the pxy module (xgl_render.c runs it). */
void x3_nmlModelConstruct(void);
/* Flushes the frame's models. */
void x3_pxyFlush(void);
/* Port: the direct sends of drawing registers become draws queued under the same key (key % 12 / 2 is the group, key / 12
 * the row) and the same flag (the camera of a group played per camera), played where the flush played the key's group:
 * 2D primitives with a state of the 2D interface, kept in the library's frame memory. */
void x3_nmlModelDirectPrimitivesFlagged(int key, int flag, const ZrState *state, int kind, const X3DrawVertex *vertices,
                                        int count, int width, int height);
/* Queues a draw in place of a direct send of the key (see x3_nmlModelDirectPrimitivesFlagged): the function is called
 * with user where the flush plays the key's group. */
void x3_nmlModelDirectDraw(int key, void (*draw)(void *user), void *user);
void x3_nmlModelDirectDrawFlagged(int key, int flag, void (*draw)(void *user), void *user);
void x3_nmlModelDirectPrimitives(int key, const ZrState *state, int kind, const X3DrawVertex *vertices, int count,
                                 int width, int height);
/* The value of a key track (x time, y value) at time. */
float x3_pxyInterpolateKeys(int count, Vector4 *keyframes, float time, float weight);

/* Per studio, nonzero when its camera takes part in drawing. */
extern int x3_pxyCameraEnabled[4];

void x3_pxyEnableFlag8(void);

void x3_pxyModelRenderStateLoadLight(const void *lightSet);

/* PORT: keeps the frame's model settings at the end of a logic frame and restores them for each draw run
 * between two logic frames. */
void x3_pxyFrameSettingsKeep(void);
void x3_pxyFrameSettingsAgain(void);

#endif
