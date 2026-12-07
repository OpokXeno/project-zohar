#include "common.h"
#include "game_assert.h"

typedef unsigned int u32;

typedef unsigned char u8;

#define BYTE_OFFSET(base, off) ((u8 *)(base) + (off))
/* Rounds a disc-stream cursor up to the next 64-byte boundary. */
#define ALIGN_TO_64(p) ((u8 *)(((s32)(p) + 0x3F) & -0x40))
/* Size of the stream pool (12 MB) that xenoActorEventAllocStreamPool hands out and the event resource reader fills. */
#define ITEM_STREAM_POOL_SIZE 0x00C00000
/* Scratch buffer that the event resource reader fills from the disc. */
#define ITEM_SCRATCH_BUFFER ((u8 *)0x00980000)

typedef int s32;

typedef struct XenoActorItemList {
    u8 unk_00[0x24];
    s32 firstItemOffset;
} XenoActorItemList;

typedef struct XenoActorItem {
    u8 unk_00[0x54];
    s32 payloadSize;
} XenoActorItem;

/* Model file paths of the playable characters (mdl/chr/pc/C3<name>), referenced by the item-source tables at the end of
 * the file. */
const char x3_gItemModelPathKosmos05[24] = "mdl/chr/pc/C3kosmos05";
const char x3_gItemModelPathKosmos01[24] = "mdl/chr/pc/C3kosmos01";
const char x3_gItemModelPathAllenH02[24] = "mdl/chr/pc/C3allenH02";
const char x3_gItemModelPathAllenH00[24] = "mdl/chr/pc/C3allenH00";
const char x3_gItemModelPathAllen02[24] = "mdl/chr/pc/C3allen02";
const char x3_gItemModelPathAllen01[24] = "mdl/chr/pc/C3allen01";
const char x3_gItemModelPathAllen00[24] = "mdl/chr/pc/C3allen00";
const char x3_gItemModelPathZiggyH00[24] = "mdl/chr/pc/C3ziggyH00";
const char x3_gItemModelPathZiggy00[24] = "mdl/chr/pc/C3ziggy00";
const char x3_gItemModelPathShionH05[24] = "mdl/chr/pc/C3shionH05";
const char x3_gItemModelPathShionH03[24] = "mdl/chr/pc/C3shionH03";
const char x3_gItemModelPathShionH00[24] = "mdl/chr/pc/C3shionH00";
const char x3_gItemModelPathShion05[24] = "mdl/chr/pc/C3shion05";
const char x3_gItemModelPathShion03[24] = "mdl/chr/pc/C3shion03";
const char x3_gItemModelPathShion00[24] = "mdl/chr/pc/C3shion00";
const char x3_gItemModelPathMomoH00[24] = "mdl/chr/pc/C3momoH00";
const char x3_gItemModelPathMomo00[24] = "mdl/chr/pc/C3momo00";
const char x3_gItemModelPathKosmosH05[24] = "mdl/chr/pc/C3kosmosH05";
const char x3_gItemModelPathKosmosH04[24] = "mdl/chr/pc/C3kosmosH04";
const char x3_gItemModelPathKosmosH01[24] = "mdl/chr/pc/C3kosmosH01";
const char x3_gItemModelPathKosmosH00[24] = "mdl/chr/pc/C3kosmosH00";
const char x3_gItemModelPathKosmos04[24] = "mdl/chr/pc/C3kosmos04";
const char x3_gItemModelPathKosmos00[24] = "mdl/chr/pc/C3kosmos00";
const char x3_gItemModelPathJrH00[24] = "mdl/chr/pc/C3jrH00";
const char x3_gItemModelPathJr00[24] = "mdl/chr/pc/C3jr00";
const char x3_gItemModelPathJinH00[24] = "mdl/chr/pc/C3jinH00";
const char x3_gItemModelPathJin00[24] = "mdl/chr/pc/C3jin00";
const char x3_gItemModelPathChaosH00[24] = "mdl/chr/pc/C3chaosH00";
const char x3_gItemModelPathChaos00[24] = "mdl/chr/pc/C3chaos00";
const char x3_gItemModelPathKosmos18[24] = "mdl/chr/pc/C3kosmos18";
const char x3_gItemModelPathAllenH03[24] = "mdl/chr/pc/C3allenH03";
const char x3_gItemModelPathAllen03[24] = "mdl/chr/pc/C3allen03";
const char x3_gItemModelPathZiggyH01[24] = "mdl/chr/pc/C3ziggyH01";
const char x3_gItemModelPathZiggy01[24] = "mdl/chr/pc/C3ziggy01";
const char x3_gItemModelPathShionH06[24] = "mdl/chr/pc/C3shionH06";
const char x3_gItemModelPathShion06[24] = "mdl/chr/pc/C3shion06";
const char x3_gItemModelPathMomoH01[24] = "mdl/chr/pc/C3momoH01";
const char x3_gItemModelPathMomo01[24] = "mdl/chr/pc/C3momo01";
const char x3_gItemModelPathKosmosH07[24] = "mdl/chr/pc/C3kosmosH07";
const char x3_gItemModelPathKosmos07[24] = "mdl/chr/pc/C3kosmos07";
const char x3_gItemModelPathJrH02[24] = "mdl/chr/pc/C3jrH02";
const char x3_gItemModelPathJr02[24] = "mdl/chr/pc/C3jr02";
const char x3_gItemModelPathJinH02[24] = "mdl/chr/pc/C3jinH02";
const char x3_gItemModelPathJin02[24] = "mdl/chr/pc/C3jin02";
const char x3_gItemModelPathChaosH01[24] = "mdl/chr/pc/C3chaosH01";
const char x3_gItemModelPathChaos01[24] = "mdl/chr/pc/C3chaos01";

