#include "common.h"
#include "shared.h"
#include "main/nml_model_set.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "main/pxyProfile.h"

typedef int s32;

typedef signed char s8;

/* Row-major 4x4 float matrix. */
/* A vector kept as a plain float[4] (like sceVu0FVECTOR); its w is element 3. Vector4 here changes the
 * address arithmetic of the w stores, so the casts to Vector4 * at the calls stay. */
void x3_xglMatrixUnit(Matrix4 destination);
struct PxyDrawPartRange;
union Matrix;
struct PxyShadow;
struct PxyHideMask;
void *nmlPacketSetAttributeData16N(void *matrices, int count);
void x3_nmlModelDirectSend(int key, void *packetData, int qwc);
void x3_pxyAbortModel(void);
struct PxyModelHeader;

/* pxySetClipPlaneWithAngle fills it (at most two entries, five quadwords allocated). It is the PxyClipPlanes of a
 * packet with float-array rows: indexing a row as v[i] folds the field offset into the address the way the original
 * does, a vector member does not (pxyClipPlanes, the table under construction, is the only user). */
/* A plane or angle row as pxySetBreakup reads it: words 0..2 are compared as integers. */
typedef union PxyRowBits {
    Vector4Elements row;
    u32 rowWords[4];
} PxyRowBits;

typedef struct PxyPlaneTable {
    PxyRowBits plane[2]; /* +0x00: plane normal and distance */
    PxyRowBits angle[2]; /* +0x20: rotX, rotY, then the next rotX, rotY */
} PxyPlaneTable;

#define PXY_SLOT_COUNT 4 /* ring of recently drawn packets */

typedef struct PxyDrawSlot {
    struct PxyDrawPacket *packet;
    int batch;
    int translucentBatch;
    int unk0C;
} PxyDrawSlot;

typedef union PxyBestRecord {
    struct {
        float best;    /* +0x00 */
        int bestIndex; /* +0x04 */
        int bestCount; /* +0x08 */
        int unk0C;     /* +0x0c: not read here */
    };
    int rawWords[4];
    u64 doublewords[2]; /* the records are doubleword aligned */
} PxyBestRecord;

typedef struct PxyBatch {
    s16 firstDrawEntry; /* +0x00: first entry in pxyDrawEntryTable */
    s16 drawEntryCount;
    float depth;
    u32 batchFlags;
    struct PxyDrawPacket *packet; /* +0x0c */
    s16 unk10;
    s16 nextBatch;                /* +0x12: index of the next batch, < 0 at the end */
    struct PxyBatch *translucent; /* +0x14 */
    u8 unk18[8];
} PxyBatch;

typedef struct PxyBatchTableTail {
    int unk2000;
    int unk2004;
    int count; /* +0x2008 */
    int unk200C;
} PxyBatchTableTail;

typedef struct PxyBatchTable {
    PxyBatch batches[256];
    PxyBatchTableTail tail; /* +0x2000 */
} PxyBatchTable;

/* One 16-byte record of the pxy entry table pxyEntryQueue. */
typedef struct PxyPacketRequest {
    void *packetData;             /* +0x00: the packet data, copied to the attribute buffer when the key is even */
    unsigned short quadwordCount; /* +0x04: low half of the second argument */
    unsigned char groupBit;       /* +0x06: bit index into pxyEntryGroupMask */
    unsigned char sendFlag;       /* +0x07 */
    int sendState;                /* +0x08 */
    unsigned char row;            /* +0x0C: key / 12 */
    unsigned char unmodeled_0d[3];
} PxyPacketRequest;

/* The entry queue fills the block up to flagSearchHeaders (+0x10880). */
#define PXY_ENTRY_QUEUE_SIZE 3035
/* The original stops queueing at this count, beyond the end of the queue it reserves (the X2 bound as well). */
#define PXY_ENTRY_QUEUE_LIMIT 3048
/* A direct send key: bit 0 keeps the data in place (else it is copied to the packet buffer), key % 12 / 2 is the
 * entry group and key / 12 the row. */
#define PXY_DIRECT_BY_REFERENCE 1 /* key bit 0: the data stays in place (it is not copied to the packet buffer) */
/* Row of the send key (key / 12) whose entries go to pxyPacketQueueAdPair. */
#define PXY_SEND_ROW_AD_PAIRS 1
#define PXY_BEST_INDEX 1 /* rawWords[]: index of the highest branch */

#define PXY_SEND_KEY_ROW 12
/* Entries of this row go to pxyPacketQueueAdPair instead of being referenced. */

typedef struct PxyModelRenderState {
    XglLightSet light;
    float lightSlotTable[24][4];  /* +0x180 (X2 pxyLightSlotTable) */
    u32 renderStatus;             /* +0x300: nmlRenderStatus, the flag word of the model code */
    int activeCameraIndex;        /* +0x304: studio of the camera the model is entered for */
    int shadowMode;               /* +0x308: pxyShadowMode */
    PxyHideMask *hideMask;        /* +0x30c: one bit per part matrix */
    u8 *secondPartMask;           /* +0x310: per part matrix, zero hides the part */
    PxyModelHeader *modelHeader;  /* +0x314: pxyCurrentHeader */
    PxyDrawPartRange *partRanges; /* +0x318: [0] opaque, [1] translucent */
    void *headerTable58;          /* +0x31c */
    void *headerTable6C;          /* +0x320 */
    PxyPart *parts;               /* +0x324 */
    Matrix *defaultPartMatrices;  /* +0x328 */
    Matrix *defaultJointMatrices; /* +0x32c */
    Matrix *jointMatrices;        /* +0x330 */
    void *headerTable64;          /* +0x334 */
    u8 *partVisibilityFlags;      /* +0x338: one byte per part, bit 0x80 visible */
    u8 *secondPartFlags;          /* +0x33c: per part, the secondPartMask byte of its matrix */
    TxyBlock *txyBlock;           /* +0x340 */
    void *headerTable3C;          /* +0x344 */
    PxyModelHeader *parentHeader; /* +0x348 */
    float reflTransparency;       /* +0x34c */
    float transparency;           /* +0x350 */
    float mainAlpha;      /* +0x354: the main alpha of the model (set with transparency by nmlModelSetTransparency) */
    void *headerTable74;  /* +0x358 */
    void *headerTable78;  /* +0x35c */
    float shadowAlpha;    /* +0x360 */
    Matrix *partMatrices; /* +0x364 */
    float trackCallerA;   /* +0x368 */
    float trackCallerB;   /* +0x36c */
    void *geometryFogFactors;  /* +0x370 */
    XglLightSet *currentLight; /* +0x374 */
    u8 unk378[8];
    long long alphaRegValue;      /* +0x380 */
    long long alphaRegAddress;    /* +0x388 */
    PxyShadow *currentShadow;     /* +0x390 */
    int renderLevel;              /* +0x394: pxyRenderLevel */
    float modelScaleMax;          /* +0x398 */
    float animTime;               /* +0x39c */
    int clipEnabled;              /* +0x3a0 */
    float shadowPlaneHeight;      /* +0x3a4 */
    float (*shadowMatrix)[4];     /* +0x3a8: pxyShadowMatrix, the rows of a 4x4 matrix */
    int frameMask;                /* +0x3ac */
    Matrix *motionGlobalMatrices; /* +0x3b0 */
    s16 clipPlaneCount;           /* +0x3b4 */
    u16 breakupMode;              /* +0x3b6 */
    PxyPlaneTable *clipPlanes;    /* +0x3b8 */
    Matrix *globalMatrices;       /* +0x3bc: pxyGlobalMatrices, one 0x40-byte matrix per joint */
    float breakupProgress;        /* +0x3c0 */
    u32 *breakupMask;             /* +0x3c4 */
    float breakupScale;           /* +0x3c8 */
    float breakupPush;            /* +0x3cc */
    float shadowHeightLower;      /* +0x3d0 */
    int secondPartBitMask;        /* +0x3d4 */
    float shadowHeightUpper;      /* +0x3d8 */
    float fadeMetric;             /* +0x3dc: pxyCalcFadeMetric of the model */
    u8 *receiverPartList;         /* +0x3e0 */
    int stateFlags3E4;            /* +0x3e4: bit 0x8 is set by pxyStateSetFlag3E4Bit3 */
    float fadeAlpha;              /* +0x3e8 */
    u8 unk3EC[4];
    Matrix drawMatrix;        /* +0x3f0: nmlModelDrawMatrix */
    Matrix drawInverseMatrix; /* +0x430 */
    Vector4 modelScale;       /* +0x470 */
    u32 cameraVisible[4];     /* +0x480: per camera, nonzero when the model is visible */
    int cameraFog[4];         /* +0x490: per camera, the fog factor << 4 (0xA00 under white fog) */
    PxyVector fogColor;       /* +0x4a0 */
    AlignedVector4 fogParams; /* +0x4b0 */
    Vector4 modelPosition;    /* +0x4c0 */
    int preDrawHook;          /* +0x4d0 */
    u8 unk4D4[0x4E0 - 0x4D4];
    int postDrawHook; /* +0x4e0 */
    u8 unk4E4[0x4F0 - 0x4E4];
    float trackValues[7][4];       /* +0x4f0 */
    PxyBestRecord bestRecords[13]; /* +0x560: the rest of the 20-quadword track area sent to VU1 0x370 (trackValues is
                                      its start); not accessed here */
    PxyBestRecord trackBestRecords[4]; /* +0x630: written by pxyUpdateHeaderTracks for the header flag 0x10 entries */
    int overlayBatchCount;             /* +0x670: batches of pxyState.overlayBatches */
    int shadowBatchCount;              /* +0x674 (X2 pxyShadowBatchCount) */
    int separateBatchCount;            /* +0x678 (X2 pxySeparateBatchCount) */
    int extraBatchCount;               /* +0x67c (X2 pxyExtraBatchCount) */
    int slotWriteIndex;                /* +0x680: next slot of the ring */
    PxyBatch *firstBatch;              /* +0x684: head of the sorted batch list, linked by nextBatch */
    float sortOffset;                  /* +0x688: nmlModelSortOffset */
    int batchedModelCount;             /* +0x68c */
    int unk690;
    int paused; /* +0x694: pause flag of the animation clocks and the water update; also stops the break-up rotation */
    u32 drawFlags;           /* +0x698: the pxy flag word, bit 0x1000 is set by pxyForceCameraVisibleSet */
    int drawCallbackCount;   /* +0x69c: counted up by pxyRegisterDrawCallback */
    int alphaCorrectionFlag; /* +0x6a0: FBA_1 value of the parts without part flag 0x40 */
    int drawCallback;        /* +0x6a4 */
    int hideRequested;    /* +0x6a8: set by pxyHideModel: the model is hidden (status 0x10) unless frameMask is set */
    int shadowCasterMode; /* +0x6ac: 1 draws the opaque pass only */
    int camera;           /* +0x6b0: camera being drawn */
    int drawPass;         /* +0x6b4: 0 opaque, 1 translucent; selects batchTables */
    XglCamera *activeCamera;            /* +0x6b8: camera of the studio being drawn */
    u32 entryGroupMask;                 /* +0x6bc: one bit per entry group */
    int entryCount;                     /* +0x6c0 */
    int frameCopyRequest;               /* +0x6c4: set by pxyStatFrameCopyRequestSet, cleared by nmlModelConstruct */
    int flushSubmitCount;               /* +0x6c8: packets submitted by the last flush */
    float packetFillPercent;            /* +0x6cc */
    float packetBufferPercent;          /* +0x6d0 */
    int flushDoneFlag;                  /* +0x6d4: set once the frame's flush ran; the direct sends are dropped */
    int opaqueEntryCursor;              /* +0x6d8 */
    int translucentEntryCursor;         /* +0x6dc */
    float opaqueEntryUsagePercent;      /* +0x6e0 */
    float translucentEntryUsagePercent; /* +0x6e4 */
    float shadowScale;                  /* +0x6e8 */
    int modelHiddenFlag;                /* +0x6ec: set when the model is hidden */
    PxyBatch *lastBatch;                /* +0x6f0 (X2 pxyLastBatch) */
    int unk6F4;
    u8 unk6F8[8];
    void (*drawCallbacks[16])(int); /* +0x700: registered by pxyRegisterDrawCallback */
    DoublewordVector4 boundSphere;  /* +0x740: pxyBoundSphere, centre and radius */
    PxyVector globalFogColor;       /* +0x750 */
    AlignedVector4 globalFogParams; /* +0x760 */
    PxyBatch *overlayBatches[32];   /* +0x770: drawn before and after the sorted batches */
    PxyBatch *shadowBatches[32];    /* +0x7f0: batches of the shadow casters */
    u8 unk870[0x8F0 - 0x870];
    PxyBatch *separateBatches[32]; /* +0x8f0: batches drawn apart from the sorted list (batch flag 0x100000) */
    u8 unk970[0xA70 - 0x970];
    PxyBatchTable batchTables[2];                      /* +0xa70: one per draw pass */
    PxyDrawSlot slots[PXY_SLOT_COUNT];                 /* +0x4a90 */
    PxyPacketRequest entryQueue[PXY_ENTRY_QUEUE_SIZE]; /* +0x4ad0 */
    int flagSearchHeaders[256]; /* +0x10880: headers of the flags-0x10 search, count at +0x5c0; bound from the object
                                   extent up to pxyDrawEntryTable at 0x97A980 */
    u8 unk10C80[0x10D50 - 0x10C80];
    PxyDrawEntry drawEntryTable[6656]; /* +0x10d50: opaque entries below 4096, translucent from 4096 */
    u8 resetWork[0x30];                /* +0x1dd50 */
} PxyModelRenderState;

void x3_pxyResetGlobals(void);
extern PxyModelRenderState x3_gPxyModelRenderStateStorage;
extern int x3_pxyCameraEnabled[4];

/* The 16-byte tail of a batch table as the reset addresses it. As in X2's PxyBatchTableTail the record is doubleword
 * aligned: with a word-aligned record GCC folds the field offset into the loop pointer, the original keeps it as the
 * store offset. */
typedef union PxyBatchTableTailRecord {
    struct {
        int unk2000;
        int unk2004;
        int count; /* +0x2008 */
        int unk200C;
    };
    u64 doublewords[2];
} PxyBatchTableTailRecord;

/* The state as 16-byte records: batch table i ends at record i * 513 + 0x2A7. */
typedef struct PxyStateRecords {
    PxyBatchTableTailRecord records[1];
} PxyStateRecords;

#define PXY_BATCH_TABLE_TAIL(i) (((PxyStateRecords *)&x3_gPxyModelRenderStateStorage)->records[(i) * 513 + 0x2A7])

/* Empties both batch tables and the batch list words (X2 pxyResetBatchTables). */
void x3_pxyResetBatchTables(void) {
    int i;

    for (i = 0; i < 2; i++) {
        PXY_BATCH_TABLE_TAIL(i).count = 0;
        PXY_BATCH_TABLE_TAIL(i).unk2000 = 0;
        PXY_BATCH_TABLE_TAIL(i).unk2004 = 0;
        memset(x3_gPxyModelRenderStateStorage.batchTables[i].batches, 0,
               sizeof(x3_gPxyModelRenderStateStorage.batchTables[i].batches));
    }
    x3_gPxyModelRenderStateStorage.separateBatchCount = 0;
    x3_gPxyModelRenderStateStorage.overlayBatchCount = 0;
    x3_gPxyModelRenderStateStorage.shadowBatchCount = 0;
    x3_gPxyModelRenderStateStorage.firstBatch = 0;
    x3_gPxyModelRenderStateStorage.lastBatch = 0;
    x3_gPxyModelRenderStateStorage.extraBatchCount = 0;
}

/* Last step of the module init: resets the batch tables. */
void x3_pxyFinishInit(void) {
    x3_pxyResetBatchTables();
}

/* Zeroes the write index and the first word of each of the four packet slots (16 bytes apart). */
void x3_pxyClearPacketSlots(void) {
    s32 packetSlotNumber;
    s32 *slotPacket;

    x3_gPxyModelRenderStateStorage.slotWriteIndex = 0;
    slotPacket = &((s32 *)&x3_gPxyModelRenderStateStorage)[0x12B0];
    for (packetSlotNumber = 0; packetSlotNumber < 4; packetSlotNumber++) {
        *slotPacket = 0;
        slotPacket -= 4;
    }
}

void x3_pxyClearPacketSlots();

/* Clears the packet slots (pxyClearPacketSlots). */
void x3_pxyInitPacketSlots(void) {
    x3_pxyClearPacketSlots();
}

#define pxyState x3_gPxyModelRenderStateStorage

/* Restores every render-state field to its default: identity matrices, unit scales, cleared pointers. */
void x3_pxyResetGlobals(void) {
    x3_xglMatrixUnit(pxyState.drawMatrix.rows);
    x3_xglMatrixUnit(pxyState.drawInverseMatrix.rows);
    pxyState.renderStatus = 0;
    pxyState.stateFlags3E4 = 0;
    pxyState.shadowMode = 0;
    pxyState.activeCameraIndex = 0;
    pxyState.reflTransparency = 1.0f;
    pxyState.transparency = 1.0f;
    pxyState.mainAlpha = 1.0f;
    pxyState.modelScaleMax = 1.0f;
    pxyState.modelScale.x = 1.0f;
    pxyState.modelScale.y = 1.0f;
    pxyState.modelScale.z = 1.0f;
    pxyState.modelScale.w = 1.0f;
    pxyState.cameraFog[0] = 0xFF0;
    pxyState.cameraFog[1] = 0xFF0;
    pxyState.cameraFog[2] = 0xFF0;
    pxyState.cameraFog[3] = 0xFF0;
    pxyState.trackCallerA = 0;
    pxyState.trackCallerB = 0;
    pxyState.renderLevel = 0;
    pxyState.frameMask = 0;
    pxyState.clipPlaneCount = 0;
    pxyState.shadowHeightUpper = 0.5f;
    pxyState.shadowHeightLower = -1.0f;
    QuadwordZero(&pxyState.modelPosition);
    pxyState.fadeAlpha = 1.0f;
    pxyState.hideMask = 0;
    pxyState.modelHeader = 0;
    pxyState.partRanges = 0;
    pxyState.headerTable58 = 0;
    pxyState.headerTable6C = 0;
    pxyState.parts = 0;
    pxyState.defaultPartMatrices = 0;
    pxyState.defaultJointMatrices = 0;
    pxyState.jointMatrices = 0;
    pxyState.headerTable64 = 0;
    pxyState.partVisibilityFlags = 0;
    pxyState.txyBlock = 0;
    pxyState.headerTable3C = 0;
    pxyState.parentHeader = 0;
    pxyState.headerTable74 = 0;
    pxyState.headerTable78 = 0;
    pxyState.partMatrices = 0;
    pxyState.geometryFogFactors = 0;
    pxyState.currentLight = &pxyState.light;
    pxyState.currentShadow = 0;
    pxyState.clipEnabled = 0;
    pxyState.shadowMatrix = 0;
    pxyState.motionGlobalMatrices = 0;
    pxyState.clipPlanes = 0;
    pxyState.globalMatrices = 0;
    pxyState.secondPartBitMask = 0;
    pxyState.breakupMask = 0;
    pxyState.receiverPartList = 0;
    pxyState.preDrawHook = 0;
    pxyState.postDrawHook = 0;
    pxyState.secondPartMask = 0;
    pxyState.sortOffset = 0;
    pxyState.hideRequested = 0;
    pxyState.shadowScale = 1.0f;
    memset(pxyState.resetWork, 0, sizeof(pxyState.resetWork));
}

/* Resets the render state, then sets the shadow caster mode to 1, the translucent entry cursor to 0x1000 and clears the
 * model counters. */
void x3_pxyInitGlobals(void) {
    PxyModelRenderState *renderBlock;

    x3_pxyResetGlobals();
    renderBlock = &x3_gPxyModelRenderStateStorage;
    renderBlock->shadowCasterMode = 1;
    renderBlock->translucentEntryCursor = 0x1000;
    renderBlock->batchedModelCount = 0;
    renderBlock->unk690 = 0;
    renderBlock->opaqueEntryCursor = 0;
    renderBlock->unk6F4 = 0;
}

void x3_pxyInitGlobals();

/* Initialises the model counters through pxyInitGlobals. */
void x3_pxyInitModelCounters(void) {
    x3_pxyInitGlobals();
}

/* The global colour scale pxySetColorScale sets (X2 pxyGlobalColor). */
extern Vector4 x3_pxyGlobalColor;

/* X2 pxyClearEntryTable. */
void x3_pxyClearEntryTable(void) {
    int i;

    x3_pxyGlobalColor.x = 1.0f;
    x3_pxyGlobalColor.y = 1.0f;
    x3_pxyGlobalColor.z = 1.0f;
    x3_pxyGlobalColor.w = 1.0f;
    x3_gPxyModelRenderStateStorage.entryCount = 0;
    x3_gPxyModelRenderStateStorage.entryGroupMask = 0;
    x3_gPxyModelRenderStateStorage.paused = 0;
    for (i = 0; i < 16; i++) {
        x3_gPxyModelRenderStateStorage.drawCallbacks[i] = 0;
    }
    x3_gPxyModelRenderStateStorage.drawCallbackCount = 0;
    x3_gPxyModelRenderStateStorage.drawFlags = 0;
    x3_gPxyModelRenderStateStorage.drawCallback = 0;
}

void x3_xglLightSetDefaults(void *block);

/* X2 pxyInitTables: camera 0 on, the default light at the start of the block, the light slot table cleared with
 * unit x in its first seven rows, the usage percentages cleared, then the entry table. */
