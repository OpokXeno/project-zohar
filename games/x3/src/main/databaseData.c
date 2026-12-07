#include "common.h"

typedef unsigned char u8;

typedef int s32;

#include "main/xc_decode.h"

extern unsigned char x3_gDatabaseEntryFlags[];
extern unsigned char x3_gModelViewerSeenFlags[];
extern unsigned char x3_gSegmentDoorStates[];

typedef struct DatabaseSavedRecord {
    s32 word[3];
} DatabaseSavedRecord;

/* The Database context block (0x1DC4 bytes): six saved records at +0x44C and the workAreaSelector word at +0x1DBC.
 * databaseSavedRecordsSave and databaseSavedRecordsRestore move the first three records to the last three and back. */
typedef struct DatabaseContext {
    u8 unmodeled_000[0x44C];
    DatabaseSavedRecord savedRecords[6];
    u8 unmodeled_494[0x1928];
    s32 workAreaSelector;
} DatabaseContext;

/* Clears the three Database flag tables: the entry flags (gDatabaseEntryFlags, 0x200 bytes), the Segment File door
 * state bytes (gSegmentDoorStates, 15 bytes) and the model viewer seen flags (gModelViewerSeenFlags, 0x100 bytes). */
void x3_databaseFlagsClear(void) {
    memset(x3_gDatabaseEntryFlags, 0, 0x200);
    memset(x3_gSegmentDoorStates, 0, 0xF);
    memset(x3_gModelViewerSeenFlags, 0, 0x100);
}

/* Returns word wordPosition of a table of 32-bit words. */
s32 x3_tableGetWord(s32 *indexedWords, s32 wordPosition) {
    return indexedWords[wordPosition];
}

/* Returns the address of entry entryNumber of indexedOffsets (the table holds byte offsets from itself), or 0 when
 * that offset is empty. */
s32 x3_tableResolveEntry(void *indexedOffsets, s32 entryNumber) {
    s32 resolvedOffset;

    resolvedOffset = ((s32 *)indexedOffsets)[entryNumber];
    if (resolvedOffset == 0) {
        return 0;
    }
    return (s32)indexedOffsets + resolvedOffset;
}

/* Clears the 0x1DC4-byte Database context block. */
void x3_databaseContextClear(void *context) {
    memset(context, 0, 0x1DC4);
}

/* Stores workAreaSelector (which Database list is shown) in the context; databaseDataLoad reads it to choose the data
 * file. */
void x3_databaseContextSetList(DatabaseContext *context, s32 workAreaSelector) {
    context->workAreaSelector = workAreaSelector;
}

/* Copies saved records 0..2 to 3..5 (record 1 to 4, 0 to 3, 2 to 5). */
void x3_databaseSavedRecordsSave(DatabaseContext *context) {
    context->savedRecords[4] = context->savedRecords[1];
    context->savedRecords[3] = context->savedRecords[0];
    context->savedRecords[5] = context->savedRecords[2];
}

/* Copies saved records 3..5 back to 0..2: the inverse of databaseSavedRecordsSave. */
void x3_databaseSavedRecordsRestore(DatabaseContext *context) {
    context->savedRecords[1] = context->savedRecords[4];
    context->savedRecords[0] = context->savedRecords[3];
    context->savedRecords[2] = context->savedRecords[5];
}

static unsigned char gDatabaseTextTable[400];
void x3_xglCdWaitQueueDrain();

/* Loads the Database text table into gDatabaseTextTable with file key 0x09000006, then waits for the queue.
 * The array is declared 400 bytes but the function clears 0x800 bytes first. Nothing here talks to the IOP. */
