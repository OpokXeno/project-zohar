#include "common.h"
#include "main/characterResourceTable.h"
#include "main/xglCdReadQueue.h"
#include "main/poolBlock.h"
#include "main/xc_decode.h"
#include "main/gameLoopRuntime.h"
#include "main/gameLoop.h"
#include "main/stageState.h"
#include "main/rg_dispmodel.h"
#include "main/equipSkill.h"
#include "main/mcSaveImage.h"
#include "main/soundCue.h"
#include "main/runtime.h"
#include "main/partyRoster.h"
#include "main/control_entry.h"

/* Pool block tags (the 0xCF.. space) that poolBlockLoadKey fills with a file key and poolBlockFindByTag looks up. */
#define RESIDENT_FILE_TAG 0xCF801000 /* block of the resident file whose parts residentFilePartGet returns */
#define RESIDENT_FILE_KEY                                                                                              \
    0x020B0001 /* key of the resident file that residentFileRequest loads into RESIDENT_FILE_TAG */
#define ROSTER_SLOT_ENTRY0_TAG 0xCF010100   /* | slot: the block of the party member's first file */
#define ROSTER_SLOT_SELECT_A_TAG 0xCF010200 /* | slotBase: block of the member's first selectable file */
#define ROSTER_SLOT_SELECT_B_TAG 0xCF010201 /* | slotBase: block of the member's second selectable file */
#define ROSTER_SLOT_ENTRY1_TAG 0xCF020000   /* | slot: block of the member's second file */

typedef int s32;

typedef signed char s8;
extern s32 x3_gSaveBitmapA[];

extern unsigned char x3_gSaveFlagBytes[];

extern s32 x3_gSaveWordTable[];

extern s32 x3_gSaveBitmapB[];

extern s32 x3_gStoryProgress;


/* Object whose position stateSave copies. Its 0x24 field points at a sub-object that also supplies one float. */
typedef struct PositionObject {
    u8 unk_00[0x24];
    struct StateSubobject *subobject; /* 0x24 */
    u8 unk_28[0x40 - 0x28];
    f32 x; /* 0x40 */
    f32 y; /* 0x44 */
    f32 z; /* 0x48 */
} PositionObject;

typedef struct StateSubobject {
    u8 unk_00[0x54];
    f32 w; /* 0x54 */
} StateSubobject;

/* The footstep bank name format "fs_%s_%s" (the name does not concern MPEG), then the profile labels that tu064.c
 * points into this block at +0x10, +0x18, +0x28, +0x38 and +0x40. */
const char x3_gFootstepNameFormatTable[72] = "fs_%s_%s\0\0\0\0\0\0\0\0"
                                          "Camera\0\0"
                                          "ActorDoit\0\0\0\0\0\0\0"
                                          "ActorDisp\0\0\0\0\0\0\0"
                                          "Effect\0\0"
                                          "Talk\0\0\0\0";

/* Resets the save state: the story progress word, both bitmaps, the flag bytes, the word table, the inventory table and
 * the money. */
void x3_clearSaveTables(void) {
    x3_gStoryProgress = 0;
    memset(x3_gSaveBitmapA, 0, 0x80);
    memset(x3_gSaveFlagBytes, 0, 0x20);
    memset(x3_gSaveWordTable, 0, 0x200);
    memset(x3_gSaveBitmapB, 0, 0x80);
    memset(x3_gInventoryTable, 0, 0x6C0);
    x3_gInventoryMoney = 0;
}

/* Returns the story progress word (gStoryProgress), the number that measures how far the story has gone. */
s32 x3_storyProgressGet(void) {
    return x3_gStoryProgress;
}

/* Stores the story progress word and returns it. */
s32 x3_storyProgressSet(s32 storyProgressArg) {
    s32 storedIndex;

    storedIndex = storyProgressArg;
    x3_gStoryProgress = storedIndex;
    return storedIndex;
}

/* Returns whether bit bitIndex of gSaveBitmapA is set. */
s32 x3_bitmapTestBit(s32 bitIndex) {
    unsigned int maskedWord;
    s32 adjusted;

    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    maskedWord = x3_gSaveBitmapA[adjusted >> 5] & (1 << bitIndex);
    return maskedWord != 0;
}

/* Writes the low bit of newBit to bit bitIndex of gSaveBitmapA and returns that bit. */
s32 x3_bitmapSetBit(s32 bitIndex, s32 newBit) {
    s32 *bitmapWord;
    s32 adjusted;
    s32 bitmapWordIndex;
    s32 updatedWord;
    s32 bitInWord;
    s32 bitValue;

    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    bitValue = newBit & 1;
    bitmapWordIndex = adjusted >> 5;
    bitInWord = bitIndex - (bitmapWordIndex << 5);
    bitmapWord = x3_gSaveBitmapA + bitmapWordIndex;
    updatedWord = (*bitmapWord & ~(1 << bitInWord)) | (bitValue << bitInWord);
    *bitmapWord = updatedWord;
    return bitValue;
}