void x3_pxyInitTables(void) {
    x3_pxyCameraEnabled[0] = 1;
    x3_pxyCameraEnabled[1] = 0;
    x3_pxyCameraEnabled[2] = 0;
    x3_pxyCameraEnabled[3] = 0;
    x3_xglLightSetDefaults(&x3_gPxyModelRenderStateStorage);
    memset(x3_gPxyModelRenderStateStorage.lightSlotTable, 0, sizeof(x3_gPxyModelRenderStateStorage.lightSlotTable));
    x3_gPxyModelRenderStateStorage.lightSlotTable[0][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[1][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[2][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[3][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[4][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[5][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.lightSlotTable[6][0] = 1.0f;
    x3_gPxyModelRenderStateStorage.opaqueEntryUsagePercent = 0;
    x3_gPxyModelRenderStateStorage.translucentEntryUsagePercent = 0;
    x3_pxyClearEntryTable();
}

extern int x3_gPxyFadeRampIndexTable[];
extern int x3_gPxyFadeRampTable[];

/* Fills the fade ramp (through the index table) with 32 steps: the first is 0x80000000, then 128 minus the
 * accumulated fade level in the top byte, and 0 once the level reaches 129. */
void x3_pxyBuildFadeRamp(float spread) {
    int *ramp;
    int i;
    float fadeLevel;
    float fadeStep;

    ramp = x3_gPxyFadeRampTable;
    fadeLevel = 0.0f;
    fadeStep = spread;
    ramp[x3_gPxyFadeRampIndexTable[0]] = 0x80000000;
    for (i = 1; i < 32; i++) {
        if ((int)fadeLevel < 129) {
            ramp[x3_gPxyFadeRampIndexTable[i]] = (128 - (int)fadeLevel) << 24;
        } else {
            ramp[x3_gPxyFadeRampIndexTable[i]] = 0;
        }
        fadeLevel = fadeLevel + fadeStep;
        fadeStep = fadeStep + (spread * 0.2f + 0.0f);
    }
}

/* The upload header of a circle shadow packet: four VIF codes (the last one DIRECT) and the GIF tag of the
 * image transfer. */
typedef struct PxyUploadHeader {
    unsigned int vifCode[4];
    unsigned int gifTag[4];
} PxyUploadHeader;

/* The circle shadow texture: its upload header and 64x64 PSMT8 levels, a filled disc that fades out to the edge. */
typedef struct PxyCircleShadowTexture {
    PxyUploadHeader header;
    unsigned char level[64][64];
} PxyCircleShadowTexture;

extern PxyCircleShadowTexture x3_pxyCircleShadowTexture;
/* The palette upload header of the circle shadow; the colours are pxyBuildFadeRamp's table right after it. */
extern PxyUploadHeader x3_pxyCircleShadowClut;
/* Set once CONSTRUCT_CIRCLR_SHADOW has built the circle shadow texture and its palette. */
extern int x3_pxyShadowTexturesReady;

/* Radius (in texels) of the circle shadow and its fade width. */
#define PXY_CIRCLE_SHADOW_RADIUS 32.0f
#define PXY_CIRCLE_SHADOW_FADE 31.0f
/* The darkest level of the shadow texture. */
/* The fade ramp spread of the shadow palette. */
#define PXY_CIRCLE_SHADOW_RAMP_SPREAD 0.3f

/* Builds the 64x64 circle shadow levels once (full inside radius 1, fading to 0 at
 * radius 32), the upload headers of the texture and palette, and the palette's fade ramp. */
void x3_CONSTRUCT_CIRCLR_SHADOW(void) {
    int row;
    float maxLevel;
    int column;
    PxyUploadHeader *packet;

    maxLevel = PXY_CIRCLE_SHADOW_FADE;
    if (x3_pxyShadowTexturesReady != 0) {
        return;
    }
    for (row = 0; row < 64; row++) {
        for (column = 0; column < 64; column++) {
            float x;
            float y;
            float radius;

            x = (float)column - PXY_CIRCLE_SHADOW_RADIUS;
            y = (float)row - PXY_CIRCLE_SHADOW_RADIUS;
            radius = __builtin_sqrtf(x * x + y * y);
            if (radius <= 1.0f) {
                radius = 0.0f;
            } else if (PXY_CIRCLE_SHADOW_RADIUS < radius) {
                radius = 1.0f;
            } else {
                radius = (radius - 1.0f) / PXY_CIRCLE_SHADOW_FADE;
            }
            radius = (1.0f - radius) * maxLevel;
            x3_pxyCircleShadowTexture.level[row][column] = (unsigned int)radius;
        }
    }
    packet = &x3_pxyCircleShadowClut;
    packet->vifCode[0] = 0;
    packet->vifCode[1] = 0;
    packet->vifCode[2] = 0;
    packet->vifCode[3] = 0x50000041;
    packet->gifTag[0] = 0x8040;
    packet->gifTag[1] = 0x08000000;
    packet->gifTag[2] = 0;
    packet->gifTag[3] = 0;
    packet = &x3_pxyCircleShadowTexture.header;
    packet->vifCode[0] = 0;
    packet->vifCode[1] = 0;
    packet->vifCode[2] = 0;
    packet->vifCode[3] = 0x50000101;
    packet->gifTag[0] = 0x8100;
    packet->gifTag[1] = 0x08000000;
    packet->gifTag[2] = 0;
    packet->gifTag[3] = 0;
    x3_pxyBuildFadeRamp(PXY_CIRCLE_SHADOW_RAMP_SPREAD);
    x3_pxyShadowTexturesReady = 1;
}

extern s32 x3_gPxyLightDirtyFlag;

/* Marks the light set dirty. */
void x3_pxyStateSetLightDirty(void) {
    x3_gPxyLightDirtyFlag = 1;
}

extern s32 x3_gPxyDirtyFlag;

/* Marks the render state dirty. */
void x3_pxyStateSetDirty(void) {
    x3_gPxyDirtyFlag = 1;
}

/* Episode I calls this nmlModelSetTexProreal. */
#define PXY_TEX_PROREAL 0x1

/* Sets the PROREAL texture flag (bit 0) in stateFlags3E4 and returns the new flags. */
int x3_nmlModelSetTexProreal(void) {
    int stateFlags = x3_gPxyModelRenderStateStorage.stateFlags3E4 | PXY_TEX_PROREAL;

    x3_gPxyModelRenderStateStorage.stateFlags3E4 = stateFlags;
    return stateFlags;
}

/* Stores the part index list of the shadow receivers (up to 16 part indices ended by 0xFF). */
void x3_pxySetReceiverPartList(u8 *colourIndexSource) {
    x3_gPxyModelRenderStateStorage.receiverPartList = colourIndexSource;
}

/* Sets render status bit 0x400. */
void x3_pxyRenderStatusSetBit10(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x400;
}

/* Copies a 0x180-byte light set over the start of the render state. */
void x3_pxyModelRenderStateLoadLight(const void *lightSet) {
    __builtin_memcpy(&x3_gPxyModelRenderStateStorage, lightSet, 0x180);
}

/* Returns the address of the render state block. */
PxyModelRenderState *x3_pxyModelRenderStateGet(void) {
    return &x3_gPxyModelRenderStateStorage;
}

/* Loads the default light set into the render state. */
void x3_pxyModelRenderStateInitLight(void) {
    x3_xglLightSetDefaults(&x3_gPxyModelRenderStateStorage);
}

void x3_cfeDirectionFromAngles(float *direction, const float *angles);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackSave(Matrix4 matrix);
extern const AlignedVector4 x3_cfeForwardVector;

const AlignedVector4 x3_cfeForwardVector = {0.0f, 0.0f, 1.0f, 1.0f};

/* Stores the shadow caster mode (the sync mode). */
void x3_pxySetSyncMode(s32 syncMode) {
    x3_gPxyModelRenderStateStorage.shadowCasterMode = syncMode;
}

/* The vector cfeForwardVector rotated by angles[0] about X and angles[1] about Y. */
void x3_cfeDirectionFromAngles(float *direction, const float *angles) {
    Matrix4 matrix;
    AlignedVector4 vector = x3_cfeForwardVector;

    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotX(angles[0]);
    x3_xglMatrixStackRotY(angles[1]);
    x3_xglMatrixStackSave(matrix);
    x3_xglVectorMulMat(&vector, matrix, &vector);
    QuadwordCopy(direction, &vector);
}


/* Index of the first geometry geometryEntry (112 bytes each) of a "pxy" pack whose name matches partName; -1 when none
 * does. */
/* A "pxy" pack as cfeModelFindPart reads it: the first doubleword holds the "pxy" magic in its low three bytes. */
typedef union PxyPackView {
    u64 signature;
    PxyModelHeader header;
} PxyPackView;

/* Index of the first geometry of a "pxy" pack whose name is partName; -1 when none does (layout above). */
int x3_cfeModelFindPart(PxyPackView *pack, const char *partName) {
    unsigned char *geometryEntry;
    int i;

    if (partName != 0 && pack != 0 && (pack->signature & 0xFFFFFF) == 0x797870) {
        geometryEntry = (unsigned char *)pack + pack->header.geometryOffset;
        for (i = 0; i < pack->header.geometryCount; i++) {
            if (strcmp(geometryEntry, partName) == 0) {
                return i;
            }
            geometryEntry += 112;
        }
    }
    return -1;
}

/* The address of geometry entry `index` (112 bytes each) of a "pxy" pack, 0 when the pack is not one or the
 * index is out of range (X2 pxyGetEntry). */
unsigned char *x3_pxyGetEntry(PxyPackView *pack, int entryIndex) {
    unsigned char *geometryEntry;

    if (pack != 0 && (pack->signature & 0xFFFFFF) == 0x797870) {
        geometryEntry = (unsigned char *)pack + pack->header.geometryOffset;
        if (pack->header.geometryCount > entryIndex) {
            return geometryEntry + entryIndex * 112;
        }
    }
    return 0;
}

/* Stores the two caller values of the animated tracks (track records of value mode 1 read them: kind 0 the first, kind
 * 1 the second, e.g. an actor focus point). Nothing to do with shadows. */
void x3_pxySetTrackCallerValues(f32 offsetX, f32 offsetY) {
    x3_gPxyModelRenderStateStorage.trackCallerA = offsetX;
    x3_gPxyModelRenderStateStorage.trackCallerB = offsetY;
}

/* Sets draw flag 0x2 (texture copy pass). */
void x3_pxyRequestTextureCopyPass(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x2;
}

/* Sets draw flag 0x8. */
void x3_pxyEnableFlag8(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x8;
}

/* Sets draw flag 0x800000. */
void x3_pxyEnableFlag800000(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x800000;
}

/* Sets draw flag 0x2000 (overlay alpha mask mode). */
void x3_pxySetOverlayAlphaMaskMode(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x2000;
}

/* Sets draw flag 0x200 (the glow pass into the work buffer draws nothing). */
void x3_pxySkipGlowDraw(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x200;
}

/* Sets draw flag 0x4000 (frame clear only). */
void x3_pxyRequestFrameClearOnly(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x4000;
}

/* Sets draw flag 0x20000 (shadow upload). */
void x3_pxySetShadowUploadFlag(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x20000;
}

/* Marks the model hidden (hideRequested = 1; pxyCalcCameraVisibility sets status 0x10 unless frameMask is set) and sets
 * render status bit 0x2. The animation is not frozen. */
void x3_pxyHideModel(void) {
    x3_gPxyModelRenderStateStorage.hideRequested = 1;
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x2;
}

/* Sets draw flag 0x10 when enabled is nonzero: the field mode. */
void x3_pxySetFieldMode(s32 enabled) {
    if (enabled != 0) {
        x3_gPxyModelRenderStateStorage.drawFlags |= 0x10;
    }
}

/* Sets draw flag 0x80000. */
void x3_pxyEnableFlag80000(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x80000;
}

/* Sets draw flag 0x40000: no height clip planes on the shadow receivers in field mode. */
void x3_pxySetReceiverHeightPlanesOff(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x40000;
}

/* Sets draw flag 0x40 (skip the texture upload). */
void x3_pxySkipTextureUpload(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x40;
}

/* Sets draw flag 0x80 (black fog). */
void x3_pxySetBlackFog(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x80;
}

/* Sets state flag 0x4 in stateFlags3E4. */
void x3_pxySetStateFlag4(void) {
    x3_gPxyModelRenderStateStorage.stateFlags3E4 |= 0x4;
}

/* Sets render status bit 0x800. */
void x3_pxyEnableRenderFlag800(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x800;
}

/* Sets render status bit 0x20000 and draw flag 0x8000. */
void x3_pxyEnableRenderFlag20000(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x20000;
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x8000;
}

/* Stores the value in clipEnabled (nothing reads it). */
void x3_pxySetClipEnabled(s32 storedValue) {
    x3_gPxyModelRenderStateStorage.clipEnabled = storedValue;
}

/* Stores the animation time and sets render status bit 0x100. */
void x3_pxySetAnimTime(float time) {
    x3_gPxyModelRenderStateStorage.animTime = time;
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x100;
}

/* Sets render status bit 0x40000 and draw flag 0x100000. */
void x3_pxyEnableRenderFlag40000(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x40000;
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x100000;
}

/* Sets render status bit 0x10000. */
void x3_pxyEnableRenderFlag10000(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x10000;
}

/* Sets paused to 1 (the animation clocks and the break-up rotation stop). */
void x3_pxySetPaused(void) {
    x3_gPxyModelRenderStateStorage.paused = 1;
}

/* Latches valueToLatch as the pre-draw hook of the packet (+0x1D0), unless one is already set. */
void x3_pxyLatchValueA(s32 valueToLatch) {
    if (x3_gPxyModelRenderStateStorage.preDrawHook == 0) {
        x3_gPxyModelRenderStateStorage.preDrawHook = valueToLatch;
    }
}

/* Latches valueToLatch as the post-draw hook of the packet (+0x1E0), unless one is already set. */
void x3_pxyLatchValueB(s32 valueToLatch) {
    if (x3_gPxyModelRenderStateStorage.postDrawHook == 0) {
        x3_gPxyModelRenderStateStorage.postDrawHook = valueToLatch;
    }
}

/* The draw callback slots of the render state (drawCallbacks). */
#define PXY_DRAW_CALLBACK_SLOTS 16

/* Registers a draw callback in the first free slot unless it is registered already; nothing happens when
 * all slots hold other callbacks. */
void x3_pxyRegisterDrawCallback(void (*callback)(int)) {
    int i;

    i = 0;
    if (x3_gPxyModelRenderStateStorage.drawCallbacks[i] == 0) {
        x3_gPxyModelRenderStateStorage.drawCallbacks[i] = callback;
        x3_gPxyModelRenderStateStorage.drawCallbackCount++;
        return;
    }
    /* kept: the backward goto; as a do-while or for loop the index becomes a running pointer, the original
     * recomputes the slot address from i on every pass. */
next:
    if (x3_gPxyModelRenderStateStorage.drawCallbacks[i] == callback) {
        return;
    }
    i++;
    if (i >= PXY_DRAW_CALLBACK_SLOTS) {
        return;
    }
    if (x3_gPxyModelRenderStateStorage.drawCallbacks[i] != 0) {
        goto next;
    }
    x3_gPxyModelRenderStateStorage.drawCallbacks[i] = callback;
    x3_gPxyModelRenderStateStorage.drawCallbackCount++;
}

/* Sets draw flag 0x400000 when enabled is nonzero. */
void x3_pxyEnableFlag400000(s32 enabled) {
    if (enabled != 0) {
        x3_gPxyModelRenderStateStorage.drawFlags |= 0x400000;
    }
}

/* Stores the draw callback selector (drawCallback). */
void x3_pxySetDrawCallback(s32 drawCallback) {
    x3_gPxyModelRenderStateStorage.drawCallback = drawCallback;
}

/* Enables (nonzero) or disables camera slot camera in pxyCameraEnabled. */
void x3_pxySetCameraEnabled(s32 camera, s32 enabled) {
    x3_pxyCameraEnabled[camera] = enabled;
}

/* ORs levelBits into renderLevel. */
void x3_pxyAddRenderLevel(int levelBits) {
    x3_gPxyModelRenderStateStorage.renderLevel |= levelBits;
}

/* Stores the shadow scale, alpha, plane height and mode; does nothing unless alpha is positive.
 * Modes 1, 4 and 5 also set render status bit 0x2. */
void x3_pxySetShadowMode(int shadowMode, float alpha, float planeHeight, float scale) {
    if (alpha <= 0.0f) {
        return;
    }
    x3_gPxyModelRenderStateStorage.shadowScale = scale;
    x3_gPxyModelRenderStateStorage.shadowAlpha = alpha;
    x3_gPxyModelRenderStateStorage.shadowPlaneHeight = planeHeight;
    x3_gPxyModelRenderStateStorage.shadowMode = shadowMode;
    if (shadowMode == 4 || shadowMode == 1 || shadowMode == 5) {
        x3_gPxyModelRenderStateStorage.renderStatus |= 0x2;
    }
}

/* Stores the two shadow height bounds (upper and lower). */
void x3_pxySetPlaneParams(f32 paramX, f32 paramY) {
    x3_gPxyModelRenderStateStorage.shadowHeightUpper = paramX;
    x3_gPxyModelRenderStateStorage.shadowHeightLower = paramY;
}

/* Stores the joint matrices and the global matrices. */
void x3_pxySetJointMatrices(Matrix *joints, Matrix *globalMatrices) {
    x3_gPxyModelRenderStateStorage.jointMatrices = joints;
    x3_gPxyModelRenderStateStorage.globalMatrices = globalMatrices;
}

/* Stores the motion global matrices. */
void x3_pxySetMotionGlobalMatrices(Matrix *motionMatrices) {
    x3_gPxyModelRenderStateStorage.motionGlobalMatrices = motionMatrices;
}

/* Stores the part matrices pointer (partMatrices). */
void x3_nmlModelSetPartMatrices(Matrix *storedValue) {
    x3_gPxyModelRenderStateStorage.partMatrices = storedValue;
}

/* Stores the fog colour and sets render status bit 0x1 (fog). */
void x3_nmlModelSetFogCol(Vector4 *color) {
    x3_gPxyModelRenderStateStorage.fogColor.vector = *color;
    x3_gPxyModelRenderStateStorage.renderStatus |= 1;
}

/* A vector kept as a plain float[4] (like sceVu0FVECTOR); its w is element 3. Vector4 here changes the
 * address arithmetic of the w stores, so the casts to Vector4 * at the calls stay. */
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

/* Fog parameters from the near and far distances and the min and max fog: out.x and out.y are the clamped
 * shade maximum and minimum (0..255), out.z and out.w the fog terms. */
void x3_nmlModelFogPara(Vector4 *fogOut, f32 fogNear, f32 fogFar, f32 fogMin, f32 fogMax) {
    f32 shadeMin;
    f32 shadeMax;

    shadeMin = (1.0f - fogMin) * 255.0f;
    shadeMax = (1.0f - fogMax) * 255.0f;
    if (shadeMax < 0.0f) {
        shadeMax = 0.0f;
    }
    if (255.0f < shadeMax) {
        shadeMax = 255.0f;
    }
    if (shadeMin < 0.0f) {
        shadeMin = 0.0f;
    }
    if (255.0f < shadeMin) {
        shadeMin = 255.0f;
    }
    fogOut->x = shadeMax;
    fogOut->y = shadeMin;
    fogOut->z = (((shadeMax - shadeMin) * (fogFar + fogNear)) / (fogFar - fogNear) + (shadeMax + shadeMin)) * 0.5f;
    fogOut->w = (fogFar * fogNear) * (shadeMin - shadeMax) / (fogFar - fogNear);
}

/* Computes the fog parameters of the render state and sets render status bit 0x1. */
void x3_nmlModelSetFogDist(f32 fogNear, f32 fogFar, f32 fogMin, f32 fogMax) {
    x3_nmlModelFogPara((Vector4 *)&x3_gPxyModelRenderStateStorage.fogParams, fogNear, fogFar, fogMin, fogMax);
    x3_gPxyModelRenderStateStorage.renderStatus |= 1;
}

void x3__CurMatrixSet(Matrix4 *matrix);
void x3__CurRotTransPersFog(Vector4 *projected, const Vector4 *position, const Vector4 *fog);

/* Fog shade of a position for a studio camera: 255 without a camera, otherwise the projected fog term,
 * or the fog minimum when the point lies behind the camera. */
int x3_nmlModelGetFogParaStudio(const Vector4 *position, int studio) {
    int fogShade;
    Vector4 projected;
    XglCamera *camera;
    Vector4 *fogPara;

    fogShade = 255;
    fogPara = (Vector4 *)&x3_gPxyModelRenderStateStorage.fogParams;
    camera = x3_xglStudioSelectGetActiveCamera(studio);
    if (camera != 0) {
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurRotTransPersFog(&projected, position, fogPara);
        fogShade = (u32)projected.w;
        if (projected.z < 0.0f) {
            fogShade = (u32)fogPara->y;
        }
    }
    return fogShade;
}

/* Computes the global fog parameters and sets draw flag 0x20. */
void x3_nmlModelSetFogFarDist(f32 fogNear, f32 fogFar, f32 fogMin, f32 fogMax) {
    x3_nmlModelFogPara((Vector4 *)&x3_gPxyModelRenderStateStorage.globalFogParams, fogNear, fogFar, fogMin, fogMax);
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x20;
}

/* Stores the global fog colour and sets draw flag 0x20. */
void x3_nmlModelSetGlobalFogCol(Vector4 *color) {
    x3_gPxyModelRenderStateStorage.globalFogColor.vector = *color;
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x20;
}

/* Stores the sort offset. */
void x3_nmlModelSetSortOffset(f32 sortOffset) {
    x3_gPxyModelRenderStateStorage.sortOffset = sortOffset;
}

/* Stores the global colour scale (pxyGlobalColor). */
void x3_pxySetColorScale(Vector4 *color) {
    x3_pxyGlobalColor = *color;
}

/* Stores the hide mask pointer (hideMask): one bit per part matrix, a set bit hides the part. */
void x3_nmlModelSetHideMask(void *modelSetCurrent) {
    x3_gPxyModelRenderStateStorage.hideMask = modelSetCurrent;
}

/* Stores the second part bit mask (one bit per part matrix; a pointer kept as an int). */
void x3_nmlModelSetSecondPartBitMask(int secondPartBitMask) {
    x3_gPxyModelRenderStateStorage.secondPartBitMask = secondPartBitMask;
}

/* Stores a txy block as the current texture. A block not aligned to 16 bytes or without the txy magic is
 * rejected. The first time (flag 0x80000000 set) its bytes after the 16-byte header are decremented, if nonzero,
 * and the flag is cleared. */
void x3_nmlModelSetTexture(TxyBlock *texture) {
    u8 *bytes;
    u32 byteIndex;

    if ((u32)texture & 0xF) {
        return;
    }
    if (texture != 0 && texture->magic[0] == 't' && texture->magic[1] == 'x' && texture->magic[2] == 'y') {
        if (texture->flags & 0x80000000) {
            bytes = (u8 *)texture;
            byteIndex = 16;
            while (byteIndex < texture->size) {
                if (bytes[byteIndex] == 1) {
                    bytes[byteIndex] = -1;
                } else if (bytes[byteIndex] != 0) {
                    bytes[byteIndex] = bytes[byteIndex] + 0xFF;
                }
                byteIndex++;
            }
            texture->flags &= 0x7FFFFFFF;
        }
        x3_gPxyModelRenderStateStorage.txyBlock = texture;
    }
}

/* Stores the model position. */
void x3_pxySetModelPosition(Vector4 *modelPosition) {
    x3_gPxyModelRenderStateStorage.modelPosition = *modelPosition;
}

/* Stores the parent model header (parentHeader). */
void x3_pxySetParentModel(PxyModelHeader *light) {
    x3_gPxyModelRenderStateStorage.parentHeader = light;
}

/* Copies the 4x4 matrix into the draw matrix rows. */
void x3_nmlModelSetDrawMatrix(Matrix4 matrix) {
    QuadwordCopyMatrix(x3_gPxyModelRenderStateStorage.drawMatrix.rows, matrix);
}

/* X2 nmlModelSetScale: keeps the scale and its largest component. */
void x3_nmlModelSetScale(const Vector4 *scale) {
    x3_gPxyModelRenderStateStorage.modelScale = *scale;
    x3_gPxyModelRenderStateStorage.modelScaleMax = scale->x;
    if (x3_gPxyModelRenderStateStorage.modelScaleMax < scale->y) {
        x3_gPxyModelRenderStateStorage.modelScaleMax = scale->y;
    }
    if (x3_gPxyModelRenderStateStorage.modelScaleMax < scale->z) {
        x3_gPxyModelRenderStateStorage.modelScaleMax = scale->z;
    }
}

/* Sets render status bit 0x8 when zwrite is nonzero. */
void x3_nmlModelSetZwrite(int zwrite) {
    if (zwrite != 0) {
        x3_gPxyModelRenderStateStorage.renderStatus |= 8;
    }
}

/* Clamps transparency to 0..1 and stores it as the transparency and the main alpha. */
void x3_nmlModelSetTransparency(f32 transparency) {
    f32 clamped;

    clamped = transparency;
    if (clamped < 0.0f) {
        clamped = 0.0f;
    }
    if (clamped > 1.0f) {
        clamped = 1.0f;
    }
    x3_gPxyModelRenderStateStorage.transparency = clamped;
    x3_gPxyModelRenderStateStorage.mainAlpha = clamped;
}

/* Stores the second part strength list (secondPartMask): one byte per part matrix, zero hides the part. */
void x3_nmlModelSetPartStrengths(u8 *storedMode) {
    x3_gPxyModelRenderStateStorage.secondPartMask = storedMode;
}

/* Clamps alpha to 0..1 and stores it as reflTransparency (the transparency of the break-up pieces). */
void x3_nmlModelSetReflectTransparency(f32 alpha) {
    f32 clamped;

    clamped = alpha;
    if (clamped < 0.0f) {
        clamped = 0.0f;
    }
    if (clamped > 1.0f) {
        clamped = 1.0f;
    }
    x3_gPxyModelRenderStateStorage.reflTransparency = clamped;
}

/* Sets render status bit 0x4 (translucent) when stencil is nonzero. */
void x3_nmlModelSetStencil(int stencil) {
    if (stencil != 0) {
        x3_gPxyModelRenderStateStorage.renderStatus |= 4;
    }
}

/* Stores the current light set (currentLight). */
void x3_nmlModelSetLight(XglLightSet *storedFlag) {
    x3_gPxyModelRenderStateStorage.currentLight = storedFlag;
}

void *x3_xglPacketReserve(int count);

/* Copies the light set into the packet and keeps the copy's address (X2 pxySetLightCopy). */
void x3_pxySetLightCopy(XglLightSet *light) {
    XglLightSet *copy;

    copy = x3_xglPacketReserve(0x19);
    x3_gPxyModelRenderStateStorage.currentLight = copy;
    *copy = *light;
}

/* Sets render status bit 0x40. */
void x3_nmlModelSetFlagBit40(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x40;
}

/* Stores the data value and the register address 0x42 (ALPHA_1) of an A+D pair of the packet, and sets render status
 * bit 0x80. */
void x3_nmlModelSetAlphaReg(long long alpha) {
    unsigned int renderFlags;

    renderFlags = x3_gPxyModelRenderStateStorage.renderStatus | 0x80;
    x3_gPxyModelRenderStateStorage.alphaRegValue = alpha;
    x3_gPxyModelRenderStateStorage.alphaRegAddress = 0x42;
    x3_gPxyModelRenderStateStorage.renderStatus = renderFlags;
}

/* Sets render status bit 0x80000. */
void x3_nmlModelSetFlagBit80000(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x80000;
}

/* Sets render status bit 0x200000. */
void x3_nmlModelSetFlagBit200000(void) {
    x3_gPxyModelRenderStateStorage.renderStatus |= 0x200000;
}

/* Stores the value as the active camera index. */
void x3_nmlModelSetCamera(int storedValue) {
    x3_gPxyModelRenderStateStorage.activeCameraIndex = storedValue;
}

/* Aborts the model: resets all render state globals. */
void x3_pxyAbortModel(void) {
    x3_pxyResetGlobals();
}

extern unsigned char gPxyBoundSphereBuffer[];

/* Returns the bound sphere buffer. */
u8 *x3_pxyGetBoundSphere(void) {
    return gPxyBoundSphereBuffer;
}

extern s32 pxyModelHiddenFlag[];

/* Returns the model hidden flag. */
s32 x3_pxyIsModelHidden(void) {
    return pxyModelHiddenFlag[0];
}

extern s32 gPxyFlushDoneFlag[];
void x3_pxyInitModuleState();
void x3_pxyPacketDisablePending();

/* Re-initialises the module state, clears the flag gPxyFlushDoneFlag and disables the pending packet. */
void x3_pxyResetAndDisablePending(void) {
    x3_pxyInitModuleState();
    gPxyFlushDoneFlag[0] = 0;
    x3_pxyPacketDisablePending();
}

/* Sets draw flag 0x400: every model gets render status 0x40000 (translucent parts drawn before the shadows). */
void x3_pxySetTranslucentFirstAll(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x400;
}

/* Sets draw flag 0x800. */
void x3_pxyEnableFrameMaskPass(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x800;
}

/* Sets draw flag 0x1000 (forces the model visible to the cameras). */
void x3_pxyForceCameraVisibleSet(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x1000;
}

/* Sets draw flag 0x4 (glow pending). */
void x3_pxyGlowPendingSet(void) {
    x3_gPxyModelRenderStateStorage.drawFlags |= 4;
}

extern s32 pxyModelFlags[];

/* Returns bit 0x4 of the model flags word (glow pending). */
s32 x3_pxyGlowPendingGet(void) {
    return pxyModelFlags[0] & 4;
}

/* Sets state flag 0x8 in stateFlags3E4. */
void x3_pxyStateSetFlag3E4Bit3(void) {
    x3_gPxyModelRenderStateStorage.stateFlags3E4 |= 8;
}

/* Returns bit 0x1 of the model flags word (water reflection pending). */
s32 x3_pxyWaterReflectionPendingGet(void) {
    return pxyModelFlags[0] & 1;
}

/* renderStatus bit of a clip plane pair. */
#define NML_RENDER_CLIP_PLANE_PAIR 0x4000
/* Clip planes a table holds (PxyPlaneTable, five quadwords reserved). */
#define PXY_BEST_COUNT 2 /* rawWords[]: number of branches searched */
/* Clip planes a packet holds. */
#define PXY_CLIP_PLANE_MAX 2

#define PXY_CLIP_TABLE_QUADWORDS 5
/* renderStatus bit of a clip plane with an angle row. */
#define NML_RENDER_CLIP_PLANE_ANGLE 0x2000

/* The two angles pxySetClipPlaneWithAngle stores after the angle row's own two. */
typedef struct PxyAngle {
    float rotX;
    float rotY;
} PxyAngle;

/* Adds a clip plane with its angle row; the rotation fills the row's last two components (X2
 * pxySetClipPlaneWithAngle). */
void x3_pxySetClipPlaneWithAngle(PxyRowBits *plane, PxyRowBits *angle, PxyAngle *rotation) {
    if (pxyState.clipPlanes == 0) {
        pxyState.clipPlanes = x3_xglPacketReserve(PXY_CLIP_TABLE_QUADWORDS);
    }
    if (pxyState.clipPlaneCount < PXY_CLIP_PLANE_MAX) {
        pxyState.clipPlanes->plane[pxyState.clipPlaneCount] = *plane;
        pxyState.clipPlanes->angle[pxyState.clipPlaneCount] = *angle;
        pxyState.clipPlanes->angle[pxyState.clipPlaneCount].row.component[2] = rotation->rotX;
        {
            /* kept: rotY read into a local; the original loads it before the second slot address. */
            float rotY = rotation->rotY;

            pxyState.clipPlanes->angle[pxyState.clipPlaneCount].row.component[3] = rotY;
        }
        pxyState.clipPlaneCount++;
        pxyState.renderStatus |= NML_RENDER_CLIP_PLANE_ANGLE;
    }
}

/* Adds a clip plane pair unless both rows are zero; the first pair also fills the second entry. */
void x3_pxyAddClipPlanePair(PxyRowBits *plane, PxyRowBits *angle) {
    if (plane->rowWords[0] != 0 || plane->rowWords[1] != 0 || plane->rowWords[2] != 0 || angle->rowWords[0] != 0 ||
        angle->rowWords[1] != 0 || angle->rowWords[2] != 0) {
        if (pxyState.clipPlanes == 0) {
            pxyState.clipPlanes = x3_xglPacketReserve(PXY_CLIP_TABLE_QUADWORDS);
        }
        if (pxyState.clipPlaneCount < PXY_CLIP_PLANE_MAX) {
            pxyState.clipPlanes->plane[pxyState.clipPlaneCount] = *plane;
            pxyState.clipPlanes->angle[pxyState.clipPlaneCount] = *angle;
            if (pxyState.clipPlaneCount == 0) {
                pxyState.clipPlanes->plane[1] = *plane;
                pxyState.clipPlanes->angle[1] = *angle;
            }
            pxyState.renderStatus |= NML_RENDER_CLIP_PLANE_PAIR;
            pxyState.clipPlaneCount++;
        }
    }
}

/* Stores one clip plane with its angle row as the only plane, together with the break-up parameters
 * (mode, progress, scale, push and the part mask), and sets render status 0x8000 and render level 0x8. Nothing is
 * stored unless a row is nonzero. */
void x3_pxySetBreakup(PxyRowBits *plane, PxyRowBits *angle, int maskedPlaneCount, float x, float y, float z,
                   u32 *planeMask) {
    if (plane->rowWords[0] != 0 || plane->rowWords[1] != 0 || plane->rowWords[2] != 0 || angle->rowWords[0] != 0 ||
        angle->rowWords[1] != 0 || angle->rowWords[2] != 0) {
        PxyModelRenderState *renderState = &x3_gPxyModelRenderStateStorage;
        PxyPlaneTable *planes;

        if (renderState->clipPlanes == 0) {
            renderState->clipPlanes = x3_xglPacketReserve(5);
        }
        planes = renderState->clipPlanes;
        planes->plane[0] = *plane;
        renderState->clipPlaneCount = 1;
        planes->angle[0] = *angle;
        renderState->breakupMode = maskedPlaneCount;
        renderState->breakupMask = planeMask;
        renderState->breakupPush = z;
        renderState->breakupProgress = x;
        renderState->renderStatus |= 0x8000;
        renderState->breakupScale = y;
        renderState->renderLevel |= 8;
    }
}

float x3_pxyKeyInterpolate(const Vector4 *keyA, const Vector4 *keyB, float time, float blend);

/* A key value with bit 0 set is held (not interpolated) when the weight reaches PXY_KEY_HOLD_WEIGHT. */
#define PXY_KEY_HOLD_WEIGHT 0.2f
/* Bit 0 of the key value (read as an integer) marks a held key. */
#define PXY_KEY_HELD_BIT 1

/* The value of a key track (x time, y value) at time. */
float x3_pxyInterpolateKeys(int count, Vector4 *keyframes, float time, float weight) {
    int i;

    if (time <= keyframes[0].x) {
        return keyframes[0].y;
    }
    if (time >= keyframes[count - 1].x) {
        return keyframes[count - 1].y;
    }
    if (count == 1) {
        return keyframes[0].y;
    }
    i = 0;
    while (i < count) {
        if (time < keyframes[i].x) {
            break;
        }
        i++;
    }
    i--;
    if (i < 0) {
        return keyframes[0].y;
    }
    if (weight >= PXY_KEY_HOLD_WEIGHT) {
        union {
            float value;
            u32 bits;
        } key;

        key.value = keyframes[i].y;
        if (key.bits & PXY_KEY_HELD_BIT) {
            return keyframes[i].y;
        }
    }
    return x3_pxyKeyInterpolate(&keyframes[i], &keyframes[i + 1], time, 1.0f);
}

#include "gs.h"

extern XglRenderStateBlock x3_gRenderStateBlock;

#define PXY_SHADOW_QUADWORDS 0x36

/* A vector the pxy code also moves as four words. */
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglVectorScale(Vector4 *destination, Vector4 *source, float scale);
void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
f32 x3_xglPointLength(void *from, void *to);
void x3_xglMatrixScale(Matrix *destination, Matrix *source, Vector4 *scale);
void x3_xglMatrixStackTrans(Vector4 *translation);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackScale(Vector4 *scale);
void x3_xglMatrixStackInverse(void);
void x3_xglMatrixStackMul(Matrix4 matrix);
void x3_xglMatrixInverse(Matrix4 inverseMatrix, Matrix4 matrix);
void x3_xglVectorMulMat(Vector4 *transformedVector, Matrix4 matrix, const Vector4 *vector);
struct XglCamera *x3_xglStudioSelectGetActiveCamera(int cameraIndex);
void x3__ModelCalcClipInitMat1(float (*planeSet)[4], Matrix4 matrix);
int x3__ModelCalcClipMat1(Vector4 *point);
int x3_xglCullingPollCheck(XglCamera *camera, Vector4 *sphere);

/* Sets up the shadow projector of the current model: its bounds from the light direction, the light, view and
 * projection matrices, and the texture and lighting data the shadow pass draws with. */
void x3_pxySetupShadowProjector(PxyModelHeader *modelHeader) {
    int texWidth = 0x400;
    int texHeight = 0x200;
    PxyShadow *shadow = pxyState.currentShadow;
    volatile float rotX;
    volatile float rotY;
    volatile float horizontal;
    Matrix inverse;
    PxyVector scale = {{pxyState.shadowScale * 128.0f, pxyState.shadowScale * -128.0f, 8000.0f, 1.0f}};
    PxyVector size = {{128.0f, 64.0f, 1.0f, 1.0f}};
    PxyVector offset = {{2045.0f, 2045.0f, 0.0f, 1.0f}};
    AlignedVector4 direction;
    float zoom = 1.0f;
    float extent = modelHeader->sphere.w;

    if (pxyState.drawFlags & 0x10) {
        if (pxyState.drawMatrix.rows[3][0] != 0.0f || pxyState.drawMatrix.rows[3][1] != 0.0f ||
            pxyState.drawMatrix.rows[3][2] != 0.0f) {
        }
        if (pxyState.fadeMetric < 139000.0f) {
            pxyState.shadowMode = 0;
            return;
        } else if (pxyState.fadeMetric < 173000.0f) {
            pxyState.shadowAlpha *= 1.0f - (173000.0f - pxyState.fadeMetric) / 34000.0f;
        }
    }
    if (pxyState.currentShadow == 0) {
        pxyState.currentShadow = x3_xglPacketReserve(PXY_SHADOW_QUADWORDS);
    }
    shadow = pxyState.currentShadow;
    QuadwordCopy(&shadow->center, &pxyState.modelPosition);
    extent = modelHeader->sphere.w * 3.0f;
    if (modelHeader->sphere.w >= 1.0f) {
        extent = modelHeader->sphere.w * 5.0f;
    }
    if (extent < 0.968f) {
        extent = 0.968f;
    }
    zoom = 0.968f / extent;
    scale.vector.x *= zoom;
    scale.vector.y *= zoom;
    if (pxyState.currentLight->shadows[0].w == 0.0f) {
        direction.x = pxyState.currentLight->directions[0][0];
        direction.y = 2.0f;
        direction.z = pxyState.currentLight->directions[0][2];
        direction.w = 1.0f;
        if (pxyState.drawFlags & 0x10) {
            direction.y = pxyState.currentLight->directions[0][1];
        }
    } else {
        direction.x = pxyState.currentLight->shadows[0].x;
        direction.y = pxyState.currentLight->shadows[0].y;
        direction.z = pxyState.currentLight->shadows[0].z;
        direction.w = 1.0f;
    }
    x3_xglVectorNormal(&direction, &direction);
    QuadwordCopy(&shadow->min, &shadow->center);
    QuadwordCopy(&shadow->max, &shadow->center);
    if (pxyState.drawFlags & 0x10) {
        float tilt;

        shadow->min.x -= modelHeader->sphere.w;
        shadow->min.y -= modelHeader->sphere.w;
        shadow->min.z -= modelHeader->sphere.w;
        shadow->max.x += modelHeader->sphere.w;
        shadow->max.y += modelHeader->sphere.w;
        shadow->max.z += modelHeader->sphere.w;
        tilt = 1.0f;
        if (direction.y != 0.0f) {
            tilt = __builtin_fabsf((direction.x * direction.x + direction.z * direction.z) / direction.y);
        }
        if (tilt < 1.0f) {
            tilt = 1.0f;
        }
        if (direction.x > 0.0f) {
            shadow->min.x -= direction.x * tilt * modelHeader->sphere.w * 1.3f;
            shadow->max.x += direction.x * tilt * modelHeader->sphere.w * 0.3f;
        } else {
            shadow->max.x -= direction.x * tilt * modelHeader->sphere.w * 1.3f;
            shadow->min.x += direction.x * tilt * modelHeader->sphere.w * 0.3f;
        }
        if (direction.z > 0.0f) {
            shadow->min.z -= direction.z * tilt * modelHeader->sphere.w * 1.3f;
            shadow->max.z += direction.z * tilt * modelHeader->sphere.w * 0.3f;
        } else {
            shadow->max.z -= direction.z * tilt * modelHeader->sphere.w * 1.3f;
            shadow->min.z += direction.z * tilt * modelHeader->sphere.w * 0.3f;
        }
        if (!(direction.y > 0.0f)) {
            shadow->max.y += modelHeader->sphere.w;
            shadow->min.y -= modelHeader->sphere.w * 0.5f;
        } else {
            shadow->min.y -= modelHeader->sphere.w * 1.5f;
            shadow->max.y -= modelHeader->sphere.w * 0.5f;
        }
    } else {
        float tilt;
        float lift;

        shadow->min.x -= modelHeader->sphere.w;
        shadow->min.y -= modelHeader->sphere.w;
        shadow->min.z -= modelHeader->sphere.w;
        shadow->max.x += modelHeader->sphere.w;
        shadow->max.y += modelHeader->sphere.w;
        shadow->max.z += modelHeader->sphere.w;
        tilt = 1.0f;
        lift = 0.0f;
        if (modelHeader->sphere.w >= 5.0f) {
            lift = modelHeader->sphere.w * 1.9f;
        } else if (modelHeader->sphere.w >= 2.0f) {
            lift = modelHeader->sphere.w;
        }
        if (direction.y != 0.0f) {
            tilt = __builtin_fabsf((direction.x * direction.x + direction.z * direction.z) / direction.y);
        }
        if (tilt < 1.0f) {
            tilt = 1.0f;
        }
        if (direction.x != 0.0f || direction.z != 0.0f) {
            if (direction.x > 0.0f) {
                shadow->min.x -= __builtin_fabsf(direction.x * tilt * modelHeader->sphere.w * 1.5f + lift);
                shadow->max.x += __builtin_fabsf(direction.x * tilt * modelHeader->sphere.w * 0.3f);
            } else {
                shadow->max.x += __builtin_fabsf(direction.x * tilt * modelHeader->sphere.w * 1.5f + lift);
                shadow->min.x -= __builtin_fabsf(direction.x * tilt * modelHeader->sphere.w * 0.3f);
            }
            if (direction.z > 0.0f) {
                shadow->min.z -= __builtin_fabsf(direction.z * tilt * modelHeader->sphere.w * 1.5f + lift);
                shadow->max.z += __builtin_fabsf(direction.z * tilt * modelHeader->sphere.w * 0.3f);
            } else {
                shadow->max.z += __builtin_fabsf(direction.z * tilt * modelHeader->sphere.w * 1.5f + lift);
                shadow->min.z -= __builtin_fabsf(direction.z * tilt * modelHeader->sphere.w * 0.3f);
            }
        }
        if (direction.y > 0.0f) {
            shadow->min.y -= modelHeader->sphere.w * 1.5f;
            shadow->max.y -= modelHeader->sphere.w * 0.5f;
        } else {
            shadow->max.y += modelHeader->sphere.w;
            shadow->min.y -= modelHeader->sphere.w * 0.5f;
        }
    }
    shadow->bounds.x = (shadow->max.x + shadow->min.x) * 0.5f;
    shadow->bounds.y = (shadow->max.y + shadow->min.y) * 0.5f;
    shadow->bounds.z = (shadow->max.z + shadow->min.z) * 0.5f;
    shadow->bounds.w = x3_xglPointLength(&shadow->max, &shadow->min) * 0.5f;
    {
        XglCamera *camera = x3_xglStudioSelectGetActiveCamera(0);

        if (camera != 0) {
            Matrix clip;

            x3_xglMatrixUnit(clip.rows);
            x3__ModelCalcClipInitMat1(camera->volume[0].planeSet[0], clip.rows);
            if (x3__ModelCalcClipMat1(&shadow->bounds) == 0) {
                pxyState.renderStatus &= ~0x2;
            } else if ((pxyState.drawFlags & 0x10) && x3_xglCullingPollCheck(camera, &shadow->bounds)) {
                pxyState.renderStatus &= ~0x2;
            }
            if ((pxyState.renderStatus & 0x20) && (pxyState.renderStatus & 0x10)) {
                pxyState.renderStatus &= ~0x2;
            }
        }
    }
    horizontal = __builtin_sqrtf(direction.x * direction.x + direction.z * direction.z);
    rotY = -atan2f(direction.x, -direction.z);
    rotX = atan2f(direction.y, horizontal);
    {
        AlignedVector4 eye = direction;

        x3_xglVectorScale(&eye, &eye, 0.0f);
        Vu0AddVectorXYZ(&eye, &eye, &shadow->center);
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackTrans(&eye);
        x3_xglMatrixStackRotY(rotY);
        x3_xglMatrixStackRotX(rotX);
        x3_xglMatrixStackInverse();
        x3_xglMatrixStackSave(shadow->view.rows);
        x3_xglVectorNormal(&direction, &direction);
        x3_xglVectorScale(&direction, &direction, 3.0f);
        Vu0AddVectorXYZ(&direction, &direction, &shadow->center);
        x3_xglMatrixStackUnit();
        x3_xglMatrixStackTrans(&direction);
        x3_xglMatrixStackRotY(rotY);
        x3_xglMatrixStackRotX(rotX);
        x3_xglMatrixStackRotZ(1.5707964f);
        x3_xglMatrixStackSave(shadow->light.rows);
        x3_xglMatrixStackInverse();
        x3_xglMatrixStackSave(inverse.rows);
        x3_xglMatrixStackUnit();
        offset.vector.x -= (x3_gRenderStateBlock.frame_width - size.vector.x) * 0.5f;
        offset.vector.y -= (x3_gRenderStateBlock.frame_height - size.vector.y) * 0.5f;
        x3_xglMatrixStackTrans(&offset.vector);
        x3_xglMatrixStackScale(&scale.vector);
        x3_xglMatrixStackMul(inverse.rows);
        x3_xglMatrixStackSave(shadow->project.rows);
        memset(&shadow->lighting, 0, sizeof(shadow->lighting));
        if (pxyState.shadowMode == 4) {
            shadow->alphaData = 0x42;
        } else {
            shadow->alphaData = 0x89;
        }
        shadow->x = 0;
        shadow->y = 0;
        shadow->width = 0x80;
        shadow->height = 0x40;
        shadow->repeatU = 0;
        shadow->repeatV = 0;
        shadow->frameBase = x3_gRenderStateBlock.texture_base;
        shadow->scale.vector.x = 64.0f / (zoom * 128.0f);
        shadow->scale.vector.y = 64.0f / (zoom * 128.0f);
        shadow->unk330 = 0;
        shadow->clutOffset = 0;
        shadow->psm = GS_PSMCT32;
        {
            PxyVector depth = {{0.0f, 0.0f, 1000.0f, 1.0f}};
            Matrix texture;
            int wrapU;
            int wrapV;
            int minU;
            int maxU;
            int minV;
            int maxV;

            scale.vector.x = (float)shadow->width * 0.015625f * shadow->scale.vector.x;
            scale.vector.y = (float)shadow->height * 0.015625f * shadow->scale.vector.y;
            scale.vector.z = scale.vector.w = 1.0f;
            x3_xglMatrixScale(&texture, &shadow->light, &scale.vector);
            x3_xglVectorMulMat(&shadow->unk2D0, texture.rows, &depth.vector);
            Vu0SubVectorXYZ(&shadow->direction, &shadow->unk2D0, texture.rows[3]);
            x3_xglMatrixInverse(shadow->textureInverse.rows, texture.rows);
            x3_xglVectorNormal(&shadow->direction, &shadow->direction);
            switch (shadow->psm) {
            case GS_PSMT4:
                shadow->tex0 = GS_SET_TEX0(shadow->frameBase << 5, 16, GS_PSMT4, 10, 9, 1, 0,
                                           (shadow->frameBase << 5) + shadow->clutOffset, 0, 0, 0, 1);
                break;
            case GS_PSMT8:
                shadow->tex0 = GS_SET_TEX0(shadow->frameBase << 5, 16, GS_PSMT8, 10, 9, 1, 0,
                                           (shadow->frameBase << 5) + shadow->clutOffset, 0, 0, 0, 1);
                break;
            case GS_PSMCT32:
                shadow->tex0 = GS_SET_TEX0(shadow->frameBase << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 1);
                texWidth = 0x200;
                texHeight = 0x200;
                break;
            }
            wrapU = shadow->repeatU ? GS_REGION_REPEAT : GS_REGION_CLAMP;
            wrapV = shadow->repeatV ? GS_REGION_REPEAT : GS_REGION_CLAMP;
            minU = shadow->repeatU ? shadow->width - 1 : shadow->x;
            maxU = shadow->repeatU ? shadow->x : shadow->x + shadow->width - 1;
            minV = shadow->repeatV ? shadow->height - 1 : shadow->y;
            maxV = shadow->repeatV ? shadow->y : shadow->y + shadow->height - 1;
            shadow->clamp = GS_SET_CLAMP(wrapU, wrapV, minU, maxU, minV, maxV);
            shadow->uv.vector.y = (float)shadow->width / (float)texWidth;
            shadow->uv.vector.x = (float)shadow->x / (float)texWidth + shadow->uv.vector.y * 0.5f;
            shadow->uv.vector.w = -(float)shadow->height / (float)texHeight;
            shadow->uv.vector.z = (float)shadow->y / (float)texHeight - shadow->uv.vector.w * 0.5f;
            x3_xglVectorScaleXYZ(&shadow->direction, &shadow->direction, -1.0f);
            shadow->lighting.direction.x = shadow->direction.x;
            shadow->lighting.direction.y = shadow->direction.y;
            shadow->lighting.direction.z = shadow->direction.z;
            shadow->lighting.color[0] = shadow->lighting.color[1] = shadow->lighting.color[2] = 1.0f;
        }
    }
}

extern f32 pxyTrackValueWindow[];

/* One track record: the kind and mode bytes are the only fields read here. */
typedef struct PxyTrackRecord {
    int keyCount; /* +0x00 */
    int minTime;  /* +0x04 */
    int maxTime;  /* +0x08 */
    u8 unk0C[4];
    int time;          /* +0x10: 24.8 fixed point */
    float leafValue;   /* +0x14: the value when there are no keys */
    s8 trackValueKind; /* +0x18 */
    s8 trackValueMode; /* +0x19: nonzero when the value is taken from the render state */
    u8 unk1A[6];
    Vector4 keys[1]; /* +0x20 */
} PxyTrackRecord;

/* Writes the track value of slot trackIndex + 1 for a record whose value mode is 1: kind 0 takes the
 * value at render state +0x368, a kind equal to the mode takes +0x36c. */
void x3_pxyTrackValueFromRecord(s32 unused_arg0, PxyTrackRecord *trackRecord, s32 trackIndex) {
    f32 *trackValueSlot;
    f32 zeroKindTrackValue;
    f32 matchedKindValue;
    s32 trackValueMode;
    s32 trackValueKind;
    s32 trackValueIndex;
    trackValueMode = trackRecord->trackValueMode;
    if (trackValueMode == 1) {
        trackValueKind = trackRecord->trackValueKind;
        trackValueIndex = trackIndex + 1;
        trackValueSlot = &pxyTrackValueWindow[trackValueIndex];
        if (trackValueKind == 0) {
            zeroKindTrackValue = pxyTrackValueWindow[-98]; /* gPxyModelRenderState +0x368 */
            *trackValueSlot = zeroKindTrackValue;
            return;
        }
        if (trackValueKind == trackValueMode) {
            matchedKindValue = pxyTrackValueWindow[-97]; /* gPxyModelRenderState +0x36c */
            *trackValueSlot = matchedKindValue;
        }
    }
}

/* Header of a track table: the blend weight and the number of records. */
typedef struct PxyTrackHeader {
    float weight; /* +0x00 */
    int count;    /* +0x04 */
} PxyTrackHeader;

/* One flags-0x10 entry: a looping time and the offsets of its branch records. */
typedef struct PxyTrackEntry {
    int count;           /* +0x00 */
    int loopStart;       /* +0x04 */
    int loopEnd;         /* +0x08 */
    int time;            /* +0x0c: 24.8 fixed point */
    int partOffsets[31]; /* +0x10 */
    signed char frozen;  /* +0x8c */
} PxyTrackEntry;

#define PXY_TRACKED_HEADER_BASE 52 /* the tracked-header list is flagSearchHeaders + 52 (+0x10950) */

void x3_tiWaterObjectUpdate(PxyModelHeader *pxyModelPack, int isPaused);

/* Advances the track values of a model header. A header with PXY_HEADER_TRACK_VALUES gets each track record
 * interpolated at animTime into trackValues (kinds 0 and 1 wrapped into [-8, 8]); a header with
 * PXY_HEADER_BEST_RECORDS gets its loop times advanced and its best branch stored in trackBestRecords. The
 * update runs when the header is not in the tracked list yet or render status 0x100 is set; a water header is then
 * updated too. */
void x3_pxyUpdateHeaderTracks(PxyModelHeader *header) {
    int i;
    int trackedIndex;

    trackedIndex = -1;
    for (i = 0; i < x3_gPxyModelRenderStateStorage.unk690; i++) {
        if (x3_gPxyModelRenderStateStorage.flagSearchHeaders[PXY_TRACKED_HEADER_BASE + i] == (int)header) {
            trackedIndex = i;
            break;
        }
    }
    if (trackedIndex < 0 || (x3_gPxyModelRenderStateStorage.renderStatus & PXY_STATUS_FLAG_100) != 0) {
        if ((header->flags & PXY_HEADER_TRACK_VALUES) != 0) {
            int k;
            PxyTrackHeader *track;
            int *offsets;
            PxyTrackRecord *trackPart;
            float result;
            float value;

            track = (PxyTrackHeader *)((u8 *)header + header->offset74);
            offsets = (int *)((u8 *)header + header->offset78);
            for (k = 0; k < track->count; k++) {
                trackPart = (PxyTrackRecord *)((u8 *)header + offsets[k]);
                value = x3_gPxyModelRenderStateStorage.animTime;
                if (trackPart->trackValueMode != 0) {
                    x3_pxyTrackValueFromRecord((s32)header, trackPart, k);
                    continue;
                }
                if (x3_gPxyModelRenderStateStorage.paused == 0) {
                    trackPart->time = trackPart->time + 256;
                }
                if ((x3_gPxyModelRenderStateStorage.renderStatus & PXY_STATUS_FLAG_100) == 0) {
                    value = (float)(trackPart->time / 256) + (float)(trackPart->time % 256) / 256.0f;
                }
                value = fmodf(value, (float)(trackPart->maxTime - trackPart->minTime)) + (float)trackPart->minTime;
                result = x3_pxyInterpolateKeys(trackPart->keyCount, trackPart->keys, value, track->weight);
                if (trackPart->trackValueKind == 2) {
                    float fraction;
                    fraction = result - (float)(int)result;
                    if (fraction >= 0.5f) {
                        result = result + 0.5f;
                    }
                } else if (trackPart->trackValueKind == 0 || trackPart->trackValueKind == 1) {
                    /* Wrap into [-8, 8]. Plain while loops compile differently, hence the break form. */
                    while (1) {
                        if (result > 8.0f) {
                            result = result - 8.0f;
                        } else {
                            break;
                        }
                    }
                    while (1) {
                        if (result < -8.0f) {
                            result = result + 8.0f;
                        } else {
                            break;
                        }
                    }
                }
                x3_gPxyModelRenderStateStorage.trackValues[(k + 1) / 4][(k + 1) % 4] = result;
            }
        }
        if ((header->flags & PXY_HEADER_BEST_RECORDS) != 0) {
            float best;
            float value;
            int k;
            PxyTrackHeader *track;
            int *offsets;
            int i;
            PxyTrackEntry *entry;
            int bestIndex;
            PxyTrackRecord *branch;

            track = (PxyTrackHeader *)((u8 *)header + header->trackOffset);
            offsets = (int *)((u8 *)header + header->entryOffsets);
            for (k = 0; k < track->count; k++) {
                entry = (PxyTrackEntry *)((u8 *)header + offsets[k]);
                bestIndex = 0;
                best = 0.0f;
                if (entry->frozen != 0) {
                    continue;
                }
                if (x3_gPxyModelRenderStateStorage.paused == 0) {
                    entry->time = entry->time + 256;
                }
                if (entry->time > (entry->loopEnd << 8)) {
                    entry->time = entry->time - (entry->loopEnd << 8) + (entry->loopStart << 8);
                }
                if (entry->time < (entry->loopStart << 8)) {
                    entry->time = entry->loopStart << 8;
                }
                for (i = 0; i < entry->count; i++) {
                    value = 0.0f;
                    branch = (PxyTrackRecord *)((u8 *)header + entry->partOffsets[i]);
                    if (branch->keyCount == 0) {
                        value = branch->leafValue;
                    } else {
                        value = x3_pxyInterpolateKeys(branch->keyCount, branch->keys,
                                                   (float)(entry->time / 256) + (float)(entry->time % 256) / 256.0f,
                                                   track->weight);
                    }
                    if (best < value) {
                        best = value;
                        bestIndex = i;
                    }
                }
                x3_gPxyModelRenderStateStorage.trackBestRecords[k].best = best;
                x3_gPxyModelRenderStateStorage.trackBestRecords[k].rawWords[PXY_BEST_INDEX] = bestIndex;
                x3_gPxyModelRenderStateStorage.trackBestRecords[k].rawWords[PXY_BEST_COUNT] = entry->count;
            }
        }
    }
    if (header->waterFlag != 0) {
        x3_tiWaterObjectUpdate(header, x3_gPxyModelRenderStateStorage.paused);
    }
}

/* Places one draw slot's batch: overlay packets (header flags 0x81) and separate batches (batch flag 0x100000) go to
 * their own lists; other batches are linked into the depth-sorted list through nextBatch, from the list head at
 * tail.unk2000. */
void x3_pxyDrawSlotSortBatch(PxyDrawSlot *drawSlot, PxyDrawPacket *packet) {
    PxyBatchTable *batchTable;
    PxyBatch *batch;
    int sortCursor;

    if (drawSlot == 0) {
        return;
    }
    batchTable = &pxyState.batchTables[0];
    batch = &batchTable->batches[batchTable->tail.count];
    if (packet->header->flags & 0x81) {
        pxyState.overlayBatches[pxyState.overlayBatchCount++] = batch;
        drawSlot->packet = packet;
        drawSlot->batch = pxyState.batchTables[0].tail.count++;
        drawSlot->translucentBatch = pxyState.batchTables[1].tail.count++;
        return;
    }
    if (batch->batchFlags & 0x100000) {
        pxyState.separateBatches[pxyState.separateBatchCount++] = batch;
        drawSlot->packet = packet;
        drawSlot->batch = pxyState.batchTables[0].tail.count++;
        drawSlot->translucentBatch = pxyState.batchTables[1].tail.count++;
        return;
    }
    if (packet->shadowMode) {
        pxyState.shadowBatches[pxyState.shadowBatchCount++] = batch;
    }
    if (pxyState.firstBatch == 0) {
        batchTable->tail.unk2000 = batchTable->tail.count;
        batchTable->tail.unk2004 = batchTable->tail.count;
        pxyState.firstBatch = batch;
        pxyState.lastBatch = batch;
    } else {
        sortCursor = batchTable->tail.unk2000;
        while (1) {
            if (sortCursor < 0 || sortCursor >= 256) {
                break;
            }
            if ((batchTable->batches[sortCursor].depth < batch->depth &&
                 !(batchTable->batches[sortCursor].packet->renderLevel & 0x10)) ||
                (packet->renderLevel & 0x10)) {
                if (batchTable->batches[sortCursor].unk10 < 0) {
                    batchTable->batches[sortCursor].unk10 = batchTable->tail.count;
                    batch->nextBatch = sortCursor;
                    batchTable->tail.unk2000 = batchTable->tail.count;
                    pxyState.firstBatch = batch;
                    break;
                }
                if (batchTable->batches[sortCursor].unk10 < 0 || batchTable->batches[sortCursor].unk10 >= 256) {
                    break;
                }
                batchTable->batches[batchTable->batches[sortCursor].unk10].nextBatch = batchTable->tail.count;
                batch->unk10 = batchTable->batches[sortCursor].unk10;
                batch->nextBatch = sortCursor;
                batchTable->batches[sortCursor].unk10 = batchTable->tail.count;
                break;
            }
            if (batchTable->batches[sortCursor].nextBatch < 0) {
                batchTable->batches[sortCursor].nextBatch = batchTable->tail.count;
                batch->unk10 = sortCursor;
                batch->nextBatch = -1;
                pxyState.lastBatch = batch;
                break;
            }
            sortCursor = batchTable->batches[sortCursor].nextBatch;
        }
    }
    drawSlot->packet = packet;
    drawSlot->batch = pxyState.batchTables[0].tail.count++;
    drawSlot->translucentBatch = pxyState.batchTables[1].tail.count++;
}

/* Appends one draw slot's batch at the end of the sorted list (no depth search), then sets the slot's batch indices. */
void x3_pxyDrawSlotAppendBatch(PxyDrawSlot *drawSlot, PxyDrawPacket *packet) {
    PxyBatchTable *batchTable;
    PxyBatch *batch;

    if (drawSlot == 0) {
        return;
    }
    batchTable = &pxyState.batchTables[0];
    batch = &batchTable->batches[batchTable->tail.count];
    if (pxyState.firstBatch == 0) {
        batchTable->tail.unk2000 = batchTable->tail.count;
        batchTable->tail.unk2004 = batchTable->tail.count;
        pxyState.firstBatch = batch;
        pxyState.lastBatch = batch;
    } else if (pxyState.lastBatch != 0) {
        pxyState.lastBatch->nextBatch = (u16)batchTable->tail.count;
        batch->unk10 = (u16)batchTable->tail.unk2000;
        batch->nextBatch = -1;
        pxyState.lastBatch = batch;
    }
    drawSlot->packet = packet;
    drawSlot->batch = pxyState.batchTables[0].tail.count++;
    drawSlot->translucentBatch = pxyState.batchTables[1].tail.count++;
}

void x3__CurSetViewScaleTrans(Vector4 *scale, Vector4 *translation);
int x3__CurRotTransPersClipScreen(ScreenVector4 *screenOut, const Vector4 *point);

/* Fade metric of a point for a camera: its view depth scaled by scale over tan(half the field of view);
 * 10000000 when the point is behind the camera, 0 when there is no camera. */
float x3_pxyCalcFadeMetric(int cameraIndex, const Vector4 *point, float scale) {
    ScreenVector4 screen;
    float fadeMetric;
    XglCamera *camera;

    fadeMetric = 0.0f;
    camera = x3_xglStudioSelectGetActiveCamera(cameraIndex);
    if (camera == 0) {
        return fadeMetric;
    }
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    x3__CurRotTransPersClipScreen(&screen, point);
    fadeMetric = (float)screen.z * scale / tanf(camera->travel.fov * 0.5f);
    if (fadeMetric < 0.0f) {
        fadeMetric = 10000000.0f;
    }
    return fadeMetric;
}

#define BYTE_OFFSET(base, off) ((u8 *)(base) + (off))

/* The model's bounding sphere in world space: the centre through the draw matrix, the radius
 * the larger one of the pack and its sub pack, scaled; the shadow heights follow the model's height. */
void x3_pxyCalcModelBounds(PxyModelHeader *modelHeader) {
    DoublewordVector4 sphere;
    PxyModelHeader *subPack;

    x3_xglVectorScaleXYZ(&sphere.vector, &pxyState.modelPosition, 1.0f / pxyState.modelScaleMax);
    if (pxyState.jointMatrices == 0) {
        QuadwordCopy(&sphere, &modelHeader->sphere);
    }
    sphere.vector.w = 1.0f;
    x3_xglVectorMulMat(&pxyState.modelPosition, pxyState.drawMatrix.rows, &sphere.vector);
    QuadwordCopy(&sphere, &pxyState.modelPosition);
    subPack = (PxyModelHeader *)BYTE_OFFSET(modelHeader, modelHeader->subPackOffset);
    if (subPack->sphere.w < modelHeader->sphere.w) {
        sphere.vector.w = modelHeader->sphere.w * pxyState.modelScaleMax;
    } else {
        sphere.vector.w = subPack->sphere.w * pxyState.modelScaleMax;
    }
    pxyState.modelPosition.w = sphere.vector.w;
    pxyState.boundSphere = sphere;
    pxyState.shadowHeightLower += pxyState.drawMatrix.rows[3][1];
    pxyState.shadowHeightUpper += pxyState.drawMatrix.rows[3][1];
    pxyState.fadeMetric = x3_pxyCalcFadeMetric(0, &pxyState.modelPosition, sphere.vector.w);
}

/* Per-camera visibility of the model from its bound sphere and joint matrices. A model no camera sees is
 * hidden (render status 0x10 and modelHiddenFlag) unless it is forced visible. */
void x3_pxyCalcCameraVisibility(void) {
    int i;
    int anyVisible;
    Matrix4 clipMatrix;
    PxyModelHeader *modelHeader;
    int forceMask;
    XglCamera *camera;
    int visible;

    anyVisible = 0;
    modelHeader = x3_gPxyModelRenderStateStorage.modelHeader;
    forceMask =
        (x3_gPxyModelRenderStateStorage.renderStatus & 0x200000) | (x3_gPxyModelRenderStateStorage.drawFlags & 0x1000);
    x3_xglMatrixUnit(clipMatrix);
    for (i = 0; i < 4; i++) {
        camera = x3_xglStudioSelectGetActiveCamera(i);
        if (x3_pxyCameraEnabled[i] != 0 && camera != 0) {
            if ((x3_gPxyModelRenderStateStorage.renderStatus & 0x800) || (x3_gPxyModelRenderStateStorage.renderLevel & 0x8) ||
                (modelHeader->flags & 0x88) || forceMask != 0) {
                x3_gPxyModelRenderStateStorage.cameraVisible[i] = 1;
            } else {
                x3__ModelCalcClipInitMat1(camera->volume[0].planeSet[0], clipMatrix);
                visible = x3__ModelCalcClipMat1(&x3_gPxyModelRenderStateStorage.boundSphere.vector);
                if (visible && (modelHeader->flags & 2)) {
                    visible = x3_xglCullingPollCheck(camera, &x3_gPxyModelRenderStateStorage.boundSphere.vector) == 0;
                }
                if ((x3_gPxyModelRenderStateStorage.cameraVisible[i] = visible)) {
                    anyVisible = 1;
                } else if ((x3_gPxyModelRenderStateStorage.renderLevel & 0x80) &&
                           x3_gPxyModelRenderStateStorage.globalMatrices != 0 &&
                           !(x3_gPxyModelRenderStateStorage.drawFlags & 0x10)) {
                    int j;

                    x3__ModelCalcClipInitMat1(camera->volume[0].planeSet[0], clipMatrix);
                    for (j = 0; j < modelHeader->nJointMatrix; j++) {
                        if (x3__ModelCalcClipMat1(&x3_gPxyModelRenderStateStorage.globalMatrices[j].vectors[3])) {
                            x3_gPxyModelRenderStateStorage.cameraVisible[i] = 1;
                            anyVisible = 1;
                            break;
                        }
                    }
                }
            }
            if (x3_gPxyModelRenderStateStorage.renderStatus & 0x2) {
                x3_gPxyModelRenderStateStorage.cameraVisible[i] = 1;
            }
        }
    }
    if (anyVisible == 0) {
        if (!(x3_gPxyModelRenderStateStorage.renderStatus & 0x800) && !(x3_gPxyModelRenderStateStorage.renderLevel & 0x8) &&
            !(modelHeader->flags & 0x88) && forceMask == 0) {
            x3_gPxyModelRenderStateStorage.renderStatus |= 0x10;
        }
    }
    if (x3_gPxyModelRenderStateStorage.hideRequested != 0 && x3_gPxyModelRenderStateStorage.frameMask == 0) {
        x3_gPxyModelRenderStateStorage.renderStatus |= 0x10;
    }
    if (x3_gPxyModelRenderStateStorage.renderStatus & 0x10) {
        x3_gPxyModelRenderStateStorage.modelHiddenFlag = 1;
    }
}

/* The per-camera fog factors of one geometry, at pxyState.geometryFogFactors. */
typedef struct PxyGeometryFog {
    int camera[4];
} PxyGeometryFog;

int x3_nmlModelGetFogParaStudio(const Vector4 *position, int studio);

/* Adds the XYZ parts of first and second into destination. */
/* Adds the XYZ parts of first and second into destination. */
static inline void pxyVectorAddXYZ(Vector4 *destinationVector, Vector4 *leftVector, Vector4 *rightVector) {
    Vu0AddVectorXYZ(destinationVector, leftVector, rightVector);
}

/* pxyCalcFogFactors: under fog, the fog factor of every enabled camera for the model and for each geometry. */
void x3_pxyCalcFogFactors(PxyModelHeader *modelHeader) {
    int i;
    int j;

    if (!(pxyState.renderStatus & 1)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (x3_pxyCameraEnabled[i] != 0) {
            if (pxyState.renderStatus & 0x400) {
                pxyState.cameraFog[i] = 0xA00;
            } else {
                pxyState.cameraFog[i] = x3_nmlModelGetFogParaStudio(&pxyState.boundSphere.vector, i) << 4;
            }
            if (pxyState.geometryFogFactors != 0) {
                for (j = 0; j < modelHeader->geometryCount; j++) {
                    AlignedVector4 position;

                    pxyVectorAddXYZ(&position, (Vector4 *)pxyState.partMatrices[j].rows[3],
                                    &pxyState.boundSphere.vector);
                    ((PxyGeometryFog *)pxyState.geometryFogFactors)[j].camera[i] =
                        x3_nmlModelGetFogParaStudio(&position, i) << 4;
                }
            }
        }
    }
}

#define SPHERE_RADIUS 3 /* element index of the bound sphere radius (w) */

s32 x3_xglCullingVolumeCount(void);
void x3_xglMatrixMul(Matrix4 productMatrix, Matrix4 left, Matrix4 right);

/* Per-part visibility bits of the model for each enabled camera: each part sphere is scaled, tested against the
 * camera planes and the camera bit is OR-ed into partVisibilityFlags. */
void x3_pxyCalcPartVisibility(PxyModelHeader *header) {
    int camera;
    XglCamera *cam;
    int k;
    int mask64;
    PxyPart *part;
    Matrix4 product;
    Vector4 center;
    /* The scaled sphere is kept in a union with its element array: the original's radius store is
     * ordered against the following header loads as an any-type (union) access, not as a plain float. */
    union {
        AlignedVector4 vector;
        float elements[4];
    } sphere;
    u8 *visBits;

    for (camera = 0; camera < 4; camera++) {
        cam = x3_xglStudioSelectGetActiveCamera(camera);
        if (x3_pxyCameraEnabled[camera] == 0 || cam == 0) {
            continue;
        }
        part = x3_gPxyModelRenderStateStorage.parts;
        mask64 = 0;
        if ((header->nJointMatrix != 0 && x3_gPxyModelRenderStateStorage.jointMatrices != 0) ||
            (x3_gPxyModelRenderStateStorage.renderLevel & PXY_LEVEL_FLAG_8)) {
            mask64 = 0xF;
        }
        x3__ModelCalcClipInitMat1(cam->volume[0].planeSet[0], x3_gPxyModelRenderStateStorage.drawMatrix.rows);
        if ((x3_gPxyModelRenderStateStorage.renderStatus & PXY_STATUS_FLAG_800) ||
            (header->flags & (PXY_HEADER_FLAG_8 | PXY_HEADER_FLAG_80))) {
            int bits = (1 << camera) & 0xFF;
            int visible;
            int partBits;
            int hit;
            for (k = 0; k < header->partCount; k++, part++) {
                partBits = (part->flags & (PXY_PART_FLAG_20 | PXY_PART_FLAG_40)) ? bits : 0;
                x3_xglMatrixMul(product, x3_gPxyModelRenderStateStorage.drawMatrix.rows,
                             x3_gPxyModelRenderStateStorage.partMatrices[part->matrixIndex].rows);
                visible = 1;
                if (x3_xglCullingVolumeCount()) {
                    center = part->sphere;
                    center.w = 1.0f;
                    x3_xglVectorMulMat(&center, product, &center);
                    center.w = part->sphere.w;
                    visible = x3_xglCullingPollCheck(cam, &center) == 0;
                }
                x3__ModelCalcClipInitMat1(cam->volume[0].planeSet[0], product);
                hit = x3__ModelCalcClipMat1(&part->sphere);
                x3_gPxyModelRenderStateStorage.partVisibilityFlags[k] |= ((visible & hit) << camera) | mask64 | partBits;
            }
        } else {
            int bits = (1 << camera) & 0xFF;
            int visible;
            int partBits;
            int hit;
            visBits = x3_gPxyModelRenderStateStorage.partVisibilityFlags;
            for (k = 0; k < header->partCount; part++, k++) {
                visible = 1;
                partBits = (part->flags & (PXY_PART_FLAG_20 | PXY_PART_FLAG_40)) ? bits : 0;
                /* QuadwordCopy: the original copies the 16-byte sphere with lq/sq; plain C struct copies compile to
                 * ld/sd or lwl/lwr */
                QuadwordCopy(&sphere.vector, &part->sphere);
                sphere.elements[SPHERE_RADIUS] *= x3_gPxyModelRenderStateStorage.modelScaleMax;
                if (x3_gPxyModelRenderStateStorage.modelHeader->flags & PXY_HEADER_FLAG_1) {
                    if (x3_xglCullingVolumeCount()) {
                        visible = x3_xglCullingPollCheck(cam, &sphere.vector) == 0;
                    }
                }
                x3__ModelCalcClipInitMat1(cam->volume[0].planeSet[0], x3_gPxyModelRenderStateStorage.drawMatrix.rows);
                hit = x3__ModelCalcClipMat1(&sphere.vector);
                *visBits++ |= ((visible & hit) << camera) | mask64 | partBits;
            }
        }
    }
}

typedef struct PxyShuffleTable {
    int pairs[8][2];
} PxyShuffleTable;

extern const PxyShuffleTable x3_pxyHeaderShuffleTable;

const PxyShuffleTable x3_pxyHeaderShuffleTable = {{{0, 1}, {1, 2}, {2, 3}, {3, 0}, {0, 2}, {1, 3}, {2, 0}, {3, 1}}};

/* Undoes the in-place scramble of a pxy modelHeader when flags bit 31 is set. */
void x3_pxyUnscrambleHeader(PxyModelHeader *modelHeader) {
    u8 *scrambledHeaderBytes;
    int i;
    u32 j;
    u8 pairSwapTemp;
    PxyShuffleTable shuffleTable;
    u8 shuffleTemp;

    if (modelHeader->flags & 0x80000000) {
        scrambledHeaderBytes = (u8 *)modelHeader;
        shuffleTable = x3_pxyHeaderShuffleTable;
        for (i = *modelHeader->fileSize - 1; i >= 16; i--) {
            j = (2121 * i - 909) * (i - 1) + 0x16253495;
            j = j - 1;
            j = j % i;
            if (scrambledHeaderBytes[i] && scrambledHeaderBytes[j] && j >= 16) {
                shuffleTemp = scrambledHeaderBytes[i];
                scrambledHeaderBytes[i] = scrambledHeaderBytes[j];
                scrambledHeaderBytes[j] = shuffleTemp;
            }
        }
        for (i = 4; i < (*modelHeader->fileSize >> 2); i++) {
            if (i * 4 >= *modelHeader->fileSize) {
                continue;
            }
            if (scrambledHeaderBytes[i * 4] || scrambledHeaderBytes[i * 4 + 1] || scrambledHeaderBytes[i * 4 + 2] ||
                scrambledHeaderBytes[i * 4 + 3]) {
                pairSwapTemp = scrambledHeaderBytes[i * 4 + shuffleTable.pairs[i % 8][0]];
                scrambledHeaderBytes[i * 4 + shuffleTable.pairs[i % 8][0]] =
                    scrambledHeaderBytes[i * 4 + shuffleTable.pairs[i % 8][1]];
                scrambledHeaderBytes[i * 4 + shuffleTable.pairs[i % 8][1]] = pairSwapTemp;
            }
        }
        modelHeader->flags &= 0x7fffffff;
    }
}

#define PXY_BATCH_MAX 256
#define PXY_OPAQUE_ENTRY_END 4096      /* end of the opaque draw-entry range */
#define PXY_TRANSLUCENT_ENTRY_END 6656 /* end of the translucent draw-entry range */
/* Bits of the per-part flag bytes (PxyDrawPacket.partFlags). */
#define PXY_PART_VISIBLE 0x80    /* set for every part when the model is entered */
#define PXY_PART_MERGED 0x40     /* translucent part already attached to the previous entry */
#define PXY_PART_CAMERA_MASK 0xF /* per-camera visibility bits of a part, tested for header flag 1 */

/* The depth-sort record of a model with header flags 0x1000, at header->sortEntryOffset, one per part matrix. */
typedef struct PxySortEntry {
    u8 unk00[0xC];
    s16 matrix; /* +0x0c */
    s16 key;    /* +0x0e */
} PxySortEntry;

typedef struct PxySortItem {
    Vector4Elements position;
    s16 start; /* +0x10 */
    s16 count;
    s16 key;
    s16 matrix;
    float depth; /* +0x18 */
    u8 unk1C[4];
} PxySortItem;

typedef struct PxySortGroup {
    int count;
    s16 start;      /* +0x04 */
    s16 entryCount; /* +0x06 */
    u8 unk08[8];
    PxySortItem items[32];   /* +0x10 */
    PxySortItem *sorted[32]; /* +0x410 */
} PxySortGroup;

typedef struct PxySortWork {
    PxySortGroup groups[8];
    int groupCount; /* +0x2480 */
    int entryCount;
    PxyDrawEntry *entries;     /* +0x2488 */
    PxySortItem *item;         /* +0x248c */
    PxySortGroup *group;       /* +0x2490 */
    int i;                     /* +0x2494 */
    PxySortEntry *sortEntries; /* +0x2498 */
    PxySortEntry *sortEntry;   /* +0x249c */
    int j;                     /* +0x24a0 */
    PxyDrawEntry *out;         /* +0x24a4 */
    PxySortItem **cursor;      /* +0x24a8 */
    PxySortItem *swapped;      /* +0x24ac */
    Matrix *matrixSet;         /* +0x24b0 */
    Matrix *matrices;          /* +0x24b4 */
    u8 unk24B8[8];
    float matrix[4][4];         /* +0x24c0 */
    Vector4 eye;                /* +0x2500 */
    PxyDrawEntry buffer[0x35E]; /* +0x2510 */
} PxySortWork;

/* Address of draw entry INDEX of ENTRIES, computed as an integer with the scaled index first. */
#define PXY_ENTRY_AT(entries, index) ((PxyDrawEntry *)((index) * sizeof(PxyDrawEntry) + (u32)(entries)))
#define PXY_HEADER_AT(header, offset) ((void *)((u8 *)(header) + (offset)))

void x3_pxyUpdateHeaderTracks(PxyModelHeader *header);
void x3_pxyCalcFogFactors(PxyModelHeader *header);
void x3_pxyCalcPartVisibility(PxyModelHeader *header);
void x3_pxySetupShadowProjector(PxyModelHeader *header);
void x3_pxyDrawSlotSortBatch(PxyDrawSlot *slot, PxyDrawPacket *packet);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);
void *x3_xglPacketCopy16(const void *data, unsigned int qwc);

/* Validates a "pxy" model, sets up its per-model state and queues its parts as draw batches; 1 when the model is
 * rejected. */
int x3_pxySubmitModel(PxyModelHeader *modelHeader) {
    XglCamera *camera;
    PxyDrawSlot *newSlot;
    PxyDrawSlot *slot;
    PxyRowBits vector;
    Vector4 direction;
    PxySortWork work;
    PxyDrawPacket *parentPacket;
    int i;
    float fadeFullDistance;
    float fadeZeroDistance;
    float fadeFactor;
    PxyDrawPacket *packet;
    PxyDrawPartRange *range;
    PxyDrawPartRange *translucentRange;
    PxyDrawEntry *entry;
    PxyDrawEntry *translucentEntry;
    PxyBatchTable *table;
    PxyBatch *batch;
    PxyBatchTable *translucentTable;
    PxyBatch *translucentBatch;
    PxySortWork *w;

    camera = x3_xglStudioSelectGetActiveCamera(pxyState.activeCameraIndex);
    newSlot = 0;
    slot = 0;
    pxyState.modelHiddenFlag = 0;
    if (camera == 0) {
        x3_pxyResetGlobals();
        return 1;
    }
    if (pxyState.batchedModelCount >= PXY_BATCH_MAX) {
        x3_pxyResetGlobals();
        return 1;
    }
    if (pxyState.batchTables[0].tail.count >= PXY_BATCH_MAX) {
        x3_pxyResetGlobals();
        return 1;
    }
    if ((u32)modelHeader & 0xF) {
        x3_pxyResetGlobals();
        return 1;
    }
    if (modelHeader == 0 || modelHeader->magic[0] != 'p' || modelHeader->magic[1] != 'x' ||
        modelHeader->magic[2] != 'y' || (int)(modelHeader->version * 10.0f) <= 0) {
        x3_pxyResetGlobals();
        return 1;
    }
    x3_pxyUnscrambleHeader(modelHeader);
    x3_pxyUpdateHeaderTracks(modelHeader);
    if ((modelHeader->flags & 0x40) && (pxyState.drawFlags & 2)) {
        pxyState.drawFlags |= 1;
    }
    if (((modelHeader->flags & 0x100) && (pxyState.drawFlags & 8)) || (pxyState.stateFlags3E4 & 8)) {
        pxyState.drawFlags |= 4;
    }
    if (modelHeader->flags & 0x800) {
        pxyState.drawFlags |= 0x8000;
    }
    if ((pxyState.drawFlags & 0x20) && !(pxyState.renderLevel & 0x100)) {
        pxyState.fogParams = pxyState.globalFogParams;
        pxyState.fogColor = pxyState.globalFogColor;
        pxyState.renderStatus |= 1;
    }
    if (modelHeader->flags & 0x400) {
        pxyState.renderStatus |= 0x1000;
    } else if (modelHeader->flags & 0x481) {
        pxyState.renderStatus |= 0x1000;
    }
    if (modelHeader->flags & 2) {
        if (pxyState.shadowMode == 1 || pxyState.shadowMode == 5 || pxyState.shadowMode == 4) {
            pxyState.renderLevel |= 0x80;
        }
    }
    if (pxyState.renderLevel & 0x10) {
        pxyState.frameMask = -1;
    }
    if (pxyState.drawFlags & 0x80) {
        pxyState.fogColor.vector.x = 0;
        pxyState.fogColor.vector.y = 0;
        pxyState.fogColor.vector.z = 0;
    }
    if (pxyState.drawFlags & 0x400) {
        pxyState.renderStatus |= 0x40000;
    }
    if (pxyState.renderStatus & 0x400) {
        pxyState.renderStatus |= 1;
        pxyState.fogColor.vector.x = 255.0f;
        pxyState.fogColor.vector.y = 255.0f;
        pxyState.fogColor.vector.z = 255.0f;
    }
    if (pxyState.currentLight->shadows[0].w == 0.0f) {
        vector.row.component[0] = pxyState.currentLight->directions[0][0];
        vector.row.component[2] = pxyState.currentLight->directions[0][2];
    } else {
        vector.row.component[0] = pxyState.currentLight->shadows[0].x;
        vector.row.component[2] = pxyState.currentLight->shadows[0].z;
    }
    if (vector.row.component[0] == 0.0f && vector.row.component[2] == 0.0f) {
        pxyState.renderStatus |= 0x20;
    }
    pxyState.batchedModelCount++;
    pxyState.modelHeader = modelHeader;
    pxyState.parts = PXY_HEADER_AT(modelHeader, modelHeader->partOffset);
    pxyState.partRanges = PXY_HEADER_AT(modelHeader, modelHeader->rangeOffset);
    pxyState.headerTable58 = PXY_HEADER_AT(modelHeader, modelHeader->offset58);
    pxyState.headerTable6C = PXY_HEADER_AT(modelHeader, modelHeader->geometryOffset);
    pxyState.headerTable3C = PXY_HEADER_AT(modelHeader, modelHeader->offset3C);
    pxyState.defaultPartMatrices = PXY_HEADER_AT(modelHeader, modelHeader->entryMatrixOffset);
    pxyState.defaultJointMatrices = PXY_HEADER_AT(modelHeader, modelHeader->offset70);
    pxyState.headerTable64 = PXY_HEADER_AT(modelHeader, modelHeader->jointMatrixOffset);
    pxyState.headerTable74 = PXY_HEADER_AT(modelHeader, modelHeader->offset74);
    pxyState.headerTable78 = PXY_HEADER_AT(modelHeader, modelHeader->offset78);
    if ((pxyState.renderStatus & 0x800) || (modelHeader->flags & 0x88)) {
        if (pxyState.renderStatus & 1) {
            pxyState.geometryFogFactors = x3_xglPacketReserve(modelHeader->geometryCount);
        }
    }
    pxyState.partVisibilityFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
    x3_xglVectorScaleXYZ(&pxyState.modelPosition, &pxyState.modelPosition, pxyState.modelScaleMax);
    memset(pxyState.partVisibilityFlags, PXY_PART_VISIBLE, modelHeader->partCount);
    if (pxyState.secondPartMask != 0) {
        pxyState.secondPartFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
        memset(pxyState.secondPartFlags, 0xFF, modelHeader->partCount);
    } else {
        pxyState.secondPartFlags = 0;
    }
    if (pxyState.partMatrices == 0) {
        pxyState.partMatrices = pxyState.defaultPartMatrices;
    }
    x3_xglMatrixInverse(pxyState.drawInverseMatrix.rows, pxyState.drawMatrix.rows);
    if ((pxyState.renderStatus & 0xE000) && pxyState.clipPlanes != 0) {
        vector.row = (Vector4Elements){{0.0f, 0.0f, 1.0f, 0.0f}};
        for (i = 0; i < pxyState.clipPlaneCount; i++) {
            pxyState.clipPlanes->plane[i].row.component[3] = 1.0f;
            x3_xglMatrixStackLoad(pxyState.drawInverseMatrix.rows);
            x3_xglMatrixStackMulVector(&pxyState.clipPlanes->plane[i].row.vector,
                                    &pxyState.clipPlanes->plane[i].row.vector);
            x3_xglMatrixStackRotY(pxyState.clipPlanes->angle[i].row.component[1]);
            x3_xglMatrixStackRotX(pxyState.clipPlanes->angle[i].row.component[0]);
            x3_xglMatrixStackMulVector(&vector.row.vector, &vector.row.vector);
            vector.row.component[3] = -(vector.row.component[0] * pxyState.clipPlanes->plane[i].row.component[0] +
                                        vector.row.component[1] * pxyState.clipPlanes->plane[i].row.component[1] +
                                        vector.row.component[2] * pxyState.clipPlanes->plane[i].row.component[2]);
            pxyState.clipPlanes->plane[i] = vector;
            pxyState.clipPlanes->angle[i].row.component[0] = pxyState.clipPlanes->angle[i].row.component[2];
            pxyState.clipPlanes->angle[i].row.component[1] = pxyState.clipPlanes->angle[i].row.component[3];
            pxyState.clipPlanes->angle[i].row.component[2] =
                pxyState.clipPlanes->angle[i].row.component[0] + pxyState.clipPlanes->angle[i].row.component[1];
        }
    }
    if (pxyState.parentHeader != 0) {
        int index;
        int remaining;

        index = pxyState.slotWriteIndex;
        remaining = PXY_SLOT_COUNT;
        do {
            if (--index < 0) {
                index = PXY_SLOT_COUNT - 1;
            }
            remaining--;
            if (pxyState.slots[index].packet != 0 && pxyState.slots[index].packet->header == pxyState.parentHeader) {
                slot = &pxyState.slots[index];
                parentPacket = slot->packet;
                pxyState.currentLight = parentPacket->light;
                pxyState.currentShadow = parentPacket->shadow;
                pxyState.shadowMatrix = parentPacket->shadowMatrix;
                if (pxyState.txyBlock == 0) {
                    pxyState.txyBlock = parentPacket->textureTable;
                }
                break;
            }
        } while (remaining > 0);
        x3_pxyCalcFogFactors(modelHeader);
    } else {
        newSlot = &pxyState.slots[pxyState.slotWriteIndex++];
        if (pxyState.slotWriteIndex >= PXY_SLOT_COUNT) {
            pxyState.slotWriteIndex = 0;
        }
        x3_pxyCalcModelBounds(modelHeader);
        x3_pxyCalcCameraVisibility();
        x3_pxyCalcFogFactors(modelHeader);
    }
    if ((pxyState.drawFlags & 0x80010) && (modelHeader->flags & 2)) {
        fadeFullDistance = 1073000.0f;
        fadeZeroDistance = 839000.0f;
        if (pxyState.fadeMetric < fadeZeroDistance) {
            pxyState.reflTransparency = 0;
            pxyState.fadeAlpha = 0;
        } else if (pxyState.fadeMetric < fadeFullDistance) {
            pxyState.reflTransparency *=
                1.0f - (fadeFullDistance - pxyState.fadeMetric) / (fadeFullDistance - fadeZeroDistance);
            pxyState.fadeAlpha *=
                1.0f - (fadeFullDistance - pxyState.fadeMetric) / (fadeFullDistance - fadeZeroDistance);
        }
        if (pxyState.renderLevel & 0x800) {
            pxyState.reflTransparency = 0;
        }
        if (pxyState.reflTransparency == 0.0f) {
            pxyState.renderLevel |= 0x800;
        }
    }
    if (pxyState.renderLevel & 0x1000) {
        float visibleDistance;
        float hiddenDistance;

        visibleDistance = 223000.0f;
        hiddenDistance = 209000.0f;
        fadeFactor = 1.0f;
        if (pxyState.fadeMetric < hiddenDistance) {
            fadeFactor = 0;
        } else if (pxyState.fadeMetric < visibleDistance) {
            fadeFactor *= 1.0f - (visibleDistance - pxyState.fadeMetric) / (visibleDistance - hiddenDistance);
        }
        if (fadeFactor <= 0.0f) {
            x3_pxyResetGlobals();
            return 0;
        }
        if (fadeFactor < 1.0f) {
            pxyState.renderStatus |= 4;
            pxyState.reflTransparency *= fadeFactor;
            pxyState.transparency *= fadeFactor;
            pxyState.mainAlpha *= fadeFactor;
            pxyState.fadeAlpha *= fadeFactor;
        }
    }
    if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
        x3_pxyCalcPartVisibility(modelHeader);
        if (modelHeader->geometryCount < 0x100 && pxyState.hideMask != 0) {
            int index;
            PxyPart *part;

            part = pxyState.parts;
            for (index = 0; index < modelHeader->partCount; index++, part++) {
                if (pxyState.hideMask->bits[(s16)(part->matrixIndex >> 5)] & (1 << (s16)(part->matrixIndex & 0x1F))) {
                    pxyState.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
                }
            }
        }
    }
    if ((modelHeader->flags & 0x80) && modelHeader->geometryCount < 0x100 && pxyState.secondPartMask != 0) {
        int index;
        PxyPart *part;

        part = pxyState.parts;
        for (index = 0; index < modelHeader->partCount; index++, part++) {
            u8 *mask = pxyState.secondPartMask;

            pxyState.secondPartFlags[index] = mask[part->matrixIndex];
            if (pxyState.secondPartFlags[index] == 0) {
                pxyState.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
            }
        }
    }
    if (modelHeader->nJointMatrix != 0 && pxyState.jointMatrices == 0) {
        pxyState.jointMatrices = pxyState.defaultJointMatrices;
    }
    if (pxyState.parentHeader == 0) {
        switch (pxyState.shadowMode) {
        case 1:
        case 4:
        case 5:
            if (!(modelHeader->flags & 1)) {
                x3_pxySetupShadowProjector(modelHeader);
            }
            break;
        case 3:
            pxyState.shadowMatrix = x3_xglPacketReserve(4);
            x3_xglMatrixUnit(pxyState.shadowMatrix);
            if (pxyState.currentLight->shadows[0].w == 0.0f) {
                direction.x = pxyState.currentLight->directions[0][0];
                direction.y = 2.0f;
                direction.z = pxyState.currentLight->directions[0][2];
                if (pxyState.drawFlags & 0x10) {
                    direction.y = pxyState.currentLight->directions[0][1];
                }
            } else {
                direction.x = pxyState.currentLight->shadows[0].x;
                direction.y = pxyState.currentLight->shadows[0].y;
                direction.z = pxyState.currentLight->shadows[0].z;
            }
            x3_xglVectorNormal(&direction, &direction);
            if (direction.y != 0.0f) {
                pxyState.shadowMatrix[1][0] = -direction.x / direction.y;
                pxyState.shadowMatrix[1][2] = -direction.z / direction.y;
            } else {
                pxyState.shadowMatrix[1][0] = 0;
                pxyState.shadowMatrix[1][2] = 0;
            }
            pxyState.shadowMatrix[1][1] = 0;
            pxyState.shadowMatrix[3][1] = pxyState.drawMatrix.rows[3][1] + 0.01f;
            pxyState.shadowMatrix[3][0] = -pxyState.drawMatrix.rows[3][1] * pxyState.shadowMatrix[1][0];
            pxyState.shadowMatrix[3][2] = -pxyState.drawMatrix.rows[3][1] * pxyState.shadowMatrix[1][2];
            pxyState.shadowMatrix[3][1] = pxyState.shadowPlaneHeight + 0.01f;
            pxyState.shadowMatrix[3][0] = -pxyState.shadowPlaneHeight * pxyState.shadowMatrix[1][0];
            pxyState.shadowMatrix[3][2] = -pxyState.shadowPlaneHeight * pxyState.shadowMatrix[1][2];
            break;
        case 2: break;
        }
    }
    packet = x3_xglPacketCopy16(&pxyState.renderStatus, 0x37);
    range = packet->ranges;
    translucentRange = &packet->ranges[1];
    entry = &pxyState.drawEntryTable[pxyState.opaqueEntryCursor];
    translucentEntry = &pxyState.drawEntryTable[pxyState.translucentEntryCursor];
    table = &pxyState.batchTables[0];
    batch = &table->batches[table->tail.count];
    translucentTable = &pxyState.batchTables[1];
    translucentBatch = &translucentTable->batches[translucentTable->tail.count];
    if (slot == 0) {
        batch->firstDrawEntry = pxyState.opaqueEntryCursor;
        batch->drawEntryCount = 0;
        batch->depth = x3_xglPointLength(&packet->center, &camera->travel.position) + pxyState.sortOffset;
        batch->batchFlags = packet->renderStatus;
        batch->unk10 = -1;
        batch->nextBatch = -1;
        batch->packet = packet;
        batch->translucent = translucentBatch;
        translucentBatch->firstDrawEntry = pxyState.translucentEntryCursor;
        translucentBatch->drawEntryCount = 0;
        translucentBatch->depth = 0;
        translucentBatch->batchFlags = packet->renderStatus;
        translucentBatch->unk10 = -1;
        translucentBatch->nextBatch = -1;
        translucentBatch->packet = packet;
    } else {
        batch = &table->batches[slot->batch];
        translucentBatch = &translucentTable->batches[slot->translucentBatch];
        translucentBatch->batchFlags |= 0x80000000;
        batch->batchFlags |= 0x400000;
        translucentBatch->batchFlags |= 0x400000;
        translucentBatch->batchFlags |= packet->renderStatus & 8;
        entry = &pxyState.drawEntryTable[batch->firstDrawEntry + batch->drawEntryCount];
        translucentEntry =
            &pxyState.drawEntryTable[translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount];
    }
    if ((pxyState.renderStatus & 0x8800) || (modelHeader->flags & 0x88)) {
        batch->batchFlags |= 0x40000000;
        translucentBatch->batchFlags |= 0x40000000;
    }
    if (modelHeader->flags & 0x40) {
        batch->batchFlags |= 0x4000000;
        translucentBatch->batchFlags |= 0x4000000;
    }
    if (modelHeader->flags & 0x100) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if (pxyState.stateFlags3E4 & 8) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if ((modelHeader->flags & 0x800) || (pxyState.renderStatus & 0x20000)) {
        batch->batchFlags |= 0x20000;
        translucentBatch->batchFlags |= 0x20000;
    }
    if (pxyState.renderLevel & 0x40) {
        batch->batchFlags |= 0x100000;
        translucentBatch->batchFlags |= 0x100000;
    }
    if (modelHeader->flags & 0x200) {
        batch->batchFlags |= 0x800000;
        translucentBatch->batchFlags |= 0x800000;
    }
    if (packet->geometryFogFactors != 0) {
        batch->batchFlags |= 0x80000000;
        translucentBatch->batchFlags |= 0x80000000;
    }
    if ((modelHeader->flags & 0x20) || (pxyState.renderStatus & 8)) {
        batch->batchFlags |= 0x8000000;
        translucentBatch->batchFlags |= 0x8000000;
    }
    if (!(packet->renderStatus & 4)) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        for (layer = 0; layer < modelHeader->layerCount; layer++) {
            part = &packet->parts[range->first];
            count = range->count;
            if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if ((modelHeader->flags & 1) && !(packet->partFlags[part->index] & PXY_PART_CAMERA_MASK)) {
                            continue;
                        }
                        if (batch->firstDrawEntry + batch->drawEntryCount >= PXY_OPAQUE_ENTRY_END) {
                            break;
                        }
                        entry->part = part;
                        (entry++)->packet = packet;
                        batch->drawEntryCount++;
                    }
                }
            }
        }
    }
    if (packet->renderStatus & 4) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        for (layer = 0; layer < modelHeader->layerCount; layer++) {
            part = &packet->parts[range->first];
            count = range->count;
            if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if (part->flags & 0x10) {
                            continue;
                        }
                        if ((modelHeader->flags & 1) && !(packet->partFlags[part->index] & PXY_PART_CAMERA_MASK)) {
                            continue;
                        }
                        if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                            PXY_TRANSLUCENT_ENTRY_END) {
                            break;
                        }
                        translucentEntry->part = part;
                        (translucentEntry++)->packet = packet;
                        translucentBatch->drawEntryCount++;
                    }
                }
            }
        }
    }
    if (!(packet->flags & 1)) {
        int layer;
        int count;
        int k;
        int m;
        PxyPart *part;

        if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
            for (layer = modelHeader->layerCount - 1; layer >= 0; layer--) {
                part = &packet->parts[translucentRange->first];
                if (modelHeader->flags & 0x200) {
                    for (k = 0; k < translucentRange->count; k++, part++) {
                        if (part->layer == layer) {
                            if (packet->partFlags[part->index] & PXY_PART_MERGED) {
                                continue;
                            }
                            if (((part->flags & 0x80) || !(part->flags & 0x40)) && !(part->flags & 0x200)) {
                                if (!(part->flags & 0x240)) {
                                    if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                                        continue;
                                    }
                                    if ((modelHeader->flags & 1) &&
                                        !(packet->partFlags[part->index] & PXY_PART_CAMERA_MASK)) {
                                        continue;
                                    }
                                }
                                if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                                    PXY_TRANSLUCENT_ENTRY_END) {
                                    break;
                                }
                                translucentEntry->part = part;
                                (translucentEntry++)->packet = packet;
                                translucentBatch->drawEntryCount++;
                                if (part->flags & 0x80) {
                                    for (m = k + 1; m < translucentRange->count; m++) {
                                        if (part[1].flags & 0x80) {
                                            break;
                                        }
                                        if (part[1].flags & 0x240) {
                                            if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                                                PXY_TRANSLUCENT_ENTRY_END) {
                                                break;
                                            }
                                            k++;
                                            part++;
                                            translucentEntry->part = part;
                                            (translucentEntry++)->packet = packet;
                                            packet->partFlags[part->index] |= PXY_PART_MERGED;
                                            translucentBatch->drawEntryCount++;
                                        } else {
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (packet->renderLevel & 2) {
                        break;
                    }
                } else {
                    count = translucentRange->count;
                    if (!(modelHeader->flags & 0x1000) || modelHeader->sortEntryOffset == 0) {
                        for (k = 0; k < count; k++, part++) {
                            if (part->layer == layer) {
                                if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                                    continue;
                                }
                                if ((modelHeader->flags & 1) &&
                                    !(packet->partFlags[part->index] & PXY_PART_CAMERA_MASK)) {
                                    continue;
                                }
                                if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                                    PXY_TRANSLUCENT_ENTRY_END) {
                                    break;
                                }
                                translucentEntry->part = part;
                                (translucentEntry++)->packet = packet;
                                translucentBatch->drawEntryCount++;
                            }
                        }
                    } else {
                        w = &work;
                        w->sortEntries = PXY_HEADER_AT(modelHeader, modelHeader->sortEntryOffset);
                        w->entryCount = 0;
                        w->group = w->groups;
                        w->entries = translucentEntry;
                        w->groupCount = 0;
                        w->group->count = 0;
                        w->item = w->group->items;
                        w->item->count = 0;
                        w->matrixSet = pxyState.globalMatrices;
                        w->matrices = pxyState.jointMatrices;
                        QuadwordCopyMatrix(w->matrix, pxyState.drawMatrix.rows);
                        QuadwordCopy(&w->eye, &camera->travel.position);
                        for (k = 0; k < count; k++, part++) {
                            if (part->layer == layer) {
                                if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                                    continue;
                                }
                                if ((modelHeader->flags & 1) &&
                                    !(packet->partFlags[part->index] & PXY_PART_CAMERA_MASK)) {
                                    continue;
                                }
                                if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                                    PXY_TRANSLUCENT_ENTRY_END) {
                                    break;
                                }
                                translucentEntry->part = part;
                                (translucentEntry++)->packet = packet;
                                translucentBatch->drawEntryCount++;
                                w->entryCount++;
                            }
                        }
                        for (w->i = 0; w->i < w->entryCount; w->i++) {
                            w->sortEntry = &w->sortEntries[w->entries[w->i].part->matrixIndex];
                            if (w->sortEntry->key >= 0) {
                                if (w->item->count == 0 || w->item->key != w->sortEntry->key) {
                                    if (w->item->count != 0) {
                                        w->item++;
                                        w->group->count++;
                                    }
                                    w->item->start = w->i;
                                    w->item->count = 1;
                                    w->item->key = w->sortEntry->key;
                                    w->item->matrix = w->sortEntry->matrix;
                                    QuadwordCopy(w->item, w->sortEntry);
                                } else {
                                    w->item->count++;
                                }
                                if (w->i == w->entryCount - 1) {
                                    w->group->count++;
                                    w->group++;
                                    w->groupCount++;
                                    w->group->count = 0;
                                    w->item = w->group->items;
                                    w->item->count = 0;
                                }
                            } else if (w->item->count != 0) {
                                w->group->count++;
                                w->group++;
                                w->groupCount++;
                                w->group->count = 0;
                                w->item = w->group->items;
                                w->item->count = 0;
                            }
                        }
                        w->group = w->groups;
                        for (w->i = 0; w->i < w->groupCount; w->i++, w->group++) {
                            w->item = w->group->items;
                            w->group->start = w->group->items[0].start;
                            w->group->entryCount = 0;
                            for (w->j = 0; w->j < w->group->count; w->j++, w->item++) {
                                w->group->entryCount += w->item->count;
                                w->group->sorted[w->j] = w->item;
                                w->item->position.component[3] = 1.0f;
                                if (w->item->matrix >= 0 && w->matrixSet != 0 && w->matrices != 0) {
                                    x3_xglMatrixStackLoad(w->matrix);
                                    x3_xglMatrixStackMul(w->matrices[w->item->matrix].rows);
                                    x3_xglMatrixStackMulVector(&w->item->position.vector, &w->item->position.vector);
                                    w->item->depth = x3_xglPointLength(&w->item->position.vector, &w->eye);
                                } else {
                                    x3_xglMatrixStackLoad(w->matrix);
                                    x3_xglMatrixStackMulVector(&w->item->position.vector, &w->item->position.vector);
                                    w->item->depth = x3_xglPointLength(&w->item->position.vector, &w->eye);
                                }
                            }
                            do {
                                w->swapped = 0;
                                w->cursor = w->group->sorted;
                                for (w->j = 0; w->j < w->group->count - 1; w->j++, w->cursor++) {
                                    if (w->cursor[0]->depth < w->cursor[1]->depth) {
                                        w->swapped = *w->cursor;
                                        *w->cursor = w->cursor[1];
                                        w->cursor[1] = w->swapped;
                                    }
                                }
                            } while (w->swapped != 0);
                            w->out = w->buffer;
                            w->cursor = w->group->sorted;
                            for (w->j = 0; w->j < w->group->count; w->j++, w->cursor++) {
                                memcpy(w->out, PXY_ENTRY_AT(w->entries, (*w->cursor)->start), (*w->cursor)->count * 8);
                                w->out += (*w->cursor)->count;
                            }
                            memcpy(PXY_ENTRY_AT(w->entries, w->group->start), w->buffer, w->group->entryCount * 8);
                        }
                    }
                }
            }
        }
    }
    x3_pxyDrawSlotSortBatch(newSlot, packet);
    pxyState.opaqueEntryCursor += batch->drawEntryCount;
    pxyState.translucentEntryCursor += translucentBatch->drawEntryCount;
    x3_pxyResetGlobals();
    return 0;
}

