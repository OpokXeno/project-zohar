#include "common.h"
#include "main/keyGuide.h"

typedef signed char s8;

typedef int s32;

typedef unsigned char u8;

typedef float f32;

typedef short s16;

/* Two floats: an x and a y position. */
typedef struct PanelVec2 {
    f32 x; /* +0x0 */
    f32 y; /* +0x4 */
} PanelVec2;

/* The 0x614-byte block that panelBlockInit fills: three words, a 0x100-byte header and five 0x100-byte stringEntries.
 */
typedef struct PanelBlock {
    s32 cleared[3];                        /* +0x00: zeroed by panelBlockInit (role not recovered) */
    unsigned char unmodeled_00C[4];        /* +0x0C */
    unsigned char planeHeader[0x100];      /* +0x10 */
    unsigned char stringEntries[5][0x100]; /* +0x110 */
    s32 trailer;                           /* +0x610: cleared at the end of panelBlockInit */
} PanelBlock;

/* The data block at gPanelData: an origin, the object at +0x5F0 and a three-word slot at +0xC10. */
typedef struct PanelDataBlock {
    PanelVec2 origin; /* +0x000 */
    unsigned char unmodeled_008[0x5F0 - 0x008];
    PanelBlock inner; /* +0x5F0 */
    unsigned char unmodeled_bbb[0xC10 - 0x5F0 - sizeof(PanelBlock)];
    s32 outerCleared[3]; /* +0xC10 */
} PanelDataBlock;

/* The 0xE0 bytes in front of the frame: the frame origin sits at +0xD0. */
typedef struct PanelLead {
    unsigned char unmodeled_000[0xD0];
    f32 x; /* +0xD0 */
    f32 y; /* +0xD4 */
    unsigned char unmodeled_0D8[8];
} PanelLead;

/* The frame record at gPanelFrame. */
typedef struct PanelFrame {
    unsigned char unmodeled_000[0x1C0];
    unsigned char second[0x20]; /* +0x1C0 */
    unsigned char unmodeled_1E0[0x5E0 - 0x1E0];
    unsigned char object[0x30]; /* +0x5E0 */
    unsigned char unmodeled_610[0xC00 - 0x610];
    unsigned char slot[0x9D]; /* +0xC00 */
    s8 collapsed;             /* +0xC9D */
} PanelFrame;

/* The panel: the lead and the frame in one record, starting at the lowest address dbEntryViewerDrawFrame reads. */
typedef struct PanelRecord {
    PanelLead lead;   /* +0x000 */
    PanelFrame frame; /* +0x0E0 */
} PanelRecord;

/* Four halfwords: two corners of a rectangle in GS coordinates (x, y at +0x0 and +0x2, then the far corner). */
typedef struct GsScreenRect {
    s16 left;   /* 0x0 */
    s16 top;    /* 0x2 */
    s16 right;  /* 0x4 */
    s16 bottom; /* 0x6 */
} GsScreenRect;

/* The panel's .bss block (0x006044D0..0x006052A0): one object, the code reaches across its parts
   (gPanelBase + 0xD20 is the list counter). Each part keeps its splat name through a macro. */
static struct PanelBssBlock {
    unsigned char stateWord[196];  /* 0x006044D0 */
    unsigned char entryType[12];   /* 0x00604594 */
    unsigned char data[16];        /* 0x006045A0 */
    u8 frame[896];                 /* 0x006045B0 */
    unsigned char slotBlock[2240]; /* 0x00604930 */
    unsigned char listCounter[40]; /* 0x006051F0 */
    u64 words_D48[6];              /* 0x00605218 */
    unsigned char jpegPending[8];  /* 0x00605248; gPanelStatusByte is its second word */
} gPanelStateWord;
static unsigned char gPanelNumberText[24];
static s32 gPanelChannelTable[14];
#define gPanelBase (gPanelStateWord.stateWord)
#define gPanelEntryType (gPanelStateWord.entryType)
#define gPanelData (gPanelStateWord.data)
#define gPanelFrame (gPanelStateWord.frame)
#define gPanelSlotBlock (gPanelStateWord.slotBlock)
#define gPanelListCounter (gPanelStateWord.listCounter)
#define gPanelSpareWords (gPanelStateWord.words_D48)
#define gPanelJpegPending (gPanelStateWord.jpegPending)

/* Views of the panel block: the state word and the status byte (the second word of jpegPending). */
#define panelStateWord (*(s32 *)gPanelBase)
#define panelStatusByte (*(u8 *)(gPanelStateWord.jpegPending + 4))

#define panelData (*(PanelDataBlock *)gPanelData)

extern f32 x3_gPanelLayoutValues[];

const char x3_gPanelJpegDir[8] = "jpg\\";

const char x3_gPanelJpegBaseName[8] = "\\dtimg_";

const char x3_gPanelImageNumberFormat[8] = "%04d";

const char x3_gPanelJpegSuffix[8] = ".jpg";

/* Stores nextPanelState as the panel state word. */
void x3_panelStateWordSet(s32 nextPanelState) {
    s32 stateWord;

    stateWord = nextPanelState;
    panelStateWord = stateWord;
}

/* The entry viewer block at gPanelBase, as panelStateReset sees it: the state word, two list cursors at +0xD20 and
 * +0xD48, three words at +0xD70 and the focus byte at +0xD7C. */
/* The words panelStateReset resets, seen without the rest of the entry viewer block. */
typedef struct PanelViewerResetView {
    s32 state; /* +0x000 (panelStateWord) */
    unsigned char unmodeled_004[0xD20 - 0x004];
    unsigned char counters[2][40]; /* +0xD20: list cursors */
    s32 cleared[3];                /* +0xD70 */
    u8 statusByte;                 /* +0xD7C */
} PanelViewerResetView;

#define panelViewerReset (*(PanelViewerResetView *)gPanelBase)

/* The 0x1D90 object that panelStateWord points to: the link history depth and the ten history entries. */
typedef struct PanelTarget {
    unsigned char unmodeled_000[0x1D90];
    s32 historyDepth;          /* +0x1D90 */
    unsigned char history[40]; /* +0x1D94 */
} PanelTarget;

#define panelViewer (*(PanelViewerBlock *)gPanelBase)

s32 x3_databaseTextGet(s32 index);
void x3_dbEntryViewerLayoutInit(void);
void x3_listCursorClear(void *counter);
void x3_listCursorSetWrapMode(void *counter, s32 flag);
void x3_listCursorSet(void *counter, s32 minValue, s32 maxValue, s32 lastIndex);
void x3_listCursorSetButtonPair(void *counter, s32 flag);

/* Resets the entry viewer block: fills the (value, channel handle) pairs of gPanelChannelTable, clears the two list
 * cursors and the status words, and fills the 40-byte object at the state word with -1. */
void x3_panelStateReset(void) {
    PanelTarget *stateObject;

    gPanelChannelTable[0] = 16;
    gPanelChannelTable[1] = x3_databaseTextGet(29);
    gPanelChannelTable[2] = 64;
    gPanelChannelTable[3] = x3_databaseTextGet(28);
    gPanelChannelTable[4] = 32;
    gPanelChannelTable[5] = 0;
    gPanelChannelTable[6] = 32;
    gPanelChannelTable[7] = x3_databaseTextGet(31);
    gPanelChannelTable[8] = 128;
    gPanelChannelTable[9] = x3_databaseTextGet(30);
    gPanelChannelTable[10] = 8;
    gPanelChannelTable[11] = x3_databaseTextGet(34);
    gPanelChannelTable[12] = 4;
    gPanelChannelTable[13] = 0;
    x3_dbEntryViewerLayoutInit();
    x3_listCursorClear(panelViewerReset.counters[0]);
    x3_listCursorSetWrapMode(panelViewerReset.counters[0], 2);
    x3_listCursorSet(panelViewerReset.counters[0], 0, 0, 5);
    x3_listCursorSetButtonPair(panelViewerReset.counters[0], 0);
    x3_listCursorClear(panelViewerReset.counters[1]);
    x3_listCursorSetWrapMode(panelViewerReset.counters[1], 2);
    x3_listCursorSet(panelViewerReset.counters[1], 0, 0, 15);
    x3_listCursorSetButtonPair(panelViewerReset.counters[1], 2);
    stateObject = (PanelTarget *)panelViewerReset.state;
    panelViewerReset.statusByte = 0;
    panelViewerReset.cleared[1] = 0;
    panelViewerReset.cleared[2] = 0;
    panelViewerReset.cleared[0] = 0;
    stateObject->historyDepth = 0;
    memset(stateObject->history, -1, 40);
}

/* Empty state hook (enter): nothing to do. */
void x3_stateNoopEnter(void) {}

/* Empty state hook (leave): nothing to do. */
void x3_stateNoopLeave(void) {}

/* One 4-byte record of the setup record: an id and a threshold (their meaning is not recovered). */
typedef struct PanelRecordPlacement {
    s16 id;        /* +0x0 */
    s16 threshold; /* +0x2 */
} PanelRecordPlacement;

/* One 36-byte entry of the setup record: the index of its first placement in the placement index table at +0x0 and its
 * row count at +0x14. */
