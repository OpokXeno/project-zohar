/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PXY_PACKET_STATE_H
#define INCLUDE_MAIN_PXY_PACKET_STATE_H

#include "shared.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"

/* One quadword of a GIF packet, as four words (the tag) or as two register-data pairs. Other files still build such
 * quadwords. */
typedef union GifQword {
    u32 tagWords[4];
    u64 reg[2];
    float floats[4];
} GifQword;

/* The clip planes of a model (five quadwords): two planes, then the rotation rows pxySetClipPlaneWithAngle fills. The
 * first angle row's x and y are also read as the clip depth and range. Rows are compared as words by the setters. */
typedef union PxyRowBits {
    Vector4Elements row;
    u32 rowWords[4];
} PxyRowBits;

typedef struct PxyPlaneTable {
    PxyRowBits plane[2]; /* plane normal and distance */
    PxyRowBits angle[2]; /* rotX, rotY, then the next rotX, rotY */
} PxyPlaneTable;

/* One best-value record of a header with flag 0x10 (pxyUpdateHeaderTracks). */
typedef union PxyBestRecord {
    struct {
        float best;
        int bestIndex;
        int bestCount;
        int unk0C; /* not read */
    };
    int rawWords[4];
} PxyBestRecord;

/*
 * The model packet: everything the library knows about one submitted model. The setters of the next model fill the
 * one in the render state (PxyModelRenderState.next), pxySubmitModel copies it into the frame's memory, and the draw
 * code reads only the copy. The members keep the order of the original's 0x370-byte block.
 */
typedef struct PxyPacket {
    u32 renderStatus;             /* the flag word of the model code (PXY_STATUS_*) */
    int activeCameraIndex;        /* studio of the camera the model is entered for */
    int shadowMode;               /* 1, 4 and 5 project a shadow, 2 draws the circle shadow, 3 the flat one */
    PxyHideMask *hideMask;        /* one bit per part matrix, a set bit hides the part */
    u8 *secondPartMask;           /* per part matrix, the part's strength, zero hides the part */
    PxyModelHeader *modelHeader;
    PxyDrawPartRange *partRanges; /* [0] opaque, [1] translucent */
    void *headerTable58;
    u8 *headerTable6C;            /* the geometry records, 0x70 bytes each */
    PxyPart *parts;
    Matrix *defaultPartMatrices;
    Matrix *defaultJointMatrices;
    Matrix *jointMatrices;        /* the joint matrices the model is drawn with */
    void *headerTable64;
    u8 *partVisibilityFlags;      /* one byte per part, bit 0x80 visible, one bit per camera */
    u8 *secondPartFlags;          /* per part, the strength byte of its matrix, 0xFF where it has none */
    TxyBlock *txyBlock;
    PxyTableEntry *headerTable3C;
    PxyModelHeader *parentHeader;
    float reflTransparency;       /* transparency of the break-up pieces */
    float transparency;
    float mainAlpha;              /* the main alpha of the model */
    void *headerTable74;          /* the track header */
    void *headerTable78;          /* the table of track part offsets */
    float shadowAlpha;            /* shadow strength */
    Matrix *partMatrices;         /* one per part matrix index */
    float trackCallerA;           /* the two caller values of the animated tracks */
    float trackCallerB;
    int (*geometryFogFactors)[4]; /* the fog factors of the geometry records, per camera */
    XglLightSet *currentLight;
    long long alphaRegValue;      /* the blend value of a model with a blend of its own (render status 0x80) */
    long long alphaRegAddress;    /* and its register number, 0x42 */
    struct PxyShadow *currentShadow; /* the shadow projector */
    int renderLevel;              /* PXY_LEVEL_* */
    float modelScaleMax;
    float animTime;
    int clipEnabled;
    float shadowPlaneHeight;
    float (*shadowMatrix)[4];     /* nonzero where the flat shadow pass draws the packet */
    int frameMask;                /* write mask of the picture */
    Matrix *motionGlobalMatrices;
    s16 clipPlaneCount;
    u16 breakupMode;              /* 2 = the pieces move the other way */
    PxyPlaneTable *clipPlanes;
    Matrix *globalMatrices;       /* one matrix per joint */
    float breakupProgress;        /* time factor of the break-up */
    u32 *breakupMask;             /* mask of the geometries that break up */
    float breakupScale;           /* plane distance scale */
    float breakupPush;            /* push strength */
    float shadowHeightLower;
    PxyHideMask *secondPartBitMask; /* one bit per part matrix: set bits draw outside the fourth pass only */
    float shadowHeightUpper;
    float fadeMetric;
    u8 *receiverPartList;         /* up to 16 part indices ended by 0xFF, the shadow receivers */
    u32 stateFlags3E4;            /* bit 4 draws with the untextured templates, bit 8 asks for the glow */
    float fadeAlpha;              /* the uniform scale of the specular colour */
    Matrix drawMatrix;            /* model to world */
    Matrix drawInverseMatrix;     /* world to model */
    Vector4 modelScale;
    u32 cameraVisible[4];         /* nonzero where a camera draws the model */
    int cameraFog[4];             /* per camera, the fog factor << 4, out of 4080 */
    PxyVector fogColor;
    AlignedVector4 fogParams;
    Vector4 modelPosition;        /* bounding sphere centre (the shadow position), the radius in w */
    void (*preDrawHook)(int camera, int drawPass);  /* called before and after the model's batch in the main pass */
    void (*postDrawHook)(int camera, int drawPass);
    float trackValues[20][4];     /* the track values the vertex program read */
    PxyBestRecord trackBestRecords[4];
} PxyPacket;