#define PXY_HIDE_MASK_GEOMETRY_MAX 0x100 /* the hide mask is applied to models with fewer geometries */
#define PXY_PACKET_QUADWORDS 0x37        /* render state words +0x300.. copied as the draw packet */

void x3_pxyDrawSlotAppendBatch(PxyDrawSlot *slot, PxyDrawPacket *packet);

/* Queues the parts of a "pxy" model as draw batches without the validation and lighting setup of pxySubmitModel;
 * 1 when the batch tables are full. */
/* Queues one model for drawing: loads its header tables into pxyState, copies the packet and writes the opaque and
 * translucent batches and their draw entries. Returns 1 without queuing when the batch tables are full, 0 otherwise. */
int x3_pxyModelEnqueue(PxyModelHeader *modelHeader) {
    XglCamera *camera;
    PxyDrawSlot *drawSlot;
    PxyDrawPacket *packet;
    PxyDrawPartRange *opaqueParts;
    PxyDrawPartRange *translucentParts;
    PxyDrawEntry *entry;
    PxyDrawEntry *translucentEntry;
    PxyBatchTable *table;
    PxyBatch *batch;
    PxyBatchTable *translucentTable;
    PxyBatch *translucentBatch;

    camera = x3_xglStudioSelectGetActiveCamera(pxyState.activeCameraIndex);
    drawSlot = 0;
    pxyState.modelHiddenFlag = 0;
    if (pxyState.batchedModelCount >= PXY_BATCH_MAX || pxyState.batchTables[0].tail.count >= PXY_BATCH_MAX) {
        x3_pxyResetGlobals();
        return 1;
    }
    x3_pxyUpdateHeaderTracks(modelHeader);
    if ((modelHeader->flags & 0x100) && (pxyState.drawFlags & 8)) {
        pxyState.drawFlags |= 4;
    }
    if (pxyState.renderLevel & 0x10) {
        pxyState.frameMask = -1;
    }
    if (pxyState.drawFlags & 0x80) {
        pxyState.fogColor.vector.x = 0;
        pxyState.fogColor.vector.y = 0;
        pxyState.fogColor.vector.z = 0;
    }
    if (pxyState.drawFlags & 0x400) {
        pxyState.renderStatus |= 0x40000;
    }
    pxyState.batchedModelCount++;
    pxyState.modelHeader = modelHeader;
    pxyState.parts = PXY_HEADER_AT(modelHeader, modelHeader->partOffset);
    pxyState.partRanges = PXY_HEADER_AT(modelHeader, modelHeader->rangeOffset);
    pxyState.headerTable58 = PXY_HEADER_AT(modelHeader, modelHeader->offset58);
    pxyState.headerTable6C = PXY_HEADER_AT(modelHeader, modelHeader->geometryOffset);
    pxyState.headerTable3C = PXY_HEADER_AT(modelHeader, modelHeader->offset3C);
    pxyState.defaultPartMatrices = PXY_HEADER_AT(modelHeader, modelHeader->entryMatrixOffset);
    pxyState.defaultJointMatrices = PXY_HEADER_AT(modelHeader, modelHeader->offset70);
    pxyState.headerTable64 = PXY_HEADER_AT(modelHeader, modelHeader->jointMatrixOffset);
    pxyState.headerTable74 = PXY_HEADER_AT(modelHeader, modelHeader->offset74);
    pxyState.headerTable78 = PXY_HEADER_AT(modelHeader, modelHeader->offset78);
    pxyState.partVisibilityFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
    x3_xglVectorScaleXYZ(&pxyState.modelPosition, &pxyState.modelPosition, pxyState.modelScaleMax);
    memset(pxyState.partVisibilityFlags, PXY_PART_VISIBLE, modelHeader->partCount);
    pxyState.partMatrices = pxyState.defaultPartMatrices;
    x3_xglMatrixInverse(pxyState.drawInverseMatrix.rows, pxyState.drawMatrix.rows);
    drawSlot = &pxyState.slots[pxyState.slotWriteIndex++];
    if (pxyState.slotWriteIndex >= PXY_SLOT_COUNT) {
        pxyState.slotWriteIndex = 0;
    }
    x3_pxyCalcModelBounds(modelHeader);
    x3_pxyCalcCameraVisibility();
    if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
        x3_pxyCalcPartVisibility(modelHeader);
        if (modelHeader->geometryCount < 0x100 && pxyState.hideMask != 0) {
            int index;
            PxyPart *part;

            part = pxyState.parts;
            for (index = 0; index < modelHeader->partCount; index++, part++) {
                if (pxyState.hideMask->bits[(s16)(part->matrixIndex >> 5)] & (1 << (s16)(part->matrixIndex & 0x1F))) {
                    pxyState.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
                }
            }
        }
    }
    packet = x3_xglPacketCopy16(&pxyState.renderStatus, PXY_PACKET_QUADWORDS);
    opaqueParts = packet->ranges;
    translucentParts = &packet->ranges[1];
    entry = &pxyState.drawEntryTable[pxyState.opaqueEntryCursor];
    translucentEntry = &pxyState.drawEntryTable[pxyState.translucentEntryCursor];
    table = &pxyState.batchTables[0];
    batch = &table->batches[table->tail.count];
    translucentTable = &pxyState.batchTables[1];
    translucentBatch = &translucentTable->batches[translucentTable->tail.count];
    batch->firstDrawEntry = pxyState.opaqueEntryCursor;
    batch->drawEntryCount = 0;
    batch->depth = x3_xglPointLength(&packet->center, &camera->travel.position) + pxyState.sortOffset;
    batch->batchFlags = packet->renderStatus;
    batch->unk10 = -1;
    batch->nextBatch = -1;
    batch->packet = packet;
    batch->translucent = translucentBatch;
    translucentBatch->firstDrawEntry = pxyState.translucentEntryCursor;
    translucentBatch->drawEntryCount = 0;
    translucentBatch->depth = 0;
    translucentBatch->batchFlags = packet->renderStatus;
    translucentBatch->unk10 = -1;
    translucentBatch->nextBatch = -1;
    translucentBatch->packet = packet;
    if (modelHeader->flags & 0x100) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if (pxyState.stateFlags3E4 & 8) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if (pxyState.renderLevel & 0x40) {
        batch->batchFlags |= 0x100000;
        translucentBatch->batchFlags |= 0x100000;
    }
    if ((modelHeader->flags & 0x20) || (pxyState.renderStatus & 8)) {
        batch->batchFlags |= 0x8000000;
        translucentBatch->batchFlags |= 0x8000000;
    }
    if (!(packet->renderStatus & 4)) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        for (layer = 0; layer < modelHeader->layerCount; layer++) {
            part = &packet->parts[opaqueParts->first];
            count = opaqueParts->count;
            if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if (batch->firstDrawEntry + batch->drawEntryCount >= PXY_OPAQUE_ENTRY_END) {
                            break;
                        }
                        entry->part = part;
                        (entry++)->packet = packet;
                        batch->drawEntryCount++;
                    }
                }
            }
        }
    }
    if (packet->renderStatus & 4) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        for (layer = 0; layer < modelHeader->layerCount; layer++) {
            part = &packet->parts[opaqueParts->first];
            count = opaqueParts->count;
            if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if (part->flags & 0x10) {
                            continue;
                        }
                        if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                            PXY_TRANSLUCENT_ENTRY_END) {
                            break;
                        }
                        translucentEntry->part = part;
                        (translucentEntry++)->packet = packet;
                        translucentBatch->drawEntryCount++;
                    }
                }
            }
        }
    }
    if (!(packet->flags & 1)) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        if (!(pxyState.renderStatus & 0x10) || (pxyState.renderStatus & 2)) {
            for (layer = modelHeader->layerCount - 1; layer >= 0; layer--) {
                part = &packet->parts[translucentParts->first];
                count = translucentParts->count;
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if (translucentBatch->firstDrawEntry + translucentBatch->drawEntryCount >=
                            PXY_TRANSLUCENT_ENTRY_END) {
                            break;
                        }
                        translucentEntry->part = part;
                        (translucentEntry++)->packet = packet;
                        translucentBatch->drawEntryCount++;
                    }
                }
            }
        }
    }
    x3_pxyDrawSlotAppendBatch(drawSlot, packet);
    pxyState.opaqueEntryCursor += batch->drawEntryCount;
    pxyState.translucentEntryCursor += translucentBatch->drawEntryCount;
    x3_pxyResetGlobals();
    return 0;
}