/* Returns the save flag byte selected by flagNumber (the index is masked to 0x1F). */
u8 x3_saveFlagByteGet(s32 flagNumber) {
    return x3_gSaveFlagBytes[flagNumber & 0x1F];
}

/* Stores flagByte in the save flag byte selected by flagNumber (masked to 0x1F) and returns the stored byte. */
s32 x3_saveFlagByteSet(s32 flagNumber, s32 flagByte) {
    x3_gSaveFlagBytes[flagNumber & 0x1F] = flagByte;
    return flagByte & 0xFF;
}

/* Tests one bit of gSaveWordTable. useSecondHalf selects the upper 0x100-byte half. Byte-offset form is required for
 * codegen match. */
s32 x3_saveWordTestBit(s32 bitIndex, s32 useSecondHalf) {
    s32 adjusted;
    s32 byteOffset;
    unsigned int masked;

    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    byteOffset = (adjusted >> 5) * 4 + (useSecondHalf != 0 ? 0x100 : 0);
    masked = *(s32 *)((u8 *)x3_gSaveWordTable + byteOffset) & (1 << bitIndex);
    return masked != 0;
}

/* Sets one bit of gSaveWordTable and returns the stored bit. useSecondHalf selects the upper 0x100-byte half. */
s32 x3_saveWordSetBit(s32 bitIndex, s32 useSecondHalf, s32 newBit) {
    s32 adjusted;
    s32 bitValue;
    s32 byteOffset;
    s32 bitInWord;
    s32 updatedWord;
    s32 *bitmapWord;
    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    bitValue = newBit & 1;
    byteOffset = (adjusted >> 5) * 4 + (useSecondHalf != 0 ? 0x100 : 0);
    bitInWord = bitIndex - ((adjusted >> 5) << 5);
    bitmapWord = (s32 *)((u8 *)x3_gSaveWordTable + byteOffset);
    updatedWord = (*bitmapWord & ~(1 << bitInWord)) | (bitValue << bitInWord);
    *bitmapWord = updatedWord;
    return bitValue;
}

/* Zeroes the upper 0x100-byte half of gSaveWordTable (words 64..127), walking down from the last word. */
void x3_clearSaveWordTable(void) {
    s32 i;
    s32 *cursor;

    cursor = x3_gSaveWordTable;
    cursor += 127;
    for (i = 0; i < 64; i++) {
        *cursor = 0;
        cursor -= 1;
    }
}

/* Returns whether bit bitIndex of gSaveBitmapB is set. */
s32 x3_bitmapSecondTestBit(s32 bitIndex) {
    s32 adjusted;
    s32 zeroValue;

    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    zeroValue = 0;
    return (x3_gSaveBitmapB[adjusted >> 5] & (1 << bitIndex)) != zeroValue;
}

/* Writes the low bit of newBit to bit bitIndex of gSaveBitmapB and returns that bit. */
s32 x3_bitmapSecondSetBit(s32 bitIndex, s32 newBit) {
    s32 *bitmapWord;
    s32 adjusted;
    s32 bitmapWordIndex;
    s32 updatedWord;
    s32 bitInWord;
    s32 bitValue;

    adjusted = bitIndex;
    if (bitIndex < 0) {
        adjusted = bitIndex + 0x1F;
    }
    bitValue = newBit & 1;
    bitmapWordIndex = adjusted >> 5;
    bitInWord = bitIndex - (bitmapWordIndex << 5);
    bitmapWord = x3_gSaveBitmapB + bitmapWordIndex;
    updatedWord = (*bitmapWord & ~(1 << bitInWord)) | (bitValue << bitInWord);
    *bitmapWord = updatedWord;
    return bitValue;
}

/* Returns the money total for INVENTORY_KIND_MONEY, otherwise the stored count of itemId in that category. */
int x3_itemCountGet(int category, int itemId) {
    s32 count;

    if (category == INVENTORY_KIND_MONEY) {
        return x3_gInventoryMoney;
    }
    count = x3_gInventoryTable[itemId + (category * INVENTORY_CATEGORY_CAPACITY)];
    return count;
}

#define INVENTORY_COUNT_MAX 99

/* Stores a clamped item count (0..99); category INVENTORY_KIND_MONEY stores the money (0..99999999). */
int x3_itemCountSet(int category, int itemId, int count) {
    if (count < 0) {
        count = 0;
    }
    if (category == INVENTORY_KIND_MONEY) {
        if (count > INVENTORY_MONEY_MAX) {
            count = INVENTORY_MONEY_MAX;
        }
        x3_gInventoryMoney = count;
        return count;
    }
    if (count > INVENTORY_COUNT_MAX) {
        count = INVENTORY_COUNT_MAX;
    }
    if (x3_gInventoryTable[itemId + category * INVENTORY_CATEGORY_CAPACITY] < count) {
        x3_xglMcAgedEntriesPush(category, itemId);
    }
    x3_gInventoryTable[itemId + category * INVENTORY_CATEGORY_CAPACITY] = count;
    return (s8)count;
}

