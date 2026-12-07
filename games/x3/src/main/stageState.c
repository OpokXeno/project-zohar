#include "common.h"
#include "main/xc_decode.h"
#include "main/stageState.h"
#include "main/xglCdReadQueue.h"
#include "main/runtime.h"

#include "quadword.h"
#include "shared.h"
#include "main/undulate.h"
typedef unsigned char u8;

typedef int s32;

typedef short s16;

typedef unsigned short u16;

typedef unsigned int u32;

typedef float f32;

/* One archive entry table row: offset from the archive start and size (size 0 = entry absent). */
typedef struct ArchiveEntryRef {
    s32 offset;
    s32 size;
} ArchiveEntryRef;

typedef struct ArchiveHeader {
    ArchiveEntryRef entries[4];
} ArchiveHeader;

/* Header of the stage marker table: the entry count is its first u16, the VecEntry rows start after 0x10 bytes. */
typedef struct MarkerTableHeader {
    u16 count;
    u8 unmodeled_02[0xE];
} MarkerTableHeader;

/* One jump point (an exit of the place) of gJumpPoints: position (w = the direction markerPositionGet returns), id (-1
 * = free), the place it leads to and the entry number in that place. */
typedef struct JumpPoint {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
    s16 id;
    s16 destinationPlace;
    s16 destinationEntry;
    u8 unmodeled_16[0xA];
} JumpPoint;

#define SLOT_COUNT 16

extern GameStateBlock x3_gGameStateBlockStorage;

#define gGameStateBlock x3_gGameStateBlockStorage

const unsigned int x3_gFootEffectDefaults[100] = {
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0,          0,          0,          0x101F4029, 0x101F4029, 0x101F4029, 0x101F402C,
    0x101F402C, 0x101F402C, 0x101F402F, 0x101F402F, 0x101F402F, 0x101F4032, 0x101F4032, 0x101F4032, 0x101F4035,
    0x101F4035, 0x101F4035, 0x101F4038, 0x101F4038, 0x101F4038, 0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0x101F4047,
    0x101F4047, 0x101F4047, 0x101F404A, 0x101F404A, 0x101F404A, 0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0,          0,          0,          0,          0,          0,          0,
    0};


/* Zeroes the whole game state block. */
void x3_stateBlockClear(void) {
    memset(&gGameStateBlock, 0, sizeof(GameStateBlock));
}

/* Stores newHeadValue in the headValue field of the state block. */
void x3_stateBlockSetHead(s32 newHeadValue) {
    gGameStateBlock.headValue = newHeadValue;
}

/* The game state block (gGameStateBlock). */
GameStateBlock *x3_stateBlockGet(void) {
    return &gGameStateBlock;
}

typedef struct CdReadRequest {
    s32 mode;
    char *path;
    void *dest;
    void (*onDone)();
    s32 signedId;
    u8 reserved[0x6c];
} CdReadRequest;

/* kept: gGameStatePendingValueWord is the pendingValue word of the state block under a second label; the field access
 * form gives NOTSTRICT. */
extern struct {
    s16 loadedId;
    u8 unmodeled_02[0x40];
} gGameStatePendingValueWord;
extern u8 x3_gGameIdFileBuffer[];
void x3_stateBlockCdReadDone();
void x3_xglCdFileRequestClear();
void x3_sceneListClear();
s32 x3_xglCdReadRecordPrepare();

/* Reads the CD record for `id` (tries variant 0x1020000, then 0x1030000) and stores it as the loaded id of the state
 * block. */
int x3_gameIdFileLoad(s16 id, s32 isPositive) {
    struct {
        char path[0x64];
        char name[0x1c];
    } names;
    CdReadRequest request;
    if (id == 0) {
        gGameStatePendingValueWord.loadedId = 0;
        return 1;
    }
    if (id == gGameStateBlock.pendingValue) {
        return 1;
    }
    x3_xglCdFileRequestClear(&request);
    request.mode = 2;
    request.path = names.path;
    request.dest = x3_gGameIdFileBuffer;
    request.onDone = x3_stateBlockCdReadDone;
    request.signedId = isPositive ? id : -id;
    sprintf(names.name, "%04d", id);
    x3_xcKeyBuildNamedPath(names.path, 0x1020000, names.name);
    if (x3_xglCdReadRecordPrepare(&request) != 0) {
        gGameStateBlock.pendingValue = id;
        return 1;
    }
    sprintf(names.name, "%04d", id);
    x3_xcKeyBuildNamedPath(names.path, 0x1030000, names.name);
    if (x3_xglCdReadRecordPrepare(&request) != 0) {
        gGameStateBlock.pendingValue = id;
        return 1;
    }
    gGameStateBlock.pendingValue = 0;
    x3_sceneListClear(&gGameStateBlock.pendingRecord);
    return 0;
}