void x3_xglPacketAddRefFlagged(void *refDmaBytes, u32 qwc, u32 refControlBits);

/* Sends the queued entries of one group. */
void x3_pxyPlayEntryGroup(int group) {
    int i;
    PxyPacketRequest *entry;

    if ((pxyState.entryGroupMask & (1 << group)) != 0) {
        for (i = 0; i < pxyState.entryCount; i++) {
            entry = &pxyState.entryQueue[i];
            if (entry->groupBit == group) {
                x3_xglPacketAddRefFlagged(entry->packetData, entry->quadwordCount, entry->sendState);
            }
        }
    }
}

void x3_pxyPacketQueueAdPair(void *data, unsigned int qwc);

/* Sends the queued entries of one group whose send flag is filter: the entries of row PXY_SEND_ROW_AD_PAIRS through
 * pxyPacketQueueAdPair, the others by reference. */
void x3_pxyPlayEntryGroupFiltered(int group, int filter) {
    int i;
    PxyPacketRequest *entry;

    if ((pxyState.entryGroupMask & (1 << group)) != 0) {
        for (i = 0; i < pxyState.entryCount; i++) {
            entry = &pxyState.entryQueue[i];
            if (entry->groupBit == group) {
                if (entry->sendFlag == filter) {
                    if ((signed char)entry->row == PXY_SEND_ROW_AD_PAIRS) {
                        x3_pxyPacketQueueAdPair(entry->packetData, entry->quadwordCount);
                    } else {
                        x3_xglPacketAddRefFlagged(entry->packetData, entry->quadwordCount, entry->sendState);
                    }
                }
            }
        }
    }
}

