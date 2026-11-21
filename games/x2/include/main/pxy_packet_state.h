#ifndef INCLUDE_MAIN_PXY_PACKET_STATE_H
#define INCLUDE_MAIN_PXY_PACKET_STATE_H

#include "shared.h"
#include "main/xgl_light.h"
#include "main/xgl_2.h"

/* One 16-byte entry of the direct queue (a GIF packet of A+D pairs): data and register address, or four words (the tag,
 * then the header words, are written through the word view). */
typedef union XglDirectQueueEntry {
    struct {
        u64 data;
        u64 address;
    };
    u32 word[4];
} XglDirectQueueEntry;

/* One source entry of xglDirectQueueAppendFlushWide: the data doubleword and the register address. */
typedef struct XglDirectQueueSourceEntry {
    u64 data;
    u32 address;
    u8 unmodeled_0c[4];
} XglDirectQueueSourceEntry;

/* A "txy" texture block: the magic, the set table and the flag word. nmlModelSetTexture walks its bytes from +0x10 up
 * to size; the packet code reads the offsets of the texture sets from +0x10. */
typedef struct TxyBlock {
    char magic[4];    /* "txy" */
    int setCount;     /* +0x04 */
    u32 size;         /* +0x08 */
    u32 flags;        /* +0x0c: bit 31 set while the table is pending */
    int setOffset[8]; /* +0x10: offsets of the packet sets; the file table has 32 slots, only eight are declared */
} TxyBlock;

/* One 0x20-byte record of a model's entry table: the offset and size of its data in the model file. */
typedef struct PxyTableEntry {
    u32 offset; /* +0x00 */
    u32 count;  /* +0x04 */
    u8 unmodeled_08[0x18];
} PxyTableEntry;

/* The clip planes of a packet (five quadwords): two planes, then the rotation rows pxySetClipPlaneWithAngle fills. The
 * first angle row's x and y are also read as the clip depth and range. */
typedef struct PxyClipPlanes {
    AlignedVector4 plane[2]; /* +0x00: plane normal and distance */
    AlignedVector4 angle[2]; /* +0x20: rotX, rotY, then the next rotX, rotY */
} PxyClipPlanes;

/* The "pxy" model file header. */
typedef struct PxyHeader {
    char magic[4];   /* "pxy" */
    float version;   /* +0x04 */
    u32 flags;       /* +0x08: bit 0x2000 = per-geometry shadow mask */
    u32 fileSize[1]; /* +0x0c, a one-word array, read as *h->fileSize */
    char name[0x20]; /* +0x10 */
    int layerCount;  /* +0x30 */
    int entryCount;  /* +0x34: same count as geometryCount (+0x60) */
    u8 unmodeled_38[4];
    int entryTableOffset; /* +0x3c: offset of the PxyTableEntry table (packet->entries) */
    int partOffset;       /* +0x40 */
    u8 unmodeled_44[4];
    int partCount; /* +0x48 */
    u8 unmodeled_4C[8];
    int rangeOffset;        /* +0x54 */
    int materialOffset;     /* +0x58: offset of the material table */
    int nJointMatrix;       /* +0x5c: number of global part matrices (pPxyHead->nJointMatrix in the original asserts) */
    int geometryCount;      /* +0x60 */
    int jointMatrixOffset;  /* +0x64: offset of the joint matrices */
    int entryMatrixOffset;  /* +0x68: offset of the 0x40-byte entry matrices (the default part matrices) */
    int geometryOffset;     /* +0x6c: offset of the 0x70-byte geometry array */
    int defaultJointOffset; /* +0x70: offset of the default joint matrices */
    int trackHeaderOffset;  /* +0x74: offset of the track header */
    int trackTableOffset;   /* +0x78: offset of the table of track part offsets */
    u8 unmodeled_7C[0x80 - 0x7C];
    AlignedVector4 sphere; /* +0x80: bounding sphere centre, radius in w */
    float minX;            /* +0x90: box corner min, x */
    u8 unmodeled_94[0x98 - 0x94];
    float minZ; /* +0x98: box corner min, z */
    u8 unmodeled_9C[0xA0 - 0x9C];
    float maxX; /* +0xA0: box corner max, x */
    u8 unmodeled_A4[0xA8 - 0xA4];
    float maxZ; /* +0xA8: box corner max, z */
    u8 unmodeled_AC[0xC0 - 0xAC];
    int waterOffset; /* +0xc0: offset of the water table (WAT chunk), 0 if none */
    u8 unmodeled_C4[0xC8 - 0xC4];
    int trackOffset;   /* +0xc8: offset of the PxyTrack of the flags-0x10 entries */
    int entryOffsets;  /* +0xcc: offset of the int table of entry offsets */
    int subPackOffset; /* +0xd0: offset of a second pack, 0 if none */
    u8 unmodeled_D4[0xE8 - 0xD4];
    int sortEntryOffset; /* +0xe8 */
} PxyHeader;