/* The state block that holds a pending record. */
#define STATE_OF_PENDING_RECORD(record) ((GameStateBlock *)((record) - 8))
extern u8 gGameStatePendingRecordLists[];
extern u8 gCdRecordBufferTail[];
/* The file buffer gameIdFileLoad loads into (gGameIdFileBuffer), reached from gCdRecordBufferTail: that symbol is the
 * relocation base. */
#define gLoadedRecordFile (gCdRecordBufferTail - 0x7FC)
s32 x3_sceneListParse(u8 *list, s16 value, u8 *out);
s32 x3_sceneSlotLoadRequest(s32 key, s32 slotIndex, s32 channel);

typedef struct CdDoneRecord {
    u8 unmodeled_00[0x10];
    union {
        s32 signedId;
        u16 idMagnitude;
    } id;
} CdDoneRecord;

/* Completion callback of gameIdFileLoad: the record's signed word at +0x10 carries the id and, by its sign, whether
 * slotIndex 0 is loaded afterwards. */
void x3_stateBlockCdReadDone(CdDoneRecord *doneRecord) {
    s32 isPositive;
    s16 recordId;
    u8 *effectLists;

    isPositive = doneRecord->id.signedId >= 0;
    recordId = isPositive ? doneRecord->id.idMagnitude : -doneRecord->id.idMagnitude;
    effectLists = gGameStatePendingRecordLists;
    if (recordId != STATE_OF_PENDING_RECORD(effectLists)->pendingValue) {
        x3_sceneListClear(effectLists);
        return;
    }
    *(s32 *)gCdRecordBufferTail = 0x240000;
    x3_sceneListClear(effectLists);
    x3_sceneListParse(effectLists, recordId, gLoadedRecordFile);
    if (isPositive) {
        x3_sceneSlotLoadRequest(((s32 *)effectLists)[2], 0, 0);
    }
}

/* Copies the pending value and the pending record of the state block to their committed copies. */
void x3_stateBlockCommit(void) {
    gGameStateBlock.committedValue = gGameStateBlock.pendingValue;
    bcopy(&gGameStateBlock.pendingRecord, &gGameStateBlock.committedRecord, sizeof(SceneResourceList));
}

extern s32 gSlotLoadTokens[];
void x3_xcBlockClear(void *clearedBlock);
void x3_slotLoadDone(CdFileRequest *fileRequest);
s32 x3_poolBlockFindByTag(s32 a, s32 b, s32 c, s32 d);

/* Requests the load of record `key` into `slot` (key 0 clears the slot); 1 when the slot already holds it or the load
 * is queued. */
s32 x3_sceneSlotLoadRequest(s32 key, s32 slot, s32 channel) {
    XcLoadCommand loadRequest;
    s32 poolBlock;

    if (key == 0) {
        gSlotLoadTokens[slot] = 0;
        return 1;
    }
    if (gGameStateBlock.slotIds[slot] == key) {
        return 1;
    }
    poolBlock = x3_poolBlockFindByTag(0, 1, 0xCF010000 + slot, -1);
    if (poolBlock == 0) {
        return 0;
    }
    x3_xcBlockClear(&loadRequest);
    loadRequest.channel = channel;
    loadRequest.key = key;
    loadRequest.buffer = (void *)poolBlock;
    loadRequest.completionCallback = (void (*)(void *))x3_slotLoadDone;
    loadRequest.callbackParam = slot;
    loadRequest.flags = 1;
    if (x3_xcLoadFile(&loadRequest) == 0) {
        gGameStateBlock.slotIds[slot] = 0;
        return 0;
    }
    gGameStateBlock.slotIds[slot] = key;
    gGameStateBlock.slotFlags[slot] = 0;
    return 1;
}

