#include "common.h"
#include "quadword.h"
#include "main/xenoActor.h"
#include "main/assert_fail.h"
#include "main/xgl_2.h"
#include "main/TiMotionSolver.h"
#include "main/XenoActorEvent.h"

typedef int s32;

typedef unsigned char u8;

typedef struct XenoCdRsrcHeader {
    u8 unmodeled_00[0xD0];
    s32 subPackOffset;
} XenoCdRsrcHeader;

typedef struct XenoSubPack {
    u8 unmodeled_00[0x60];
    s32 matrixCount;
    u8 unmodeled_64[0x4];
    s32 matrixOffset;
} XenoSubPack;

extern XenoMatrix *x3_gXenoActorMatrixTable[];
void x3_pxyUnscrambleHeader(void *header);
XenoMatrix *x3_XenoActorAllocMatrixBlock(s32 count);

typedef unsigned int u32;

/* When gXenoActorMatrixTable[index] is empty, allocates it and copies actor's sub-pack matrices into it. */
void x3_xenoActorMatrixTableLoad(XenoActor *actor, s32 index) {
    XenoCdRsrcHeader *rsrcHeader;
    XenoSubPack *subPack;
    u32 matrixSource;
    s32 i;

    if (actor == 0) {
        return;
    }
    rsrcHeader = (XenoCdRsrcHeader *)actor->rsrc[0];
    if (rsrcHeader == 0) {
        return;
    }
    x3_pxyUnscrambleHeader(rsrcHeader);
    if (x3_gXenoActorMatrixTable[index] != 0) {
        return;
    }
    if (rsrcHeader->subPackOffset == 0) {
        return;
    }
    subPack = (XenoSubPack *)((u8 *)rsrcHeader + rsrcHeader->subPackOffset);
    x3_pxyUnscrambleHeader(subPack);
    matrixSource = (u32)subPack + subPack->matrixOffset;
    x3_gXenoActorMatrixTable[index] = x3_XenoActorAllocMatrixBlock(subPack->matrixCount);
    for (i = 0; i < subPack->matrixCount; i++) {
        QuadwordCopyMatrix(x3_gXenoActorMatrixTable[index] + i, (u8 *)(i * 64 + matrixSource));
    }
}

/* Stores the matrices of gXenoActorMatrixTable[index] back into actor's sub-pack (the reverse of
 * xenoActorMatrixTableLoad). */
void x3_xenoActorMatrixTableStore(XenoActor *actor, s32 index) {
    XenoCdRsrcHeader *rsrcHeader;
    XenoSubPack *subPack;
    u32 matrixDest;
    s32 i;

    if (actor == 0) {
        return;
    }
    rsrcHeader = (XenoCdRsrcHeader *)actor->rsrc[0];
    if (rsrcHeader == 0) {
        return;
    }
    if (x3_gXenoActorMatrixTable[index] == 0) {
        return;
    }
    i = 0;
    subPack = (XenoSubPack *)((u8 *)rsrcHeader + rsrcHeader->subPackOffset);
    matrixDest = (u32)subPack + subPack->matrixOffset;
    if (subPack->matrixCount <= 0) {
        return;
    }
    for (; i < subPack->matrixCount; i++) {
        QuadwordCopyMatrix((u8 *)(i * 64 + matrixDest), x3_gXenoActorMatrixTable[index] + i);
    }
}