/*
 * Returns the item that follows itemsToSkip items of an item list: the first item sits at
 * firstItemOffset, every item is 0x118 bytes plus its own payloadSize.
 */
void *x3_xevResourceAt(void *itemListHeader, u32 itemsToSkip) {
    int fixedItemSize;
    u32 walkedCount;
    void *itemCursor;
    XenoActorItem *skippedItem;
    XenoActorItemList *listHeader;
    listHeader = itemListHeader;
    walkedCount = 0;
    itemCursor = BYTE_OFFSET(listHeader, listHeader->firstItemOffset);
    if (itemsToSkip != 0) {
        fixedItemSize = 0x118;
        do {
            walkedCount += 1;
            skippedItem = itemCursor;
            itemCursor = BYTE_OFFSET(BYTE_OFFSET(itemCursor, fixedItemSize), skippedItem->payloadSize);
        } while (walkedCount < itemsToSkip);
    }
    return itemCursor;
}

extern s32 x3_gItemSourceReplacementGroup[];
extern const char *x3_itemSourceExtensions[];
char *stringFindSubstring(char *fileName, const char *extension);

/*
 * Index of the first extension in itemSourceExtensions that fileName matches; the table ends at the first
 * negative entry of gItemSourceReplacementGroup. Returns -1 when none matches.
 */
s32 x3_xevResourceExtensionIndex(char *fileName) {
    s32 index;
    for (index = 0; x3_gItemSourceReplacementGroup[index] >= 0; index++) {
        if (stringFindSubstring(fileName, x3_itemSourceExtensions[index]) != 0) {
            return index;
        }
    }
    return -1;
}

typedef short s16;

typedef struct CdRegisteredEntryView {
    u8 unk_00[0x9C];
    s16 unk_9C;
    u8 unk_9E[0x504 - 0x9E];
    void *resolvedFirstLink;
    void *resolvedSecondLink;
    void *resolvedThirdLink;
    u8 unk_510[0x514 - 0x510];
    void *unk_514;
    u8 unk_518[0x530 - 0x518];
    void *resolvedFourthLink;
} CdRegisteredEntryView;

/* Item entry returned by eventActorRegister: link pointers at 0x504, 0x508, 0x50C and 0x530; an s16 at 0x9C. */
typedef struct CdRegisteredEntry {
    u8 unk_00[0x9C];
    s16 unk_9C;
    u8 unk_9E[0x504 - 0x9E];
    void *resolvedFirstLink;
    void *resolvedSecondLink;
    void *resolvedThirdLink;
    u8 unk_510[0x514 - 0x510];
    void *resolvedFifthLink;
    u8 unk_518[0x530 - 0x518];
    void *resolvedFourthLink;
} CdRegisteredEntry;

CdRegisteredEntry *x3_eventActorRegister();
s32 x3_XenoActorRebuildBuffers(void *);

typedef struct CdLoadCursor {
    s32 position;
    s32 entryCount;
} CdLoadCursor;

typedef struct XevDesc {
    u8 unk_0000[0x18D8];
    void *itemSourcePointers[(0x3F0C - 0x18D8) / 4];
    s32 itemSourceCount;   /* +0x3F0C */
    s32 loadedBytes;       /* +0x3F10 */
    s32 expectedIndexWord; /* +0x3F14 */
    u8 unk_3F18[0x3F3C - 0x3F18];
    s32 optionalStreamBytes; /* +0x3F3C */
    s32 primaryStreamBytes;  /* +0x3F40 */
    u8 unk_3F44[0x3F48 - 0x3F44];
    s32 itemStatus; /* +0x3F48 */
    u8 unk_3F4C[0x4154 - 0x3F4C];
    u8 *streamCursor; /* +0x4154 */
    u8 unk_4158[0x415C - 0x4158];
    s32 payloadBytes; /* +0x415C */
} XevDesc;

extern XevDesc x3_gXevDesc[];

#define gEventDesc (x3_gXevDesc[0])

void *x3_testLoadFile(CdLoadCursor *cursor, u8 *path);
void x3_assertFailed(const char *message, const char *file, int line);