#define RUNTIME_ROSTER_MAX_ENTRIES 3 /* GameLoopBlock.rosterIds capacity */

/*
 * Accessor for the runtime storage. Each inlined use yields a fresh pointer value, which is what
 * keeps the original's separate base registers and its per-iteration reload of the count.
 */
static inline GameLoopBlock *gameLoopRuntimeStorageGet(void) {
    return GAME_LOOP_BLOCK;
}

/* Caches up to three ids of the current battle roster and finds the slot of the cursor entry. */
void x3_battleRosterCacheRefresh(void) {
    s32 i;
    s32 cursorEntryId;
    GameLoopBlock *storage;

    /* The entry count shares the index variable (one callee-saved register in the original). */
    i = x3_battleCurrentRosterEntryCountGet();
    gameLoopRuntimeStorageGet()->rosterCount = (i <= RUNTIME_ROSTER_MAX_ENTRIES) ? i : RUNTIME_ROSTER_MAX_ENTRIES;
    for (i = 0; i < gameLoopRuntimeStorageGet()->rosterCount; i++) {
        gameLoopRuntimeStorageGet()->rosterIds[i] = x3_battleCurrentRosterEntryIdGet(i);
    }

    cursorEntryId = x3_battleCurrentRosterCursorEntryIdGet();
    storage = GAME_LOOP_BLOCK;
    storage->cursorEntryId = cursorEntryId;
    storage->rosterSlot = 0;
    for (i = 0; i < gameLoopRuntimeStorageGet()->rosterCount; i++) {
        storage = gameLoopRuntimeStorageGet();
        if (storage->rosterIds[i] == storage->cursorEntryId) {
            storage->rosterSlot = i;
            break;
        }
    }
}

/* Rebuilds the queue of resolved block slots in the game-loop runtime block: every non-zero first key of the state
 * block's committed triples is resolved and the results are appended to the queue, counted by queueCount. */
void x3_gameLoopRebuildQueue(void) {
    GameStateBlock *state;
    SceneResourceList *lists;
    s32 i;

    state = x3_stateBlockGet();
    lists = &state->committedRecord;
    {
        /* separate pointer locals for the clear and the append: the original
         * materialises the storage address independently in each place */
        GameLoopBlock *clearTarget = GAME_LOOP_BLOCK;

        clearTarget->queueCount = 0;
    }
    for (i = 0; i < lists->tripleCount; i++) {
        s32 slot = lists->tripleKeysA[i];

        if (slot != 0) {
            s32 entryId = x3_characterIdFindByModelKey(slot);

            if (entryId != 0) {
                GameLoopBlock *storage = GAME_LOOP_BLOCK;
                u16 queueIndex = storage->queueCount;

                storage->queueCount = queueIndex + 1;
                storage->queue[(s16)queueIndex] = entryId;
            }
        }
    }
}

s32 x3_poolBlockLoadKey(s32 address, s32 value);

/* Requests the resident file (RESIDENT_FILE_KEY) into the block RESIDENT_FILE_TAG; returns non-zero when the request
   was queued or the block already holds it. */
s32 x3_residentFileRequest(void) {
    return x3_poolBlockLoadKey(RESIDENT_FILE_TAG, RESIDENT_FILE_KEY) != 0;
}

/* Partial view of the record battleEntrySlot returns: only the two halfwords this function reads. */
typedef struct RosterSlotRecord {
    u8 unk_00[0x40];
    s16 slotSelectA; /* 0x40: non-zero selects weaponModelKeyAt */
    s16 slotSelectB; /* 0x42: non-zero selects weaponModelKeyAt */
} RosterSlotRecord;

RosterSlotRecord *x3_battleEntrySlot(s32 id);

/*
 * Queues the loads of the party resource files: for every cached roster entry its model file, two selectable files and
 * second file go into the tagged pool blocks (no hardware register is written), then the cursor entry's payload;
 * returns 1 when every request succeeded.
 * Every storage access goes through gameLoopRuntimeStorageGet(), as the original reloads the
 * storage address for the loop test, the id walk and the cursor read.
 */