void x3_poolBlockTagWordSet(s32 block, s32 zero, s32 value);

/* Load-completion callback: when the slot still holds the requested id it tags the pool block and marks the slot
 * loaded. */
void x3_slotLoadDone(CdFileRequest *fileRequest) {
    s32 slotIndex = fileRequest->callbackParam;
    s32 slotId = gGameStateBlock.slotIds[slotIndex];

    if (slotId == fileRequest->requestKey) {
        x3_poolBlockTagWordSet(fileRequest->ownerBuffer, 0, slotId);
        gGameStateBlock.slotFlags[slotIndex] = 1;
    }
}

/* Id loaded in `slot`: -1 when the slot is empty, its id when its loaded flag is set, 0 while it still loads. */
s32 x3_slotLoadedId(s32 slotIndex) {
    s32 slotId = gGameStateBlock.slotIds[slotIndex];
    if (slotId == 0) {
        return -1;
    }
    if (gGameStateBlock.slotFlags[slotIndex] != 0) {
        return slotId;
    }
    return 0;
}

/* Empties `slot`: clears its id and its loaded flag. */
void x3_sceneSlotIdsClear(s32 slotIndex) {
    gGameStateBlock.slotIds[slotIndex] = gGameStateBlock.slotFlags[slotIndex] = 0;
}

void x3_jumpPointsClear();
void x3_floorLightSlotsReset();
void x3_mapCollisionInit(void *collisionData);

/* Clears the stage pointers and record counts of the state block, the jump points and the floor light slots, then
 * re-initialises collision from the cleared collision data. */
void x3_stateBlockReset(void) {
    GameStateBlock *gameStateBlock;

    gameStateBlock = x3_stateBlockGet();
    gameStateBlock->stageModel = 0;
    gameStateBlock->sceneData = 0;
    gameStateBlock->extraData = 0;
    gameStateBlock->collisionData = 0;
    gameStateBlock->markerTable = 0;
    gameStateBlock->markerEntries = 0;
    gameStateBlock->sceneRecordCount = 0;
    gameStateBlock->subSceneRecordCount = 0;
    x3_jumpPointsClear();
    x3_floorLightSlotsReset();
    x3_mapCollisionInit(gameStateBlock->collisionData);
}

s32 x3_poolBlockAlloc(s32 a);
s32 x3_poolLiveBlockPayloadSize(s32 a);
s32 x3_xcBlockDecode(s32 *a);

/* Allocates the pool blocks for the slot-0 load (0xCF010000 and 0xCF080000) and passes them to xcBlockDecode. */
s32 x3_slotZeroLoadDecode(void) {
    s32 poolBlocks[8];
    s32 slotZeroEntry;
    s32 archiveBlock;
    s32 isLoaded;

    slotZeroEntry = gSlotLoadTokens[0];
    poolBlocks[0] = x3_poolBlockFindByTag(0, 1, 0xCF010000, -1);
    if (poolBlocks[0] == 0) {
        return 0;
    }
    if (slotZeroEntry == 0) {
        return 0;
    }
    poolBlocks[2] = x3_poolBlockFindByTag(0, 1, 0xCF080000, -1);
    if (poolBlocks[2] == 0) {
        archiveBlock = x3_poolBlockAlloc(((s32 *)poolBlocks[0])[1]);
        poolBlocks[2] = archiveBlock;
        if (archiveBlock == 0) {
            return 0;
        }
        x3_poolBlockTagWordSet(archiveBlock, 1, 0xCF080000);
    }
    poolBlocks[3] = x3_poolLiveBlockPayloadSize(poolBlocks[2]);
    isLoaded = x3_xcBlockDecode(poolBlocks);
    return isLoaded != 0;
}

void x3_jumpPointsClear(void);
void x3_floorLightSlotsReset(void);

/* Stores the vector (1, 1, 1, 1) at destination: vmaxw takes the w lane of vf0 (1) into every lane, then sqc2 stores
 * vf1. */
static inline void SetOne(Vector4 *destination) {
    __asm__ __volatile__("vmaxw.xyzw $vf1, $vf0, $vf0w\n sqc2 $vf1, 0(%0)" : : "r"(destination) : "memory");
}