/* Loads the disc file named by path through testLoadFile, which advances cursor; returns its result. */
static inline void *LoadCdFile(CdLoadCursor *cursor, u8 *path) {
    return x3_testLoadFile(cursor, path);
}

/*
 * Loads the resource files named after base (base + .pxy/.txy/.xhr/.epf) from the disc and registers
 * entryCount entries that link them. Returns the next 64-byte aligned disc position.
 */
s32 x3_xevResourceLoadLinked(s32 position, u8 *baseName, s32 linkEntryCount) {
    s32 resourceLinks[15];
    s32 extensionOffset;
    CdLoadCursor cursor;
    s32 startPosition;
    u8 *extension;
    u8 *extByte1;
    u8 *extByte2;
    u8 *extByte3;
    s32 entriesRemaining;
    CdRegisteredEntryView *resourceEntry;

    cursor.position = position;
    cursor.entryCount = linkEntryCount;
    extensionOffset = strlen(baseName);
    startPosition = cursor.position;
    memset(resourceLinks, 0, sizeof(resourceLinks));
    extension = baseName + extensionOffset;
    extByte1 = extension + 1;
    extByte2 = extension + 2;
    extByte3 = extension + 3;
    extension[0] = '.';
    *extByte1 = 'p';
    *extByte2 = 'x';
    *extByte3 = 'y';
    extension[4] = 0;
    resourceLinks[0] = LoadCdFile(&cursor, baseName);
    *extByte1 = 't';
    *extByte2 = 'x';
    *extByte3 = 'y';
    resourceLinks[1] = LoadCdFile(&cursor, baseName);
    *extByte1 = 'x';
    *extByte2 = 'h';
    *extByte3 = 'r';
    resourceLinks[2] = LoadCdFile(&cursor, baseName);
    *extByte1 = 'e';
    *extByte2 = 'p';
    *extByte3 = 'f';
    resourceLinks[11] = LoadCdFile(&cursor, baseName);
    if (resourceLinks[0] == 0) {
        x3_assertFailed("rsrc[XAct_Rsrc_MDL] != NULL", "XenoActorEvent_ReadItem.euc.c", 259);
    }
    if (resourceLinks[1] == 0) {
        x3_assertFailed("rsrc[XAct_Rsrc_TEX] != NULL", "XenoActorEvent_ReadItem.euc.c", 260);
    }
    if (!(resourceLinks[2] == 0 && resourceLinks[11] == 0)) {
        s32 streamBytes = cursor.position - startPosition;
        gEventDesc.optionalStreamBytes += streamBytes;
    } else {
        s32 streamBytes = cursor.position - startPosition;
        gEventDesc.primaryStreamBytes += streamBytes;
    }
    if (cursor.entryCount > 0) {
        entriesRemaining = cursor.entryCount;
        do {
            entriesRemaining -= 1;
            resourceEntry = (CdRegisteredEntryView *)x3_eventActorRegister();
            resourceEntry->resolvedFirstLink = (void *)resourceLinks[0];
            resourceEntry->resolvedSecondLink = (void *)resourceLinks[1];
            resourceEntry->resolvedThirdLink = (void *)resourceLinks[2];
            resourceEntry->unk_514 = (void *)resourceLinks[4];
            resourceEntry->resolvedFourthLink = (void *)resourceLinks[11];
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->unk_9C = 0;
        } while (entriesRemaining != 0);
    }
    return (cursor.position + 63) & ~63;
}

typedef signed char s8;

/* Source item record: four offsets relative to the relativeBase address passed to the reader (0 = none). */
struct RelativeOffsetRecord {
    s8 unk00[4];
    s32 firstRel;
    s32 secondRel;
    s32 thirdRel;
    s32 fourthRel;
};

/*
 * Registers registerCount entries for one record of an item source: each of the four link pointers is
 * relativeBase plus the record's relative offset (0 gives a null link), then the entry is rebuilt. Returns 1.
 */
s32 x3_xevResourceEntriesRegister(u8 *relativeBase, struct RelativeOffsetRecord *relativeRecords, s32 registerCount) {
    struct RelativeOffsetRecord *relativeRecord;
    CdRegisteredEntry *registeredEntry;
    s32 entriesRemaining;
    s32 firstRelative;
    s32 secondRelative;
    s32 thirdRelative;
    s32 fourthRelative;

    if (registerCount > 0) {
        relativeRecord = relativeRecords;
        entriesRemaining = registerCount;
        do {
            registeredEntry = x3_eventActorRegister();
            firstRelative = relativeRecord->firstRel;
            if (firstRelative != 0) {
                registeredEntry->resolvedFirstLink = relativeBase + firstRelative;
            } else {
                registeredEntry->resolvedFirstLink = 0;
            }
            secondRelative = relativeRecord->secondRel;
            if (secondRelative != 0) {
                registeredEntry->resolvedSecondLink = relativeBase + secondRelative;
            } else {
                registeredEntry->resolvedSecondLink = 0;
            }
            thirdRelative = relativeRecord->thirdRel;
            if (thirdRelative != 0) {
                registeredEntry->resolvedThirdLink = relativeBase + thirdRelative;
            } else {
                registeredEntry->resolvedThirdLink = 0;
            }
            fourthRelative = relativeRecord->fourthRel;
            if (fourthRelative != 0) {
                registeredEntry->resolvedFourthLink = relativeBase + fourthRelative;
            } else {
                registeredEntry->resolvedFourthLink = 0;
            }
            entriesRemaining -= 1;
            x3_XenoActorRebuildBuffers(registeredEntry);
            registeredEntry->unk_9C = 0;
        } while (entriesRemaining != 0);
    }
    return 1;
}