s32 x3_partyResourcesRequest(void) {
    s32 failureCount = 0;
    s32 i;
    s32 entryId;
    s32 address;
    s32 slotBase;
    RosterSlotRecord *slotRecord;
    CharacterResourceEntry *entry;
    s32 *slotValue;
    void *payload;

    for (i = 0; i < gameLoopRuntimeStorageGet()->rosterCount; i++) {
        entryId = gameLoopRuntimeStorageGet()->rosterIds[i];
        slotRecord = x3_battleEntrySlot(entryId);
        if (slotRecord == 0) {
            failureCount++;
            continue;
        }
        entry = x3_characterResourceGet(entryId);
        if (entry == 0) {
            failureCount++;
            continue;
        }
        slotBase = i << 4;
        if (x3_poolBlockLoadKey(ROSTER_SLOT_ENTRY0_TAG | i, entry->modelKey) == 0) {
            failureCount++;
        }
        address = slotBase | ROSTER_SLOT_SELECT_A_TAG;
        if (slotRecord->slotSelectA == 0) {
            payload = x3_poolBlockFindByTag(0, 1, address, -1);
            if (payload != 0) {
                x3_poolBlockTagWordSet(payload, 0, 0);
            }
        } else {
            slotValue = x3_weaponModelKeyAt(slotRecord->slotSelectA);
            if (x3_poolBlockLoadKey(address, *slotValue) == 0) {
                failureCount++;
            }
        }
        address = slotBase | ROSTER_SLOT_SELECT_B_TAG;
        if (slotRecord->slotSelectB == 0) {
            payload = x3_poolBlockFindByTag(0, 1, address, -1);
            if (payload != 0) {
                x3_poolBlockTagWordSet(payload, 0, 0);
            }
        } else {
            slotValue = x3_weaponModelKeyAt(slotRecord->slotSelectB);
            if (x3_poolBlockLoadKey(address, *slotValue) == 0) {
                failureCount++;
            }
        }
        if (x3_poolBlockLoadKey(ROSTER_SLOT_ENTRY1_TAG | i, entry->battleMotionPackKey) == 0) {
            failureCount++;
        }
    }

    entry = x3_characterResourceGet(gameLoopRuntimeStorageGet()->cursorEntryId);
    if (entry == 0) {
        failureCount++;
    } else {
        if (x3_poolBlockLoadKey(POOL_TAG_MAP_SLOT_BANK_0300, entry->fieldMotionPackKey) == 0) {
            failureCount++;
        }
    }
    return failureCount == 0;
}

/* Queue a command block that sets the pool block at `address` to `value`, unless it already holds it. */
s32 x3_poolBlockLoadKey(s32 address, s32 value) {
    XcLoadCommand command;
    /* a named local (not a literal) keeps the constant in v0 as the original does */
    int mode = 3;
    void *payload;

    if (value == 0) {
        return 1;
    }
    payload = x3_poolBlockFindByTag(0, 1, address, -1);
    if (payload == 0) {
        return 1;
    }
    if (x3_poolBlockTagWordGet(payload, 0) == value) {
        return 1;
    }
    x3_xcBlockClear(&command);
    command.key = value;
    command.buffer = payload;
    command.flags = mode;
    command.channel = 0;
    return x3_xcLoadFile(&command);
}

s32 x3_xcLocatePayload(XcDataSection **payload, void *handle);
s32 x3_srsReleaseEffectRecordsByResource(s32 address, s32 enable);
void x3_playerRebuild(void *object);

#define SCALE_OBJECT_FLAG_ENLARGED 0x100 /* flag word bit: models drawn at 5x */
#define SCALE_RATIO_ENLARGED 5.0f
#define SCALE_RATIO_NORMAL 1.0f
#define SCALED_MODEL_KIND 0x50 /* model kind rescaled when the flag changes */

/*
 * Refreshes the party resources after a change of the party (equipment, leader, swap or load; not run every frame):
 * re-caches the roster (releasing the cursor payload effects when the cursor entry moved), requests the party
 * resource files, updates the scale object and rescales every model of SCALED_MODEL_KIND when its enlarged flag
 * toggled, then loads and polls the streams.
 */
void x3_partyResourcesUpdate(void) {
    GameLoopBlock *storage = GAME_LOOP_BLOCK;
    s32 oldCursor = storage->cursorEntryId;
    s32 oldSlot = storage->rosterSlot;
    s32 changed = 0;
    void *payload;
    XcDataSection *header;
    s32 *object;
    s32 oldFlags;
    s32 newFlags;
    f32 oldRatio;
    f32 newRatio;
    RgDispModel *block;

    x3_battleRosterCacheRefresh();
    if (oldCursor != storage->cursorEntryId || oldSlot != storage->rosterSlot) {
        changed = 1;
    }
    if (changed) {
        payload = x3_poolBlockFindByTag(0, 1, POOL_TAG_MAP_SLOT_BANK_0300, -1);
        if (payload != 0) {
            x3_xcLocatePayload(&header, payload);
            if (header->headerWord0C != 0) {
                x3_srsReleaseEffectRecordsByResource((s32)header + header->headerWord08, 1);
            }
        }
    }
    x3_partyResourcesRequest();
    x3_xglCdWaitQueueDrain(0, 0, 0);
    storage = GAME_LOOP_BLOCK;
    object = storage->scaleObject;
    if (object != 0) {
        oldFlags = object[0];
        x3_playerRebuild(object);
        newFlags = storage->scaleObject[0];
        if (((oldFlags ^ newFlags) & SCALE_OBJECT_FLAG_ENLARGED) != 0) {
            /* The walk cursor is reset before the ratios, matching the original's schedule. */
            block = 0;
            oldRatio = (oldFlags & SCALE_OBJECT_FLAG_ENLARGED) ? SCALE_RATIO_ENLARGED : SCALE_RATIO_NORMAL;
            newRatio = (newFlags & SCALE_OBJECT_FLAG_ENLARGED) ? SCALE_RATIO_ENLARGED : SCALE_RATIO_NORMAL;
            while ((block = x3_RgDispModelNextByKind(SCALED_MODEL_KIND, block)) != 0) {
                block->halfScale0 = block->halfScale0 * (newRatio / oldRatio);
                block->halfScale1 = block->halfScale1 * (newRatio / oldRatio);
            }
        }
    }
    x3_gameLoopLoadStreams();
    x3_streamInstallPoll(0);
    x3_poolBlockWalkReport();
}