typedef struct PanelEntryRecord {
    s32 placementBase; /* +0x00 */
    s32 counterMax;    /* +0x04 */
    s32 counterSum;    /* +0x08 */
    s32 counterMin;    /* +0x0C */
    unsigned char unmodeled_010[0x14 - 0x10];
    s32 count; /* +0x14 */
    unsigned char unmodeled_018[0x24 - 0x18];
} PanelEntryRecord;

/* The setup record that the first word of gPanelBase points to; it also holds the link history (historyDepth, history).
 */
typedef struct PanelSetup {
    unsigned char unmodeled_000[0x08];
    int rowCount; /* +0x008 */
    unsigned char unmodeled_00C[0x18 - 0x0C];
    PanelEntryRecord entries[29]; /* +0x018 */
    unsigned char unmodeled_42C[0x44C - 0x42C];
    s32 entryIndex; /* +0x44C */
    s32 tableIndex; /* +0x450 */
    unsigned char unmodeled_454[4];
    s32 firstRow;   /* +0x458 */
    s32 cursor;     /* +0x45C */
    s32 rowOffset;  /* +0x460 */
    s32 counterMax; /* +0x464 */
    s32 counterSum; /* +0x468 */
    s32 counterMin; /* +0x46C */
    unsigned char unmodeled_470[0x494 - 0x470];
    void *tableWord1; /* +0x494 */
    void *tableWord3; /* +0x498 */
    unsigned char unmodeled_49C[4];
    s32 rowIds[30];                        /* +0x4A0 */
    PanelRecordPlacement placements[1024]; /* +0x518 */
    s32 placementIndex[542];               /* +0x1518 */
    s32 historyDepth;                      /* +0x1D90 */
    s32 history[10];                       /* +0x1D94 */
    s32 kind;                              /* +0x1DBC */
} PanelSetup;

/* The slot table inside the entry viewer block: three placement numbers per row from +0x34. */
typedef struct PanelSlotHeader {
    s32 kind;          /* +0x00 */
    void *entryLabel;  /* +0x04 */
    s32 word2;         /* +0x08 */
    void *detailLabel; /* +0x0C */
} PanelSlotHeader;

typedef union PanelSlotTable {
    s32 words[49];
    PanelSlotHeader header;
} PanelSlotTable;

/* The entry viewer block at gPanelBase: the setup pointer, the entry state, the link table, two name records, the link
 * list, two list cursors at +0xD20 and +0xD48, the last shown entry, the arrival flag, the picture pending flag
 * (+0xD70..+0xD78) and the focus and collapsed bytes at +0xD7C. */
typedef enum { PANEL_ARRIVED_DIRECT = 0, PANEL_ARRIVED_BY_LINK = 1 } PanelArrival;

typedef struct PanelViewerBlock {
    PanelSetup *setup;                       /* +0x000 (panelStateWord) */
    unsigned char entryThresholds[4];        /* +0x004 */
    s32 state;                               /* +0x008 */
    PanelSlotTable table;                    /* +0x00C */
    unsigned char nameRecord[0x624 - 0x0D0]; /* +0x0D0 */
    unsigned short lowBound;                 /* +0x624 */
    unsigned short highBound;                /* +0x626 */
    unsigned char unmodeled_628[8];          /* +0x628 */
    s32 rangeMode;                           /* +0x630 */
    unsigned char unmodeled_634[0x6C0 - 0x634];
    unsigned char slotRecord[0xCD0 - 0x6C0]; /* +0x6C0 */
    s32 listMode;                            /* +0xCD0 */
    unsigned char unmodeled_CD4[0xCE8 - 0xCD4];
    s32 cursorMode;                 /* +0xCE8 */
    unsigned char unmodeled_CEC[4]; /* +0xCEC */
    s32 tier;                       /* +0xCF0 */
    s32 slots[11];                  /* +0xCF4 */
    unsigned char counters[2][40];  /* +0xD20: list cursors */
    s32 lastEntry;                  /* +0xD70 */
    PanelArrival arrivedByLink;     /* +0xD74 */
    s32 picturePending;             /* +0xD78 */
    s8 focus;                       /* +0xD7C */
    s8 collapsed;                   /* +0xD7D */
} PanelViewerBlock;


typedef struct TextCell {
    u8 bytes[4];
} TextCell;

extern unsigned char x3_gDatabaseEntryFlags[];
extern const char x3_gPanelIntFormat[];
extern const char x3_gPanelNoLabel[];
void x3_listCursorSetItemCount(void *counter, s32 lastIndex);
void x3_listCursorSetWindowSize(void *counter, s32 lastIndex);
s32 x3_databaseRecordLoad(void *dst, s32 a, s32 b);

/* Loads link i of the link list: link 0 comes from the setup link history, the others from the placement table of
 * block. */
static inline void PanelLoadSlot(PanelViewerBlock *block, s32 *slots, s32 i, s32 rowWordOffset) {
    if (i == 0) {
        slots[0] = panelViewer.setup->history[panelViewer.setup->historyDepth - 1];
    } else {
        slots[i] = block->table.words[13 + rowWordOffset + panelViewer.tier];
    }
}

void x3_listCursorUpdate(void *counter);
void x3_keyGuideClearEntries(void);
void x3_panelSlotStringsRefresh(void *arg0);
s32 x3_jpegLoadAsync(void *p);
void x3_dbEntryViewerPicturePath(char *dest);
void *x3_menuPadGet();
void x3_seVoiceStartDefault(unsigned int handle);
void x3_panelFramePlace(void);
void x3_panelRecordTextSet(unsigned char *record, s32 index);

s32 x3_listCursorGetPosition(void *counter);

/* Loads link i of the link list from the given table (link 0 comes from the setup link history). Used by
 * dbEntryViewerRefresh. */
static inline void PanelLoadSlotFromTable(PanelViewerBlock *block, PanelSlotTable *table, s32 *slots, s32 i,
                                          s32 rowWordOffset) {
    if (i == 0) {
        slots[0] = panelViewer.setup->history[panelViewer.setup->historyDepth - 1];
    } else {
        slots[i] = table->words[13 + rowWordOffset + block->tier];
    }
}

/* Refreshes the entry viewer block for the current entry: loads the thresholds and tier, rebuilds the
 * link list (from the link history when historyDepth > 0, else from the table), sets the two list cursors and formats
 * the state number into gPanelNumberText. */
void x3_dbEntryViewerRefresh(void) {
    void x3_listCursorSet(void *counter, s32 minValue, s32 maxValue, s32 lastIndex);
    void x3_listCursorSetItemCount(void *counter, s32 lastIndex);
    void x3_listCursorSetWindowSize(void *counter, s32 lastIndex);
    char *strcat(char *destination, const char *source);
    void *memset(void *destination, int value, unsigned int count);
    int sprintf(char *destination, const char *format, ...);
    u8 slotRecordBuffers[5][200];
    s32 slotRecords[5];
    char numberText[16];
    PanelSetup *setup;
    s32 entryNumber;
    s32 tableBase;
    s32 entryRowCount;
    s32 slotPlacement;
    s32 i;
    s32 *linkSlots;
    PanelViewerBlock *viewerBlock;
    PanelViewerBlock *viewerStateBlock;
    s32 *linkSlotCursor;

    entryNumber = panelViewer.setup->entryIndex;
    tableBase = panelViewer.setup->tableIndex;
    entryRowCount = panelViewer.setup->entries[entryNumber].count;
    memset(slotRecords, 0, 20);
    x3_listCursorSetItemCount(panelViewer.counters[1], entryRowCount);
    if (entryRowCount >= 16) {
        x3_listCursorSet(panelViewer.counters[1], panelViewer.setup->counterMin, panelViewer.setup->counterMax, 15);
    } else {
        x3_listCursorSet(panelViewer.counters[1], panelViewer.setup->counterMin, panelViewer.setup->counterMax,
                      entryRowCount);
    }
    setup = panelViewer.setup;
    x3_databaseRecordLoad(
        panelViewer.entryThresholds, entryNumber,
        setup->placements[setup->placementIndex[setup->entries[entryNumber].placementBase + tableBase]].threshold);

    if (x3_gDatabaseEntryFlags[panelViewer.state] & 2) {
        panelViewer.tier = 0;
    }
    if (x3_gDatabaseEntryFlags[panelViewer.state] & 4) {
        panelViewer.tier = 1;
    }
    if (x3_gDatabaseEntryFlags[panelViewer.state] & 8) {
        panelViewer.tier = 2;
    }

    linkSlots = panelViewer.slots;
    memset(linkSlots, -1, 44);
    if (panelViewer.setup->historyDepth > 0) {
        i = 0;
        do {
            viewerBlock = &panelViewer;
            linkSlotCursor = viewerBlock->slots;
            PanelLoadSlotFromTable(viewerBlock, &viewerBlock->table, linkSlotCursor, i, i * 3);
            viewerStateBlock = &panelViewer;
            if (linkSlotCursor[i] < 0) {
                break;
            }
            i++;
        } while (i < 11);
        x3_listCursorSetItemCount(viewerStateBlock->counters[0], i);
        if (i >= 6) {
            x3_listCursorSet(viewerStateBlock->counters[0], 0, 0, 5);
        } else {
            x3_listCursorSet(viewerStateBlock->counters[0], 0, 0, i);
        }
    } else {
        i = 0;
        do {
            viewerBlock = &panelViewer;
            linkSlots[i] = viewerBlock->table.words[16 + i * 3 + viewerBlock->tier];
            if (linkSlots[i] < 0) {
                break;
            }
            i++;
        } while (i < 10);
        x3_listCursorSetItemCount(viewerBlock->counters[0], i);
        if (i >= 6) {
            x3_listCursorSetWindowSize(viewerBlock->counters[0], 5);
        } else {
            x3_listCursorSetWindowSize(viewerBlock->counters[0], i);
        }
    }

    for (i = 0; i < 5; i++) {
        slotPlacement = panelViewer.slots[i];
        slotRecords[i] = slotPlacement;
        if (slotPlacement >= 0) {
            x3_databaseRecordLoad(slotRecordBuffers[i], panelViewer.setup->placements[slotPlacement].id,
                               panelViewer.setup->placements[slotPlacement].threshold);
        }
    }

    memset(gPanelNumberText, 0, 18);
    sprintf(numberText, x3_gPanelIntFormat, panelViewer.state);
    *(TextCell *)gPanelNumberText = *(TextCell *)x3_gPanelNoLabel;
    strcat((char *)gPanelNumberText, numberText);
}

