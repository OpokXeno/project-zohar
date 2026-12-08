/* header_harvest: hand-maintained (owner header of main/tu176; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PARTYROSTER_H
#define INCLUDE_MAIN_PARTYROSTER_H

/* Types owned by main/tu176 and shared with other TUs. */

#include "main/padStatus.h"
#include "shared.h"

/* First entry id of roster 1; lower ids belong to roster 0. */
#define BATTLE_ROSTER1_FIRST_ENTRY_ID 0xD
/* Last roster 1 entry id battleRosterLinkedEntryIdGet has linked ids for. */
#define BATTLE_ROSTER1_LAST_ENTRY_ID 0x10
/* Exclusive upper bound on the index used by the cursor setter and the cursor scans; not an entry-count check. */
#define BATTLE_ROSTER_CURSOR_ENTRY_COUNT 3
/* A roster 0 entry the cursor selects must have an id below this. */
#define BATTLE_ROSTER0_CURSOR_ENTRY_ID_LIMIT 8

/* 0x10-byte roster of the table at gBattleRosterTable: roster 0 holds entry ids below 0xD (at most 7),
   roster 1 the ids from 0xD on (at most 4). */
typedef struct BattleRoster {
    u8 entryIdCount;  /* +0x00 */
    u8 cursor;        /* +0x01: index of the selected entry */
    u8 entryIds[0xE]; /* +0x02 */
} BattleRoster;

/* The two rosters, the part of gBattleRosterTable that scriptPartySnapshotSave (VM native ptSaveUMNParty) copies
   into the save header as one block. */
typedef struct BattleRosterPair {
    BattleRoster rosters[2]; /* +0x00 */
} BattleRosterPair;

/* 0x24-byte per-character record of gBattleRosterTable, from +0x28, indexed by character id (ids 0xD.. are the
   E.S. units of roster 1). skillBoardRowBitTest addresses the skill-board bits as
   [recordNumber * 0x24 + (slotNumber >> 1) * 8 + fieldDisplacement], the high nibble for odd slots; an E.S. unit has
   no skill board and keeps its unit-skill count and cost in the first two bytes instead. equipSlotGet returns the
   address of newGameDefaults[0] for equipment slots 0 and 5 and of newGameDefaults[1] for slot 6. */
typedef struct BattleCharacterRecord {
    union {
        /* +0x00: learned skill-board nodes, byte [(page >> 1) * 8 + row], bit column of the low nibble for even pages
           and of the high nibble for odd pages */
        u8 recordSlotBits[0x20];
        struct {
            u8 skillCount; /* +0x00: E.S. unit: installed unit skills (equipment slots 10..19), below 10 */
            u8 skillCost;  /* +0x01: E.S. unit: summed EquipRecord.cost of those skills */
        };
    };
    s16 newGameDefaults[2]; /* +0x20: the two slots newGameStateReset gives a starting value */
} BattleCharacterRecord;

/* gBattleRosterTable, 0x2B0 bytes (newGameStateReset clears it with one memset). The game also addresses parts of it
   through their own symbols: gBattleRosterCursors (+0x01), gBattleRosterEntryIds (+0x02), D_003E6BA0 (+0x20, the base
   the unit-skill functions add character * 0x24 + 8 to), gBattleCurrentRosterIndex (+0x26), D_003E6BA7 (+0x27,
   unlockFlags), gRecordSlotBitTable (+0x28, characters[0]), D_003E6BC8 (+0x48, characters[0].newGameDefaults). */
typedef struct BattleRosterTable {
    BattleRosterPair rosterPair; /* +0x00 */
    s32 entryMask;               /* +0x20: bitmask read by testFlagBit */
    s8 firstGuestEntryId;        /* +0x24: battleRosterHeaderPairSet (ptSetGuest) */
    s8 secondGuestEntryId;       /* +0x25 */
    u8 currentRosterIndex;       /* +0x26 */
    /* +0x27: bit 0 written by scriptRosterUnlockSet; bits 0x04, 0x08 and 0x10 open rows 1-2, 3-4 and 5-6 of the
       skill-board pages 2 and 3 */
    u8 unlockFlags;
    BattleCharacterRecord characters[(0x2B0 - 0x28) / 0x24]; /* +0x28: 18 records */
} BattleRosterTable;

