#include "common.h"
#include "shared.h"

#include "main/m_math.h"
#include "main/sefEffectRuntime.h"
#include "main/sefEffectTable.h"
#include "main/sefGeometry.h"
#include "main/sefSystemReset.h"
#include "main/srs.h"
#include "main/sv_get_image_item.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/filter.h"

extern int x3_sefEffectRecordCount;
extern int x3_sefLineDataCount;
extern int x3_sefPtAllocCount;
extern int x3_sefDrawEnabled;
extern SefEntryTableShort x3_sefEffectEntryTable;
extern int x3_gSefAllocRecordCursor;
extern int x3_gSefEffectSlotCursor;
extern char x3_gSceneMode0File[];
extern char x3_gFieldEffectPackage[];

/* The group timers of sefGeometry.c, 0x100 bytes (eight timers of 0x20 bytes, no pointer in them). */
#define SEF_GROUP_TIMERS_SIZE 0x100
extern unsigned char x3_sefGroupTimers[SEF_GROUP_TIMERS_SIZE];

void x3_srsResetLoaders(void);
void x3_svInitImageMapper(void);
void x3_sdvResetSpecialWork(void);
void x3_sdvInitAlters(void);
void x3_sevInitPtAllocator(void);
void x3_sefClearEffectRecordTails(void);
void x3_sefClearEffectSlots(void);
void x3_sefClearLineRecordBlock(void);
void x3_sdvFlareInitTable(void);
void x3_sefClearEffectTallies(void);
void x3_svSceneFlagsClear(unsigned int flags);
void x3_svSceneFlagsSet(unsigned int flags);
void x3_sefEffectFlagSet(int flag);
void x3_sefNoiseInit(void);
void x3_sefClearEntryTable(void);
void x3_sefSetFieldType(int value);
void x3_srsReleaseFileByName(signed char *name, int value);
void x3_srsReleaseFixedFileByName(signed char *name, int value);
void x3_srsResetPackage(void);
void x3_sefReleaseOwnerEffects(int effectKey);
void x3_sdvDestroyAlters(void);
void x3_sdvWindResetSlots(void);
void x3_sefResetEffectWorld(void);

/* The fog override block that sefGetFogOverrideBlock hands out (the same layout as the one sv_get_image_item.c reads):
 * the enabled word, four fog distances at +0x10 and the fog colour at +0x20. */
typedef struct SefFogOverrideBlock {
    int enabled;
    unsigned char unmodeled_04[0x10 - 0x04];
    float dist[4];
    Vector4 fogColor;
} SefFogOverrideBlock;

SefFogOverrideBlock *x3_sefGetFogOverrideBlock(void);

/* Clears the request key block (the part before the tables of the battle, sevInitPtAllocator clears the same part), the
 * actor entry table and the group timers. */
static void sefClearRequestTables(void) {
    memset(x3_sefGetRequestKeys(), 0, offsetof(SefLinkedContext, unmodeled_2E0));
    memset(&x3_sefEffectEntryTable, 0, sizeof(x3_sefEffectEntryTable));
    memset(x3_sefGroupTimers, 0, SEF_GROUP_TIMERS_SIZE);
}

/*
 * Sets the default keyframe step (1000 thousandths), the record counts (40 effect records, 170 line records, 1100 pt
 * allocations), then clears and resets the effect tables and subsystems in order.
 */
void x3_sefResetEffectSystem(void) {
    x3_sefKeyframeStepBlock.stepThousandths = 1000;
    x3_sefEffectRecordCount = SEF_EFFECT_RECORD_POOL_COUNT;
    x3_sefLineDataCount = SEF_LINE_DATA_POOL_COUNT;
    x3_sefPtAllocCount = SEF_PT_POOL_COUNT;
    x3_srsResetLoaders();
    x3_svInitImageMapper();
    x3_sdvResetSpecialWork();
    x3_sdvInitAlters();
    x3_sevInitPtAllocator();
    x3_sefClearEffectRecordTails();
    x3_sefClearEffectSlots();
    x3_sefClearLineRecordBlock();
    x3_sdvFlareInitTable();
    sefClearRequestTables();
    x3_sefClearEffectTallies();
    x3_sefEffectTablesClear();
    x3_svSceneFlagsClear(1);
    x3_sefEffectFlagSet(0);
    x3_sefNoiseInit();
    x3_slotSystemInit();
    x3_sefClearEntryTable();
    x3_sefSetFieldType(0);
    x3_sefDrawEnabled = 1;
}

extern SefEffectRecord *x3_sefEffectRecords;

/* Rounds a size up to 16 bytes, the alignment of the vectors in the pools. */
#define SEF_POOL_ALIGN(size) (((size) + 15u) & ~15u)

/*
 * Carves the effect pools out of recordPoolMemory and clears them: the point pool first, then the line data and the
 * effect records. Returns the total size. The sizes are those of the typed pools of this host (the console's block was
 * 0x107340 bytes).
 */