/* Returns the address of part index (below 0x19) of the resident file at RESIDENT_FILE_TAG: word index of the file is
   the part's offset (0 for part 0) and the part starts 0x80 bytes after it. 0 when the index or the block is
   unavailable. */
s32 x3_residentFilePartGet(s32 index) {
    void *base;
    s32 value;

    if ((u32)index >= 0x19) {
        return 0;
    }
    base = x3_poolBlockFindByTag(0, 1, RESIDENT_FILE_TAG, -1);
    if (base == 0) {
        return 0;
    }
    value = (index != 0) ? ((s32 *)base)[index] : 0;
    value += 0x80;
    return (s32)base + value;
}

extern unsigned char x3_gMenuAtlasBuffer[];
/* Picks the file key of the menu atlas (gMenuAtlasBuffer) for the current story progress and queues its load unless the
 * runtime storage already holds it. `forceDefault` resets the stored id first. */
s32 x3_menuAtlasLoadForStoryProgress(s32 forceDefault) {
    XcLoadCommand command;
    s32 commandId;
    s32 index;

    index = x3_storyProgressGet();
    if (index < 0x74) {
        commandId = 0x9000001;
    } else if (index < 0x15B) {
        commandId = 0x9000002;
    } else if (index < 0x178) {
        commandId = 0x9000003;
    } else {
        commandId = 0x9000002;
    }
    if (forceDefault != 0) {
        /* separate pointer locals per block: the original computes the storage address twice */
        GameLoopBlock *resetStorage = GAME_LOOP_BLOCK;

        resetStorage->lastCommandId = 0;
        commandId = 0x9000001;
    }
    {
        GameLoopBlock *storage = GAME_LOOP_BLOCK;

        if (storage->lastCommandId != commandId) {
            storage->lastCommandId = commandId;
            x3_xcBlockClear(&command);
            command.channel = 2;
            command.key = commandId;
            command.buffer = x3_gMenuAtlasBuffer;
            return x3_xcLoadFile(&command);
        }
    }
    return 0;
}

/* Tests (no roll is made) whether the condition of kind conditionKind holds, and returns 1 then. Kind 0xA holds when
 * key item 0x31 (category 8) is in the inventory; kinds 1..9 hold when armour conditionKind+0x40 (category 2) is in the
 * inventory or equipItemIsWorn() reports it worn by the unit of that number. Otherwise 0. */
s32 x3_itemHeldOrWornTest(s32 conditionKind) {
    s32 itemId;
    s32 holds;
    s32 heldCount;

    holds = 0;
    itemId = conditionKind + 0x40;
    if (conditionKind - 1 < 0xAU) {
        if (conditionKind == 0xA) {
            heldCount = x3_itemCountGet(8, 0x31);
        } else {
            if (x3_itemCountGet(2, itemId) != 0) {
                return 1;
            }
            heldCount = x3_equipItemIsWorn(conditionKind, 2, itemId);
        }
        holds = heldCount != 0;
        return holds;
    }
    return holds;
}

/* gResourceKeyReplacements: {key, value, conditionKind} triples, ended by a zero key. */
extern s32 x3_gResourceKeyReplacements[];

/* Looks `key` up in gResourceKeyReplacements; returns the replacement key of the record when its condition holds (or
 * none is needed, or the bypass flag is set), else the key itself. */
s32 x3_resourceKeyReplace(s32 key) {
    s32 *rec = x3_gResourceKeyReplacements;
    s32 *flagWords = &GAME_LOOP_BLOCK->loopFlags;
    /* mask in a local keeps the constant in a callee-saved register as the original does */
    s32 mask = LOOP_SUBFLAG_ROLL_BYPASS;

    while (rec[0] != 0) {
        if (rec[0] != key) {
            rec += 3;
            continue;
        }
        if (rec[2] == 0 || x3_itemHeldOrWornTest(rec[2]) != 0 || (flagWords[1] & mask)) {
            return rec[1];
        }
        break;
    }
    return key;
}