/* Play-state header at gSaveGameHeader, 0x2C bytes (newGameStateReset clears it): the start time of the game, the
   copy of the roster pair scriptPartySnapshotSave (ptSaveUMNParty) takes, and the memory-card port and file of the
   last save. */
typedef struct SaveGameHeader {
    s32 startTime;                /* +0x00: xglClockDayTime2UInt of the new-game clock */
    BattleRosterPair roster;      /* +0x04: copied from gBattleRosterTable.rosterPair */
    u8 snapshotFlags;             /* +0x24: bit 1 set by scriptPartySnapshotSave */
    u8 port;                      /* +0x25 */
    u8 fileIndex;                 /* +0x26 */
    u8 menuCursors[3];            /* +0x27: main list, roster 0 and roster 1 cursors */
    u8 unmodeled_2A[0x2C - 0x2A]; /* +0x2A */
} SaveGameHeader;

/* 0xC-byte Yes/No choice prompt (choicePromptInit / choicePromptInitNoText, choicePromptUpdate, choicePromptDraw). The
   save screen embeds one at +0x5B610; other screens embed more of them. */
typedef struct ChoicePrompt {
    const char *text;     /* +0x00: title text, drawn above the Yes/No pair */
    s32 width;            /* +0x04: box width, at least the text width + 0x30 */
    u8 state;             /* +0x08: selected answer (0 = message 0x74, 1 = message 0x75) */
    u8 firstAnswerWeight; /* +0x09: highlight weight of the first answer, (1 - state) << 7 at init */
    s8 fadeIn;            /* +0x0A: fade-in level, 0 at init; the fade stops when it goes firstAnswerWeight */
    u8 fadeOut;           /* +0x0B: fade-out level, 0x80 until choicePromptClose starts the fade out */
} ChoicePrompt;

/* One save file of the card directory, as read into the file list. */
typedef struct McFileEntry {
    u32 playTime;     /* +0x00 */
    s32 unmodeled04;  /* +0x04 */
    s32 textIds[2];   /* +0x08: message ids of the two text lines, 0 = none */
    s16 row;          /* +0x10 */
    s16 rowSecond;    /* +0x12 */
    s8 rowFlag;       /* +0x14 */
    u8 fileState;     /* +0x15: file state */
    u8 pictureState;  /* +0x16: picture slot state */
    u8 thumbnailSlot; /* +0x17: slot that loads the entry */
} McFileEntry;

/* Save file list (the save screen) with its scroll bar (mcFileListScrollInit, mcFileListScrollAdd,
   mcFileListScrollStep). It starts with the 0x1C-byte DrawEntry (drawEntryReset / SetValue / SetFlag / SetAlpha /
   SetScale) that draws the bar; that entry's f32 at +0x10 is the scale base mcFileListScrollStep multiplies by. The
   save screen embeds the list at +0x5B61C. mcFileListScrollAdd moves position (+0x20) and clamps it to 0..scrollLimit
   (+0x1C); mcFileListScrollStep steps previousCursor (+0x1E) toward position. */
typedef struct McFileList {
    u8 unmodeled_00[0x10]; /* +0x00: DrawEntry */
    f32 spriteOffset;      /* +0x10: DrawEntry spriteOffset, the scale base of the bar */
    u8 unmodeled_14[0x1C - 0x14];
    s16 scrollLimit;   /* +0x1C: scroll limit: upper limit of position */
    s16 shownPosition; /* +0x1E: shown scroll position, stepped toward position */
    u16 position;      /* +0x20: u16, mcFileListScrollAdd loads it with lhu */
    u8 unmodeled_22[2];
    SteppedValue drawAlpha;      /* +0x24: the alpha of the current screen, stepped toward its target */
    SteppedValue fadingAlpha;    /* +0x28: the alpha of the screen that fades out */
    u16 portResult[2];           /* +0x2C, indexed by port */
    McFileEntry fileEntries[50]; /* +0x30 */
    s32 freeSize;                /* +0x4E0 */
    s32 scroll;                  /* +0x4E4 */
    s32 fadeBase;                /* +0x4E8 */
    s32 scrollTarget;            /* +0x4EC */
} McFileList;