/* Queues a direct packet with no send flag and no send state (nmlModelDirectSendFull). */
void x3_nmlModelDirectSend(int key, void *packetData, int qwc) {
    x3_nmlModelDirectSendFull(key, packetData, qwc, 0, 0);
}

/* Queues a direct packet with a send state (nmlModelDirectSendFull). */
void x3_nmlModelDirectSendWithState(s32 key, void *packetData, s32 qwc, s32 sendState) {
    x3_nmlModelDirectSendFull(key, packetData, qwc, 0, sendState);
}

/* Queues a direct packet with a send flag (nmlModelDirectSendFull). */
void x3_nmlModelDirectSendWithFlag(s32 key, void *packetData, s32 qwc, s32 sendFlag) {
    x3_nmlModelDirectSendFull(key, packetData, qwc, sendFlag, 0);
}

/* Appends a request to the entry queue: a copy of the packet unless bit 0 of key is set, else the packet itself.
 * The group is key % 12 / 2 and the row is key / 12. */
void x3_nmlModelDirectSendFull(int key, void *packetData, int qwc, int sendFlag, int sendState) {
    PxyPacketRequest *entry;

    if (pxyState.flushDoneFlag != 0) {
        return;
    }
    if (pxyState.entryCount < PXY_ENTRY_QUEUE_LIMIT) {
        entry = &pxyState.entryQueue[pxyState.entryCount];
        entry->quadwordCount = qwc;
        entry->sendFlag = sendFlag;
        if ((key & PXY_DIRECT_BY_REFERENCE) == 0) {
            entry->packetData = x3_xglPacketCopy16(packetData, qwc);
        } else {
            entry->packetData = packetData;
        }
        entry->groupBit = (key % PXY_SEND_KEY_ROW) >> 1;
        entry->row = key / PXY_SEND_KEY_ROW;
        entry->sendState = sendState;
        pxyState.entryGroupMask |= 1 << entry->groupBit;
        pxyState.entryCount++;
    }
}