typedef struct ItemSourceUnpack {
    u8 *output;
    s32 remaining;
    s32 backOffset;
    s32 backLength;
    u8 flags;
    u8 bitsLeft;
    u8 state;
} ItemSourceUnpack;

/*
 * Resumable LZSS-style unpacker for item sources: writes unpack->remaining more bytes into
 * unpack->output from input. Each flag byte drives 8 steps: a set bit copies one literal byte, a clear
 * bit reads a length byte and a 16-bit back offset, then copies length+1 bytes from earlier output.
 * A zero length byte returns early.
 */
void x3_xevResourceLzssUnpack(ItemSourceUnpack *unpack, u8 *inputBytes, s32 inputLeft) {
    u8 *copyFrom;
    s32 copyLength;

    while (unpack->remaining > 0) {
        if (inputLeft == 0) {
            return;
        }
        if (unpack->bitsLeft != 0) {
            if (unpack->flags & 0x80) {
                u8 *outputCursor = unpack->output;
                *outputCursor = *inputBytes;
                outputCursor++;
                unpack->output = outputCursor;
                inputBytes++;
                inputLeft--;
                unpack->remaining--;
                unpack->flags <<= 1;
                unpack->bitsLeft--;
                unpack->state = 0;
            } else if (unpack->state == 0) {
                unpack->backLength = *inputBytes;
                inputBytes++;
                inputLeft--;
                unpack->state = 1;
                if (unpack->backLength == 0) {
                    return;
                }
            } else if (unpack->state == 1) {
                unpack->backOffset = *inputBytes;
                inputBytes++;
                inputLeft--;
                unpack->state = 2;
            } else if (unpack->state == 2) {
                unpack->backOffset = (unpack->backOffset | (*inputBytes << 8)) + 1;
                inputBytes++;
                inputLeft--;
                unpack->state = 3;
            } else {
                u8 *outputCursor;
                copyLength = unpack->backLength + 1;
                unpack->remaining -= copyLength;
                unpack->state = 0;
                outputCursor = unpack->output;
                copyFrom = outputCursor - unpack->backOffset;
                if (unpack->backLength != -1) {
                /* kept: the goto loop is the shape the match needs */
                copy:
                    *outputCursor = *copyFrom;
                    copyFrom++;
                    unpack->output = outputCursor + 1;
                    outputCursor++;
                    unpack->backLength--;
                    if (unpack->backLength != -1) {
                        goto copy;
                    }
                }
                unpack->flags <<= 1;
                unpack->bitsLeft--;
            }
            if (inputLeft == 0) {
                return;
            }
        } else {
            unpack->flags = *inputBytes;
            inputBytes++;
            unpack->bitsLeft = 8;
            unpack->state = 0;
            inputLeft--;
        }
    }
}

extern u8 x3_gXenoActorBufferB[];
s32 x3_xglCdGetCachedFileSize(void);
void x3_poolBlockWalkReport(void);
u8 *x3_xenoActorEventAllocStreamPool(s32 size);
void x3_poolBlockFree(u8 *streamBase);
s32 x3_xglCdServiceIfPending(void);
void x3_xglSleep(void);
s32 x3_xglCdReadFilePart(u8 *fileName, u8 *buffer, s32 mode, s32 flags, u32 offset, u32 size);

typedef struct LzDecodeState {
    u8 *dst;
    s32 outRemaining;
    s32 distance;
    s32 copyCount;
    u8 flags;
    u8 bitsLeft;
    u8 state;
} LzDecodeState;

/*
 * Reads the item-source file from the disc in chunks (first 4 MB, then 1 MB at a time) and
 * unpacks it into the stream area with xevResourceLzssUnpack. Returns the stream base.
 */
