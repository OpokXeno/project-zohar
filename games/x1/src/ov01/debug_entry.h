/*
 * Records of the battle data that the battle configuration screen and the debug dumps of
 * src/ov01/debug_entry.c read.
 *
 * The files that own these records keep them opaque (data_unit_org_get.c) or name only the
 * members their own readers use (main/chara_record.h, ov01/data_unit_org_get.h). The debug
 * screen prints every member, so it names them here. Each record has the size and the
 * offsets of the original, and the assertions below keep it congruent with the shared types
 * that describe the same bytes.
 */
#ifndef SRC_OV01_DEBUG_ENTRY_H
#define SRC_OV01_DEBUG_ENTRY_H

#include <stddef.h>

#include "shared.h"
#include "main/chara_record.h"
#include "ov01/data_unit_org_get.h"

/*
 * The stat block of a unit (0x34 bytes): the whole unit init record of dataUnitInitGet and
 * the head of the unit org record of dataUnitOrgGet. The captions are those the STAT page
 * prints.
 */
typedef struct DebugUnitParams {
    short maxHp;            /* +0x00 */
    short maxEp;            /* +0x02 */
    short str;              /* +0x04 */
    short vit;              /* +0x06 */
    short eatk;             /* +0x08 */
    short edef;             /* +0x0A */
    signed char hit;        /* +0x0C */
    signed char eva;        /* +0x0D */
    signed char agility;    /* +0x0E */
    signed char moveKindId; /* +0x0F */
    short atkRange;         /* +0x10 */
    short defRange;         /* +0x12 */
    signed char level;      /* +0x14 */
    signed char size;       /* +0x15: SS, S, M, L or LL */
    signed char cRate;      /* +0x16 */
    signed char ecap;       /* +0x17 */
    unsigned short weak;    /* +0x18 */
    unsigned short spec;    /* +0x1A */
    unsigned short flags;   /* +0x1C */
    short weight;           /* +0x1E */
    signed char bRate;      /* +0x20 */
    signed char bNum;       /* +0x21 */
    unsigned char unmodeled_22[0x24 - 0x22];
    unsigned short protect[8]; /* +0x24 */
} DebugUnitParams;

_Static_assert(sizeof(DebugUnitParams) == sizeof(UnitInitData), "the stat block is the unit init record");
_Static_assert(offsetof(DebugUnitParams, atkRange) == offsetof(UnitInitData, atkRange), "unit init record layout");
_Static_assert(offsetof(DebugUnitParams, defRange) == offsetof(UnitInitData, defRange), "unit init record layout");
_Static_assert(offsetof(DebugUnitParams, flags) == offsetof(UnitInitData, flags), "unit init record layout");

/* The unit org record (orgData[id - 1], 0x180 bytes), the record UnitOrgRecord of
 * main/chara_record.h describes. */
typedef struct DebugUnitOrgRecord {
    DebugUnitParams params; /* +0x00 */
    short hp;               /* +0x34 */
    short ep;               /* +0x36 */
    short charaId;          /* +0x38 */
    unsigned char unmodeled_3a[0x54 - 0x3A];
    short agwsId;                 /* +0x54 */
    short engineId;               /* +0x56 */
    short frameId;                /* +0x58 */
    signed char weaponVariant[3]; /* +0x5A */
    unsigned char unmodeled_5d;
    short weaponId[3];   /* +0x5E */
    short accessory[3];  /* +0x64 */
    short attachment[3]; /* +0x6A */
    unsigned char unmodeled_70[0x76 - 0x70];
    short norm[6];    /* +0x76 */
    short special[6]; /* +0x82 */
    short ether[12];  /* +0x8E */
    short skill[3];   /* +0xA6 */
    unsigned char unmodeled_ac[0x180 - 0xAC];
} DebugUnitOrgRecord;