unsigned int x3_sefInitRecordPools(void *recordPoolMemory) {
    unsigned char *memory = recordPoolMemory;
    unsigned int pointBytes = SEF_POOL_ALIGN(sizeof(SefPointPool));
    unsigned int lineBytes = SEF_POOL_ALIGN(SEF_LINE_DATA_POOL_COUNT * sizeof(SefLineData));
    unsigned int recordBytes = SEF_POOL_ALIGN(SEF_EFFECT_RECORD_POOL_COUNT * sizeof(SefEffectRecord));

    x3_sefResetEffectSystem();
    x3_gSbStudioBlock[2] = (x3_gSbStudioBlock[2] & ~0xCULL) | 8;
    x3_sefEffectRecordCount = SEF_EFFECT_RECORD_POOL_COUNT;
    x3_sefLineDataCount = SEF_LINE_DATA_POOL_COUNT;
    x3_sefPtAllocCount = SEF_PT_POOL_COUNT;
    x3_sefPtAllocatorState = (SefPointPool *)memory;
    memset(memory, 0, pointBytes);
    x3_sefLineDataRecords = (SefLineData *)(memory + pointBytes);
    memset(memory + pointBytes, 0, lineBytes);
    x3_sefEffectRecords = (SefEffectRecord *)(memory + pointBytes + lineBytes);
    memset(memory + pointBytes + lineBytes, 0, recordBytes);
    return pointBytes + lineBytes + recordBytes;
}

/*
 * Scene setup by sceneMode: 0 clears scene flag 1 and takes the file at gSceneMode0File, 1 sets it and takes the file
 * at gFieldEffectPackage, 2 only sets it. A file, when chosen, is registered as list 0, the package of the scene, with
 * its name (srsFileBufferName gives the name, not a size).
 */
void x3_sefSetSceneMode(int sceneMode) {
    SvFileRequest fileRequest;
    char *filePath;
    unsigned long long studioFlags;

    x3_sefSetFieldType(0);
    x3_gSefAllocRecordCursor = 0;
    filePath = 0;
    x3_gSefEffectSlotCursor = 0;
    x3_sefResetEffectWorld();
    x3_sefClearEntryTable();
    x3_sefSetFogOverride(0, 0);
    studioFlags = x3_gSbStudioBlock[2];
    studioFlags &= ~0x40ULL;
    studioFlags &= ~0xCULL;
    studioFlags |= (unsigned long long)(sceneMode & 3) << 2;
    x3_gSbStudioBlock[6] = 0;
    studioFlags |= 2;
    x3_gSbStudioBlock[2] = studioFlags;
    x3_svImageListRelease(0);
    if (sceneMode == 0) {
        x3_svSceneFlagsClear(1);
        filePath = x3_gSceneMode0File;
    } else if (sceneMode == 1) {
        x3_svSceneFlagsSet(1);
        filePath = x3_gFieldEffectPackage;
    } else if (sceneMode == 2) {
        x3_svSceneFlagsSet(1);
    }
    if (filePath != 0) {
        fileRequest.data = (SvResourceBlob *)filePath;
        fileRequest.name = x3_srsFileBufferName(filePath);
        fileRequest.size = 0;
        fileRequest.kind = 0;
        x3_svRegisterResourceFile(0, &fileRequest);
    }
}

/*
 * Copies the two override vectors, a null source resets that vector to the origin (0, 0, 0, 1). The enabled word
 * records whether any override was given.
 */
void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor) {
    SefFogOverrideBlock *block = x3_sefGetFogOverrideBlock();

    if (fogParams != 0) {
        QuadwordCopyT0(block->dist, fogParams);
    } else {
        Vu0SetOrigin(block->dist);
    }
    if (fogColor != 0) {
        QuadwordCopyT0(&block->fogColor, fogColor);
    } else {
        Vu0SetOrigin(&block->fogColor);
    }
    block->enabled = fogParams != 0 || fogColor != 0;
}

/* Resets the effect world and the effect file loaders (srsResetPackage resets the package list), then releases the
   files of lists 4 to 43 (srsReleaseFileByName with a null name). */
void x3_sefResetWorldAndPackages(void) {
    x3_sefResetEffectWorld();
    x3_srsResetPackage();
    x3_srsReleaseFileByName(0, 1);
}

extern SefCameraMatrixBlock x3_sefCameraMatrixBlock;

/* The tail of both resets: the tables and the camera matrices of the effect system. */
static void sefResetTablesAndCameras(void) {
    x3_srsReleaseFixedFileByName(0, 1);
}

/* Clears what both world resets clear after the files of the fixed buffers are released, and sets both camera matrices
 * to the unit matrix with valid cleared. */
static void sefResetWorldTables(void) {
    sefClearRequestTables();
    x3_sefClearEffectTallies();
    x3_sevInitPtAllocator();
    x3_sefClearEffectRecordTails();
    x3_sefClearEffectSlots();
    x3_sefClearLineRecordBlock();
    x3_sdvResetSpecialWork();
    x3_sefEffectTablesClear();
    x3_sdvDestroyAlters();
    x3_sdvWindResetSlots();
    Vu0CopyUnitMatrix(&x3_sefCameraMatrixBlock.m40, x3_MMathUnitMatrix);
    Vu0CopyUnitMatrix(&x3_sefCameraMatrixBlock.m0, x3_MMathUnitMatrix);
    x3_sefCameraMatrixBlock.w94 = 0;
}

/* Resets the effect world (the slotReleaseAllPools step included, the files of the two fixed buffers released) and the
 * camera matrices to the unit matrix, with valid cleared. */
void x3_sefResetEffectWorld(void) {
    x3_sefReleaseOwnerEffects(-1);
    x3_slotReleaseAllPools();
    sefResetTablesAndCameras();
    sefResetWorldTables();
}

/* The same reset as sefResetEffectWorld without its slotReleaseAllPools step, the scene-reset path calls it. */
void x3_sefResetSceneEffects(void) {
    x3_sefReleaseOwnerEffects(-1);
    sefResetTablesAndCameras();
    sefResetWorldTables();
}