u8 *x3_xevResourceStreamLoad(void) {
    LzDecodeState lzState;
    u32 fileSize;
    u32 chunkSize;
    u32 roundedSize;
    u32 readOffset;
    u8 *streamBase;
    u8 *firstChunk;
    s32 payloadSize;
    s32 regionEnd;

    chunkSize = 0x400000;
    fileSize = x3_xglCdGetCachedFileSize();
    x3_poolBlockWalkReport();
    streamBase = x3_xenoActorEventAllocStreamPool(ITEM_STREAM_POOL_SIZE);
    if (streamBase == 0) {
        x3_assertFailed("pTop", "XenoActorEvent_ReadItem.euc.c", 445);
    }
    if (fileSize < chunkSize) {
        chunkSize = fileSize;
    }
    roundedSize = (chunkSize + 2047) & 0xFFFFF800;
    firstChunk = (u8 *)ITEM_STREAM_POOL_SIZE + ((u32)streamBase - roundedSize);
    x3_xglCdReadFilePart(x3_gXenoActorBufferB, firstChunk, 1, 0, 0, chunkSize);
    while (x3_xglCdServiceIfPending()) {
        x3_xglSleep();
    }
    payloadSize = ((s32 *)firstChunk)[1];
    regionEnd = payloadSize + 0x80000;
    readOffset = chunkSize;
    gEventDesc.payloadBytes = payloadSize;
    if (ITEM_STREAM_POOL_SIZE < regionEnd) {
        x3_poolBlockFree(streamBase);
        streamBase = x3_xenoActorEventAllocStreamPool(regionEnd);
    }
    gEventDesc.streamCursor = streamBase + 0x80000;
    memset(&lzState, 0, sizeof(LzDecodeState));
    lzState.dst = gEventDesc.streamCursor;
    lzState.outRemaining = payloadSize;
    x3_xevResourceLzssUnpack(&lzState, firstChunk + 16, readOffset - 16);
    while (readOffset < fileSize) {
        chunkSize = 0x100000;
        if (fileSize < readOffset + chunkSize) {
            chunkSize = fileSize - readOffset;
        }
        x3_xglCdReadFilePart(x3_gXenoActorBufferB, ITEM_SCRATCH_BUFFER, 1, 0, readOffset, chunkSize);
        while (x3_xglCdServiceIfPending()) {
        }
        readOffset += 0x100000;
        x3_xevResourceLzssUnpack(&lzState, ITEM_SCRATCH_BUFFER, chunkSize);
    }
    x3_poolBlockWalkReport();
    return streamBase;
}

struct RelativeOffsetRecordView {
    s32 kind;
    s32 firstRel;
    s32 secondRel;
    s32 thirdRel;
    s32 fourthRel;
};

typedef struct ItemSourceEntry {
    u8 unk00[32];
    s32 registerCount;
} ItemSourceEntry;

typedef struct ItemSourceIndex {
    s32 count;
    struct RelativeOffsetRecordView records[0];
} ItemSourceIndex;

typedef struct ItemSourceTable {
    s32 headerWord;
    u8 unk04[12];
    ItemSourceEntry entries[0];
} ItemSourceTable;

typedef struct ReadItemLoopFlags {
    s32 flags; /* +0x00 */
    unsigned char unmodeled_04[0x0C];
} ReadItemLoopFlags;

extern ReadItemLoopFlags x3_gGameLoopRuntimeStorage;
extern s32 x3_gItemSourceReplaceRollKind[];
extern const char *x3_gItemSourceReplacementNames[];
void x3_xenoActorMatrixTableLoad(void *entry, s32 index);
s32 x3_xenoActorEventRegisterEffect(u8 *cursor, struct RelativeOffsetRecordView *record, ItemSourceEntry *entry);
s32 x3_xenoActorEventGetStatus45C(void);
s32 x3_itemHeldOrWornTest(s32 kind);
s32 x3_itemLinksLoadFromChr(void *entry, u8 *src);
s32 x3_xglCdGetFileSize(u8 *path);
void x3_xglCdReadFile(u8 *path, void *dst, s32 unused0, s32 unused1);

/*
 * Resolves the item-source index at the stream cursor, record by record: kind 1 (and kind 2 without a
 * replacement roll) registers the record's links; kind 2 with a roll reads a .chr replacement from the disc;
 * kind 3 goes to xenoActorEventRegisterEffect; kind 4 does nothing. Then xenoActorMatrixTableLoad runs over every item
 * source.
 */