int x3_pxyPacketExcludesPart(PxyDrawPacket *packet, PxyDrawWork *work);

/* Returns 1 when the packet has a part index list (partIndexList, ended by 0xFF) that does not contain the part of the
 * work record, 0 otherwise: the part is excluded from the packet. */
int x3_pxyPacketExcludesPart(PxyDrawPacket *packet, PxyDrawWork *work) {
    if (packet->partIndexList != 0) {
        int i;

        for (i = 0; i < 16; i++) {
            if (packet->partIndexList[i] == 0xFF) {
                break;
            }
            if (work->part->index == packet->partIndexList[i]) {
                return 0;
            }
        }
        return 1;
    }
    return 0;
}

#include "main/xgl_direct_queue.h"

/* ---- pxyDrawBatches ---- */
extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;

/* Per-pass values of the frame blur, copied to the stack (unsized: .rodata, not gp data): the scaffold .rodata images
 * at 0x541E78 (alphas 40, 48) and 0x541E80 (texel shifts 2, 1). */
typedef struct BlurPassValues {
    int value[2];
} BlurPassValues;

extern const BlurPassValues x3_pxyBlurPassAlphaTable[];
extern const BlurPassValues x3_gPxyBlurTexelShifts[];

const BlurPassValues x3_pxyBlurPassAlphaTable[] = {{40, 48}};

const BlurPassValues x3_gPxyBlurTexelShifts[] = {{2, 1}};

const char x3_gPxyFlushText[24] = "pxyFlush";

void x3_nmlPacketClrModelCache(void);
void x3_nmlPacketClrMatrixCache(void);
void x3_nmlPacketClrTextureCache(void);
void x3_pxyPacketSetSecondPass(s32 cacheValue);
void x3_pxyPacketUploadGifTemplates(s32 alternate);
float x3_xglPacketUsedPercentBySize(void);
float x3_xglPacketUsedPercentByCursor(void);
void x3_nmlPacketGsInit(void);
void x3_nmlPacketAddGsFlush(void);
void x3_nmlPacketAddGsFlushWide(void);

typedef struct XglPacket XglPacket;

typedef unsigned int XglQuadword __attribute__((mode(TI)));

extern PxyDrawEntry gPxyDrawEntryTable[];
void x3_pxyPacketUploadModelState(int mode, PxyDrawPacket *packet);
void x3_pxyPacketSelectMode(PxyDrawPacket *packet);
void x3_pxyPacketUploadBoneMatrices(void);
void x3_pxyPacketUploadMatrices(void);
void x3_pxyDrawPartData(void);
XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkOpenUpkCode(XglPacket *packet, unsigned int address, unsigned int format, unsigned int a3,
                          unsigned int a4);
void sceVif1PkAddUpkData128N(XglPacket *packet, const void *data, unsigned int count);
void sceVif1PkAddUpkData128(XglPacket *packet, XglQuadword data);
void sceVif1PkCloseUpkCode(XglPacket *packet);

/* Draws the shadow receivers (overlay models) of shadow `caster` with the shadow texture of the caster, at frameBase.
 */
void x3_pxyDrawShadowReceivers(int caster, u32 frameBase) {
    PxyDrawWork *drawWork;
    PxyDrawEntry *drawEntries;
    int overlayIndex;
    PxyDrawPacket *packet;
    PxyShadow *shadow;
    int savedPass;

    packet = pxyState.shadowBatches[caster]->packet;
    shadow = packet->shadow;
    savedPass = pxyState.drawPass;
    /* One pointer to the scratchpad block, set once; every access goes through it. */
    drawWork = pxyDrawWork;
    drawWork->frameBase = frameBase;
    drawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    {
        u64 *gifWrite;
        u64 *gifStart;
        int queueIndex;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        gifWrite = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        gifStart = gifWrite;
        GS_PUT(gifWrite, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
        GS_PUT(gifWrite, GS_FBA_1, 0);
        GS_PUT(gifWrite, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        GS_PUT(gifWrite, GS_CLAMP_1, shadow->clamp);
        GS_PUT(gifWrite, GS_TEX0_1, shadow->tex0);
        GS_PUT(gifWrite, GS_ALPHA_1, shadow->alphaData);
        x3_xglDirectQueueCount = queueIndex + (((u32)gifWrite - (u32)gifStart) >> 4);
    }
    x3_nmlPacketAddGsFlushWide();
    for (overlayIndex = 0; overlayIndex < pxyState.overlayBatchCount; overlayIndex++) {
        int pass;
        PxyVector clipPlane;
        XglPacket *shadowQueue;
        Matrix4 uploadMatrix;
        AlignedVector4 partBounds[2];
        AlignedVector4 position;
        AlignedVector4 sphere;
        Matrix4 partMatrix;

        drawWork->batch = pxyState.overlayBatches[overlayIndex];
        if ((pxyState.drawFlags & 0x10) && !(pxyState.drawFlags & 0x40000) &&
            (packet->shadowMode == 1 || packet->shadowMode == 4) && packet->lowerClipHeight < packet->upperClipHeight) {
            clipPlane.vector = (AlignedVector4){0.0f, -1.0f, 0.0f, 0.0f};
            clipPlane.vector.w =
                -(clipPlane.vector.x * packet->center.x + clipPlane.vector.y * packet->lowerClipHeight +
                  clipPlane.vector.z * packet->center.z);
            if (drawWork->batch->packet->planes == 0) {
                drawWork->batch->packet->planes = x3_xglPacketReserve(5);
            }
            drawWork->batch->packet->planes->plane[0] = clipPlane;
            drawWork->batch->packet->planes->plane[1] = clipPlane;
            clipPlane.vector = (AlignedVector4){0.0f, 1.0f, 0.0f, 0.0f};
            clipPlane.vector.w =
                -(clipPlane.vector.x * packet->center.x + clipPlane.vector.y * packet->upperClipHeight +
                  clipPlane.vector.z * packet->center.z);
            if (drawWork->batch->packet->planes == 0) {
                drawWork->batch->packet->planes = x3_xglPacketReserve(5);
            }
            drawWork->batch->packet->planes->plane[1] = clipPlane;
            drawWork->batch->packet->planeCount = 2;
            drawWork->batch->packet->renderStatus |= 0x4000;
        }
        x3_nmlPacketGsInit();
        {
            u64 *gifWrite;
            u64 *gifStart;
            int queueIndex;

            queueIndex = x3_xglDirectQueueCount;
            gifWrite = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
            gifStart = gifWrite;
            GS_PUT(gifWrite, GS_FRAME_1,
                   GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                drawWork->batch->packet->frameMask | 0xFF000000));
            GS_PUT(gifWrite, GS_FRAME_2,
                   GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                drawWork->batch->packet->frameMask | 0xFF000000));
            x3_xglDirectQueueCount = queueIndex + (((u32)gifWrite - (u32)gifStart) >> 4);
        }
        x3_nmlPacketAddGsFlush();
        for (pass = 0; pass < 2; pass++) {
            drawWork->lastPacket = drawWork->batch->packet;
            pxyState.drawPass = pass;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            if (pass != 0) {
                drawWork->batch = drawWork->batch->translucent;
            }
            if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == drawWork->batch->packet->camera) &&
                  drawWork->batch->packet->cameraMask[pxyState.camera] != 0)) {
                continue;
            }
            drawWork->batch->packet->renderStatus |= 0x20000000;
            x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 4, drawWork->batch->packet);
            x3_pxyPacketSelectMode(drawWork->batch->packet);
            shadowQueue = x3_xglPacketGetCurrent();
            x3_xglMatrixStackLoad(shadow->textureInverse.rows);
            x3_xglMatrixStackMul(drawWork->batch->packet->localMatrix);
            x3_xglMatrixStackSave(uploadMatrix);
            sceVif1PkCnt(shadowQueue, 0);
            sceVif1PkOpenUpkCode(shadowQueue, 0x39E, 0x6C, 1, 1);
            sceVif1PkAddUpkData128N(shadowQueue, uploadMatrix, 4);
            sceVif1PkCloseUpkCode(shadowQueue);
            sceVif1PkOpenUpkCode(shadowQueue, 0x3C3, 0x6C, 1, 1);
            sceVif1PkAddUpkData128(shadowQueue, shadow->uv.quadword);
            sceVif1PkCloseUpkCode(shadowQueue);
            x3_xglMatrixUnit(uploadMatrix);
            shadow->center.w = 1.0f;
            shadow->lighting.direction.w = 0;
            QuadwordCopy(uploadMatrix[3], &shadow->lighting.direction);
            uploadMatrix[0][3] = uploadMatrix[3][0];
            uploadMatrix[1][3] = uploadMatrix[3][1];
            uploadMatrix[2][3] = uploadMatrix[3][2];
            uploadMatrix[0][2] = shadow->center.x;
            uploadMatrix[1][2] = shadow->center.y;
            uploadMatrix[2][2] = shadow->center.z;
            uploadMatrix[0][0] = 128.0f / (packet->center.w * 2.0f);
            /* Two words of the uploaded matrix are integer flags, written through the Matrix view. */
            if (packet->shadowMode == 4) {
                ((Matrix *)uploadMatrix)->words[0][1] = 1;
            }
            ((Matrix *)uploadMatrix)->words[1][0] = 1;
            sceVif1PkOpenUpkCode(shadowQueue, 0x392, 0x6C, 1, 1);
            sceVif1PkAddUpkData128N(shadowQueue, uploadMatrix, 4);
            sceVif1PkCloseUpkCode(shadowQueue);
            /* The parts of this batch in the draw entry table. */
            drawEntries = gPxyDrawEntryTable;
            drawWork->entry = &drawEntries[drawWork->batch->firstDrawEntry];
            for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
                drawWork->packet = drawWork->entry->packet;
                drawWork->part = drawWork->entry->part;
                if (drawWork->packet->header->flags & 0x80) {
                    break;
                }
                if (x3_pxyPacketExcludesPart(packet, drawWork)) {
                    continue;
                }
                if (drawWork->part->flags & 0x1000) {
                    continue;
                }
                if (pxyState.drawFlags & 0x10) {
                    if (drawWork->part->flags & 0x200000) {
                        continue;
                    }
                    if (pxyState.shadowCasterMode == 2) {
                        if (pass != 0 && !(drawWork->part->flags & 0x20000)) {
                            continue;
                        }
                        if (pass == 0 && !(drawWork->part->flags & 0x20000) && (drawWork->part->flags & 0x10)) {
                            continue;
                        }
                    } else if (pxyState.shadowCasterMode == 1 && (drawWork->part->flags & 0x10)) {
                        continue;
                    }
                } else if (pxyState.shadowCasterMode == 1 && (drawWork->part->flags & 0x10)) {
                    continue;
                }
                if (!(pxyState.drawFlags & 0x400000)) {
                    if (pxyState.drawFlags & 0x10) {
                        Vu0AddVectorXYZ(&partBounds[0], &drawWork->part->boundsMax,
                                        drawWork->batch->packet->localMatrix[3]);
                        Vu0AddVectorXYZ(&partBounds[1], &drawWork->part->boundsMin,
                                        drawWork->batch->packet->localMatrix[3]);
                        if (shadow->min.x > partBounds[0].x || shadow->min.y > partBounds[0].y ||
                            shadow->min.z > partBounds[0].z || shadow->max.x < partBounds[1].x ||
                            shadow->max.y < partBounds[1].y || shadow->max.z < partBounds[1].z) {
                            continue;
                        }
                    } else {
                        clipPlane.vector = drawWork->part->sphere;
                        clipPlane.vector.w = 1.0f;
                        x3_xglVectorMulMat(&partBounds[0], drawWork->batch->packet->localMatrix, &clipPlane.vector);
                        if (shadow->min.x > partBounds[0].x + drawWork->part->sphere.w ||
                            shadow->min.y > partBounds[0].y + drawWork->part->sphere.w ||
                            shadow->min.z > partBounds[0].z + drawWork->part->sphere.w ||
                            shadow->max.x < partBounds[0].x - drawWork->part->sphere.w ||
                            shadow->max.y < partBounds[0].y - drawWork->part->sphere.w ||
                            shadow->max.z < partBounds[0].z - drawWork->part->sphere.w) {
                            continue;
                        }
                    }
                }
                drawWork->packet->renderStatus |= 0x20000000;
                x3_pxyPacketUploadBoneMatrices();
                if ((drawWork->batch->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                x3_pxyDrawPartData();
                drawWork->packet->renderStatus &= ~0x20000000;
                drawWork->lastPacket = drawWork->packet;
            }
            if (drawWork->i < drawWork->batch->drawEntryCount) {
                for (; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
                    Matrix *boneMatrix = &drawWork->entry->packet->boneMatrices[drawWork->entry->part->matrixIndex];
                    XglPacket *partQueue;

                    drawWork->packet = drawWork->entry->packet;
                    drawWork->part = drawWork->entry->part;
                    if (drawWork->part->flags & 0x1000) {
                        continue;
                    }
                    if (pxyState.drawFlags & 0x10) {
                        if (drawWork->part->flags & 0x200000) {
                            continue;
                        }
                        if (pxyState.shadowCasterMode == 2) {
                            if (pass != 0 && !(drawWork->part->flags & 0x20000)) {
                                continue;
                            }
                            if (pass == 0 && !(drawWork->part->flags & 0x20000) && (drawWork->part->flags & 0x10)) {
                                continue;
                            }
                        } else if (pxyState.shadowCasterMode == 1 && (drawWork->part->flags & 0x10)) {
                            continue;
                        }
                    } else if (pxyState.shadowCasterMode == 1 && (drawWork->part->flags & 0x10)) {
                        continue;
                    }
                    if (!(pxyState.drawFlags & 0x400000)) {
                        if (pxyState.drawFlags & 0x10) {
                            clipPlane.vector = drawWork->part->sphere;
                            clipPlane.vector.w = 1.0f;
                            x3_xglMatrixStackLoad(drawWork->entry->packet->localMatrix);
                            x3_xglMatrixStackMul(boneMatrix->rows);
                            x3_xglMatrixStackMulVector(&clipPlane.vector, &clipPlane.vector);
                            clipPlane.vector.w = drawWork->part->sphere.w;
                            if (shadow->min.x > clipPlane.vector.x + drawWork->part->sphere.w ||
                                shadow->min.y > clipPlane.vector.y + drawWork->part->sphere.w ||
                                shadow->min.z > clipPlane.vector.z + drawWork->part->sphere.w ||
                                shadow->max.x < clipPlane.vector.x - drawWork->part->sphere.w ||
                                shadow->max.y < clipPlane.vector.y - drawWork->part->sphere.w ||
                                shadow->max.z < clipPlane.vector.z - drawWork->part->sphere.w) {
                                continue;
                            }
                        } else {
                            sphere = drawWork->part->sphere;
                            sphere.w = 1.0f;
                            x3_xglVectorMulMat(&position, boneMatrix->rows, &sphere);
                            if (shadow->min.x > position.x + drawWork->part->sphere.w ||
                                shadow->min.y > position.y + drawWork->part->sphere.w ||
                                shadow->min.z > position.z + drawWork->part->sphere.w ||
                                shadow->max.x < position.x - drawWork->part->sphere.w ||
                                shadow->max.y < position.y - drawWork->part->sphere.w ||
                                shadow->max.z < position.z - drawWork->part->sphere.w) {
                                continue;
                            }
                        }
                    }
                    partQueue = x3_xglPacketGetCurrent();
                    x3_xglMatrixMul(partMatrix, shadow->textureInverse.rows, drawWork->packet->localMatrix);
                    x3_xglMatrixMul(partMatrix, partMatrix,
                                 drawWork->packet->boneMatrices[drawWork->part->matrixIndex].rows);
                    sceVif1PkCnt(partQueue, 0);
                    sceVif1PkOpenUpkCode(partQueue, 0x39E, 0x6C, 1, 1);
                    sceVif1PkAddUpkData128N(partQueue, partMatrix, 4);
                    sceVif1PkCloseUpkCode(partQueue);
                    sceVif1PkOpenUpkCode(partQueue, 0x3C3, 0x6C, 1, 1);
                    sceVif1PkAddUpkData128(partQueue, shadow->uv.quadword);
                    sceVif1PkCloseUpkCode(partQueue);
                    x3_xglMatrixMul(partMatrix, drawWork->packet->localMatrix,
                                 drawWork->packet->boneMatrices[drawWork->part->matrixIndex].rows);
                    x3_xglMatrixInverse(partMatrix, partMatrix);
                    shadow->center.w = 1.0f;
                    x3_xglVectorMulMat(&sphere, partMatrix, &shadow->center);
                    shadow->lighting.direction.w = 0;
                    x3_xglVectorMulMat((Vector4 *)partMatrix[3], partMatrix, &shadow->lighting.direction);
                    partMatrix[0][3] = partMatrix[3][0];
                    partMatrix[1][3] = partMatrix[3][1];
                    partMatrix[2][3] = partMatrix[3][2];
                    partMatrix[0][2] = sphere.x;
                    partMatrix[1][2] = sphere.y;
                    partMatrix[2][2] = sphere.z;
                    partMatrix[0][0] = 128.0f / (packet->center.w * 2.0f);
                    if (packet->shadowMode == 4) {
                        ((Matrix *)partMatrix)->words[0][1] = 1;
                    }
                    ((Matrix *)partMatrix)->words[1][0] = 1;
                    sceVif1PkOpenUpkCode(partQueue, 0x392, 0x6C, 1, 1);
                    sceVif1PkAddUpkData128N(partQueue, partMatrix, 4);
                    sceVif1PkCloseUpkCode(partQueue);
                    drawWork->packet->renderStatus |= 0x20000000;
                    x3_pxyPacketUploadBoneMatrices();
                    if ((drawWork->batch->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                        x3_pxyPacketUploadMatrices();
                    }
                    x3_pxyDrawPartData();
                    drawWork->packet->renderStatus &= ~0x20000000;
                    drawWork->lastPacket = drawWork->packet;
                }
            }
            drawWork->batch->packet->renderStatus &= ~0x20000000;
            if (pxyState.shadowCasterMode == 1) {
                break;
            }
        }
        if ((pxyState.drawFlags & 0x10) && (packet->shadowMode == 1 || packet->shadowMode == 4)) {
            drawWork->batch->packet->renderStatus &= ~0x4000;
        }
    }
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

void x3_nmlPacketSendCircleTexture(const void *indices, void *palette);
void x3_pxyDrawCircleShadowQuad(PxyDrawPacket *packet);

/* The circle shadows of the shadow batches in draw mode 2 that the current camera draws. */
void x3_pxyDrawCircleShadows(int frameBase) {
    int i;

    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    for (i = 0; i < pxyState.shadowBatchCount; i++) {
        PxyBatch *batch = pxyState.shadowBatches[i];

        if (batch->packet->renderStatus & 4) {
            batch = batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0 && batch->packet->shadowMode == 2)) {
            continue;
        }
        x3_pxyBuildFadeRamp(batch->packet->shadowAlpha * batch->packet->mainAlpha);
        x3_nmlPacketSendCircleTexture(&x3_pxyCircleShadowTexture, &x3_pxyCircleShadowClut);
        x3_pxyDrawCircleShadowQuad(batch->packet);
    }
}

void x3_pxyPacketQueueAlphaMsbSprite(int frameBuffer);
void x3_pxyPacketQueueShadowFade(int frameBuffer, PxyDrawPacket *packet);
void x3_pxyPacketQueueCameraScissor(void);

/* Height of the shadow texture page the casters are drawn into. */
#define PXY_SHADOW_PAGE_HEIGHT 64

/* The shadow casters of the current camera: each caster batch drawn into the texture page, softened, then its
 * shadow texture drawn (X2 pxyDrawShadowPass). */
void x3_pxyDrawShadowPass(u32 frameBase) {
    int i;
    int savedPass;
    int translucent;
    int frameBuffer;
    PxyDrawWork *drawWork;

    drawWork = pxyDrawWork;
    savedPass = pxyState.drawPass;
    drawWork->frameBase = frameBase;
    drawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    for (i = 0; i < pxyState.shadowBatchCount; i++) {
        translucent = 0;
        frameBuffer = x3_gRenderStateBlock.texture_base;
        drawWork->batch = pxyState.shadowBatches[i];
        drawWork->lastPacket = drawWork->batch->packet;
        if (drawWork->batch->packet->renderStatus & 4) {
            translucent = 1;
            drawWork->batch = drawWork->batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == drawWork->batch->packet->camera) &&
              (drawWork->batch->packet->renderStatus & 2) &&
              drawWork->batch->packet->cameraMask[pxyState.camera] != 0 &&
              (drawWork->batch->packet->shadowMode == 1 || drawWork->batch->packet->shadowMode == 5 ||
               drawWork->batch->packet->shadowMode == 4))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        pxyState.drawPass = translucent;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        x3_nmlPacketGsInit();
        {
            u64 *cursor;
            u64 *start;
            int queueIndex;

            queueIndex = x3_xglDirectQueueCount;
            cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
            start = cursor;
            GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
            GS_PUT(cursor, GS_FRAME_1,
                   GS_SET_FRAME(frameBuffer, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
            GS_PUT(cursor, GS_FRAME_2,
                   GS_SET_FRAME(frameBuffer, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFFFFFFFF));
            x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
        }
        x3_nmlPacketAddGsFlush();
        x3_nmlPacketGsInit();
        {
            u64 *cursor;
            u64 *start;
            int queueIndex;

            queueIndex = x3_xglDirectQueueCount;
            cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
            start = cursor;
            GS_PUT(cursor, GS_CLAMP_1, GS_SET_CLAMP(0, 0, 0, 0, 0, 0)); /* repeat in u and v */
            GS_PUT(cursor, GS_SCISSOR_1,
                   GS_SET_SCISSOR(0, x3_gRenderStateBlock.frame_width - 1, 0, PXY_SHADOW_PAGE_HEIGHT - 1));
            x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
        }
        x3_nmlPacketAddGsFlush();
        x3_pxyPacketQueueAlphaMsbSprite(frameBuffer);
        drawWork->batch->packet->renderStatus |= 0x10000000;
        x3_nmlPacketClrModelCache();
        x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 4, drawWork->batch->packet);
        x3_pxyPacketSelectMode(drawWork->batch->packet);
        drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
        for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
            drawWork->packet = drawWork->entry->packet;
            drawWork->part = drawWork->entry->part;
            drawWork->packet->renderStatus |= 0x10000000;
            x3_pxyPacketUploadBoneMatrices();
            if ((drawWork->batch->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            x3_pxyDrawPartData();
            drawWork->packet->renderStatus &= ~0x10000000;
            drawWork->lastPacket = drawWork->packet;
        }
        drawWork->batch->packet->renderStatus &= ~0x10000000;
        x3_pxyPacketQueueShadowFade(frameBuffer, drawWork->batch->packet);
        x3_pxyPacketQueueCameraScissor();
        x3_pxyDrawShadowReceivers(i, drawWork->frameBase);
    }
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

void x3_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase);
void x3_pxyModulateFrameByAlpha(int frameBase, float scale);

/* The mode 3 shadow casters of the current camera: the first one fills the frame alpha, then each caster batch is
 * drawn into the alpha bits only; at the end the frame is modulated by its alpha (X2 pxyDrawMode3Pass). The queue
 * accesses go through QUEUE_COUNT / QUEUE_BUFFER where the original's store order shows their alias sets. */
void x3_pxyDrawMode3Pass(u32 frameBase) {
    int batchIndex;
    int started;
    int savedPass;
    PxyDrawWork *drawWork;

    drawWork = pxyDrawWork;
    started = 0;
    savedPass = pxyState.drawPass;
    drawWork->frameBase = frameBase;
    drawWork->unk28 = 0;
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = QUEUE_COUNT;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    for (batchIndex = 0; batchIndex < pxyState.shadowBatchCount; batchIndex++) {
        int translucent;

        translucent = 0;
        drawWork->batch = pxyState.shadowBatches[batchIndex];
        drawWork->lastPacket = drawWork->batch->packet;
        if (drawWork->lastPacket->renderStatus & 4) {
            translucent = 1;
            drawWork->batch = drawWork->batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == drawWork->batch->packet->camera) &&
              drawWork->batch->packet->cameraMask[pxyState.camera] != 0 && drawWork->batch->packet->shadowMode == 3 &&
              drawWork->batch->packet->shadowMatrix != 0)) {
            continue;
        }
        if (!started) {
            x3_pxyFillFrameAlpha80(drawWork->batch->packet->frameMask, drawWork->frameBase);
            x3_nmlPacketGsInit();
            {
                u64 *cursor;
                u64 *start;
                int queueIndex;

                queueIndex = x3_xglDirectQueueCount;
                cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                start = cursor;
                GS_PUT(cursor, GS_FRAME_1,
                       GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                    0x00FFFFFF));
                GS_PUT(cursor, GS_FRAME_2,
                       GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                    0xFFFFFFFF));
                QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
            }
            x3_nmlPacketAddGsFlush();
            started = 1;
        }
        x3_nmlPacketGsInit();
        {
            u64 *cursor;
            u64 *start;
            int queueIndex;

            queueIndex = x3_xglDirectQueueCount;
            cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
            start = cursor;
            GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
            QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
        }
        x3_nmlPacketAddGsFlush();
        drawWork->batch->packet->renderStatus |= 0x01000000;
        x3_pxyPacketSetSecondPass(0);
        x3_nmlPacketClrModelCache();
        x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 0x01000000, drawWork->batch->packet);
        x3_pxyPacketSelectMode(drawWork->batch->packet);
        pxyState.drawPass = translucent;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
        for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
            drawWork->packet = drawWork->entry->packet;
            drawWork->part = drawWork->entry->part;
            if (drawWork->packet->shadowMatrix == 0) {
                continue;
            }
            drawWork->packet->renderStatus |= 0x01000000;
            x3_pxyPacketUploadBoneMatrices();
            if ((drawWork->batch->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            x3_pxyDrawPartData();
            drawWork->packet->renderStatus &= ~0x01000000;
            drawWork->lastPacket = drawWork->packet;
        }
        drawWork->batch->packet->renderStatus &= ~0x01000000;
    }
    if (started) {
        x3_nmlPacketGsInit();
        {
            u64 *cursor;
            u64 *start;
            int queueIndex;

            queueIndex = x3_xglDirectQueueCount;
            cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
            start = cursor;
            GS_PUT(cursor, GS_FBA_1, 0);
            GS_PUT(cursor, GS_FRAME_1,
                   GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
            GS_PUT(cursor, GS_FRAME_2,
                   GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                0xFF000000));
            QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
        }
        x3_nmlPacketAddGsFlush();
        x3_pxyModulateFrameByAlpha(drawWork->frameBase, 1.0f);
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

void x3_nmlPacketSendScreenSampleState(void);

/* The screen-sampled parts of a batch (packet renderStatus 0x1000): the shown frame is copied into the texture
 * page first, then the parts with flag 0x8000 are drawn sampling it (X2 pxyDrawScreenSampledParts). The first
 * queue block reads the buffer pointer through QUEUE_BUFFER, as the original's store order shows. */
void x3_pxyDrawScreenSampledParts(PxyBatch *batch, u32 frameBase) {
    PxyDrawWork *drawWork;

    drawWork = pxyDrawWork;
    drawWork->cameraBit = 1 << pxyState.camera;
    drawWork->batch = batch;
    drawWork->frameBase = frameBase;
    drawWork->unk28 = 0;
    if (!(drawWork->batch->packet->renderStatus & 0x1000)) {
        return;
    }
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(
            cursor, GS_FRAME_1,
            GS_SET_FRAME(x3_gRenderStateBlock.texture_base, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(cursor, GS_TEXFLUSH, 0);
        GS_PUT(cursor, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
        GS_PUT(cursor, GS_TEX0_1,
               GS_SET_TEX0(x3_gRenderStateBlock.display_buffer_base << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
        GS_PUT(cursor, GS_CLAMP_1, 0);
        GS_PUT(cursor, GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
        GS_PUT(cursor, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
        GS_PUT(cursor, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
        /* A 128 x 128 sprite at the GS origin (0x800), vertically centred on the frame, sampling the whole frame. */
        GS_PUT(cursor, GS_UV, 0);
        GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ(0x800 << 4, (0x880 - (s16)(x3_gRenderStateBlock.frame_height / 2)) << 4, 0));
        GS_PUT(cursor, GS_UV, GS_SET_UV(x3_gRenderStateBlock.frame_width << 4, x3_gRenderStateBlock.frame_height << 4));
        GS_PUT(cursor, GS_XYZF2, GS_SET_XYZ(0x880 << 4, (0x900 - (s16)(x3_gRenderStateBlock.frame_height / 2)) << 4, 0));
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(x3_gRenderStateBlock.display_buffer_base, x3_gRenderStateBlock.frame_width / 64,
                            x3_gRenderStateBlock.psm, 0));
        GS_PUT(cursor, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlushWide();
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketClrModelCache();

    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            (u32)drawWork->batch->packet->frameMask));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            drawWork->batch->packet->frameMask | 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketUploadModelState(0x1000, drawWork->batch->packet);
    x3_pxyPacketSelectMode(drawWork->batch->packet);
    drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
    x3_nmlPacketSendScreenSampleState();
    for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
        u32 status;

        drawWork->packet = drawWork->entry->packet;
        drawWork->part = drawWork->entry->part;
        status = drawWork->entry->packet->renderStatus & 1;
        drawWork->entry->packet->renderStatus &= ~1;
        x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
        drawWork->entry->packet->renderStatus |= status;
        if (!(drawWork->part->flags & 0x8000)) {
            continue;
        }
        if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
            continue;
        }
        if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
            x3_pxyPacketUploadMatrices();
        }
        x3_pxyPacketUploadBoneMatrices();
        x3_pxyDrawPartData();
    }

    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrTextureCache();
}

/* A secondPartFlags byte of a part that has no second part. */
#define PXY_SECOND_PART_NONE 0xFF

void x3_pxyPacketUploadTextureFog(void);
void x3_pxyPacketUploadFlagsAndFade(int translucent);

/* The z-write parts of a translucent batch (batch flags 0x08000008), drawn in the translucent pass with every
 * frame bit masked. */
void x3_pxyDrawZwriteParts(PxyBatch *batch, u32 frameBase) {
    PxyDrawWork *drawWork;

    drawWork = pxyDrawWork;
    drawWork->cameraBit = 1 << pxyState.camera;
    drawWork->lastPacket = 0;
    drawWork->batch = batch;
    drawWork->frameBase = frameBase;
    drawWork->batchFlags = drawWork->batch->batchFlags;
    drawWork->unk28 = 0;
    if (!(drawWork->batchFlags & 0x08000008) || pxyState.drawPass != 1) {
        return;
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, -1));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, -1));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketUploadModelState(8, drawWork->batch->packet);
    x3_pxyPacketSelectMode(drawWork->batch->packet);
    drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
    for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
        drawWork->packet = drawWork->entry->packet;
        drawWork->part = drawWork->entry->part;
        if (drawWork->packet->secondPartFlags != 0 &&
            drawWork->packet->secondPartFlags[drawWork->part->index] != PXY_SECOND_PART_NONE) {
            continue;
        }
        if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
            continue;
        }
        if (!(drawWork->packet->renderStatus & 0x8) && !(drawWork->part->flags & 0x2)) {
            continue;
        }
        if (drawWork->part->flags & 0x100000) {
            continue;
        }
        if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
            x3_pxyPacketUploadTextureFog();
        }
        x3_pxyPacketUploadBoneMatrices();
        if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
            x3_pxyPacketUploadMatrices();
        }
        if (drawWork->batchFlags & 0x80000000) {
            x3_pxyPacketUploadFlagsAndFade(drawWork->packet->renderStatus & 4);
        }
        x3_pxyDrawPartData();
        drawWork->lastPacket = drawWork->packet;
    }
    x3_nmlPacketGsInit();
    {
        u64 *start;
        u64 *cursor;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_nmlPacketClrModelCache();
}

