#ifndef INCLUDE_MAIN_CHARA_RECORD_H
#define INCLUDE_MAIN_CHARA_RECORD_H

#include "shared.h"
#include <stddef.h>

/*
 * The two per-character records the growth screens of the main menu (ether,
 * technique and skill pages) read and write. Both are arrays in main memory
 * that the save copies whole (GamePushSaveDataUser), so every member keeps the
 * width and the offset of the original. Members are named only where a reader
 * gives the field a role. The battle overlay keeps its own bounded views of the
 * same records (src/ov01/calc.h CalcCharParaData, src/ov01/data_unit_org_get.h
 * PlCharacter); they describe the same bytes.
 */

/*
 * One Tech Attack slot of a player record (special[n], 12 bytes). dataSpecLearnSet
 * writes the learned technique id at +0x00. The tech screen writes the level and
 * wait adjustments (MenuTecTLevUp, MenuTecWaitUp) and reads the use and target
 * counts it shows on the upgrade rows.
 */
typedef struct PlayerSpecialSlot {
    short id;              /* +0x00: the learned technique id, 0 when empty */
    unsigned char unmodeled_02[2];
    short levelAdjustment; /* +0x04: level * 3 - 3 after a TECH upgrade */
    short waitAdjustment;  /* +0x06: the wait value after a WAIT upgrade */
    short useCount;        /* +0x08 */
    short targetCount;     /* +0x0A */
} PlayerSpecialSlot;

/*
 * The player record, plChaData[cid - 1] (0xA8 bytes), returned by dataPlChaGet.
 * The names of +0x00 to +0x27 are the captions the battle debug page prints for
 * them. The three point pools are capped at 9999.
 */
typedef struct PlayerRecord {
    int exp;                        /* +0x00 */
    int next_exp;                   /* +0x04 */
    short wait_offset;              /* +0x08 */
    short wait_count;               /* +0x0A */
    int tech_points;                /* +0x0C: T.Pts */
    int ether_points;               /* +0x10: E.Pts */
    int skill_points;               /* +0x14: S.Pts */
    short growth[8];                /* +0x18 */
    signed char learnedEther[16];   /* +0x28: bit (id - 1) for ether ids 1..128 */
    signed char learnedSkill[16];   /* +0x38: bit (id - 1) for skill ids */
    PlayerSpecialSlot special[8];   /* +0x48: the character's Tech Attacks */
} PlayerRecord;

_Static_assert(sizeof(PlayerSpecialSlot) == 0x0C, "a special technique slot is 12 bytes");
_Static_assert(offsetof(PlayerRecord, tech_points) == 0x0C, "player record layout");
_Static_assert(offsetof(PlayerRecord, learnedEther) == 0x28, "player record layout");
_Static_assert(offsetof(PlayerRecord, learnedSkill) == 0x38, "player record layout");
_Static_assert(offsetof(PlayerRecord, special) == 0x48, "player record layout");
_Static_assert(sizeof(PlayerRecord) == 0xA8, "a player record is 0xA8 bytes");

#define UNIT_ORG_ETHER_SLOTS 12
#define UNIT_ORG_TECHNIQUE_SLOTS 6
#define UNIT_ORG_SKILL_SLOTS 3

/*
 * The unit record, orgData[id - 1] (0x180 bytes), returned by dataUnitOrgGet for
 * the characters (1 to 12), the soldiers (13 to 16) and the A.G.W.S. (17 to 32).
 */
typedef struct UnitOrgRecord {
    short maxHp;        /* +0x00 */
    short maxEp;        /* +0x02 */
    short attack;       /* +0x04: Str */
    short phyDefense;   /* +0x06: Vit */
    short magAttack;    /* +0x08: Eatk */
    short magDefense;   /* +0x0A: Edef */
    signed char hitStat;   /* +0x0C: Dex */
    signed char evadeStat; /* +0x0D: Eva */
    unsigned char unmodeled_0e[6];
    signed char level;  /* +0x14 */
    unsigned char unmodeled_15[2];
    signed char capUsed; /* +0x17: the Wt of the set ethers, at most 12 */
    unsigned char unmodeled_18[4];
    unsigned short flags; /* +0x1C */
    unsigned char unmodeled_1e[0x34 - 0x1E];
    short hp;           /* +0x34 */
    short ep;           /* +0x36 */
    unsigned char unmodeled_38[0x54 - 0x38];
    short agwsId;       /* +0x54: the A.G.W.S. this character pilots */
    short engineId;     /* +0x56 */
    short frameId;      /* +0x58 */
    signed char weaponMount[3]; /* +0x5A */
    unsigned char unmodeled_5d;
    short weaponId[3];    /* +0x5E */
    short accessoryId[3]; /* +0x64 */
    short bulletId[3];    /* +0x6A */
    unsigned char unmodeled_70[0x82 - 0x70];
    short techniqueId[UNIT_ORG_TECHNIQUE_SLOTS]; /* +0x82: the Tech Attacks set in the six slots */
    short etherId[UNIT_ORG_ETHER_SLOTS];         /* +0x8E: the ethers set */
    short skillId[UNIT_ORG_SKILL_SLOTS];         /* +0xA6: the skills set */
    unsigned char unmodeled_ac[0x180 - 0xAC];
} UnitOrgRecord;

_Static_assert(offsetof(UnitOrgRecord, level) == 0x14, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, capUsed) == 0x17, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, flags) == 0x1C, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, hp) == 0x34, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, agwsId) == 0x54, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, weaponId) == 0x5E, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, techniqueId) == 0x82, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, etherId) == 0x8E, "unit record layout");
_Static_assert(offsetof(UnitOrgRecord, skillId) == 0xA6, "unit record layout");
_Static_assert(sizeof(UnitOrgRecord) == 0x180, "a unit record is 0x180 bytes");

#endif /* INCLUDE_MAIN_CHARA_RECORD_H */