PositionObject *x3_RgDispModelFindByKey(s32 mode);

/* Fills saveImage from the current save state: the position of the object RgDispModelFindByKey(0) returns (when there
 * is one), the story progress, the bitmaps, flag bytes, word table, inventory table, money and the gPartyCostumes
 * block. Returns 1. */
s32 x3_stateSave(StateSaveImage *saveImage) {
    PositionObject *positionObject;
    s32 storyProgress;
    s32 moneyTotal;

    positionObject = x3_RgDispModelFindByKey(0);
    memset(saveImage, 0, 0xA40);
    saveImage->saveTag = (s16)GAME_LOOP_BLOCK->placeNumber;
    if (positionObject != 0) {
        saveImage->positionX = positionObject->x;
        saveImage->positionY = positionObject->y;
        saveImage->positionZ = positionObject->z;
        saveImage->positionW = positionObject->subobject->w;
    }
    storyProgress = x3_gStoryProgress;
    saveImage->storyProgress = storyProgress;
    bcopy(x3_gSaveBitmapA, saveImage->bitmapA, 0x80);
    bcopy(x3_gSaveFlagBytes, saveImage->saveFlagBytes, 0x20);
    bcopy(x3_gSaveWordTable, saveImage->saveWordTable, 0x200);
    bcopy(x3_gSaveBitmapB, saveImage->bitmapB, 0x80);
    bcopy(x3_gInventoryTable, saveImage->inventoryTable, 0x6C0);
    moneyTotal = x3_gInventoryMoney;
    saveImage->money = moneyTotal;
    bcopy(x3_gPartyCostumes, saveImage->tail, 0x44);
    return 1;
}

/* Restores the save state from saveImage; the inverse of stateSave. Returns 1. */
s32 x3_stateRestore(StateSaveImage *saveImage) {
    s32 storyProgress;
    s32 moneyTotal;

    storyProgress = saveImage->storyProgress;
    x3_gStoryProgress = storyProgress;
    bcopy(saveImage->bitmapA, x3_gSaveBitmapA, 0x80);
    bcopy(saveImage->saveFlagBytes, x3_gSaveFlagBytes, 0x20);
    bcopy(saveImage->saveWordTable, x3_gSaveWordTable, 0x200);
    bcopy(saveImage->bitmapB, x3_gSaveBitmapB, 0x80);
    bcopy(saveImage->inventoryTable, x3_gInventoryTable, 0x6C0);
    moneyTotal = saveImage->money;
    x3_gInventoryMoney = moneyTotal;
    bcopy(saveImage->tail, x3_gPartyCostumes, 0x44);
    return 1;
}

s32 x3_ioRpcQueryValue(s32 queryValue);
void x3_ioRpcSendNotify(void);

/* Reset the game-loop runtime state that tracks RPC query results and per-session flags. */
s32 x3_gameLoopResetRpcState(void) {
    GameLoopBlock *runtime = GAME_LOOP_BLOCK;

    x3_ioRpcSendNotify();
    runtime->firstStreamAddress = x3_ioRpcQueryValue(0x40800);
    runtime->streamAddress = x3_ioRpcQueryValue(0x1E800);
    runtime->firstStreamSize = 0;
    runtime->streamSize = 0;
    /* kept: the store order decides the emitted schedule. */
    runtime->secondStreamName[0] = 0;
    runtime->firstStreamName[0] = 0;
    return 1;
}

/* Stream loader (the 0x001B9850 onwards): state kept in gGameLoopRuntimeStorage (struct in main/gameLoop.h).
   gCharacterCodes is a table of short character codes. */
extern char *x3_gCharacterCodes[];

s32 x3_seBankBusy(s32 mode);
s32 x3_ioRpcFetchBlock(s32 source, s32 target, s32 size);
s32 x3_gameLoopLoadSoundStream(void);

#define STREAM_PATH_BUFFER 0x980800
#define STREAM_FIRST_DEST 0x990000
#define SOUND_BANK_STREAM 0x110
/* sound_driver.c declares the bank address as a pointer; this file passes it as s32. */
void x3_seBankInstall(s32 soundId, s32 bankAddress);
s32 x3_characterCodeGet(u32 streamNumber);

#define STREAM_PATH_TYPE 0x5010000
#define CD_CHANNEL_STREAM 2
#define STREAM_LOAD_BUFFER 0x9D8000

s32 x3_ioRpcPostRecord(s32 command, s32 firstOperand, s32 secondOperand);
#define STREAM_SECOND_DEST 0xA50000
#define STREAM_FOOTSTEP_NAME 0x980C00

/* Requests the CD read of the stream named in the state block (first slot) and of the footstep bank file named from
   the leader's code and that stream (second slot) when they changed, then posts each loaded record. */