void x3_pxyPacketUploadPartStyle(void);
void x3_pxyPacketSetAlphaRef(s32 index);

/* Alpha reference of the frame mask pass, then the default one. */
#define PXY_FRAME_MASK_ALPHA_REF 64
#define PXY_DEFAULT_ALPHA_REF 117

/* The parts of a batch with part flag 0x10 (not 0x800), drawn depth only: every frame bit is masked when the pxy flag
 * 0x800 is set. */
void x3_pxyDrawFrameMaskParts(PxyBatch *batch, u32 frameBase) {
    PxyDrawWork *drawWork;

    drawWork = pxyDrawWork;
    drawWork->cameraBit = 1 << pxyState.camera;
    drawWork->lastPacket = 0;
    drawWork->batch = batch;
    drawWork->frameBase = frameBase;
    drawWork->unk28 = 0;
    if (!(pxyState.drawFlags & 0x800)) {
        return;
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(
            cursor, GS_FRAME_1,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFFFFFFFF));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFFFFFFFF));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketSetAlphaRef(PXY_FRAME_MASK_ALPHA_REF);
    x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 4, drawWork->batch->packet);
    x3_pxyPacketSelectMode(drawWork->batch->packet);
    drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
    for (drawWork->i = 0; drawWork->i < drawWork->batch->drawEntryCount; drawWork->i++, drawWork->entry++) {
        drawWork->packet = drawWork->entry->packet;
        drawWork->part = drawWork->entry->part;
        if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
            continue;
        }
        if (!(drawWork->part->flags & 0x10)) {
            continue;
        }
        if (drawWork->part->flags & 0x800) {
            continue;
        }
        if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
            x3_pxyPacketUploadTextureFog();
        }
        x3_pxyPacketUploadBoneMatrices();
        if ((drawWork->batch->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
            x3_pxyPacketUploadMatrices();
        }
        if (drawWork->batch->batchFlags & 0x80000000) {
            x3_pxyPacketUploadFlagsAndFade(drawWork->packet->renderStatus & 4);
        }
        x3_pxyPacketUploadPartStyle();
        x3_pxyDrawPartData();
        drawWork->lastPacket = drawWork->packet;
    }
    x3_nmlPacketGsInit();
    {
        u64 *start;
        u64 *cursor;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketSetAlphaRef(PXY_DEFAULT_ALPHA_REF);
    x3_nmlPacketClrMatrixCache();
}

void x3_pxyFrameClearAlphaMsb(int frameMask, u32 frameBase);
void x3_pxyFrameOpenDepthByAlphaMsb(int frameMask, u32 frameBase);

/* Draws the entries of `batch` in draw mode `mode` into the frame at frameBase; `frameMask` is or-ed into the FRAME
 * write mask of the batch (X2 pxyDrawBatch). A part is drawn only in the modes its flags select: flag 4 parts in mode 1
 * and only there, flag 0x2000 parts in mode 2, and hidden-capable parts (packet 0x20000 or part 0x10000) in mode 4;
 * mode 3 stops at the first entry unless the batch has flag 0x100000. Parts with flag 0x4000 write their own FRAME
 * masks, parts with flag 0x80000 draw with render status bit 0 cleared. The queue blocks read the index plainly
 * and the buffer pointer and the count update through QUEUE_BUFFER / QUEUE_COUNT, as the original's store
 * order shows. */
void x3_pxyDrawBatch(int mode, PxyBatch *batch, u32 frameBase, int frameMask) {
    PxyDrawWork *drawWork;
    int renderBit;

    drawWork = pxyDrawWork;
    renderBit = 0;
    drawWork->cameraBit = 1 << pxyState.camera;
    drawWork->lastPacket = 0;
    drawWork->batch = batch;
    drawWork->mode = mode;
    drawWork->frameBase = frameBase;
    drawWork->frameMask = frameMask;
    drawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            drawWork->frameMask | drawWork->batch->packet->frameMask));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            drawWork->frameMask | drawWork->batch->packet->frameMask | 0xFF000000));
        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 4, drawWork->batch->packet);
    x3_pxyPacketSelectMode(drawWork->batch->packet);
    if ((drawWork->batch->batchFlags & 0x6920000) || (drawWork->batch->packet->flags & 8)) {
        drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
        drawWork->count = drawWork->batch->drawEntryCount;
        drawWork->batchFlags = drawWork->batch->batchFlags;
        drawWork->mode = mode;
        for (drawWork->i = 0; drawWork->i < drawWork->count; drawWork->i++, drawWork->entry++) {
            drawWork->unk28 = 0;
            drawWork->packet = drawWork->entry->packet;
            drawWork->part = drawWork->entry->part;
            drawWork->partFlags = drawWork->part->flags;
            drawWork->packetFlags = drawWork->packet->renderStatus;
            if (drawWork->packet->secondPartFlags != 0 &&
                drawWork->packet->secondPartFlags[drawWork->part->index] != PXY_SECOND_PART_NONE) {
                continue;
            }
            if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
                continue;
            }
            if ((drawWork->mode == 1) ^ ((drawWork->partFlags & 4) != 0)) {
                continue;
            }
            if (drawWork->mode == 2) {
                if (!(drawWork->partFlags & 0x2000) && !(drawWork->batch->packet->flags & 8)) {
                    continue;
                }
            } else if (drawWork->partFlags & 0x2000) {
                continue;
            }
            if (drawWork->mode == 3 && !(drawWork->batchFlags & 0x100000)) {
                break;
            }
            if (drawWork->packet->secondPartBitMask != 0) {
                if (drawWork->mode != 4 &&
                    !(drawWork->packet->secondPartBitMask->bits[(s16)(drawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(drawWork->part->matrixIndex & 0x1F))) &&
                    ((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000))) {
                    continue;
                }
                if (drawWork->mode == 4 &&
                    ((drawWork->packet->secondPartBitMask->bits[(s16)(drawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(drawWork->part->matrixIndex & 0x1F))) ||
                     !((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000)))) {
                    continue;
                }
            } else if ((drawWork->mode == 4) ^
                       (((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000)) != 0)) {
                continue;
            }
            if (pxyState.drawPass != 0 && (drawWork->partFlags & 0x80)) {
                x3_pxyFrameClearAlphaMsb(drawWork->batch->packet->frameMask, drawWork->frameBase);
            }
            if (drawWork->partFlags & 0x4000) {
                if (!(drawWork->partFlags & 0x1000)) {
                    x3_nmlPacketGsInit();
                    {
                        u64 *cursor;
                        u64 *start;
                        int queueIndex;

                        queueIndex = x3_xglDirectQueueCount;
                        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                        start = cursor;
                        GS_PUT(cursor, GS_FRAME_1,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        GS_PUT(cursor, GS_FRAME_2,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                    }
                    x3_nmlPacketAddGsFlush();
                    drawWork->unk28 = 1;
                } else {
                    x3_nmlPacketGsInit();
                    {
                        u64 *cursor;
                        u64 *start;
                        int queueIndex;

                        queueIndex = x3_xglDirectQueueCount;
                        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                        start = cursor;
                        GS_PUT(cursor, GS_FRAME_1,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFF000000));
                        GS_PUT(cursor, GS_FRAME_2,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                    }
                    x3_nmlPacketAddGsFlush();
                }
            } else if ((drawWork->partFlags & 0x200) && (drawWork->partFlags & 0x1000)) {
                continue;
            }
            if (drawWork->partFlags & 0x40) {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FBA_1, 1);
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            } else {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FBA_1, pxyState.alphaCorrectionFlag);
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            }
            if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
                x3_pxyPacketUploadTextureFog();
            }
            x3_pxyPacketUploadBoneMatrices();
            if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            if (drawWork->batchFlags & 0x80000000) {
                x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
            }
            if (drawWork->part->flags & 0x80000) {
                u32 status;

                status = drawWork->packet->renderStatus;
                renderBit = status & 1;
                if (renderBit) {
                    drawWork->packet->renderStatus = status & ~1;
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                }
            }
            x3_pxyPacketUploadPartStyle();
            x3_pxyDrawPartData();
            if (drawWork->partFlags & 0x4000) {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FRAME_1,
                           GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                        (u32)drawWork->batch->packet->frameMask));
                    GS_PUT(cursor, GS_FRAME_2,
                           GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                        drawWork->batch->packet->frameMask | 0xFF000000));
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            }
            if (pxyState.drawPass != 0 && (drawWork->partFlags & 0x100)) {
                x3_pxyFrameOpenDepthByAlphaMsb(drawWork->batch->packet->frameMask, drawWork->frameBase);
            }
            if (renderBit) {
                drawWork->packet->renderStatus |= 1;
                x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                renderBit = 0;
            }
            drawWork->lastPacket = drawWork->packet;
        }
    } else {
        drawWork->entry = &gPxyDrawEntryTable[drawWork->batch->firstDrawEntry];
        drawWork->count = drawWork->batch->drawEntryCount;
        drawWork->batchFlags = drawWork->batch->batchFlags;
        if (drawWork->batchFlags & 0xC0400000) {
            for (drawWork->i = 0; drawWork->i < drawWork->count; drawWork->i++, drawWork->entry++) {
                drawWork->packet = drawWork->entry->packet;
                drawWork->part = drawWork->entry->part;
                if (drawWork->packet->secondPartFlags != 0 &&
                    drawWork->packet->secondPartFlags[drawWork->part->index] != PXY_SECOND_PART_NONE) {
                    continue;
                }
                if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
                    continue;
                }
                if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                if (drawWork->batchFlags & 0x80000000) {
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packet->renderStatus & 4);
                }
                if (drawWork->part->flags & 0x80000) {
                    u32 status;

                    status = drawWork->packet->renderStatus;
                    renderBit = status & 1;
                    if (renderBit) {
                        drawWork->packet->renderStatus = status & ~1;
                        x3_pxyPacketUploadFlagsAndFade(status & 4);
                    }
                }
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
                if (renderBit) {
                    drawWork->packet->renderStatus |= 1;
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                    renderBit = 0;
                }
                drawWork->lastPacket = drawWork->packet;
            }
        } else {
            for (drawWork->i = 0; drawWork->i < drawWork->count; drawWork->i++, drawWork->entry++) {
                drawWork->packet = drawWork->entry->packet;
                drawWork->part = drawWork->entry->part;
                if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
                    continue;
                }
                if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
            }
        }
    }
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_nmlPacketClrMatrixCache();
}

s32 x3_pxyPacketGetSecondPass(void);
void x3_pxyPacketUploadFlagsWithStrength(int translucent, int secondPart);

/* Draws the entries of `batch` in draw mode `mode` into the frame at frameBase; `frameMask` is or-ed into the FRAME
 * write mask of the batch; the second part pass of pxyDrawBatch. A part is drawn only in the modes its flags select:
 * flag 4 parts in mode 1 and only there, flag 0x2000 parts in mode 2, and hidden-capable parts (packet 0x20000 or part
 * 0x10000) in mode 4; mode 3 stops at the first entry unless the batch has flag 0x100000. Parts with flag 0x4000 write
 * their own FRAME masks, parts with flag 0x80000 draw with render status bit 0 cleared. Only parts that have a second
 * part are drawn, each with the cache value 1 and the second part's state uploaded (pxyPacketUploadFlagsWithStrength).
 * The queue blocks are written as in pxyDrawBatch. */
void x3_pxyDrawBatchPass(int mode, PxyBatch *batch, u32 frameBase, int frameMask) {
    PxyDrawWork *drawWork;
    int renderBit;

    drawWork = pxyDrawWork;
    renderBit = 0;
    drawWork->cameraBit = 1 << pxyState.camera;
    drawWork->lastPacket = 0;
    drawWork->batch = batch;
    drawWork->mode = mode;
    drawWork->frameBase = frameBase;
    drawWork->frameMask = frameMask;
    drawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            drawWork->frameMask | drawWork->batch->packet->frameMask));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                            drawWork->frameMask | drawWork->batch->packet->frameMask | 0xFF000000));
        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_pxyPacketUploadModelState(drawWork->batch->packet->renderStatus & 4, drawWork->batch->packet);
    x3_pxyPacketSelectMode(drawWork->batch->packet);
    if (drawWork->batch->batchFlags & 0x6920000) {
        drawWork->entry = &pxyState.drawEntryTable[drawWork->batch->firstDrawEntry];
        drawWork->count = drawWork->batch->drawEntryCount;
        drawWork->batchFlags = drawWork->batch->batchFlags;
        drawWork->mode = mode;
        for (drawWork->i = 0; drawWork->i < drawWork->count; drawWork->i++, drawWork->entry++) {
            drawWork->unk28 = 0;
            drawWork->packet = drawWork->entry->packet;
            drawWork->part = drawWork->entry->part;
            drawWork->partFlags = drawWork->part->flags;
            drawWork->packetFlags = drawWork->packet->renderStatus;
            if (drawWork->packet->secondPartFlags == 0 ||
                drawWork->packet->secondPartFlags[drawWork->part->index] == PXY_SECOND_PART_NONE) {
                continue;
            }
            if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
                continue;
            }
            if ((drawWork->mode == 1) ^ ((drawWork->partFlags & 4) != 0)) {
                continue;
            }
            if ((drawWork->mode == 2) ^ ((drawWork->partFlags & 0x2000) != 0)) {
                continue;
            }
            if (drawWork->mode == 3 && !(drawWork->batchFlags & 0x100000)) {
                break;
            }
            if (drawWork->packet->secondPartBitMask != 0) {
                if (drawWork->mode != 4 &&
                    !(drawWork->packet->secondPartBitMask->bits[(s16)(drawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(drawWork->part->matrixIndex & 0x1F))) &&
                    ((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000))) {
                    continue;
                }
                if (drawWork->mode == 4 &&
                    ((drawWork->packet->secondPartBitMask->bits[(s16)(drawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(drawWork->part->matrixIndex & 0x1F))) ||
                     !((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000)))) {
                    continue;
                }
            } else if ((drawWork->mode == 4) ^
                       (((drawWork->packetFlags & 0x20000) || (drawWork->partFlags & 0x10000)) != 0)) {
                continue;
            }
            if (pxyState.drawPass != 0 && (drawWork->partFlags & 0x80)) {
                x3_pxyFrameClearAlphaMsb(drawWork->batch->packet->frameMask, drawWork->frameBase);
            }
            if (drawWork->partFlags & 0x4000) {
                if (!(drawWork->partFlags & 0x1000)) {
                    x3_nmlPacketGsInit();
                    {
                        u64 *cursor;
                        u64 *start;
                        int queueIndex;

                        queueIndex = x3_xglDirectQueueCount;
                        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                        start = cursor;
                        GS_PUT(cursor, GS_FRAME_1,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        GS_PUT(cursor, GS_FRAME_2,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                    }
                    x3_nmlPacketAddGsFlush();
                    drawWork->unk28 = 1;
                } else {
                    x3_nmlPacketGsInit();
                    {
                        u64 *cursor;
                        u64 *start;
                        int queueIndex;

                        queueIndex = x3_xglDirectQueueCount;
                        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                        start = cursor;
                        GS_PUT(cursor, GS_FRAME_1,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFF000000));
                        GS_PUT(cursor, GS_FRAME_2,
                               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64,
                                            x3_gRenderStateBlock.psm, 0xFFFFFFFF));
                        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                    }
                    x3_nmlPacketAddGsFlush();
                }
            } else if ((drawWork->partFlags & 0x200) && (drawWork->partFlags & 0x1000)) {
                continue;
            }
            if (drawWork->partFlags & 0x40) {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FBA_1, 1);
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            } else {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FBA_1, pxyState.alphaCorrectionFlag);
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            }
            if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
                x3_pxyPacketUploadTextureFog();
            }
            x3_pxyPacketUploadBoneMatrices();
            if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            if (drawWork->batchFlags & 0x80000000) {
                x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
            }
            if (drawWork->part->flags & 0x80000) {
                u32 status;

                status = drawWork->packet->renderStatus;
                renderBit = status & 1;
                if (renderBit) {
                    drawWork->packet->renderStatus = status & ~1;
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                }
            }
            x3_pxyPacketGetSecondPass();
            x3_pxyPacketSetSecondPass(1);
            x3_pxyPacketUploadFlagsWithStrength(drawWork->packet->renderStatus & 4,
                                             drawWork->packet->secondPartFlags[drawWork->part->index]);
            x3_pxyPacketUploadPartStyle();
            x3_pxyDrawPartData();
            if (drawWork->partFlags & 0x4000) {
                x3_nmlPacketGsInit();
                {
                    u64 *cursor;
                    u64 *start;
                    int queueIndex;

                    queueIndex = x3_xglDirectQueueCount;
                    cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
                    start = cursor;
                    GS_PUT(cursor, GS_FRAME_1,
                           GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                        (u32)drawWork->batch->packet->frameMask));
                    GS_PUT(cursor, GS_FRAME_2,
                           GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm,
                                        drawWork->batch->packet->frameMask | 0xFF000000));
                    QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
                }
                x3_nmlPacketAddGsFlush();
            }
            if (pxyState.drawPass != 0 && (drawWork->partFlags & 0x100)) {
                x3_pxyFrameOpenDepthByAlphaMsb(drawWork->batch->packet->frameMask, drawWork->frameBase);
            }
            if (renderBit) {
                drawWork->packet->renderStatus |= 1;
                x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                renderBit = 0;
            }
            drawWork->lastPacket = drawWork->packet;
        }
    } else {
        drawWork->entry = &gPxyDrawEntryTable[drawWork->batch->firstDrawEntry];
        drawWork->count = drawWork->batch->drawEntryCount;
        drawWork->batchFlags = drawWork->batch->batchFlags;
        if (drawWork->batchFlags & 0xC0400000) {
            for (drawWork->i = 0; drawWork->i < drawWork->count; drawWork->i++, drawWork->entry++) {
                drawWork->packet = drawWork->entry->packet;
                drawWork->part = drawWork->entry->part;
                if (drawWork->packet->secondPartFlags == 0 ||
                    drawWork->packet->secondPartFlags[drawWork->part->index] == PXY_SECOND_PART_NONE) {
                    continue;
                }
                if (!(drawWork->packet->partFlags[drawWork->part->index] & drawWork->cameraBit)) {
                    continue;
                }
                if (!(pxyState.drawFlags & 0x40) && !(drawWork->packet->flags & 4)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                if ((drawWork->batchFlags & 0x40000000) || drawWork->lastPacket != drawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                if (drawWork->batchFlags & 0x80000000) {
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packet->renderStatus & 4);
                }
                if (drawWork->part->flags & 0x80000) {
                    u32 status;

                    status = drawWork->packet->renderStatus;
                    renderBit = status & 1;
                    if (renderBit) {
                        drawWork->packet->renderStatus = status & ~1;
                        x3_pxyPacketUploadFlagsAndFade(status & 4);
                    }
                }
                x3_pxyPacketGetSecondPass();
                x3_pxyPacketSetSecondPass(1);
                x3_pxyPacketUploadFlagsWithStrength(drawWork->packet->renderStatus & 4,
                                                 drawWork->packet->secondPartFlags[drawWork->part->index]);
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
                if (renderBit) {
                    drawWork->packet->renderStatus |= 1;
                    x3_pxyPacketUploadFlagsAndFade(drawWork->packetFlags & 4);
                    renderBit = 0;
                }
                drawWork->lastPacket = drawWork->packet;
            }
        }
    }
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&QUEUE_BUFFER[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(
            cursor, GS_FRAME_2,
            GS_SET_FRAME(drawWork->frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        QUEUE_COUNT = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    x3_nmlPacketClrMatrixCache();
}

#define SCREEN_HALF_W (x3_gRenderStateBlock.frame_width / 2)
#define SCREEN_HALF_H (x3_gRenderStateBlock.frame_height / 2)

/* Draws the overlay batches and the draw entries of one pass: drawMode selects the pass and frameBase the frame.
 * Returns early when the packet buffers are more than 85% full. */
void x3_pxyDrawBatches(int drawMode, u32 frameBase) {
    XglDirectQueueEntry **queueBuffer = &x3_xglDirectQueueBuffer;
    int *queueCount = &x3_xglDirectQueueCount;
    int lightFlags;
    PxyBatchTable *batchTable;
    int i;
    PxyBatch *batch;

    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (drawMode == 0 && batch->packet->preDraw != 0) {
            batch->packet->preDraw(pxyState.camera, pxyState.drawPass);
        }
        x3_pxyDrawBatch(drawMode, batch, frameBase, 0);
        if (drawMode == 0 && batch->packet->postDraw != 0) {
            batch->packet->postDraw(pxyState.camera, pxyState.drawPass);
        }
    }
    if (drawMode == 0) {
        x3_pxyPlayEntryGroupFiltered(4, pxyState.camera);
    }
    lightFlags = 0;
    batchTable = &pxyState.batchTables[pxyState.drawPass];
    batch = pxyState.firstBatch;
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0 && !(batch->packet->renderStatus & 0x10)) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &batchTable->batches[batch->nextBatch];
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if ((lightFlags & 1) && !(batch->packet->flags & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->flags & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (drawMode == 0 && batch->packet->preDraw != 0) {
            batch->packet->preDraw(pxyState.camera, pxyState.drawPass);
        }
        if (batch->packet->renderStatus & 0x80000) {
            u64 *queueWrite;
            u64 *queueStart;
            int queueIndex;

            x3_pxyFrameClearAlphaMsb(batch->packet->frameMask, frameBase);
            x3_nmlPacketGsInit();
            queueIndex = x3_xglDirectQueueCount;
            queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
            queueStart = queueWrite;
            GS_PUT(queueWrite, GS_FBA_1, 1);
            *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
            x3_nmlPacketAddGsFlush();
        }
        x3_pxyDrawBatch(drawMode, batch, frameBase, 0);
        if (batch->packet->renderStatus & 0x80000) {
            int y;
            union {
                int rgba[4];
            } color;

            color.rgba[0] = 0x80;
            color.rgba[1] = 0x80;
            color.rgba[2] = 0x80;
            color.rgba[3] = 0x80;
            {
                u64 *queueWrite;
                u64 *queueStart;
                int queueIndex;

                x3_nmlPacketGsInit();
                queueIndex = x3_xglDirectQueueCount;
                queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                queueStart = queueWrite;
                GS_PUT(queueWrite, GS_FBA_1, 0);
                *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                x3_nmlPacketAddGsFlush();
            }
            for (y = 0; y < x3_gRenderStateBlock.frame_height; y += SCREEN_HALF_H) {
                int pass;

                {
                    u64 *queueWrite;
                    u64 *queueStart;
                    int queueIndex;

                    x3_nmlPacketGsInit();
                    queueIndex = x3_xglDirectQueueCount;
                    queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                    queueStart = queueWrite;
                    GS_PUT(queueWrite, GS_FRAME_1,
                           GS_SET_FRAME(x3_gRenderStateBlock.texture_base, x3_gRenderStateBlock.frame_width / 64,
                                        x3_gRenderStateBlock.psm, 0));
                    GS_PUT(queueWrite, GS_TEXFLUSH, 0);
                    GS_PUT(queueWrite, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1));
                    GS_PUT(queueWrite, GS_CLAMP_1, 0);
                    GS_PUT(queueWrite, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0, 0x3F800000));
                    GS_PUT(queueWrite, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
                    GS_PUT(queueWrite, GS_TEX0_1, GS_SET_TEX0(frameBase << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
                    GS_PUT(queueWrite, GS_TEX1_1, 0);
                    GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
                    GS_PUT(queueWrite, GS_UV, GS_SET_UV(0, (y << 4)));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((0x800 - SCREEN_HALF_H) << 4), 0));
                    GS_PUT(queueWrite, GS_UV,
                           GS_SET_UV((x3_gRenderStateBlock.frame_width << 4), ((SCREEN_HALF_H + y) << 4)));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x7FF) << 4), (0x7FF << 4), 0));
                    GS_PUT(queueWrite, GS_RGBAQ,
                           GS_SET_RGBAQ(color.rgba[0], color.rgba[1], color.rgba[2], color.rgba[3], 0x3F800000));
                    GS_PUT(queueWrite, GS_TEST_1, GS_SET_TEST(1, 5, 0x80, 0, 0, 0, 1, 1));
                    GS_PUT(queueWrite, GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
                    GS_PUT(queueWrite, GS_FBA_1, 1);
                    *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                    x3_nmlPacketAddGsFlushWide();
                }
                for (pass = 0; pass < 1; pass++) {
                    BlurPassValues alphas = x3_pxyBlurPassAlphaTable[0];
                    BlurPassValues shifts = x3_gPxyBlurTexelShifts[0];
                    int alpha;
                    int shift;

                    alpha = alphas.value[pass];
                    shift = shifts.value[pass];
                    {
                        u64 *queueWrite;
                        u64 *queueStart;
                        int queueIndex;

                        x3_nmlPacketGsInit();
                        queueIndex = x3_xglDirectQueueCount;
                        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                        queueStart = queueWrite;
                        GS_PUT(queueWrite, GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, alpha));
                        GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
                        GS_PUT(queueWrite, GS_UV, GS_SET_UV(9, (y << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((shift - SCREEN_HALF_W + 0x800) << 4), ((0x800 - SCREEN_HALF_H) << 4), 0));
                        GS_PUT(queueWrite, GS_UV,
                               GS_SET_UV(((x3_gRenderStateBlock.frame_width - shift) << 4) + 9,
                                         ((SCREEN_HALF_H + y) << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x800) << 4), 0x8000, 0));
                        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                        x3_nmlPacketAddGsFlushWide();
                    }
                    {
                        u64 *queueWrite;
                        u64 *queueStart;
                        int queueIndex;

                        x3_nmlPacketGsInit();
                        queueIndex = x3_xglDirectQueueCount;
                        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                        queueStart = queueWrite;
                        GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
                        GS_PUT(queueWrite, GS_UV, GS_SET_UV((shift << 4) + 9, (y << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((0x800 - SCREEN_HALF_H) << 4), 0));
                        GS_PUT(queueWrite, GS_UV,
                               GS_SET_UV((x3_gRenderStateBlock.frame_width << 4) + 9, ((SCREEN_HALF_H + y) << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W - shift + 0x800) << 4),
                                          0x8000, 0));
                        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                        x3_nmlPacketAddGsFlushWide();
                    }
                    {
                        u64 *queueWrite;
                        u64 *queueStart;
                        int queueIndex;

                        x3_nmlPacketGsInit();
                        queueIndex = x3_xglDirectQueueCount;
                        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                        queueStart = queueWrite;
                        GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
                        GS_PUT(queueWrite, GS_UV, GS_SET_UV(8, ((shift + y) << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((0x800 - SCREEN_HALF_H) << 4), 0));
                        GS_PUT(queueWrite, GS_UV,
                               GS_SET_UV((x3_gRenderStateBlock.frame_width << 4) + 8, ((SCREEN_HALF_H + y) << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x800) << 4),
                                          ((0x800 - shift) << 4), 0));
                        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                        x3_nmlPacketAddGsFlushWide();
                    }
                    {
                        u64 *queueWrite;
                        u64 *queueStart;
                        int queueIndex;

                        x3_nmlPacketGsInit();
                        queueIndex = x3_xglDirectQueueCount;
                        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                        queueStart = queueWrite;
                        GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
                        GS_PUT(queueWrite, GS_UV, GS_SET_UV(8, (y << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((shift - SCREEN_HALF_H + 0x800) << 4), 0));
                        GS_PUT(queueWrite, GS_UV,
                               GS_SET_UV((x3_gRenderStateBlock.frame_width << 4) + 8,
                                         ((SCREEN_HALF_H + y - shift) << 4) + 9));
                        GS_PUT(queueWrite, GS_XYZF2,
                               GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x800) << 4), 0x8000, 0));
                        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                        x3_nmlPacketAddGsFlushWide();
                    }
                }
                {
                    u64 *queueWrite;
                    u64 *queueStart;
                    int queueIndex;

                    x3_nmlPacketGsInit();
                    queueIndex = x3_xglDirectQueueCount;
                    queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                    queueStart = queueWrite;
                    GS_PUT(queueWrite, GS_FBA_1, 0);
                    GS_PUT(queueWrite, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
                    GS_PUT(queueWrite, GS_TEST_1, GS_SET_TEST(1, 5, 0x80, 0, 0, 0, 1, 1));
                    GS_PUT(queueWrite, GS_TEX1_1, 0);
                    GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
                    GS_PUT(queueWrite, GS_UV, GS_SET_UV(0, (y << 4)));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((0x800 - SCREEN_HALF_H) << 4), 0));
                    GS_PUT(queueWrite, GS_UV,
                           GS_SET_UV((x3_gRenderStateBlock.frame_width << 4), ((SCREEN_HALF_H + y) << 4)));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x7FF) << 4), (0x7FF << 4), 0));
                    *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                    x3_nmlPacketAddGsFlushWide();
                }
                {
                    u64 *queueWrite;
                    u64 *queueStart;
                    int queueIndex;

                    x3_nmlPacketGsInit();
                    queueIndex = x3_xglDirectQueueCount;
                    queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
                    queueStart = queueWrite;
                    GS_PUT(queueWrite, GS_FRAME_1,
                           GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
                    GS_PUT(queueWrite, GS_TEXFLUSH, 0);
                    GS_PUT(queueWrite, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
                    GS_PUT(queueWrite, GS_TEX0_1,
                           GS_SET_TEX0(x3_gRenderStateBlock.texture_base << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
                    GS_PUT(queueWrite, GS_TEST_1, GS_SET_TEST(1, 5, 0x80, 0, 1, 0, 1, 1));
                    GS_PUT(queueWrite, GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
                    GS_PUT(queueWrite, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
                    GS_PUT(queueWrite, GS_UV, GS_SET_UV(0, 0));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((0x800 - SCREEN_HALF_W) << 4), ((y - SCREEN_HALF_H + 0x800) << 4), 0));
                    GS_PUT(queueWrite, GS_UV, GS_SET_UV((x3_gRenderStateBlock.frame_width << 4), (SCREEN_HALF_H << 4)));
                    GS_PUT(queueWrite, GS_XYZF2,
                           GS_SET_XYZ(((x3_gRenderStateBlock.frame_width - SCREEN_HALF_W + 0x7FF) << 4),
                                      ((y + 0x7FF) << 4), 0));
                    GS_PUT(queueWrite, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
                    *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
                    x3_nmlPacketAddGsFlushWide();
                }
            }
            x3_nmlPacketClrTextureCache();
        }
        if (drawMode == 0 && batch->packet->postDraw != 0) {
            batch->packet->postDraw(pxyState.camera, pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &batchTable->batches[batch->nextBatch];
    }
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    {
        u64 *queueWrite;
        u64 *queueStart;
        int queueIndex;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
        queueStart = queueWrite;
        GS_PUT(queueWrite, GS_FRAME_1,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(queueWrite, GS_FRAME_2,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }
    if (drawMode == 0) {
        x3_pxyPlayEntryGroupFiltered(0, pxyState.camera);
    }
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    batch = pxyState.firstBatch;
    lightFlags = 0;
    batchTable = &pxyState.batchTables[0];
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0 && (batch->packet->renderStatus & 0x40000) &&
              !(batch->packet->renderStatus & 0x10) && !(batch->packet->flags & 1)) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &batchTable->batches[batch->nextBatch];
            continue;
        }
        if ((lightFlags & 1) && !(batch->packet->flags & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->flags & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatch(drawMode, batch->translucent, frameBase, 0);
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            pxyState.drawPass = 0;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            x3_pxyDrawFrameMaskParts(batch, frameBase);
            pxyState.drawPass = 1;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &batchTable->batches[batch->nextBatch];
    }
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    if ((pxyState.drawFlags & 0x100000) && drawMode == 0) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawShadowPass(frameBase);
        x3_pxyDrawCircleShadows(frameBase);
        x3_pxyDrawMode3Pass(frameBase);
    }
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        pxyState.drawPass = 0;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        if (drawMode == 0 || drawMode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        pxyState.drawPass = 1;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        x3_pxyDrawBatch(drawMode, batch->translucent, frameBase, 0);
    }
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawBatchPass(drawMode, batch, frameBase, 0);
    }
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (drawMode == 0 || drawMode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatchPass(drawMode, batch->translucent, frameBase, 0);
    }
    if (!(pxyState.drawFlags & 0x100000) && drawMode == 0) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawShadowPass(frameBase);
        x3_pxyDrawCircleShadows(frameBase);
        x3_pxyDrawMode3Pass(frameBase);
    }
    lightFlags = 0;
    batchTable = &pxyState.batchTables[0];
    batch = pxyState.firstBatch;
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0 && !(batch->packet->renderStatus & 0x40000) &&
              !(batch->packet->renderStatus & 0x10) && !(batch->packet->flags & 1)) ||
            (drawMode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (drawMode == 1 && !(batch->batchFlags & 0x4000000)) ||
            (drawMode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &batchTable->batches[batch->nextBatch];
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if ((lightFlags & 1) && !(batch->packet->flags & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->flags & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatch(drawMode, batch->translucent, frameBase, 0);
        if (drawMode == 0 || drawMode == 2 || drawMode == 4) {
            pxyState.drawPass = 0;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            x3_pxyDrawFrameMaskParts(batch, frameBase);
            pxyState.drawPass = 1;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &batchTable->batches[batch->nextBatch];
    }
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    {
        u64 *queueWrite;
        u64 *queueStart;
        int queueIndex;

        x3_nmlPacketGsInit();
        queueIndex = x3_xglDirectQueueCount;
        queueWrite = (u64 *)&(*queueBuffer)[queueIndex];
        queueStart = queueWrite;
        GS_PUT(queueWrite, GS_FRAME_1,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(queueWrite, GS_FRAME_2,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        *queueCount = queueIndex + (((u32)queueWrite - (u32)queueStart) >> 4);
        x3_nmlPacketAddGsFlush();
    }
    if (drawMode == 0) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyPlayEntryGroupFiltered(1, pxyState.camera);
    }
}

/* Draws the separate batches (pxyFlush draws them alone when the pxy flag 0x100 is set): the opaque pass, then the
 * translucent one with its z-write and screen-sampled parts (X2 pxyDrawSeparateBatches). */
void x3_pxyDrawSeparateBatches(int drawMode, u32 frameBase) {
    int i;
    PxyBatch *batch = 0;

    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.separateBatchCount; i++) {
        batch = pxyState.separateBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0)) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f) {
            return;
        }
        if (x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawBatch(drawMode, batch, frameBase, 0);
    }
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.separateBatchCount; i++) {
        batch = pxyState.separateBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->camera) &&
              batch->packet->cameraMask[pxyState.camera] != 0)) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f) {
            return;
        }
        if (x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        x3_pxyDrawBatch(drawMode, batch->translucent, frameBase, 0);
    }
    x3_nmlPacketGsInit();
    {
        u64 *cursor;
        u64 *start;
        int queueIndex;

        queueIndex = x3_xglDirectQueueCount;
        cursor = (u64 *)&x3_xglDirectQueueBuffer[queueIndex];
        start = cursor;
        GS_PUT(cursor, GS_FRAME_1,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0));
        GS_PUT(cursor, GS_FRAME_2,
               GS_SET_FRAME(frameBase, x3_gRenderStateBlock.frame_width / 64, x3_gRenderStateBlock.psm, 0xFF000000));
        x3_xglDirectQueueCount = queueIndex + (((u32)cursor - (u32)start) >> 4);
    }
    x3_nmlPacketAddGsFlush();
}