s32 x3_xevResourceIndexResolve(s32 selectorMode, ItemSourceTable *sourceTable) {
    char replacementName[64];
    u8 *cursor;
    ItemSourceIndex *indexBlock;
    struct RelativeOffsetRecordView *record;
    ItemSourceEntry *tableEntry;
    CdRegisteredEntryView *registeredEntry;
    unsigned int recordCount;
    unsigned int i;
    s32 registerIndex;
    s32 kind;
    s32 *registerCountField;
    s32 replacementIndex;
    s32 useReplacement;
    void *itemSource;
    s32 baseNameLength;
    s32 replacementSize;
    u8 *replacementDest;

    tableEntry = sourceTable->entries;
    gEventDesc.expectedIndexWord = sourceTable->headerWord;
    if (gEventDesc.streamCursor == 0) {
        ASSERT(!"not read", "XenoActorEvent_ReadItem.euc.c", 537);
    }
    cursor = gEventDesc.streamCursor;
    recordCount = ((ItemSourceIndex *)cursor)->count;
    if (recordCount != gEventDesc.expectedIndexWord) {
        /* JP: アイテム数が一致しません
         * EN: Item count does not match. */
        ASSERT_TEXT(
            !"\245\242\245\244\245\306\245\340\277\364\244\254\260\354\303\327\244\267\244\336\244\273\244\363",
            "!\"\245\242\245\244\245\306\245\340\277\364\244\254\260\354\303\327\244\267\244\336\244\273\244\363\"",
            "XenoActorEvent_ReadItem.euc.c", 543);
    }
    gEventDesc.itemStatus = x3_xenoActorEventGetStatus45C();
    for (i = 0; i < recordCount; i++) {
        indexBlock = (ItemSourceIndex *)cursor;
        record = &indexBlock->records[i];
        registerCountField = &tableEntry->registerCount;
        kind = record->kind;
        if (kind == 1) {
            x3_xevResourceEntriesRegister(cursor, record, *registerCountField);
        } else if (kind == 2) {
            useReplacement = 0;
            replacementIndex = 0;
            if ((x3_gGameLoopRuntimeStorage.flags & 0x1000000) != 0) {
                replacementIndex = x3_xevResourceExtensionIndex(tableEntry);
                if (replacementIndex >= 0) {
                    useReplacement = x3_itemHeldOrWornTest(x3_gItemSourceReplaceRollKind[replacementIndex]) != 0;
                }
            }
            if (useReplacement) {
                baseNameLength =
                    strlen((u8 *)x3_gItemSourceReplacementNames[x3_gItemSourceReplacementGroup[replacementIndex]]);
                strcpy(replacementName, x3_gItemSourceReplacementNames[x3_gItemSourceReplacementGroup[replacementIndex]]);
                replacementName[baseNameLength] = '.';
                replacementName[baseNameLength + 1] = 'c';
                replacementName[baseNameLength + 2] = 'h';
                replacementName[baseNameLength + 3] = 'r';
                replacementName[baseNameLength + 4] = 0;
                replacementSize = x3_xglCdGetFileSize((u8 *)replacementName);
                if (replacementSize > 0) {
                    replacementDest = cursor + record->firstRel;
                    x3_xglCdReadFile((u8 *)replacementName, ITEM_SCRATCH_BUFFER, 0, 0);
                    memcpy(replacementDest, ITEM_SCRATCH_BUFFER, replacementSize);
                    for (registerIndex = 0; registerIndex < *registerCountField; registerIndex++) {
                        registeredEntry = ((CdRegisteredEntryView * (*)()) x3_eventActorRegister)();
                        x3_itemLinksLoadFromChr(registeredEntry, replacementDest);
                        x3_XenoActorRebuildBuffers(registeredEntry);
                        registeredEntry->unk_9C = 0;
                    }
                }
            } else {
                x3_xevResourceEntriesRegister(cursor, record, *registerCountField);
            }
        } else if (kind == 3) {
            x3_xenoActorEventRegisterEffect(cursor, record, tableEntry);
        } else if (kind != 4) {
            if (kind == 0) {
                /* JP: 不正なコンバートが行われました
                 * EN: Invalid conversion was performed. */
                ASSERT_TEXT(!"\311\324\300\265\244\312\245\263\245\363\245\320\241\274\245\310\244\254\271\324\244\357"
                             "\244\354\244\336\244\267\244\277",
                            "!\"\311\324\300\265\244\312\245\263\245\363\245\320\241\274\245\310\244\254\271\324\244"
                            "\357\244\354\244\336\244\267\244\277\"",
                            "XenoActorEvent_ReadItem.euc.c", 635);
            } else {
                /* JP: パッキングデータが壊れています
                 * EN: Packing data is corrupted. */
                ASSERT_TEXT(!"\245\321\245\303\245\255\245\363\245\260\245\307\241\274\245\277\244\254\262\365\244\354"
                             "\244\306\244\244\244\336\244\271",
                            "!\"\245\321\245\303\245\255\245\363\245\260\245\307\241\274\245\277\244\254\262\365\244"
                            "\354\244\306\244\244\244\336\244\271\"",
                            "XenoActorEvent_ReadItem.euc.c", 640);
            }
        }
        tableEntry++;
    }
    i = 0;
    while (i < gEventDesc.itemSourceCount) {
        itemSource = gEventDesc.itemSourcePointers[i];
        x3_xenoActorMatrixTableLoad(itemSource, i);
        i++;
    }
    return selectorMode;
}

const char x3_itemWeaponPathPrefix[8] = "mdl/wpn";

