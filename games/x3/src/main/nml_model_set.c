#include "common.h"
#include "shared.h"
#include "main/nml_model_set.h"
#include "main/pxy_packet_state.h"
#include "main/xgl_thread.h"
#include "engine/zgs_vec.h"
#include "main/xgl_matrix_stack.h"
#include "main/xgl_studio.h"
#include "main/xgl_camera.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_freecam.h"
#include "x3_nml.h"
#include "zohar/zr.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_2.h"
#include "main/xgl_render.h"
#include "vu0_macro.h"
#include "quadword.h"
#include "main/pxyProfile.h"
#include "main/stageState.h"
#include "main/XenoActorEvent.h"
#include <stdint.h>

typedef int s32;

typedef signed char s8;

/* Row-major 4x4 float matrix. */
void x3_xglMatrixUnit(Matrix4 destination);
struct PxyDrawPartRange;
union Matrix;
struct PxyShadow;
struct PxyHideMask;
void x3_pxyAbortModel(void);
struct PxyModelHeader;

/* The draw state of the batches (pxy_packet_state.c reads it too). */
#define pxyDrawWork (&x3_pxyDrawWork)

#define PXY_SLOT_COUNT 4 /* ring of recently drawn packets */

typedef struct PxyDrawSlot {
    PxyPacket *packet;
    int batch;
    int translucentBatch;
    int unk0C;
} PxyDrawSlot;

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
    float lightSlotTable[24][4]; /* +0x180 (X2 pxyLightSlotTable) */
    PxyPacket next;              /* the next model: the setters fill it, pxySubmitModel copies it into the frame */
    int overlayBatchCount;       /* +0x670: batches of pxyState.overlayBatches */
    int shadowBatchCount;        /* +0x674 (X2 pxyShadowBatchCount) */
    int separateBatchCount;      /* +0x678 (X2 pxySeparateBatchCount) */
    int extraBatchCount;         /* +0x67c (X2 pxyExtraBatchCount) */
    int slotWriteIndex;          /* +0x680: next slot of the ring */
    PxyBatch *firstBatch;        /* +0x684: head of the sorted batch list, linked by nextBatch */
    float sortOffset;            /* +0x688: nmlModelSortOffset */
    int batchedModelCount;       /* +0x68c */
    int unk690;
    int paused; /* +0x694: pause flag of the animation clocks and the water update. Also stops the break-up rotation */
    u32 drawFlags;             /* +0x698: the pxy flag word, bit 0x1000 is set by pxyForceCameraVisibleSet */
    int drawCallbackCount;     /* +0x69c: counted up by pxyRegisterDrawCallback */
    int alphaCorrectionFlag;   /* +0x6a0: FBA_1 value of the parts without part flag 0x40 */
    void (*drawCallback)(int); /* +0x6a4: called with the camera after the overlay pass */
    int hideRequested;    /* +0x6a8: set by pxyHideModel: the model is hidden (status 0x10) unless frameMask is set */
    int shadowCasterMode; /* +0x6ac: 1 draws the opaque pass only */
    int camera;           /* +0x6b0: camera being drawn */
    int drawPass;         /* +0x6b4: 0 opaque, 1 translucent. Selects batchTables */
    XglCamera *activeCamera;            /* +0x6b8: camera of the studio being drawn */
    u32 entryGroupMask;                 /* +0x6bc: one bit per entry group */
    int entryCount;                     /* +0x6c0 */
    int frameCopyRequest;               /* +0x6c4: set by pxyStatFrameCopyRequestSet, cleared by nmlModelConstruct */
    int flushSubmitCount;               /* +0x6c8: packets submitted by the last flush */
    float packetFillPercent;            /* +0x6cc */
    float packetBufferPercent;          /* +0x6d0 */
    int flushDoneFlag;                  /* +0x6d4: set once the frame's flush ran. The direct sends are dropped */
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
    PxyBatchTable batchTables[2];                 /* +0xa70: one per draw pass */
    PxyDrawSlot slots[PXY_SLOT_COUNT];            /* +0x4a90 */
    PxyEntry entryQueue[PXY_ENTRY_QUEUE_LIMIT];   /* the draws queued under a key */
    const PxyModelHeader *flagSearchHeaders[256]; /* +0x10880: headers of the flags-0x10 search, count at +0x5c0. Bound
                                   from the object extent up to pxyDrawEntryTable at 0x97A980 */
    u8 unk10C80[0x10D50 - 0x10C80];
    PxyDrawEntry drawEntryTable[6656]; /* +0x10d50: opaque entries below 4096, translucent from 4096 */
    u8 resetWork[0x30];                /* +0x1dd50 */
} PxyModelRenderState;

void x3_pxyResetGlobals(void);
extern PxyModelRenderState x3_gPxyModelRenderStateStorage;
extern int x3_pxyCameraEnabled[4];

#define PXY_BATCH_TABLE_TAIL(i) (x3_gPxyModelRenderStateStorage.batchTables[i].tail)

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

/*
 * The settings of a frame of the library that the logic of a logic frame gives (the colour scale, the frame's
 * options, the animation pause, the shadow casters' mode and the draw callbacks), which every frame begins without.
 * A loop that advances by pieces keeps them when its logic frame's code is done, and a draw run between two logic
 * frames (x3_StepDrawRun) takes them again before it draws.
 */
typedef struct PxyFrameSettings {
    Vector4 globalColor;
    u32 flags;
    int paused;
    int shadowCasterMode;
    void (*drawCallback)(int);
    void (*drawCallbacks[16])(int);
    int drawCallbackCount;
} PxyFrameSettings;
static PxyFrameSettings pxyKeptSettings;
extern Vector4 x3_pxyGlobalColor;

void x3_pxyFrameSettingsKeep(void) {
    int i;

    pxyKeptSettings.globalColor = x3_pxyGlobalColor;
    pxyKeptSettings.flags = x3_gPxyModelRenderStateStorage.drawFlags;
    pxyKeptSettings.paused = x3_gPxyModelRenderStateStorage.paused;
    pxyKeptSettings.shadowCasterMode = x3_gPxyModelRenderStateStorage.shadowCasterMode;
    pxyKeptSettings.drawCallback = x3_gPxyModelRenderStateStorage.drawCallback;
    for (i = 0; i < 16; i++) {
        pxyKeptSettings.drawCallbacks[i] = x3_gPxyModelRenderStateStorage.drawCallbacks[i];
    }
    pxyKeptSettings.drawCallbackCount = x3_gPxyModelRenderStateStorage.drawCallbackCount;
}

void x3_pxyFrameSettingsAgain(void) {
    int i;

    x3_pxyGlobalColor = pxyKeptSettings.globalColor;
    x3_gPxyModelRenderStateStorage.drawFlags = pxyKeptSettings.flags;
    x3_gPxyModelRenderStateStorage.paused = pxyKeptSettings.paused;
    x3_gPxyModelRenderStateStorage.shadowCasterMode = pxyKeptSettings.shadowCasterMode;
    x3_gPxyModelRenderStateStorage.drawCallback = pxyKeptSettings.drawCallback;
    for (i = 0; i < 16; i++) {
        x3_gPxyModelRenderStateStorage.drawCallbacks[i] = pxyKeptSettings.drawCallbacks[i];
    }
    x3_gPxyModelRenderStateStorage.drawCallbackCount = pxyKeptSettings.drawCallbackCount;
}

/* Last step of the module init: resets the batch tables. */
void x3_pxyFinishInit(void) {
    x3_pxyResetBatchTables();
}