_Static_assert(sizeof(DebugUnitOrgRecord) == sizeof(UnitOrgRecord), "unit org record size");
_Static_assert(offsetof(DebugUnitOrgRecord, params.level) == offsetof(UnitOrgRecord, level), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, params.flags) == offsetof(UnitOrgRecord, flags), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, hp) == offsetof(UnitOrgRecord, hp), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, agwsId) == offsetof(UnitOrgRecord, agwsId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, weaponVariant) == offsetof(UnitOrgRecord, weaponMount), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, weaponId) == offsetof(UnitOrgRecord, weaponId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, accessory) == offsetof(UnitOrgRecord, accessoryId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, attachment) == offsetof(UnitOrgRecord, bulletId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, special) == offsetof(UnitOrgRecord, techniqueId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, ether) == offsetof(UnitOrgRecord, etherId), "unit org record layout");
_Static_assert(offsetof(DebugUnitOrgRecord, skill) == offsetof(UnitOrgRecord, skillId), "unit org record layout");

/* The stat block of a unit init record. */
static inline const DebugUnitParams *debugUnitInitParams(const UnitInitData *record) {
    return (const DebugUnitParams *)record;
}

/* The initial normal techniques (0x0C bytes) and ethers (0x18 bytes) of a unit, as
 * dataNormInitGet and dataEtherInitGet return them. */
typedef struct DebugNormInit {
    short id[6];
} DebugNormInit;

typedef struct DebugEtherInit {
    short id[12];
} DebugEtherInit;

/* An item record of the battle data (0x14 bytes, dataItmGet). Bit 0x10 of target: the item
 * acts on the whole side. */
typedef struct DebugItemRecord {
    unsigned char unmodeled_00[8];
    unsigned char target; /* +0x08 */
    unsigned char unmodeled_09[0x14 - 0x09];
} DebugItemRecord;

/* A gain record of the battle data (dataGainGet): what defeating the unit gives. */
typedef struct DebugGainRecord {
    int exp;                /* +0x00: "EXP   =%8d" */
    unsigned short money;   /* +0x04: "MONEY =%8d" */
    unsigned char tp;       /* +0x06: "TP    =%4d" */
    unsigned char ep;       /* +0x07: "EP    =%4d" */
    unsigned char sp;       /* +0x08: "SP    =%4d" */
    unsigned char unmodeled_09;
    unsigned char layer[3]; /* +0x0A: "LAY =%3d" */
    unsigned char group[3]; /* +0x0D: "GRP =%3d" */
    unsigned char item[3];  /* +0x10: "ITEM =%3d" */
    unsigned char unmodeled_13;
} DebugGainRecord;

_Static_assert(sizeof(DebugGainRecord) == 0x14, "a gain record of the battle data is 0x14 bytes");

/* One Tech Attack slot of a player record with the captions of the SPEC dump. It is the
 * PlayerSpecialSlot of main/chara_record.h, which leaves +0x02 unnamed. */
typedef struct DebugSpecSlot {
    short id;   /* +0x00 */
    short spd;  /* +0x02 */
    short pow;  /* +0x04: PlayerSpecialSlot.levelAdjustment */
    short agl;  /* +0x06: PlayerSpecialSlot.waitAdjustment */
    short use;  /* +0x08: PlayerSpecialSlot.useCount */
    short kill; /* +0x0A: PlayerSpecialSlot.targetCount */
} DebugSpecSlot;

_Static_assert(sizeof(DebugSpecSlot) == sizeof(PlayerSpecialSlot), "special slot size");
_Static_assert(offsetof(DebugSpecSlot, pow) == offsetof(PlayerSpecialSlot, levelAdjustment), "special slot layout");
_Static_assert(offsetof(DebugSpecSlot, agl) == offsetof(PlayerSpecialSlot, waitAdjustment), "special slot layout");
_Static_assert(offsetof(DebugSpecSlot, use) == offsetof(PlayerSpecialSlot, useCount), "special slot layout");
_Static_assert(offsetof(DebugSpecSlot, kill) == offsetof(PlayerSpecialSlot, targetCount), "special slot layout");

/* The eight Tech Attack slots of a player record. */
static inline const DebugSpecSlot *debugSpecSlots(const PlayerRecord *record) {
    return (const DebugSpecSlot *)record->special;
}

/* An entry of the battle party table (plTbl of battle_init.c, PlUnitEntry there). */
typedef struct DebugPartyUnit {
    short player;   /* +0x00: the party id */
    short position; /* +0x02: the attack position, 1 to 9 */
    unsigned char unmodeled_04[4];
} DebugPartyUnit;

#endif /* SRC_OV01_DEBUG_ENTRY_H */
