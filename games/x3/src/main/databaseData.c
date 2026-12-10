#include "common.h"

#include "main/xc_decode.h"
#include "main/databaseContext.h"
#include "main/memPool.h"
#include "x3_original_defect.h"
#include "x3_memory.h"
#include "main/xglCdReadQueue.h"

extern unsigned char x3_gModelViewerSeenFlags[];
extern unsigned char x3_gSegmentDoorStates[];

/* Clears the three Database flag tables: the entry flags (gDatabaseEntryFlags, 0x200 bytes), the Segment File door
 * state bytes (gSegmentDoorStates, 15 bytes) and the model viewer seen flags (gModelViewerSeenFlags, 0x100 bytes). */
void x3_databaseFlagsClear(void) {
    memset(x3_gDatabaseEntryFlags, 0, 0x200);
    memset(x3_gSegmentDoorStates, 0, 0xF);
    memset(x3_gModelViewerSeenFlags, 0, 0x100);
}

/* Returns word wordPosition of a table of 32-bit words. */
s32 x3_tableGetWord(const void *indexedWords, s32 wordPosition) {
    return ((const s32 *)indexedWords)[wordPosition];
}

/* Returns the address of entry entryNumber of indexedOffsets (the table holds byte offsets from itself), or null when
 * that offset is empty. The tables are files that stay as loaded, and this accessor adds the base. */
const char *x3_tableResolveEntry(const void *indexedOffsets, s32 entryNumber) {
    s32 resolvedOffset;

    resolvedOffset = ((const s32 *)indexedOffsets)[entryNumber];
    if (resolvedOffset == 0) {
        return 0;
    }
    return (const char *)indexedOffsets + resolvedOffset;
}

/* Clears the Database context block. */
void x3_databaseContextClear(DatabaseContext *context) {
    memset(context, 0, sizeof(*context));
}

/* Stores workAreaSelector (which Database list is shown) in the context; databaseDataLoad reads it to choose the data
 * file. */
void x3_databaseContextSetList(DatabaseContext *context, s32 workAreaSelector) {
    context->workAreaSelector = workAreaSelector;
}

/* Keeps a copy of the three cursor records of the context (the bank, the category cursor and the entry cursor). */
void x3_databaseSavedRecordsSave(DatabaseContext *context) {
    context->saved = context->cursors;
}

/* Copies the kept cursor records back: the inverse of databaseSavedRecordsSave. */
void x3_databaseSavedRecordsRestore(DatabaseContext *context) {
    context->cursors = context->saved;
}

/* The text table is a file of 400 bytes in the original's declaration and 0x800 in what it clears. */
static unsigned char gDatabaseTextTable[0x800];