struct CdLoadBlocks {
    u8 *pxyBlock;
    u8 *txyBlock;
    u8 *unk_08;
    u8 unk_0C[0x10 - 0x0C];
    u8 *unk_10;
    u8 unk_14[0x28 - 0x14];
    u8 *chrBlock;
    u8 *unk_2C;
    u8 unk_30[0x3C - 0x30];
};

extern char x3_gItemNamePrefixE3Text[];

/*
 * Loads one item file named by path from the disc into cursor, then registers linkEntryCount entries
 * for it. A name that matches gItemNamePrefixE3Text, or whose base has "_B0" at offset 3, loads a .pxy and a .txy
 * block; a name that matches itemWeaponPathPrefix ("mdl/wpn") loads a .wpn file; other names load a .chr file.
 * Returns the next 64-byte aligned position.
 */
u8 *x3_xevResourceFileLoad(u8 *cursor, char *path, s32 linkEntryCount) {
    struct CdLoadBlocks loadedBlocks;
    u8 *startCursor;
    char *scan;
    char *baseName;
    s32 pathLen;
    s32 fileSize;
    s32 i;
    CdRegisteredEntry *resourceEntry;
    char *extByte1;
    char *extByte2;
    char *extByte3;

    startCursor = cursor;
    pathLen = strlen((u8 *)path);
    scan = path;
    while (*scan != '\0') {
        scan++;
    }
    while (*scan != '/' && scan != path) {
        scan--;
    }
    baseName = (*scan == '/') ? scan + 1 : path;
    memset(&loadedBlocks, 0, sizeof(loadedBlocks));
    if (stringFindSubstring(path, x3_gItemNamePrefixE3Text) != 0 ||
        (baseName[3] == '_' && baseName[4] == 'B' && baseName[5] == '0')) {
        path[pathLen] = '.';
        extByte1 = path + pathLen + 1;
        extByte2 = path + pathLen + 2;
        extByte3 = path + pathLen + 3;
        *extByte1 = 'p';
        *extByte2 = 'x';
        *extByte3 = 'y';
        path[pathLen + 4] = '\0';
        fileSize = x3_xglCdGetFileSize((u8 *)path);
        if (fileSize > 0) {
            x3_xglCdReadFile((u8 *)path, cursor, 0, 0);
            loadedBlocks.pxyBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
        *extByte1 = 't';
        *extByte2 = 'x';
        *extByte3 = 'y';
        fileSize = x3_xglCdGetFileSize((u8 *)path);
        if (fileSize > 0) {
            x3_xglCdReadFile((u8 *)path, cursor, 0, 0);
            loadedBlocks.txyBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
    } else {
        if (stringFindSubstring(path, x3_itemWeaponPathPrefix) != 0) {
            path[pathLen] = '.';
            path[pathLen + 1] = 'w';
            path[pathLen + 2] = 'p';
            path[pathLen + 3] = 'n';
            path[pathLen + 4] = '\0';
        } else {
            path[pathLen] = '.';
            path[pathLen + 1] = 'c';
            path[pathLen + 2] = 'h';
            path[pathLen + 3] = 'r';
            path[pathLen + 4] = '\0';
        }
        fileSize = x3_xglCdGetFileSize((u8 *)path);
        if (fileSize > 0) {
            x3_xglCdReadFile((u8 *)path, cursor, 0, 0);
            loadedBlocks.chrBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
    }

    if (loadedBlocks.chrBlock != 0) {
        gEventDesc.optionalStreamBytes += cursor - startCursor;
    } else {
        gEventDesc.primaryStreamBytes += cursor - startCursor;
    }

    if (loadedBlocks.chrBlock != 0) {
        for (i = 0; i < linkEntryCount; i++) {
            resourceEntry = x3_eventActorRegister();
            x3_itemLinksLoadFromChr(resourceEntry, loadedBlocks.chrBlock);
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->unk_9C = 0;
        }
    } else if (linkEntryCount > 0) {
        i = linkEntryCount;
        do {
            i--;
            resourceEntry = x3_eventActorRegister();
            resourceEntry->resolvedFirstLink = loadedBlocks.pxyBlock;
            resourceEntry->resolvedSecondLink = loadedBlocks.txyBlock;
            resourceEntry->resolvedThirdLink = loadedBlocks.unk_08;
            resourceEntry->resolvedFifthLink = loadedBlocks.unk_10;
            resourceEntry->resolvedFourthLink = loadedBlocks.unk_2C;
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->unk_9C = 0;
        } while (i != 0);
    }
    return cursor;
}

typedef struct EventResourceFile {
    char name[0x20];
    u32 actorCount; /* the number of actors that share the resource */
} EventResourceFile;

/* An event resource list: the file count, then the resource files from +0x10 (event resources, not game items). */
typedef struct EventResourceList {
    u32 count;
    u8 unmodeled_04[0x0C];
    EventResourceFile files[1];
} EventResourceList;

s32 x3_xevModeLooseFiles(void);
void x3_xenoActorEventLoadEffectCd(EventResourceFile *file, s32 *state);
void x3_xenoActorEventLoadEffectFile(EventResourceFile *file, s32 *state);

/*
 * Loads the resource files of an event resource list: CM_* and PS2* files are skipped; the e/c/p actor files
 * ("?e???_*") go through xenoActorEventLoadEffectCd or xenoActorEventLoadEffectFile; the others come from the disc or
 * from the host directory. Then xenoActorMatrixTableLoad runs on every loaded item source. Returns the next disc
 * position.
 */
s32 x3_xevResourceListLoad(s32 diskPosition, EventResourceList *eventList) {
    EventResourceFile *file;
    u32 i;

    gEventDesc.expectedIndexWord = eventList->count;
    file = eventList->files;
    for (i = 0; i < eventList->count; i++) {
        char hostPath[128] = "host0:/home/xeno/work/EV_EP3/VCD/";

        char *fileName = file->name;
        u32 *fileSize = &file->actorCount;

        if (fileName[0] == 'C' && fileName[1] == 'M' && fileName[2] == '_') {
        } else if (fileName[0] == 'P' && fileName[1] == 'S' && fileName[2] == '2') {
        } else if ((fileName[0] == 'e' || fileName[0] == 'c' || fileName[0] == 'p') && fileName[1] == 'e' &&
                   fileName[5] == '_') {
            if (x3_xevModeLooseFiles()) {
                x3_xenoActorEventLoadEffectCd(file, &diskPosition);
            } else {
                x3_xenoActorEventLoadEffectFile(file, &diskPosition);
            }
            file++;
            gEventDesc.loadedBytes += *fileSize;
            continue;
        } else if (x3_xevModeLooseFiles()) {
            diskPosition = x3_xevResourceFileLoad(diskPosition, file->name, *fileSize);
        } else {
            strcat(hostPath, file->name);
            diskPosition = x3_xevResourceLoadLinked(diskPosition, hostPath, *fileSize);
        }
        file++;
    }
    for (i = 0; i < eventList->count; i++) {
        x3_xenoActorMatrixTableLoad(gEventDesc.itemSourcePointers[i], i);
    }
    return diskPosition;
}

s32 x3_gItemSourceReplacementGroup[30] = {
    0, 1, 2, 3, 4, 5, 6, 6, 7, 7, 7, 7, 8, 9, 10, 10, 10, 11, 11, 11, 12, 13, 14, 14, 14, 15, 15, 16, 16, -1,
};

s32 x3_gItemSourceReplaceRollKind[30] = {
    6, 6, 2, 2, 7, 7, 5, 5, 5, 5, 5, 5, 3, 3, 1, 1, 1, 1, 1, 1, 4, 4, 10, 10, 10, 10, 10, 5, 5, -1,
};

const char *x3_itemSourceExtensions[30] = {
    x3_gItemModelPathChaos00,   x3_gItemModelPathChaosH00,  x3_gItemModelPathJin00,
    x3_gItemModelPathJinH00,    x3_gItemModelPathJr00,      x3_gItemModelPathJrH00,
    x3_gItemModelPathKosmos00,  x3_gItemModelPathKosmos04,  x3_gItemModelPathKosmosH00,
    x3_gItemModelPathKosmosH01, x3_gItemModelPathKosmosH04, x3_gItemModelPathKosmosH05,
    x3_gItemModelPathMomo00,    x3_gItemModelPathMomoH00,   x3_gItemModelPathShion00,
    x3_gItemModelPathShion03,   x3_gItemModelPathShion05,   x3_gItemModelPathShionH00,
    x3_gItemModelPathShionH03,  x3_gItemModelPathShionH05,  x3_gItemModelPathZiggy00,
    x3_gItemModelPathZiggyH00,  x3_gItemModelPathAllen00,   x3_gItemModelPathAllen01,
    x3_gItemModelPathAllen02,   x3_gItemModelPathAllenH00,  x3_gItemModelPathAllenH02,
    x3_gItemModelPathKosmos01,  x3_gItemModelPathKosmos05,  0,
};

const char *x3_gItemSourceReplacementNames[18] = {
    x3_gItemModelPathChaos01,  x3_gItemModelPathChaosH01,  x3_gItemModelPathJin02,
    x3_gItemModelPathJinH02,   x3_gItemModelPathJr02,      x3_gItemModelPathJrH02,
    x3_gItemModelPathKosmos07, x3_gItemModelPathKosmosH07, x3_gItemModelPathMomo01,
    x3_gItemModelPathMomoH01,  x3_gItemModelPathShion06,   x3_gItemModelPathShionH06,
    x3_gItemModelPathZiggy01,  x3_gItemModelPathZiggyH01,  x3_gItemModelPathAllen03,
    x3_gItemModelPathAllenH03, x3_gItemModelPathKosmos18,  0,
};

char x3_gItemNamePrefixE3Text[4] = "E3_";