/* Stores VU0 register vf0 (0, 0, 0, 1) to destination with sqc2. */
static inline void ZeroOut4(Vector4 *destination) {
    __asm__ __volatile__("sqc2 $vf0, 0(%4)"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination));
}

void x3_xenoActorLightResetBlocks();
void x3_xglLightPrepare();
void x3_pxyModelRenderStateLoadLight();
void x3_xglCullingMapLoad();
void x3_XenoActorSetFadeDistanceScale(f32);
StageModel *x3_XenoActorAlloc();
void x3_XenoActorRebuildBuffers();
void x3_XenoActorSetPartFlags();
void x3_XenoActorSetPartWeights();

/* Address of archive entry `entryIndex` (archive start + its offset), or 0 when the entry size is 0 (absent). */
static inline void *archiveEntryGet(ArchiveHeader *archive, s32 entryIndex) {
    return archive->entries[entryIndex].size ? (u8 *)archive + archive->entries[entryIndex].offset : 0;
}

/* Stage setup: loads the 0xCF080000 archive, sets the camera/light state of the state block, resolves the scene,
 * marker and collision data and creates the stage model. Returns 0 when the archive or the model is missing. */
int x3_stageSetup() {
    s32 i;
    ArchiveHeader *archive;
    MapRecordGroup *markerBlock;
    StageModel *model;
    GameStateBlock *state = &gGameStateBlock;
    archive = (ArchiveHeader *)x3_poolBlockFindByTag(0, 1, 0xCF080000, -1);
    if (!archive) {
        return 0;
    }
    state->currentSlot = state->slotIds[0];
    x3_jumpPointsClear();
    state->gravity = -0.0210752692f;
    state->gravityParam = 0.5f;
    state->unitRange = 3.0f;
    state->unitHeightBand = 10000.0f;
    SetOne(&state->vector850);
    x3_xenoActorLightResetBlocks();
    x3_xglLightPrepare(state->light);
    x3_pxyModelRenderStateLoadLight(state->light);
    x3_floorLightSlotsReset();
    bcopy(x3_gFootEffectDefaults, state->footEffects, 0x190);
    state->sceneData = archiveEntryGet(archive, 0);
    state->extraData = archiveEntryGet(archive, 1);
    state->collisionData = archiveEntryGet(archive, 2);
    state->shadowStrength = 0.2f;
    x3_xglCullingMapLoad(state->sceneData);
    x3_XenoActorSetFadeDistanceScale(1.0f);
    x3_mapCollisionInit(state->collisionData);
    markerBlock = x3_mapRecordGroupFind(0x300, -1);
    /* kept: markerTable is the byte view of the marker table (u8 *) */
    state->markerTable = (u8 *)markerBlock;
    state->markerEntries = 0;
    if (markerBlock) {
        state->markerEntries = (VecEntry *)((u8 *)markerBlock + sizeof(MarkerTableHeader));
    }
    state->sceneRecordCount = 0;
    state->sceneRecords = 0;
    if (state->sceneData) {
        state->sceneRecordCount = state->sceneData->recordCount;
        state->sceneRecords = (u8 *)state->sceneData + state->sceneData->recordTableOffset;
    }
    state->subSceneRecordCount = 0;
    state->subSceneRecords = 0;
    if (state->sceneData) {
        state->subSceneData = (SceneData *)((u8 *)state->sceneData + state->sceneData->subSceneOffset);
        state->subSceneRecordCount = state->subSceneData->recordCount;
        state->subSceneRecords = (u8 *)state->subSceneData + state->subSceneData->recordTableOffset;
    }
    model = x3_XenoActorAlloc();
    state->stageModel = model;
    if (!model) {
        return 0;
    }
    model->drawFlags |= 0x40000000;
    ZeroOut4(&model->position);
    ZeroOut4(&model->rotation);
    SetOne(&model->scale);
    memset(model->visibility, 0, 0x20);
    memset(state->stageModel->subVisibility, 0, 0x20);
    /* kept: the extraData field stays s32; a void * field changes the emitted order of stageSetup */
    state->stageModel->extraData = (s32)state->extraData;
    state->stageModel->sceneData = state->sceneData;
    x3_XenoActorRebuildBuffers(state->stageModel, state->extraData);
    memset(state->partFlags, 0, 0x100);
    x3_XenoActorSetPartFlags(state->stageModel, state->partFlags);
    for (i = 0; i < 256; i++) {
        state->partWeights[i] = 1.0f;
    }
    x3_XenoActorSetPartWeights(state->stageModel, state->partWeights);
    return 1;
}

