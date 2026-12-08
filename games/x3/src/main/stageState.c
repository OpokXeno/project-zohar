#include "common.h"
#include "main/xc_decode.h"
#include "main/stageState.h"
#include "main/xglCdReadQueue.h"
#include "main/runtime.h"

#include "quadword.h"
#include "shared.h"
#include "main/undulate.h"
#include "main/gameLoop.h"
#include "main/poolBlock.h"
#include "x3_memory.h"
#include "main/m_math.h"
#include "main/xeno_actor_motion.h"
#include "main/xenoActor.h"
#include "main/xenoActorLight.h"
#include "main/xgl_light.h"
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

#define SLOT_COUNT JUMP_POINT_COUNT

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

extern u8 x3_gGameIdFileBuffer[];
void x3_stateBlockCdReadDone(void *request);
void x3_sceneListClear(SceneResourceList *effectLists);

/* Reads the CD record for `id` (tries variant 0x1020000, then 0x1030000) and stores it as the loaded id of the state
 * block. */
int x3_gameIdFileLoad(s16 id, s32 isPositive) {
    struct {
        char path[0x64];
        char name[0x1c];
    } names;
    CdFileRequest request;
    if (id == 0) {
        gGameStateBlock.pendingValue = 0;
        return 1;
    }
    if (id == gGameStateBlock.pendingValue) {
        return 1;
    }
    x3_xglCdFileRequestClear(&request);
    request.channel = 2;
    request.path = names.path;
    request.fileBuffer = x3_gGameIdFileBuffer;
    request.callback = x3_stateBlockCdReadDone;
    /* The place number, negative when the map of the place is not to be read after the list. */
    request.callbackParam = isPositive ? id : -id;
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

/* The size of the buffer of the place's resource list. */
#define GAME_ID_FILE_BUFFER_SIZE 2048
s32 x3_sceneListParse(SceneResourceList *effectLists, s32 key, char *text);

/* Completion callback of gameIdFileLoad: the request's parameter carries the id and, by its sign, whether slot 0 is
 * loaded afterwards. The original read the low halfword of the parameter as the magnitude. Before the list is parsed,
 * its last word becomes 0x240000, stored as the bytes 0, 0, '$', 0 in the console's byte order, which ends a list that
 * fills the buffer. */
void x3_stateBlockCdReadDone(void *request) {
    CdFileRequest *fileRequest = request;
    s32 isPositive;
    s16 recordId;
    u16 idMagnitude;
    s32 listEnd = 0x240000;
    SceneResourceList *effectLists;

    isPositive = fileRequest->callbackParam >= 0;
    idMagnitude = (u16)fileRequest->callbackParam;
    recordId = isPositive ? idMagnitude : -idMagnitude;
    effectLists = &gGameStateBlock.pendingRecord;
    if (recordId != gGameStateBlock.pendingValue) {
        x3_sceneListClear(effectLists);
        return;
    }
    memcpy(x3_gGameIdFileBuffer + GAME_ID_FILE_BUFFER_SIZE - sizeof(listEnd), &listEnd, sizeof(listEnd));
    x3_sceneListClear(effectLists);
    x3_sceneListParse(effectLists, recordId, (char *)x3_gGameIdFileBuffer);
    if (isPositive) {
        x3_sceneSlotLoadRequest(effectLists->mapKey, 0, 0);
    }
}

/* Copies the pending value and the pending record of the state block to their committed copies. */
void x3_stateBlockCommit(void) {
    gGameStateBlock.committedValue = gGameStateBlock.pendingValue;
    bcopy(&gGameStateBlock.pendingRecord, &gGameStateBlock.committedRecord, sizeof(SceneResourceList));
}

void x3_xcBlockClear(void *clearedBlock);
void x3_slotLoadDone(void *request);

/* Requests the load of record `key` into `slot` (key 0 clears the slot); 1 when the slot already holds it or the load
 * is queued. */
s32 x3_sceneSlotLoadRequest(s32 key, s32 slot, s32 channel) {
    XcLoadCommand loadRequest;
    void *poolBlock;

    if (key == 0) {
        gGameStateBlock.slotIds[slot] = 0;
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
    loadRequest.buffer = poolBlock;
    loadRequest.completionCallback = x3_slotLoadDone;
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


/* Load-completion callback: when the slot still holds the requested id it tags the pool block and marks the slot
 * loaded. */
void x3_slotLoadDone(void *request) {
    CdFileRequest *fileRequest = request;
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


/* Unpacks the map of slot 0 (the XC block in the bank 0xCF010000) into the bank 0xCF080000, which it allocates at the
 * unpacked size when it is missing. The request was an array of eight words on the stack: it is the decoder's request
 * type now, with the same members (the size word that the original left unset is cleared). */
s32 x3_slotZeroLoadDecode(void) {
    XcStream request;
    s32 slotZeroEntry;
    void *archiveBlock;
    s32 isLoaded;

    memset(&request, 0, sizeof(request));
    slotZeroEntry = gGameStateBlock.slotIds[0];
    request.sourceAddress = x3_poolBlockFindByTag(0, 1, 0xCF010000, -1);
    if (request.sourceAddress == 0) {
        return 0;
    }
    if (slotZeroEntry == 0) {
        return 0;
    }
    request.destinationAddress = x3_poolBlockFindByTag(0, 1, 0xCF080000, -1);
    if (request.destinationAddress == 0) {
        archiveBlock = x3_poolBlockAlloc(((XcBlockEnvelope *)request.sourceAddress)->copyLength);
        request.destinationAddress = archiveBlock;
        if (archiveBlock == 0) {
            return 0;
        }
        x3_poolBlockTagWordSet(archiveBlock, 1, 0xCF080000);
    }
    request.unk_0C = x3_poolLiveBlockPayloadSize(request.destinationAddress);
    isLoaded = x3_xcBlockDecode(&request);
    return isLoaded != 0;
}

void x3_jumpPointsClear(void);
void x3_floorLightSlotsReset(void);

/* Stores the vector (1, 1, 1, 1): the original took the w lane of the vector unit's constant register into every
 * lane. */
static inline void SetOne(Vector4 *destination) {
    destination->x = 1.0f;
    destination->y = 1.0f;
    destination->z = 1.0f;
    destination->w = 1.0f;
}

/* Stores (0, 0, 0, 1), the vector unit's constant register of the original. */
static inline void ZeroOut4(Vector4 *destination) {
    destination->x = 0.0f;
    destination->y = 0.0f;
    destination->z = 0.0f;
    destination->w = 1.0f;
}

void x3_pxyModelRenderStateLoadLight(const void *lightSet);
void x3_xglCullingMapLoad(void *mapRecord);
void x3_XenoActorSetFadeDistanceScale(f32);
XenoActor *x3_XenoActorAlloc(void);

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
    XenoActor *model;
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
    x3_xglLightPrepare((struct XglLightSet *)state->light);
    x3_pxyModelRenderStateLoadLight(state->light);
    x3_floorLightSlotsReset();
    _Static_assert(sizeof(x3_gFootEffectDefaults) == sizeof(state->footEffects), "the foot effect table");
    bcopy(x3_gFootEffectDefaults, state->footEffects, sizeof(state->footEffects));
    state->sceneData = archiveEntryGet(archive, 0);
    state->extraData = archiveEntryGet(archive, 1);
    state->collisionData = archiveEntryGet(archive, 2);
    state->shadowStrength = 0.2f;
    x3_xglCullingMapLoad(state->sceneData);
    x3_XenoActorSetFadeDistanceScale(1.0f);
    x3_mapCollisionInit(state->collisionData);
    markerBlock = x3_mapRecordGroupFind(0x300, -1);
    /* The marker table is entry 0 of group 0x300: a count and the rows after a header of 0x10 bytes. The group finder
     * gives the address of such an entry in the file (its relocation byte is 1), so only the count at its start is
     * read through the entry type. */
    state->markerTable = markerBlock;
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
    memset(model->visibility, 0, sizeof(model->visibility));
    memset(state->stageModel->subVisibility, 0, sizeof(state->stageModel->subVisibility));
    /* The scene data and the extra data are the actor's first two resources (model and texture). */
    state->stageModel->rsrc[XAct_Rsrc_TEX] = state->extraData;
    state->stageModel->rsrc[XAct_Rsrc_MDL] = state->sceneData;
    x3_XenoActorRebuildBuffers(state->stageModel);
    memset(state->partFlags, 0, sizeof(state->partFlags));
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

    ZeroOut4(&outPosition->vector);
    if (id == -1) {
        return 0.0f;
    }
    state = &gGameStateBlock;
    if (state->markerTable == 0) {
        return 0.0f;
    }
    marker = state->markerEntries;
    for (markerIndex = 0; markerIndex < state->markerTable->recordCount; markerIndex++, marker++) {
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

#define gJumpPoints (gGameStateBlock.jumpPoints)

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
s32 x3_jumpPointAdd(s16 id, s16 destinationPlace, s16 destinationEntry, const Vector4 *offset) {
    JumpPoint *point;
    s32 pointIndex;

    point = gJumpPoints;
    for (pointIndex = 0; pointIndex < SLOT_COUNT; pointIndex++, point++) {
        if (point->id < 0) {
            point->id = id;
            if (offset != 0) {
                point->x = offset->x;
                point->y = offset->y;
                point->z = offset->z;
                point->w = offset->w;
            } else {
                DoublewordVector4 markerPosition;

                /* The original let markerPositionGet write the first 16 bytes of the point. */
                point->w = x3_markerPositionGet(&markerPosition, id);
                point->x = markerPosition.vector.x;
                point->y = markerPosition.vector.y;
                point->z = markerPosition.vector.z;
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

float x3_MMathCalcDist(const Vector4 *from, const Vector4 *to);

/* Nearest jump point to `pos` within 14 units of the scale of the place; points whose place equals the key of map slot
 * 0 get a 3-unit bonus. */
JumpPoint *x3_jumpPointNearest(const Vector4 *pos) {
    JumpPoint *point;
    JumpPoint *nearestPoint;
    GameStateBlock *stateBlock;
    f32 bestDistance;
    f32 distance;
    s32 checkedCount;

    bestDistance = GAME_LOOP_BLOCK->scale16C * 14.0f;
    nearestPoint = 0;
    checkedCount = 0;
    point = gJumpPoints;
    if (point->id >= 0) {
        /* The original reached the state block from the table by its offset. */
        stateBlock = &gGameStateBlock;
        do {
            distance = x3_MMathCalcDist(pos, (const Vector4 *)point);
            if (point->destinationPlace == stateBlock->slotIds[0]) {
                distance = distance - GAME_LOOP_BLOCK->scale16C * 3.0f;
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

    state = x3_stateBlockGet();
    if ((u32)partIndex > 0x100) {
        return 0;
    }
    state->partFlags[partIndex] &= 0xfe;
    /* The original reached partAlpha of the actor by its offset 0x350. */
    partAlpha = (s8 *)&state->stageModel->partAlpha[partIndex];
    *partAlpha = (weight > 0.99f) ? -1 : (s32)(weight * 255.0f);
    return 1;
}

#define gEffectWordTable (gGameStateBlock.footEffects)

#define WORD_TABLE_COUNT FOOT_EFFECT_COUNT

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

/* Initialises the pool over upper memory, 0x1200000 bytes from 0x00E00000 (poolInit). */
void x3_memoryRangeInitDefault(void) {
    x3_poolInit(x3_memUpperAt(X3_UPPER_POOL), X3_MEM_UPPER_SIZE);
}

void *x3_poolBlockAcquireByTag(s32 blockSize, s32 poolTag);

/* Returns the pool block already tagged `poolTag` (poolBlockFindByTag), or else allocates a block of `blockSize`
 * (poolBlockAlloc) and tags it with `poolTag`. */
void *x3_poolBlockAcquireByTag(s32 blockSize, s32 poolTag) {
    void *block;
    void *foundBlock;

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

void x3_setCurrentStudio(int studio);
XglCamera *x3_xglStudioGetCamera2(int camera_index);
void x3_xglCameraInit(void *camera);
void x3_xglCameraMove(void *camera);
void x3_xglCameraSetPadPort(void *camera, int port);

/* Initialises studio 0's main camera on pad port 0 and activates it. */
void x3_studioMainCameraSetup(void) {
    XglCamera *camera;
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
    /* The original wrote these by offset (+0xA0, +0xD0 to +0xD8): the pitch and the position of the travel view. The
     * two zero words were stored as integers, the same bits as 0.0. */
    camera->active = isActive;
    camera->travel.rotation.x = cameraOffsetA0;
    camera->travel.position.y = cameraScale;
    camera->travel.position.z = 0.0f;
    camera->travel.position.x = 0.0f;
}

/* Sets position->y from UnduCheck and leaves the hit record, the previous record and the triangle kind of the
 * collision object unchanged (the original saved the words at +0x00, +0x04 and +0x24). */
void x3_collisionSetPositionY(Vector4 *position, Vector4 *probe, MapCollisionObject *collisionContext) {
    MapRecord *savedFirst;
    MapRecord *savedSecond;
    s32 savedMode;
    savedFirst = collisionContext->record;
    savedSecond = collisionContext->previousRecord;
    savedMode = collisionContext->kind;
    position->y = x3_UnduCheck(position, probe, collisionContext);
    collisionContext->record = savedFirst;
    collisionContext->previousRecord = savedSecond;
    collisionContext->kind = savedMode;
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

f32 x3_MMathCalcRotNear(f32 a, f32 b);

/* Absolute angle between the actor's facing (rotation.y) and the direction from its position to point. The original
 * declared only the actor and left the point in the second argument register for MMathCalcDir: the callers
 * (treasureBoxHandlers.c, doorSpawner.c, playerController.c) pass it, so the port names it. */
f32 x3_actorFacingError(XenoActor *actor, const Vector4 *point) {
    f32 direction;
    f32 angleDelta;

    direction = x3_MMathCalcDir(&actor->position, point);
    angleDelta = x3_MMathCalcRotNear(actor->rotation.y, direction);
    return __builtin_fabsf(angleDelta);
}

GameStateBlock x3_gGameStateBlockStorage;
unsigned char x3_gGameIdFileBufferPrefix[32];
unsigned char x3_gGameIdFileBuffer[GAME_ID_FILE_BUFFER_SIZE];