typedef struct XevDescView {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    XenoCdActorSlot *actorEntries[0x98D];
    u32 actorEntryCount;
    u8 unk_3F10[0x10];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescView;

#define gXevDescView (*(XevDescView *)&x3_gXevDesc)

/* Returns the slot of the actor table whose refA id (or refB id, kind 1) is id, or 0 when none matches. */
XenoCdActorSlot *x3_xenoCdActorSlotFind(s32 id) {
    u32 i;
    XenoCdActorSlot *slot;

    if (id < 0) {
        return 0;
    }
    i = 0;
    while (i < gXevDescView.actorEntryCount) {
        slot = gXevDescView.actorEntries[i];
        if (slot->refA != 0) {
            if (slot->refA->id == id) {
                return slot;
            }
        } else if (slot->refB != 0 && slot->refB->kind == 1 && slot->refB->id == id) {
            return slot;
        }
        i++;
    }
    return 0;
}

/* Current actor record pointed to by gXenoCurrentActorRecord. */
typedef struct XenoActorRecord {
    u8 unk_00[0xC];
    s32 actorDataAddress;
    u8 unk_10[0x8];
    s32 unk_18;
    u8 unk_1C[0x14];
    s32 unk_30;
    u8 unk_34[0x4];
    s32 unk_38;
} XenoActorRecord;

/* Range record pointed to by gXenoCurrentActorRange: length is rangeEnd - rangeBegin. */
typedef struct XenoActorRange {
    u8 unk_00[0xC];
    s32 rangeBegin;
    s32 rangeEnd;
} XenoActorRange;

s32 x3_pxySetSyncMode(s32 mode);
s32 x3_pxySetFieldMode(s32 mode);
s32 x3_xevFrameStatusLowBitSet(void);

/* Enables header scanning only when frame status bit 0x1 is clear, then sets sync mode 2. */
void x3_xenoActorEventSetSyncMode(void) {
    if (x3_xevFrameStatusLowBitSet() != 0) {
        x3_pxySetFieldMode(0);
    } else {
        x3_pxySetFieldMode(1);
    }
    x3_pxySetSyncMode(2);
}

void x3_tiVu0LoadIdentityMatrix(void);
void x3_xglCurMulTranslate(float *translation);
void x3_xglCurMulRotateX(float angle);
void x3_xglCurMulRotateY(float angle);
void x3_xglCurMulRotateZ(float angle);
void x3_xglCurMulScaleXYZ(const float scale[3]);
void x3_xglCurMatrixGet(float matrix[4][4]);

typedef struct XenoPlacement {
    u8 unmodeled_00[0x14];
    s32 count;
    s32 dataOffset;
} XenoPlacement;

typedef struct XenoPlacementRecord {
    float translate[3];
    float rotate[3];
    float scale[3];
} XenoPlacementRecord;

typedef struct XenoMatrixSlot {
    float matrix[15];
    u32 flags;
} XenoMatrixSlot;

/* Sets the flagged matrices of actor's sub-pack from the placement records: each record's translate, rotate and scale
 * is applied to the current matrix and stored. */
void x3_xenoActorSubPackApplyPlacements(XenoActor *actor, XenoPlacement *placement, s32 frameIndex) {
    XenoCdRsrcHeader *rsrcHeader;
    XenoSubPack *subPack;
    XenoMatrixSlot *matrices;
    XenoPlacementRecord record;
    u8 *cursor;
    u32 i;

    rsrcHeader = (XenoCdRsrcHeader *)actor->rsrc[0];
    if (placement->count == 0) {
        return;
    }
    x3_pxyUnscrambleHeader(rsrcHeader);
    subPack = (XenoSubPack *)((u8 *)rsrcHeader + rsrcHeader->subPackOffset);
    x3_pxyUnscrambleHeader(subPack);
    if (placement->count != subPack->matrixCount) {
        return;
    }
    matrices = (XenoMatrixSlot *)((u8 *)subPack + subPack->matrixOffset);
    cursor = (u8 *)placement + placement->dataOffset;
    for (i = 0; i < placement->count; i++) {
        x3_tiMotionReadAnimatedValues(record.translate, &cursor, frameIndex, 9);
        if (record.translate[0] > -99999.0f) {
            x3_tiVu0LoadIdentityMatrix();
            if (record.translate[0] != 0.0f || record.translate[1] != 0.0f || record.translate[2] != 0.0f) {
                x3_xglCurMulTranslate(record.translate);
            }
            if (record.rotate[2] != 0.0f) {
                x3_xglCurMulRotateZ(record.rotate[2]);
            }
            if (record.rotate[1] != 0.0f) {
                x3_xglCurMulRotateY(record.rotate[1]);
            }
            if (record.rotate[0] != 0.0f) {
                x3_xglCurMulRotateX(record.rotate[0]);
            }
            x3_xglCurMulScaleXYZ(record.scale);
            x3_xglCurMatrixGet((float (*)[4]) & matrices[i]);
            matrices[i].flags |= 1;
        }
    }
}

void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackFrustum(float left, float right, float bottom, float top, float nearPlane, float farPlane);
void x3_xglMatrixStackSave(float matrix[4][4]);
void x3_xglCurMatrixSet(float matrix[4][4]);
void x3_xglCurApplyVector(float *destination, float *source);
struct XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

typedef struct XenoCameraView {
    u8 unmodeled_00[0x20];
    float nearPlane;
    float farPlane;
    u8 unmodeled_28[0x50];
    float depthOffset;
    u8 unmodeled_7C[0x0C];
    float depthScale;
    u8 unmodeled_8C[0x3AC];
    float left;
    u8 unmodeled_43C[0x0C];
    float right;
    u8 unmodeled_44C[0x0C];
    float bottom;
    u8 unmodeled_45C[0x0C];
    float top;
} XenoCameraView;

typedef struct XenoUnalignedVec4 {
    u8 unmodeled_00[16];
} XenoUnalignedVec4;

/* Projects the point source through the active camera's frustum and returns its depth, 0 when it is behind the camera.
 */
s32 x3_xenoActorEventDepthOfPoint(XenoUnalignedVec4 *worldPoint) {
    XenoCameraView *camera;
    XenoUnalignedVec4 vector;
    float saved[4][4];
    float *components;
    s32 depth;

    camera = (XenoCameraView *)x3_xglStudioSelectGetActiveCamera(0);
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackFrustum(camera->left, camera->right, camera->bottom, camera->top, camera->nearPlane,
                          camera->farPlane);
    x3_xglMatrixStackSave(saved);
    vector = *worldPoint;
    x3_xglCurMatrixSet(saved);
    x3_xglCurApplyVector((float *)&vector, (float *)&vector);
    components = (float *)&vector;
    depth = 0;
    if (components[2] < 0.0f) {
        depth = 0;
    } else {
        depth = (s32)(u32)(components[2] / components[3] * camera->depthScale + camera->depthOffset);
    }
    return depth;
}

/* Returns actorBlockPointer advanced by displacementBytes, as a byte pointer. */
u8 *x3_xenoActorEventAddOffset(s32 actorBlockPointer, s32 displacementBytes) {
    return (u8 *)(actorBlockPointer + displacementBytes);
}

s32 x3_eventRecordAt144(XenoActorTable *table, u32 index);
s32 x3_tiWindApplySetEntries(s32 entry, s32 value);

/* Wind pass: runs tiWindApplySetEntries for every wind record of the current actor record, with the global frame. */
void x3_xevApplyWind(void) {
    u32 actorCount;
    XevDesc *loopEventDesc;
    XevDesc *eventDesc;
    u32 actorIndex;
    u32 visitedCount;
    s32 actorEntry;

    visitedCount = 0;
    eventDesc = &gEventDesc;
    if (eventDesc->currentActorRecord->windCount != 0) {
        do {
            actorIndex = visitedCount;
            visitedCount += 1;
            /* kept: the loop re-reads the stream through its own pointer, as the original does */
            loopEventDesc = &gEventDesc;
            actorEntry = x3_eventRecordAt144(loopEventDesc->currentActorRecord, actorIndex);
            x3_tiWindApplySetEntries(actorEntry, loopEventDesc->unk_3F20);
            actorCount = loopEventDesc->currentActorRecord->windCount;
        } while (visitedCount < actorCount);
    }
}

typedef struct XenoActorRefAView {
    u8 unmodeled_00[0x30];
    s32 id;
} XenoActorRefAView;

typedef struct XenoActorRefBView {
    u8 unmodeled_00[0x24];
    s32 id;
    s32 kind;
} XenoActorRefBView;

typedef struct XenoCdActorSlotView {
    u8 unmodeled_000[0x640];
    XenoActorRefAView *refA;
    XenoActorRefBView *refB;
} XenoCdActorSlotView;

typedef struct XevDescAlt {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    XenoCdActorSlotView *actorEntries[0x98D];
    u32 actorEntryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescAlt;

#define gXevDescAlt (*(XevDescAlt *)&x3_gXevDesc)

s32 x3_xenoActorEntryAt336(XenoActorTable *table, u32 index);
void x3_tiGlobalCollBuildTables(s32 entry, s32 value);

typedef struct XenoActorTableCount58 {
    u8 unmodeled_00[0x58];
    u32 entryCount;
} XenoActorTableCount58;

/* Collision pass: clears the collision tables, then runs tiGlobalCollBuildTables for every collision record of the
 * current actor record (assert on a missing record). */
void x3_xevApplyCollision(void) {
    u32 index;
    s32 actorEntry;

    x3_tiGlobalCollBuildTables(0, 0);
    for (index = 0; index < ((XenoActorTableCount58 *)gXevDescAlt.currentActorRecord)->entryCount; index++) {
        actorEntry = x3_xenoActorEntryAt336(gXevDescAlt.currentActorRecord, index);
        if (actorEntry == 0) {
            x3_assertFailed("pColl", "XenoActorEvent.euc.c", 533);
        }
        x3_tiGlobalCollBuildTables(actorEntry, gXevDescAlt.unk_3F20);
    }
}

static s32 sSlotCommandWords[2];
void *x3_actorRecordsEnd(XenoActorTable *table, u32 index);
void x3_slotReleaseAllPools(void);
void x3_slotSetAllPaused(s32 enable);
void x3_slotSetupMode0(s32 slot, s32 mode, void *payload);
void x3_slotFixedRecordSetPayload(void *payload);
void x3_filterCrossFadeStart(void *command);

typedef struct XenoActorBlock {
    u8 unk_00[0xC];
    u32 entryCount;
    s32 entryKind[16];
    s32 entryOffset[16];
} XenoActorBlock;

typedef struct XenoActorTableCount48 {
    u8 unk_00[0x48];
    u32 entryCount;
} XenoActorTableCount48;

typedef struct XenoStreamRecord8 {
    f32 field0;
    f32 field4;
    f32 field8;
    f32 fieldC;
    f32 field10;
    f32 field14;
    f32 field18;
    f32 field1C;
} XenoStreamRecord8;

typedef struct XenoPackedRecord8 {
    s32 field0;
    s32 field4;
    s32 field8;
    s32 fieldC;
    s32 field10;
    s32 field14;
    s32 field18;
    s32 field1C;
} XenoPackedRecord8;

typedef struct XenoStreamRecord5 {
    f32 field0;
    f32 field4;
    f32 field8;
    f32 fieldC;
    f32 field10;
} XenoStreamRecord5;

typedef struct XenoPackedRecord5 {
    s32 field0;
    s32 field4;
    s32 field8;
    s32 fieldC;
    s32 field10;
} XenoPackedRecord5;

typedef struct XenoPackedRecord6 {
    s32 field0;
    s32 field4;
    s32 field8;
    s32 fieldC;
    s32 field10;
    s32 field14;
} XenoPackedRecord6;

typedef struct XenoStreamRecord3 {
    f32 field0;
    f32 field4;
    f32 field8;
} XenoStreamRecord3;

typedef struct XenoPackedRecord3 {
    s32 field0;
    s32 field4;
    s32 field8;
} XenoPackedRecord3;

typedef struct XenoPackedRecord4 {
    s32 field0;
    s32 field4;
    s32 field8;
    s32 fieldC;
} XenoPackedRecord4;

typedef struct XenoFloatPair2 {
    f32 field0;
    f32 field4;
} XenoFloatPair2;

typedef union XenoFloatBits {
    f32 f;
    s32 s;
} XenoFloatBits;

const char x3_gAssertElemHeaderName[24] = "pElemHeader";

/* Screen-filter pass: for every filter record of the current actor record, reads each animated element at the current
 * frame and sends it to the filter slot entryIndex + 0xA0 (or to the fixed-record or command setters); enableSlots == 1
 * enables all filter slots, else they are cleared. Assert when a record is missing. */
void x3_xevApplyScreenFilters(s32 enableSlots) {
    XenoStreamRecord8 kind0Record;
    XenoPackedRecord8 kind0Payload;
    XenoStreamRecord5 kind1Record;
    XenoPackedRecord6 kind1Payload;
    XenoStreamRecord3 kind2Record;
    XenoPackedRecord3 kind2Payload;
    XenoStreamRecord3 kind3Record;
    XenoPackedRecord4 kind3Payload;
    XenoStreamRecord5 kind4Record;
    XenoPackedRecord5 kind4Payload;
    XenoStreamRecord5 kind6Record;
    XenoPackedRecord5 kind6Payload;
    f32 kind6Point[4];
    XenoStreamRecord3 kind7Record;
    XenoPackedRecord4 kind7Payload;
    XenoFloatPair2 kind5Pair;
    u8 *kind0Cursor;
    u8 *kind1Cursor;
    u8 *kind2Cursor;
    u8 *kind3Cursor;
    u8 *kind4Cursor;
    u8 *kind6Cursor;
    u8 *kind7Cursor;
    u8 *kind5Cursor;
    XenoActorBlock *actorBlock;
    s32 actorIndex;
    s32 entryIndex;
    s32 commandWord;
    XenoFloatBits floatBits;
    XevDescAlt *eventDesc;

    x3_slotReleaseAllPools();
    actorIndex = 0;
    while (actorIndex < ((XenoActorTableCount48 *)gXevDescAlt.currentActorRecord)->entryCount) {
        actorBlock = x3_actorRecordsEnd(gXevDescAlt.currentActorRecord, (u32)actorIndex);
        if (actorBlock == 0) {
            x3_assertFailed(x3_gAssertElemHeaderName, "XenoActorEvent.euc.c", 0x229);
        }
        entryIndex = 0;
        while (entryIndex < actorBlock->entryCount) {
            switch (actorBlock->entryKind[entryIndex] - 0x29) {
            case 0:
                kind0Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind0Record.field0, &kind0Cursor, gXevDescAlt.unk_3F20, 8);
                kind0Payload.field0 = (s32)kind0Record.field0;
                kind0Payload.field4 = (s32)kind0Record.field4;
                kind0Payload.field8 = (s32)kind0Record.field8;
                kind0Payload.fieldC = (s32)kind0Record.fieldC;
                kind0Payload.field10 = (s32)kind0Record.field10;
                kind0Payload.field14 = (s32)kind0Record.field14;
                kind0Payload.field18 = (s32)kind0Record.field18;
                kind0Payload.field1C = (s32)kind0Record.field1C;
                x3_slotSetupMode0(entryIndex + 0xA0, 4, &kind0Payload.field0);
                break;
            case 1:
                kind1Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind1Record.field0, &kind1Cursor, gXevDescAlt.unk_3F20, 5);
                kind1Payload.field14 = 0x80;
                kind1Payload.field8 = (s32)(kind1Record.field0 * 255.0f);
                kind1Payload.fieldC = (s32)(kind1Record.field4 * 255.0f);
                kind1Payload.field0 = (s32)(kind1Record.fieldC * 255.0f) - 0x80;
                kind1Payload.field4 = (s32)(kind1Record.field10 * 255.0f) - 0x80;
                kind1Payload.field10 = (s32)(kind1Record.field8 * 255.0f);
                x3_slotFixedRecordSetPayload(&kind1Payload.field0);
                break;
            case 2:
                kind2Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind2Record.field0, &kind2Cursor, gXevDescAlt.unk_3F20, 3);
                kind2Payload.field0 = (s32)kind2Record.field0;
                kind2Payload.field4 = (s32)kind2Record.field4;
                kind2Payload.field8 = (s32)kind2Record.field8;
                x3_slotSetupMode0(entryIndex + 0xA0, 0x1E, &kind2Payload.field0);
                break;
            case 3:
                kind3Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind3Record.field0, &kind3Cursor, gXevDescAlt.unk_3F20, 3);
                kind3Payload.fieldC = 0;
                kind3Payload.field0 = (s32)kind3Record.field0;
                kind4Record.field0 = 0.0f;
                kind3Payload.field4 = (s32)(kind3Record.field4 * 255.0f);
                kind3Payload.field8 = (s32)(kind3Record.field8 * 255.0f);
                x3_slotSetupMode0(entryIndex + 0xA0, 9, &kind3Payload.field0);
                break;
            case 4:
                kind4Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind4Record.field0, &kind4Cursor, gXevDescAlt.unk_3F20, 5);
                kind4Payload.field0 = (s32)kind4Record.field0;
                kind4Payload.fieldC = (s32)kind4Record.fieldC;
                kind4Payload.field4 = (s32)(kind4Record.field4 * 255.0f);
                kind4Payload.field8 = (s32)(kind4Record.field8 * 255.0f);
                kind4Payload.field10 = (s32)kind4Record.field10;
                x3_slotSetupMode0(entryIndex + 0xA0, 9, &kind4Payload.field0);
                break;
            case 6:
                kind6Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                memset(kind6Point, 0, 0x10);
                eventDesc = &gXevDescAlt;
                kind6Point[3] = 1.0f;
                x3_tiMotionReadAnimatedValues(&kind6Record.field0, &kind6Cursor, eventDesc->unk_3F20, 5);
                kind6Point[2] = -kind6Record.fieldC;
                kind6Payload.field0 = x3_xenoActorEventDepthOfPoint((XenoUnalignedVec4 *)kind6Point);
                kind6Payload.field4 = (u32)kind6Record.field0;
                kind6Payload.field8 = (u32)(kind6Record.field8 * 128.0f);
                kind6Payload.fieldC = (u32)kind6Record.field10;
                kind6Payload.field10 = (u32)kind6Record.field4;
                x3_slotSetupMode0(entryIndex + 0xA0, 0x21, &kind6Payload.field0);
                break;
            case 7:
                kind7Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind7Record.field0, &kind7Cursor, gXevDescAlt.unk_3F20, 3);
                kind7Payload.field0 = 0xFFFFFF;
                kind7Payload.field4 = (u32)kind7Record.field0;
                kind7Payload.field8 = (u32)(kind7Record.field8 * 128.0f);
                kind7Payload.fieldC = 0;
                floatBits.s = (u32)kind7Record.field4;
                kind5Pair.field0 = floatBits.f;
                x3_slotSetupMode0(entryIndex + 0xA0, 0x21, &kind7Payload.field0);
                break;
            case 5:
                kind5Cursor = x3_xenoActorEventAddOffset((s32)actorBlock, actorBlock->entryOffset[entryIndex]);
                x3_tiMotionReadAnimatedValues(&kind5Pair.field0, &kind5Cursor, gXevDescAlt.unk_3F20, 2);
                if (0.9999f <= kind5Pair.field0) {
                    commandWord = (s32)kind5Pair.field4;
                    sSlotCommandWords[0] = commandWord;
                    sSlotCommandWords[1] = 1;
                    x3_filterCrossFadeStart(sSlotCommandWords);
                }
                break;
            }
            entryIndex += 1;
        }
        actorIndex += 1;
    }
    if (enableSlots != 1) {
        x3_slotSetAllPaused(0);
        return;
    }
    x3_slotSetAllPaused(1);
}