typedef struct PxyBatch {
    s16 firstDrawEntry; /* first entry in the draw entry table */
    s16 drawEntryCount;
    float depth;
    u32 batchFlags;
    PxyPacket *packet;
    s16 unk10;
    s16 nextBatch;                /* index of the next batch, < 0 at the end */
    struct PxyBatch *translucent;
} PxyBatch;

typedef struct PxyBatchTableTail {
    int unk2000;
    int unk2004;
    int count;
    int unk200C;
} PxyBatchTableTail;

typedef struct PxyBatchTable {
    PxyBatch batches[256];
    PxyBatchTableTail tail;
} PxyBatchTable;

/* One record of the draw entry table: the part and the packet it belongs to. */
typedef struct PxyDrawEntry {
    PxyPart *part;
    PxyPacket *packet;
} PxyDrawEntry;

/* An entry of the queue of draws that callers place in the library's passes (x3_nmlModelDirectDraw): the original
 * kept a packet and its length there, the port the function that draws in its place. */
typedef struct PxyEntry {
    void *data;          /* the argument of draw */
    unsigned char group; /* bit index into the entry group mask */
    unsigned char flag;  /* the camera of an entry of the groups played per camera */
    unsigned char row;   /* key / 12 */
    void (*draw)(void *user);
} PxyEntry;

/* The draw state while the batches are drawn: the entry, part and packet being drawn, which the packet code reads.
 * The original kept it in its scratchpad memory. */
typedef struct PxyDrawWork {
    PxyDrawEntry *entry;
    int i;
    u32 batchFlags;
    int count;
    PxyPacket *packet;
    PxyPacket *lastPacket;
    int mode;
    PxyPart *part;
    u32 partFlags;
    u32 packetFlags; /* copy of the packet's renderStatus */
    int unk28;
    u8 cameraBit;    /* bit of the camera being drawn */
    u32 frameMask;   /* frame bits masked in addition to the packet's */
    u32 frameBase;
    PxyBatch *batch;
} PxyDrawWork;

extern PxyDrawWork x3_pxyDrawWork;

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

/* The matrices of a shadow's projection and of its receiver, where the original sent them to the vertex program. */
void x3_pxyEmitShadowProjection(const Matrix *matrix, const Vector4 *uv);
void x3_pxyEmitShadowReceiver(const Matrix *matrix);

/* What the draw code tells the port where the original wrote register values into its packet: the picture buffer
 * drawn into and its write mask, the depth write, the alpha correction bit, the pixel tests, the blend, the scissor.
 * context is 1 or 2: the original kept two sets of these values and its strips chose one. */
void x3_pxyEmitTarget(int context, u32 frameBase, u32 writeMask);
void x3_pxyEmitDepthMask(int context, int masked);
void x3_pxyEmitAlphaCorrection(int context, int on);
void x3_pxyEmitTest(int context, int alphaTest, int alphaMethod, int alphaReference, int alphaFail, int destTest,
                    int destMode, int depthTest, int depthMethod);
void x3_pxyEmitBlendValue(int context, u64 value);
void x3_pxyEmitScissor(int context, int left, int right, int top, int bottom);
void x3_pxyEmitClamp(u64 value);
void x3_pxyEmitCorner(int x, int y);
void x3_pxyEmitUv(int u, int v);
void x3_pxyEmitSprite(int textured, int blended);
void x3_pxyEmitColor(int red, int green, int blue, int alpha);
void x3_pxyEmitFilter(int linear);
void x3_pxyEmitPictureTexture(u32 block, int withAlpha);
void x3_pxyEmitBlend(int context, int a, int b, int c, int d, int fix);
void x3_pxyEmitTextureValue(u64 value);

/* Functions of src/main/pxy_packet_state.c that other files call. */