/* Zeroes the write index and the packet of each of the four slots, the last slot first. */
void x3_pxyClearPacketSlots(void) {
    s32 packetSlotNumber;

    x3_gPxyModelRenderStateStorage.slotWriteIndex = 0;
    for (packetSlotNumber = PXY_SLOT_COUNT - 1; packetSlotNumber >= 0; packetSlotNumber--) {
        x3_gPxyModelRenderStateStorage.slots[packetSlotNumber].packet = 0;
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
    x3_xglMatrixUnit(pxyState.next.drawMatrix.rows);
    x3_xglMatrixUnit(pxyState.next.drawInverseMatrix.rows);
    pxyState.next.renderStatus = 0;
    pxyState.next.stateFlags3E4 = 0;
    pxyState.next.shadowMode = 0;
    pxyState.next.activeCameraIndex = 0;
    pxyState.next.reflTransparency = 1.0f;
    pxyState.next.transparency = 1.0f;
    pxyState.next.mainAlpha = 1.0f;
    pxyState.next.modelScaleMax = 1.0f;
    pxyState.next.modelScale.x = 1.0f;
    pxyState.next.modelScale.y = 1.0f;
    pxyState.next.modelScale.z = 1.0f;
    pxyState.next.modelScale.w = 1.0f;
    pxyState.next.cameraFog[0] = 0xFF0;
    pxyState.next.cameraFog[1] = 0xFF0;
    pxyState.next.cameraFog[2] = 0xFF0;
    pxyState.next.cameraFog[3] = 0xFF0;
    pxyState.next.trackCallerA = 0;
    pxyState.next.trackCallerB = 0;
    pxyState.next.renderLevel = 0;
    pxyState.next.frameMask = 0;
    pxyState.next.clipPlaneCount = 0;
    pxyState.next.shadowHeightUpper = 0.5f;
    pxyState.next.shadowHeightLower = -1.0f;
    QuadwordZero(&pxyState.next.modelPosition);
    pxyState.next.fadeAlpha = 1.0f;
    pxyState.next.hideMask = 0;
    pxyState.next.modelHeader = 0;
    pxyState.next.partRanges = 0;
    pxyState.next.headerTable58 = 0;
    pxyState.next.headerTable6C = 0;
    pxyState.next.parts = 0;
    pxyState.next.defaultPartMatrices = 0;
    pxyState.next.defaultJointMatrices = 0;
    pxyState.next.jointMatrices = 0;
    pxyState.next.headerTable64 = 0;
    pxyState.next.partVisibilityFlags = 0;
    pxyState.next.txyBlock = 0;
    pxyState.next.headerTable3C = 0;
    pxyState.next.parentHeader = 0;
    pxyState.next.headerTable74 = 0;
    pxyState.next.headerTable78 = 0;
    pxyState.next.partMatrices = 0;
    pxyState.next.geometryFogFactors = 0;
    pxyState.next.currentLight = &pxyState.light;
    pxyState.next.currentShadow = 0;
    pxyState.next.clipEnabled = 0;
    pxyState.next.shadowMatrix = 0;
    pxyState.next.motionGlobalMatrices = 0;
    pxyState.next.clipPlanes = 0;
    pxyState.next.globalMatrices = 0;
    pxyState.next.secondPartBitMask = 0;
    pxyState.next.breakupMask = 0;
    pxyState.next.receiverPartList = 0;
    pxyState.next.preDrawHook = 0;
    pxyState.next.postDrawHook = 0;
    pxyState.next.secondPartMask = 0;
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
/* The palette upload header of the circle shadow. The colours are pxyBuildFadeRamp's table right after it. */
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
            x3_pxyCircleShadowTexture.level[row][column] = zgs_console_to_uint(radius);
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
    int stateFlags = x3_gPxyModelRenderStateStorage.next.stateFlags3E4 | PXY_TEX_PROREAL;

    x3_gPxyModelRenderStateStorage.next.stateFlags3E4 = stateFlags;
    return stateFlags;
}

/* Stores the part index list of the shadow receivers (up to 16 part indices ended by 0xFF). */
void x3_pxySetReceiverPartList(u8 *colourIndexSource) {
    x3_gPxyModelRenderStateStorage.next.receiverPartList = colourIndexSource;
}

/* Sets render status bit 0x400. */
void x3_pxyRenderStatusSetBit10(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x400;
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

/* Index of the first geometry geometryEntry (112 bytes each) of a "pxy" pack whose name matches partName, -1 when none
 * does. */
/* A "pxy" pack as cfeModelFindPart reads it: the first doubleword holds the "pxy" magic in its low three bytes. */
typedef union PxyPackView {
    u64 signature;
    PxyModelHeader header;
} PxyPackView;

/* Index of the first geometry of a "pxy" pack whose name is partName, -1 when none does (layout above). */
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
    x3_gPxyModelRenderStateStorage.next.trackCallerA = offsetX;
    x3_gPxyModelRenderStateStorage.next.trackCallerB = offsetY;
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

/* Marks the model hidden (hideRequested = 1. PxyCalcCameraVisibility sets status 0x10 unless frameMask is set) and sets
 * render status bit 0x2. The animation is not frozen. */
void x3_pxyHideModel(void) {
    x3_gPxyModelRenderStateStorage.hideRequested = 1;
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x2;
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
    x3_gPxyModelRenderStateStorage.next.stateFlags3E4 |= 0x4;
}

/* Sets render status bit 0x800. */
void x3_pxyEnableRenderFlag800(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x800;
}

/* Sets render status bit 0x20000 and draw flag 0x8000. */
void x3_pxyEnableRenderFlag20000(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x20000;
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x8000;
}

/* Stores the value in clipEnabled (nothing reads it). */
void x3_pxySetClipEnabled(s32 storedValue) {
    x3_gPxyModelRenderStateStorage.next.clipEnabled = storedValue;
}

/* Stores the animation time and sets render status bit 0x100. */
void x3_pxySetAnimTime(float time) {
    x3_gPxyModelRenderStateStorage.next.animTime = time;
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x100;
}

/* Sets render status bit 0x40000 and draw flag 0x100000. */
void x3_pxyEnableRenderFlag40000(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x40000;
    x3_gPxyModelRenderStateStorage.drawFlags |= 0x100000;
}

/* Sets render status bit 0x10000. */
void x3_pxyEnableRenderFlag10000(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x10000;
}

/* Sets paused to 1 (the animation clocks and the break-up rotation stop). */
void x3_pxySetPaused(void) {
    x3_gPxyModelRenderStateStorage.paused = 1;
}

/* Latches valueToLatch as the pre-draw hook of the packet (+0x1D0), unless one is already set. */
void x3_pxyLatchValueA(void (*valueToLatch)(int, int)) {
    if (x3_gPxyModelRenderStateStorage.next.preDrawHook == 0) {
        x3_gPxyModelRenderStateStorage.next.preDrawHook = valueToLatch;
    }
}

/* Latches valueToLatch as the post-draw hook of the packet (+0x1E0), unless one is already set. */
void x3_pxyLatchValueB(void (*valueToLatch)(int, int)) {
    if (x3_gPxyModelRenderStateStorage.next.postDrawHook == 0) {
        x3_gPxyModelRenderStateStorage.next.postDrawHook = valueToLatch;
    }
}

/* The draw callback slots of the render state (drawCallbacks). */
#define PXY_DRAW_CALLBACK_SLOTS 16

/* Registers a draw callback in the first free slot unless it is registered already. Nothing happens when
 * all slots hold other callbacks. */
void x3_pxyRegisterDrawCallback(void (*callback)(int)) {
    int i;

    i = 0;
    if (x3_gPxyModelRenderStateStorage.drawCallbacks[i] == 0) {
        x3_gPxyModelRenderStateStorage.drawCallbacks[i] = callback;
        x3_gPxyModelRenderStateStorage.drawCallbackCount++;
        return;
    }
    /* kept: the backward goto. As a do-while or for loop the index becomes a running pointer, the original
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
void x3_pxySetDrawCallback(void (*drawCallback)(int)) {
    x3_gPxyModelRenderStateStorage.drawCallback = drawCallback;
}

/* Enables (nonzero) or disables camera slot camera in pxyCameraEnabled. */
void x3_pxySetCameraEnabled(s32 camera, s32 enabled) {
    x3_pxyCameraEnabled[camera] = enabled;
}

/* ORs levelBits into renderLevel. */
void x3_pxyAddRenderLevel(int levelBits) {
    x3_gPxyModelRenderStateStorage.next.renderLevel |= levelBits;
}

/* Stores the shadow scale, alpha, plane height and mode. Does nothing unless alpha is positive.
 * Modes 1, 4 and 5 also set render status bit 0x2. */
void x3_pxySetShadowMode(int shadowMode, float alpha, float planeHeight, float scale) {
    if (alpha <= 0.0f) {
        return;
    }
    x3_gPxyModelRenderStateStorage.shadowScale = scale;
    x3_gPxyModelRenderStateStorage.next.shadowAlpha = alpha;
    x3_gPxyModelRenderStateStorage.next.shadowPlaneHeight = planeHeight;
    x3_gPxyModelRenderStateStorage.next.shadowMode = shadowMode;
    if (shadowMode == 4 || shadowMode == 1 || shadowMode == 5) {
        x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x2;
    }
}

/* Stores the two shadow height bounds (upper and lower). */
void x3_pxySetPlaneParams(f32 paramX, f32 paramY) {
    x3_gPxyModelRenderStateStorage.next.shadowHeightUpper = paramX;
    x3_gPxyModelRenderStateStorage.next.shadowHeightLower = paramY;
}

/* Stores the joint matrices and the global matrices. */
void x3_pxySetJointMatrices(Matrix *joints, Matrix *globalMatrices) {
    x3_gPxyModelRenderStateStorage.next.jointMatrices = joints;
    x3_gPxyModelRenderStateStorage.next.globalMatrices = globalMatrices;
}

/* Stores the motion global matrices. */
void x3_pxySetMotionGlobalMatrices(Matrix *motionMatrices) {
    x3_gPxyModelRenderStateStorage.next.motionGlobalMatrices = motionMatrices;
}

/* Stores the part matrices pointer (partMatrices). */
void x3_nmlModelSetPartMatrices(Matrix *storedValue) {
    x3_gPxyModelRenderStateStorage.next.partMatrices = storedValue;
}

/* Stores the fog colour and sets render status bit 0x1 (fog). */
void x3_nmlModelSetFogCol(Vector4 *color) {
    x3_gPxyModelRenderStateStorage.next.fogColor.vector = *color;
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 1;
}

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
    fogOut->z =
        (zgs_console_div(((shadeMax - shadeMin) * (fogFar + fogNear)), (fogFar - fogNear)) + (shadeMax + shadeMin)) *
        0.5f;
    fogOut->w = zgs_console_div((fogFar * fogNear) * (shadeMin - shadeMax), (fogFar - fogNear));
}

/* Computes the fog parameters of the render state and sets render status bit 0x1. */
void x3_nmlModelSetFogDist(f32 fogNear, f32 fogFar, f32 fogMin, f32 fogMax) {
    x3_nmlModelFogPara((Vector4 *)&x3_gPxyModelRenderStateStorage.next.fogParams, fogNear, fogFar, fogMin, fogMax);
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 1;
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
    fogPara = (Vector4 *)&x3_gPxyModelRenderStateStorage.next.fogParams;
    camera = x3_xglStudioSelectGetActiveCamera(studio);
    if (camera != 0) {
        x3__CurMatrixSet(&camera->volume[0].viewMatrix);
        x3__CurRotTransPersFog(&projected, position, fogPara);
        fogShade = zgs_console_to_uint(projected.w);
        if (projected.z < 0.0f) {
            fogShade = zgs_console_to_uint(fogPara->y);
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
    x3_gPxyModelRenderStateStorage.next.hideMask = modelSetCurrent;
}

/* Stores the second part bit mask (one bit per part matrix). */
void x3_nmlModelSetSecondPartBitMask(PxyHideMask *secondPartBitMask) {
    x3_gPxyModelRenderStateStorage.next.secondPartBitMask = secondPartBitMask;
}

/* Stores a txy block as the current texture. A block not aligned to 16 bytes or without the txy magic is
 * rejected. The first time (flag 0x80000000 set) its bytes after the 16-byte header are decremented, if nonzero,
 * and the flag is cleared. */
void x3_nmlModelSetTexture(TxyBlock *texture) {
    u8 *bytes;
    u32 byteIndex;

    if ((uintptr_t)texture & 0xF) {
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
        x3_gPxyModelRenderStateStorage.next.txyBlock = texture;
    }
}

/* Stores the model position. */
void x3_pxySetModelPosition(Vector4 *modelPosition) {
    x3_gPxyModelRenderStateStorage.next.modelPosition = *modelPosition;
}

/* Stores the parent model header (parentHeader). */
void x3_pxySetParentModel(PxyModelHeader *light) {
    x3_gPxyModelRenderStateStorage.next.parentHeader = light;
}

/* Copies the 4x4 matrix into the draw matrix rows. */
void x3_nmlModelSetDrawMatrix(Matrix4 matrix) {
    QuadwordCopyMatrix(x3_gPxyModelRenderStateStorage.next.drawMatrix.rows, matrix);
}

/* X2 nmlModelSetScale: keeps the scale and its largest component. */
void x3_nmlModelSetScale(const Vector4 *scale) {
    x3_gPxyModelRenderStateStorage.next.modelScale = *scale;
    x3_gPxyModelRenderStateStorage.next.modelScaleMax = scale->x;
    if (x3_gPxyModelRenderStateStorage.next.modelScaleMax < scale->y) {
        x3_gPxyModelRenderStateStorage.next.modelScaleMax = scale->y;
    }
    if (x3_gPxyModelRenderStateStorage.next.modelScaleMax < scale->z) {
        x3_gPxyModelRenderStateStorage.next.modelScaleMax = scale->z;
    }
}

/* Sets render status bit 0x8 when zwrite is nonzero. */
void x3_nmlModelSetZwrite(int zwrite) {
    if (zwrite != 0) {
        x3_gPxyModelRenderStateStorage.next.renderStatus |= 8;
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
    x3_gPxyModelRenderStateStorage.next.transparency = clamped;
    x3_gPxyModelRenderStateStorage.next.mainAlpha = clamped;
}

/* Stores the second part strength list (secondPartMask): one byte per part matrix, zero hides the part. */
void x3_nmlModelSetPartStrengths(u8 *storedMode) {
    x3_gPxyModelRenderStateStorage.next.secondPartMask = storedMode;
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
    x3_gPxyModelRenderStateStorage.next.reflTransparency = clamped;
}

/* Sets render status bit 0x4 (translucent) when stencil is nonzero. */
void x3_nmlModelSetStencil(int stencil) {
    if (stencil != 0) {
        x3_gPxyModelRenderStateStorage.next.renderStatus |= 4;
    }
}

/* Stores the current light set (currentLight). */
void x3_nmlModelSetLight(XglLightSet *storedFlag) {
    x3_gPxyModelRenderStateStorage.next.currentLight = storedFlag;
}

void *x3_xglPacketReserve(int count);

/* Copies the light set into the packet and keeps the copy's address (X2 pxySetLightCopy). */
void x3_pxySetLightCopy(XglLightSet *light) {
    XglLightSet *copy;

    copy = x3_nml_frame_copy(light, sizeof(*light));
    x3_gPxyModelRenderStateStorage.next.currentLight = copy;
}

/* Sets render status bit 0x40. */
void x3_nmlModelSetFlagBit40(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x40;
}

/* Stores the data value and the register address 0x42 (ALPHA_1) of an A+D pair of the packet, and sets render status
 * bit 0x80. */
void x3_nmlModelSetAlphaReg(long long alpha) {
    unsigned int renderFlags;

    renderFlags = x3_gPxyModelRenderStateStorage.next.renderStatus | 0x80;
    x3_gPxyModelRenderStateStorage.next.alphaRegValue = alpha;
    x3_gPxyModelRenderStateStorage.next.alphaRegAddress = 0x42;
    x3_gPxyModelRenderStateStorage.next.renderStatus = renderFlags;
}

/* Sets render status bit 0x80000. */
void x3_nmlModelSetFlagBit80000(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x80000;
}

/* Sets render status bit 0x200000. */
void x3_nmlModelSetFlagBit200000(void) {
    x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x200000;
}

/* Stores the value as the active camera index. */
void x3_nmlModelSetCamera(int storedValue) {
    x3_gPxyModelRenderStateStorage.next.activeCameraIndex = storedValue;
}

/* Aborts the model: resets all render state globals. */
void x3_pxyAbortModel(void) {
    x3_pxyResetGlobals();
}

/* Returns the bound sphere buffer. */
u8 *x3_pxyGetBoundSphere(void) {
    return (u8 *)&x3_gPxyModelRenderStateStorage.boundSphere;
}

/* Returns the model hidden flag. */
s32 x3_pxyIsModelHidden(void) {
    return x3_gPxyModelRenderStateStorage.modelHiddenFlag;
}

void x3_pxyInitModuleState();
void x3_pxyPacketDisablePending();

/* Re-initialises the module state, clears the flush done flag and disables the pending packet. */
void x3_pxyResetAndDisablePending(void) {
    x3_pxyInitModuleState();
    x3_gPxyModelRenderStateStorage.flushDoneFlag = 0;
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

/* Returns bit 0x4 of the model flags word (glow pending). */
s32 x3_pxyGlowPendingGet(void) {
    return x3_gPxyModelRenderStateStorage.drawFlags & 4;
}

/* Sets state flag 0x8 in stateFlags3E4. */
void x3_pxyStateSetFlag3E4Bit3(void) {
    x3_gPxyModelRenderStateStorage.next.stateFlags3E4 |= 8;
}

/* Returns bit 0x1 of the model flags word (water reflection pending). */
s32 x3_pxyWaterReflectionPendingGet(void) {
    return x3_gPxyModelRenderStateStorage.drawFlags & 1;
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

/* Adds a clip plane with its angle row. The rotation fills the row's last two components (X2
 * pxySetClipPlaneWithAngle). */
void x3_pxySetClipPlaneWithAngle(PxyRowBits *plane, PxyRowBits *angle, PxyAngle *rotation) {
    if (pxyState.next.clipPlanes == 0) {
        pxyState.next.clipPlanes = x3_xglPacketReserve(PXY_CLIP_TABLE_QUADWORDS);
    }
    if (pxyState.next.clipPlaneCount < PXY_CLIP_PLANE_MAX) {
        pxyState.next.clipPlanes->plane[pxyState.next.clipPlaneCount] = *plane;
        pxyState.next.clipPlanes->angle[pxyState.next.clipPlaneCount] = *angle;
        pxyState.next.clipPlanes->angle[pxyState.next.clipPlaneCount].row.component[2] = rotation->rotX;
        {
            /* kept: rotY read into a local. The original loads it before the second slot address. */
            float rotY = rotation->rotY;

            pxyState.next.clipPlanes->angle[pxyState.next.clipPlaneCount].row.component[3] = rotY;
        }
        pxyState.next.clipPlaneCount++;
        pxyState.next.renderStatus |= NML_RENDER_CLIP_PLANE_ANGLE;
    }
}

/* Adds a clip plane pair unless both rows are zero. The first pair also fills the second entry. */
void x3_pxyAddClipPlanePair(PxyRowBits *plane, PxyRowBits *angle) {
    if (plane->rowWords[0] != 0 || plane->rowWords[1] != 0 || plane->rowWords[2] != 0 || angle->rowWords[0] != 0 ||
        angle->rowWords[1] != 0 || angle->rowWords[2] != 0) {
        if (pxyState.next.clipPlanes == 0) {
            pxyState.next.clipPlanes = x3_xglPacketReserve(PXY_CLIP_TABLE_QUADWORDS);
        }
        if (pxyState.next.clipPlaneCount < PXY_CLIP_PLANE_MAX) {
            pxyState.next.clipPlanes->plane[pxyState.next.clipPlaneCount] = *plane;
            pxyState.next.clipPlanes->angle[pxyState.next.clipPlaneCount] = *angle;
            if (pxyState.next.clipPlaneCount == 0) {
                pxyState.next.clipPlanes->plane[1] = *plane;
                pxyState.next.clipPlanes->angle[1] = *angle;
            }
            pxyState.next.renderStatus |= NML_RENDER_CLIP_PLANE_PAIR;
            pxyState.next.clipPlaneCount++;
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

        if (renderState->next.clipPlanes == 0) {
            renderState->next.clipPlanes = x3_xglPacketReserve(5);
        }
        planes = renderState->next.clipPlanes;
        planes->plane[0] = *plane;
        renderState->next.clipPlaneCount = 1;
        planes->angle[0] = *angle;
        renderState->next.breakupMode = maskedPlaneCount;
        renderState->next.breakupMask = planeMask;
        renderState->next.breakupPush = z;
        renderState->next.breakupProgress = x;
        renderState->next.renderStatus |= 0x8000;
        renderState->next.breakupScale = y;
        renderState->next.renderLevel |= 8;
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
void x3_xglVectorScale(Vector4 *destination, Vector4 *source, float scale);
void x3_xglVectorScaleXYZ(Vector4 *destination, const Vector4 *source, float scale);
f32 x3_xglPointLength(void *from, void *to);
void x3_xglMatrixScale(Matrix *destination, Matrix *source, Vector4 *scale);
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
    PxyShadow *shadow = pxyState.next.currentShadow;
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
        if (pxyState.next.drawMatrix.rows[3][0] != 0.0f || pxyState.next.drawMatrix.rows[3][1] != 0.0f ||
            pxyState.next.drawMatrix.rows[3][2] != 0.0f) {
        }
        if (pxyState.next.fadeMetric < 139000.0f) {
            pxyState.next.shadowMode = 0;
            return;
        } else if (pxyState.next.fadeMetric < 173000.0f) {
            pxyState.next.shadowAlpha *= 1.0f - (173000.0f - pxyState.next.fadeMetric) / 34000.0f;
        }
    }
    if (pxyState.next.currentShadow == 0) {
        pxyState.next.currentShadow = x3_nml_frame_alloc(sizeof(PxyShadow));
    }
    shadow = pxyState.next.currentShadow;
    QuadwordCopy(&shadow->center, &pxyState.next.modelPosition);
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
    if (pxyState.next.currentLight->shadows[0].w == 0.0f) {
        direction.x = pxyState.next.currentLight->directions[0][0];
        direction.y = 2.0f;
        direction.z = pxyState.next.currentLight->directions[0][2];
        direction.w = 1.0f;
        if (pxyState.drawFlags & 0x10) {
            direction.y = pxyState.next.currentLight->directions[0][1];
        }
    } else {
        direction.x = pxyState.next.currentLight->shadows[0].x;
        direction.y = pxyState.next.currentLight->shadows[0].y;
        direction.z = pxyState.next.currentLight->shadows[0].z;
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
                pxyState.next.renderStatus &= ~0x2;
            } else if ((pxyState.drawFlags & 0x10) && x3_xglCullingPollCheck(camera, &shadow->bounds)) {
                pxyState.next.renderStatus &= ~0x2;
            }
            if ((pxyState.next.renderStatus & 0x20) && (pxyState.next.renderStatus & 0x10)) {
                pxyState.next.renderStatus &= ~0x2;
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
        /* PORT: the original's screen width, 512: the projector places the shadow on the texture
         * page, whose region does not grow with a wider picture. */
        offset.vector.x -= (ZR_GAME_WIDTH - size.vector.x) * 0.5f;
        offset.vector.y -= (x3_gRenderStateBlock.frame_height - size.vector.y) * 0.5f;
        x3_xglMatrixStackTrans(&offset.vector);
        x3_xglMatrixStackScale(&scale.vector);
        x3_xglMatrixStackMul(inverse.rows);
        x3_xglMatrixStackSave(shadow->project.rows);
        memset(&shadow->lighting, 0, sizeof(shadow->lighting));
        if (pxyState.next.shadowMode == 4) {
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
        shadow->scale.vector.x = zgs_console_div(64.0f, zoom * 128.0f);
        shadow->scale.vector.y = zgs_console_div(64.0f, zoom * 128.0f);
        shadow->unk330 = 0;
        shadow->clutOffset = 0;
        shadow->psm = PXY_SHADOW_FORMAT_32;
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
            /* The shadow texture is the picture page at frameBase in the format psm. Only the
             * 32-bit format, which is the one set above, has the whole page as its sheet. */
            shadow->tex0 = shadow->psm;
            if (shadow->psm == PXY_SHADOW_FORMAT_32) {
                texWidth = 0x200;
                texHeight = 0x200;
            }
            wrapU = shadow->repeatU ? PXY_WRAP_REGION_REPEAT : PXY_WRAP_REGION_CLAMP;
            wrapV = shadow->repeatV ? PXY_WRAP_REGION_REPEAT : PXY_WRAP_REGION_CLAMP;
            minU = shadow->repeatU ? shadow->width - 1 : shadow->x;
            maxU = shadow->repeatU ? shadow->x : shadow->x + shadow->width - 1;
            minV = shadow->repeatV ? shadow->height - 1 : shadow->y;
            maxV = shadow->repeatV ? shadow->y : shadow->y + shadow->height - 1;
            shadow->clamp = PXY_WRAP_VALUE(wrapU, wrapV, minU, maxU, minV, maxV);
            shadow->uv.vector.y = zgs_console_div((float)shadow->width, (float)texWidth);
            shadow->uv.vector.x = zgs_console_div((float)shadow->x, (float)texWidth) + shadow->uv.vector.y * 0.5f;
            shadow->uv.vector.w = zgs_console_div(-(float)shadow->height, (float)texHeight);
            shadow->uv.vector.z = zgs_console_div((float)shadow->y, (float)texHeight) - shadow->uv.vector.w * 0.5f;
            x3_xglVectorScaleXYZ(&shadow->direction, &shadow->direction, -1.0f);
            shadow->lighting.direction.x = shadow->direction.x;
            shadow->lighting.direction.y = shadow->direction.y;
            shadow->lighting.direction.z = shadow->direction.z;
            shadow->lighting.color[0] = shadow->lighting.color[1] = shadow->lighting.color[2] = 1.0f;
        }
    }
}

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
 * first caller value of the tracks, a kind equal to the mode takes the second. */
void x3_pxyTrackValueFromRecord(const PxyModelHeader *unused_arg0, PxyTrackRecord *trackRecord, s32 trackIndex) {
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
        trackValueSlot = &x3_gPxyModelRenderStateStorage.next.trackValues[trackValueIndex / 4][trackValueIndex % 4];
        if (trackValueKind == 0) {
            zeroKindTrackValue = x3_gPxyModelRenderStateStorage.next.trackCallerA;
            *trackValueSlot = zeroKindTrackValue;
            return;
        }
        if (trackValueKind == trackValueMode) {
            matchedKindValue = x3_gPxyModelRenderStateStorage.next.trackCallerB;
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

/*
 * The tracks of a model advance by a whole frame of their time once per logic frame. A picture at the part r below 1
 * of a logic frame (x3_StepShown) shows them at their time r of the way from the logic frame before's: the part of a
 * frame taken back from the logic frame's time. At 1, and while the animation is paused, nothing.
 */
static float track_shown_back(void) {
    return x3_gPxyModelRenderStateStorage.paused == 0 && x3_StepShown > 0.0f && x3_StepShown < 1.0f
               ? 1.0f - x3_StepShown
               : 0.0f;
}

/*
 * PORT: evaluates a PXY track keyframe curve on sub-frame pictures (>30 FPS). Artists authored many
 * screen/hologram flipbooks and loop-reset keys without the step-key LSB bit, relying on PS2's
 * integer-only 30 Hz sampling. Hold 1-tick/sub-tick discrete jumps, flat holds, and loop-wrap resets
 * so screens do not smear, bounce, wobble, or flash backwards across texture sheets at >30 FPS.
 */
static float pxy_interpolate_track_shown(int count, Vector4 *keyframes, float time, float weight, int maxTime,
                                         int isUv) {
    int i;
    float t0, t1, y0, y1, dt, dy;

    if (count <= 0) {
        return 0.0f;
    }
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
    t0 = keyframes[i].x;
    t1 = keyframes[i + 1].x;
    y0 = keyframes[i].y;
    y1 = keyframes[i + 1].y;
    if (weight >= PXY_KEY_HOLD_WEIGHT) {
        union {
            float value;
            u32 bits;
        } key;

        key.value = y0;
        if (key.bits & PXY_KEY_HELD_BIT) {
            return y0;
        }
    }
    dt = t1 - t0;
    dy = __builtin_fabsf(y1 - y0);
    if (dt <= 1.05f) {
        if (dy <= 1e-5f || dt < 0.95f) {
            return y0;
        }
        /* A per-tick UV track jumping >= 6% of the texture in a single 30 Hz tick (e.g. 1/16, 1/8, 1/4
         * spritesheet cells) is a discrete flipbook, not a continuous scroll. */
        if (isUv && dy >= 0.06f) {
            return y0;
        }
        if (t1 >= (float)maxTime - 1e-3f && dy >= 0.04f) {
            int continuous = 0;
            if (i > 0) {
                float pDt = t0 - keyframes[i - 1].x;
                if (pDt > 1e-4f) {
                    float v = (y1 - y0) / dt;
                    float vPrev = (y0 - keyframes[i - 1].y) / pDt;
                    if (v * vPrev > 0.0f &&
                        __builtin_fabsf(v - vPrev) <= 0.5f * __builtin_fabsf(vPrev) + 0.02f) {
                        continuous = 1;
                    }
                }
            }
            if (!continuous) {
                return y0;
            }
        }
        if (dy >= 0.04f) {
            float v = (y1 - y0) / dt;
            int prevFlatOrOpp = 0;
            int nextFlatOrOpp = 0;
            if (i > 0) {
                float pDt = t0 - keyframes[i - 1].x;
                if (pDt > 1e-4f) {
                    float vPrev = (y0 - keyframes[i - 1].y) / pDt;
                    if (__builtin_fabsf(vPrev) < 0.1f * __builtin_fabsf(v) || v * vPrev < 0.0f) {
                        prevFlatOrOpp = 1;
                    }
                }
            }
            if (i + 2 < count) {
                float nDt = keyframes[i + 2].x - t1;
                if (nDt > 1e-4f) {
                    float vNext = (keyframes[i + 2].y - y1) / nDt;
                    if (__builtin_fabsf(vNext) < 0.1f * __builtin_fabsf(v) || v * vNext < 0.0f) {
                        nextFlatOrOpp = 1;
                    }
                }
            }
            if (prevFlatOrOpp || nextFlatOrOpp || (i == 0 && i + 2 == count)) {
                return y0;
            }
        }
    }
    return x3_pxyKeyInterpolate(&keyframes[i], &keyframes[i + 1], time, 1.0f);
}

/* The time of an entry of the tracks that choose a branch, at the part of the logic frame: taken back across the
 * start of its loop to its end. */
static float track_shown_time(int fixedTime, int loopStart, int loopEnd) {
    float time = (float)(fixedTime / 256) + (float)(fixedTime % 256) / 256.0f - track_shown_back();

    if (time < (float)loopStart && loopEnd > loopStart) {
        time += (float)(loopEnd - loopStart);
    }
    return time;
}

/* Advances the track values of a model header. A header with PXY_HEADER_TRACK_VALUES gets each track record
 * interpolated at animTime into trackValues (kinds 0 and 1 wrapped into [-8, 8]). A header with
 * PXY_HEADER_BEST_RECORDS gets its loop times advanced and its best branch stored in trackBestRecords. The
 * update runs when the header is not in the tracked list yet or render status 0x100 is set. A water header is then
 * updated too. */
void x3_pxyUpdateHeaderTracks(PxyModelHeader *header) {
    int i;
    int trackedIndex;

    trackedIndex = -1;
    for (i = 0; i < x3_gPxyModelRenderStateStorage.unk690; i++) {
        if (x3_gPxyModelRenderStateStorage.flagSearchHeaders[PXY_TRACKED_HEADER_BASE + i] == header) {
            trackedIndex = i;
            break;
        }
    }
    if (trackedIndex < 0 || (x3_gPxyModelRenderStateStorage.next.renderStatus & PXY_STATUS_FLAG_100) != 0) {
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
                value = x3_gPxyModelRenderStateStorage.next.animTime;
                if (trackPart->trackValueMode != 0) {
                    x3_pxyTrackValueFromRecord(header, trackPart, k);
                    continue;
                }
                /* A draw run between two logic frames (x3_StepDrawRun) evaluates the tracks at the time the logic
                 * frame reached. */
                if (x3_gPxyModelRenderStateStorage.paused == 0 && !x3_StepDrawRun) {
                    trackPart->time = trackPart->time + 256;
                }
                if ((x3_gPxyModelRenderStateStorage.next.renderStatus & PXY_STATUS_FLAG_100) == 0) {
                    /* The time is 24.8 fixed point. A picture at the part r of a logic frame shows the time r of the
                     * way from the logic frame before's (track_shown_back). */
                    value =
                        (float)(trackPart->time / 256) + (float)(trackPart->time % 256) / 256.0f - track_shown_back();
                }
                if (trackPart->maxTime > trackPart->minTime) {
                    float span = (float)(trackPart->maxTime - trackPart->minTime);
                    value = zgs_console_fmod(value, span);
                    if (value < 0.0f) {
                        value += span;
                    }
                    value += (float)trackPart->minTime;
                } else {
                    value = (float)trackPart->maxTime;
                }
                if (zstep_active() && x3_StepShown < 1.0f) {
                    int isUv = (trackPart->trackValueKind == 0 || trackPart->trackValueKind == 1);
                    result = pxy_interpolate_track_shown(trackPart->keyCount, trackPart->keys, value, track->weight,
                                                         trackPart->maxTime, isUv);
                } else {
                    result = x3_pxyInterpolateKeys(trackPart->keyCount, trackPart->keys, value, track->weight);
                }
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
                x3_gPxyModelRenderStateStorage.next.trackValues[(k + 1) / 4][(k + 1) % 4] = result;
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
                if (x3_gPxyModelRenderStateStorage.paused == 0 && !x3_StepDrawRun) {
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
                                                      track_shown_time(entry->time, entry->loopStart, entry->loopEnd),
                                                      track->weight);
                    }
                    if (best < value) {
                        best = value;
                        bestIndex = i;
                    }
                }
                x3_gPxyModelRenderStateStorage.next.trackBestRecords[k].best = best;
                x3_gPxyModelRenderStateStorage.next.trackBestRecords[k].rawWords[PXY_BEST_INDEX] = bestIndex;
                x3_gPxyModelRenderStateStorage.next.trackBestRecords[k].rawWords[PXY_BEST_COUNT] = entry->count;
            }
        }
    }
    if (header->waterFlag != 0) {
        x3_tiWaterObjectUpdate(header, x3_gPxyModelRenderStateStorage.paused || x3_StepDrawRun);
    }
}

/* Places one draw slot's batch: overlay packets (header flags 0x81) and separate batches (batch flag 0x100000) go to
 * their own lists. Other batches are linked into the depth-sorted list through nextBatch, from the list head at
 * tail.unk2000. */
void x3_pxyDrawSlotSortBatch(PxyDrawSlot *drawSlot, PxyPacket *packet) {
    PxyBatchTable *batchTable;
    PxyBatch *batch;
    int sortCursor;

    if (drawSlot == 0) {
        return;
    }
    batchTable = &pxyState.batchTables[0];
    batch = &batchTable->batches[batchTable->tail.count];
    if (packet->modelHeader->flags & 0x81) {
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
    if (packet->shadowMode && !x3_frame_dynamic_shadows() &&
        pxyState.shadowBatchCount < (int)(sizeof(pxyState.shadowBatches) / sizeof(pxyState.shadowBatches[0]))) {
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
void x3_pxyDrawSlotAppendBatch(PxyDrawSlot *drawSlot, PxyPacket *packet) {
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

/* Fade metric of a point for a camera: its view depth scaled by scale over tan(half the field of view).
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
    fadeMetric = zgs_console_div((float)screen.z * scale, tanf(camera->travel.fov * 0.5f));
    if (fadeMetric < 0.0f) {
        fadeMetric = 10000000.0f;
    }
    return fadeMetric;
}

#define BYTE_OFFSET(base, off) ((u8 *)(base) + (off))

/* The model's bounding sphere in world space: the centre through the draw matrix, the radius
 * the larger one of the pack and its sub pack, scaled. The shadow heights follow the model's height. */
void x3_pxyCalcModelBounds(PxyModelHeader *modelHeader) {
    DoublewordVector4 sphere;
    PxyModelHeader *subPack;

    x3_xglVectorScaleXYZ(&sphere.vector, &pxyState.next.modelPosition,
                         zgs_console_div(1.0f, pxyState.next.modelScaleMax));
    if (pxyState.next.jointMatrices == 0) {
        QuadwordCopy(&sphere, &modelHeader->sphere);
    }
    sphere.vector.w = 1.0f;
    x3_xglVectorMulMat(&pxyState.next.modelPosition, pxyState.next.drawMatrix.rows, &sphere.vector);
    QuadwordCopy(&sphere, &pxyState.next.modelPosition);
    subPack = (PxyModelHeader *)BYTE_OFFSET(modelHeader, modelHeader->subPackOffset);
    if (subPack->sphere.w < modelHeader->sphere.w) {
        sphere.vector.w = modelHeader->sphere.w * pxyState.next.modelScaleMax;
    } else {
        sphere.vector.w = subPack->sphere.w * pxyState.next.modelScaleMax;
    }
    pxyState.next.modelPosition.w = sphere.vector.w;
    pxyState.boundSphere = sphere;
    pxyState.next.shadowHeightLower += pxyState.next.drawMatrix.rows[3][1];
    pxyState.next.shadowHeightUpper += pxyState.next.drawMatrix.rows[3][1];
    pxyState.next.fadeMetric = x3_pxyCalcFadeMetric(0, &pxyState.next.modelPosition, sphere.vector.w);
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
    modelHeader = x3_gPxyModelRenderStateStorage.next.modelHeader;
    forceMask = (x3_gPxyModelRenderStateStorage.next.renderStatus & 0x200000) |
                (x3_gPxyModelRenderStateStorage.drawFlags & 0x1000);
    x3_xglMatrixUnit(clipMatrix);
    for (i = 0; i < 4; i++) {
        camera = x3_xglStudioSelectGetActiveCamera(i);
        if (x3_pxyCameraEnabled[i] != 0 && camera != 0) {
            if ((x3_gPxyModelRenderStateStorage.next.renderStatus & 0x800) ||
                (x3_gPxyModelRenderStateStorage.next.renderLevel & 0x8) || (modelHeader->flags & 0x88) ||
                forceMask != 0) {
                x3_gPxyModelRenderStateStorage.next.cameraVisible[i] = 1;
            } else {
                x3__ModelCalcClipInitMat1(camera->volume[0].planeSet[0], clipMatrix);
                visible = x3__ModelCalcClipMat1(&x3_gPxyModelRenderStateStorage.boundSphere.vector);
                if (visible && (modelHeader->flags & 2)) {
                    visible = x3_xglCullingPollCheck(camera, &x3_gPxyModelRenderStateStorage.boundSphere.vector) == 0;
                }
                /* PORT: the free camera's switch "no culling" keeps every model (x3_freecam.h). */
                if (x3_freecam_draws_all(camera)) {
                    visible = 1;
                }
                if ((x3_gPxyModelRenderStateStorage.next.cameraVisible[i] = visible)) {
                    anyVisible = 1;
                } else if ((x3_gPxyModelRenderStateStorage.next.renderLevel & 0x80) &&
                           x3_gPxyModelRenderStateStorage.next.globalMatrices != 0 &&
                           !(x3_gPxyModelRenderStateStorage.drawFlags & 0x10)) {
                    int j;

                    x3__ModelCalcClipInitMat1(camera->volume[0].planeSet[0], clipMatrix);
                    for (j = 0; j < modelHeader->nJointMatrix; j++) {
                        if (x3__ModelCalcClipMat1(&x3_gPxyModelRenderStateStorage.next.globalMatrices[j].vectors[3])) {
                            x3_gPxyModelRenderStateStorage.next.cameraVisible[i] = 1;
                            anyVisible = 1;
                            break;
                        }
                    }
                }
            }
            if (x3_gPxyModelRenderStateStorage.next.renderStatus & 0x2) {
                x3_gPxyModelRenderStateStorage.next.cameraVisible[i] = 1;
            }
        }
    }
    if (anyVisible == 0) {
        if (!(x3_gPxyModelRenderStateStorage.next.renderStatus & 0x800) &&
            !(x3_gPxyModelRenderStateStorage.next.renderLevel & 0x8) && !(modelHeader->flags & 0x88) &&
            forceMask == 0) {
            x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x10;
        }
    }
    if (x3_gPxyModelRenderStateStorage.hideRequested != 0 && x3_gPxyModelRenderStateStorage.next.frameMask == 0) {
        x3_gPxyModelRenderStateStorage.next.renderStatus |= 0x10;
    }
    if (x3_gPxyModelRenderStateStorage.next.renderStatus & 0x10) {
        x3_gPxyModelRenderStateStorage.modelHiddenFlag = 1;
    }
}

/* The per-camera fog factors of one geometry, at pxyState.next.geometryFogFactors. */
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

    if (!(pxyState.next.renderStatus & 1)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (x3_pxyCameraEnabled[i] != 0) {
            if (pxyState.next.renderStatus & 0x400) {
                pxyState.next.cameraFog[i] = 0xA00;
            } else {
                pxyState.next.cameraFog[i] = x3_nmlModelGetFogParaStudio(&pxyState.boundSphere.vector, i) << 4;
            }
            if (pxyState.next.geometryFogFactors != 0) {
                for (j = 0; j < modelHeader->geometryCount; j++) {
                    AlignedVector4 position;

                    pxyVectorAddXYZ(&position, (Vector4 *)pxyState.next.partMatrices[j].rows[3],
                                    &pxyState.boundSphere.vector);
                    ((PxyGeometryFog *)pxyState.next.geometryFogFactors)[j].camera[i] =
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
    int all;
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
        part = x3_gPxyModelRenderStateStorage.next.parts;
        mask64 = 0;
        if ((header->nJointMatrix != 0 && x3_gPxyModelRenderStateStorage.next.jointMatrices != 0) ||
            (x3_gPxyModelRenderStateStorage.next.renderLevel & PXY_LEVEL_FLAG_8)) {
            mask64 = 0xF;
        }
        /* PORT: the free camera's switch "no culling" keeps every part (x3_freecam.h). */
        all = x3_freecam_draws_all(cam) ? 1 : 0;
        x3__ModelCalcClipInitMat1(cam->volume[0].planeSet[0], x3_gPxyModelRenderStateStorage.next.drawMatrix.rows);
        if ((x3_gPxyModelRenderStateStorage.next.renderStatus & PXY_STATUS_FLAG_800) ||
            (header->flags & (PXY_HEADER_FLAG_8 | PXY_HEADER_FLAG_80))) {
            int bits = (1 << camera) & 0xFF;
            int visible;
            int partBits;
            int hit;
            for (k = 0; k < header->partCount; k++, part++) {
                partBits = (part->flags & (PXY_PART_FLAG_20 | PXY_PART_FLAG_40)) ? bits : 0;
                x3_xglMatrixMul(product, x3_gPxyModelRenderStateStorage.next.drawMatrix.rows,
                                x3_gPxyModelRenderStateStorage.next.partMatrices[part->matrixIndex].rows);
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
                x3_gPxyModelRenderStateStorage.next.partVisibilityFlags[k] |=
                    (((visible & hit) | all) << camera) | mask64 | partBits;
            }
        } else {
            int bits = (1 << camera) & 0xFF;
            int visible;
            int partBits;
            int hit;
            visBits = x3_gPxyModelRenderStateStorage.next.partVisibilityFlags;
            for (k = 0; k < header->partCount; part++, k++) {
                visible = 1;
                partBits = (part->flags & (PXY_PART_FLAG_20 | PXY_PART_FLAG_40)) ? bits : 0;
                /* QuadwordCopy: the original copies the 16-byte sphere with lq/sq. Plain C struct copies compile to
                 * ld/sd or lwl/lwr */
                QuadwordCopy(&sphere.vector, &part->sphere);
                sphere.elements[SPHERE_RADIUS] *= x3_gPxyModelRenderStateStorage.next.modelScaleMax;
                if (x3_gPxyModelRenderStateStorage.next.modelHeader->flags & PXY_HEADER_FLAG_1) {
                    if (x3_xglCullingVolumeCount()) {
                        visible = x3_xglCullingPollCheck(cam, &sphere.vector) == 0;
                    }
                }
                x3__ModelCalcClipInitMat1(cam->volume[0].planeSet[0],
                                          x3_gPxyModelRenderStateStorage.next.drawMatrix.rows);
                hit = x3__ModelCalcClipMat1(&sphere.vector);
                *visBits++ |= (((visible & hit) | all) << camera) | mask64 | partBits;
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
/* Bits of the per-part flag bytes (PxyPacket.partFlags). */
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

/* Draw entry INDEX of ENTRIES. */
#define PXY_ENTRY_AT(entries, index) (&(entries)[index])
#define PXY_HEADER_AT(header, offset) ((void *)((u8 *)(header) + (offset)))

void x3_pxyUpdateHeaderTracks(PxyModelHeader *header);
void x3_pxyCalcFogFactors(PxyModelHeader *header);
void x3_pxyCalcPartVisibility(PxyModelHeader *header);
void x3_pxySetupShadowProjector(PxyModelHeader *header);
void x3_pxyDrawSlotSortBatch(PxyDrawSlot *slot, PxyPacket *packet);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixStackMulVector(Vector4 *transformedVector, const Vector4 *vector);
void *x3_xglPacketCopy16(const void *data, unsigned int qwc);

/* Validates a "pxy" model, sets up its per-model state and queues its parts as draw batches. 1 when the model is
 * rejected. */
int x3_pxySubmitModel(PxyModelHeader *modelHeader) {
    XglCamera *camera;
    PxyDrawSlot *newSlot;
    PxyDrawSlot *slot;
    PxyRowBits vector;
    Vector4 direction;
    PxySortWork work;
    PxyPacket *parentPacket;
    int i;
    float fadeFullDistance;
    float fadeZeroDistance;
    float fadeFactor;
    PxyPacket *packet;
    PxyDrawPartRange *range;
    PxyDrawPartRange *translucentRange;
    PxyDrawEntry *entry;
    PxyDrawEntry *translucentEntry;
    PxyBatchTable *table;
    PxyBatch *batch;
    PxyBatchTable *translucentTable;
    PxyBatch *translucentBatch;
    PxySortWork *w;

    camera = x3_xglStudioSelectGetActiveCamera(pxyState.next.activeCameraIndex);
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
    if ((uintptr_t)modelHeader & 0xF) {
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
    if (((modelHeader->flags & 0x100) && (pxyState.drawFlags & 8)) || (pxyState.next.stateFlags3E4 & 8)) {
        pxyState.drawFlags |= 4;
    }
    if (modelHeader->flags & 0x800) {
        pxyState.drawFlags |= 0x8000;
    }
    if ((pxyState.drawFlags & 0x20) && !(pxyState.next.renderLevel & 0x100)) {
        pxyState.next.fogParams = pxyState.globalFogParams;
        pxyState.next.fogColor = pxyState.globalFogColor;
        pxyState.next.renderStatus |= 1;
    }
    if (modelHeader->flags & 0x400) {
        pxyState.next.renderStatus |= 0x1000;
    } else if (modelHeader->flags & 0x481) {
        pxyState.next.renderStatus |= 0x1000;
    }
    if (modelHeader->flags & 2) {
        if (pxyState.next.shadowMode == 1 || pxyState.next.shadowMode == 5 || pxyState.next.shadowMode == 4) {
            pxyState.next.renderLevel |= 0x80;
        }
    }
    if (pxyState.next.renderLevel & 0x10) {
        pxyState.next.frameMask = -1;
    }
    if (pxyState.drawFlags & 0x80) {
        pxyState.next.fogColor.vector.x = 0;
        pxyState.next.fogColor.vector.y = 0;
        pxyState.next.fogColor.vector.z = 0;
    }
    if (pxyState.drawFlags & 0x400) {
        pxyState.next.renderStatus |= 0x40000;
    }
    if (pxyState.next.renderStatus & 0x400) {
        pxyState.next.renderStatus |= 1;
        pxyState.next.fogColor.vector.x = 255.0f;
        pxyState.next.fogColor.vector.y = 255.0f;
        pxyState.next.fogColor.vector.z = 255.0f;
    }
    if (pxyState.next.currentLight->shadows[0].w == 0.0f) {
        vector.row.component[0] = pxyState.next.currentLight->directions[0][0];
        vector.row.component[2] = pxyState.next.currentLight->directions[0][2];
    } else {
        vector.row.component[0] = pxyState.next.currentLight->shadows[0].x;
        vector.row.component[2] = pxyState.next.currentLight->shadows[0].z;
    }
    if (vector.row.component[0] == 0.0f && vector.row.component[2] == 0.0f) {
        pxyState.next.renderStatus |= 0x20;
    }
    pxyState.batchedModelCount++;
    pxyState.next.modelHeader = modelHeader;
    pxyState.next.parts = PXY_HEADER_AT(modelHeader, modelHeader->partOffset);
    pxyState.next.partRanges = PXY_HEADER_AT(modelHeader, modelHeader->rangeOffset);
    pxyState.next.headerTable58 = PXY_HEADER_AT(modelHeader, modelHeader->offset58);
    pxyState.next.headerTable6C = PXY_HEADER_AT(modelHeader, modelHeader->geometryOffset);
    pxyState.next.headerTable3C = PXY_HEADER_AT(modelHeader, modelHeader->offset3C);
    pxyState.next.defaultPartMatrices = PXY_HEADER_AT(modelHeader, modelHeader->entryMatrixOffset);
    pxyState.next.defaultJointMatrices = PXY_HEADER_AT(modelHeader, modelHeader->offset70);
    pxyState.next.headerTable64 = PXY_HEADER_AT(modelHeader, modelHeader->jointMatrixOffset);
    pxyState.next.headerTable74 = PXY_HEADER_AT(modelHeader, modelHeader->offset74);
    pxyState.next.headerTable78 = PXY_HEADER_AT(modelHeader, modelHeader->offset78);
    if ((pxyState.next.renderStatus & 0x800) || (modelHeader->flags & 0x88)) {
        if (pxyState.next.renderStatus & 1) {
            pxyState.next.geometryFogFactors = x3_xglPacketReserve(modelHeader->geometryCount);
        }
    }
    pxyState.next.partVisibilityFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
    x3_xglVectorScaleXYZ(&pxyState.next.modelPosition, &pxyState.next.modelPosition, pxyState.next.modelScaleMax);
    memset(pxyState.next.partVisibilityFlags, PXY_PART_VISIBLE, modelHeader->partCount);
    if (pxyState.next.secondPartMask != 0) {
        pxyState.next.secondPartFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
        memset(pxyState.next.secondPartFlags, 0xFF, modelHeader->partCount);
    } else {
        pxyState.next.secondPartFlags = 0;
    }
    if (pxyState.next.partMatrices == 0) {
        pxyState.next.partMatrices = pxyState.next.defaultPartMatrices;
    }
    x3_xglMatrixInverse(pxyState.next.drawInverseMatrix.rows, pxyState.next.drawMatrix.rows);
    if ((pxyState.next.renderStatus & 0xE000) && pxyState.next.clipPlanes != 0) {
        vector.row = (Vector4Elements){{0.0f, 0.0f, 1.0f, 0.0f}};
        for (i = 0; i < pxyState.next.clipPlaneCount; i++) {
            pxyState.next.clipPlanes->plane[i].row.component[3] = 1.0f;
            x3_xglMatrixStackLoad(pxyState.next.drawInverseMatrix.rows);
            x3_xglMatrixStackMulVector(&pxyState.next.clipPlanes->plane[i].row.vector,
                                       &pxyState.next.clipPlanes->plane[i].row.vector);
            x3_xglMatrixStackRotY(pxyState.next.clipPlanes->angle[i].row.component[1]);
            x3_xglMatrixStackRotX(pxyState.next.clipPlanes->angle[i].row.component[0]);
            x3_xglMatrixStackMulVector(&vector.row.vector, &vector.row.vector);
            vector.row.component[3] = -(vector.row.component[0] * pxyState.next.clipPlanes->plane[i].row.component[0] +
                                        vector.row.component[1] * pxyState.next.clipPlanes->plane[i].row.component[1] +
                                        vector.row.component[2] * pxyState.next.clipPlanes->plane[i].row.component[2]);
            pxyState.next.clipPlanes->plane[i] = vector;
            pxyState.next.clipPlanes->angle[i].row.component[0] = pxyState.next.clipPlanes->angle[i].row.component[2];
            pxyState.next.clipPlanes->angle[i].row.component[1] = pxyState.next.clipPlanes->angle[i].row.component[3];
            pxyState.next.clipPlanes->angle[i].row.component[2] = pxyState.next.clipPlanes->angle[i].row.component[0] +
                                                                  pxyState.next.clipPlanes->angle[i].row.component[1];
        }
    }
    if (pxyState.next.parentHeader != 0) {
        int index;
        int remaining;

        index = pxyState.slotWriteIndex;
        remaining = PXY_SLOT_COUNT;
        do {
            if (--index < 0) {
                index = PXY_SLOT_COUNT - 1;
            }
            remaining--;
            if (pxyState.slots[index].packet != 0 &&
                pxyState.slots[index].packet->modelHeader == pxyState.next.parentHeader) {
                slot = &pxyState.slots[index];
                parentPacket = slot->packet;
                pxyState.next.currentLight = parentPacket->currentLight;
                pxyState.next.currentShadow = parentPacket->currentShadow;
                pxyState.next.shadowMatrix = parentPacket->shadowMatrix;
                if (pxyState.next.txyBlock == 0) {
                    pxyState.next.txyBlock = parentPacket->txyBlock;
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
        if (pxyState.next.fadeMetric < fadeZeroDistance) {
            pxyState.next.reflTransparency = 0;
            pxyState.next.fadeAlpha = 0;
        } else if (pxyState.next.fadeMetric < fadeFullDistance) {
            pxyState.next.reflTransparency *= 1.0f - zgs_console_div((fadeFullDistance - pxyState.next.fadeMetric),
                                                                     (fadeFullDistance - fadeZeroDistance));
            pxyState.next.fadeAlpha *= 1.0f - zgs_console_div((fadeFullDistance - pxyState.next.fadeMetric),
                                                              (fadeFullDistance - fadeZeroDistance));
        }
        if (pxyState.next.renderLevel & 0x800) {
            pxyState.next.reflTransparency = 0;
        }
        if (pxyState.next.reflTransparency == 0.0f) {
            pxyState.next.renderLevel |= 0x800;
        }
    }
    if (pxyState.next.renderLevel & 0x1000) {
        float visibleDistance;
        float hiddenDistance;

        visibleDistance = 223000.0f;
        hiddenDistance = 209000.0f;
        fadeFactor = 1.0f;
        if (pxyState.next.fadeMetric < hiddenDistance) {
            fadeFactor = 0;
        } else if (pxyState.next.fadeMetric < visibleDistance) {
            fadeFactor *= 1.0f - zgs_console_div((visibleDistance - pxyState.next.fadeMetric),
                                                 (visibleDistance - hiddenDistance));
        }
        if (fadeFactor <= 0.0f) {
            x3_pxyResetGlobals();
            return 0;
        }
        if (fadeFactor < 1.0f) {
            pxyState.next.renderStatus |= 4;
            pxyState.next.reflTransparency *= fadeFactor;
            pxyState.next.transparency *= fadeFactor;
            pxyState.next.mainAlpha *= fadeFactor;
            pxyState.next.fadeAlpha *= fadeFactor;
        }
    }
    if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
        x3_pxyCalcPartVisibility(modelHeader);
        if (modelHeader->geometryCount < 0x100 && pxyState.next.hideMask != 0) {
            int index;
            PxyPart *part;

            part = pxyState.next.parts;
            for (index = 0; index < modelHeader->partCount; index++, part++) {
                if (pxyState.next.hideMask->bits[(s16)(part->matrixIndex >> 5)] &
                    (1 << (s16)(part->matrixIndex & 0x1F))) {
                    pxyState.next.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
                }
            }
        }
    }
    if ((modelHeader->flags & 0x80) && modelHeader->geometryCount < 0x100 && pxyState.next.secondPartMask != 0) {
        int index;
        PxyPart *part;

        part = pxyState.next.parts;
        for (index = 0; index < modelHeader->partCount; index++, part++) {
            u8 *mask = pxyState.next.secondPartMask;

            pxyState.next.secondPartFlags[index] = mask[part->matrixIndex];
            if (pxyState.next.secondPartFlags[index] == 0) {
                pxyState.next.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
            }
        }
    }
    if (modelHeader->nJointMatrix != 0 && pxyState.next.jointMatrices == 0) {
        pxyState.next.jointMatrices = pxyState.next.defaultJointMatrices;
    }
    /* PORT: with dynamic shadows the PS2 shadow projector / mode-3 plane passes are skipped, so
     * keep shadowMode intact without running the PS2 close-range fadeMetric cutoff (< 139000). */
    if (pxyState.next.parentHeader == 0 && !x3_frame_dynamic_shadows()) {
        switch (pxyState.next.shadowMode) {
        case 1:
        case 4:
        case 5:
            if (!(modelHeader->flags & 1)) {
                x3_pxySetupShadowProjector(modelHeader);
            }
            break;
        case 3:
            pxyState.next.shadowMatrix = x3_xglPacketReserve(4);
            x3_xglMatrixUnit(pxyState.next.shadowMatrix);
            if (pxyState.next.currentLight->shadows[0].w == 0.0f) {
                direction.x = pxyState.next.currentLight->directions[0][0];
                direction.y = 2.0f;
                direction.z = pxyState.next.currentLight->directions[0][2];
                if (pxyState.drawFlags & 0x10) {
                    direction.y = pxyState.next.currentLight->directions[0][1];
                }
            } else {
                direction.x = pxyState.next.currentLight->shadows[0].x;
                direction.y = pxyState.next.currentLight->shadows[0].y;
                direction.z = pxyState.next.currentLight->shadows[0].z;
            }
            x3_xglVectorNormal(&direction, &direction);
            if (direction.y != 0.0f) {
                pxyState.next.shadowMatrix[1][0] = -direction.x / direction.y;
                pxyState.next.shadowMatrix[1][2] = -direction.z / direction.y;
            } else {
                pxyState.next.shadowMatrix[1][0] = 0;
                pxyState.next.shadowMatrix[1][2] = 0;
            }
            pxyState.next.shadowMatrix[1][1] = 0;
            pxyState.next.shadowMatrix[3][1] = pxyState.next.drawMatrix.rows[3][1] + 0.01f;
            pxyState.next.shadowMatrix[3][0] = -pxyState.next.drawMatrix.rows[3][1] * pxyState.next.shadowMatrix[1][0];
            pxyState.next.shadowMatrix[3][2] = -pxyState.next.drawMatrix.rows[3][1] * pxyState.next.shadowMatrix[1][2];
            pxyState.next.shadowMatrix[3][1] = pxyState.next.shadowPlaneHeight + 0.01f;
            pxyState.next.shadowMatrix[3][0] = -pxyState.next.shadowPlaneHeight * pxyState.next.shadowMatrix[1][0];
            pxyState.next.shadowMatrix[3][2] = -pxyState.next.shadowPlaneHeight * pxyState.next.shadowMatrix[1][2];
            break;
        case 2: break;
        }
    }
    /* The frame keeps the copy until the frame after next (x3_nml_frame_flip). */
    packet = x3_nml_frame_copy(&pxyState.next, sizeof(PxyPacket));
    range = packet->partRanges;
    translucentRange = &packet->partRanges[1];
    entry = &pxyState.drawEntryTable[pxyState.opaqueEntryCursor];
    translucentEntry = &pxyState.drawEntryTable[pxyState.translucentEntryCursor];
    table = &pxyState.batchTables[0];
    batch = &table->batches[table->tail.count];
    translucentTable = &pxyState.batchTables[1];
    translucentBatch = &translucentTable->batches[translucentTable->tail.count];
    if (slot == 0) {
        batch->firstDrawEntry = pxyState.opaqueEntryCursor;
        batch->drawEntryCount = 0;
        batch->depth = x3_xglPointLength(&packet->modelPosition, &camera->travel.position) + pxyState.sortOffset;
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
    if ((pxyState.next.renderStatus & 0x8800) || (modelHeader->flags & 0x88)) {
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
    if (pxyState.next.stateFlags3E4 & 8) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if ((modelHeader->flags & 0x800) || (pxyState.next.renderStatus & 0x20000)) {
        batch->batchFlags |= 0x20000;
        translucentBatch->batchFlags |= 0x20000;
    }
    if (pxyState.next.renderLevel & 0x40) {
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
    if ((modelHeader->flags & 0x20) || (pxyState.next.renderStatus & 8)) {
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
            if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if ((modelHeader->flags & 1) &&
                            !(packet->partVisibilityFlags[part->index] & PXY_PART_CAMERA_MASK)) {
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
            if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
                            continue;
                        }
                        if (part->flags & 0x10) {
                            continue;
                        }
                        if ((modelHeader->flags & 1) &&
                            !(packet->partVisibilityFlags[part->index] & PXY_PART_CAMERA_MASK)) {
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
    if (!(packet->stateFlags3E4 & 1)) {
        int layer;
        int count;
        int k;
        int m;
        PxyPart *part;

        if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
            for (layer = modelHeader->layerCount - 1; layer >= 0; layer--) {
                part = &packet->parts[translucentRange->first];
                if (modelHeader->flags & 0x200) {
                    for (k = 0; k < translucentRange->count; k++, part++) {
                        if (part->layer == layer) {
                            if (packet->partVisibilityFlags[part->index] & PXY_PART_MERGED) {
                                continue;
                            }
                            if (((part->flags & 0x80) || !(part->flags & 0x40)) && !(part->flags & 0x200)) {
                                if (!(part->flags & 0x240)) {
                                    if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
                                        continue;
                                    }
                                    if ((modelHeader->flags & 1) &&
                                        !(packet->partVisibilityFlags[part->index] & PXY_PART_CAMERA_MASK)) {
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
                                            packet->partVisibilityFlags[part->index] |= PXY_PART_MERGED;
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
                                if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
                                    continue;
                                }
                                if ((modelHeader->flags & 1) &&
                                    !(packet->partVisibilityFlags[part->index] & PXY_PART_CAMERA_MASK)) {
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
                        w->matrixSet = pxyState.next.globalMatrices;
                        w->matrices = pxyState.next.jointMatrices;
                        QuadwordCopyMatrix(w->matrix, pxyState.next.drawMatrix.rows);
                        QuadwordCopy(&w->eye, &camera->travel.position);
                        for (k = 0; k < count; k++, part++) {
                            if (part->layer == layer) {
                                if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
                                    continue;
                                }
                                if ((modelHeader->flags & 1) &&
                                    !(packet->partVisibilityFlags[part->index] & PXY_PART_CAMERA_MASK)) {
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
                                memcpy(w->out, PXY_ENTRY_AT(w->entries, (*w->cursor)->start),
                                       (*w->cursor)->count * sizeof(PxyDrawEntry));
                                w->out += (*w->cursor)->count;
                            }
                            memcpy(PXY_ENTRY_AT(w->entries, w->group->start), w->buffer,
                                   w->group->entryCount * sizeof(PxyDrawEntry));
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

void x3_pxyDrawSlotAppendBatch(PxyDrawSlot *slot, PxyPacket *packet);

/* Queues the parts of a "pxy" model as draw batches without the validation and lighting setup of pxySubmitModel.
 * 1 when the batch tables are full. */
/* Queues one model for drawing: loads its header tables into pxyState, copies the packet and writes the opaque and
 * translucent batches and their draw entries. Returns 1 without queuing when the batch tables are full, 0 otherwise. */
int x3_pxyModelEnqueue(PxyModelHeader *modelHeader) {
    XglCamera *camera;
    PxyDrawSlot *drawSlot;
    PxyPacket *packet;
    PxyDrawPartRange *opaqueParts;
    PxyDrawPartRange *translucentParts;
    PxyDrawEntry *entry;
    PxyDrawEntry *translucentEntry;
    PxyBatchTable *table;
    PxyBatch *batch;
    PxyBatchTable *translucentTable;
    PxyBatch *translucentBatch;

    camera = x3_xglStudioSelectGetActiveCamera(pxyState.next.activeCameraIndex);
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
    if (pxyState.next.renderLevel & 0x10) {
        pxyState.next.frameMask = -1;
    }
    if (pxyState.drawFlags & 0x80) {
        pxyState.next.fogColor.vector.x = 0;
        pxyState.next.fogColor.vector.y = 0;
        pxyState.next.fogColor.vector.z = 0;
    }
    if (pxyState.drawFlags & 0x400) {
        pxyState.next.renderStatus |= 0x40000;
    }
    pxyState.batchedModelCount++;
    pxyState.next.modelHeader = modelHeader;
    pxyState.next.parts = PXY_HEADER_AT(modelHeader, modelHeader->partOffset);
    pxyState.next.partRanges = PXY_HEADER_AT(modelHeader, modelHeader->rangeOffset);
    pxyState.next.headerTable58 = PXY_HEADER_AT(modelHeader, modelHeader->offset58);
    pxyState.next.headerTable6C = PXY_HEADER_AT(modelHeader, modelHeader->geometryOffset);
    pxyState.next.headerTable3C = PXY_HEADER_AT(modelHeader, modelHeader->offset3C);
    pxyState.next.defaultPartMatrices = PXY_HEADER_AT(modelHeader, modelHeader->entryMatrixOffset);
    pxyState.next.defaultJointMatrices = PXY_HEADER_AT(modelHeader, modelHeader->offset70);
    pxyState.next.headerTable64 = PXY_HEADER_AT(modelHeader, modelHeader->jointMatrixOffset);
    pxyState.next.headerTable74 = PXY_HEADER_AT(modelHeader, modelHeader->offset74);
    pxyState.next.headerTable78 = PXY_HEADER_AT(modelHeader, modelHeader->offset78);
    pxyState.next.partVisibilityFlags = x3_xglPacketReserve(modelHeader->partCount / 16 + 1);
    x3_xglVectorScaleXYZ(&pxyState.next.modelPosition, &pxyState.next.modelPosition, pxyState.next.modelScaleMax);
    memset(pxyState.next.partVisibilityFlags, PXY_PART_VISIBLE, modelHeader->partCount);
    pxyState.next.partMatrices = pxyState.next.defaultPartMatrices;
    x3_xglMatrixInverse(pxyState.next.drawInverseMatrix.rows, pxyState.next.drawMatrix.rows);
    drawSlot = &pxyState.slots[pxyState.slotWriteIndex++];
    if (pxyState.slotWriteIndex >= PXY_SLOT_COUNT) {
        pxyState.slotWriteIndex = 0;
    }
    x3_pxyCalcModelBounds(modelHeader);
    x3_pxyCalcCameraVisibility();
    if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
        x3_pxyCalcPartVisibility(modelHeader);
        if (modelHeader->geometryCount < 0x100 && pxyState.next.hideMask != 0) {
            int index;
            PxyPart *part;

            part = pxyState.next.parts;
            for (index = 0; index < modelHeader->partCount; index++, part++) {
                if (pxyState.next.hideMask->bits[(s16)(part->matrixIndex >> 5)] &
                    (1 << (s16)(part->matrixIndex & 0x1F))) {
                    pxyState.next.partVisibilityFlags[index] &= ~PXY_PART_VISIBLE;
                }
            }
        }
    }
    packet = x3_nml_frame_copy(&pxyState.next, sizeof(PxyPacket));
    opaqueParts = packet->partRanges;
    translucentParts = &packet->partRanges[1];
    entry = &pxyState.drawEntryTable[pxyState.opaqueEntryCursor];
    translucentEntry = &pxyState.drawEntryTable[pxyState.translucentEntryCursor];
    table = &pxyState.batchTables[0];
    batch = &table->batches[table->tail.count];
    translucentTable = &pxyState.batchTables[1];
    translucentBatch = &translucentTable->batches[translucentTable->tail.count];
    batch->firstDrawEntry = pxyState.opaqueEntryCursor;
    batch->drawEntryCount = 0;
    batch->depth = x3_xglPointLength(&packet->modelPosition, &camera->travel.position) + pxyState.sortOffset;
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
    if (pxyState.next.stateFlags3E4 & 8) {
        batch->batchFlags |= 0x2000000;
        translucentBatch->batchFlags |= 0x2000000;
    }
    if (pxyState.next.renderLevel & 0x40) {
        batch->batchFlags |= 0x100000;
        translucentBatch->batchFlags |= 0x100000;
    }
    if ((modelHeader->flags & 0x20) || (pxyState.next.renderStatus & 8)) {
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
            if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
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
            if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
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
    if (!(packet->stateFlags3E4 & 1)) {
        int layer;
        int count;
        int k;
        PxyPart *part;

        if (!(pxyState.next.renderStatus & 0x10) || (pxyState.next.renderStatus & 2)) {
            for (layer = modelHeader->layerCount - 1; layer >= 0; layer--) {
                part = &packet->parts[translucentParts->first];
                count = translucentParts->count;
                for (k = 0; k < count; k++, part++) {
                    if (part->layer == layer) {
                        if (!(packet->partVisibilityFlags[part->index] & PXY_PART_VISIBLE)) {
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
    PxyEntry *entry;

    if (((1 << group) & (unsigned int)pxyState.entryGroupMask) != 0) {
        for (i = 0; i < pxyState.entryCount; i++) {
            entry = &pxyState.entryQueue[i];
            if (entry->group == group) {
                entry->draw(entry->data);
            }
        }
    }
}

void x3_pxyPlayEntryGroupFiltered(int group, int filter) {
    int i;
    PxyEntry *entry;
    register int mask;

    mask = 1 << group;
    if ((mask & pxyState.entryGroupMask) != 0) {
        for (i = 0; i < pxyState.entryCount; i++) {
            entry = &pxyState.entryQueue[i];
            if (entry->group == group) {
                if (entry->flag == filter) {
                    entry->draw(entry->data);
                }
            }
        }
    }
}

/* For the debug detectors: the entries in use of the queues, 0 the entry queue, 1 the draw
 * entry table (its opaque part from the start and its translucent part from entry 0x1000 on).
 * -1 for another queue. */
int x3_nmlModelQueueUsage(int queue, int *limit) {
    switch (queue) {
    case 0: *limit = (int)(sizeof(pxyState.entryQueue) / sizeof(pxyState.entryQueue[0])); return pxyState.entryCount;
    case 1:
        *limit = (int)(sizeof(pxyState.drawEntryTable) / sizeof(pxyState.drawEntryTable[0]));
        return pxyState.opaqueEntryCursor + (pxyState.translucentEntryCursor - 0x1000);
    default: return -1;
    }
}

/*
 * the entry queue. The original's callers queued packets of drawing registers under a key
 * (nmlModelDirectSend), which the flush sent where it played the key's group: (key % 12) >> 1, the
 * groups 0, 1 and 4 inside the passes of each camera (for the camera given as the entry's flag),
 * group 3 before the cameras, group 2 after them and group 5 with the hooks at the end of the
 * frame. Here a caller queues a draw function, which the flush calls at that place with user.
 */
void x3_nmlModelDirectDrawFlagged(int key, int flag, void (*draw)(void *user), void *user) {
    PxyEntry *entry;

    if (pxyState.flushDoneFlag != 0 || pxyState.entryCount >= PXY_ENTRY_QUEUE_LIMIT || draw == 0) {
        return;
    }
    entry = &pxyState.entryQueue[pxyState.entryCount];
    entry->data = user;
    entry->draw = draw;
    entry->flag = (unsigned char)flag;
    entry->group = (key % PXY_SEND_KEY_ROW) >> 1;
    entry->row = key / PXY_SEND_KEY_ROW;
    pxyState.entryGroupMask |= 1 << entry->group;
    pxyState.entryCount += 1;
}

void x3_nmlModelDirectDraw(int key, void (*draw)(void *user), void *user) {
    x3_nmlModelDirectDrawFlagged(key, 0, draw, user);
}

/* 2D draws queued under a key, kept in the library's frame memory until their group is played. */
typedef struct PxyDirectDraws {
    ZrState state;
    int kind;  /* X3_DRAW_ */
    int count; /* vertices */
    int width, height;
    X3DrawVertex *vertices;
} PxyDirectDraws;

static void pxy_direct_draws_play(void *user) {
    const PxyDirectDraws *draws = user;

    /* The parts of the open scene view come first. */
    x3_pxyViewClose();
    x3_draw_primitives(&draws->state, draws->kind, draws->vertices, draws->count, draws->width, draws->height);
}

void x3_nmlModelDirectPrimitives(int key, const ZrState *state, int kind, const X3DrawVertex *vertices, int count,
                                 int width, int height) {
    x3_nmlModelDirectPrimitivesFlagged(key, 0, state, kind, vertices, count, width, height);
}

void x3_nmlModelDirectPrimitivesFlagged(int key, int flag, const ZrState *state, int kind, const X3DrawVertex *vertices,
                                        int count, int width, int height) {
    PxyDirectDraws *draws;

    if (count <= 0 || (draws = x3_nml_frame_alloc(sizeof(*draws))) == 0) {
        return;
    }
    memset(draws, 0, sizeof(*draws));
    draws->vertices = x3_nml_frame_copy(vertices, (size_t)count * sizeof(*vertices));
    if (draws->vertices == 0) {
        return;
    }
    draws->state = *state;
    draws->kind = kind;
    draws->count = count;
    draws->width = width;
    draws->height = height;
    x3_nmlModelDirectDrawFlagged(key, flag, pxy_direct_draws_play, draws);
}

int x3_pxyPacketExcludesPart(PxyPacket *packet, PxyDrawWork *work) {
    if (packet->receiverPartList != 0) {
        int i = 0;

        for (i = 0; i < 16; i++) {
            if (packet->receiverPartList[i] == 0xFF) {
                break;
            }
            if (work->part->index == packet->receiverPartList[i]) {
                return 0;
            }
        }
        return 1;
    }
    return 0;
}

int x3_pxyPacketExcludesPart(PxyPacket *packet, PxyDrawWork *work);

/* A secondPartFlags byte of a part that has no second part. */
#define PXY_SECOND_PART_NONE 0xFF

/* The frame alpha passes (pxyFrameFill.c). */
void x3_pxyFrameClearAlphaMsb(int frameMask, u32 frameBase);
void x3_pxyFillFrameAlpha80(u32 frameMask, u32 frameBase);
void x3_pxyModulateFrameByAlpha(int unusedFrameBase, float unusedScale);
void x3_pxyFrameOpenDepthByAlphaMsb(u32 frameMask, u32 frameBase);

/* A part whose matrix has a strength byte draws in the second-part pass (x3_pxyDrawBatchPass), not in the others. */
static int second_part_drawn_apart(const PxyDrawWork *work) {
    return work->packet->secondPartFlags != 0 &&
           work->packet->secondPartFlags[work->part->index] != PXY_SECOND_PART_NONE;
}

/* Whether the textures of a part are sent: not while the draw flag 0x40 or the packet's state flag 4 turns them off. */
static int textures_on(const PxyPacket *packet) {
    return !(pxyState.drawFlags & 0x40) && !(packet->stateFlags3E4 & 4);
}

/* A part with flag 0x80000 draws with render status bit 0 (the fog) cleared: returns the bit taken away. */
static int fog_off_for_part(int translucent) {
    u32 status;

    if (!(pxyDrawWork->part->flags & 0x80000)) {
        return 0;
    }
    status = pxyDrawWork->packet->renderStatus;
    if (!(status & 1)) {
        return 0;
    }
    pxyDrawWork->packet->renderStatus = status & ~1u;
    x3_pxyPacketUploadFlagsAndFade(translucent);
    return 1;
}

static void fog_back_for_part(int renderBit) {
    if (renderBit) {
        pxyDrawWork->packet->renderStatus |= 1;
        x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packetFlags & 4);
    }
}

/* Draws the batches of shadow caster `caster` into its shadow texture at frameBase. */
void x3_pxyDrawShadowReceivers(int caster, u32 frameBase) {
    int i;
    PxyPacket *packet;
    PxyShadow *shadow;
    int savedPass;

    packet = pxyState.shadowBatches[caster]->packet;
    shadow = packet->currentShadow;
    savedPass = pxyState.drawPass;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    {

        x3_pxyEmitDepthMask(1, 1);
        x3_pxyEmitAlphaCorrection(1, 0);
        x3_pxyEmitTest(1, 0, 0, 0, 0, 0, 0, 1, 2);
        x3_pxyEmitClamp(shadow->clamp);
        x3_pxyEmitTextureValue(shadow->tex0);
        x3_pxyEmitBlendValue(1, shadow->alphaData);
    }
    x3_nmlPacketClrMatrixCache();
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        int pass;
        AlignedVector4 v;
        void *q;
        Matrix m;
        Vector4 box[2];
        Vector4 position;
        AlignedVector4 sphere;
        Matrix local;

        pxyDrawWork->batch = pxyState.overlayBatches[i];
        if ((pxyState.drawFlags & 0x10) && !(pxyState.drawFlags & 0x40000) &&
            (packet->shadowMode == 1 || packet->shadowMode == 4) &&
            packet->shadowHeightLower < packet->shadowHeightUpper) {
            v = (AlignedVector4){0.0f, -1.0f, 0.0f, 0.0f};
            v.w = -(v.x * packet->modelPosition.x + v.y * packet->shadowHeightLower + v.z * packet->modelPosition.z);
            if (pxyDrawWork->batch->packet->clipPlanes == 0) {
                pxyDrawWork->batch->packet->clipPlanes = x3_xglPacketReserve(5);
            }
            pxyDrawWork->batch->packet->clipPlanes->plane[0].row.vector = v;
            pxyDrawWork->batch->packet->clipPlanes->plane[1].row.vector = v;
            v = (AlignedVector4){0.0f, 1.0f, 0.0f, 0.0f};
            v.w = -(v.x * packet->modelPosition.x + v.y * packet->shadowHeightUpper + v.z * packet->modelPosition.z);
            if (pxyDrawWork->batch->packet->clipPlanes == 0) {
                pxyDrawWork->batch->packet->clipPlanes = x3_xglPacketReserve(5);
            }
            pxyDrawWork->batch->packet->clipPlanes->plane[1].row.vector = v;
            pxyDrawWork->batch->packet->clipPlaneCount = 2;
            pxyDrawWork->batch->packet->renderStatus |= 0x4000;
        }
        x3_pxyEmitTarget(1, frameBase, pxyDrawWork->batch->packet->frameMask | 0xFF000000);
        x3_pxyEmitTarget(2, frameBase, pxyDrawWork->batch->packet->frameMask | 0xFF000000);
        for (pass = 0; pass < 2; pass++) {
            pxyDrawWork->lastPacket = pxyDrawWork->batch->packet;
            pxyState.drawPass = pass;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            if (pass != 0) {
                pxyDrawWork->batch = pxyDrawWork->batch->translucent;
            }
            if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 ||
                   pxyState.camera == pxyDrawWork->batch->packet->activeCameraIndex) &&
                  pxyDrawWork->batch->packet->cameraVisible[pxyState.camera] != 0)) {
                continue;
            }
            pxyDrawWork->batch->packet->renderStatus |= 0x20000000;
            x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 4, pxyDrawWork->batch->packet);
            x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
            x3_xglMatrixStackLoad(shadow->textureInverse.rows);
            x3_xglMatrixStackMul(pxyDrawWork->batch->packet->drawMatrix.rows);
            x3_xglMatrixStackSave(m.rows);
            x3_pxyEmitShadowProjection(&m, &shadow->uv.vector);
            x3_xglMatrixUnit(m.rows);
            shadow->center.w = 1.0f;
            shadow->lighting.direction.w = 0;
            memcpy(m.rows[3], &shadow->lighting.direction, sizeof(Vector4));
            m.rows[0][3] = m.rows[3][0];
            m.rows[1][3] = m.rows[3][1];
            m.rows[2][3] = m.rows[3][2];
            m.rows[0][2] = shadow->center.x;
            m.rows[1][2] = shadow->center.y;
            m.rows[2][2] = shadow->center.z;
            m.rows[0][0] = zgs_console_div(128.0f, packet->modelPosition.w * 2.0f);
            if (packet->shadowMode == 4) {
                m.words[0][1] = 1;
            }
            if (pxyState.drawFlags & 0x20000) {
                m.words[1][0] = 1;
            }
            x3_pxyEmitShadowReceiver(&m);
            pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
            for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount;
                 pxyDrawWork->i++, pxyDrawWork->entry++) {
                pxyDrawWork->packet = pxyDrawWork->entry->packet;
                pxyDrawWork->part = pxyDrawWork->entry->part;
                if (pxyDrawWork->packet->modelHeader->flags & 0x80) {
                    break;
                }
                if (x3_pxyPacketExcludesPart(packet, pxyDrawWork)) {
                    continue;
                }
                if (pxyDrawWork->part->flags & 0x1000) {
                    continue;
                }
                if (pxyState.drawFlags & 0x10) {
                    if (pxyState.shadowCasterMode == 2) {
                        if (pass != 0 && !(pxyDrawWork->part->flags & 0x20000)) {
                            continue;
                        }
                        if (pass == 0 && !(pxyDrawWork->part->flags & 0x20000) && (pxyDrawWork->part->flags & 0x10)) {
                            continue;
                        }
                    } else if (pxyState.shadowCasterMode == 1 && (pxyDrawWork->part->flags & 0x10)) {
                        continue;
                    }
                } else if (pxyState.shadowCasterMode == 1 && (pxyDrawWork->part->flags & 0x10)) {
                    continue;
                }
                if (pxyState.drawFlags & 0x10) {
                    Vu0AddVectorXYZ(&box[0], &pxyDrawWork->part->boundsMax,
                                    pxyDrawWork->batch->packet->drawMatrix.rows[3]);
                    Vu0AddVectorXYZ(&box[1], &pxyDrawWork->part->boundsMin,
                                    pxyDrawWork->batch->packet->drawMatrix.rows[3]);
                    if (shadow->min.x > box[0].x || shadow->min.y > box[0].y || shadow->min.z > box[0].z ||
                        shadow->max.x < box[1].x || shadow->max.y < box[1].y || shadow->max.z < box[1].z) {
                        continue;
                    }
                } else {
                    v = pxyDrawWork->part->sphere;
                    v.w = 1.0f;
                    x3_xglVectorMulMat(&box[0], pxyDrawWork->batch->packet->drawMatrix.rows, &v);
                    if (shadow->min.x > box[0].x + pxyDrawWork->part->sphere.w ||
                        shadow->min.y > box[0].y + pxyDrawWork->part->sphere.w ||
                        shadow->min.z > box[0].z + pxyDrawWork->part->sphere.w ||
                        shadow->max.x < box[0].x - pxyDrawWork->part->sphere.w ||
                        shadow->max.y < box[0].y - pxyDrawWork->part->sphere.w ||
                        shadow->max.z < box[0].z - pxyDrawWork->part->sphere.w) {
                        continue;
                    }
                }
                pxyDrawWork->packet->renderStatus |= 0x20000000;
                x3_pxyPacketUploadBoneMatrices();
                if ((pxyDrawWork->batch->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                x3_pxyDrawPartData();
                pxyDrawWork->packet->renderStatus &= ~0x20000000;
                pxyDrawWork->lastPacket = pxyDrawWork->packet;
            }
            if (pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount) {
                for (; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount; pxyDrawWork->i++, pxyDrawWork->entry++) {
                    q = &pxyDrawWork->entry->packet->partMatrices[pxyDrawWork->entry->part->matrixIndex];
                    pxyDrawWork->packet = pxyDrawWork->entry->packet;
                    pxyDrawWork->part = pxyDrawWork->entry->part;
                    if (pxyDrawWork->part->flags & 0x1000) {
                        continue;
                    }
                    if (pxyState.drawFlags & 0x10) {
                        if (pxyState.shadowCasterMode == 2) {
                            if (pass != 0 && !(pxyDrawWork->part->flags & 0x20000)) {
                                continue;
                            }
                            if (pass == 0 && !(pxyDrawWork->part->flags & 0x20000) &&
                                (pxyDrawWork->part->flags & 0x10)) {
                                continue;
                            }
                        } else if (pxyState.shadowCasterMode == 1 && (pxyDrawWork->part->flags & 0x10)) {
                            continue;
                        }
                    } else if (pxyState.shadowCasterMode == 1 && (pxyDrawWork->part->flags & 0x10)) {
                        continue;
                    }
                    if (pxyState.drawFlags & 0x10) {
                        v = pxyDrawWork->part->sphere;
                        v.w = 1.0f;
                        x3_xglMatrixStackLoad(pxyDrawWork->entry->packet->drawMatrix.rows);
                        x3_xglMatrixStackMul(q);
                        x3_xglMatrixStackMulVector(&v, &v);
                        v.w = pxyDrawWork->part->sphere.w;
                        if (shadow->min.x > v.x + pxyDrawWork->part->sphere.w ||
                            shadow->min.y > v.y + pxyDrawWork->part->sphere.w ||
                            shadow->min.z > v.z + pxyDrawWork->part->sphere.w ||
                            shadow->max.x < v.x - pxyDrawWork->part->sphere.w ||
                            shadow->max.y < v.y - pxyDrawWork->part->sphere.w ||
                            shadow->max.z < v.z - pxyDrawWork->part->sphere.w) {
                            continue;
                        }
                    } else {
                        sphere = pxyDrawWork->part->sphere;
                        sphere.w = 1.0f;
                        x3_xglVectorMulMat(&position, q, &sphere);
                        if (shadow->min.x > position.x + pxyDrawWork->part->sphere.w ||
                            shadow->min.y > position.y + pxyDrawWork->part->sphere.w ||
                            shadow->min.z > position.z + pxyDrawWork->part->sphere.w ||
                            shadow->max.x < position.x - pxyDrawWork->part->sphere.w ||
                            shadow->max.y < position.y - pxyDrawWork->part->sphere.w ||
                            shadow->max.z < position.z - pxyDrawWork->part->sphere.w) {
                            continue;
                        }
                    }
                    x3_xglMatrixMul(local.rows, shadow->textureInverse.rows, pxyDrawWork->packet->drawMatrix.rows);
                    x3_xglMatrixMul(local.rows, local.rows,
                                    pxyDrawWork->packet->partMatrices[pxyDrawWork->part->matrixIndex].rows);
                    x3_pxyEmitShadowProjection(&local, &shadow->uv.vector);
                    x3_xglMatrixMul(local.rows, pxyDrawWork->packet->drawMatrix.rows,
                                    pxyDrawWork->packet->partMatrices[pxyDrawWork->part->matrixIndex].rows);
                    x3_xglMatrixInverse(local.rows, local.rows);
                    shadow->center.w = 1.0f;
                    x3_xglVectorMulMat(&sphere, local.rows, &shadow->center);
                    shadow->lighting.direction.w = 0;
                    x3_xglVectorMulMat((Vector4 *)local.rows[3], local.rows, &shadow->lighting.direction);
                    local.rows[0][3] = local.rows[3][0];
                    local.rows[1][3] = local.rows[3][1];
                    local.rows[2][3] = local.rows[3][2];
                    local.rows[0][2] = sphere.x;
                    local.rows[1][2] = sphere.y;
                    local.rows[2][2] = sphere.z;
                    local.rows[0][0] = zgs_console_div(128.0f, packet->modelPosition.w * 2.0f);
                    if (packet->shadowMode == 4) {
                        local.words[0][1] = 1;
                    }
                    if (pxyState.drawFlags & 0x20000) {
                        local.words[1][0] = 1;
                    }
                    x3_pxyEmitShadowReceiver(&local);
                    pxyDrawWork->packet->renderStatus |= 0x20000000;
                    x3_pxyPacketUploadBoneMatrices();
                    if ((pxyDrawWork->batch->batchFlags & 0x40000000) ||
                        pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                        x3_pxyPacketUploadMatrices();
                    }
                    x3_pxyDrawPartData();
                    pxyDrawWork->packet->renderStatus &= ~0x20000000;
                    pxyDrawWork->lastPacket = pxyDrawWork->packet;
                }
            }
            pxyDrawWork->batch->packet->renderStatus &= ~0x20000000;
            if (pxyState.shadowCasterMode == 1) {
                break;
            }
        }
        if ((pxyState.drawFlags & 0x10) && (packet->shadowMode == 1 || packet->shadowMode == 4)) {
            pxyDrawWork->batch->packet->renderStatus &= ~0x4000;
        }
    }
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

void x3_pxyBuildFadeRamp(float f);

void x3_pxyDrawCircleShadows(int frameBase) {
    int i;

    {

        x3_pxyEmitTarget(1, frameBase, 0);
        x3_pxyEmitTarget(2, frameBase, 0xFF000000);
    }
    for (i = 0; i < pxyState.shadowBatchCount; i++) {
        PxyBatch *batch = pxyState.shadowBatches[i];

        if (batch->packet->renderStatus & 4) {
            batch = batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0 && batch->packet->shadowMode == 2)) {
            continue;
        }
        {
            x3_pxyBuildFadeRamp(batch->packet->shadowAlpha * batch->packet->mainAlpha);
            /* The original sent the palette's transfer header with it, which lay before the ramp. */
            x3_nmlPacketSendCircleTexture(&x3_pxyCircleShadowTexture, x3_gPxyFadeRampTable);
            x3_pxyDrawCircleShadowQuad(batch->packet);
        }
    }
}

/* Draws the shadow caster batches of the current camera, then their glow, at frameBase. */
void x3_pxyDrawShadowPass(u32 frameBase) {
    int i;
    int savedPass;
    int translucent;
    int frameBuffer;

    savedPass = pxyState.drawPass;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    for (i = 0; i < pxyState.shadowBatchCount; i++) {
        translucent = 0;
        frameBuffer = x3_gRenderStateBlock.texture_base;
        pxyDrawWork->batch = pxyState.shadowBatches[i];
        pxyDrawWork->lastPacket = pxyDrawWork->batch->packet;
        if (pxyDrawWork->batch->packet->renderStatus & 4) {
            translucent = 1;
            pxyDrawWork->batch = pxyDrawWork->batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 ||
               pxyState.camera == pxyDrawWork->batch->packet->activeCameraIndex) &&
              (pxyDrawWork->batch->packet->renderStatus & 2) &&
              pxyDrawWork->batch->packet->cameraVisible[pxyState.camera] != 0 &&
              (pxyDrawWork->batch->packet->shadowMode == 1 || pxyDrawWork->batch->packet->shadowMode == 5 ||
               pxyDrawWork->batch->packet->shadowMode == 4))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        pxyState.drawPass = translucent;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        {

            x3_pxyEmitDepthMask(1, 1);
            x3_pxyEmitTarget(1, frameBuffer, 0);
            x3_pxyEmitTarget(2, frameBuffer, 0xFFFFFFFF);
        }
        {

            x3_pxyEmitScissor(1, 0, x3_gRenderStateBlock.frame_width - 1, 0, 0xFF);
        }
        x3_pxyPacketQueueAlphaMsbSprite();
        pxyDrawWork->batch->packet->renderStatus |= PXY_STATUS_SHADOW_CAMERA;
        x3_nmlPacketClrModelCache();
        x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 4, pxyDrawWork->batch->packet);
        x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount;
             pxyDrawWork->i++, pxyDrawWork->entry++) {
            pxyDrawWork->packet = pxyDrawWork->entry->packet;
            pxyDrawWork->part = pxyDrawWork->entry->part;
            pxyDrawWork->packet->renderStatus |= PXY_STATUS_SHADOW_CAMERA;
            x3_pxyPacketUploadBoneMatrices();
            if ((pxyDrawWork->batch->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            x3_pxyDrawPartData();
            pxyDrawWork->packet->renderStatus &= ~PXY_STATUS_SHADOW_CAMERA;
            pxyDrawWork->lastPacket = pxyDrawWork->packet;
        }
        pxyDrawWork->batch->packet->renderStatus &= ~PXY_STATUS_SHADOW_CAMERA;
        x3_pxyPacketQueueShadowFade(frameBuffer, pxyDrawWork->batch->packet);
        x3_pxyPacketQueueCameraScissor();
        x3_pxyDrawShadowReceivers(i, pxyDrawWork->frameBase);
    }
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

void x3_pxyDrawMode3Pass(u32 frameBase) {
    int batchIndex;
    int started;
    int savedPass;

    started = 0;
    savedPass = pxyState.drawPass;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->unk28 = 0;
    {

        x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
        x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    for (batchIndex = 0; batchIndex < pxyState.shadowBatchCount; batchIndex++) {
        int translucent;

        translucent = 0;
        pxyDrawWork->batch = pxyState.shadowBatches[batchIndex];
        pxyDrawWork->lastPacket = pxyDrawWork->batch->packet;
        if (pxyDrawWork->lastPacket->renderStatus & 4) {
            translucent = 1;
            pxyDrawWork->batch = pxyDrawWork->batch->translucent;
        }
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 ||
               pxyState.camera == pxyDrawWork->batch->packet->activeCameraIndex) &&
              pxyDrawWork->batch->packet->cameraVisible[pxyState.camera] != 0 &&
              pxyDrawWork->batch->packet->shadowMode == 3 && pxyDrawWork->batch->packet->shadowMatrix != 0)) {
            continue;
        }
        if (!started) {

            x3_pxyFillFrameAlpha80(pxyDrawWork->batch->packet->frameMask, pxyDrawWork->frameBase);
            x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0x00FFFFFF);
            x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
            started = 1;
        }
        {

            x3_pxyEmitDepthMask(1, 1);
        }
        pxyDrawWork->batch->packet->renderStatus |= 0x01000000;
        x3_pxyPacketSetSecondPass(0);
        x3_nmlPacketClrModelCache();
        x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 0x01000000, pxyDrawWork->batch->packet);
        x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
        pxyState.drawPass = translucent;
        x3_pxyPacketSetSecondPass(pxyState.drawPass);
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount;
             pxyDrawWork->i++, pxyDrawWork->entry++) {
            pxyDrawWork->packet = pxyDrawWork->entry->packet;
            pxyDrawWork->part = pxyDrawWork->entry->part;
            if (pxyDrawWork->packet->shadowMatrix == 0) {
                continue;
            }
            pxyDrawWork->packet->renderStatus |= 0x01000000;
            x3_pxyPacketUploadBoneMatrices();
            if ((pxyDrawWork->batch->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            x3_pxyDrawPartData();
            pxyDrawWork->packet->renderStatus &= 0xFEFFFFFF;
            pxyDrawWork->lastPacket = pxyDrawWork->packet;
        }
        pxyDrawWork->batch->packet->renderStatus &= 0xFEFFFFFF;
    }
    if (started) {

        x3_pxyEmitAlphaCorrection(1, 0);
        x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
        x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
        x3_pxyModulateFrameByAlpha(pxyDrawWork->frameBase, 1.0f);
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = savedPass;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
}

/* Draws the screen-sampled parts of batch: a copy of the picture for them to read, then their entries. */
void x3_pxyDrawScreenSampledParts(PxyBatch *batch, u32 frameBase) {

    pxyDrawWork->cameraBit = 1 << pxyState.camera;
    pxyDrawWork->batch = batch;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->unk28 = 0;
    /* Episode III: the parts are drawn for a model with render status 0x1000, not header flag 0x400. */
    if (!(pxyDrawWork->batch->packet->renderStatus & 0x1000)) {
        return;
    }
    x3_pxyEmitTarget(1, x3_gRenderStateBlock.texture_base, 0);

    x3_pxyEmitDepthMask(1, 1);
    x3_pxyEmitTest(1, 0, 0, 0, 0, 0, 0, 1, 1);
    x3_pxyEmitPictureTexture(x3_gRenderStateBlock.display_buffer_base << 5, 1);
    x3_pxyEmitClamp(0);
    x3_pxyEmitFilter(1);
    x3_pxyEmitColor(0x80, 0x80, 0x80, 0x80);
    x3_pxyEmitSprite(1, 0);
    x3_pxyEmitUv(0, 0);
    /* Episode III: a 128 x 128 sprite (Episode II's was 256 x 256). */
    x3_pxyEmitCorner(0x800 << 4, (0x880 - (s16)(x3_gRenderStateBlock.frame_height / 2)) << 4);
    x3_pxyEmitUv(x3_gRenderStateBlock.frame_width << 4, x3_gRenderStateBlock.frame_height << 4);
    x3_pxyEmitCorner(0x880 << 4, (0x900 - (s16)(x3_gRenderStateBlock.frame_height / 2)) << 4);
    x3_pxyEmitTarget(1, x3_gRenderStateBlock.display_buffer_base, 0);
    x3_pxyEmitTest(1, 0, 0, 0, 0, 0, 0, 1, 2);
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketClrMatrixCache();
    x3_nmlPacketClrModelCache();

    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, (u32)pxyDrawWork->batch->packet->frameMask);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, pxyDrawWork->batch->packet->frameMask | 0xFF000000);
    x3_pxyPacketUploadModelState(0x1000, pxyDrawWork->batch->packet);
    x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
    pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
    x3_nmlPacketSendScreenSampleState();
    for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount;
         pxyDrawWork->i++, pxyDrawWork->entry++) {
        u32 status;

        pxyDrawWork->packet = pxyDrawWork->entry->packet;
        pxyDrawWork->part = pxyDrawWork->entry->part;
        /* Episode III: the flags are sent again for each entry with render status bit 0 (the fog) cleared. */
        status = pxyDrawWork->entry->packet->renderStatus & 1;
        pxyDrawWork->entry->packet->renderStatus &= ~1u;
        x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packetFlags & 4);
        pxyDrawWork->entry->packet->renderStatus |= status;
        if (!(pxyDrawWork->part->flags & 0x8000)) {
            continue;
        }
        if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
            continue;
        }
        if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
            x3_pxyPacketUploadMatrices();
        }
        x3_pxyPacketUploadBoneMatrices();
        x3_pxyDrawPartData();
    }

    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrTextureCache();
}

void x3_pxyDrawZwriteParts(PxyBatch *batch, u32 frameBase) {

    pxyDrawWork->cameraBit = 1 << pxyState.camera;
    pxyDrawWork->lastPacket = 0;
    pxyDrawWork->batch = batch;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->batchFlags = pxyDrawWork->batch->batchFlags;
    pxyDrawWork->unk28 = 0;
    if (pxyDrawWork->batchFlags & 0x08000008) {
        if (pxyState.drawPass == 1) {
            x3_nmlPacketClrModelCache();
            x3_pxyEmitTarget(1, pxyDrawWork->frameBase, -1);
            x3_pxyEmitTarget(2, pxyDrawWork->frameBase, -1);
            x3_pxyPacketUploadModelState(8, pxyDrawWork->batch->packet);
            x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
            pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
            pxyDrawWork->i = 0;
            for (; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount; pxyDrawWork->i++, pxyDrawWork->entry++) {
                pxyDrawWork->packet = pxyDrawWork->entry->packet;
                pxyDrawWork->part = pxyDrawWork->entry->part;
                if (second_part_drawn_apart(pxyDrawWork)) {
                    continue;
                }
                if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                    continue;
                }
                if (!(pxyDrawWork->packet->renderStatus & 0x8) && !(pxyDrawWork->part->flags & 0x2)) {
                    continue;
                }
                if (pxyDrawWork->part->flags & 0x100000) {
                    continue;
                }
                if (textures_on(pxyDrawWork->packet)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                if (pxyDrawWork->batchFlags & 0x80000000) {
                    x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packet->renderStatus & 4);
                }
                x3_pxyDrawPartData();
                pxyDrawWork->lastPacket = pxyDrawWork->packet;
            }

            x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
            x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
            x3_nmlPacketClrModelCache();
        }
    }
}

void x3_pxyDrawFrameMaskParts(PxyBatch *batch, u32 frameBase) {

    pxyDrawWork->cameraBit = 1 << pxyState.camera;
    pxyDrawWork->lastPacket = 0;
    pxyDrawWork->batch = batch;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->unk28 = 0;
    if (!(pxyState.drawFlags & 0x800)) {
        return;
    }
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0xFFFFFFFF);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
    x3_pxyPacketSetAlphaRef(64);
    x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 4, pxyDrawWork->batch->packet);
    x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
    pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
    for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->batch->drawEntryCount;
         pxyDrawWork->i++, pxyDrawWork->entry++) {
        pxyDrawWork->packet = pxyDrawWork->entry->packet;
        pxyDrawWork->part = pxyDrawWork->entry->part;
        if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
            continue;
        }
        if (!(pxyDrawWork->part->flags & 0x10)) {
            continue;
        }
        if (pxyDrawWork->part->flags & 0x800) {
            continue;
        }
        if (textures_on(pxyDrawWork->packet)) {
            x3_pxyPacketUploadTextureFog();
        }
        x3_pxyPacketUploadBoneMatrices();
        if ((pxyDrawWork->batch->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
            x3_pxyPacketUploadMatrices();
        }
        if (pxyDrawWork->batch->batchFlags & 0x80000000) {
            x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packet->renderStatus & 4);
        }
        x3_pxyPacketUploadPartStyle();
        x3_pxyDrawPartData();
        pxyDrawWork->lastPacket = pxyDrawWork->packet;
    }
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
    x3_pxyPacketSetAlphaRef(117);
    x3_nmlPacketClrMatrixCache();
}

/* Draws the entries of `batch` in draw mode `mode` into the frame at frameBase. `frameMask` is or-ed into the
 * write mask of the batch. A part is drawn only in the modes its flags select: flag 4 parts in mode 1 and only there,
 * flag 0x2000 parts (or every part of a model with state flag 8) in mode 2, and parts that are hidden-capable (packet
 * 0x20000 or part 0x10000) in mode 4. Mode 3 stops at the first entry unless the batch has flag 0x100000. Parts with
 * flag 0x4000 write their own masks, parts with flag 0x80000 draw without the fog, and parts with a strength byte are
 * left to x3_pxyDrawBatchPass. */
void x3_pxyDrawBatch(int mode, PxyBatch *batch, u32 frameBase, int frameMask) {
    int renderBit = 0;

    pxyDrawWork->cameraBit = 1 << pxyState.camera;
    pxyDrawWork->lastPacket = 0;
    pxyDrawWork->batch = batch;
    pxyDrawWork->mode = mode;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->frameMask = frameMask;
    pxyDrawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, pxyDrawWork->frameMask | pxyDrawWork->batch->packet->frameMask);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase,
                     pxyDrawWork->frameMask | pxyDrawWork->batch->packet->frameMask | 0xFF000000);
    x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 4, pxyDrawWork->batch->packet);
    x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
    if ((pxyDrawWork->batch->batchFlags & 0x6920000) || (pxyDrawWork->batch->packet->stateFlags3E4 & 8)) {
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        pxyDrawWork->count = pxyDrawWork->batch->drawEntryCount;
        pxyDrawWork->batchFlags = pxyDrawWork->batch->batchFlags;
        pxyDrawWork->mode = mode;
        for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->count; pxyDrawWork->i++, pxyDrawWork->entry++) {
            pxyDrawWork->unk28 = 0;
            pxyDrawWork->packet = pxyDrawWork->entry->packet;
            pxyDrawWork->part = pxyDrawWork->entry->part;
            pxyDrawWork->partFlags = pxyDrawWork->part->flags;
            pxyDrawWork->packetFlags = pxyDrawWork->packet->renderStatus;
            if (second_part_drawn_apart(pxyDrawWork)) {
                continue;
            }
            if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                continue;
            }
            if ((pxyDrawWork->mode == 1) ^ ((pxyDrawWork->partFlags & 4) != 0)) {
                continue;
            }
            /* Episode III: state flag 8 (the glow) draws every part of the model in mode 2. */
            if (pxyDrawWork->mode == 2) {
                if (!(pxyDrawWork->partFlags & 0x2000) && !(pxyDrawWork->batch->packet->stateFlags3E4 & 8)) {
                    continue;
                }
            } else if (pxyDrawWork->partFlags & 0x2000) {
                continue;
            }
            if (pxyDrawWork->mode == 3 && !(pxyDrawWork->batchFlags & 0x100000)) {
                break;
            }
            if (pxyDrawWork->packet->secondPartBitMask != 0) {
                if (pxyDrawWork->mode != 4 &&
                    !(pxyDrawWork->packet->secondPartBitMask->bits[(s16)(pxyDrawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(pxyDrawWork->part->matrixIndex & 0x1F))) &&
                    ((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000))) {
                    continue;
                }
                if (pxyDrawWork->mode == 4 &&
                    ((pxyDrawWork->packet->secondPartBitMask->bits[(s16)(pxyDrawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(pxyDrawWork->part->matrixIndex & 0x1F))) ||
                     !((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000)))) {
                    continue;
                }
            } else if ((pxyDrawWork->mode == 4) ^
                       (((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000)) != 0)) {
                continue;
            }
            if (pxyState.drawPass != 0 && (pxyDrawWork->partFlags & 0x80)) {
                x3_pxyFrameClearAlphaMsb(pxyDrawWork->batch->packet->frameMask, pxyDrawWork->frameBase);
            }
            if (pxyDrawWork->partFlags & 0x4000) {
                if (!(pxyDrawWork->partFlags & 0x1000)) {
                    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0xFFFFFFFF);
                    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
                    pxyDrawWork->unk28 = 1;
                } else {
                    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0xFF000000);
                    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
                }
            } else if ((pxyDrawWork->partFlags & 0x200) && (pxyDrawWork->partFlags & 0x1000)) {
                continue;
            }
            if (pxyDrawWork->partFlags & 0x40) {
                x3_pxyEmitAlphaCorrection(1, 1);
            } else {
                x3_pxyEmitAlphaCorrection(1, pxyState.alphaCorrectionFlag);
            }
            if (textures_on(pxyDrawWork->packet)) {
                x3_pxyPacketUploadTextureFog();
            }
            x3_pxyPacketUploadBoneMatrices();
            if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            if (pxyDrawWork->batchFlags & 0x80000000) {
                x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packetFlags & 4);
            }
            renderBit = fog_off_for_part(pxyDrawWork->packetFlags & 4);
            x3_pxyPacketUploadPartStyle();
            x3_pxyDrawPartData();
            if (pxyDrawWork->partFlags & 0x4000) {
                x3_pxyEmitTarget(1, pxyDrawWork->frameBase, (u32)pxyDrawWork->batch->packet->frameMask);
                x3_pxyEmitTarget(2, pxyDrawWork->frameBase, pxyDrawWork->batch->packet->frameMask | 0xFF000000);
            }
            if (pxyState.drawPass != 0 && (pxyDrawWork->partFlags & 0x100)) {
                x3_pxyFrameOpenDepthByAlphaMsb(pxyDrawWork->batch->packet->frameMask, pxyDrawWork->frameBase);
            }
            fog_back_for_part(renderBit);
            renderBit = 0;
            pxyDrawWork->lastPacket = pxyDrawWork->packet;
        }
    } else {
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        pxyDrawWork->count = pxyDrawWork->batch->drawEntryCount;
        pxyDrawWork->batchFlags = pxyDrawWork->batch->batchFlags;
        if (pxyDrawWork->batchFlags & 0xC0400000) {
            for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->count; pxyDrawWork->i++, pxyDrawWork->entry++) {
                pxyDrawWork->packet = pxyDrawWork->entry->packet;
                pxyDrawWork->part = pxyDrawWork->entry->part;
                if (second_part_drawn_apart(pxyDrawWork)) {
                    continue;
                }
                if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                    continue;
                }
                if (textures_on(pxyDrawWork->packet)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                if (pxyDrawWork->batchFlags & 0x80000000) {
                    x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packet->renderStatus & 4);
                }
                renderBit = fog_off_for_part(pxyDrawWork->packet->renderStatus & 4);
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
                fog_back_for_part(renderBit);
                renderBit = 0;
                pxyDrawWork->lastPacket = pxyDrawWork->packet;
            }
        } else {
            for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->count; pxyDrawWork->i++, pxyDrawWork->entry++) {
                pxyDrawWork->packet = pxyDrawWork->entry->packet;
                pxyDrawWork->part = pxyDrawWork->entry->part;
                if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                    continue;
                }
                if (textures_on(pxyDrawWork->packet)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
            }
        }
    }
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
    x3_nmlPacketClrMatrixCache();
}

/* The second-part pass of x3_pxyDrawBatch (Episode III): the same tests, but only the parts with a strength byte
 * are drawn, each with the flags of the second pass and its strength (x3_pxyPacketUploadFlagsWithStrength). Mode 2
 * keeps Episode II's test of part flag 0x2000. A batch without the flags 0xC0400000 and 0x6920000 draws nothing. */
void x3_pxyDrawBatchPass(int mode, PxyBatch *batch, u32 frameBase, int frameMask) {
    int renderBit = 0;

    pxyDrawWork->cameraBit = 1 << pxyState.camera;
    pxyDrawWork->lastPacket = 0;
    pxyDrawWork->batch = batch;
    pxyDrawWork->mode = mode;
    pxyDrawWork->frameBase = frameBase;
    pxyDrawWork->frameMask = frameMask;
    pxyDrawWork->unk28 = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, pxyDrawWork->frameMask | pxyDrawWork->batch->packet->frameMask);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase,
                     pxyDrawWork->frameMask | pxyDrawWork->batch->packet->frameMask | 0xFF000000);
    x3_pxyPacketUploadModelState(pxyDrawWork->batch->packet->renderStatus & 4, pxyDrawWork->batch->packet);
    x3_pxyPacketSelectMode(pxyDrawWork->batch->packet);
    if (pxyDrawWork->batch->batchFlags & 0x6920000) {
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        pxyDrawWork->count = pxyDrawWork->batch->drawEntryCount;
        pxyDrawWork->batchFlags = pxyDrawWork->batch->batchFlags;
        pxyDrawWork->mode = mode;
        for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->count; pxyDrawWork->i++, pxyDrawWork->entry++) {
            pxyDrawWork->unk28 = 0;
            pxyDrawWork->packet = pxyDrawWork->entry->packet;
            pxyDrawWork->part = pxyDrawWork->entry->part;
            pxyDrawWork->partFlags = pxyDrawWork->part->flags;
            pxyDrawWork->packetFlags = pxyDrawWork->packet->renderStatus;
            if (!second_part_drawn_apart(pxyDrawWork)) {
                continue;
            }
            if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                continue;
            }
            if ((pxyDrawWork->mode == 1) ^ ((pxyDrawWork->partFlags & 4) != 0)) {
                continue;
            }
            if ((pxyDrawWork->mode == 2) ^ ((pxyDrawWork->partFlags & 0x2000) != 0)) {
                continue;
            }
            if (pxyDrawWork->mode == 3 && !(pxyDrawWork->batchFlags & 0x100000)) {
                break;
            }
            if (pxyDrawWork->packet->secondPartBitMask != 0) {
                if (pxyDrawWork->mode != 4 &&
                    !(pxyDrawWork->packet->secondPartBitMask->bits[(s16)(pxyDrawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(pxyDrawWork->part->matrixIndex & 0x1F))) &&
                    ((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000))) {
                    continue;
                }
                if (pxyDrawWork->mode == 4 &&
                    ((pxyDrawWork->packet->secondPartBitMask->bits[(s16)(pxyDrawWork->part->matrixIndex >> 5)] &
                      (1 << (s16)(pxyDrawWork->part->matrixIndex & 0x1F))) ||
                     !((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000)))) {
                    continue;
                }
            } else if ((pxyDrawWork->mode == 4) ^
                       (((pxyDrawWork->packetFlags & 0x20000) || (pxyDrawWork->partFlags & 0x10000)) != 0)) {
                continue;
            }
            if (pxyState.drawPass != 0 && (pxyDrawWork->partFlags & 0x80)) {
                x3_pxyFrameClearAlphaMsb(pxyDrawWork->batch->packet->frameMask, pxyDrawWork->frameBase);
            }
            if (pxyDrawWork->partFlags & 0x4000) {
                if (!(pxyDrawWork->partFlags & 0x1000)) {
                    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0xFFFFFFFF);
                    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
                    pxyDrawWork->unk28 = 1;
                } else {
                    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0xFF000000);
                    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFFFFFFFF);
                }
            } else if ((pxyDrawWork->partFlags & 0x200) && (pxyDrawWork->partFlags & 0x1000)) {
                continue;
            }
            if (pxyDrawWork->partFlags & 0x40) {
                x3_pxyEmitAlphaCorrection(1, 1);
            } else {
                x3_pxyEmitAlphaCorrection(1, pxyState.alphaCorrectionFlag);
            }
            if (textures_on(pxyDrawWork->packet)) {
                x3_pxyPacketUploadTextureFog();
            }
            x3_pxyPacketUploadBoneMatrices();
            if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                x3_pxyPacketUploadMatrices();
            }
            if (pxyDrawWork->batchFlags & 0x80000000) {
                x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packetFlags & 4);
            }
            renderBit = fog_off_for_part(pxyDrawWork->packetFlags & 4);
            x3_pxyPacketGetSecondPass();
            x3_pxyPacketSetSecondPass(1);
            x3_pxyPacketUploadFlagsWithStrength(pxyDrawWork->packet->renderStatus & 4,
                                                pxyDrawWork->packet->secondPartFlags[pxyDrawWork->part->index]);
            x3_pxyPacketUploadPartStyle();
            x3_pxyDrawPartData();
            if (pxyDrawWork->partFlags & 0x4000) {
                x3_pxyEmitTarget(1, pxyDrawWork->frameBase, (u32)pxyDrawWork->batch->packet->frameMask);
                x3_pxyEmitTarget(2, pxyDrawWork->frameBase, pxyDrawWork->batch->packet->frameMask | 0xFF000000);
            }
            if (pxyState.drawPass != 0 && (pxyDrawWork->partFlags & 0x100)) {
                x3_pxyFrameOpenDepthByAlphaMsb(pxyDrawWork->batch->packet->frameMask, pxyDrawWork->frameBase);
            }
            fog_back_for_part(renderBit);
            renderBit = 0;
            pxyDrawWork->lastPacket = pxyDrawWork->packet;
        }
    } else {
        pxyDrawWork->entry = &pxyState.drawEntryTable[pxyDrawWork->batch->firstDrawEntry];
        pxyDrawWork->count = pxyDrawWork->batch->drawEntryCount;
        pxyDrawWork->batchFlags = pxyDrawWork->batch->batchFlags;
        if (pxyDrawWork->batchFlags & 0xC0400000) {
            for (pxyDrawWork->i = 0; pxyDrawWork->i < pxyDrawWork->count; pxyDrawWork->i++, pxyDrawWork->entry++) {
                pxyDrawWork->packet = pxyDrawWork->entry->packet;
                pxyDrawWork->part = pxyDrawWork->entry->part;
                if (!second_part_drawn_apart(pxyDrawWork)) {
                    continue;
                }
                if (!(pxyDrawWork->packet->partVisibilityFlags[pxyDrawWork->part->index] & pxyDrawWork->cameraBit)) {
                    continue;
                }
                if (textures_on(pxyDrawWork->packet)) {
                    x3_pxyPacketUploadTextureFog();
                }
                x3_pxyPacketUploadBoneMatrices();
                if ((pxyDrawWork->batchFlags & 0x40000000) || pxyDrawWork->lastPacket != pxyDrawWork->packet) {
                    x3_pxyPacketUploadMatrices();
                }
                if (pxyDrawWork->batchFlags & 0x80000000) {
                    x3_pxyPacketUploadFlagsAndFade(pxyDrawWork->packet->renderStatus & 4);
                }
                renderBit = fog_off_for_part(pxyDrawWork->packet->renderStatus & 4);
                x3_pxyPacketGetSecondPass();
                x3_pxyPacketSetSecondPass(1);
                x3_pxyPacketUploadFlagsWithStrength(pxyDrawWork->packet->renderStatus & 4,
                                                    pxyDrawWork->packet->secondPartFlags[pxyDrawWork->part->index]);
                x3_pxyPacketUploadPartStyle();
                x3_pxyDrawPartData();
                fog_back_for_part(renderBit);
                renderBit = 0;
                pxyDrawWork->lastPacket = pxyDrawWork->packet;
            }
        }
    }
    x3_pxyEmitTarget(1, pxyDrawWork->frameBase, 0);
    x3_pxyEmitTarget(2, pxyDrawWork->frameBase, 0xFF000000);
    x3_nmlPacketClrMatrixCache();
}

void x3_pxyPlayEntryGroupFiltered(int kind, int sub);
void x3_pxyDrawBatch(int, PxyBatch *, u32, int);

void x3_pxyDrawZwriteParts(PxyBatch *batch, u32 frameBase);
void x3_pxyDrawScreenSampledParts(PxyBatch *batch, u32 frameBase);
void x3_pxyDrawFrameMaskParts(PxyBatch *batch, u32 frameBase);
void x3_pxyDrawShadowPass(u32 frameBase);
void x3_pxyDrawCircleShadows(int frameBase);
void x3_pxyDrawMode3Pass(u32 frameBase);

/* Draws the overlay and then the sorted batches of the current camera in draw mode `mode`, then shadow casters and the
 * translucent pass. */
/* Whether an overlay batch is drawn by the current camera in draw mode `mode`. */
static int overlay_batch_drawn(const PxyBatch *batch, int mode) {
    return (x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
           batch->packet->cameraVisible[pxyState.camera] != 0 &&
           !(mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) &&
           !(mode == 1 && !(batch->batchFlags & 0x4000000)) && !(mode == 2 && !(batch->batchFlags & 0x2000000));
}

void x3_pxyDrawBatches(int mode, u32 frameBase) {
    int lightFlags;
    PxyBatchTable *table;
    int i;
    PxyBatch *batch;

    table = 0;
    batch = 0;
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0) ||
            (mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (mode == 1 && !(batch->batchFlags & 0x4000000)) || (mode == 2 && !(batch->batchFlags & 0x2000000))) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (mode == 0 && batch->packet->preDrawHook != 0) {
            batch->packet->preDrawHook(pxyState.camera, pxyState.drawPass);
        }
        x3_pxyDrawBatch(mode, batch, frameBase, 0);
        if (mode == 0 && batch->packet->postDrawHook != 0) {
            batch->packet->postDrawHook(pxyState.camera, pxyState.drawPass);
        }
    }
    if (mode == 0) {
        x3_pxyPlayEntryGroupFiltered(4, pxyState.camera);
    }
    lightFlags = 0;
    table = &pxyState.batchTables[pxyState.drawPass];
    batch = pxyState.firstBatch;
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0 && !(batch->packet->renderStatus & 0x10)) ||
            (mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (mode == 1 && !(batch->batchFlags & 0x4000000)) || (mode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &table->batches[batch->nextBatch];
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        /* Episode III: a model with state flag 4 draws with the untextured strip templates. */
        if ((lightFlags & 1) && !(batch->packet->stateFlags3E4 & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->stateFlags3E4 & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (mode == 0 && batch->packet->preDrawHook != 0) {
            batch->packet->preDrawHook(pxyState.camera, pxyState.drawPass);
        }
        if (batch->packet->renderStatus & 0x80000) {

            x3_pxyFrameClearAlphaMsb(batch->packet->frameMask, frameBase);
            x3_pxyEmitAlphaCorrection(1, 1);
        }
        x3_pxyDrawBatch(mode, batch, frameBase, 0);
        if (batch->packet->renderStatus & 0x80000) {
            x3_pxyEmitAlphaCorrection(1, 0);
            x3_pxyDrawSoftOutline();
            x3_nmlPacketClrTextureCache();
        }
        if (mode == 0 && batch->packet->postDrawHook != 0) {
            batch->packet->postDrawHook(pxyState.camera, pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &table->batches[batch->nextBatch];
    }
    x3_pxyEmitTarget(1, frameBase, 0);
    x3_pxyEmitTarget(2, frameBase, 0xFF000000);
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    if (mode == 0) {
        x3_pxyPlayEntryGroupFiltered(0, pxyState.camera);
    }
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    batch = pxyState.firstBatch;
    lightFlags = 0;
    table = &pxyState.batchTables[0];
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0 && (batch->packet->renderStatus & 0x40000) &&
              !(batch->packet->renderStatus & 0x10) && !(batch->packet->stateFlags3E4 & 1)) ||
            (mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (mode == 1 && !(batch->batchFlags & 0x4000000)) || (mode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &table->batches[batch->nextBatch];
            continue;
        }
        if ((lightFlags & 1) && !(batch->packet->stateFlags3E4 & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->stateFlags3E4 & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (mode == 0 || mode == 2 || mode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (mode == 0 || mode == 2 || mode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatch(mode, batch->translucent, frameBase, 0);
        if (mode == 0 || mode == 2 || mode == 4) {
            pxyState.drawPass = 0;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            x3_pxyDrawFrameMaskParts(batch, frameBase);
            pxyState.drawPass = 1;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &table->batches[batch->nextBatch];
    }
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    /* With the render services' own shadows the models cast from their geometry instead. */
    if ((pxyState.drawFlags & 0x100000) && mode == 0 && !x3_frame_dynamic_shadows()) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawShadowPass(frameBase);
        x3_pxyDrawCircleShadows(frameBase);
        x3_pxyDrawMode3Pass(frameBase);
    }
    {
        for (i = 0; i < pxyState.overlayBatchCount; i++) {
            batch = pxyState.overlayBatches[i];
            if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
                  batch->packet->cameraVisible[pxyState.camera] != 0) ||
                (mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
                (mode == 1 && !(batch->batchFlags & 0x4000000)) || (mode == 2 && !(batch->batchFlags & 0x2000000))) {
                continue;
            }
            if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
                return;
            }
            if (mode == 0 || mode == 2 || mode == 4) {
                x3_pxyDrawZwriteParts(batch->translucent, frameBase);
            }
            pxyState.drawPass = 0;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            if (mode == 0 || mode == 4) {
                x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
            }
            pxyState.drawPass = 1;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            x3_pxyDrawBatch(mode, batch->translucent, frameBase, 0);
        }
    }
    /* Episode III: the parts with a strength byte, opaque then translucent (x3_pxyDrawBatchPass). */
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!overlay_batch_drawn(batch, mode)) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawBatchPass(mode, batch, frameBase, 0);
    }
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if (!overlay_batch_drawn(batch, mode)) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if (mode == 0 || mode == 2 || mode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (mode == 0 || mode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatchPass(mode, batch->translucent, frameBase, 0);
    }
    if (!(pxyState.drawFlags & 0x100000) && mode == 0 && !x3_frame_dynamic_shadows()) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawShadowPass(frameBase);
        x3_pxyDrawCircleShadows(frameBase);
        x3_pxyDrawMode3Pass(frameBase);
    }
    lightFlags = 0;
    table = &pxyState.batchTables[0];
    batch = pxyState.firstBatch;
    while (pxyState.firstBatch != 0) {
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0 && !(batch->packet->renderStatus & 0x40000) &&
              !(batch->packet->renderStatus & 0x10) && !(batch->packet->stateFlags3E4 & 1)) ||
            (mode == 4 && !(batch->packet->renderStatus & 0x20000) && !(batch->batchFlags & 0x20000)) ||
            (mode == 1 && !(batch->batchFlags & 0x4000000)) || (mode == 2 && !(batch->batchFlags & 0x2000000))) {
            if (batch->nextBatch < 0) {
                break;
            }
            batch = &table->batches[batch->nextBatch];
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        if ((lightFlags & 1) && !(batch->packet->stateFlags3E4 & 4)) {
            x3_pxyPacketUploadGifTemplates(0);
            lightFlags &= ~1;
        }
        if (batch->packet->stateFlags3E4 & 4) {
            x3_pxyPacketUploadGifTemplates(1);
            lightFlags |= 1;
        }
        if (mode == 0 || mode == 2 || mode == 4) {
            x3_pxyDrawZwriteParts(batch->translucent, frameBase);
        }
        if (mode == 0 || mode == 2 || mode == 4) {
            x3_pxyDrawScreenSampledParts(batch->translucent, frameBase);
        }
        x3_pxyDrawBatch(mode, batch->translucent, frameBase, 0);
        if (mode == 0 || mode == 2 || mode == 4) {
            pxyState.drawPass = 0;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
            x3_pxyDrawFrameMaskParts(batch, frameBase);
            pxyState.drawPass = 1;
            x3_pxyPacketSetSecondPass(pxyState.drawPass);
        }
        if (batch->nextBatch < 0) {
            break;
        }
        batch = &table->batches[batch->nextBatch];
    }
    x3_pxyEmitTarget(1, frameBase, 0);
    x3_pxyEmitTarget(2, frameBase, 0xFF000000);
    if (!(pxyState.drawFlags & 0x40)) {
        x3_pxyPacketUploadGifTemplates(0);
    }
    if (mode == 0) {
        if (x3_xglPacketUsedPercentBySize() > 85.0f || x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyPlayEntryGroupFiltered(1, pxyState.camera);
    }
}

void x3_pxyDrawSeparateBatches(int mode, u32 frameBase) {
    int i;
    PxyBatch *batch = 0;

    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.separateBatchCount; i++) {
        batch = pxyState.separateBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0)) {
            continue;
        }
        if (x3_xglPacketUsedPercentBySize() > 85.0f) {
            return;
        }
        if (x3_xglPacketUsedPercentByCursor() > 85.0f) {
            return;
        }
        x3_pxyDrawBatch(mode, batch, frameBase, 0);
    }

    x3_pxyEmitTarget(1, frameBase, 0);
    x3_pxyEmitTarget(2, frameBase, 0xFF000000);
    pxyState.drawPass = 1;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.separateBatchCount; i++) {
        batch = pxyState.separateBatches[i];
        if (!((x3_pxyCameraEnabled[pxyState.camera] == 1 || pxyState.camera == batch->packet->activeCameraIndex) &&
              batch->packet->cameraVisible[pxyState.camera] != 0)) {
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
        x3_pxyDrawBatch(mode, batch->translucent, frameBase, 0);
    }

    x3_pxyEmitTarget(1, frameBase, 0);
    x3_pxyEmitTarget(2, frameBase, 0xFF000000);
}

/* Draws the queued model batches of the camera pxyState.camera: the passes the draw flags ask for, the draw callbacks
 * and the alpha pass. */
void x3_pxyRenderModelBatches(void) {
    int i;

    pxyState.activeCamera = x3_xglStudioSelectGetActiveCamera(pxyState.camera);
    pxyState.alphaCorrectionFlag = 0;
    x3_pxyPacketCacheCamera(pxyState.camera);
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_xglPacketModeReset();
    x3_nmlPacketClrMatrixCache();
    if (pxyState.activeCamera == 0) {
        return;
    }
    if (x3_pxyCameraEnabled[pxyState.camera] == 0) {
        return;
    }
    x3_pxyPacketEnterPlainMode();
    x3_pxyPacketQueueDefaultDrawState();
    /* Episode III: draw flag 0x100 draws the separate batches alone, in place of every other pass. */
    if (!(pxyState.drawFlags & 0x100)) {
        /* The water's reflection picture: the parts of draw mode 1 into the work page. The original then copied the
         * camera's window of the page at half its size into the corner of the display page and that corner back into
         * the corner of the work page, where the water's second pass read it. The port keeps the picture at its full
         * size in the work page and the water samples it there (tiWaterEmitStrip of xgl_packet_unpack.c), as the
         * surface pass samples its copy of the picture at its full size: the rasteriser's clamp to the corner, which
         * kept the bent look-ups inside the halved picture, is the clamp to the whole page here. */
        if (pxyState.drawFlags & 1) {
            x3_pxyPacketQueueCameraScissor();
            x3_xglPacketInitVuState();
            x3_pxyWorkPassOpen(0);
            x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.work_buffer_base, 3);
            if (!(pxyState.drawFlags & 0x4000)) {
                x3_pxyDrawBatches(1, x3_gRenderStateBlock.work_buffer_base);
            }
            x3_pxyWorkPassClose();
            x3_pxyPacketQueueFullScissor();
        }
        if (pxyState.drawFlags & 0x8000) {
            x3_pxyPacketQueueCameraScissor();
            x3_xglPacketInitVuState();
            if (pxyState.camera != 0 || (pxyState.drawFlags & 1)) {
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 3);
            }
            if (!(pxyState.drawFlags & 0x4000)) {
                x3_pxyDrawBatches(4, x3_gRenderStateBlock.display_buffer_base);
            }
            if (pxyState.drawCallback != 0) {
                pxyState.drawCallback(pxyState.camera);
            }
            x3_pxyPacketQueueFullScissor();
        }
        x3_pxyPacketQueueCameraScissor();
        x3_xglPacketInitVuState();
        /* Episode III: draw flag 0x800000 keeps the picture under the models (no clear). */
        if (!(pxyState.drawFlags & 0x8000)) {
            if (!(pxyState.drawFlags & 0x800000)) {
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 11);
            }
        }
        x3_pxyDrawBatches(0, x3_gRenderStateBlock.display_buffer_base);
        for (i = 0; i < 16; i++) {
            if (pxyState.drawCallbacks[i] != 0) {
                pxyState.drawCallbacks[i](pxyState.camera);
            }
        }
        if (!(pxyState.drawFlags & 0x8000)) {
            if (pxyState.drawCallback != 0) {
                pxyState.drawCallback(pxyState.camera);
            }
        }
        x3_pxyPacketQueueFullScissor();
        if (pxyState.drawFlags & 0x4000) {
            x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.display_buffer_base, 2);
        }
        if (pxyState.drawFlags & 4) {
            if (pxyState.drawFlags & 0x2000) {
                x3_pxyPacketQueueCameraScissor();
                x3_xglPacketInitVuState();
                x3_pxyFrameClearAlphaMsb(0, x3_gRenderStateBlock.display_buffer_base);
                pxyState.alphaCorrectionFlag = 1;
                x3_pxyDrawBatches(2, x3_gRenderStateBlock.display_buffer_base);
                x3_pxyPacketQueueFullScissor();
                pxyState.alphaCorrectionFlag = 0;
            } else {
                x3_pxyPacketQueueCameraScissor();
                x3_xglPacketInitVuState();
                x3_pxyWorkPassOpen(1);
                x3_pxyPacketQueueFrameClear(x3_gRenderStateBlock.work_buffer_base, 7);
                if (!(pxyState.drawFlags & 0x200)) {
                    x3_pxyDrawBatches(2, x3_gRenderStateBlock.work_buffer_base);
                }
                x3_pxyWorkPassClose();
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

extern u8 *x3_xenoActorLightTableGet(void);
extern int x3_pxyPacketIsShadowCaster(const PxyPacket *packet);

static int pxy_light_has_direction(const XglLightSet *l) {
    float d0, s0;

    if (l == 0)
        return 0;
    if (l->shadows[0].w != 0.0f) {
        s0 = l->shadows[0].x * l->shadows[0].x + l->shadows[0].y * l->shadows[0].y +
             l->shadows[0].z * l->shadows[0].z;
        if (s0 > 1e-6f)
            return 1;
    }
    d0 = l->directions[0][0] * l->directions[0][0] + l->directions[0][1] * l->directions[0][1] +
         l->directions[0][2] * l->directions[0][2];
    return d0 > 1e-6f;
}

static int pxy_event_light_active(const XglLightSet *l) {
    float d0, s0;

    if (l == 0)
        return 0;
    if (l->shadows[0].w != 0.0f) {
        s0 = l->shadows[0].x * l->shadows[0].x + l->shadows[0].y * l->shadows[0].y +
             l->shadows[0].z * l->shadows[0].z;
        if (s0 > 1e-6f)
            return 1;
    }
    d0 = l->directions[0][0] * l->directions[0][0] + l->directions[0][1] * l->directions[0][1] +
         l->directions[0][2] * l->directions[0][2];
    return d0 > 1e-6f && (l->colors[0][0] > 0.0f || l->colors[0][1] > 0.0f || l->colors[0][2] > 0.0f);
}

static int pxy_shadow_batch_better(const PxyPacket *cand, const PxyPacket *best) {
    if (best == 0)
        return 1;
    if ((uintptr_t)cand->modelHeader != (uintptr_t)best->modelHeader)
        return (uintptr_t)cand->modelHeader < (uintptr_t)best->modelHeader;
    return (uintptr_t)cand < (uintptr_t)best;
}

/*
 * The shadow pass of the render services' own shadows (video.shadows = dynamic), before the cameras:
 * the opaque batches of the main camera drawn as in its draw mode 0, of which the parts of the
 * casters go into the pass (x3_pxyShadowCastersBegin, pxy_packet_state.c). The scene shadow light
 * is chosen deterministically (independent of depth sort): active event global light, active field
 * stage light, or the lowest-address visible casting model with a valid light direction.
 */
static void pxy_draw_shadow_casters(void) {
    const XglLightSet *light = 0;
    const XglLightSet *eventLight = 0;
    const PxyPacket *bestCaster = 0;
    const PxyPacket *bestFallback = 0;
    PxyBatchTable *table;
    PxyBatch *batch;
    int inEvent;
    int i;

    pxyState.camera = 0;
    pxyState.activeCamera = x3_xglStudioSelectGetActiveCamera(0);
    if (pxyState.activeCamera == 0 || x3_pxyCameraEnabled[0] == 0)
        return;

    table = &pxyState.batchTables[0];
    inEvent = x3_gXevDesc.actorCount != 0 && x3_gXevDesc.cluster != 0;
    if (inEvent) {
        eventLight = (const XglLightSet *)x3_xenoActorLightTableGet();
        if (pxy_event_light_active(eventLight))
            light = eventLight;
    } else {
        GameStateBlock *stateBlock = x3_stateBlockGet();
        if (stateBlock != 0 && stateBlock->stageModel != 0 && !(stateBlock->stageModel->attr & 0x8)) {
            const XglLightSet *stageLight = (const XglLightSet *)stateBlock->light;
            if (pxy_light_has_direction(stageLight))
                light = stageLight;
        }
    }

    if (light == 0) {
        for (i = 0; i < pxyState.overlayBatchCount; i++) {
            const PxyPacket *pkt = pxyState.overlayBatches[i]->packet;
            if ((x3_pxyCameraEnabled[0] == 1 || pkt->activeCameraIndex == 0) && pkt->cameraVisible[0] != 0 &&
                !(pkt->modelHeader->flags & 1) && pxy_light_has_direction(pkt->currentLight)) {
                if (x3_pxyPacketIsShadowCaster(pkt)) {
                    if (pxy_shadow_batch_better(pkt, bestCaster))
                        bestCaster = pkt;
                } else if (pxy_shadow_batch_better(pkt, bestFallback)) {
                    bestFallback = pkt;
                }
            }
        }
        batch = pxyState.firstBatch;
        while (pxyState.firstBatch != 0) {
            const PxyPacket *pkt = batch->packet;
            if ((x3_pxyCameraEnabled[0] == 1 || pkt->activeCameraIndex == 0) && pkt->cameraVisible[0] != 0 &&
                !(pkt->renderStatus & 0x10) && !(pkt->modelHeader->flags & 1) &&
                pxy_light_has_direction(pkt->currentLight)) {
                if (x3_pxyPacketIsShadowCaster(pkt)) {
                    if (pxy_shadow_batch_better(pkt, bestCaster))
                        bestCaster = pkt;
                } else if (pxy_shadow_batch_better(pkt, bestFallback)) {
                    bestFallback = pkt;
                }
            }
            if (batch->nextBatch < 0)
                break;
            batch = &table->batches[batch->nextBatch];
        }
        if (bestCaster != 0)
            light = bestCaster->currentLight;
        else if (bestFallback != 0)
            light = bestFallback->currentLight;
        else if (inEvent && pxy_light_has_direction(eventLight))
            light = eventLight;
        else if (pxy_light_has_direction(&pxyState.light))
            light = &pxyState.light;
    }

    x3_pxyPacketCacheCamera(0);
    if (!x3_pxyShadowCastersBegin(light, (pxyState.drawFlags & 0x10) != 0))
        return;
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    pxyState.drawPass = 0;
    x3_pxyPacketSetSecondPass(pxyState.drawPass);
    for (i = 0; i < pxyState.overlayBatchCount; i++) {
        batch = pxyState.overlayBatches[i];
        if ((x3_pxyCameraEnabled[0] == 1 || batch->packet->activeCameraIndex == 0) &&
            batch->packet->cameraVisible[0] != 0)
            x3_pxyDrawBatch(0, batch, x3_gRenderStateBlock.display_buffer_base, 0);
    }
    batch = pxyState.firstBatch;
    while (pxyState.firstBatch != 0) {
        if ((x3_pxyCameraEnabled[0] == 1 || batch->packet->activeCameraIndex == 0) &&
            batch->packet->cameraVisible[0] != 0 && !(batch->packet->renderStatus & 0x10))
            x3_pxyDrawBatch(0, batch, x3_gRenderStateBlock.display_buffer_base, 0);
        if (batch->nextBatch < 0)
            break;
        batch = &table->batches[batch->nextBatch];
    }
    x3_pxyShadowCastersEnd();
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
}

void x3_pxyPlayEntryGroup(int key);
void x3_pxyRenderModelBatches(void);

void x3_xglCullingIdleHook(void);
void x3_xglLightColorScaleInvalidate(void);
extern s32 x3_pxyProfileDrawFlag;
extern s32 x3_gPxyDirtyFlag;

static const char pxyFlushProfileName[] = "pxyFlush";

void x3_pxyFlush(void) {
    x3_pxyProfileBegin(pxyFlushProfileName);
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
    x3_pxyPlayEntryGroup(3);
    if ((pxyState.batchedModelCount != 0) || (pxyState.entryCount != 0) || (pxyState.drawCallbackCount != 0)) {
        if (x3_frame_dynamic_shadows() && !(pxyState.drawFlags & 0x100)) {
            pxy_draw_shadow_casters();
        }
        for (pxyState.camera = 0; pxyState.camera < 4; pxyState.camera += 1) {
            x3_pxyRenderModelBatches();
        }
    }
    x3_pxyPlayEntryGroup(2);
    x3_xglLightColorScaleInvalidate();
    x3_pxyProfileEnd(pxyFlushProfileName);
    if (x3_pxyProfileDrawFlag != 0) {
        x3_pxyProfileDrawEntries();
    }
    x3_pxyProfileClearEntries();
    pxyState.flushSubmitCount = x3_pxyPacketGetCount();
    pxyState.packetFillPercent = x3_xglPacketUsedPercentBySize();
    pxyState.packetBufferPercent = x3_xglPacketUsedPercentByCursor();
    pxyState.flushDoneFlag = 1;
    x3_pxyShadowCastersClear();
    pxyState.opaqueEntryUsagePercent = ((float)pxyState.opaqueEntryCursor / PXY_OPAQUE_ENTRY_END) * 100.0f;
    pxyState.translucentEntryUsagePercent = ((float)(pxyState.translucentEntryCursor - PXY_OPAQUE_ENTRY_END) /
                                             (PXY_TRANSLUCENT_ENTRY_END - PXY_OPAQUE_ENTRY_END)) *
                                            100.0f;
    x3_pxyPacketEnablePending();
}

/* When the dirty flag is set, sets draw flag 0x100, flushes and clears the flag. */
void x3_pxyStateConsumeDirty(void) {
    if (x3_gPxyDirtyFlag != 0) {
        pxyState.drawFlags |= 0x100;
        x3_pxyFlush();
        x3_gPxyDirtyFlag = 0;
    }
}

void x3_pxyFinishInit(void);
void x3_pxyInitPacketSlots(void);

/* Reset the pxy state: records, counters and globals, entry table and slots. */
void x3_pxyInitModuleState(void) {
    /* The records of the frame before the last are not read any more. */
    x3_nml_frame_flip();
    x3_pxyInitPacketSlots();
    x3_pxyInitGlobals();
    x3_pxyClearEntryTable();
    x3_pxyFinishInit();
}

void x3_pxyVif1EmptyPacketStart(void) {
    x3_xglPacketAddVifFlushIrq();
}

void x3_pxyVif1EmptyPacketRestart(void) {
    x3_xglPacketAddVifFlushIrq();
}

int x3_pxyStatFlushSubmitCountGet(void) {
    return pxyState.flushSubmitCount;
}

f32 x3_pxyStatPacketFillPercentGet(void) {
    return pxyState.packetFillPercent;
}

f32 x3_pxyStatPacketBufferPercentGet(void) {
    return pxyState.packetBufferPercent;
}

f32 x3_pxyStatOpaqueEntryUsagePercentGet(void) {
    return pxyState.opaqueEntryUsagePercent;
}

f32 x3_pxyStatTranslucentEntryUsagePercentGet(void) {
    return pxyState.translucentEntryUsagePercent;
}

void x3_pxyStatFrameCopyRequestSet(void) {
    pxyState.frameCopyRequest = 1;
}

/* The copy of the finished picture into the work buffer, when a caller asked for it this
 * frame: the render step calls it after the frame's draws. */
void x3_pxyFrameCopyCallback(XglPacket *packet) {
    (void)packet;
    if (pxyState.frameCopyRequest != 0) {
        x3_xglRenderCopyDisplayToWork();
    }
    pxyState.frameCopyRequest = 0;
}

/* Plays entry group 5, the hook at the end of the frame. */
void x3_pxyPlayEntryGroupFive(XglPacket *packet) {
    (void)packet;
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