s32 x3_gameLoopLoadStreams(void) {
    struct CdFileRequest request;
    GameStateBlock *state = x3_stateBlockGet();
    char *streamName;
    s32 handle;
    /* Assigned once: a single-assignment pointer lets the scheduler keep the flag word apart
       from the request on the stack (re-assigning it, as the second slot would, does not). */
    GameLoopBlock *runtime = GAME_LOOP_BLOCK;

    x3_xglCdFileRequestClear(&request);
    request.channel = CD_CHANNEL_STREAM;
    request.path = (const char *)STREAM_PATH_BUFFER;
    /* The stream names are the second and third effect records of the committed lists. */
    streamName = (char *)&state->committedRecord.effectRecords[1];
    runtime->loopFlags &= ~LOOP_FLAG_STREAM_LOADED;
    if (*streamName == 0) {
        runtime->firstStreamName[0] = 0;
    } else if (strcmp(streamName, runtime->firstStreamName) != 0) {
        x3_xcKeyBuildNamedPath((char *)STREAM_PATH_BUFFER, STREAM_PATH_TYPE, streamName);
        request.fileBuffer = (void *)STREAM_FIRST_DEST;
        if (x3_xglCdReadRecordPrepare(&request) != 0) {
            strcpy(runtime->firstStreamName, streamName);
            runtime->firstStreamSize = x3_xglCdGetFileSizeForward((char *)STREAM_PATH_BUFFER);
            x3_xglCdWaitQueueDrain(CD_CHANNEL_STREAM, 1, 0);
            x3_ioRpcPostRecord(runtime->firstStreamAddress, (s32)request.fileBuffer, runtime->firstStreamSize);
        }
    } else {
        runtime->loopFlags |= LOOP_FLAG_STREAM_LOADED;
    }
    if (*streamName != 0) {
        /* A second pointer for the companion slot: the original re-derives the block address here. */
        GameLoopBlock *companion = GAME_LOOP_BLOCK;

        handle =
            x3_characterCodeGet(companion->cursorEntryId) /* the cursor entry id doubles as the stream handle index */;
        if (handle != 0) {
            sprintf((void *)STREAM_FOOTSTEP_NAME, x3_gFootstepNameFormatTable, handle, (s32)streamName);
            if (strcmp((char *)STREAM_FOOTSTEP_NAME, companion->secondStreamName) != 0) {
                x3_xcKeyBuildNamedPath((char *)STREAM_PATH_BUFFER, STREAM_PATH_TYPE, (char *)STREAM_FOOTSTEP_NAME);
                request.fileBuffer = (void *)STREAM_SECOND_DEST;
                if (x3_xglCdReadRecordPrepare(&request) != 0) {
                    strcpy(companion->secondStreamName, (char *)STREAM_FOOTSTEP_NAME);
                    companion->streamSize = x3_xglCdGetFileSizeForward((char *)STREAM_PATH_BUFFER);
                    x3_xglCdWaitQueueDrain(CD_CHANNEL_STREAM, 1, 0);
                    x3_ioRpcPostRecord(companion->streamAddress, (s32)request.fileBuffer, companion->streamSize);
                }
            }
        }
    }
    return 1;
}

/* Returns the stream handle for streamNumber from gCharacterCodes, or 0 for numbers of 0x12 and above. */
s32 x3_characterCodeGet(u32 streamNumber) {
    if (!(streamNumber < 0x12U)) {
        return 0;
    }
    return (s32)x3_gCharacterCodes[streamNumber];
}

/* Stream poll run after a party change: fetches a pending stream block and installs its sound tags, reloads the
 * sound-bank stream when resetRequested is set, then installs the cursor payload tags when it has content. Returns 1.
 */
s32 x3_streamInstallPoll(s32 resetRequested) {
    GameLoopBlock *loopBlock = GAME_LOOP_BLOCK;
    XcDataSection *fetchedPayload;
    s32 ready;
    void *cursorPayload;

    ready = loopBlock->firstStreamName[0] != 0;
    if ((loopBlock->streamSize != 0) && (ready != 0)) {
        x3_ioRpcFetchBlock(loopBlock->streamAddress, STREAM_SECOND_DEST, loopBlock->streamSize);
        x3_soundBankTagsSet(STREAM_SECOND_DEST, 0, (signed char *)loopBlock->firstStreamName);
        while (x3_seBankBusy(7) > 0) {
            x3_xglSleep();
        }
    }
    if (resetRequested != 0) {
        x3_gameLoopLoadSoundStream();
    }
    cursorPayload = x3_poolBlockFindByTag(0, 1, POOL_TAG_MAP_SLOT_BANK_0300, -1);
    if (cursorPayload != 0) {
        x3_poolBlockTagWordGet(cursorPayload, 0);
        if (((x3_xcLocatePayload(&fetchedPayload, cursorPayload) != 0) && (fetchedPayload->contentSize != 0)) &&
            (ready != 0)) {
            x3_soundBankTagsSet(0, (s32)((s8 *)fetchedPayload + fetchedPayload->contentOffset),
                             (signed char *)GAME_LOOP_BLOCK->firstStreamName);
            while (x3_seBankBusy(0xE) > 0) {
                x3_xglSleep();
            }
        }
    }
    return 1;
}