/* Looks up marker `id` in the stage's marker table: writes its position to *dst (zero vector when absent) and returns
 * its value; an id that is not in the table falls back to the first entry. */
f32 x3_markerPositionGet(DoublewordVector4 *outPosition, s16 id) {
    GameStateBlock *state;
    VecEntry *marker;
    s32 markerIndex;
    f32 markerValue;

    __asm__ __volatile__("sqc2 $vf0, 0(%0)" : : "r"(outPosition) : "memory");
    if (id == -1) {
        return 0.0f;
    }
    state = &gGameStateBlock;
    if (state->markerTable == 0) {
        return 0.0f;
    }
    marker = state->markerEntries;
    for (markerIndex = 0; markerIndex < *(u16 *)state->markerTable; markerIndex++, marker++) {
        if (marker->id == id) {
            outPosition->vector.x = marker->x;
            outPosition->vector.y = marker->y;
            outPosition->vector.z = marker->z;
            markerValue = marker->value;
            return markerValue;
        }
    }
    marker = gGameStateBlock.markerEntries;
    outPosition->vector.x = marker->x;
    outPosition->vector.y = marker->y;
    outPosition->vector.z = marker->z;
    markerValue = marker->value;
    return markerValue;
}

extern JumpPoint gJumpPoints[];

/* Zeroes the 16 jump points of gJumpPoints and marks each one free (id -1). */
void x3_jumpPointsClear(void) {
    s32 i;
    JumpPoint *slotCursor;

    slotCursor = gJumpPoints;
    memset(gJumpPoints, 0, SLOT_COUNT * sizeof(JumpPoint));
    for (i = 0; i < SLOT_COUNT; i++) {
        slotCursor->id = -1;
        slotCursor++;
    }
}

/* Adds or updates jump point `id` (native jumpPos): a new point takes the first free entry, copying the offset or the
 * marker position from markerPositionGet; an existing one gets the new place and entry. 0 when the table is full. */
s32 x3_jumpPointAdd(s16 id, s16 destinationPlace, s16 destinationEntry, void *offset) {
    JumpPoint *point;
    s32 pointIndex;

    point = gJumpPoints;
    for (pointIndex = 0; pointIndex < SLOT_COUNT; pointIndex++, point++) {
        if (point->id < 0) {
            point->id = id;
            if (offset != 0) {
                QuadwordCopyT0(point, offset);
            } else {
                point->w = x3_markerPositionGet((DoublewordVector4 *)point, id);
            }
            point->destinationPlace = destinationPlace;
            point->destinationEntry = destinationEntry;
            return 1;
        }
        if (point->id == id) {
            point->destinationPlace = destinationPlace;
            point->destinationEntry = destinationEntry;
            return 1;
        }
    }
    return 0;
}

/* Finds the jump point with `id`: the scan stops at the first free point or after SLOT_COUNT entries; NULL when absent.
 */
JumpPoint *x3_jumpPointFind(s16 id) {
    JumpPoint *point;
    s32 pointIndex;

    point = gJumpPoints;
    pointIndex = 0;
    if (point->id >= 0) {
        while (1) {
            if (point->id == id) {
                return point;
            }
            pointIndex++;
            if (pointIndex >= SLOT_COUNT) {
                break;
            }
            point++;
            if ((u16)point->id >= 0x8000) {
                break;
            }
        }
    }
    return 0;
}

extern f32 x3_gGameLoopRuntimeStorage[];
float x3_MMathCalcDist();

/* Nearest jump point to `pos` within 14 units of the runtime scale; points whose place equals the key of map slot 0 get
 * a 3-unit bonus. */