struct PxyPartRange;
union Matrix;
struct PxyShadow;
struct PxyHideMask;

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
    signed char styleLevel; /* +0x1C: back-face removal switch and side */
    u8 unmodeled_1D[3];
    Vector4 boundsMin;     /* +0x20 */
    Vector4 boundsMax;     /* +0x30 */
    AlignedVector4 sphere; /* +0x40: centre and radius */
    u8 unmodeled_50[0x60 - 0x50];
} PxyPart;

/*
 * The model packet: everything the library knows about one submitted model. The setters of the
 * next model fill one such block, pxySubmitModel copies it into the frame's memory, and the
 * draw code reads only the copy. The original kept the block as 0x2a0 bytes of variables that
 * start at nmlRenderStatus. The members follow that block's order, and a member with two
 * names has one for the setters and one for the draw code.
 */
struct PxyHideMask;
struct PxyPartRange;
struct PxyShadow;
typedef struct PxyPacket {
    u32 renderStatus;
    int camera;   /* the camera that owns the model */
    int drawMode; /* the shadow mode: 1 and 4 cast shadows */
    struct PxyHideMask *hideMask; /* geometry the game hides */
    PxyHeader *header;
    struct PxyPartRange *ranges;
    void *materialTable;
    u8 *channelTable; /* the geometry records, 0x70 bytes each */
    PxyPart *parts;
    void *defaultPartMatrices;
    void *defaultJointMatrices;
    u8 *matrixTable; /* the joint matrices the model is drawn with */
    void *jointBaseMatrices;
    u8 *partFlags;
    TxyBlock *textureTable;
    PxyTableEntry *entries;
    PxyHeader *parentHeader;
    float reflectTransparency; /* transparency of the break-up pieces */
    float transparency;
    float circleShadowScale;
    void *trackHeader;
    void *trackTable;
    float shadowAlpha;          /* shadow strength */
    union Matrix *boneMatrices; /* one per part matrix index */
    float focusX;
    float focusY;
    int (*levelTable)[4]; /* the fog factors of the geometry records */
    XglLightSet *light;
    union {
        float unmodeled_70[4];
        long long stencilAlpha[2]; /* the blend value of a stencil model and its register number */
    };
    struct PxyShadow *shadow; /* the shadow projector; the matrices of its camera, the view at index 3 */
    u32 drawFlags;            /* the render level */
    float modelScaleMax;
    float animTime;
    int clipEnabled;
    float shadowY; /* height of the shadow plane */
    union Matrix *shadowMatrix;
    int frameWriteMask; /* write mask of the picture, the visible override */
    union Matrix *motionGlobalMatrices;
    s16 planeCount;
    s16 clipPlaneMaskedCount; /* 2 = the pieces move the other way */
    PxyClipPlanes *planes;
    union Matrix *globalMatrices;
    float clipPlaneMaskedTime; /* time factor */
    u8 *clipPlaneMask;         /* mask of the geometries that break up */
    float clipPlaneMaskedScale; /* plane distance scale */
    float clipPlaneMaskedPush;  /* push strength */
    float lowerClipHeight;
    struct PxyHideMask *secondPartMask;
    float upperClipHeight;
    float fadeMetric;
    u8 *shadowReceiverParts; /* 16 part indices ended by 0xff, the receivers of the shadow */
    u32 unmodeled_D4;        /* state flags */
    float fadeAlpha;
    Matrix4 localMatrix __attribute__((aligned(16))); /* model to world: the draw matrix. Its last row is also
                                                        * the shadow offset */
    Matrix worldMatrix; /* the inverse of the draw matrix */
    AlignedVector4 modelScale;
    int cameraMask[4]; /* nonzero where a camera draws the model */
    int cameraFog[4];  /* per studio camera fog factor, out of 4080 */
    union {
        AlignedVector4 fogColor;
        struct {
            float fogColorR;
            float fogColorG;
            float fogColorB;
        };
    };
    union {
        AlignedVector4 fogParams;
        float unmodeled_1A0[4];
    };
    Vector4 center; /* bounding sphere centre (the shadow position), the radius in w */
    void (*preDraw)(int, int);  /* called before and after the model's batch in the main pass, */
    void (*postDraw)(int, int); /* with the camera and the draw pass */
    float unmodeled_1E0[8][4]; /* the track values */
    float unmodeled_260[4][4];
} PxyPacket;