void x3_pxyPacketResetRotation(void);
void x3_pxyPacketSetRotationPaused(s32 paused);
void x3_pxyPacketSetAlphaRef(s32 value);
void x3_pxyPacketEnablePending(void);
void x3_pxyPacketDisablePending(void);
void x3_pxyPacketSetModeFlagThree(s32 enabled);
void x3_pxyPacketSetModeFlagFour(s32 enabled);
void x3_pxyPacketSetUploadVector(const Vector4 *colorScale);
/* Advances the break-up rotation unless paused and stores the textures-off flag (flag is the draw flag 0x40). */
void x3_pxyPacketStepRotation(s32 flag);
void x3_pxyPacketSetTexturesOnFlag(s32 testedValue);
void x3_pxyPacketCacheCamera(s32 cameraIndex);
/* Marks the second pass (the translucent pass) with 1. */
void x3_pxyPacketSetSecondPass(s32 value);
s32 x3_pxyPacketGetSecondPass(void);
void x3_nmlPacketClrTextureCache(void);
void x3_nmlPacketClrMatrixCache(void);
void x3_nmlPacketClrModelCache(void);
void x3_nmlPacketClrAll(void);
void x3_xglPacketModeReset(void);
void x3_xglPacketInitVuStateArg(int value);
void x3_xglPacketInitVuState(void);
void x3_pxyPacketUploadModelState(s32 mode, PxyPacket *packet);
void x3_pxyPacketUploadMatrices(void);
void x3_pxyPacketUploadPartStyle(void);
void x3_pxyUploadPartStateDefault(void);
void x3_pxyPacketUploadFlagsAndFade(s32 flags);
void x3_pxyPacketUploadFlagsWithStrength(s32 flags, u8 value);
/* Uploads the vertex program's templates: the untextured set when alternate is nonzero. */
void x3_pxyPacketUploadGifTemplates(s32 alternate);
void x3_pxyPacketEnterPlainMode(void);
void x3_pxyPacketSelectMode(PxyPacket *packet);
void x3_pxyPacketUploadBoneMatrices(void);
void x3_pxyPacketUploadTextureFog(void);
void x3_nmlPacketAddGsFlush(void);
void x3_nmlPacketAddGsFlushWide(void);
void x3_pxyPacketQueueDefaultDrawState(void);
void x3_pxyPacketQueueCameraScissor(void);
void x3_pxyPacketQueueFullScissor(void);
void x3_pxyDrawPartData(void);
void x3_xglPacketAddVifFlushIrq(void);
void x3_pxyPacketQueueFrameClear(u32 frameBase, u32 flags);
/* A pass that draws into the work page lies between these two: the water's reflection picture (glow 0) or the
 * glowing parts (glow 1). */
void x3_pxyWorkPassOpen(int glow);
void x3_pxyWorkPassClose(void);
/* Draws the parts of the open scene view, so that a 2D draw over the picture comes after them. */
void x3_pxyViewClose(void);
void x3_pxyPacketQueueAlphaMsbSprite(void);
/* The soft outline around the batch just drawn with its mask set (renderStatus 0x80000). */
void x3_pxyDrawSoftOutline(void);
void x3_pxyPacketQueueShadowFade(u32 frameBase, PxyPacket *packet);
/* The render services' own shadows: the models of an actor's pack cast in this frame. the shadow pass of the
 * casters around the draw of their batches, and the marks cleared. */
void x3_pxyMarkShadowCaster(const void *modelPack);
int x3_pxyShadowCastersBegin(const XglLightSet *light, int fieldRise);
void x3_pxyShadowCastersEnd(void);
void x3_pxyShadowCastersClear(void);
void x3_pxyDrawCircleShadowQuad(PxyPacket *packet);
void x3_nmlPacketSendCircleTexture(const void *indices, void *palette);
void x3_nmlPacketSendScreenSampleState(void);
void x3_pxySetBlackFogFlag(int flag);
/* The library's frame memory: the copies of the packets and the tables built per model live until the frame ends. */
void *x3_xglPacketCopy16(const void *data, unsigned int quadwordCount);
void *x3_xglPacketReserve(int quadwordCount);
int x3_xglPacketRoundUpToPowerOfTwo(int size);
int x3_xglPacketCeilLogTwo(int size);
int x3_xglPsmBufferWidthEven(int size, int psm);
int x3_xglPsmBufferWidth(int size, int psm);
void x3_nmlPacketGsInit(void);
void x3_pxyPacketResetCount(void);
s32 x3_pxyPacketGetCount(void);
float x3_xglPacketUsedPercentBySize(void);
float x3_xglPacketUsedPercentByCursor(void);

#endif /* INCLUDE_MAIN_PXY_PACKET_STATE_H */
