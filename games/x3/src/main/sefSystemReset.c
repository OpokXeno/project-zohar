#include "common.h"
#include "shared.h"

void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor);

#include "quadword.h"
#include "vu0_macro.h"

extern AlignedVector4 x3_sefOverrideVectorA;
extern AlignedVector4 x3_sefOverrideVectorB;

typedef int s32;

extern s32 x3_sefEffectRecordCount;
extern s32 x3_sefLineDataCount;
extern s32 x3_sefPtAllocCount;
extern s32 x3_sefKeyframeStepBlock[];
extern int x3_sefDrawEnabled;
extern s32 x3_sefRequestKeyBlock[];
extern s32 x3_sefEffectEntryTable[];
extern s32 x3_sefGroupTimers[];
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
void x3_sefEffectTablesClear(void);
void x3_svSceneFlagsClear(s32 flags);
void x3_sefEffectFlagSet(s32 flag);
void x3_sefNoiseInit(void);
void x3_slotSystemInit(void);
void x3_sefClearEntryTable(void);
void x3_sefSetFieldType(s32 value);
void x3_sefResetEffectSystem(void);

/*
 * Sets the default keyframe step (1000 thousandths), the record counts (40
 * effect records, 170 line records, 1100 pt allocations), then clears and
 * resets the effect tables and subsystems in order.
 */
void x3_sefResetEffectSystem(void) {
    s32 defaultKeyframeStep = 1000;
    s32 effectRecordTotal = 0x28;
    s32 lineDataTotal = 0xAA;
    s32 ptAllocTotal = 0x44C;
    s32 *keyframeStepBlock = x3_sefKeyframeStepBlock;

    /* kept: the empty do-while decides the emitted order of the step store. */
    do {
    } while (0);
    keyframeStepBlock[0] = defaultKeyframeStep;
    x3_sefEffectRecordCount = effectRecordTotal;
    x3_sefLineDataCount = lineDataTotal;
    x3_sefPtAllocCount = ptAllocTotal;
    x3_srsResetLoaders();
    x3_svInitImageMapper();
    x3_sdvResetSpecialWork();
    x3_sdvInitAlters();
    x3_sevInitPtAllocator();
    x3_sefClearEffectRecordTails();
    x3_sefClearEffectSlots();
    x3_sefClearLineRecordBlock();
    x3_sdvFlareInitTable();
    memset(x3_sefRequestKeyBlock, 0, 0x2E0);
    memset(x3_sefEffectEntryTable, 0, 0x20720);
    memset(x3_sefGroupTimers, 0, 0x100);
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

typedef long long s64;

/* A word set when either override vector was supplied; sefGetFogOverrideBlock hands out its address. */
extern s32 x3_sefOverrideFlag[4];
extern s64 x3_gSbStudioBlock[];
extern s32 x3_sefEffectRecords;
extern s32 x3_sefLineDataRecords;
extern s32 x3_sefPtAllocatorState;

/*
 * Carves the effect pools out of recordPoolMemory and clears them: the first
 * 0xA7960 bytes go to the pt allocator, then the line data (0x5C4E0 bytes) and
 * the effect records (0x3480 bytes). Returns the total size, 0x107340.
 */
s32 x3_sefInitRecordPools(s32 recordPoolMemory) {
    s64 *studioBlock;
    s32 sectionBase;
    s64 studioFlags;

    x3_sefResetEffectSystem();
    studioBlock = x3_gSbStudioBlock;
    studioFlags = (studioBlock[2] & (~0xC)) | 8;
    studioBlock[2] = studioFlags;
    x3_sefEffectRecordCount = 0x28;
    x3_sefLineDataCount = 0xAA;
    x3_sefPtAllocCount = 0x44C;
    x3_sefPtAllocatorState = recordPoolMemory;
    memset(recordPoolMemory, 0, 0xA7960);
    sectionBase = recordPoolMemory + 0xA7960;
    x3_sefLineDataRecords = sectionBase;
    memset(sectionBase, 0, 0x5C4E0);
    sectionBase = recordPoolMemory + 0x103E40;
    x3_sefEffectRecords = sectionBase;
    memset(sectionBase, 0, 0x3480);
    return 0x107340;
}

extern s32 x3_gSefAllocRecordCursor;
extern s32 x3_gSefEffectSlotCursor;
extern char x3_gSceneMode0File[];
extern char x3_gFieldEffectPackage[];
void x3_sefResetEffectWorld(void);
void x3_svImageListRelease(s32 value);
void x3_svSceneFlagsSet(s32 flags);
s32 x3_srsFileBufferName(char *path);
void x3_svRegisterResourceFile(s32 value, s32 *buffer);

/*
 * Scene setup by sceneMode: 0 clears scene flag 1 and takes the file at
 * gSceneMode0File, 1 sets it and takes the file at gFieldEffectPackage, 2 only sets it.
 * A file, when chosen, is passed to svRegisterResourceFile (as list 0, the package of the scene) with its path and
 * its name (srsFileBufferName returns the name, not a size).
 */
void x3_sefSetSceneMode(s32 sceneMode) {
    s32 fileLoadParams[4];
    char *filePath;
    s64 studioFlags;
    s64 sceneModeBits;

    x3_sefSetFieldType(0);
    x3_gSefAllocRecordCursor = 0;
    filePath = 0;
    x3_gSefEffectSlotCursor = 0;
    x3_sefResetEffectWorld();
    x3_sefClearEntryTable();
    x3_sefSetFogOverride(0, 0);
    studioFlags = x3_gSbStudioBlock[2];
    studioFlags &= ~0x40;
    sceneModeBits = (sceneMode & 3) << 2;
    studioFlags &= ~0xC;
    studioFlags |= sceneModeBits;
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
        fileLoadParams[0] = (s32)filePath;
        fileLoadParams[1] = x3_srsFileBufferName(filePath);
        fileLoadParams[2] = 0;
        fileLoadParams[3] = 0;
        x3_svRegisterResourceFile(0, fileLoadParams);
    }
}

