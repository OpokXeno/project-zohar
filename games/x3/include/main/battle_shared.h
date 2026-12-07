/* header_harvest: hand-maintained (objects shared by main and the ov02 battle overlay; tools/header_harvest.py leaves
 * it alone). */
#ifndef INCLUDE_MAIN_BATTLE_SHARED_H
#define INCLUDE_MAIN_BATTLE_SHARED_H

#include "main/battle_stats.h"

/* Objects of src/main/battle_shared.c (and gBattleRequest of src/main/battleRequest.c), which the battle overlay (ov02)
 * and main read and write. */

/* Battle units: the key slots and the experience records have one entry each. */
#define BATTLE_UNIT_COUNT 18

typedef struct SbThreadEntry {
    int entryWord0; /* +0x00 */
    int entryWord4; /* +0x04: copied into BattleRequest.unk_00 */
    int threadSlot; /* +0x08 */
} SbThreadEntry;

/* The thread table made by RgDispModelFindByActor; its SbThreadEntry array starts at +0x150. */
typedef struct SbThreadEntryTable {
    int tableFlags; /* +0x00 */
    unsigned char unk_004[0x10 - 0x4];
    int tableTypeId; /* +0x10: must be 4 to start the threads */
    unsigned char unk_014[0x28 - 0x14];
    int unk_28; /* +0x28: passed to sbEventMessagePost */
    unsigned char unk_2C[0x150 - 0x2C];
    SbThreadEntry threadEntries[1]; /* +0x150 */
} SbThreadEntryTable;

/* BattleRequest.threadFlags bit set by main gameSuspendPlaceScript when it saves currentThreadSlot. */
#define BATTLE_REQUEST_SLOT_SAVED 0x20

typedef struct BattleRequest {
    int unk_00;       /* +0x00 */
    int unk_04;       /* +0x04 */
    int unk_08[4];    /* +0x08: 16 bytes copied from the game loop runtime */
    int battleFlags;  /* +0x18 */
    int resumeAction; /* +0x1C: selects the resume action in gameApplyResumeAction; battleResultRunOnce skips its run
                         when it is 2 */
    int battleMode;   /* +0x20 */
    int enemySlot;    /* +0x24 */
    SbThreadEntryTable *enemyRecord; /* +0x28 */
} BattleRequest;

typedef struct ExpRecord {
    int exp;                              /* +0x00 */
    int expToNext;                        /* +0x04: points left to the next level */
    int skillPoints;                      /* +0x08 */
    unsigned short growth[11];            /* +0x0C: the applied part of PartyGrowthEntry's growth targets */
    unsigned char learnedEthers[11];      /* +0x22: one bit per slot number */
    unsigned char learnedTechAttacks[11]; /* +0x2D: one bit per item number */
    unsigned char learnedSkills[15];      /* +0x38 */
    unsigned char unmodeled_47[1];
    short specialAttacks[4]; /* +0x48: action numbers, 0 for a free entry */
    union {                  /* +0x50: the use count of each action key */
        unsigned short up;
        short sv;
    } actionCounts[4];
} ExpRecord;

/* The battle counters of one party member. */
typedef struct BattlePlayerCounter {
    signed char level;    /* +0x00 */
    int battleEntryCount; /* +0x04 */
    int skillCount;       /* +0x08 */
    short weaponLeft;     /* +0x0C: the left and right weapon, the armor and the accessories */
    short weaponRight;
    short armor;
    short accessories[3]; /* +0x12 */
} BattlePlayerCounter;

/* The battle counters of one E.S. (units 13..16). */
typedef struct BattleEsCounter {
    int battleEntryCount; /* +0x00 */
    short weaponLeft;     /* +0x04: the left and right weapon, the parts and the disks */
    short weaponRight;
    short frame;
    short generator;
    short cpu;
    short disks[10]; /* +0x0E */
} BattleEsCounter;