void x3_databaseTextLoad(void) {
    XcLoadCommand commandBlock;

    memset(gDatabaseTextTable, 0, 0x800);
    x3_xcBlockClear(&commandBlock);
    commandBlock.buffer = gDatabaseTextTable;
    commandBlock.key = 0x09000006;
    x3_xcLoadFile(&commandBlock);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

s32 x3_tableGetWord(s32 *indexedWords, s32 wordPosition);

/* Returns text textIndex of the Database text table in gDatabaseTextTable (word 1 holds the offset of the text
 * sub-table). */
s32 x3_databaseTextGet(s32 textIndex) {
    extern s32 x3_tableResolveEntry();
    s32 textTableOffset;
    textTableOffset = x3_tableGetWord((s32 *)gDatabaseTextTable, 1);
    return x3_tableResolveEntry(&gDatabaseTextTable[textTableOffset], textIndex);
}

static s32 gDatabaseDataBlock;
s32 x3_memPoolAlloc(s32);

/* Allocates the 0x80000-byte Database data block (gDatabaseDataBlock) from the memory pool. */
void x3_databaseDataAlloc(void) {
    gDatabaseDataBlock = x3_memPoolAlloc(0x80000);
}

/* Clears the Database data block and loads the data file into it: key 0x09000007 (workAreaSelector 0) or 0x09000008
 * (other list), then waits for the queue. */
void x3_databaseDataLoad(DatabaseContext *context) {
    XcLoadCommand commandBlock;

    memset((void *)gDatabaseDataBlock, 0, 0x80000);
    x3_xcBlockClear(&commandBlock);
    if (context->workAreaSelector == 0) {
        commandBlock.key = 0x09000007;
    } else {
        commandBlock.key = 0x09000008;
    }
    commandBlock.buffer = (void *)gDatabaseDataBlock;
    x3_xcLoadFile(&commandBlock);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

typedef struct DatabaseBank {
    s32 keyWord;
    s32 placedBefore;
    s32 unmodeled_08[3];
    s32 scriptRecordCount;
    s32 placedCount;
    s32 percent;
    s32 enabled;
} DatabaseBank;

typedef struct DatabasePlacement {
    short slot;
    short index;
} DatabasePlacement;

typedef struct DatabaseScanContext {
    s32 percent;
    s32 bankCount;
    s32 listedSlotCount;
    s32 scriptRecordTotal;
    s32 placedTotal;
    DatabaseBank bankSlots[30];
    u8 unmodeled_44C[0x54];
    s32 listedSlots[30];
    DatabasePlacement recordPlacements[512];
    DatabasePlacement flagPlacements[512];
    s32 placedRecords[512];
} DatabaseScanContext;

void x3_databaseBankScan(DatabaseScanContext *block, s32 bufferOffset, s32 unused, s32 slot);

/* Rescans the Database data block: each bank (databaseBankScan) with its entry counts, unlocked counts and percentage,
 * the list of banks with an unlocked entry, the total percentage, and at 100% the completion bits in
 * gDatabaseEntryFlags[0]. */
void x3_databaseBanksRescan(DatabaseScanContext *context) {
    s32 bankRecordOffsets[32];
    s32 i;
    s32 listedSlotCount;
    s32 recordsBeforeSlot;
    s32 placedSoFar;
    s32 placedPercent;

    i = 0;
    context->bankCount = x3_tableGetWord((s32 *)gDatabaseDataBlock, 0);
    if (context->bankCount > 0) {
        do {
            bankRecordOffsets[i] = x3_tableGetWord((s32 *)gDatabaseDataBlock, 2 * i + 1);
            i++;
        } while (i < context->bankCount);
    }
    context->listedSlotCount = 0;
    context->placedTotal = 0;
    context->scriptRecordTotal = 0;
    recordsBeforeSlot = 0;
    placedSoFar = 0;
    listedSlotCount = 0;
    i = 0;
    if (context->bankCount > 0) {
        do {
            context->bankSlots[i].placedBefore = placedSoFar;
            x3_databaseBankScan(context, bankRecordOffsets[i], recordsBeforeSlot, i);
            placedSoFar += context->bankSlots[i].placedCount;
            recordsBeforeSlot += context->bankSlots[i].scriptRecordCount;
            context->scriptRecordTotal += context->bankSlots[i].scriptRecordCount;
            context->placedTotal += context->bankSlots[i].placedCount;
            if (context->bankSlots[i].scriptRecordCount > 0) {
                context->bankSlots[i].percent =
                    (100 * context->bankSlots[i].placedCount) / context->bankSlots[i].scriptRecordCount;
            }
            if (context->bankSlots[i].placedCount > 0) {
                context->listedSlots[listedSlotCount] = i;
                listedSlotCount++;
            }
            i++;
        } while (i < context->bankCount);
    }
    placedPercent = (100 * context->placedTotal) / context->scriptRecordTotal;
    context->listedSlotCount = listedSlotCount;
    context->percent = placedPercent;
    if (placedPercent == 100) {
        if ((x3_gDatabaseEntryFlags[0] & 2) == 0) {
            x3_gDatabaseEntryFlags[0] |= 3;
        }
        for (i = 1; i < context->scriptRecordTotal + 1 && (x3_gDatabaseEntryFlags[i] & 0x10) != 0; i++) {
        }
        if (i == context->scriptRecordTotal + 1) {
            x3_gDatabaseEntryFlags[0] |= 4;
        }
    }
}

s32 x3_memPoolFree(s32);

/* Gives the Database data block back to the memory pool. */
void x3_databaseDataFree(void) {
    x3_memPoolFree(gDatabaseDataBlock);
}

extern s32 x3_storyProgressOrClearGet(void);

/* Stores one word at scriptSlotBase + byteOffset inside a script slot record (raw layout write). */
static inline void seScriptSlotStoreWord(u8 *scriptSlotBase, s32 byteOffset, s32 value) {
    *(s32 *)(scriptSlotBase + byteOffset) = value;
}

/* Stores one pointer at scriptSlotBase + byteOffset inside a script slot record (raw layout write). */
static inline void seScriptSlotStorePtr(u8 *scriptSlotBase, s32 byteOffset, void *value) {
    *(void **)(scriptSlotBase + byteOffset) = value;
}

/* Scans one DBF bank of the Database data block: for every entry record it compares the story progress with the three
 * tier thresholds, updates the entry flags in gDatabaseEntryFlags and the unlock tables in block, and writes the
 * summary of bankSlots[slot]. */
void x3_databaseBankScan(DatabaseScanContext *block, s32 bufferOffset, s32 unused, s32 slot) {
    s32 recordCount;
    char *bankBytes;
    s32 keyWord;
    s32 slotByteOffset;
    char *recordStatusByte;
    s32 placed;
    s32 tier;
    s32 index;
    s32 limit;
    s32 flagValue;
    unsigned int flagBit;
    s32 done;
    s32 slotHeadOffset;
    s32 slotCountsOffset;
    u8 *enabledBasePtr;
    u8 *placedBasePtr;

    bankBytes = (char *)gDatabaseDataBlock + bufferOffset;
    slotByteOffset = slot * 36;
    {
        u8 *slotBasePtr;
        char *recordFlags;
        s32 enabledByteOffset;
        u8 *countBasePtr;
        char *bankRecordBytes;
        s32 wordBase;

        slotBasePtr = (u8 *)&block->bankCount;
        keyWord = 0;
        flagValue = slotByteOffset + 48;
        block->bankSlots[slot].enabled = 0;
        enabledByteOffset = flagValue;
        placed = 0;
        recordCount = 0;
        countBasePtr = (u8 *)&block->listedSlotCount;
        bankRecordBytes = bankBytes;
        wordBase = 0;
        goto scan;
        for (;;) {
            index = 0;
        scan:
            if (bankRecordBytes[0] != 'D' || bankRecordBytes[1] != 'B' || bankRecordBytes[2] != 'F') {
                goto finish;
            }
            index = x3_tableGetWord((s32 *)bankBytes, wordBase * 4 + 1);
            block->recordPlacements[index].slot = slot;
            block->recordPlacements[index].index = recordCount;
            if (recordCount == 0) {
                keyWord = x3_tableResolveEntry((s32)bankBytes, 3);
            }
            done = 0;
            tier = 0;
            enabledBasePtr = (u8 *)&block->bankCount;
            do {
                limit = x3_tableGetWord((s32 *)bankBytes, wordBase * 4 + 15 + tier);
                if (limit >= 0) {
                    flagValue = x3_storyProgressOrClearGet();
                    if (flagValue >= limit) {
                        recordStatusByte = (char *)&x3_gDatabaseEntryFlags[index];
                        flagBit = 2 << tier;
                        if ((*recordStatusByte & flagBit) == 0) {
                            *recordStatusByte |= flagBit;
                            if ((*recordStatusByte & 1) == 0) {
                                *recordStatusByte |= 1;
                            }
                        }
                        if (done == 0) {
                            block->flagPlacements[index].slot = slot;
                            block->flagPlacements[index].index = placed;
                            block->placedRecords[block->placedTotal + placed] = index;
                            done = 1;
                            placed++;
                        }
                        recordFlags = (char *)&x3_gDatabaseEntryFlags[index];
                        if ((*recordFlags & 1) != 0) {
                            seScriptSlotStoreWord(enabledBasePtr, enabledByteOffset, 1);
                        }
                    } else {
                        if (limit == 0x200) {
                            recordStatusByte = (char *)&x3_gDatabaseEntryFlags[index];
                            if ((*recordStatusByte & 0xE) != 0) {
                                if (done == 0) {
                                    block->flagPlacements[index].slot = slot;
                                    block->flagPlacements[index].index = placed;
                                    block->placedRecords[block->placedTotal + placed] = index;
                                    done = 1;
                                    placed++;
                                }
                                if ((*recordStatusByte & 1) != 0) {
                                    seScriptSlotStoreWord(enabledBasePtr, enabledByteOffset, 1);
                                }
                            }
                        }
                    }
                } else {
                    if (recordCount > 0) {
                        recordStatusByte = (char *)&x3_gDatabaseEntryFlags[index];
                        if ((*recordStatusByte & 0xE) != 0) {
                            *recordStatusByte |= 0x10;
                        }
                    }
                }
                tier++;
            } while (tier < 3);
            bankRecordBytes += 208;
            wordBase += 13;
            recordCount++;
        }
    finish:
        placedBasePtr = (u8 *)&block->scriptRecordTotal;
        slotCountsOffset = slot * 36 + 32;
        slotHeadOffset = slot * 36 + 16;
        {
            u8 *tailFirstBasePtr = (u8 *)&block->placedTotal;
            u8 *tailSecondBasePtr = (u8 *)&block->bankSlots[0].keyWord;

            seScriptSlotStoreWord(countBasePtr, slotCountsOffset, recordCount);
            seScriptSlotStoreWord(placedBasePtr, slotCountsOffset, placed);
            seScriptSlotStoreWord(placedBasePtr, slotHeadOffset, 0);
            seScriptSlotStorePtr(slotBasePtr, slotHeadOffset, (void *)keyWord);
            seScriptSlotStoreWord(tailFirstBasePtr, slotHeadOffset, 0);
            seScriptSlotStoreWord(tailSecondBasePtr, slotHeadOffset, 0);
        }
    }
}

/* Returns the address of the Database data block. */
s32 x3_databaseDataGet(void) {
    return gDatabaseDataBlock;
}

/* One 0xC8-byte Database entry record (DBF): the magic bytes, then 49 words. thresholdBase, thresholdMid and
 * thresholdHigh are the progress values that unlock tiers 1 to 3; the other words are not modelled yet. */
typedef struct DatabaseRecord {
    u8 magic[4];
    s32 unk_04;        /* +0x04 */
    s32 unk_08;        /* +0x08 */
    s32 unk_0C;        /* +0x0C: offset-table entry */
    s32 unk_10;        /* +0x10 */
    s32 unk_14;        /* +0x14: offset-table entry */
    s32 unk_18;        /* +0x18 */
    s32 unk_1C;        /* +0x1C */
    s32 unk_20;        /* +0x20 */
    s32 unk_24;        /* +0x24: offset-table entry */
    s32 unk_28;        /* +0x28: offset-table entry */
    s32 unk_2C;        /* +0x2C: offset-table entry */
    s32 unk_30;        /* +0x30: offset-table entry */
    s32 unk_34;        /* +0x34: offset-table entry */
    s32 unk_38;        /* +0x38: offset-table entry */
    s32 thresholdBase; /* +0x3C: threshold base */
    s32 thresholdMid;  /* +0x40: threshold mid */
    s32 thresholdHigh; /* +0x44: threshold high */
    s32 unk_48;        /* +0x48 */
    s32 unk_4C;        /* +0x4C */
    s32 unk_50;        /* +0x50 */
    s32 unk_54;        /* +0x54 */
    s32 unk_58;        /* +0x58 */
    s32 unk_5C;        /* +0x5C */
    s32 unk_60;        /* +0x60 */
    s32 unk_64;        /* +0x64 */
    s32 unk_68;        /* +0x68 */
    s32 unk_6C;        /* +0x6C */
    s32 unk_70;        /* +0x70 */
    s32 unk_74;        /* +0x74 */
    s32 unk_78;        /* +0x78 */
    s32 unk_7C;        /* +0x7C */
    s32 unk_80;        /* +0x80 */
    s32 unk_84;        /* +0x84 */
    s32 unk_88;        /* +0x88 */
    s32 unk_8C;        /* +0x8C */
    s32 unk_90;        /* +0x90 */
    s32 unk_94;        /* +0x94 */
    s32 unk_98;        /* +0x98 */
    s32 unk_9C;        /* +0x9C */
    s32 unk_A0;        /* +0xA0 */
    s32 unk_A4;        /* +0xA4 */
    s32 unk_A8;        /* +0xA8 */
    s32 unk_AC;        /* +0xAC */
    s32 unk_B0;        /* +0xB0 */
    s32 unk_B4;        /* +0xB4 */
    s32 unk_B8;        /* +0xB8 */
    s32 unk_BC;        /* +0xBC */
    s32 unk_C0;        /* +0xC0 */
    s32 unk_C4;        /* +0xC4 */
} DatabaseRecord;

/* Copies the DBF record number entry (52 words per record) of bank into record. Returns 0 when the magic is not DBF. */
s32 x3_databaseRecordLoad(DatabaseRecord *record, s32 bank, s32 entry) {
    s32 bankRecordOffsets[32];
    char *dbfRecord;
    s32 remaining;
    s32 dbfWordIndex;
    s32 loopIndex;
    s32 *offsetCursor;
    s32 bankCount;
    s32 fetchIndex;

    /* The bank offsets sit at the odd words 1, 3, 5, ... of the data block after the bank count. */
    bankCount = x3_tableGetWord((s32 *)gDatabaseDataBlock, 0);
    if (bankCount > 0) {
        remaining = bankCount;
        offsetCursor = bankRecordOffsets;
        loopIndex = 1;
        do {
            *offsetCursor = x3_tableGetWord((s32 *)gDatabaseDataBlock, loopIndex);
            loopIndex = loopIndex + 2;
            offsetCursor = offsetCursor + 1;
            remaining = remaining - 1;
        } while (remaining != 0);
    }
    dbfRecord = (char *)gDatabaseDataBlock + bankRecordOffsets[bank];
    dbfWordIndex = ((((entry << 1) + entry) << 2) + entry) << 2;
    if (dbfRecord[0] != 'D' || dbfRecord[1] != 'B' || dbfRecord[2] != 'F') {
        return 0;
    }
    record->magic[0] = dbfRecord[0];
    dbfWordIndex = dbfWordIndex + 1;
    fetchIndex = dbfWordIndex;
    dbfWordIndex = dbfWordIndex + 1;
    record->magic[1] = dbfRecord[1];
    record->magic[2] = dbfRecord[2];
    record->magic[3] = dbfRecord[3];
    record->unk_04 = x3_tableGetWord((s32 *)dbfRecord, fetchIndex);
    record->unk_08 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_0C = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_10 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_14 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_18 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_1C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_20 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_24 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_30 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_28 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_34 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_2C = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->unk_38 = x3_tableResolveEntry((s32)dbfRecord, dbfWordIndex++);
    record->thresholdBase = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->thresholdMid = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->thresholdHigh = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_48 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_54 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_60 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_6C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_78 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_84 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_90 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_9C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_A8 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_B4 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_4C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_58 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_64 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_70 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_7C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_88 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_94 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_A0 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_AC = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_B8 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_50 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_5C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_68 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_74 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_80 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_8C = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_98 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_A4 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_B0 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_BC = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_C0 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex++);
    record->unk_C4 = x3_tableGetWord((s32 *)dbfRecord, dbfWordIndex);
    return 1;
}

/* Empty callback: does nothing. */
void x3_databaseIdleNoop(void) {}

/* Resolves entry textIndex of the sub-table at word 0x3D of the data block; the result is not used (no caller). */
void x3_databaseSubTableLookup(s32 textIndex) {
    s32 textTableOffset;
    textTableOffset = x3_tableGetWord((s32 *)gDatabaseDataBlock, 0x3D);
    x3_tableResolveEntry(gDatabaseDataBlock + textTableOffset, textIndex);
}

static u8 sDatabaseDataUnreferencedBlock[0x670];