/* Loads the Database text table into gDatabaseTextTable with file key 0x09000006, then waits for the queue. */
void x3_databaseTextLoad(void) {
    XcLoadCommand commandBlock;

    memset(gDatabaseTextTable, 0, sizeof(gDatabaseTextTable));
    x3_xcBlockClear(&commandBlock);
    commandBlock.buffer = gDatabaseTextTable;
    commandBlock.key = 0x09000006;
    x3_xcLoadFile(&commandBlock);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

/* Returns text textIndex of the Database text table in gDatabaseTextTable (word 1 holds the offset of the text
 * sub-table). */
const char *x3_databaseTextGet(s32 textIndex) {
    s32 textTableOffset;
    textTableOffset = x3_tableGetWord(gDatabaseTextTable, 1);
    return x3_tableResolveEntry(&gDatabaseTextTable[textTableOffset], textIndex);
}

#define DATABASE_DATA_SIZE 0x80000
static u8 *gDatabaseDataBlock;

/* Allocates the 0x80000-byte Database data block (gDatabaseDataBlock) from the memory pool. */
void x3_databaseDataAlloc(void) {
    gDatabaseDataBlock = x3_memPoolAlloc(DATABASE_DATA_SIZE);
}

/* Clears the Database data block and loads the data file into it: key 0x09000007 (workAreaSelector 0) or 0x09000008
 * (other list), then waits for the queue. */
void x3_databaseDataLoad(DatabaseContext *context) {
    XcLoadCommand commandBlock;

    memset(gDatabaseDataBlock, 0, DATABASE_DATA_SIZE);
    x3_xcBlockClear(&commandBlock);
    if (context->workAreaSelector == 0) {
        commandBlock.key = 0x09000007;
    } else {
        commandBlock.key = 0x09000008;
    }
    commandBlock.buffer = gDatabaseDataBlock;
    x3_xcLoadFile(&commandBlock);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

/* The bank offsets sit at the odd words 1, 3, 5, ... of the data block after the bank count. */
static void databaseBankOffsets(s32 *bankRecordOffsets, s32 bankCount) {
    s32 i;

    for (i = 0; i < bankCount && i < 32; i++) {
        bankRecordOffsets[i] = x3_tableGetWord(gDatabaseDataBlock, 2 * i + 1);
    }
}

void x3_databaseBankScan(DatabaseContext *block, s32 bufferOffset, s32 unused, s32 slot);

/* Rescans the Database data block: each bank (databaseBankScan) with its entry counts, unlocked counts and percentage,
 * the list of banks with an unlocked entry, the total percentage, and at 100% the completion bits in
 * gDatabaseEntryFlags[0]. */
void x3_databaseBanksRescan(DatabaseContext *context) {
    s32 bankRecordOffsets[32];
    s32 i;
    s32 listedSlotCount;
    s32 recordsBeforeSlot;
    s32 placedSoFar;
    s32 placedPercent;

    i = 0;
    context->bankCount = x3_tableGetWord(gDatabaseDataBlock, 0);
    if (context->bankCount > DATABASE_BANK_MAX) {
        /* B7: a data file with more banks than the context holds, the original wrote past its tables */
        X3_ORIGINAL_DEFECT(B7, "the Database data file lists more banks than the context holds");
        context->bankCount = DATABASE_BANK_MAX;
    }
    databaseBankOffsets(bankRecordOffsets, context->bankCount);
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
    if (context->scriptRecordTotal == 0) {
        /* B7: a data file without records, the original divided by zero */
        X3_ORIGINAL_DEFECT(B7, "the Database data file has no records");
        context->scriptRecordTotal = 1;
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

/* Gives the Database data block back to the memory pool. */
void x3_databaseDataFree(void) {
    x3_memPoolFree(gDatabaseDataBlock);
    gDatabaseDataBlock = 0;
}

extern s32 x3_storyProgressOrClearGet(void);

/* Scans one DBF bank of the Database data block: for every entry record it compares the story progress with the three
 * tier thresholds, updates the entry flags in gDatabaseEntryFlags and the unlock tables in block, and writes the
 * summary of bankSlots[slot]. */
void x3_databaseBankScan(DatabaseContext *block, s32 bufferOffset, s32 unused, s32 slot) {
    s32 recordCount = 0;
    const char *bankBytes = (const char *)gDatabaseDataBlock + bufferOffset;
    const char *keyWord = 0;
    DatabaseBank *bank = &block->bankSlots[slot];
    s32 placed = 0;

    (void)unused;
    bank->enabled = 0;
    for (;;) {
        const char *bankRecordBytes = bankBytes + 208 * recordCount;
        s32 wordBase = 13 * recordCount;
        s32 index;
        s32 done;
        s32 tier;

        if (bankRecordBytes[0] != 'D' || bankRecordBytes[1] != 'B' || bankRecordBytes[2] != 'F') {
            break;
        }
        index = x3_tableGetWord(bankBytes, wordBase * 4 + 1);
        if (index < 0 || index >= DATABASE_ENTRY_MAX) {
            /* B7: an entry number beyond the flag table, the original wrote past its tables */
            X3_ORIGINAL_DEFECT(B7, "a Database record names an entry number beyond the flag table");
            recordCount++;
            continue;
        }
        block->recordPlacements[index].slot = slot;
        block->recordPlacements[index].index = recordCount;
        if (recordCount == 0) {
            keyWord = x3_tableResolveEntry(bankBytes, 3);
        }
        done = 0;
        for (tier = 0; tier < 3; tier++) {
            s32 limit = x3_tableGetWord(bankBytes, wordBase * 4 + 15 + tier);

            if (limit >= 0) {
                if (x3_storyProgressOrClearGet() >= limit) {
                    unsigned int flagBit = 2 << tier;

                    if ((x3_gDatabaseEntryFlags[index] & flagBit) == 0) {
                        x3_gDatabaseEntryFlags[index] |= flagBit;
                        if ((x3_gDatabaseEntryFlags[index] & 1) == 0) {
                            x3_gDatabaseEntryFlags[index] |= 1;
                        }
                    }
                    if (done == 0) {
                        block->flagPlacements[index].slot = slot;
                        block->flagPlacements[index].index = placed;
                        block->placedRecords[block->placedTotal + placed] = index;
                        done = 1;
                        placed++;
                    }
                    if ((x3_gDatabaseEntryFlags[index] & 1) != 0) {
                        bank->enabled = 1;
                    }
                } else if (limit == 0x200) {
                    if ((x3_gDatabaseEntryFlags[index] & 0xE) != 0) {
                        if (done == 0) {
                            block->flagPlacements[index].slot = slot;
                            block->flagPlacements[index].index = placed;
                            block->placedRecords[block->placedTotal + placed] = index;
                            done = 1;
                            placed++;
                        }
                        if ((x3_gDatabaseEntryFlags[index] & 1) != 0) {
                            bank->enabled = 1;
                        }
                    }
                }
            } else if (recordCount > 0) {
                if ((x3_gDatabaseEntryFlags[index] & 0xE) != 0) {
                    x3_gDatabaseEntryFlags[index] |= 0x10;
                }
            }
        }
        recordCount++;
    }
    bank->scriptRecordCount = recordCount;
    bank->placedCount = placed;
    bank->entryRow = 0;
    bank->entryPosition = 0;
    bank->windowStart = 0;
    bank->titleText = keyWord;
}

/* Returns the address of the Database data block. */
void *x3_databaseDataGet(void) {
    return gDatabaseDataBlock;
}

/* Copies the DBF record number entry (52 words per record) of bank into record. Returns 0 when the magic is not DBF.
 * The words that the file holds as offsets become pointers into the data block. */
s32 x3_databaseRecordLoad(DatabaseRecord *record, s32 bank, s32 entry) {
    s32 bankRecordOffsets[32];
    const char *dbfRecord;
    s32 bankCount;
    s32 w;
    s32 k;
    s32 *links = &record->links[0][0];

    bankCount = x3_tableGetWord(gDatabaseDataBlock, 0);
    databaseBankOffsets(bankRecordOffsets, bankCount);
    if (bank < 0 || bank >= bankCount || bank >= 32) {
        /* B7: a bank number outside the data file's banks, the original read an unset offset */
        X3_ORIGINAL_DEFECT(B7, "a Database record was asked for in a bank the data file does not hold");
        return 0;
    }
    dbfRecord = (const char *)gDatabaseDataBlock + bankRecordOffsets[bank];
    w = 52 * entry + 1;
    if (dbfRecord[0] != 'D' || dbfRecord[1] != 'B' || dbfRecord[2] != 'F') {
        return 0;
    }
    memcpy(record->magic, dbfRecord, 4);
    record->entryNumber = x3_tableGetWord(dbfRecord, w);
    record->kind = x3_tableGetWord(dbfRecord, w + 1);
    record->labelText = x3_tableResolveEntry(dbfRecord, w + 2);
    record->unk_10 = x3_tableGetWord(dbfRecord, w + 3);
    record->nameText = x3_tableResolveEntry(dbfRecord, w + 4);
    record->unk_18 = x3_tableGetWord(dbfRecord, w + 5);
    record->unk_1C = x3_tableGetWord(dbfRecord, w + 6);
    record->unk_20 = x3_tableGetWord(dbfRecord, w + 7);
    for (k = 0; k < 3; k++) {
        record->shortText[k] = x3_tableResolveEntry(dbfRecord, w + 8 + 2 * k);
        record->longText[k] = x3_tableResolveEntry(dbfRecord, w + 9 + 2 * k);
    }
    /* PORT: the Save Points tutorial entry names the console memory card; splice out that clause
     * while keeping the original's button glyph bytes intact. */
    if (record->longText[0] != 0 && strstr(record->longText[0], "memory card (8MB)") != 0) {
        const char *onA = strstr(record->longText[0], " on a");
        const char *byPress = onA != 0 ? strstr(onA, "by pressing") : 0;

        if (onA != 0 && byPress != 0) {
            static char savePointsPcText[512];
            size_t prefixLen = (size_t)(onA - record->longText[0]);
            size_t suffixLen = strlen(byPress);

            if (prefixLen + 1 + suffixLen < sizeof(savePointsPcText)) {
                memcpy(savePointsPcText, record->longText[0], prefixLen);
                savePointsPcText[prefixLen] = ' ';
                memcpy(savePointsPcText + prefixLen + 1, byPress, suffixLen + 1);
                record->longText[0] = savePointsPcText;
            }
        }
    }
    /* The thresholds, then the link slots tier by tier: the file stores the first tier of the ten links, then the
       second, then the third. */
    record->thresholdBase = x3_tableGetWord(dbfRecord, w + 14);
    record->thresholdMid = x3_tableGetWord(dbfRecord, w + 15);
    record->thresholdHigh = x3_tableGetWord(dbfRecord, w + 16);
    w += 17;
    for (k = 0; k < 3; k++) {
        s32 link;

        for (link = 1; link <= 10; link++) {
            links[link * 3 + k] = x3_tableGetWord(dbfRecord, w++);
        }
    }
    record->unk_C0 = x3_tableGetWord(dbfRecord, w++);
    record->unk_C4 = x3_tableGetWord(dbfRecord, w);
    return 1;
}

/* Empty callback: does nothing. */
void x3_databaseIdleNoop(void) {}