typedef struct XenoActorTableView {
    u8 unk_00[0x38];
    s32 unk_38;
    u8 unk_3C[0x14];
    u32 actorCount;
} XenoActorTableView;

typedef struct XenoActorSlot {
    u8 unk_00[0x20];
    float unk_20;
    float unk_24;
    float unk_28;
    u8 unk_2C[0x24];
    float unk_50;
    float unk_54;
    float unk_58;
    u8 unk_5C[0x24];
    float unk_80;
    float unk_84;
    union {
        float f;
        s32 i;
    } unk_88;
    u8 unk_8C[0x4];
    s32 flags;
    float unk_94;
    u8 unk_98[0x5A8];
    u8 *entry640;
    u8 *entry644;
} XenoActorSlot;

typedef struct XevDescLocal {
    u8 unk_0000[0x1810];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x84];
    XenoActorTableView *currentActorRecord;
    XenoActorSlot *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    u8 unk_3F28[0x8];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
    s32 unk_415C;
} XevDescLocal;

#define gXevDescLocal (*(XevDescLocal *)x3_gXevDesc)


/* Opens the event path: strips its extension, builds evt\<name>.xev with sprintf, then resets the descriptor counters
 * and sets the cached path of the pack file. */
void x3_xenoActorEventOpenFile(char *path) {
    char *eventFileName;
    char *charCursor;
    s32 pathLength;

    eventFileName = (char *)gXevDescLocal.pathBuffer;
    charCursor = (char *)gXevDescLocal.cachedFilePath + 0x40;
    strcpy(charCursor, path);
    while (*charCursor != '.' && *charCursor != 0) {
        charCursor++;
    }
    if (*charCursor == '.') {
        *charCursor = 0;
    }
    sprintf(eventFileName, "evt\\%s", path);
    charCursor = eventFileName;
    while (*charCursor != '.' && *charCursor != 0) {
        charCursor++;
    }
    if (*charCursor == '.') {
        *charCursor = 0;
    }
    strcat(eventFileName, ".xev");
    pathLength = strlen(eventFileName);
    gXevDescLocal.unk_3F1C = 1;
    gXevDescLocal.readOffset = 0;
    gXevDescLocal.unk_3F20 = 0;
    gXevDescLocal.matchValue = 0;
    gXevDescLocal.readIndex = 0;
    gXevDescLocal.entryIndex = 0;
    ((void *(*)())memset)(gXevDescLocal.cachedFilePath, 0, 0x40);
    strcpy((char *)gXevDescLocal.cachedFilePath, (char *)gXevDescLocal.pathBuffer);
    gXevDescLocal.cachedFilePath[pathLength - 1] = 'p';
    gXevDescLocal.cachedFileSize = -1;
    gXevDescLocal.unk_415C = -1;
}

extern unsigned char x3_gXenoActorBufferA[];

/* Returns the address of gXenoActorBufferA, the 64-byte ADX sound path buffer that xenoActorPlayBufferedAdx
 * (xenoActorAdxSound.c) passes to xenoActorPlayAdxSound. */
u8 *x3_xenoActorEventGetBufferA(void) {
    return x3_gXenoActorBufferA;
}

extern unsigned char x3_gXenoActorBufferB[];

/* Returns the address of the 64-byte buffer gXenoActorBufferB. */
u8 *x3_xenoActorEventGetBufferB(void) {
    return x3_gXenoActorBufferB;
}

extern unsigned char x3_gXenoActorBufferC[];

/* Returns the address of the 64-byte buffer gXenoActorBufferC. */
u8 *x3_xenoActorEventGetBufferC(void) {
    return x3_gXenoActorBufferC;
}

typedef struct XenoActorSlotEntry {
    u8 unmodeled_00[0x50C];
    s32 activeFlag;
} XenoActorSlotEntry;