extern XglDirectQueueEntry *x2_xglDirectQueueBuffer;
extern int x2_xglDirectQueueCount;

/* The wrap modes of a texture rectangle and the value that states them with the rectangle: the
 * two modes, then the lower and upper bounds of u and of v, 10 bits each. */
#define PXY_WRAP_REGION_CLAMP 2
#define PXY_WRAP_REGION_REPEAT 3
#define PXY_WRAP_VALUE(wrapU, wrapV, minU, maxU, minV, maxV)                                                           \
    ((u64)(wrapU) | ((u64)(wrapV) << 2) | ((u64)(minU) << 4) | ((u64)(maxU) << 14) | ((u64)(minV) << 24) |             \
     ((u64)(maxV) << 34))
/* The pixel formats of a shadow texture. */
#define PXY_SHADOW_FORMAT_32 0
#define PXY_SHADOW_FORMAT_8 0x13
#define PXY_SHADOW_FORMAT_4 0x14

typedef struct PxyBatch {
    s16 start; /* +0x00: first entry in pxyDrawEntryTable */
    s16 count;
    float depth;
    u32 flags;
    PxyPacket *packet; /* +0x0c */
    s16 unk10;
    s16 next;                     /* +0x12: index of the next batch, < 0 at the end */
    struct PxyBatch *translucent; /* +0x14 */
    u8 unk18[8];
} PxyBatch;

typedef struct PxyBatchTable {
    PxyBatch batches[256];
    int unk2000;
    int unk2004;
    int count; /* +0x2008 */
    int unk200C;
} PxyBatchTable;

typedef struct PxyDrawEntry {
    PxyPart *part;
    PxyPacket *packet;
} PxyDrawEntry;

/* One 16-byte record of the pxy entry table pxyEntryQueue. */
typedef struct PxyEntry {
    void *data;           /* +0x00: the packet data, copied to the attribute buffer when the key is even */
    unsigned short value; /* +0x04: low half of the second argument */
    unsigned char group;  /* +0x06: bit index into pxyEntryGroupMask */
    unsigned char flag;   /* +0x07 */
    int state;            /* +0x08 */
    unsigned char row;    /* +0x0C: key / 12 */
    unsigned char unmodeled_0d[3];
    void (*draw)(void *user); /* PORT: an entry that draws at once when its group is played, with data as its argument */
} PxyEntry;

/* The draw state while the batches are drawn: the entry, part and packet being drawn, which
 * the packet code reads. The original kept it in its scratchpad memory. */
typedef struct PxyDrawWork {
    PxyDrawEntry *entry;   /* +0x00 */
    int i;                 /* +0x04 */
    u32 batchFlags;        /* +0x08 */
    int count;             /* +0x0c */
    PxyPacket *packet;     /* +0x10 */
    PxyPacket *lastPacket; /* +0x14 */
    int mode;              /* +0x18 */
    PxyPart *part;         /* +0x1c */
    u32 partFlags;         /* +0x20 */
    u32 packetFlags;       /* +0x24 */
    int unk28;             /* +0x28 */
    u8 cameraBit;          /* +0x2c */
    u8 unk2D[3];
    u32 frameMask;   /* +0x30 */
    u32 frameBase;   /* +0x34 */
    PxyBatch *batch; /* +0x38 */
} PxyDrawWork;

extern PxyDrawWork x2_pxyDrawWork;

/* The matrices of a shadow's projection and of its receiver, where the original sent them to
 * the vertex program. */
void x2_pxyEmitShadowProjection(const Matrix *matrix, const Vector4 *uv);
void x2_pxyEmitShadowReceiver(const Matrix *matrix);

/* What the draw code tells the port where the original wrote register values into its packet:
 * the picture buffer drawn into and its write mask, the depth write, the alpha correction bit,
 * the pixel tests, the blend, the scissor, and the sprites of the screen passes. context is 1
 * or 2: the original kept two sets of these values and its strips chose one. */
void x2_pxyEmitTarget(int context, u32 frameBase, u32 writeMask);
void x2_pxyEmitDepthMask(int context, int masked);
void x2_pxyEmitAlphaCorrection(int context, int on);
void x2_pxyEmitTest(int context, int alphaTest, int alphaMethod, int alphaReference, int alphaFail, int destTest,
                    int destMode, int depthTest, int depthMethod);