/* The roster table, the save header and the file list keep their original sizes: the first two are saved and the
   list sits inside the save screen. None of them holds a pointer. */
_Static_assert(sizeof(BattleCharacterRecord) == 0x24, "BattleCharacterRecord size");
_Static_assert(sizeof(BattleRosterTable) == 0x2B0, "BattleRosterTable size");
_Static_assert(sizeof(SaveGameHeader) == 0x2C, "SaveGameHeader size");
_Static_assert(sizeof(McFileEntry) == 0x18, "McFileEntry size");
_Static_assert(sizeof(McFileList) == 0x4F0, "McFileList size");

extern BattleRosterTable x3_gBattleRosterTable;
extern SaveGameHeader x3_gSaveGameHeader;

void x3_choicePromptInit(ChoicePrompt *gauge, const char *text, s32 stepDelta, s32 width);
void x3_choicePromptInitNoText(ChoicePrompt *gauge, s32 stepDelta);
s32 x3_choicePromptUpdate(ChoicePrompt *gauge, s32 active);
void x3_choicePromptClose(ChoicePrompt *gauge);
void x3_choicePromptDraw(ChoicePrompt *gauge, s32 visible, s32 y);
void x3_mcFileListScrollInit(McFileList *fileList, s32 position, s32 cursor);
void x3_mcFileListScrollAdd(McFileList *fileList, s16 delta);
void x3_mcFileListScrollStep(McFileList *fileList, u16 step);
s32 x3_helpLineGetOffset(void);
s32 x3_testFlagBit(s32 bitIndex);
void x3_newGameStateReset(void);
BattleRoster *x3_battleRosterGet(s32 rosterIndex);
s32 x3_battleRosterEntryIdCountGet(s32 rosterIndex);
s32 x3_battleRosterEntryIdGet(s32 entryIdIndex, s32 rosterIndex);
s32 x3_battleRosterCursorEntryIdGet(s32 rosterIndex);
s32 x3_battleCurrentRosterEntryCountGet(void);
s32 x3_battleCurrentRosterEntryIdGet(s32 entryIdIndex);
s32 x3_battleCurrentRosterCursorEntryIdGet(void);
s32 x3_battleRosterHasEntryId(s32 entryId);
void x3_battleCurrentRosterIndexSet(s32 rosterIndex);
void x3_battleRosterEntryIdAdd(s32 entryId);
void x3_battleRosterEntryIdRemove(s32 entryId);
void x3_battleRosterPairReset(void);
void x3_battleRosterEntrySwap(s32 indexA, s32 indexB, s32 rosterIndex);
s32 x3_battleRosterCursorSet(s32 index, s32 rosterIndex);
s32 x3_battleCurrentRosterCursorAdvance(void);
s32 x3_battleRosterEntryIdIndexGet(s32 entryId);
void x3_battleUpdateEntryKinds(s32 firstEntryId, s32 secondEntryId, s32 thirdEntryId);
s32 x3_battleCurrentRosterIndexGet(void);
void x3_battleRosterHeaderPairSet(s32 firstGuestEntryId, s32 secondGuestEntryId);
s32 x3_battleRosterLinkedEntryIdGet(s32 entryId, s32 index);

/* Sets the alpha of cell index of the frame sheet (a grid of the menu windows). */
struct TiFrameSheet;
void x3_sheetFrameSetCellAlpha(struct TiFrameSheet *sheet, s32 index, u64 alpha);

#endif /* INCLUDE_MAIN_PARTYROSTER_H */