struct PanelTextScroll;
void x3_dbEntryViewerScrollText(struct PanelTextScroll *loop);

/* Loads link i of the link list from the given table (link 0 comes from block->setup). Used by dbEntryViewerUpdate. */
static inline void PanelLoadSlotFrom(PanelViewerBlock *block, PanelSlotTable *table, s32 *slots, s32 i,
                                     s32 rowWordOffset) {
    if (i == 0) {
        slots[0] = block->setup->history[block->setup->historyDepth - 1];
    } else {
        slots[i] = table->words[13 + rowWordOffset + block->tier];
    }
}

/* Per-frame update of the entry viewer: refreshes the counters and the entry of the setup record, rebuilds the
 * link list and the picture path when the entry changed, scrolls the text, and on SQUARE (bit 0x80 of the pad word)
 * plays system sound 6 and toggles the focus between the text and the links. */
void x3_dbEntryViewerUpdate(void) {
    PanelSetup *setup;
    char jpegPath[256];
    s32 *linkSlots;
    s32 *linkSlotCursor;
    s32 entryNumber;
    s32 tableBase;
    s32 headSlotPlacement;
    s32 counterBegin;
    s32 counterFinish;
    s32 i;
    s32 panelMode;
    s32 setupKind;
    s32 *menuPad;
    s32 stateBits;
    PanelViewerBlock *viewerBlock;
    PanelViewerBlock *viewerStateBlock;
    PanelViewerBlock *precedingBlock;

    entryNumber = panelViewer.setup->entryIndex;
    headSlotPlacement = panelViewer.slots[0];
    x3_listCursorUpdate(panelViewer.counters[1]);
    panelMode = panelViewer.focus;
    switch (panelMode) {
    case 0:
    case 3:
        x3_dbEntryViewerScrollText((struct PanelTextScroll *)gPanelData);
        precedingBlock = (PanelViewerBlock *)(gPanelData - 208);
        precedingBlock->listMode = 0;
        precedingBlock->rangeMode = 1;
        precedingBlock->cursorMode = 0;
        break;
    case 1:
    case 2:
        if (headSlotPlacement >= 0) {
            x3_listCursorUpdate(panelViewer.counters[0]);
        }
        panelViewer.cursorMode = 0;
        panelViewer.rangeMode = 0;
        panelViewer.listMode = 1;
        break;
    }

    panelViewer.setup->counterMax = x3_listCursorGetRow(panelViewer.counters[1]);
    counterBegin = x3_listCursorGetWindowStart(panelViewer.counters[1]);
    setup = panelViewer.setup;
    setup->counterMin = counterBegin;
    counterFinish = setup->counterMax;
    setup->tableIndex = counterFinish + counterBegin;
    setup->counterSum = counterFinish + counterBegin;
    setup->entries[entryNumber].counterMax = counterFinish;
    setup->entries[entryNumber].counterSum = setup->counterSum;
    setup->entries[entryNumber].counterMin = setup->counterMin;
    entryNumber = setup->entryIndex;
    tableBase = setup->tableIndex;
    x3_databaseRecordLoad(
        panelViewer.entryThresholds, entryNumber,
        setup->placements[setup->placementIndex[setup->entries[entryNumber].placementBase + tableBase]].threshold);

    if (x3_gDatabaseEntryFlags[panelViewer.state] & 2) {
        panelViewer.tier = 0;
    }
    if (x3_gDatabaseEntryFlags[panelViewer.state] & 4) {
        panelViewer.tier = 1;
    }
    if (x3_gDatabaseEntryFlags[panelViewer.state] & 8) {
        panelViewer.tier = 2;
    }

    if (panelViewer.lastEntry != panelViewer.state) {
        linkSlots = panelViewer.slots;
        panelViewer.highBound = 255;
        panelViewer.focus = 0;
        panelViewer.lowBound = 0;
        memset(linkSlots, -1, 44);
        if (panelViewer.arrivedByLink == 0) {
            panelViewer.setup->historyDepth = 0;
            memset(panelViewer.setup->history, -1, 40);
        }
        panelViewer.arrivedByLink = 0;
        if (panelViewer.setup->historyDepth > 0) {
            for (i = 0; i < 11; i++) {
                viewerStateBlock = &panelViewer;
                linkSlotCursor = panelViewer.slots;
                PanelLoadSlotFrom(viewerStateBlock, &viewerStateBlock->table, linkSlotCursor, i, i * 3);
                if (linkSlotCursor[i] == -1) {
                    break;
                }
            }
        } else {
            for (i = 0; i < 10; i++) {
                panelViewer.slots[i] = panelViewer.table.words[16 + i * 3 + panelViewer.tier];
                if (panelViewer.slots[i] == -1) {
                    break;
                }
            }
        }
        x3_listCursorSetItemCount(gPanelListCounter, i);
        if (i >= 6) {
            x3_listCursorSet(gPanelListCounter, 0, 0, 5);
        } else {
            x3_listCursorSet(gPanelListCounter, 0, 0, i);
        }
        memset(jpegPath, 0, 256);
        viewerBlock = &panelViewer;
        x3_dbEntryViewerPicturePath(jpegPath);
        if (x3_jpegLoadAsync(jpegPath) != 0) {
            viewerBlock->picturePending = 1;
        } else {
            viewerBlock->picturePending = 0;
        }
        if (panelViewer.table.words[0] == 8) {
            x3_keyGuideClearEntries();
            x3_keyGuideAddEntry(gPanelChannelTable[0], gPanelChannelTable[1]);
            x3_keyGuideAddEntry(gPanelChannelTable[2], gPanelChannelTable[3]);
            x3_keyGuideAddEntry(gPanelChannelTable[10], gPanelChannelTable[11]);
            x3_keyGuideAddEntry(gPanelChannelTable[12], gPanelChannelTable[13]);
            x3_keyGuideCommit();
        } else {
            x3_keyGuideClearEntries();
            x3_keyGuideAddEntry(gPanelChannelTable[0], gPanelChannelTable[1]);
            x3_keyGuideAddEntry(gPanelChannelTable[2], gPanelChannelTable[3]);
            x3_keyGuideAddEntry(gPanelChannelTable[8], gPanelChannelTable[9]);
            x3_keyGuideAddEntry(gPanelChannelTable[10], gPanelChannelTable[11]);
            x3_keyGuideAddEntry(gPanelChannelTable[12], gPanelChannelTable[13]);
            x3_keyGuideCommit();
        }
        stateBits = x3_gDatabaseEntryFlags[panelViewer.state];
        if (stateBits & 1) {
            x3_gDatabaseEntryFlags[panelViewer.state] = stateBits & 0xFE;
        }
    }

    panelViewer.setup->tableWord1 = panelViewer.table.header.entryLabel;
    panelViewer.setup->tableWord3 = panelViewer.table.header.detailLabel;
    x3_panelRecordTextSet(panelViewer.nameRecord, panelViewer.state);
    x3_panelSlotStringsRefresh(panelViewer.slotRecord);
    if (panelViewer.collapsed == 0) {
        menuPad = x3_menuPadGet();
        if (((unsigned short *)menuPad)[1] & 0x80) {
            x3_seVoiceStartDefault(6);
            if (panelViewer.focus > 0) {
                panelViewer.focus = 0;
            } else if (panelViewer.focus == 0) {
                panelViewer.focus = 1;
            }
            switch (panelViewer.focus) {
            case 0:
            case 2:
            case 3:
                if (panelViewer.table.words[0] == 8) {
                    x3_keyGuideClearEntries();
                    x3_keyGuideAddEntry(gPanelChannelTable[0], gPanelChannelTable[1]);
                    x3_keyGuideAddEntry(gPanelChannelTable[2], gPanelChannelTable[3]);
                    x3_keyGuideAddEntry(gPanelChannelTable[10], gPanelChannelTable[11]);
                    x3_keyGuideAddEntry(gPanelChannelTable[12], gPanelChannelTable[13]);
                    x3_keyGuideCommit();
                } else {
                    x3_keyGuideClearEntries();
                    x3_keyGuideAddEntry(gPanelChannelTable[0], gPanelChannelTable[1]);
                    x3_keyGuideAddEntry(gPanelChannelTable[2], gPanelChannelTable[3]);
                    x3_keyGuideAddEntry(gPanelChannelTable[8], gPanelChannelTable[9]);
                    x3_keyGuideAddEntry(gPanelChannelTable[10], gPanelChannelTable[11]);
                    x3_keyGuideAddEntry(gPanelChannelTable[12], gPanelChannelTable[13]);
                    x3_keyGuideCommit();
                }
                break;
            case 1:
                x3_keyGuideClearEntries();
                x3_keyGuideAddEntry(gPanelChannelTable[0], gPanelChannelTable[1]);
                x3_keyGuideAddEntry(gPanelChannelTable[2], gPanelChannelTable[3]);
                x3_keyGuideAddEntry(gPanelChannelTable[6], gPanelChannelTable[7]);
                x3_keyGuideAddEntry(gPanelChannelTable[8], gPanelChannelTable[9]);
                x3_keyGuideAddEntry(gPanelChannelTable[10], gPanelChannelTable[11]);
                x3_keyGuideAddEntry(gPanelChannelTable[12], gPanelChannelTable[13]);
                x3_keyGuideCommit();
                break;
            }
        }
    }

    setupKind = panelViewer.setup->kind;
    if ((setupKind == 0 && panelViewer.table.words[0] == 8) || (setupKind == 1 && panelViewer.table.words[46] == 8)) {
        panelViewer.collapsed = 1;
    } else {
        panelViewer.collapsed = 0;
    }
    x3_panelFramePlace();
    panelViewer.lastEntry = panelViewer.state;
}