/*
 * Copies the two override vectors; a null source resets that vector to the
 * origin (0, 0, 0, 1). The flag records whether any override was given.
 */
void x3_sefSetFogOverride(Vector4 *fogParams, Vector4 *fogColor) {
    if (fogParams != 0) {
        QuadwordCopyT0(&x3_sefOverrideVectorA, fogParams);
    } else {
        Vu0SetOrigin(&x3_sefOverrideVectorA);
    }
    if (fogColor != 0) {
        QuadwordCopyT0(&x3_sefOverrideVectorB, fogColor);
    } else {
        Vu0SetOrigin(&x3_sefOverrideVectorB);
    }
    x3_sefOverrideFlag[0] = fogParams != 0 || fogColor != 0;
}

void x3_sefResetEffectWorld(void);
void x3_srsReleaseFileByName(s32 lookup, s32 value);
void x3_srsResetPackage(void);

/* Resets the effect world and the effect file loaders (srsResetPackage resets the package list), then releases the
   files of lists 4 to 43 (srsReleaseFileByName with a null name). */
void x3_sefResetWorldAndPackages(void) {
    x3_sefResetEffectWorld();
    x3_srsResetPackage();
    x3_srsReleaseFileByName(0, 1);
}

/* The camera matrices of the effect system: current and previous, and a valid word. */
typedef struct SefCameraBlock {
    Matrix4 currentMatrix;
    Matrix4 previousMatrix;
    unsigned char unmodeled_80[0x14];
    s32 valid;
} SefCameraBlock;

extern SefCameraBlock x3_sefCameraMatrixBlock;
extern const Matrix4 x3_MMathUnitMatrix;
void x3_sefReleaseOwnerEffects(s32 value);
void x3_srsReleaseFixedFileByName(s32 index, s32 value);
void x3_sdvDestroyAlters(void);
void x3_sdvWindResetSlots(void);
void x3_slotReleaseAllPools(void);

/* Resets the effect world (the slotReleaseAllPools step included, the files of the two fixed buffers released) and the
 * camera matrices to the unit matrix, with valid cleared. */
void x3_sefResetEffectWorld(void) {
    x3_sefReleaseOwnerEffects(-1);
    x3_slotReleaseAllPools();
    x3_srsReleaseFixedFileByName(0, 1);
    memset(x3_sefRequestKeyBlock, 0, 0x2E0);
    memset(x3_sefEffectEntryTable, 0, 0x20720);
    memset(x3_sefGroupTimers, 0, 0x100);
    x3_sefClearEffectTallies();
    x3_sevInitPtAllocator();
    x3_sefClearEffectRecordTails();
    x3_sefClearEffectSlots();
    x3_sefClearLineRecordBlock();
    x3_sdvResetSpecialWork();
    x3_sefEffectTablesClear();
    x3_sdvDestroyAlters();
    x3_sdvWindResetSlots();
    Vu0CopyUnitMatrix(x3_sefCameraMatrixBlock.previousMatrix, x3_MMathUnitMatrix);
    Vu0CopyUnitMatrix(x3_sefCameraMatrixBlock.currentMatrix, x3_MMathUnitMatrix);
    x3_sefCameraMatrixBlock.valid = 0;
}

/* The same reset as sefResetEffectWorld without its slotReleaseAllPools step; the scene-reset path calls it. */
void x3_sefResetSceneEffects(void) {
    x3_sefReleaseOwnerEffects(-1);
    x3_srsReleaseFixedFileByName(0, 1);
    memset(x3_sefRequestKeyBlock, 0, 0x2E0);
    memset(x3_sefEffectEntryTable, 0, 0x20720);
    memset(x3_sefGroupTimers, 0, 0x100);
    x3_sefClearEffectTallies();
    x3_sevInitPtAllocator();
    x3_sefClearEffectRecordTails();
    x3_sefClearEffectSlots();
    x3_sefClearLineRecordBlock();
    x3_sdvResetSpecialWork();
    x3_sefEffectTablesClear();
    x3_sdvDestroyAlters();
    x3_sdvWindResetSlots();
    Vu0CopyUnitMatrix(x3_sefCameraMatrixBlock.previousMatrix, x3_MMathUnitMatrix);
    Vu0CopyUnitMatrix(x3_sefCameraMatrixBlock.currentMatrix, x3_MMathUnitMatrix);
    x3_sefCameraMatrixBlock.valid = 0;
}