JumpPoint *x3_jumpPointNearest(void *pos) {
    JumpPoint *point;
    JumpPoint *nearestPoint;
    GameStateBlock *stateBlock;
    f32 bestDistance;
    f32 distance;
    s32 checkedCount;

    bestDistance = x3_gGameLoopRuntimeStorage[364 / 4] * 14.0f;
    nearestPoint = 0;
    checkedCount = 0;
    point = gJumpPoints;
    if (point->id >= 0) {
        stateBlock = (GameStateBlock *)((u8 *)point - 1584);
        do {
            distance = x3_MMathCalcDist(pos, point);
            if (point->destinationPlace == stateBlock->slotIds[0]) {
                distance = distance - x3_gGameLoopRuntimeStorage[364 / 4] * 3.0f;
            }
            if (distance <= bestDistance) {
                bestDistance = distance;
                nearestPoint = point;
            }
            checkedCount++;
            point++;
        } while (checkedCount < 16 && point->id >= 0);
    }
    return nearestPoint;
}

void x3_mapFloorLightSelect(s32 value);

/* Resets the floor light mesh id and frees all 16 floor light ratio slots (key -1). */
void x3_floorLightSlotsReset(void) {
    GameStateBlock *state;
    s32 *slotKey;
    s32 freeKey;
    s32 i;

    state = &gGameStateBlock;
    state->floorLightId = -1;
    x3_mapFloorLightSelect(-1);
    slotKey = &state->floorLightRatios[0].key;
    freeKey = -1;
    i = 15;
    do {
        *slotKey = freeKey;
        slotKey += 4;
        i--;
    } while (i >= 0);
}

/* Stores a floor light ratio slot (key, x, y, z) in the first slot with the same key or the first free one (key -1); 0
 * when all 16 are taken. */
int x3_floorLightRatioStore(PointSlot *point) {
    s32 i;
    PointSlot *slot;
    GameStateBlock *state;
    state = &gGameStateBlock;
    for (i = 0; i < 16; i++) {
        slot = &state->floorLightRatios[i];
        if (slot->key == point->key) {
            slot->x = point->x;
            slot->y = point->y;
            slot->z = point->z;
            return 1;
        }
        if (slot->key == -1) {
            slot->key = point->key;
            slot->x = point->x;
            slot->y = point->y;
            slot->z = point->z;
            return 1;
        }
    }
    return 0;
}

/* Finds the floor light ratio slot with `key`; the scan stops at the first free slot (key -1). */
PointSlot *x3_floorLightRatioFind(s32 key) {
    GameStateBlock *state;
    PointSlot *slot;
    s32 slotIndex;

    state = &gGameStateBlock;
    slot = state->floorLightRatios;
    slotIndex = 0;
    if (slot->key != -1) {
        while (1) {
            if (slot->key == key) {
                return slot;
            }
            slotIndex++;
            if (slotIndex >= SLOT_COUNT) {
                break;
            }
            slot++;
            if (slot->key == -1) {
                break;
            }
        }
    }
    return 0;
}

typedef signed char s8;

/* Sets the alpha of part `partIndex` of the map model: clears bit 0 of its part flag and stores `weight` (0..1, 0.99
 * and above = opaque) as its alpha byte. */
int x3_stagePartAlphaSet(s32 partIndex, f32 weight) {
    GameStateBlock *state;
    s8 *partAlpha;
    s32 alphaOffset;

    state = x3_stateBlockGet();
    if ((u32)partIndex > 0x100) {
        return 0;
    }
    state->partFlags[partIndex] &= 0xfe;
    alphaOffset = partIndex + 0x350;
    partAlpha = (s8 *)((u8 *)state->stageModel + alphaOffset);
    *partAlpha = (weight > 0.99f) ? -1 : (s32)(weight * 255.0f);
    return 1;
}

extern s32 gEffectWordTable[];

#define WORD_TABLE_COUNT 0x64

/* Returns word `wordIndex` of the word table gEffectWordTable, or 0 when the index is WORD_TABLE_COUNT or more. */
s32 x3_wordTableGet(u32 wordIndex) {
    if (!(wordIndex < WORD_TABLE_COUNT)) {
        return 0;
    }
    return gEffectWordTable[wordIndex];
}

/* Stores wordValue at word `wordIndex` of the word table gEffectWordTable; returns 1, or 0 when the index is out of
 * range. */
s32 x3_wordTableSet(u32 wordIndex, s32 wordValue) {
    if (!(wordIndex < WORD_TABLE_COUNT)) {
        return 0;
    }
    gEffectWordTable[wordIndex] = wordValue;
    return 1;
}

void x3_poolInit(s32 begin, s32 end);