void x3_pxyPacketQueueFullScissor(void);
void x3_pxyPacketQueueFrameClear(u32 frameBase, u32 flags);
void x3_pxyPacketQueueTextureQuad(u32 texBase, Vector4 *srcRect, u32 frameBase, Vector4 *dstRect);
void x3_pxyPacketCacheCamera(s32 cameraArg);
void x3_xglPacketModeReset(void);
void x3_xglPacketInitVuState(void);
void x3_pxyPacketQueueDefaultDrawState(void);
void x3_pxyPacketEnterPlainMode(void);

/* Draws one camera's frame: the screen clears and the batches of the pxy flags, the draw callbacks and the alpha
 * pass. */
/* Draws the queued model batches of the active camera: the pass order follows gPxyModelRenderStateStorage.drawFlags,
 * with the draw callbacks and the batch lists of both passes. */
void x3_pxyRenderModelBatches(void) {
    int i;

    x3_gPxyModelRenderStateStorage.activeCamera = x3_xglStudioSelectGetActiveCamera(x3_gPxyModelRenderStateStorage.camera);
    x3_gPxyModelRenderStateStorage.alphaCorrectionFlag = 0;
    x3_pxyPacketCacheCamera(x3_gPxyModelRenderStateStorage.camera);
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_xglPacketModeReset();
    x3_nmlPacketClrMatrixCache();
    if (x3_gPxyModelRenderStateStorage.activeCamera == 0) {
        return;
    }
    if (x3_pxyCameraEnabled[x3_gPxyModelRenderStateStorage.camera] == 0) {
        return;
    }
    x3_pxyPacketEnterPlainMode();
    x3_pxyPacketQueueDefaultDrawState();
    if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x100)) {
        if (x3_gPxyModelRenderStateStorage.drawFlags & 1) {
            XglRenderStateBlock *renderState = &x3_gRenderStateBlock;
            /* Rectangle (0, 0, half frame width, half frame height). */
            DoublewordVector4 clipRect = {
                {0.0f, 0.0f, (float)(renderState->frame_width / 2), (float)(renderState->frame_height / 2)}};

            x3_pxyPacketQueueCameraScissor();
            x3_xglPacketInitVuState();
            x3_pxyPacketQueueFrameClear(renderState->work_buffer_base, 3);
            if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x4000)) {
                x3_pxyDrawBatches(1, renderState->work_buffer_base);
                x3_pxyPacketQueueTextureQuad(renderState->work_buffer_base,
                                          &x3_gPxyModelRenderStateStorage.activeCamera->screen.window,
                                          renderState->display_buffer_base, &clipRect.vector);
                x3_pxyPacketQueueTextureQuad(renderState->display_buffer_base, &clipRect, renderState->work_buffer_base,
                                          &clipRect.vector);
            }
            x3_pxyPacketQueueFullScissor();
        }
        if (x3_gPxyModelRenderStateStorage.drawFlags & 0x8000) {
            x3_pxyPacketQueueCameraScissor();
            x3_xglPacketInitVuState();
            if (x3_gPxyModelRenderStateStorage.camera != 0 || (x3_gPxyModelRenderStateStorage.drawFlags & 1)) {
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 3);
            }
            if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x4000)) {
                x3_pxyDrawBatches(4, x3_gRenderStateBlock.display_buffer_base);
            }
            if (x3_gPxyModelRenderStateStorage.drawCallback != 0) {
                ((void (*)(int))x3_gPxyModelRenderStateStorage.drawCallback)(x3_gPxyModelRenderStateStorage.camera);
            }
            x3_pxyPacketQueueFullScissor();
        }
        x3_pxyPacketQueueCameraScissor();
        x3_xglPacketInitVuState();
        if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x8000)) {
            if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x800000)) {
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 11);
            }
        }
        x3_pxyDrawBatches(0, x3_gRenderStateBlock.display_buffer_base);
        for (i = 0; i < 16; i++) {
            if (x3_gPxyModelRenderStateStorage.drawCallbacks[i] != 0) {
                x3_gPxyModelRenderStateStorage.drawCallbacks[i](x3_gPxyModelRenderStateStorage.camera);
            }
        }
        if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x8000)) {
            if (x3_gPxyModelRenderStateStorage.drawCallback != 0) {
                ((void (*)(int))x3_gPxyModelRenderStateStorage.drawCallback)(x3_gPxyModelRenderStateStorage.camera);
            }
        }
        x3_pxyPacketQueueFullScissor();
        if (x3_gPxyModelRenderStateStorage.drawFlags & 0x4000) {
            x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 2);
        }
        if (x3_gPxyModelRenderStateStorage.drawFlags & 4) {
            if (x3_gPxyModelRenderStateStorage.drawFlags & 0x2000) {
                x3_pxyPacketQueueCameraScissor();
                x3_xglPacketInitVuState();
                x3_pxyFrameClearAlphaMsb(0, x3_gRenderStateBlock.display_buffer_base);
                x3_gPxyModelRenderStateStorage.alphaCorrectionFlag = 1;
                x3_pxyDrawBatches(2, x3_gRenderStateBlock.display_buffer_base);
                x3_pxyPacketQueueFullScissor();
                x3_gPxyModelRenderStateStorage.alphaCorrectionFlag = 0;
            } else {
                x3_pxyPacketQueueCameraScissor();
                x3_xglPacketInitVuState();
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.work_buffer_base, 7);
                if (!(x3_gPxyModelRenderStateStorage.drawFlags & 0x200)) {
                    x3_pxyDrawBatches(2, x3_gRenderStateBlock.work_buffer_base);
                }
                x3_pxyPacketQueueFullScissor();
            }
            x3_pxyPacketQueueDefaultDrawState();
        }
    } else {
        x3_pxyPacketQueueCameraScissor();
        x3_xglPacketInitVuState();
        x3_pxyDrawSeparateBatches(3, x3_gRenderStateBlock.display_buffer_base);
        x3_pxyPacketQueueFullScissor();
    }
}

/* Profile draw flag of the pxy module (X2 pxyProfileDrawFlag). */
extern s32 x3_pxyProfileDrawFlag;
void x3_pxyPacketResetCount(void);
void x3_pxyPacketSetUploadVector(Vector4 *color);
void x3_pxySetBlackFogFlag(s32 value);
void x3_pxyPacketStepRotation(int enabled);
void x3_pxyPacketSetModeFlagThree(s32 modeThreeEnabled);
void x3_pxyPacketSetModeFlagFour(s32 modeFourEnabled);
void x3_pxyPacketSetRotationPaused(s32 pendingValue);
void x3_xglCullingIdleHook(void);
/* Draws one camera's frame: the screen clears and the batches of the pxy flags, the draw callbacks and the alpha *
 * pass. */ void x3_pxyRenderModelBatches(void);
void x3_xglLightColorScaleInvalidate(void);
s32 x3_pxyPacketGetCount(void);
void x3_pxyPacketEnablePending(void);

/* Entry groups the flush sends before and after the cameras' batches. */
#define PXY_ENTRY_GROUP_BEFORE_CAMERAS 3
#define PXY_ENTRY_GROUP_AFTER_CAMERAS 2

/* Flushes the frame's models: the packet state from the pxy flags, the entry groups, every camera's batches, the
 * profile and the usage statistics. */
void x3_pxyFlush(void) {
    x3_pxyProfileBegin(x3_gPxyFlushText);
    x3_pxyPacketResetCount();
    x3_pxyPacketEnterPlainMode();
    x3_pxyPacketSetUploadVector(&x3_pxyGlobalColor);
    x3_pxySetBlackFogFlag(pxyState.drawFlags & 0x80);
    x3_pxyPacketStepRotation(pxyState.drawFlags & 0x40);
    x3_pxyPacketSetModeFlagThree(pxyState.drawFlags & 0x10);
    x3_pxyPacketSetModeFlagFour(pxyState.drawFlags & 0x80000);
    x3_pxyPacketSetRotationPaused(pxyState.paused);
    if (x3_gPxyLightDirtyFlag != 0) {
        x3_xglCullingIdleHook();
        x3_gPxyLightDirtyFlag = 0;
    }
    x3_pxyPacketQueueDefaultDrawState();
    x3_pxyPlayEntryGroup(PXY_ENTRY_GROUP_BEFORE_CAMERAS);
    if (pxyState.batchedModelCount != 0 || pxyState.entryCount != 0 || pxyState.drawCallbackCount != 0) {
        for (pxyState.camera = 0; pxyState.camera < 4; pxyState.camera++) {
            x3_pxyRenderModelBatches();
        }
    }
    x3_pxyPlayEntryGroup(PXY_ENTRY_GROUP_AFTER_CAMERAS);
    x3_xglLightColorScaleInvalidate();
    x3_pxyProfileEnd(x3_gPxyFlushText);
    if (x3_pxyProfileDrawFlag != 0) {
        x3_pxyProfileDrawEntries();
    }
    x3_pxyProfileClearEntries();
    pxyState.flushSubmitCount = x3_pxyPacketGetCount();
    pxyState.packetFillPercent = x3_xglPacketUsedPercentBySize();
    pxyState.packetBufferPercent = x3_xglPacketUsedPercentByCursor();
    pxyState.flushDoneFlag = 1;
    pxyState.opaqueEntryUsagePercent = ((float)pxyState.opaqueEntryCursor / PXY_OPAQUE_ENTRY_END) * 100.0f;
    pxyState.translucentEntryUsagePercent = ((float)(pxyState.translucentEntryCursor - PXY_OPAQUE_ENTRY_END) /
                                             (PXY_TRANSLUCENT_ENTRY_END - PXY_OPAQUE_ENTRY_END)) *
                                            100.0f;
    x3_pxyPacketEnablePending();
}

/* When the dirty flag is set, sets draw flag 0x100, flushes (pxyFlush) and clears the flag. */
void x3_pxyStateConsumeDirty(void) {
    if (x3_gPxyDirtyFlag != 0) {
        x3_gPxyModelRenderStateStorage.drawFlags |= 0x100;
        x3_pxyFlush();
        x3_gPxyDirtyFlag = 0;
    }
}

void x3_pxyFinishInit();
void x3_pxyInitPacketSlots();
void x3_pxyClearEntryTable(void);

/* Re-initialises the module: packet slots, globals, entry table, then pxyFinishInit. */
void x3_pxyInitModuleState(void) {
    x3_pxyInitPacketSlots();
    x3_pxyInitGlobals();
    x3_pxyClearEntryTable();
    x3_pxyFinishInit();
}

void x3_xglPacketAddVifFlushIrq(void);

/* Adds a VIF flush interrupt to the current packet. */
void x3_pxyVif1EmptyPacketStart(void) {
    x3_xglPacketAddVifFlushIrq();
}

/* Adds a VIF flush interrupt to the current packet (restart). */
void x3_pxyVif1EmptyPacketRestart(void) {
    x3_xglPacketAddVifFlushIrq();
}

extern s32 gPxyFlushSubmitCount[];

/* Returns the int work word gPxyFlushSubmitCount. */
s32 x3_pxyStatFlushSubmitCountGet(void) {
    return gPxyFlushSubmitCount[0];
}

extern f32 gPxyPacketFillPercent[];

/* Returns the float work word gPxyPacketFillPercent. */
f32 x3_pxyStatPacketFillPercentGet(void) {
    return gPxyPacketFillPercent[0];
}

extern f32 gPxyPacketBufferPercent[];

/* Returns the float work word gPxyPacketBufferPercent. */
f32 x3_pxyStatPacketBufferPercentGet(void) {
    return gPxyPacketBufferPercent[0];
}

extern f32 gPxyOpaqueEntryUsagePercent[];

/* Returns the float work word gPxyOpaqueEntryUsagePercent. */
f32 x3_pxyStatOpaqueEntryUsagePercentGet(void) {
    return gPxyOpaqueEntryUsagePercent[0];
}

extern f32 gPxyTranslucentEntryUsagePercent[];

/* Returns the float work word gPxyTranslucentEntryUsagePercent. */
f32 x3_pxyStatTranslucentEntryUsagePercentGet(void) {
    return gPxyTranslucentEntryUsagePercent[0];
}

/* Requests a frame copy (frameCopyRequest = 1). */
void x3_pxyStatFrameCopyRequestSet(void) {
    pxyState.frameCopyRequest = 1;
}

void x3_pxyFrameCopyCallback(XglPacket *packet);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);

#define GIF_TAG_AD_EOP_NO_LOOPS 0x1000000000008000ULL
#define FRAME_COPY_BUFFER_WIDTH 8

/* frameCopyCallback: when a frame copy was requested, sends the GS a local-to-local transfer of the displayed frame
 * (page unk_18) into the display buffer, then clears the request. The pairs are written through the direct queue
 * entry union, which the original's aliasing (scheduling) requires. */
void x3_pxyFrameCopyCallback(XglPacket *packet) {
    XglDirectQueueEntry pairs[7];
    int count;

    if (x3_gPxyModelRenderStateStorage.frameCopyRequest != 0) {
        count = 0;
        pairs[count].registerValue = GIF_TAG_AD_EOP_NO_LOOPS;
        pairs[count++].registerAddress = GIF_AD;
        pairs[count].registerValue = 0;
        pairs[count++].registerAddress = GS_TEXFLUSH;
        pairs[count].registerValue = GS_SET_BITBLTBUF(x3_gRenderStateBlock.flip_base << 5, FRAME_COPY_BUFFER_WIDTH,
                                                      x3_gRenderStateBlock.psm, x3_gRenderStateBlock.display_buffer_base << 5,
                                                      FRAME_COPY_BUFFER_WIDTH, x3_gRenderStateBlock.psm);
        pairs[count++].registerAddress = GS_BITBLTBUF;
        pairs[count].registerValue = 0;
        pairs[count++].registerAddress = GS_TRXPOS;
        pairs[count].registerValue = GS_SET_TRXREG(x3_gRenderStateBlock.frame_width, x3_gRenderStateBlock.frame_height);
        pairs[count++].registerAddress = GS_TRXREG;
        pairs[count].registerValue = GS_TRXDIR_LOCAL_TO_LOCAL;
        pairs[count++].registerAddress = GS_TRXDIR;
        /* NLOOP: every pair after the tag itself. */
        pairs[0].registerValue += count - 1;
        sceVif1PkCnt(packet, 0);
        sceVif1PkOpenDirectHLCode(packet, 0);
        sceVif1PkAddDirectDataN(packet, pairs, count);
        sceVif1PkCloseDirectHLCode(packet);
    }
    x3_gPxyModelRenderStateStorage.frameCopyRequest = 0;
}

/* Plays entry group 5 (pxyPlayEntryGroup). */
void x3_pxyPlayEntryGroupFive(XglPacket *packet) {
    x3_pxyPlayEntryGroup(5);
}

/* Init the pxy module: the reset helpers, then its two final packet callbacks (frame copy, entry group 5). */
void x3_nmlModelConstruct(void) {
    x3_pxyProfileDrawFlag = 0;
    x3_pxyClearPacketSlots();
    x3_pxyInitModelCounters();
    x3_pxyInitTables();
    x3_pxyResetBatchTables();
    x3_CONSTRUCT_CIRCLR_SHADOW();
    pxyState.frameCopyRequest = 0;
    x3_gRenderStateBlock.finalPacketCallbacks[RENDER_CALLBACK_PXY_FRAME_COPY] = x3_pxyFrameCopyCallback;
    x3_gRenderStateBlock.finalPacketCallbacks[RENDER_CALLBACK_PXY_ENTRY_GROUP] = x3_pxyPlayEntryGroupFive;
}

/* ---- data of this TU (scaffold items recovered in C) ---- */
int x3_gPxyFadeRampIndexTable[32] = {0, 1, 2,  3,  4,  5,  6,  7,  16, 17, 18, 19, 20, 21, 22, 23,
                                  8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 26, 27, 28, 29, 30, 31};

int x3_pxyCameraEnabled[4] = {0};

Vector4 x3_pxyGlobalColor = {0};

s32 x3_pxyProfileDrawFlag = 0;

s32 x3_gPxyDirtyFlag = 0;

int x3_pxyShadowTexturesReady = 0;

/* .bss: the render state (its inner labels are fields), then the shadow texture, its CLUT and the fade ramp table. */
PxyModelRenderState x3_gPxyModelRenderStateStorage;
PxyCircleShadowTexture x3_pxyCircleShadowTexture;
PxyUploadHeader x3_pxyCircleShadowClut;
int x3_gPxyFadeRampTable[1024];