void x2_pxyEmitBlend(int context, int a, int b, int c, int d, int fix);
void x2_pxyEmitBlendValue(int context, u64 value);
void x2_pxyEmitScissor(int context, int left, int right, int top, int bottom);
void x2_pxyEmitClamp(u64 value);
void x2_pxyEmitPictureTexture(u32 block, int withAlpha);
void x2_pxyEmitTextureValue(u64 value);
void x2_pxyEmitFilter(int linear);
void x2_pxyEmitColor(int red, int green, int blue, int alpha);
void x2_pxyEmitSprite(int textured, int blended);
void x2_pxyEmitUv(int u, int v);
void x2_pxyEmitCorner(int x, int y);

/* Functions of src/main/pxy_packet_state.c that other files call. */

void x2_pxySetRotateFreeze(int value);
void x2_nmlPacketClrTextureCache(void);
void x2_nmlPacketClrMatrixCache(void);
void x2_nmlPacketClrModelCache(void);
void x2_pxyResetSubmitCount(void);
int x2_pxyGetSubmitCount(void);
void x2_pxyClearFlushDone(void);
void x2_pxySetFlushDone(void);
void x2_nmlPacketAddWaitMicrocodeIrq(void);
void x2_xglPacketModeReset(void);
void x2_xglPacketSetMode3Flag(int value);
void x2_xglPacketSetMode4Flag(int value);
int x2_xglRoundUpPow2(int size);
int x2_xglRoundUpLog2(int size);
int x2_xglPsmBufferWidthEven(int size, int psm);
void x2_nmlPacketGsInit(void);
void x2_packet_gs_entry64(u64 address, u64 data);
void x2_xglDirectQueueDefer(int flag, int key);
void x2_pxyUploadPacketState(int mode, PxyPacket *model);
void x2_pxyUploadViewMatrices(void);
void x2_pxyUploadPartState(void);
void x2_pxyUploadRenderFlags(int mode);
void x2_xglPacketSelectDefaultMode(void);
void x2_nmlPacketAddTransMicrocode(PxyPacket *model);
void x2_pxyUploadBoneMatrices(void);
void x2_nmlPacketAddTexture(void);
void x2_nmlPacketAddGsFlush(void);
void x2_nmlPacketAddGsFlushWide(void);
void x2_pxyResetGsState(void);
void x2_xglStudioSetScissor(void);
void x2_xglSetFullScreenScissor(void);
void x2_pxyDrawPartData(void);
void x2_nmlPacketAddScreenClear(u32 frameBase, u32 flags);
/* PORT: the pass that draws the glowing parts into the work page lies between these two. */
void x2_pxyWorkPassOpen(void);
/* Draws the parts of the open scene view, so that a draw over the picture comes after them. */
void x2_pxyViewClose(void);
void x2_pxyWorkPassClose(void);
void x2_pxyDrawTextureRect(u32 texBase, Vector4 *srcRect, u32 frameBase, Vector4 *dstRect);
void x2_pxyFillFrameAlphaMsbStrip(u16 unused0);
void x2_pxySoftenShadow(u32 frameBase, PxyPacket *packet);
/* The render services' own shadows (pxy_packet_state.c): the models of an actor's pack cast in this
 * frame; the shadow pass of the casters around the draw of their batches; the marks cleared. */
void x2_pxyMarkShadowCaster(const void *modelPack);
int x2_pxyShadowCastersBegin(const struct XglLightSet *light, int fieldRise);
void x2_pxyShadowCastersEnd(void);
void x2_pxyShadowCastersClear(void);
void x2_nmlPacketMakeCircleTexture(PxyPacket *model);
void x2_nmlPacketSendCircleTexture(const void *indices, void *palette);
void x2_pxyUploadScreenSampleParams(void);
void x2_pxySetGlobalColor(const Vector4 *colorScale);
void x2_pxyUpdateBreakRotation(int reflect);
void x2_pxySetBlackFogFlag(int flag);
void x2_pxySetDrawPass(int value);
void x2_xglStudioSelect(int index);
float x2_xglPacketQueuedPercent(void);
float x2_xglPacketBufferUsedPercent(void);
void x2_xglPacketInitVuState(void);
void *x2_nmlPacketSetAttributeData16N(void *matrices, int count);
void *x2_nmlPacketSetAttributeAlloc16N(int count);
void x2_pxySetAlphaRef(int value);
void x2_xglPacketInitVuStateArg(int value);
void x2_xglPacketAddRefOffset(const void *data, int count, int offset);
void x2_xglDirectQueueAppendFlushWide(XglDirectQueueSourceEntry *source, int count);
void x2_xglDirectQueueSubmitRef(void);

#endif /* INCLUDE_MAIN_PXY_PACKET_STATE_H */