/* Follows the link under the cursor when its entry has link bits (0xE) set: pushes the shown entry on the link history,
 * sets the new entry and its counters. Returns 1 when a link was followed, 0 otherwise. */
s32 x3_dbEntryViewerFollowLink(void) {
    s32 slot;
    s32 entryNumber;
    s32 tableBase;
    s32 entryRowCount;
    s32 limit;
    s32 fillDepth;
    s32 newFillDepth;
    s32 i;
    s32 row;
    s32 *fillCursor;
    PanelViewerBlock *viewerBlock;

    viewerBlock = &panelViewer;
    slot = viewerBlock->slots[x3_listCursorGetPosition(viewerBlock->counters[0])];
    if (slot == -1) {
        return 0;
    }
    if ((x3_gDatabaseEntryFlags[slot] & 0xE) == 0) {
        return 0;
    }
    entryNumber = panelViewer.setup->placements[slot + 512].id;
    tableBase = panelViewer.setup->placements[slot + 512].threshold;
    panelViewer.setup->entryIndex = entryNumber;
    panelViewer.setup->tableIndex = tableBase;
    entryRowCount = panelViewer.setup->entries[entryNumber].count;
    panelViewer.setup->cursor = entryNumber;
    if (entryRowCount >= 16) {
        limit = entryRowCount - 15;
        if (tableBase < limit) {
            panelViewer.setup->counterMin = tableBase;
            panelViewer.setup->counterMax = 0;
        } else {
            panelViewer.setup->counterMin = limit;
            panelViewer.setup->counterMax = tableBase - entryRowCount + 15;
        }
    } else {
        panelViewer.setup->counterMax = tableBase;
        panelViewer.setup->counterMin = 0;
    }

    viewerBlock = &panelViewer;
    fillDepth = panelViewer.setup->historyDepth;
    if (fillDepth >= 0) {
        if (fillDepth > 0 && x3_listCursorGetPosition(panelViewer.counters[0]) == 0) {
            newFillDepth = panelViewer.setup->historyDepth - 1;
            if (newFillDepth < 0) {
                newFillDepth = 0;
            }
            panelViewer.setup->historyDepth = newFillDepth;
            panelViewer.setup->history[newFillDepth] = -1;
        } else {
            if (panelViewer.setup->historyDepth == 10 && panelViewer.setup->history[9] != -1) {
                fillCursor = panelViewer.setup->history;
                for (i = 9; i >= 0; i--) {
                    *fillCursor = fillCursor[1];
                    fillCursor++;
                }
                panelViewer.setup->history[9] = panelViewer.lastEntry;
            } else {
                panelViewer.setup->history[panelViewer.setup->historyDepth] = panelViewer.lastEntry;
            }
            fillDepth = panelViewer.setup->historyDepth + 1;
            panelViewer.setup->historyDepth = fillDepth;
            if (fillDepth >= 11) {
                panelViewer.setup->historyDepth = 10;
            }
        }
    }

    panelViewer.lastEntry = 0;
    panelViewer.arrivedByLink = PANEL_ARRIVED_BY_LINK;
    if (panelViewer.setup->rowCount >= 11) {
        if (panelViewer.setup->cursor >= 11) {
            panelViewer.setup->rowOffset = panelViewer.setup->cursor - 9;
            panelViewer.setup->firstRow = 9;
        } else {
            panelViewer.setup->firstRow = panelViewer.setup->cursor;
            panelViewer.setup->rowOffset = 0;
        }
    } else {
        panelViewer.setup->rowOffset = 0;
        panelViewer.setup->firstRow = panelViewer.setup->cursor;
        for (row = 0; row < 30; row++) {
            if (panelViewer.setup->firstRow == panelViewer.setup->rowIds[row]) {
                panelViewer.setup->firstRow = row;
                break;
            }
        }
    }
    return 1;
}

void x3_xglFontSetDepthIndex(s32 index);
s32 x3_xglFontGetDepthIndex(void);
void x3_dbEntryViewerDrawFrame(void);

/* Draws the frame and restores the font colour index that was current before the call. */
void x3_panelDrawKeepFontColor(void) {
    s32 savedState;

    savedState = x3_xglFontGetDepthIndex();
    x3_dbEntryViewerDrawFrame();
    x3_xglFontSetDepthIndex(savedState);
}

/* Returns the panel status byte (the second word of the JPEG pending block). */
s8 x3_panelStatusByteGet(void) {
    return panelStatusByte;
}

void x3_njPlaneInit(u8 *plane);
void x3_njPlaneSetTint(u8 *plane, f32 red, f32 green, f32 blue);
void x3_njPlaneSetLevel(u8 *plane, f32 level);
void x3_njStringSetTint(void *string, unsigned long long value);
void x3_njStringResetWindow(void *string);
void x3_njStringSetFlagsB(void *string, s32 flags);
void x3_njStringSetZoomB(void *string, s32 x, s32 y);
void x3_njStringSetColorB(void *string, s32 red, s32 green, s32 blue);
void x3_njStringSetVisibleLineSpan(void *string, s32 span);
void x3_njStringSetWordFC(void *string, s32 value);

/* Initializes the plane and string records inside block: planes at +0x10, +0x1D0, +0x390 and strings at +0xD0, +0x290,
 * +0x450 (the layout offsets are not recovered as a struct), and clears the word at +0x560. */