typedef struct XevDescOther {
    u8 unk_0000[0x1800];
    s32 unk_1800;
    u8 unk_1804[0xC];
    u8 unk_1810[0x40];
    u8 cachedFilePath[0x80];
    void *unk_18D0;
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntry *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    s32 unk_3F24;
    u8 *unk_3F28;
    u8 *unk_3F2C;
    s32 unk_3F30;
    s32 unk_3F34;
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 unk_3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescOther;

#define gXevDescOther (*(XevDescOther *)x3_gXevDesc)

s32 x3_xglCdServiceIfPending(void);
void x3_xglCdReadFilePart();
void x3_xglCdRingReadNoNotify();

/* When a pending prefetch is flagged, reads 0x1800 bytes into the stream buffer and points the two buffer cursors at
 * it. */
void x3_xenoActorEventPrefetchBlock(void) {
    if (gXevDescOther.unk_1800 != 0) {
        while (x3_xglCdServiceIfPending() != 0) {
        }
        x3_xglCdReadFilePart(gXevDescOther.unk_1810, &gXevDescOther, 0, x3_xglCdRingReadNoNotify, 0, 0x1800);
        while (x3_xglCdServiceIfPending() != 0) {
        }
        gXevDescOther.unk_3F28 = (u8 *)&gXevDescOther + 0x1000;
        gXevDescOther.unk_3F2C = (u8 *)&gXevDescOther + 0x1004;
        gXevDescOther.unk_18D0 = &gXevDescOther;
    }
}

s32 x3_xglCdGetFileSize();

/* Returns the cached size of the current CD file; a negative cache means it is not known yet, so xglCdGetFileSize fills
 * it in. */
s32 x3_xglCdGetCachedFileSize(void) {
    XevDesc *eventDesc = &gEventDesc;
    s32 cachedSize;

    cachedSize = eventDesc->cachedFileSize;
    if (cachedSize < 0) {
        cachedSize = x3_xglCdGetFileSize(eventDesc->cachedFilePath);
        eventDesc->cachedFileSize = cachedSize;
    }
    return cachedSize;
}

s32 x3_xglCdGetCachedFileSize();

#define XGL_CD_SECTOR_SIZE 0x800

/* Returns the cached CD file size rounded up to whole sectors of XGL_CD_SECTOR_SIZE bytes. */
s32 x3_xglCdGetSectorAlignedFileSize(void) {
    return (x3_xglCdGetCachedFileSize() + (XGL_CD_SECTOR_SIZE - 1)) & ~(XGL_CD_SECTOR_SIZE - 1);
}

extern s32 x3_gXenoActorEventStatusTable[];

/* Returns the first word of the nine-word table gXenoActorEventStatusTable (copied into the item status of the event
 * descriptor at +0x3F48 by the resource loader). */
s32 x3_xenoActorEventGetStatus45C(void) {
    return x3_gXenoActorEventStatusTable[0];
}

s32 x3_xevModeIsGame(void);
s32 x3_xevModeLooseFiles(void);
s32 x3_xevResourceIndexResolve();
s32 x3_xevResourceListLoad();
extern XenoActorRange *x3_gXenoCurrentActorRange[];

/* Picks the resource list loader by the mode word: xevResourceIndexResolve (the pack resolver) when only mode bit 0x1
 * is set, xevResourceListLoad (loose files) when bit 0x20 is set or bit 0x1 is clear. */
s32 x3_xenoActorEventReadDispatch(s32 request) {
    if (x3_xevModeLooseFiles() != 0) {
        request = x3_xevResourceListLoad(request, (u8 *)x3_gXenoCurrentActorRange[0] + 0x50);
    } else if (x3_xevModeIsGame() != 0) {
        request = x3_xevResourceIndexResolve(request, (u8 *)x3_gXenoCurrentActorRange[0] + 0x50);
    } else {
        request = x3_xevResourceListLoad(request, (u8 *)x3_gXenoCurrentActorRange[0] + 0x50);
    }
    return request;
}

typedef struct XenoActorTableAlt {
    u8 unk_00[0xC];
    s32 dataSize;
    u8 unk_10[0x40];
    u32 actorCount;
} XenoActorTableAlt;

typedef struct XevDescSecond {
    u8 unk_0000[0x1800];
    XenoActorTableAlt *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x84];
    XenoActorTableAlt *currentActorRecord;
    u8 unk_18D8[0x2628];
    s32 readIndex;
    s32 entryIndex;
    u8 unk_3F08[0x10];
    s32 readOffset;
    u8 unk_3F1C[0x4];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescSecond;

#define gXevDescSecond (*(XevDescSecond *)x3_gXevDesc)

/* Reads the next 0x800-byte chunk of the stream, then the record of the current ring entry, and advances readOffset
 * past it. */
void x3_xenoActorEventReadNextChunk(void) {
    XenoActorTableAlt *currentEntry;
    XenoActorTableAlt *readBuffer;
    s32 dataSize;

    gXevDescSecond.readOffset += 0x1800;
    x3_xglCdReadFilePart(gXevDescSecond.pathBuffer, gXevDescSecond.ringEntry[gXevDescSecond.readIndex], 0,
                      x3_xglCdRingReadNoNotify, gXevDescSecond.readOffset, 0x800);
    while (x3_xglCdServiceIfPending() != 0) {
    }
    currentEntry = gXevDescSecond.ringEntry[gXevDescSecond.entryIndex];
    readBuffer = gXevDescSecond.ringEntry[gXevDescSecond.readIndex];
    dataSize = currentEntry->dataSize;
    gXevDescSecond.currentActorRecord = currentEntry;
    x3_xglCdReadFilePart(gXevDescSecond.pathBuffer, readBuffer, 0, x3_xglCdRingReadNoNotify, gXevDescSecond.readOffset,
                      dataSize + 0xB0);
    gXevDescSecond.readOffset += gXevDescSecond.currentActorRecord->dataSize + 0xB0;
    while (x3_xglCdServiceIfPending() != 0) {
    }
}

typedef struct XenoActorTableLocal {
    u8 unk_00[0x4];
    u32 unk_04;
    u32 unk_08;
    s32 dataSize;
    s32 unk_10;
    s32 unk_14;
    s32 entryCount;
    u8 unk_1C[0x34];
    u32 actorCount;
} XenoActorTableLocal;

typedef struct XenoActorCount {
    s32 count;
} XenoActorCount;

typedef struct XenoActorEntryView {
    u8 unk_00[0x14];
    s32 actorPayloadSize;
    u8 unk_18[0x8];
    u32 slotIndex;
} XenoActorEntryView;

typedef struct XenoActorSlotView {
    u8 unk_000[0x90];
    s32 flags;
    u8 unk_094[0x5AC];
    XenoActorEntryView *entry640;
    u8 unk_644[0x4];
    s32 slotKey648;
} XenoActorSlotView;

typedef struct XevDescThird {
    u8 unk_0000[0x1800];
    XenoActorTableLocal *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x80];
    XenoActorTableLocal *pendingRecord;
    XenoActorTableLocal *currentActorRecord;
    XenoActorSlotView *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 flags3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
    s32 unk_415C;
} XevDescThird;

#define gXevDescThird (*(XevDescThird *)x3_gXevDesc)

u8 *x3_tiSlotTableEnd(void *base, s32 unused_arg1, u32 slotSteps);
void x3_xglEulerFromRotation(Vector4 *euler, Vector4 *rotation);

/* Sets the camera travel position, rotation and field of view from each record of the current actor table (fixed clip
 * range). */
void x3_xenoActorEventApplyCamera(XglCamera *camera) {
    Vector4 rotation;
    float values[6];
    u8 *recordCursor;
    u32 i;
    u8 *cameraRecord;

    for (i = 0; i < gXevDescThird.currentActorRecord->unk_10; i++) {
        cameraRecord = x3_tiSlotTableEnd(gXevDescThird.currentActorRecord, gXevDescThird.unk_3F20, i);
        if (cameraRecord == 0) {
            x3_assertFailed("pElemCamera", "XenoActorEvent.euc.c", 1048);
        }
        recordCursor = cameraRecord + 32;
        x3_tiMotionReadAnimatedValues(values, &recordCursor, gXevDescThird.unk_3F20, 6);
        camera->travel.position.x = values[0];
        camera->travel.position.y = values[1];
        camera->travel.position.z = values[2];
        rotation.x = values[3];
        rotation.y = values[4];
        rotation.z = values[5];
        x3_xglEulerFromRotation(&camera->travel.rotation, &rotation);
        x3_tiMotionReadAnimatedValues(values, &recordCursor, gXevDescThird.unk_3F20, 1);
        camera->screen.clipRange.vector.x = 0.08f;
        camera->screen.clipRange.vector.y = 15000.0f;
        camera->travel.fov = values[0];
    }
}

typedef struct XenoActorTableOther {
    u8 unk_00[0x4];
    u32 unk_04;
    u32 unk_08;
    s32 dataSize;
    s32 unk_10;
    s32 unk_14;
    s32 entryCount;
    u8 unk_1C[0x24];
    s32 unk_40;
    u8 unk_44[0xC];
    u32 actorCount;
} XenoActorTableOther;

typedef struct XenoActorEntryAlt {
    u8 unk_00[0x14];
    s32 actorPayloadSize;
    u8 unk_18[0x8];
    u32 slotIndex;
} XenoActorEntryAlt;

typedef struct XenoActorSlotAlt {
    u8 unk_000[0x90];
    s32 flags;
    u8 unk_094[0x5AC];
    XenoActorEntryAlt *entry640;
    u8 unk_644[0x4];
    s32 slotKey648;
} XenoActorSlotAlt;

typedef struct XevDescFourth {
    u8 unk_0000[0x1800];
    XenoActorTableOther *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x80];
    XenoActorTableOther *pendingRecord;
    XenoActorTableOther *currentActorRecord;
    XenoActorSlotAlt *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 flags3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
    s32 unk_415C;
} XevDescFourth;

