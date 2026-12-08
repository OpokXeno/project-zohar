/* header_harvest: hand-maintained (owner header of the Database screens: databaseData.c, databaseScreen.c, dbEntryList.c,
 * dbEntryViewer.c, and the category list that reads the same context). */
#ifndef INCLUDE_MAIN_DATABASECONTEXT_H
#define INCLUDE_MAIN_DATABASECONTEXT_H

#include "shared.h"

/* One Database entry record (DBF, 0xC8 bytes in the file's word table), copied by databaseRecordLoad. The words that the
 * file holds as offsets are resolved to real pointers into the data block, so the record is larger than the file's.
 * The words from +0x3C on are the entry numbers of the linked entries, three tiers per link (the first group is the
 * entry's own tier thresholds). */
typedef struct DatabaseRecord {
    u8 magic[4];
    s32 entryNumber; /* +0x04: the entry's flag index */
    s32 kind;        /* +0x08: 8 marks the long text page */
    const char *labelText; /* +0x0C */
    s32 unk_10;
    const char *nameText; /* +0x14: the name shown in the entry list */
    s32 unk_18;
    s32 unk_1C;
    s32 unk_20;
    const char *shortText[3]; /* +0x24: short text of tier 1 to 3 (the entry list) */
    const char *longText[3];  /* +0x30: long text of tier 1 to 3 (the entry viewer) */
    union {
        struct {
            s32 thresholdBase; /* +0x3C */
            s32 thresholdMid;  /* +0x40 */
            s32 thresholdHigh; /* +0x44 */
        };
        s32 links[11][3]; /* +0x3C: the link slots, tier by tier */
    };
    s32 unk_C0;
    s32 unk_C4;
} DatabaseRecord;

/* One bank (category) of the Database data block. */
typedef struct DatabaseBank {
    const char *titleText; /* the bank title text of the data block */
    s32 placedBefore;      /* entries placed in the banks before it */
    s32 entryRow;          /* the saved entry cursor of the bank: row, position, window start */
    s32 entryPosition;
    s32 windowStart;
    s32 scriptRecordCount; /* records in the bank */
    s32 placedCount;       /* records shown (unlocked) */
    s32 percent;
    s32 enabled;
} DatabaseBank;

/* The bank and the index in the bank of one entry number. */
typedef struct DatabasePlacement {
    s16 slot;
    s16 index;
} DatabasePlacement;

/* The cursor words of the context: the bank, the category list cursor and the entry list cursor. */
typedef struct DatabaseCursors {
    s32 currentBank;
    s32 tableIndex;
    s32 unmodeled_08;
    s32 categoryRow;
    s32 categoryPosition;
    s32 categoryWindowStart;
    s32 entryRow;
    s32 entryPosition;
    s32 windowStart;
} DatabaseCursors;

#define DATABASE_BANK_MAX 30
#define DATABASE_ENTRY_MAX 512

/* The Database context: one object shared by the screen, the category list, the entry list and the entry viewer. */
typedef struct DatabaseContext {
    s32 percent;
    s32 bankCount;
    s32 listedSlotCount; /* banks with an unlocked entry */
    s32 scriptRecordTotal;
    s32 placedTotal;
    DatabaseBank bankSlots[DATABASE_BANK_MAX];
    DatabaseCursors cursors;
    DatabaseCursors saved; /* the copy databaseSavedRecordsSave keeps */
    const char *helpText;
    const char *entryName;
    s32 enabled;
    s32 listedSlots[DATABASE_BANK_MAX];
    DatabasePlacement recordPlacements[DATABASE_ENTRY_MAX];
    DatabasePlacement flagPlacements[DATABASE_ENTRY_MAX];
    s32 placedRecords[542];
    s32 historyDepth;
    s32 history[10];
    s32 workAreaSelector; /* which Database list is shown: 0 by category, else the plain panel */
} DatabaseContext;

/* The Database screen state: the screen words, the key guide table, the callbacks of the current state and the
 * context. */
typedef struct DatabaseKeyGuidePair {
    s32 button;
    const char *text;
} DatabaseKeyGuidePair;

typedef struct DatabaseScreenState {
    s32 exitRequest;
    s32 r2Latch;
    s32 l2Latch;
    const char *helpBarText;
    DatabaseKeyGuidePair pairs[11];
    void (*update)(void);
    void (*draw)(void);
    DatabaseContext context;
} DatabaseScreenState;

extern DatabaseScreenState x3_gDatabaseScreen;
extern u8 x3_gDatabaseEntryFlags[0x200];

s32 x3_tableGetWord(const void *table, s32 wordPosition);
/* The address of entry entryNumber of a table of byte offsets from itself, or null when the offset is empty. */
const char *x3_tableResolveEntry(const void *table, s32 entryNumber);
const char *x3_databaseTextGet(s32 textIndex);
s32 x3_databaseRecordLoad(DatabaseRecord *record, s32 bank, s32 entry);
void *x3_databaseDataGet(void);

#endif