void x3_panelRecordInit(void *block) {
    void x3_njPlaneSetSize(u8 * plane, f32 x, f32 y);
    *(s32 *)block = 0;
    *(s32 *)((unsigned char *)block + 4) = 0;
    x3_njPlaneInit((unsigned char *)block + 0x10);
    x3_njPlaneSetSize((unsigned char *)block + 0x10, 417.0f, 47.0f);
    x3_njPlaneSetTint((unsigned char *)block + 0x10, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel((unsigned char *)block + 0x10, 115.0f);
    x3_njStringReset((unsigned char *)block + 0xD0);
    x3_njStringSetFlags((unsigned char *)block + 0xD0, 0x100C);
    x3_njStringSetTint((unsigned char *)block + 0xD0, 0x80545934ULL);
    x3_njPlaneInit((unsigned char *)block + 0x1D0);
    x3_njPlaneSetSize((unsigned char *)block + 0x1D0, 74.0f, 47.0f);
    x3_njPlaneSetTint((unsigned char *)block + 0x1D0, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel((unsigned char *)block + 0x1D0, 115.0f);
    x3_njStringReset((unsigned char *)block + 0x290);
    x3_njStringSetZoom((unsigned char *)block + 0x290, 0xE, 0x10);
    x3_njStringSetFlags((unsigned char *)block + 0x290, 0xC);
    x3_njPlaneInit((unsigned char *)block + 0x390);
    {
        void x3_njPlaneSetSize(f32 x, f32 y, u8 * plane);
        x3_njPlaneSetSize(471.0f, 194.0f, (unsigned char *)block + 0x390);
    }
    x3_njPlaneSetTint((unsigned char *)block + 0x390, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel((unsigned char *)block + 0x390, 115.0f);
    x3_njStringResetWindow((unsigned char *)block + 0x450);
    x3_njStringSetFlagsB((unsigned char *)block + 0x450, 0x2C);
    x3_njStringSetZoomB((unsigned char *)block + 0x450, 0xF, 0xF);
    x3_njStringSetColorB((unsigned char *)block + 0x450, 0xC4, 0xC4, 0xC4);
    x3_njStringSetVisibleLineSpan((unsigned char *)block + 0x450, 7);
    x3_njStringSetWordFC((unsigned char *)block + 0x450, 0x1C0);
    *(s32 *)((unsigned char *)block + 0x560) = 0;
}

/* Stores (x, y) as the position of vec. */
void x3_vec2SetPosition(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

/* The scroll record of the entry text: a start, an end and the current line, all s16. */
typedef struct PanelTextScroll {
    unsigned char unmodeled_000[0x550];
    s16 loopStart; /* +0x550 */
    s16 loopEnd;   /* +0x552 */
    s16 loopCount; /* +0x554 */
} PanelTextScroll;

/* Scrolls the long text of the entry (loopCount is the first shown line) from the pad bits (0x1000 and 0x8000 step it
 * up, 0x4000 and 0x2000 step it down) and clamps it to the text length. The page is 11 lines for a type 8 entry,
 * else 7. */
void x3_dbEntryViewerScrollText(PanelTextScroll *loop) {
    s32 loopStep;

    if (*(unsigned short *)((unsigned char *)x3_menuPadGet() + 4) & 0x1000) {
        if (loop->loopCount > 0) {
            loop->loopCount = loop->loopCount - 1;
        }
        if (loop->loopEnd <= loop->loopStart) {
            loop->loopCount = 0;
        } else if (loop->loopCount <= 0) {
            loop->loopCount = 0;
        }
    }
    if (*(unsigned short *)((unsigned char *)x3_menuPadGet() + 4) & 0x4000) {
        loop->loopCount = loop->loopCount + 1;
        if (loop->loopEnd <= loop->loopStart) {
            loop->loopCount = 0;
        } else if (loop->loopEnd - loop->loopStart < loop->loopCount) {
            loop->loopCount = loop->loopEnd - loop->loopStart;
        }
    }
    loopStep = 11;
    if (*(s32 *)gPanelEntryType != 8) {
        loopStep = 7;
    }
    if (*(unsigned short *)((unsigned char *)x3_menuPadGet() + 4) & 0x8000) {
        if (loop->loopCount > 0) {
            loop->loopCount = loop->loopCount - loopStep;
        }
        if (loop->loopEnd <= loop->loopStart) {
            loop->loopCount = 0;
        }
        if (loop->loopCount <= 0) {
            loop->loopCount = 0;
        }
    }
    if (*(unsigned short *)((unsigned char *)x3_menuPadGet() + 4) & 0x2000) {
        loop->loopCount = loop->loopCount + loopStep;
        if (loop->loopEnd <= loop->loopStart) {
            loop->loopCount = 0;
            return;
        }
        if (loop->loopEnd - loop->loopStart < loop->loopCount) {
            loop->loopCount = loop->loopEnd - loop->loopStart;
        }
    }
}

void x3_databaseLabelBuild(void *dest, s32 source, s32 length);
void x3_njStringSetLineText(void *string, s32 limit);
void x3_njStringSetText(void *string, unsigned char *text);

/* Fills the text parts of one panel record: the count string at +0xD0 (a copied channel label when the state word
 * holds 9), the name text at +0x450 chosen by the flag bits of gDatabaseEntryFlags[index] and the number text at
 * +0x290. */
void x3_panelRecordTextSet(unsigned char *record, s32 stateIndex) {
    char numberText[16];
    unsigned char *panelWord;
    unsigned char *viewerBase;
    unsigned char *labelBuffer;
    s32 labelSlot;
    unsigned char stateBits;

    panelWord = gPanelBase;
    if (*(s32 *)(panelWord + 196) == 9) {
        labelBuffer = record + 0x564;
        memset(labelBuffer, 0, 0x80);
        x3_databaseLabelBuild(labelBuffer, *(s32 *)(panelWord + 24), *(s32 *)(panelWord + 200));
        x3_njStringSetLineText(record + 0xD0, (s32)labelBuffer);
    } else {
        x3_njStringSetLineText(record + 0xD0, *(s32 *)(panelWord + 24));
    }
    stateBits = x3_gDatabaseEntryFlags[stateIndex];
    if (stateBits & 4) {
        labelSlot = 1;
    } else {
        labelSlot = 0;
    }
    if (stateBits & 8) {
        labelSlot = 2;
    }
    viewerBase = gPanelBase;
    x3_njStringSetText(record + 0x450, *(unsigned char **)(viewerBase + 52 + labelSlot * 4));
    sprintf(numberText, x3_gPanelIntFormat, *(s32 *)(viewerBase + 8));
    *(TextCell *)gPanelNumberText = *(TextCell *)x3_gPanelNoLabel;
    strcat(gPanelNumberText, numberText);
    x3_njStringSetLineText(record + 0x290, (s32)gPanelNumberText);
}

typedef struct PanelSlot {
    PanelVec2 pos; /* +0x000 */
    unsigned char unmodeled_008[0x550 - 0x008];
    s16 loopStart; /* +0x550 */
    s16 loopEnd;   /* +0x552 */
    s16 loopCount; /* +0x554 */
    unsigned char unmodeled_556[0x560 - 0x556];
    s32 flag560; /* +0x560 */
} PanelSlot;

/* Draws one slot of the panel list at slot->pos: its channel label, the highlight box of the row (rect A or B,
 * chosen by the kind word of the state block) and the row planes, and the slot plane when slot->flag560 is 0. */
void x3_panelSlotDraw(PanelSlot *slot) {
    void x3_fontQueueColorState(s32 color);
    void x3_scrollBarDraw(GsScreenRect * rect, s32 count, s32 five, s32 start);
    void x3_njStringDraw(u8 * plane);
    void x3_njStringDrawWindow(void *entry);
    void x3_njPlaneInit(u8 * plane);
    void x3_njPlaneSetLevel(u8 * plane, f32 level);
    void x3_njPlaneSetOffset(u8 * plane, f32 x, f32 y);
    void x3_njPlaneSetSize(f32 x, f32 y, u8 * plane);
    void x3_njPlaneSetTint(u8 * plane, f32 red, f32 green, f32 blue);
    void x3_njPlaneSubmitGsRecords(u8 * plane);
    s32 x3_databaseTextGet(s32 index);
    void x3_xglFontDrawStringScaled(s32 x, s32 y, s32 handle, s32 scale);
    void x3_xglFontFlush(void);
    void x3_xglFontBindAtlas(void);
    GsScreenRect rectB;
    GsScreenRect rectA;
    s32 rectLeftBase = 0x8D68;
    unsigned char slotPlane[0xC0];
    unsigned char *statePlane;
    unsigned char *slotBlockBase;
    f32 rightX;
    f32 bottomY;
    s32 channelHandle;
    s32 loopEndValue;
    s32 loopStartValue;

    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    if (*(s32 *)(*(unsigned char **)gPanelBase + 0x1DBC) == 0) {
        channelHandle = x3_databaseTextGet(*(s32 *)(gPanelBase + 0xC) + 5);
        x3_xglFontDrawStringScaled(((s32)slot->pos.x * 0x10 + 0x7078) & 0xFFF8,
                                ((s32)slot->pos.y * 0x10 + 0x7258) & 0xFFF8, channelHandle, 0x10);
    } else if (*(s32 *)(gPanelBase + 0xC4) < 0) {
    } else {
        channelHandle = x3_databaseTextGet(*(s32 *)(gPanelBase + 0xC4) + 5);
        x3_xglFontDrawStringScaled(((s32)slot->pos.x * 0x10 + 0x7078) & 0xFFF8,
                                ((s32)slot->pos.y * 0x10 + 0x7258) & 0xFFF8, channelHandle, 0x10);
    }
    statePlane = gPanelBase;
    if (*(s32 *)(statePlane + 0x630) == 0) {
        statePlane += 0x460;
        x3_njPlaneSetTint(statePlane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(statePlane, 128.0f);
    } else {
        if (*(s8 *)(statePlane + 0xD7C) == 3) {
            statePlane += 0x460;
            x3_njPlaneSetTint(statePlane, 0.0f, 0.0f, 0.0f);
            x3_njPlaneSetLevel(statePlane, 115.0f);
        } else {
            statePlane += 0x460;
            x3_njPlaneSetTint(statePlane, 64.0f, 64.0f, 64.0f);
            x3_njPlaneSetLevel(statePlane, 115.0f);
        }
    }
    x3_njPlaneSetTint(gPanelSlotBlock, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(gPanelSlotBlock, 115.0f);
    x3_njPlaneDrawBoxBlend(gPanelSlotBlock, 0x22, 0x73312A29, 1);
    slotBlockBase = gPanelSlotBlock - 0x460;
    if ((*(s32 *)(*(unsigned char **)slotBlockBase + 0x1DBC) == 0 && *(s32 *)(slotBlockBase + 0xC) == 8) ||
        (*(s32 *)(*(unsigned char **)slotBlockBase + 0x1DBC) == 1 && *(s32 *)(slotBlockBase + 0xC4) == 8)) {
        loopEndValue = slot->loopEnd;
        loopStartValue = slot->loopCount;
        rightX = slot->pos.x + 16.0f + 471.0f;
        bottomY = slot->pos.y + 315.0f + 47.0f;
        rectB.left = (s16)(((s32)slot->pos.x * 0x10) + rectLeftBase);
        rectB.top = (s16)((s32)slot->pos.y * 0x10 + 0x74E8);
        rectB.right = (s16)(((s32)rightX * 0x10) + 0x6FF8);
        rectB.bottom = (s16)(((s32)bottomY * 0x10) + 0x71F8);
        x3_scrollBarDraw(&rectB, loopEndValue, 0xB, loopStartValue);
        if (slot->flag560 != 0) {
            x3_njStringDrawWindow((unsigned char *)slot + 0x450);
        }
        x3_njStringDraw((unsigned char *)slot + 0xD0);
        x3_njStringDraw((unsigned char *)slot + 0x290);
        x3_xglFontFlush();
    } else {
        loopEndValue = slot->loopEnd;
        loopStartValue = slot->loopCount;
        rightX = slot->pos.x + 16.0f + 471.0f;
        bottomY = slot->pos.y + 194.0f + 47.0f;
        rectA.left = (s16)(((s32)slot->pos.x * 0x10) + rectLeftBase);
        rectA.top = (s16)((s32)slot->pos.y * 0x10 + 0x74E8);
        rectA.right = (s16)(((s32)rightX * 0x10) + 0x6FF8);
        rectA.bottom = (s16)(((s32)bottomY * 0x10) + 0x71F8);
        x3_scrollBarDraw(&rectA, loopEndValue, 7, loopStartValue);
        x3_njStringDraw((unsigned char *)slot + 0xD0);
        x3_njStringDraw((unsigned char *)slot + 0x290);
        x3_njStringDrawWindow((unsigned char *)slot + 0x450);
        x3_xglFontFlush();
        if (slot->flag560 == 0) {
            x3_njPlaneInit(slotPlane);
            x3_njPlaneSetOffset(slotPlane, slot->pos.x, slot->pos.y);
            x3_njPlaneSetSize(487.0f, 241.0f, slotPlane);
            x3_njPlaneSetTint(slotPlane, 0.0f, 0.0f, 0.0f);
            x3_njPlaneSetLevel(slotPlane, 64.0f);
            x3_njPlaneSubmitGsRecords(slotPlane);
        }
    }
}

void x3_linedPanelInit(void *header);
void x3_linedPanelSetTitle(void *header, s32 kind);
void x3_linedPanelSetLastRow(void *header, s32 count);
void x3_linedPanelSetWidth(void *header, f32 scale);
void x3_linedPanelSetMargin(void *header, s32 value);
void x3_linedPanelSetRowSpacing(void *header, s32 value);
void x3_listFrameSetPosition(void *header, f32 a, f32 b);
void x3_njStringReset(void *entry);
void x3_njStringSetZoom(void *entry, s32 a, s32 b);
void x3_njStringSetFlags(void *string, s32 flags);

/* Initialises the panel block: clears its three leading words, sets up the plane header (channel 2, level 253,
 * position 10, 2), resets its five string entries, and clears the trailer word last. */
void x3_panelBlockInit(PanelBlock *panelBlock) {
    u8 *planeHeader;
    s32 channelHandle;
    s32 i;

    panelBlock->cleared[0] = 0;
    panelBlock->cleared[1] = 0;
    panelBlock->cleared[2] = 0;
    planeHeader = panelBlock->planeHeader;
    x3_linedPanelInit(planeHeader);
    channelHandle = x3_databaseTextGet(2);
    x3_linedPanelSetTitle(planeHeader, channelHandle);
    x3_linedPanelSetLastRow(planeHeader, 5);
    x3_linedPanelSetWidth(planeHeader, 253.0f);
    x3_linedPanelSetMargin(planeHeader, 0xE);
    x3_linedPanelSetRowSpacing(planeHeader, 0x12);
    x3_listFrameSetPosition(planeHeader, 10.0f, 2.0f);
    for (i = 0; i < 5; i++) {
        x3_njStringReset(panelBlock->stringEntries[i]);
        x3_njStringSetZoom(panelBlock->stringEntries[i], 0xE, 0xE);
        x3_njStringSetFlags(panelBlock->stringEntries[i], 0xC);
    }
    panelBlock->trailer = 0;
}

/* Stores (x, y) as the size of vec. */
void x3_vec2SetSize(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

typedef struct PanelRecordBuffer {
    s32 unused; /* +0x00 */
    s32 kind;   /* +0x04 */
    unsigned char unmodeled_008[0x14 - 0x08];
    s32 value; /* +0x14 */
    unsigned char unmodeled_018[200 - 0x18];
} PanelRecordBuffer;

extern const char x3_gPanelUnknownLabel[];
s32 x3_listCursorGetRow(void *counter);
s32 x3_listCursorGetWindowStart(void *counter);
void x3_njStringSetColor(void *string, s32 red, s32 green, s32 blue);

/* Counts the filled slots of the slot list (the words at +0xCF4 of the state word) into block->cleared[2] and
 * refreshes the five string entries of block with the counter text and colour of each slot. */
void x3_panelSlotStringsRefresh(void *blockRecord) {
    PanelBlock *panelBlock = (PanelBlock *)blockRecord;
    PanelRecordBuffer recordBuffers[5];
    s32 slotValues[5];
    unsigned char *slotCursor;
    unsigned char *slotList;
    s32 i;
    s32 firstSlot;

    memset(slotValues, 0, sizeof(slotValues));
    panelBlock->cleared[2] = 0;
    slotList = gPanelBase;
    slotList += 0xCF4;
    i = 0;
    firstSlot = *(s32 *)slotList;
    slotCursor = slotList;
    if (firstSlot >= 0) {
        do {
            i += 1;
            slotCursor += 4;
            panelBlock->cleared[2] += 1;
        } while (i < 11 && *(s32 *)slotCursor >= 0);
    }
    for (i = 0; i < 5; i++) {
        slotValues[i] = panelViewer.slots[i + x3_listCursorGetWindowStart(panelViewer.counters[0])];
        if (slotValues[i] < 0) {
            x3_njStringSetLineText(panelBlock->stringEntries[i], 0);
        } else {
            x3_databaseRecordLoad(&recordBuffers[i], panelViewer.setup->placements[slotValues[i]].id,
                               panelViewer.setup->placements[slotValues[i]].threshold);
            if (*(s32 *)((u8 *)panelViewer.setup + 0x1D90) != 0 &&
                i + x3_listCursorGetWindowStart(panelViewer.counters[0]) == 0) {
                x3_njStringSetLineText(panelBlock->stringEntries[i], x3_databaseTextGet(0x33));
            } else if (x3_gDatabaseEntryFlags[recordBuffers[i].kind] & 0xE) {
                x3_njStringSetLineText(panelBlock->stringEntries[i], recordBuffers[i].value);
            } else {
                x3_njStringSetLineText(panelBlock->stringEntries[i], (s32)x3_gPanelUnknownLabel);
            }
            if (panelBlock->trailer != 0) {
                if (i == x3_listCursorGetRow(panelViewer.counters[0])) {
                    if (x3_gDatabaseEntryFlags[recordBuffers[i].kind] & 0xE) {
                        x3_njStringSetColor(panelBlock->stringEntries[i], 0xBA, 0xF7, 0xEC);
                    } else {
                        x3_njStringSetColor(panelBlock->stringEntries[i], 0x32, 0x32, 0x32);
                    }
                } else if (x3_gDatabaseEntryFlags[recordBuffers[i].kind] & 0xE) {
                    x3_njStringSetColor(panelBlock->stringEntries[i], 0x65, 0x65, 0x65);
                } else {
                    x3_njStringSetColor(panelBlock->stringEntries[i], 0x32, 0x32, 0x32);
                }
            } else if (x3_gDatabaseEntryFlags[recordBuffers[i].kind] & 0xE) {
                x3_njStringSetColor(panelBlock->stringEntries[i], 0x65, 0x65, 0x65);
            } else {
                x3_njStringSetColor(panelBlock->stringEntries[i], 0x32, 0x32, 0x32);
            }
        }
    }
}

void x3_listFrameDraw(void *header);
s32 x3_fontQueueDepthTest(s32 depth);
s32 x3_sineWaveMidGet(void);
void x3_xglFontFlush(void);
void x3_xglFontBindAtlas(void);
void x3_njStringDraw(u8 *plane);
void x3_scrollBarDraw(GsScreenRect *rect, s32 count, s32 five, s32 start);
void x3_fontQueueRectTwoColors();
void x3_njPlaneSetOffset(u8 *plane, f32 x, f32 y);
void x3_njPlaneSetSize(f32 x, f32 y, u8 *plane);
void x3_njPlaneSubmitGsRecords(u8 *plane);

/* Draws one panel block: its plane header, the highlight bars over the current row (when trailer != 0 and cleared[2] >
 * 0), the five string entries, the list rectangle and, when trailer == 0, the background plane. */
void x3_panelBlockDraw(PanelBlock *panelBlock) {
    GsScreenRect highlightRect;
    GsScreenRect listRect;
    u8 plane[0xC0];
    f32 *layoutEntry;
    PanelVec2 *blockOrigin;
    u8 *stringRecord;
    s32 i;
    s32 savedColourIndex;
    s32 counterEnd;
    s32 pulseColour;
    s32 counterStart;
    s32 rowCount;
    f32 layoutX;
    f32 layoutY;

    x3_listFrameDraw(panelBlock->planeHeader);
    if (panelBlock->trailer != 0 && panelBlock->cleared[2] > 0) {
        counterEnd = x3_listCursorGetRow(gPanelListCounter);
        savedColourIndex = x3_xglFontGetDepthIndex();
        x3_fontQueueDepthTest(0);
        layoutX = x3_gPanelLayoutValues[4];
        layoutEntry = (f32 *)((u8 *)x3_gPanelLayoutValues + (counterEnd << 3));
        layoutY = layoutEntry[5];
        highlightRect.left = ((s32)layoutX << 4) + 0x6FF8;
        highlightRect.top = ((s32)layoutY << 4) + 0x71F8;
        highlightRect.right = ((s32)(layoutX + 64.0f) << 4) + 0x6FF8;
        highlightRect.bottom = ((s32)(layoutY + 20.0f) << 4) + 0x71F8;
        x3_xglFontSetDepthIndex(0xFFFFF0);
        pulseColour = (s32)(((long long)((((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A) << 24) | 0xE3FF5FLL);
        x3_fontQueueRectTwoColors(&highlightRect, 0xE3FF5F, pulseColour, 0x101);
        highlightRect.left = ((s32)x3_gPanelLayoutValues[4] << 4) + 0x73F8;
        highlightRect.right = ((s32)(x3_gPanelLayoutValues[4] + 253.0f) << 4) + 0x6FF8;
        pulseColour = (s32)(((long long)((((unsigned int)x3_sineWaveMidGet() >> 1) & 0xFF) + 0x2A) << 24) | 0xE3FF5FLL);
        x3_fontQueueRectTwoColors(&highlightRect, pulseColour, 0xE3FF5F, 0x101);
        x3_xglFontSetDepthIndex(savedColourIndex);
    }
    stringRecord = (u8 *)panelBlock->stringEntries;
    for (i = 4; i >= 0; i--) {
        x3_njStringDraw(stringRecord);
        stringRecord += 0x100;
    }
    x3_xglFontBindAtlas();
    counterStart = x3_listCursorGetWindowStart(gPanelListCounter);
    blockOrigin = (PanelVec2 *)panelBlock;
    rowCount = panelBlock->cleared[2];
    listRect.left = ((s32)blockOrigin->x << 4) + 0x7FC8;
    listRect.top = ((s32)blockOrigin->y << 4) + 0x71F8;
    listRect.right = ((s32)(blockOrigin->x + 253.0f + 13.0f) << 4) + 0x6FF8;
    listRect.bottom = ((s32)(blockOrigin->y + 118.0f) << 4) + 0x71F8;
    if (rowCount < 5) {
        rowCount = 5;
    }
    x3_scrollBarDraw(&listRect, rowCount, 5, counterStart);
    x3_xglFontFlush();
    if (panelBlock->trailer == 0) {
        x3_njPlaneInit(plane);
        x3_njPlaneSetOffset(plane, blockOrigin->x, blockOrigin->y);
        x3_njPlaneSetSize(269.0f, 115.0f, plane);
        x3_njPlaneSetTint(plane, 0.0f, 0.0f, 0.0f);
        x3_njPlaneSetLevel(plane, 64.0f);
        x3_njPlaneSubmitGsRecords(plane);
    }
}

/* Zeroes the three words of the outer cleared block. */
void x3_panelOuterClear(s32 *outerCleared) {
    outerCleared[0] = 0;
    outerCleared[1] = 0;
    outerCleared[2] = 0;
}

/* Stores (x, y) into vec. Same body as vec2SetPosition and vec2SetSize; dbEntryViewerLayoutInit calls the three names.
 */
void x3_vec2SetOffset(PanelVec2 *vec, f32 x, f32 y) {
    vec->x = x;
    vec->y = y;
}

typedef unsigned long long u64;

typedef struct GsQueueRecord {
    u64 registerValue;
    u64 registerAddress;
} GsQueueRecord;

u64 __fixunssfdi(float value);
s32 x3_jpegDecodeIsDone(void);
void x3_nmlPacketGsInit(void);
void x3_xglDirectQueueSubmitRef(void);
extern GsQueueRecord *x3_xglDirectQueueBuffer;
extern s32 x3_xglDirectQueueCount;

/* Writes the GS register queue records of the panel box at point (the box rectangles and their colours and vertices)
 * into xglDirectQueueBuffer and submits them. */
void x3_panelBoxSubmitGs(PanelVec2 *point) {
    GsQueueRecord *writeCursor;
    s32 red;
    s32 green;
    s32 blue;
    s32 tailValue;
    GsQueueRecord *queueWriteStart;
    s32 queueStartIndex;
    f32 pointX;
    f32 pointY;
    u64 rgbaq;
    u64 colourPair;
    u64 tailRgbaq;
    u64 redQ;
    u64 packedX;
    u64 packedY;
    u64 packedXRight;
    u64 packedYOffset20;
    u64 packedYOffset114;
    u64 packedYOffset134;

    x3_nmlPacketGsInit();
    queueStartIndex = x3_xglDirectQueueCount;
    writeCursor = &x3_xglDirectQueueBuffer[queueStartIndex];
    queueWriteStart = writeCursor;
    writeCursor->registerValue = 0x01BF000001FF0000ULL;
    writeCursor->registerAddress = 0x40;
    writeCursor++;
    writeCursor->registerValue = 0x30003;
    writeCursor->registerAddress = 0x47;
    writeCursor++;
    writeCursor->registerValue = 1;
    writeCursor->registerAddress = 0x46;
    writeCursor++;
    writeCursor->registerValue = (0x80ULL << 32) | 0x44;
    writeCursor->registerAddress = 0x42;
    writeCursor++;
    writeCursor->registerValue = 5;
    writeCursor->registerAddress = 8;
    writeCursor++;
    if (x3_jpegDecodeIsDone() != 0) {
        tailValue = 128;
        green = 128;
        blue = 128;
        red = 128;
        writeCursor->registerValue = (((6ULL << 16) | 0x2011) << 16) | 0x3800;
        writeCursor->registerAddress = 6;
        writeCursor++;
        writeCursor->registerValue = 0x15C;
        writeCursor->registerAddress = 0;
        writeCursor++;
    } else {
        tailValue = 115;
        green = 32;
        blue = 32;
        red = 32;
        writeCursor->registerValue = 0x14C;
        writeCursor->registerAddress = 0;
        writeCursor++;
    }
    colourPair = ((u64)blue << 16) | ((u64)green << 8);
    pointX = point->x;
    rgbaq = (u64)red | colourPair | (0x8000ULL << 17);
    writeCursor->registerValue = rgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0;
    writeCursor->registerAddress = 3;
    writeCursor++;
    packedX = __fixunssfdi((pointX + 1792.0f) * 16.0f);
    pointY = point->y;
    packedY = __fixunssfdi((pointY + 1824.0f) * 16.0f) << 16;
    writeCursor->registerValue = packedX | packedY | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    writeCursor->registerValue = rgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0xD30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    packedXRight = __fixunssfdi((pointX + 211.0f + 1792.0f) * 16.0f);
    writeCursor->registerValue = packedXRight | packedY | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    redQ = (u64)red | (0x8000ULL << 17);
    tailRgbaq = redQ | colourPair | ((u64)tailValue << 24);
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x01400000;
    writeCursor->registerAddress = 3;
    writeCursor++;
    packedYOffset20 = __fixunssfdi((pointY + 20.0f + 1824.0f) * 16.0f) << 16;
    writeCursor->registerValue = packedX | packedYOffset20 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x01400D30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedXRight | packedYOffset20 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x01400000;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedX | packedYOffset20 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x01400D30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedXRight | packedYOffset20 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x07200000;
    writeCursor->registerAddress = 3;
    writeCursor++;
    packedYOffset114 = __fixunssfdi((pointY + 114.0f + 1824.0f) * 16.0f) << 16;
    writeCursor->registerValue = packedX | packedYOffset114 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x07200D30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedXRight | packedYOffset114 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x07200000;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedX | packedYOffset114 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    writeCursor->registerValue = tailRgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x07200D30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedXRight | packedYOffset114 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 0xD;
    writeCursor++;
    writeCursor->registerValue = rgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x08600000;
    writeCursor->registerAddress = 3;
    writeCursor++;
    packedYOffset134 = __fixunssfdi((pointY + 134.0f + 1824.0f) * 16.0f) << 16;
    writeCursor->registerValue = packedX | packedYOffset134 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    writeCursor->registerValue = rgbaq;
    writeCursor->registerAddress = 1;
    writeCursor++;
    writeCursor->registerValue = 0x08600D30;
    writeCursor->registerAddress = 3;
    writeCursor++;
    writeCursor->registerValue = packedXRight | packedYOffset134 | 0xFFFF0000000000ULL;
    writeCursor->registerAddress = 5;
    writeCursor++;
    x3_xglDirectQueueCount = x3_xglDirectQueueCount + (((unsigned int)writeCursor - (unsigned int)queueWriteStart) >> 4);
    x3_xglDirectQueueSubmitRef();
}

void x3_njPlaneSetTintWord(u8 *plane, unsigned long long color);
void x3_njPlaneDrawBoxBlend();
void x3_jpegDrawDecoded(void);
void x3_panelBoxSubmitGs(PanelVec2 *point);
void x3_xglFontDrawRightAlignedHalfCell(s32 baseX, s32 baseY, s32 text, s32 scale);

/* Draws the panel's cell label at point. While gPanelJpegPending is set it only draws the jpeg progress box (or, once
 * the jpeg is decoded, resets the mode and draws the panel box through panelBoxSubmitGs); otherwise it draws the box
 * and the right-aligned channel 0xF label. */
void x3_panelCellLabelDraw(PanelVec2 *point) {
    u8 plane[0xC0];
    s32 cellY;
    s32 cellX;
    s32 labelHandle;

    x3_njPlaneInit(plane);
    x3_njPlaneSetOffset(plane, point->x, point->y);
    x3_njPlaneSetSize(211.0f, 134.0f, plane);
    x3_njPlaneSetTintWord(plane, 0x73221E1D);
    if (*(s32 *)gPanelJpegPending != 0) {
        if (x3_jpegDecodeIsDone() != 0) {
            x3_jpegDrawDecoded();
            x3_panelBoxSubmitGs(point);
        } else {
            x3_njPlaneDrawBoxBlend(plane, 0x22, 0x73312A29, 1);
        }
        return;
    }
    x3_njPlaneDrawBoxBlend(plane, 0x22, 0x73312A29, 1);
    cellX = ((s32)x3_gPanelLayoutValues[14] << 4) + 0x7688;
    cellY = ((s32)x3_gPanelLayoutValues[15] << 4) + 0x7628;
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    labelHandle = x3_databaseTextGet(0xF);
    x3_xglFontDrawRightAlignedHalfCell(cellX & 0xFFF8, cellY & 0xFFF8, labelHandle, 16);
}

void x3_panelRecordInit(void *block);
void x3_panelBlockInit(PanelBlock *panelBlock);

/* Initialises the panel data block: its record, the origin and the inner block, with their sizes and offsets
 * taken from gPanelLayoutValues. */
void x3_dbEntryViewerLayoutInit(void) {
    x3_panelRecordInit(gPanelData);
    x3_vec2SetPosition(&panelData.origin, x3_gPanelLayoutValues[0], x3_gPanelLayoutValues[1]);
    x3_panelBlockInit(&panelData.inner);
    x3_vec2SetSize((PanelVec2 *)&panelData.inner, x3_gPanelLayoutValues[2], x3_gPanelLayoutValues[3]);
    x3_panelOuterClear(panelData.outerCleared);
    x3_vec2SetOffset((PanelVec2 *)panelData.outerCleared, x3_gPanelLayoutValues[14], x3_gPanelLayoutValues[15]);
}

void x3_njStringSetPosition(u8 *string, f32 x, f32 y);
void x3_njStringSetPositionB(u8 *string, f32 x, f32 y);
void x3_linedPanelSetOffset(void *header, f32 x, f32 y);
void x3_listFrameSetPlane(void *header);

/* Places the planes and strings of the panel frame relative to the lead position of the panel record, the five list
 * string positions from gPanelLayoutValues, and the line span of the list (11 or 7 rows by the status latch). */
void x3_panelFramePlace(void) {
    PanelRecord *panelRecord;
    u8 *frameBase;
    u8 *panelWord;
    s32 i;

    frameBase = gPanelBase + sizeof(PanelLead);
    panelRecord = (PanelRecord *)gPanelBase;
    x3_njPlaneSetOffset(frameBase, panelRecord->lead.x, panelRecord->lead.y);
    x3_njPlaneSetOffset(frameBase + 0x1C0, panelRecord->lead.x + 413.0f, panelRecord->lead.y);
    x3_njPlaneSetOffset(frameBase + 0x380, panelRecord->lead.x, panelRecord->lead.y + 47.0f);
    x3_njStringSetPosition(frameBase + 0xC0, panelRecord->lead.x + 9.0f, panelRecord->lead.y + 22.0f);
    x3_njStringSetPosition(frameBase + 0x280, panelRecord->lead.x + 424.0f, panelRecord->lead.y + 13.0f);
    x3_njStringSetPositionB(frameBase + 0x440, panelRecord->lead.x + 8.0f, panelRecord->lead.y + 9.0f + 47.0f);
    x3_linedPanelSetOffset(frameBase + 0x5F0, ((PanelVec2 *)panelRecord->frame.object)->x,
                        ((PanelVec2 *)panelRecord->frame.object)->y);
    x3_listFrameSetPlane(frameBase + 0x5F0);
    for (i = 0; i < 5; i++) {
        x3_njStringSetPosition(gPanelBase + 0x7D0 + i * 0x100, x3_gPanelLayoutValues[2 * i + 4],
                            x3_gPanelLayoutValues[2 * i + 5]);
    }
    panelWord = gPanelBase;
    if (((s8 *)panelWord)[0xD7D] != 0) {
        x3_njPlaneSetSize(471.0f, 315.0f, panelWord + 0x460);
        x3_njStringSetVisibleLineSpan(panelWord + 0x520, 11);
        return;
    }
    x3_njPlaneSetSize(471.0f, 194.0f, panelWord + 0x460);
    x3_njStringSetVisibleLineSpan(panelWord + 0x520, 7);
}

void x3_panelSlotDraw();
void x3_panelBlockDraw(PanelBlock *block);
void x3_panelCellLabelDraw(PanelVec2 *point);

/* Draws the frame of the panel: its two boxes and the frame rectangle at the lead origin, then the slot;
 * unless the frame is collapsed, also the object block and the cell label. */
void x3_dbEntryViewerDrawFrame(void) {
    u8 *frame;
    GsScreenRect rect;
    f32 y;
    f32 x;
    s32 right;
    s32 bottom;
    PanelRecord *panel;

    frame = gPanelFrame;
    x3_njPlaneDrawBoxBlend(frame, 0x22, 0x73201C1B, 0);
    panel = (PanelRecord *)(frame - sizeof(PanelLead));
    x3_njPlaneDrawBoxBlend(panel->frame.second, 0x22, 0x73201C1B, 0);
    x = panel->lead.x + 4.0f;
    y = panel->lead.y + 4.0f;
    right = (((s32)(x + 406.0f)) * 0x10) + 0x6FF8;
    bottom = (((s32)(y + 18.0f)) * 0x10) + 0x71F8;
    rect.left = (((s32)x) * 0x10) + 0x6FF8;
    rect.top = (((s32)y) * 0x10) + 0x71F8;
    rect.right = right;
    rect.bottom = bottom;
    x3_fontQueueRectTwoColors(&rect.left, 0x5A402C2C, 0x402C2C, 0x101);
    if (panel->frame.collapsed != 0) {
        x3_panelSlotDraw(&panel->lead.x);
        return;
    }
    x3_panelSlotDraw(&panel->lead.x);
    x3_panelBlockDraw(panel->frame.object);
    x3_panelCellLabelDraw(panel->frame.slot);
}

unsigned short x3_xglGetLanguageCode(char *dest);

/* The state block of gPanelBase: the state word at +0x8, the three image values at +0x1C. */
typedef struct PanelStateWords {
    s32 unmodeled_000[2];
    s32 state;
    unsigned char unmodeled_00C[0x10];
    s32 values[3];
} PanelStateWords;

/* Builds the jpeg path of the current panel image into dest: the path prefix, the language code, the image name prefix,
 * the number of the state's image value and the .jpg suffix. */
void x3_dbEntryViewerPicturePath(char *pathBuffer) {
    const char *pathPrefix;
    const char *middlePath = x3_gPanelJpegBaseName;
    char languageCode[4];
    char numberText[10];
    u8 panelStateBits;
    s32 valueSlot;
    s32 imageValue;

    pathPrefix = x3_gPanelJpegDir;
    memset(languageCode, 0, 4);
    memset(numberText, 0, 10);
    x3_xglGetLanguageCode(languageCode);
    panelStateBits = x3_gDatabaseEntryFlags[((PanelStateWords *)gPanelBase)->state];
    valueSlot = 0;
    if ((panelStateBits & 4) != 0) {
        valueSlot = 1;
    }
    if ((panelStateBits & 8) != 0) {
        valueSlot = 2;
    }
    imageValue = ((PanelStateWords *)gPanelBase)->values[valueSlot];
    sprintf(numberText, x3_gPanelImageNumberFormat, imageValue);
    strcpy(pathBuffer, pathPrefix);
    strcat(pathBuffer, languageCode);
    strcat(pathBuffer, middlePath);
    strcat(pathBuffer, numberText);
    strcat(pathBuffer, x3_gPanelJpegSuffix);
}

float x3_gPanelLayoutValues[16] = {16.0f, 47.0f,  13.0f, 301.0f, 20.0f, 315.0f, 20.0f,  333.0f,
                                20.0f, 351.0f, 20.0f, 369.0f, 20.0f, 387.0f, 289.0f, 288.0f};

const char x3_gPanelIntFormat[4] = "%d";

const char x3_gPanelNoLabel[4] = "No.";

const char x3_gPanelUnknownLabel[4] = "?"
                                   "?"
                                   "?";

const float x3_gPanelZoomDefault[1] = {1.7f};

/* .bss, autobss: the uninitialized data of this file, in address order. */