#define gXevDescFourth (*(XevDescFourth *)x3_gXevDesc)

u8 *x3_xenoActorEntryAt96(XenoActorTableOther *table, u32 index);
void x3_gifStateSetTimings(s32 a, s32 b, s32 c);

extern const char x3_gAssertPRgName[];

/* Applies the render global records (36 floats each) of the current actor record: camera clip range, two frame status
 * flags (texture drop, model flag) and the gifState filter timings. */
void x3_xevApplyRenderGlobals(XglCamera *camera) {
    float values[36];
    u8 *recordCursor;
    u8 *cameraRecord;
    u32 i;

    for (i = 0; i < gXevDescFourth.currentActorRecord->unk_40; i++) {
        cameraRecord = x3_xenoActorEntryAt96(gXevDescFourth.currentActorRecord, i);
        if (cameraRecord == 0) {
            x3_assertFailed(x3_gAssertPRgName, "XenoActorEvent.euc.c", 1088);
        }
        recordCursor = cameraRecord + 96;
        x3_tiMotionReadAnimatedValues(values, &recordCursor, gXevDescFourth.unk_3F20, 36);
        camera->screen.clipRange.vector.x = values[0];
        camera->screen.clipRange.vector.y = values[1];
        if (0.9999899864f <= values[2]) {
            gXevDescFourth.flags3F50 |= 8;
        }
        if (values[3] < 9.999999747e-06f) {
            gXevDescFourth.flags3F50 |= 0x10;
        }
        x3_gifStateSetTimings((s32)values[4], (s32)(values[5] * 128.0f), (s32)values[6]);
    }
}

typedef struct XenoActorTableSecond {
    u8 unk_00[0x4];
    u32 unk_04;
    u32 unk_08;
    s32 dataSize;
    s32 unk_10;
    s32 unk_14;
    s32 entryCount;
    u8 unk_1C[0x4];
    s32 unk_20;
    u8 unk_24[0x1C];
    s32 unk_40;
    u8 unk_44[0xC];
    u32 actorCount;
} XenoActorTableSecond;

typedef struct XenoActorEntryLocal {
    u8 unk_00[0x14];
    s32 actorPayloadSize;
    u8 unk_18[0x8];
    u32 slotIndex;
} XenoActorEntryLocal;

typedef struct XenoActorSlotLocal {
    u8 unk_000[0x90];
    s32 flags;
    u8 unk_094[0x5AC];
    XenoActorEntryLocal *entry640;
    u8 unk_644[0x4];
    s32 slotKey648;
} XenoActorSlotLocal;

typedef struct XevDescFifth {
    u8 unk_0000[0x1800];
    XenoActorTableSecond *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x80];
    XenoActorTableSecond *pendingRecord;
    XenoActorTableSecond *currentActorRecord;
    XenoActorSlotLocal *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 flags3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
    s32 unk_415C;
} XevDescFifth;

#define gXevDescFifth (*(XevDescFifth *)x3_gXevDesc)

u8 *x3_xevResourceAt(XenoActorTableSecond *table, u32 index);
void x3_xenoActorLightLoadPrimaryFrame(u8 *entry, s32 unk_3F20);
void x3_xenoActorLightLoadElement(u32 index, u8 *entry, u8 *field, s32 unk_3F20);
void x3_xglLightPrepare(u8 *light);
s32 x3_pxyModelRenderStateLoadLight(u8 *light);
void x3_xenoActorLightFlagsClear(void);
s32 x3_xenoActorLightFlagIsSet(void);
u8 *x3_xenoActorLightTableGet(void);

/* Clears the light flags, prepares the light table and loads every light of the current actor record (up to 0x21 per
 * record); returns the table's render-state load result. */
s32 x3_xenoActorEventSetupLights(void) {
    u8 *lightRecord;
    u32 i;
    s32 lightIndex;

    x3_xenoActorLightFlagsClear();
    gXevDescFifth.flags3F50 &= ~1;
    x3_xglLightPrepare(x3_xenoActorLightTableGet());
    for (i = 0; i < gXevDescFifth.currentActorRecord->unk_20; i++) {
        lightRecord = x3_xevResourceAt(gXevDescFifth.currentActorRecord, i);
        if (lightRecord == 0) {
            x3_assertFailed("pLight", "XenoActorEvent.euc.c", 1124);
        }
        x3_xenoActorLightLoadPrimaryFrame(lightRecord, gXevDescFifth.unk_3F20);
        for (lightIndex = 0; lightIndex < *(u32 *)(lightRecord + 0x90) && lightIndex < 0x21; lightIndex++) {
            x3_xenoActorLightLoadElement(lightIndex, lightRecord, lightRecord + ((u32 *)(lightRecord + 0x94))[lightIndex],
                                      gXevDescFifth.unk_3F20);
        }
    }
    if (x3_xenoActorLightFlagIsSet() != 0) {
        gXevDescFifth.flags3F50 |= 1;
    }
    return x3_pxyModelRenderStateLoadLight(x3_xenoActorLightTableGet());
}

typedef struct XenoActorSlotEntryView {
    u8 unmodeled_00[0x90];
    s32 flags;
    u8 unmodeled_94[0x68];
    s32 unk_FC;
    u8 unmodeled_100[0x40C];
    s32 activeFlag;
    u8 unmodeled_510[0x130];
    s32 unk_640;
    s32 unk_644;
} XenoActorSlotEntryView;