/* Starts loading the first stream into its destination unless nothing is queued or it is already loaded. */
/* The runtime block is read through the global directly: a local pointer changes the base register allocation. */
s32 x3_gameLoopLoadFirstStream(s32 forceReload) {
    if (GAME_LOOP_BLOCK->firstStreamSize == 0) {
        return 1;
    }
    if (forceReload == 0 && (GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_STREAM_LOADED)) {
        return 1;
    }
    x3_ioRpcFetchBlock(GAME_LOOP_BLOCK->firstStreamAddress, STREAM_FIRST_DEST, GAME_LOOP_BLOCK->firstStreamSize);
    x3_seBankInstall(SOUND_BANK_STREAM, STREAM_FIRST_DEST);
    return 1;
}

/* pathBuffer is held in a register across the calls, as in the original. */
s32 x3_gameLoopLoadSoundStream(void) {
    struct CdFileRequest request;
    char *pathBuffer = (char *)STREAM_PATH_BUFFER;
    GameStateBlock *state = x3_stateBlockGet();
    char *streamName;

    x3_xglCdFileRequestClear(&request);
    request.channel = CD_CHANNEL_STREAM;
    request.path = pathBuffer;
    request.fileBuffer = (void *)STREAM_LOAD_BUFFER;
    streamName = (char *)&state->committedRecord.effectRecords[2];
    if (*streamName != 0) {
        x3_xcKeyBuildNamedPath(pathBuffer, STREAM_PATH_TYPE, streamName);
        if (x3_xglCdReadRecordPrepare(&request) != 0) {
            x3_xglCdWaitQueueDrain(2, 1, 0);
            x3_seBankInstall(SOUND_BANK_STREAM, (s32)request.fileBuffer);
            return 1;
        }
    }
    return 0;
}

/* Data of the music stream loader and the key replacement table (their externs are above). */
s32 x3_gResourceKeyReplacements[] = {
    0x02000001, 0x02000007, 1, 0x02000002, 0x02000007, 1,  0x02000003, 0x02000007, 1,  0x02000004, 0x02000007, 1,
    0x02000005, 0x02000007, 1, 0x02000006, 0x02000007, 1,  0x02000008, 0x02000007, 1,  0x02000009, 0x02000007, 1,
    0x0200000c, 0x02000007, 1, 0x0200000e, 0x02000007, 1,  0x02000010, 0x02000017, 5,  0x02000011, 0x02000017, 5,
    0x02000012, 0x02000017, 5, 0x02000013, 0x02000017, 5,  0x02000014, 0x02000017, 5,  0x02000015, 0x02000017, 5,
    0x02000016, 0x02000017, 5, 0x02000018, 0x02000019, 3,  0x0200001a, 0x0200001c, 7,  0x0200001b, 0x0200001c, 7,
    0x0200001e, 0x02000020, 2, 0x0200001f, 0x02000020, 2,  0x02000021, 0x02000022, 6,  0x02000023, 0x02000022, 6,
    0x02000024, 0x02000025, 4, 0x02000026, 0x02000045, 10, 0x02000027, 0x02000045, 10, 0x02000028, 0x02000045, 10,
    0,          0,          0,
};

/* Stream names of the second data section (tu282.c); the NULL entries have no stream. */
extern char x3_gStreamNameAsh[];
extern char x3_gStreamNameReu[];
extern char x3_gStreamNameDin[];
extern char x3_gStreamNameZeb[];
extern char x3_gStreamNameAll[];
extern char x3_gStreamNameCan[];
extern char x3_gStreamNameMiy[];
extern char x3_gStreamNameJrr[];
extern char x3_gStreamNameCha[];
extern char x3_gStreamNameKos[];
extern char x3_gStreamNameZig[];
extern char x3_gStreamNameMom[];
extern char x3_gStreamNameJin[];
extern char x3_gStreamNameShi[];

char *x3_gCharacterCodes[] = {
    0,
    x3_gStreamNameShi,
    x3_gStreamNameJin,
    x3_gStreamNameMom,
    x3_gStreamNameZig,
    x3_gStreamNameKos,
    x3_gStreamNameCha,
    x3_gStreamNameJrr,
    x3_gStreamNameMiy,
    x3_gStreamNameCan,
    x3_gStreamNameAll,
    0,
    0,
    x3_gStreamNameAsh,
    x3_gStreamNameZeb,
    x3_gStreamNameDin,
    x3_gStreamNameReu,
    0,
};

u16 x3_gReplayRequest[] = {0, 0};

s32 x3_gStoryProgress = 0;
int x3_gInventoryMoney = 0;
char x3_gProfileLabelAi[4] = "AI";