/* Initialises the pool over the default memory range 0x00E00000 to 0x01200000 (poolInit). */
void x3_memoryRangeInitDefault(void) {
    x3_poolInit(0xE00000, 0x01200000);
}

s32 x3_poolBlockAcquireByTag(s32 blockSize, s32 poolTag);

/* Returns the pool block already tagged `poolTag` (poolBlockFindByTag), or else allocates a block of `blockSize`
 * (poolBlockAlloc) and tags it with `poolTag`. */
s32 x3_poolBlockAcquireByTag(s32 blockSize, s32 poolTag) {
    s32 block;
    s32 foundBlock;

    foundBlock = x3_poolBlockFindByTag(0, 1, poolTag, -1);
    if (foundBlock != 0) {
        return foundBlock;
    }
    block = x3_poolBlockAlloc(blockSize);
    if (block == 0) {
        return 0;
    }
    x3_poolBlockTagWordSet(block, 1, poolTag);
    return block;
}

/* Reserves the pool blocks (poolBlockAcquireByTag) of each memory bank selected in the mask; nothing is tested beyond
 * the allocation, and the result is 1 when every reservation succeeds. */
s32 x3_memoryBanksReserve(s32 memoryBankMask) {
    s32 errors;

    errors = 0;
    if (memoryBankMask & 1) {
        errors = x3_poolBlockAcquireByTag(0x100000, 0xCF800000) == 0;
        if (x3_poolBlockAcquireByTag(0x39800, 0xCF801000) == 0) {
            errors++;
        }
    }
    if (memoryBankMask & 2) {
        if (x3_poolBlockAcquireByTag(0x200000, 0xCF010000) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x120080, 0xCF010001) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x70880, 0xCF010100) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x70880, 0xCF010101) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x70880, 0xCF010102) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x70880, 0xCF010100) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010200) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010201) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010210) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010211) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010220) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x10080, 0xCF010221) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x4E080, 0xCF010300) == 0) {
            errors++;
        }
    }
    if (memoryBankMask & 4) {
        if (x3_poolBlockAcquireByTag(0xA3880, 0xCF020000) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0xA3880, 0xCF020001) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0xA3880, 0xCF020002) == 0) {
            errors++;
        }
    }
    if (memoryBankMask & 8) {
        if (x3_poolBlockAcquireByTag(0x64080, 0xCF040000) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x64080, 0xCF040001) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x64080, 0xCF040002) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x64080, 0xCF040003) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x85080, 0xCF040100) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x85080, 0xCF040101) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x85080, 0xCF040102) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x85080, 0xCF040103) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x1C080, 0xCF040200) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x1C080, 0xCF040201) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x1C080, 0xCF040202) == 0) {
            errors++;
        }
        if (x3_poolBlockAcquireByTag(0x1C080, 0xCF040203) == 0) {
            errors++;
        }
    }
    return errors == 0;
}

s32 x3_poolReleaseMatching(s32 mode, s32 expected, s32 mask);

/* Releases the pool blocks of each memory bank selected in the mask. */
void x3_memoryBanksReset(s32 memoryBankMask) {
    if (memoryBankMask & 1) {
        x3_poolReleaseMatching(1, 0xCF800000, 0xFFFF0000);
    }
    if (memoryBankMask & 2) {
        x3_poolReleaseMatching(1, 0xCF010000, 0xFFFF0000);
    }
    if (memoryBankMask & 4) {
        x3_poolReleaseMatching(1, 0xCF020000, 0xFFFF0000);
    }
    if (memoryBankMask & 8) {
        x3_poolReleaseMatching(1, 0xCF040000, 0xFFFF0000);
    }
    if (memoryBankMask & 0x10) {
        x3_poolReleaseMatching(1, 0xCF080000, 0xFFFF0000);
    }
    if (memoryBankMask & 0x20) {
        x3_poolReleaseMatching(1, 0xCF100000, 0xFFFF0000);
    }
}

void x3_xglStudioReset(void);
void x3_xglStudioMainCameraInit(void);

/* Resets the studio (xglStudioReset) and initialises its main camera (xglStudioMainCameraInit). */
void x3_studioCameraInit(void) {
    x3_xglStudioReset();
    x3_xglStudioMainCameraInit();
}

/* The head of an XglCamera (include/main/xgl_2.h) as studioMainCameraSetup writes it; the header's field types are not
 * used here. */