typedef struct XevDescSixth {
    u8 unk_0000[0x1800];
    s32 unk_1800;
    u8 unk_1804[0xC];
    u8 unk_1810[0x40];
    u8 cachedFilePath[0x80];
    void *unk_18D0;
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntryView *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    s32 unk_3F24;
    u8 *unk_3F28;
    u8 *unk_3F2C;
    s32 unk_3F30;
    s32 unk_3F34;
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 unk_3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescSixth;

#define gXevDescSixth (*(XevDescSixth *)x3_gXevDesc)

/* Clears the slot flags and fields (unk_FC, unk_640, unk_644, flags bits) of every slot entry of the block. */
void x3_xenoActorSlotEntriesReset(void) {
    u32 i;
    XenoActorSlotEntryView *slotEntry;
    s32 flags;

    i = 0;
    if (gXevDescSixth.entryCount != 0) {
        do {
            slotEntry = gXevDescSixth.entries[i];
            i++;
            flags = slotEntry->flags;
            slotEntry->unk_FC = 0;
            flags = flags | 4;
            slotEntry->unk_640 = 0;
            flags = flags & ~8;
            slotEntry->unk_644 = 0;
            flags = flags & ~0x10;
            flags = flags & ~0x80000;
            flags = flags & ~0x100000;
            flags = flags & ~0x10000;
            flags = flags & ~1;
            slotEntry->flags = flags;
        } while (i < gXevDescSixth.entryCount);
    }
}

typedef struct XevDescSeventh {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTableView *currentActorRecord;
    XenoActorSlot *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescSeventh;

#define gXevDescSeventh (*(XevDescSeventh *)x3_gXevDesc)

u8 *x3_xenoActorCountedEntryAt96(XenoActorTableView *table, s32 unk_3F20, u32 index);

/* For each actor record whose slot index is valid: loads the 9 slot values, rebuilds the slot's matrices, sets its
 * flags and, when present, loads the 15-float extra block into unk_94. */
void x3_xenoActorEventUpdateSlots(void) {
    float slotValues[9];
    float slotExtraValues[15];
    float slotUnk94;
    u8 *recordCursor;
    XenoActorSlot *slot;
    u8 *actorSlotRecord;
    u32 i;
    u32 flags;

    for (i = 0; i < gXevDescSeventh.currentActorRecord->unk_38; i++) {
        actorSlotRecord = x3_xenoActorCountedEntryAt96(gXevDescSeventh.currentActorRecord, gXevDescSeventh.unk_3F20, i);
        if (actorSlotRecord != 0) {
            if (*(u32 *)(actorSlotRecord + 0xC) < gXevDescSeventh.slotCount) {
                slot = gXevDescSeventh.slots[*(u32 *)(actorSlotRecord + 0xC)];
                recordCursor = actorSlotRecord + 0x60;
                x3_tiMotionReadAnimatedValues(slotValues, &recordCursor, gXevDescSeventh.unk_3F20, 9);
                flags = slot->flags;
                slot->unk_20 = slotValues[0];
                flags &= ~4;
                slot->flags = flags;
                slot->unk_24 = slotValues[1];
                slot->unk_28 = slotValues[2];
                slot->unk_50 = slotValues[3];
                slot->unk_54 = slotValues[4];
                slot->unk_58 = slotValues[5];
                slot->unk_80 = slotValues[6];
                slot->unk_84 = slotValues[7];
                slot->unk_88.f = slotValues[8];
                /* kept: XenoActorSlot is the partial view of the actor that the XenoActor helpers take */
                x3_xenoActorMatrixTableStore((XenoActor *)slot, *(u32 *)(actorSlotRecord + 0xC));
                /* kept: the actor slot record is also the XenoPlacement header (count, dataOffset) */
                x3_xenoActorSubPackApplyPlacements((XenoActor *)slot, (XenoPlacement *)actorSlotRecord,
                                                gXevDescSeventh.unk_3F20);
                slot->flags |= 0x18;
                slot->flags &= ~0x1000;
                slot->flags &= ~0x10000;
                slot->entry644 = actorSlotRecord;
                if (*(s32 *)(actorSlotRecord + 0x1C) != 0) {
                    recordCursor = actorSlotRecord + *(s32 *)(actorSlotRecord + 0x20);
                    x3_tiMotionReadAnimatedValues(slotExtraValues, &recordCursor, gXevDescSeventh.unk_3F20, 15);
                    slotUnk94 = slotExtraValues[0];
                    slot->unk_94 = slotUnk94;
                    if (slotUnk94 < 0.999f) {
                        slot->flags |= 0x10000;
                    }
                    if (0.99999f < slotExtraValues[1]) {
                        slot->flags |= 0x1000;
                    }
                }
            }
        }
    }
}

typedef struct XenoActorTableThird {
    u8 unk_00[0x4];
    u32 unk_04;
    u32 unk_08;
    s32 dataSize;
    s32 unk_10;
    s32 unk_14;
    s32 entryCount;
    u8 unk_1C[0x34];
    u32 actorCount;
} XenoActorTableThird;

typedef struct XenoActorEntryOther {
    u8 unk_00[0x14];
    s32 actorPayloadSize;
    u8 unk_18[0x8];
    u32 slotIndex;
} XenoActorEntryOther;

typedef struct XenoActorSlotOther {
    u8 unk_000[0x90];
    s32 flags;
    u8 unk_094[0x5AC];
    XenoActorEntryOther *entry640;
    u8 unk_644[0x4];
    s32 slotKey648;
} XenoActorSlotOther;

typedef struct XevDescEighth {
    u8 unk_0000[0x1800];
    XenoActorTableThird *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x80];
    XenoActorTableThird *pendingRecord;
    XenoActorTableThird *currentActorRecord;
    XenoActorSlotOther *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 flags3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
    s32 unk_415C;
} XevDescEighth;

#define gXevDescEighth (*(XevDescEighth *)x3_gXevDesc)

XenoActorEntryOther *x3_xenoActorCountedEntryAt128(XenoActorTableThird *table, s32 value, u32 index);

/* Links every actor-table entry with a valid slot index to its slot: slot->entry640 and slotKey648 are set and the slot
 * flags get bits 0x18. */
void x3_xenoActorEventLinkSlots(void) {
    u32 i;
    XenoActorEntryOther *actorTableEntry;
    XenoActorSlotOther *slot;
    s32 flags;
    s32 slotKey;

    for (i = 0; i < gXevDescEighth.currentActorRecord->entryCount; i++) {
        if (gXevDescEighth.currentActorRecord == 0) {
            x3_assertFailed("sXevDesc.pCluster", "XenoActorEvent.euc.c", 1266);
        }
        actorTableEntry = x3_xenoActorCountedEntryAt128(gXevDescEighth.currentActorRecord, gXevDescEighth.unk_3F20, i);
        if (actorTableEntry != 0) {
            if (actorTableEntry->slotIndex < gXevDescEighth.slotCount) {
                slot = gXevDescEighth.slots[actorTableEntry->slotIndex];
                flags = slot->flags;
                slot->entry640 = actorTableEntry;
                flags &= ~4;
                slot->flags = flags;
                flags |= 0x18;
                slotKey = gXevDescEighth.unk_3F20;
                slot->flags = flags;
                slot->slotKey648 = slotKey;
            }
        }
    }
}

typedef struct XenoActorSlotSecond {
    u8 unk_000[0x640];
    s32 slotField640;
} XenoActorSlotSecond;

typedef struct XevDescNinth {
    u8 unk_0000[0x1800];
    XenoActorTableAlt *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x84];
    XenoActorTableAlt *currentActorRecord;
    XenoActorSlotSecond *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    u8 unk_3F08[0x4];
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    u8 unk_3F1C[0x4];
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescNinth;

#define gXevDescNinth (*(XevDescNinth *)x3_gXevDesc)

void x3_xenoActorEventResetEffects(void);
void x3_XenoActorSetSolverPasses(XenoActorSlotSecond *slot, s32 mode);

/* Cut handler: for each cut frame of the value list equal to matchValue (the global frame), resets the event effects,
 * then sends command 30 to every slot with slotField640 set. */
void x3_xevHandleCut(void) {
    s32 i;
    s32 j;

    for (i = 0; i < gXevDescNinth.countList->count; i++) {
        if (gXevDescNinth.valueList[i] == gXevDescNinth.matchValue) {
            x3_xenoActorEventResetEffects();
            for (j = 0; j < gXevDescNinth.slotCount; j++) {
                if (gXevDescNinth.slots[j]->slotField640 != 0) {
                    x3_XenoActorSetSolverPasses(gXevDescNinth.slots[j], 30);
                }
            }
        }
    }
}

typedef struct XevDescTenth {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntry *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    s32 unk_3F24;
    u8 unk_3F28[0x8];
    s32 unk_3F30;
    s32 unk_3F34;
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 unk_3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescTenth;

#define gXevDescTenth (*(XevDescTenth *)x3_gXevDesc)

/* Advances the two frame counters (unk_3F20, unk_3F24; both jump by 6 when flag 4 is set) unless mode is 1; every 30
 * ticks latches unk_3F30 into unk_3F34. */
void x3_xenoActorEventAdvanceFrame(s32 mode) {
    s32 savedCounter;
    s32 savedTick;

    if (mode != 1) {
        savedCounter = gXevDescTenth.unk_3F20;
        savedTick = gXevDescTenth.unk_3F24;
        gXevDescTenth.unk_3F24 = savedTick + 1;
        gXevDescTenth.unk_3F20 = savedCounter + 1;
        if ((gXevDescTenth.unk_3F50 & 4) != 0) {
            gXevDescTenth.unk_3F20 = savedCounter + 6;
            gXevDescTenth.unk_3F24 = savedTick + 6;
        }
    }
    if ((u32)gXevDescTenth.unk_3F24 % 30 == 0) {
        gXevDescTenth.unk_3F34 = gXevDescTenth.unk_3F30;
        gXevDescTenth.unk_3F30 = 0;
    }
}

typedef struct XenoActorTableFourth {
    u8 unk_00[0x4];
    u32 unk_04;
    u32 unk_08;
    s32 dataSize;
    s32 unk_10;
    s32 unk_14;
    s32 entryCount;
    u8 unk_1C[0x34];
    u32 actorCount;
} XenoActorTableFourth;

typedef struct XenoActorEntrySecond {
    u8 unk_00[0x14];
    s32 actorPayloadSize;
    u8 unk_18[0x8];
    u32 slotIndex;
} XenoActorEntrySecond;

typedef struct XenoActorSlotThird {
    u8 unk_000[0x90];
    s32 flags;
    u8 unk_094[0x5AC];
    XenoActorEntrySecond *entry640;
    u8 unk_644[0x4];
    s32 slotKey648;
} XenoActorSlotThird;

typedef struct XevDescEleventh {
    u8 unk_0000[0x1800];
    XenoActorTableFourth *ringEntry[4];
    u8 pathBuffer[0x40];
    u8 cachedFilePath[0x80];
    XenoActorTableFourth *pendingRecord;
    XenoActorTableFourth *currentActorRecord;
    XenoActorSlotThird *slots[0x98A];
    s32 readIndex;
    s32 entryIndex;
    s32 unk_3F08;
    u32 slotCount;
    u8 unk_3F10[0x8];
    s32 readOffset;
    s32 unk_3F1C;
    s32 unk_3F20;
    s32 matchValue;
    XenoActorCount *countList;
    s32 *valueList;
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 flags3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescEleventh;

#define gXevDescEleventh (*(XevDescEleventh *)x3_gXevDesc)

s32 x3_xglCdGetServicePending(void);
void x3_xglCdServiceSlotRead(void);

/* When the current record's span is used up, moves the ring to its next entry, waits for the reads in flight and
 * updates matchValue; sets flag 2 once matchValue passes the pending record. */
void x3_xenoActorEventAdvanceRing(void) {
    XenoActorTableFourth *currentRecord;
    XenoActorTableFourth *pendingRecord;
    XenoActorTableFourth *nextRecord;
    u32 recordSpan;
    s32 consumedInRecord;
    u32 nextEntryIndex;
    s32 nextMatchValue;

    currentRecord = gXevDescEleventh.currentActorRecord;
    consumedInRecord = gXevDescEleventh.unk_3F20;
    recordSpan = currentRecord->unk_08 - currentRecord->unk_04;
    if (recordSpan < (u32)consumedInRecord) {
        gXevDescEleventh.unk_3F1C++;
        nextMatchValue =
            gXevDescEleventh.matchValue + (currentRecord->unk_08 - currentRecord->unk_04 - consumedInRecord) + 1;
        nextEntryIndex = gXevDescEleventh.entryIndex + 1;
        gXevDescEleventh.unk_3F20 = 0;
        gXevDescEleventh.entryIndex = nextEntryIndex;
        gXevDescEleventh.matchValue = nextMatchValue;
        if (nextEntryIndex >= 4) {
            gXevDescEleventh.entryIndex = 0;
        }
        if (x3_xglCdGetServicePending() != 0) {
            if (gXevDescEleventh.entryIndex == gXevDescEleventh.readIndex) {
                do {
                } while (x3_xglCdServiceIfPending() != 0);
                if (gXevDescEleventh.unk_3F08 != 0) {
                    x3_xglCdServiceSlotRead();
                    do {
                    } while (x3_xglCdServiceIfPending() != 0);
                }
            }
        }
        pendingRecord = gXevDescEleventh.pendingRecord;
        nextRecord = gXevDescEleventh.ringEntry[gXevDescEleventh.entryIndex];
        gXevDescEleventh.currentActorRecord = nextRecord;
        if (!((u32)gXevDescEleventh.matchValue < (u32)(pendingRecord->unk_10 - pendingRecord->dataSize - 1))) {
            gXevDescEleventh.flags3F50 |= 2;
        }
    }
}

typedef struct XevDescTwelfth {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    u8 unk_18D8[0x2648];
    s32 unk_3F20;
    s32 unk_3F24;
    u8 unk_3F28[0x8];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x10];
    s32 modeWord;
    s32 frameStatus;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescTwelfth;

#define gXevDescTwelfth (*(XevDescTwelfth *)x3_gXevDesc)

s32 x3_soundSlotPositionFrames(s32 soundSlotNumber);
s32 x3_soundSlotStatus(s32 soundSlotNumber);

/* Per-step audio sync and frame advance: compares the position of sound slot 1 with the frame counter unk_3F24 and sets
 * frame status bit 0x40 (audio ahead) or 0x80 (audio more than 2 frames behind, which holds the frame); otherwise
 * advances the frame counters and the ring and sets frame status bit 0x100. */
void x3_xenoActorEventAudioSyncStep(s32 eventContext) {
    s32 mayProceed;
    s32 soundSlotValue;
    s32 frameStatusBits;
    s32 slotDrift;

    mayProceed = 1;
    soundSlotValue = x3_soundSlotPositionFrames(1);
    frameStatusBits = gXevDescTwelfth.frameStatus;
    if ((frameStatusBits & 4) != 0) {
        gXevDescTwelfth.modeWord &= ~4;
    }
    gXevDescTwelfth.frameStatus = frameStatusBits & ~0xC0;
    if ((gXevDescTwelfth.modeWord & 4) != 0) {
        if (x3_soundSlotStatus(1) != 5) {
            slotDrift = soundSlotValue - gXevDescTwelfth.unk_3F24;
            if (slotDrift != 0) {
                if (slotDrift > 0) {
                    if (slotDrift < 5) {
                        gXevDescTwelfth.frameStatus |= 0x40;
                    } else {
                        gXevDescTwelfth.frameStatus |= 0x40;
                    }
                } else if (slotDrift < 0) {
                    if (slotDrift < -2) {
                        gXevDescTwelfth.frameStatus |= 0x80;
                        mayProceed = 0;
                    }
                }
            }
        }
    }
    if (mayProceed != 0) {
        x3_xenoActorEventAdvanceFrame(eventContext);
        ((void (*)(s32 eventContext))x3_xenoActorEventAdvanceRing)(eventContext);
        gXevDescTwelfth.frameStatus |= 0x100;
    }
}

typedef struct XevDescThirteenth {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    u8 unk_18D8[0x2634];
    s32 unk_3F0C;
    u8 unk_3F10[0x10];
    s32 unk_3F20;
    s32 globalFrame;
    u8 unk_3F28[0x8];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x10];
    s32 modeWord;
    s32 frameStatus;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescThirteenth;

#define gXevDescThirteenth (*(XevDescThirteenth *)x3_gXevDesc)

void x3_xglStudioMove(void);
void x3_pxySetTranslucentFirstAll(void);
void x3_pxyEnableFlag8(void);
void x3_xglCdPollRead(void);
void x3_xenoActorEventSpawnEffects(s32 mode);
void x3_xenoActorEventEmptyHookB(void);

/* Per-frame update: when unk_3F0C is set, runs the camera, light, slot, entry, sync and CD steps in order, then runs
 * the audio sync; finally sets the texture and enable flags from the frame status bits. */
void x3_xenoActorEventFrameUpdate(s32 eventContext) {
    struct XglCamera *camera;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    if (gXevDescThirteenth.unk_3F0C == 0) {
        return;
    }
    gXevDescThirteenth.frameStatus = 0;
    ((void (*)(struct XglCamera *camera, s32 eventContext))x3_xenoActorEventApplyCamera)(camera, eventContext);
    ((void (*)(struct XglCamera *camera, s32 eventContext))x3_xevApplyRenderGlobals)(camera, eventContext);
    x3_xglStudioMove();
    ((void (*)(s32 eventContext))x3_xenoActorEventSetupLights)(eventContext);
    x3_xenoActorSlotEntriesReset();
    ((void (*)(s32 eventContext))x3_xenoActorEventUpdateSlots)(eventContext);
    ((void (*)(s32 eventContext))x3_xenoActorEventLinkSlots)(eventContext);
    x3_xevApplyWind();
    x3_xevApplyCollision();
    ((void (*)(s32 eventContext))x3_xevHandleCut)(eventContext);
    x3_xenoActorEventSpawnEffects(eventContext);
    x3_xenoActorEventSetSyncMode();
    x3_xevApplyScreenFilters(eventContext);
    x3_xglCdServiceSlotRead();
    x3_xglCdPollRead();
    x3_xenoActorEventEmptyHookB();
    x3_xenoActorEventAudioSyncStep(eventContext);
    if ((gXevDescThirteenth.frameStatus & 8) != 0) {
        x3_pxySetTranslucentFirstAll();
    }
    if ((gXevDescThirteenth.frameStatus & 0x10) == 0) {
        x3_pxyEnableFlag8();
    }
}

typedef struct XevDescFourteenth {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntry *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescFourteenth;

#define gXevDescFourteenth (*(XevDescFourteenth *)x3_gXevDesc)

/* Counts the slot entries whose activeFlag is set. */
s32 x3_xenoActorEventCountActive(void) {
    XevDescFourteenth *eventDesc = &gXevDescFourteenth;
    XenoActorSlotEntry **entryList;
    XenoActorSlotEntry *slotEntry;
    u32 i;
    s32 activeCount;

    i = 0;
    activeCount = 0;
    if (eventDesc->entryCount != 0) {
        entryList = eventDesc->entries;
        do {
            slotEntry = entryList[i];
            i++;
            if (slotEntry->activeFlag != 0) {
                activeCount++;
            }
        } while (i < eventDesc->entryCount);
    }
    return activeCount;
}

typedef struct XevDescFifteenth {
    u8 unk_0000[0x1850];
    u8 cachedFilePath[0x84];
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntry *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    u8 unk_3F24[0xC];
    s32 unk_3F30;
    u8 unk_3F34[0x4];
    s32 unk_3F38;
    u8 unk_3F3C[0x21C];
    s32 cachedFileSize;
} XevDescFifteenth;

#define gXevDescFifteenth (*(XevDescFifteenth *)x3_gXevDesc)

/* Counts the slot entries whose activeFlag is clear. */
s32 x3_xenoActorEventCountInactive(void) {
    XevDescFifteenth *eventDesc = &gXevDescFifteenth;
    XenoActorSlotEntry **entryList;
    XenoActorSlotEntry *slotEntry;
    u32 i;
    s32 activeCount;

    i = 0;
    activeCount = 0;
    if (eventDesc->entryCount != 0) {
        entryList = eventDesc->entries;
        do {
            slotEntry = entryList[i];
            i++;
            if (slotEntry->activeFlag == 0) {
                activeCount++;
            }
        } while (i < eventDesc->entryCount);
    }
    return activeCount;
}

extern s32 x3_gXenoActorStatus210[];

/* Returns the first word of the table gXenoActorStatus210: the effect capacity shown as "EFF used / capacity" by the
 * event viewer HUD. */
s32 x3_xenoActorEventGetEffectCapacity(void) {
    return x3_gXenoActorStatus210[0];
}

extern XenoActorRecord *x3_gXenoCurrentActorRecord[];

/* Returns unk_38 of the current actor record, 0 when no record is set. */
s32 x3_xenoActorEventGetCurrentField38(void) {
    if (!(x3_gXenoCurrentActorRecord[0] != 0)) {
        return 0;
    }
    return x3_gXenoCurrentActorRecord[0]->unk_38;
}

/* Returns unk_18 of the current actor record, 0 when no record is set. */
s32 x3_xenoActorEventGetCurrentField18(void) {
    if (!(x3_gXenoCurrentActorRecord[0] != 0)) {
        return 0;
    }
    return x3_gXenoCurrentActorRecord[0]->unk_18;
}

/* Returns unk_30 of the current actor record, 0 when no record is set. */
s32 x3_xenoActorEventGetCurrentField30(void) {
    if (!(x3_gXenoCurrentActorRecord[0] != 0)) {
        return 0;
    }
    return x3_gXenoCurrentActorRecord[0]->unk_30;
}

typedef struct XenoActorSlotEntryAlt {
    u8 unmodeled_00[0x90];
    s32 flags;
    u8 unmodeled_94[0x68];
    s32 unk_FC;
    u8 unmodeled_100[0x40C];
    s32 activeFlag;
    u8 unmodeled_510[0x130];
    s32 unk_640;
    s32 unk_644;
} XenoActorSlotEntryAlt;

typedef struct XevDescSixteenth {
    u8 unk_0000[0x1800];
    s32 unk_1800;
    u8 unk_1804[0xC];
    u8 unk_1810[0x40];
    u8 cachedFilePath[0x80];
    void *unk_18D0;
    XenoActorTable *currentActorRecord;
    XenoActorSlotEntryAlt *entries[0x98D];
    s32 entryCount;
    u8 unmodeled_3F10[0x10];
    s32 unk_3F20;
    s32 unk_3F24;
    u8 *unk_3F28;
    u8 *unk_3F2C;
    s32 unk_3F30;
    s32 unk_3F34;
    s32 unk_3F38;
    u8 unk_3F3C[0x14];
    s32 unk_3F50;
    u8 unk_3F54[0x204];
    s32 cachedFileSize;
} XevDescSixteenth;

#define gXevDescSixteenth (*(XevDescSixteenth *)x3_gXevDesc)

/* Returns the current cut number: 1 + the index of the cut interval (boundary table unk_3F2C) that holds the global
 * frame unk_3F24; -1 when the table is empty. */
s32 x3_xevCurrentCut(void) {
    s32 i;
    u32 *boundaryTable;
    u32 position;

    if (gXevDescSixteenth.entryCount == 0 || gXevDescSixteenth.unk_3F28 == 0) {
        return -1;
    }
    for (i = 0; i < *(s32 *)gXevDescSixteenth.unk_3F28 - 1; i++) {
        boundaryTable = (u32 *)gXevDescSixteenth.unk_3F2C;
        position = gXevDescSixteenth.unk_3F24;
        if (position >= boundaryTable[i] && position < boundaryTable[i + 1]) {
            return i + 1;
        }
    }
    return i + 1;
}

extern s32 x3_gXevFrameStatus[];
extern u8 gRenderStateBlockTail[];

/* Four-blank pacing test: returns 0 when frame status bit 0x80 (audio behind) is set, otherwise whether the render
 * state byte gRenderStateBlockTail[0] (+0x84) is non-zero. */
s32 x3_xevHalfRateMode(void) {
    if (!(!(x3_gXevFrameStatus[0] & 0x80))) {
        return 0;
    }
    return gRenderStateBlockTail[0] != 0;
}

extern s32 x3_gXenoActorStatus224[];

/* Returns the global frame of the event: the first word of gXenoActorStatus224 (+0x3F24 of the descriptor). */
s32 x3_xevGetGlobalFrame(void) {
    return x3_gXenoActorStatus224[0];
}

/* Returns rangeEnd - rangeBegin of the current actor range, 0 when no range is set. */
s32 x3_xenoActorEventGetCurrentRangeLength(void) {
    if (!(x3_gXenoCurrentActorRange[0] != 0)) {
        return 0;
    }
    return x3_gXenoCurrentActorRange[0]->rangeEnd - x3_gXenoCurrentActorRange[0]->rangeBegin;
}

/* Increments the two extra-update counters unk_3F30 and unk_3F38 of the event descriptor by one each. */
void x3_xenoActorEventAdvanceCounters(void) {
    XevDesc *eventDesc = &gEventDesc;
    s32 advancedCounter30;
    s32 advancedCounter38;

    advancedCounter30 = eventDesc->unk_3F30 + 1;
    advancedCounter38 = eventDesc->unk_3F38 + 1;
    eventDesc->unk_3F38 = advancedCounter38;
    eventDesc->unk_3F30 = advancedCounter30;
}

extern s32 x3_gXenoActorStatus234[];

/* Returns the descriptor counter word gXenoActorStatus234 (the DISP counter of the debug HUD). */
s32 x3_xevGetDisplayCounter(void) {
    return x3_gXenoActorStatus234[0];
}

extern s32 x3_gXenoActorStatus238[];

/* Returns the word gXenoActorStatus238 (no caller reads it). */
s32 x3_xenoActorEventGetStatus238(void) {
    return x3_gXenoActorStatus238[0];
}

extern s32 x3_gXenoActorEventStatusWord[];

/* Returns the word gXenoActorEventStatusWord, a size in bytes that the event viewer HUD shows in megabytes (one of the
 * three terms of its MEM line). */
s32 x3_xenoActorEventGetMemorySizeA(void) {
    return x3_gXenoActorEventStatusWord[0];
}

extern s32 x3_gXenoActorStatus240[];

/* Returns the word gXenoActorStatus240, a size in bytes that the event viewer HUD shows in megabytes (second term of
 * its MEM line). */
s32 x3_xenoActorEventGetMemorySizeB(void) {
    return x3_gXenoActorStatus240[0];
}

extern s32 x3_gXenoActorStatus244[];

/* Returns the word gXenoActorStatus244, a size in bytes that the event viewer HUD shows in megabytes (third term of its
 * MEM line). */
s32 x3_xenoActorEventGetMemorySizeC(void) {
    return x3_gXenoActorStatus244[0];
}

extern s32 x3_gXenoActorStatus248[];

/* Returns the word gXenoActorStatus248, the memory size in bytes that the event viewer HUD shows in megabytes in game
 * mode. */
s32 x3_xenoActorEventGetGameModeMemorySize(void) {
    return x3_gXenoActorStatus248[0];
}

extern s32 x3_gXevMode[];

/* Returns bit 0x1 of the event mode word gXevMode (game mode; non-zero when set). */
s32 x3_xevModeIsGame(void) {
    return x3_gXevMode[0] & 1;
}

/* Returns bit 0x20 of the event mode word gXevMode (loose files; non-zero when set). */
s32 x3_xevModeLooseFiles(void) {
    return x3_gXevMode[0] & 0x20;
}

/* Empty hook (no body). */
void x3_xenoActorEventEmptyHookA(void) {}

/* Returns bit 0x1 of the frame status word gXevFrameStatus (non-zero when set). */
s32 x3_xevFrameStatusLowBitSet(void) {
    return x3_gXevFrameStatus[0] & 1;
}

/* Returns the current actor record data address plus 0xB0, 0 when no record is set. */
s32 x3_xenoActorEventGetCurrentDataBase(void) {
    if (!(x3_gXenoCurrentActorRecord[0] != 0)) {
        return 0;
    }
    return x3_gXenoCurrentActorRecord[0]->actorDataAddress + 0xB0;
}

/* Empty hook (no body). */
void x3_xenoActorEventEmptyHookB(void) {}


/* Classifies an event id string: 1 for "ee200_000", 2 for "ee200_001", 0 otherwise. */
s32 x3_xenoActorEventClassifyId(s32 id) {
    if (strcmp(id, "ee200_000") == 0) {
        return 1;
    }
    return (strcmp(id, "ee200_001") != 0) ? 0 : 2;
}

void x3_sefReleaseOwnerEffects(s32 ownerKey);
extern u8 x3_gXenoActorEffectRecords[];

/* Releases the owner effects and the pools, then clears 64 records of 64 bytes, 144 bytes apart, at
 * gXenoActorEffectRecords + 0x48. */
void x3_xenoActorEventResetEffects(void) {
    s32 i;
    u8 *clearCursor;
    u8 *effectRecordBase;

    x3_sefReleaseOwnerEffects(-1);
    x3_slotReleaseAllPools();
    effectRecordBase = x3_gXenoActorEffectRecords;
    clearCursor = effectRecordBase + 0x48;
    for (i = 0; i < 64; i++) {
        memset(clearCursor, 0, 64);
        clearCursor += 144;
    }
}

/* Only resets the event effects (xenoActorEventResetEffects); there is no event step in it. */
void x3_xevResetEffectsOnReset(void) {
    x3_xenoActorEventResetEffects();
}

const char x3_gAssertPRgName[8] = "pRg";

unsigned char x3_gXevDesc[6160] = {0};
unsigned char x3_gXenoActorBufferA[64] = {0};
unsigned char x3_gXenoActorBufferB[64] = {0};
unsigned char x3_gXenoActorBufferC[64] = {0};
XenoActorRange *x3_gXenoCurrentActorRange[] = {0};
XenoActorRecord *x3_gXenoCurrentActorRecord[139] = {0};
unsigned char x3_gXenoActorEffectRecords[9224] = {0};
s32 x3_xglCdPendingReadStage[2] = {0};
s32 x3_gXenoActorStatus210[5] = {0};
s32 x3_gXenoActorStatus224[4] = {0};
s32 x3_gXenoActorStatus234[] = {0};
s32 x3_gXenoActorStatus238[] = {0};
s32 x3_gXenoActorEventStatusWord[] = {0};
s32 x3_gXenoActorStatus240[] = {0};
s32 x3_gXenoActorStatus244[] = {0};
s32 x3_gXenoActorStatus248[] = {0};
s32 x3_gXevMode[] = {0};
s32 x3_gXevFrameStatus[] = {0};
/* One matrix table pointer per resource source; only the first 128 entries are cleared and used. */
XenoMatrix *x3_gXenoActorMatrixTable[130] = {0};
s32 x3_gXenoActorEventStatusTable[9] = {0};