/* The battles of one mode, then the ones with a formation of gBossFormationIds (the bosses). */
typedef struct BattleModeCounter {
    int count;      /* +0x00 */
    int frames;     /* +0x04 */
    int turns;      /* +0x08 */
    int bossCount;  /* +0x0C */
    int bossFrames; /* +0x10 */
    int bossTurns;  /* +0x14 */
} BattleModeCounter;

typedef struct BattleCounterBody {
    BattlePlayerCounter players[10]; /* +0x000 */
    BattleEsCounter es[4];           /* +0x0F0 */
    BattleModeCounter modes[2];      /* +0x180 */
    int artsUses[88];                /* +0x1B0: the use count; the top bit is set when a unit owns the item */
    int etherUses[88];               /* +0x310 */
    int specialUses[54];             /* +0x470 */
} BattleCounterBody;

typedef struct BattleCounterBlock {
    int startPosition;      /* +0x000: a message number */
    int endPosition;        /* +0x004 */
    BattleCounterBody body; /* +0x008 */
    int playTime;           /* +0x550: seconds */
    int battleCount;        /* +0x554 */
    int escapeCount;        /* +0x558: battles with the advance status 3 */
    int gold;               /* +0x55C */
    int segmentCount;       /* +0x560 */
    int boostCount;         /* +0x564 */
    int chargeCount;        /* +0x568 */
} BattleCounterBlock;

/* Where a unit starts the battle. */
typedef struct FormationRecord {
    int entryId;  /* +0x00: the unit key, 0 for none */
    int x;        /* +0x04: percent */
    int z;        /* +0x08: percent */
    float facing; /* +0x0C */
} FormationRecord;

/* The save code copies both record tables whole, as words. */
#define PARTY_RECORD_WORDS 16
#define ENEMY_RECORD_WORDS 24
#define PARTY_RECORD_COUNT 4
#define ENEMY_RECORD_COUNT 6

/* The battle status words the save code copies: +0x00 compared with 0x63 in ov02. */
typedef struct BattleStatusBlock {
    int statusWords[11];
} BattleStatusBlock;

/* The battle data file loaded by ov02: a section table, then the sections. */
#define BATTLE_DATA_BYTES 0x20000

extern BattleRequest x3_gBattleRequest;
extern BattleStats x3_gBattleKeySlots[];
extern ExpRecord x3_gExpRecords[];
extern int x3_partyRecordTable[];
extern int x3_enemyRecordTable[];
extern BattleStatusBlock x3_gBattleStatusBlock;
extern BattleCounterBlock x3_gBattleCounters;
extern unsigned char x3_battleDataSectionTable[];

/* Layout of the experience record ExpRecord (main/battle_shared.h): EXP_RECORD_SIZE bytes per record. The flag arrays
 * hold 11 bytes of slot flags, 11 bytes of item flags and 15 bytes of flag bits. */
#define EXP_RECORD_SIZE 0x58
#define EXP_ETHER_BITS 0x58
#define EXP_ITEM_FLAG_BITS 0x58
#define EXP_SKILL_BITS 120
#define EXP_RECORD_ACTION_KEYS 4
#define EXP_RECORD_GROWTH_COUNT 11

/* The top bit of an artsUses, etherUses or specialUses entry: the unit owns the number. Its low 31 bits are the use
 * count. */
#define BATTLE_COUNTER_OWNED_FLAG 0x80000000

/* The array sizes of BattleCounterBody: item numbers 1..88 index artsUses, slot numbers 1..88 etherUses, action key
 * numbers 1..54 specialUses. */
#define ITEM_NUMBER_COUNT 0x58
#define SLOT_NUMBER_COUNT 0x58
#define ACTION_KEY_NUMBER_COUNT 0x36

/* escapeCount counts the battles whose advance status is 3. */
#define ADVANCE_STATUS_ESCAPED 3

/* The top bit of an artsUses, etherUses or specialUses entry: the unit owns the number. The low 31 bits are the count.
 */
#define BATTLE_COUNTER_USE_MASK 0x7FFFFFFF

/* One hour and one minute, in seconds. */
#define SECONDS_PER_HOUR 3600
#define SECONDS_PER_MINUTE 60

#endif