typedef struct StudioCameraSetup {
    u32 active;
    u8 unmodeled_04[0x9C];
    f32 unk_A0;
    u8 unmodeled_A4[0x2C];
    s32 unk_D0;
    f32 unk_D4;
    s32 unk_D8;
} StudioCameraSetup;

void x3_setCurrentStudio(int studio);
StudioCameraSetup *x3_xglStudioGetCamera2(int camera_index);
void x3_xglCameraInit(void *camera);
void x3_xglCameraMove(void *camera);
void x3_xglCameraSetPadPort(void *camera, int port);

/* Initialises studio 0's main camera on pad port 0 and activates it. */
void x3_studioMainCameraSetup(void) {
    StudioCameraSetup *camera;
    f32 cameraScale;
    f32 cameraOffsetA0;
    s32 isActive;

    x3_setCurrentStudio(0);
    camera = x3_xglStudioGetCamera2(0);
    x3_xglCameraInit(camera);
    x3_xglCameraMove(camera);
    x3_xglCameraSetPadPort(camera, 0);
    isActive = 1;
    /* kept: the do/while block decides where the constant is materialised */
    do {
        cameraScale = 2.5f;
    } while (0);
    cameraOffsetA0 = -0.104719758f;
    camera->active = isActive;
    camera->unk_A0 = cameraOffsetA0;
    camera->unk_D4 = cameraScale;
    camera->unk_D8 = 0;
    camera->unk_D0 = 0;
}

f32 x3_UnduCheck();

typedef struct CollisionContext {
    s32 first;
    s32 second;
    u8 unmodeled_08[0x1c];
    s32 mode;
} CollisionContext;

/* Sets p->y from UnduCheck and leaves the first, second and mode words of the context unchanged. */
void x3_collisionSetPositionY(Vector4 *position, Vector4 *probe, CollisionContext *collisionContext) {
    s32 savedFirst;
    s32 savedSecond;
    s32 savedMode;
    savedFirst = collisionContext->first;
    savedSecond = collisionContext->second;
    savedMode = collisionContext->mode;
    position->y = x3_UnduCheck(position, probe, collisionContext);
    collisionContext->first = savedFirst;
    collisionContext->second = savedSecond;
    collisionContext->mode = savedMode;
}

s32 x3_roundScaledToInt(f32 firstFactor, f32 secondFactor);

/* Wraps the rounded angle (in angle units scaled by gAngleUnitsToDegrees) into 0..period, period = turns * 360. */
s32 x3_angleWrapTurns(f32 angle, f32 turns) {
    s32 scaled;
    s32 period;
    s32 remainder;

    scaled = x3_roundScaledToInt(angle * 57.2957802f, turns);
    period = turns * 360.0f;
    remainder = scaled % period;
    return ((remainder < 0) * period) + remainder;
}

/* Rounds firstFactor * secondFactor to the nearest integer, halves away from zero. */
s32 x3_roundScaledToInt(f32 firstFactor, f32 secondFactor) {
    f32 product;

    if (firstFactor < 0.0f) {
        product = firstFactor * secondFactor + -0.5f;
    } else {
        product = firstFactor * secondFactor + 0.5f;
    }
    return (s32)product;
}

f32 x3_MMathCalcDir(void *v);
f32 x3_MMathCalcRotNear(f32 a, f32 b);

typedef struct FacingActor {
    u8 unmodeled_00[0x20];
    Vector4 position;
    u8 unmodeled_30[0x20];
    Vector4 rotation;
} FacingActor;

/* Absolute angle between the actor's facing (rotation.y) and the direction of its position vector. The callers
 * (treasureBoxHandlers.c, doorSpawner.c) pass the point as a second argument, which this definition does not declare.
 */
f32 x3_actorFacingError(FacingActor *actor) {
    f32 direction;
    f32 angleDelta;

    direction = x3_MMathCalcDir(&actor->position);
    angleDelta = x3_MMathCalcRotNear(actor->rotation.y, direction);
    return __builtin_fabsf(angleDelta);
}

GameStateBlock x3_gGameStateBlockStorage;
unsigned char x3_gGameIdFileBufferPrefix[32];
unsigned char x3_gGameIdFileBuffer[2048];
