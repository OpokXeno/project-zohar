/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV02_BATTLE_DATA_RECORDS_H
#define INCLUDE_OV02_BATTLE_DATA_RECORDS_H

#include "ov02/calc_hit.h"

#include "shared.h"
#include "ov02/robo.h"

/* CombatCommand.flags */
#define BATTLE_SLOT_OWNER_VOICE 0x01   /* unitCmdPlayOwnerSound plays the command's sound */
#define BATTLE_SLOT_TARGETS_ARG_A 0x02 /* the command targets through commandArgA, not commandArgB */
#define BATTLE_SLOT_SHOT 0x20 /* unitCmdStartSlotCode and unitCmdStartSlotCodeRefresh refresh when the actor is done   \
                               */
/* The target reacts once to the whole command (actionApplySefFlags), unitCmdShortStep skips the z move of its step 1,
 * and only a unit with motionFlags bit 0x10 that does not face away can be the target. */
#define BATTLE_SLOT_SINGLE_REACTION 0x40

/* CombatCommand.moveFlags: the command neither sets up nor runs its short z move. */
#define BATTLE_SLOT_NO_SHORT_STEP 0x80

/* CombatCommand.flags of an item or a slot entry: it is used on the whole party. */
#define ITEM_TARGETS_PARTY 0x08

/* CombatCommand.readyFlags and EquipRecord.flags: the item cannot be sold (the shop's sell list, main/tu187). */
#define ITEM_NOT_SELLABLE 0x20

/* CombatCommand.classFlags of a category 0 item: what it restores. */
#define ITEM_RESTORES_HP 0x01
#define ITEM_RESTORES_EP 0x02
#define ITEM_RESTORES_STATS 0x10
#define ITEM_RESTORES_EXPERIENCE 0x20
/* The item can always be used. */
#define ITEM_ALWAYS_USABLE 0x80

/* CombatCommand.actionMask of an ITEM_RESTORES_STATS item: the BattleStats fields it raises (caps 999 for the shorts,
 * 99 for the bytes, 9999 for maxHp, 999 for maxEp, 100 for gaugePercent). */
#define ITEM_RAISES_PHYS_ATTACK 0x0010
#define ITEM_RAISES_PHYS_DEFENCE 0x0020
#define ITEM_RAISES_HIT_RATE 0x0040
#define ITEM_RAISES_EVADE_RATE 0x0080
#define ITEM_RAISES_MAG_ATTACK 0x0100
#define ITEM_RAISES_MAG_DEFENCE 0x0200
#define ITEM_RAISES_ROLL_BIAS 0x0400
#define ITEM_RAISES_CRIT_RATE 0x0800
#define ITEM_RAISES_MAX_HP 0x1000
#define ITEM_RAISES_MAX_EP 0x2000
#define ITEM_RAISES_GAUGE 0x4000

/* A stat and what an equipped item adds to it. */
typedef struct StatDelta {
    s8 kind;
    s8 amount;
} StatDelta;

/* An equipment record. The tables have strides of 0x14 to 0x1C bytes; what +0x10 holds depends on the table. Main
 * reads the item records of categories 1..7 through ItemData (main/equipSkill.h) as ItemEquipRecord, a 2-aligned view,
 * so price reads there compile to lwl/lwr while ov02/battle_unit_equip still reads maxHp with lw. Category 6 entries
 * are 0x14 bytes and category 7 entries 0x18, so cost ends inside the entry: the unit-skill install test reads both
 * with lh, the skillCost sum adds the low byte of cost. */
typedef struct EquipRecord {
    u8 unmodeled_00[0x04];
    u16 flags;          /* +0x04: ITEM_NOT_SELLABLE */
    u16 equipType;      /* +0x06: category 3 compares it with gEquipKindTypes */
    UnalignedU32 price __attribute__((packed)); /* +0x08 */
    u16 characterMask;  /* +0x0C: bit (character - 1) = the character can equip the item */
    s8 unk_0E;          /* +0x0E: what battleEntryByteByKind returns, not sure */
    u8 unk_0F;
    union {                  /* +0x10 */
        StatDelta deltas[4]; /* template and profile entries: the stats an item changes */
        u8 items[4];         /* target and motion entries: numbers of pool entries */
        s32 maxHp;           /* def entries */
        u16 maxEp;           /* sequence entries */
        struct {
            s16 capacity; /* +0x10: category 6 (E.S. parts), the skill cost it can carry */
            u8 unmodeled_12[0x14 - 0x12];
            s16 cost; /* +0x14: category 7, the cost of a skill */
        };
    };
    u8 unmodeled_18[0x1A - 0x18];
    s8 joint;      /* +0x1A: template entries: the joint the weapon is attached to */
    s8 techNumber; /* +0x1B: template entries: 1-based entry of the actor's normal tech list */
} EquipRecord;

/* An item of the pool; value is unaligned. */
typedef struct ItemPoolEntry {
    u8 unmodeled_00[8];
    u16 kind;                          /* +0x08 */
    u16 flags;                         /* +0x0A */
    s32 value __attribute__((packed)); /* +0x0C */
} ItemPoolEntry;

/* A status of a row (8 bytes). */
typedef struct StatRowRecord {
    s16 nameOffset; /* +0x00 */
    s16 helpOffset; /* +0x02 */
    s16 turns;      /* +0x04: what calcStatSetBit stores for the status */
    s16 unk_06;
} StatRowRecord;

/* The growth of a party member (0x2C bytes). */
typedef struct PartyGrowthEntry {
    u8 unmodeled_00[6];
    struct {
        u8 unmodeled_00[0x10];
        u16 target[11]; /* +0x16: the totals at level 100 */
    } growth;
} PartyGrowthEntry;

/* The kinds of a learn table entry (LearnGroupEntry.kind), dispatched by groupEntryApply: an ether, a tech attack, a
 * special attack or a skill. */
enum GroupEntryKind {
    GROUP_KIND_ETHER = 1,
    GROUP_KIND_TECH_ATTACK = 2,
    GROUP_KIND_SPECIAL_ATTACK = 3,
    GROUP_KIND_SKILL = 4
};

/* An entry of a group: what a party member learns. */
typedef struct LearnGroupEntry {
    u8 kind;
    u8 id;
} LearnGroupEntry;

typedef struct LearnGroup {
    LearnGroupEntry entries[10];
} LearnGroup;

/* An enemy formation (8 bytes). */
typedef struct BlockEntry {
    u8 ids[5]; /* +0x00: the unit keys, 0 for none */
    s8 unk_05;
    u8 unk_06; /* +0x06: the rank it needs, 0 for any */
} BlockEntry;

/* A drop record (0x14 bytes) of an enemy unit. */
typedef struct DropRecord {
    s32 exp __attribute__((packed)); /* +0x00: experience */
    s16 skillPoints;                 /* +0x04 */
    s16 money;                       /* +0x06 */
    u8 chanceB;                      /* +0x08 */
    u8 chanceA;                      /* +0x09 */
    u8 unk_0A;
    u8 categoryB;     /* +0x0B */
    u8 categoryA;     /* +0x0C */
    u8 firstCategory; /* +0x0D: 0 when there is no first drop */
    u8 itemNumberB;   /* +0x0E */
    u8 itemNumberA;   /* +0x0F */
    u8 firstId;       /* +0x10 */
    u8 unmodeled_11[0x14 - 0x11];
} DropRecord;

/* A packed word of the word table (battleExpNeededGet): the experience needed for one level. */
typedef struct PackedExpWord {
    s32 expForLevel;
} __attribute__((packed)) PackedExpWord;

u8 *x3_battleDataSectionGet(s32 sectionOffset);
char *x3_battleNameOrHelpGet(u8 *table, s16 *offsets, s32 field);
char *x3_battleNameOrHelpGetB(u8 *table, s16 *offsets, s32 field);
BattleStats *x3_batUnitRecordGet(s32 entryNumber);
s16 *x3_unitCommandListGet(s32 entryNumber);

/* The command record entryNumber of each table, 0 for entry 0. The records of battleCommandEntryGet and
 * battleEtherEntryGet are 0x20 bytes: they end before CombatCommand.values. */
CombatCommand *x3_battleCommandEntryGet(s32 entryNumber);
CombatCommand *x3_battleArtsEntryGet(s32 entryNumber);
CombatCommand *x3_battleEtherEntryGet(s32 entryNumber);
CombatCommand *x3_battleSpecialEntryGet(s32 entryNumber);
CombatCommand *x3_battleItemRecordGet(s32 entryNumber);

StatRowRecord *x3_battlePairEntryGet(s32 set, s32 entryNumber);
ItemPoolEntry *x3_battleSkillEntryGet(s32 entryNumber);
EquipRecord *x3_battleAccessoryEntryGet(s32 entryNumber);
EquipRecord *x3_battleWeaponEntryGet(s32 entryNumber);
EquipRecord *x3_battleArmorEntryGet(s32 entryNumber);
EquipRecord *x3_battleEsFrameEntryGet(s32 entryNumber);
EquipRecord *x3_battleEsGeneratorEntryGet(s32 entryNumber);
EquipRecord *x3_battleEsCpuEntryGet(s32 entryNumber);
EquipRecord *x3_battleEsDiskEntryGet(s32 entryNumber);
u8 *x3_battleExpNeededGet(s32 entryNumber);
PartyGrowthEntry *x3_battleGrowthEntryGet(s32 entryNumber);
DropRecord *x3_battleDropRecordGet(s32 entryNumber);
LearnGroup *x3_battleLevelLearnEntryGet(s32 entryNumber);
s16 *x3_battleEnemyFlagsGet(s32 entryNumber);
BlockEntry *x3_battleFormationEntryGet(s32 entryNumber);
s32 x3_battleEntryByteByKind(s32 kind, s32 entryNumber);

/* Constants first named in ov02/target_queue.c. */

/* Pool entry kinds (ItemPoolEntry.kind) handled by unitApplyPoolItem. */
#define POOL_KIND_STAT 1
#define POOL_KIND_RESIST 4

/* Stat bits of a POOL_KIND_STAT entry (ItemPoolEntry.flags): each one changes the stat named after it. */
#define POOL_STAT_PHYS_ATTACK 0x1
#define POOL_STAT_PHYS_DEFENCE 0x2
#define POOL_STAT_HIT_RATE 0x4
#define POOL_STAT_EVADE_RATE 0x8
#define POOL_STAT_MAG_ATTACK 0x10
#define POOL_STAT_MAG_DEFENCE 0x20
#define POOL_STAT_ROLL_BIAS 0x40
#define POOL_STAT_CRIT_RATE 0x80
#define POOL_STAT_MAX_HP 0x100
#define POOL_STAT_MAX_EP 0x200
#define POOL_STAT_MAX_BREAK 0x400
#define POOL_STAT_GAUGE_PERCENT 0x800

/* Section ids of battleDataSectionTable shared by the record accessors (battle_data_records.c) and the text accessors
 * (battle_text.c), with the record size and entry ranges they use. */
#define SECTION_UNIT_STATS_LOW 0x08  /* BattleStats of units 1..17 */
#define SECTION_UNIT_STATS_HIGH 0x0C /* BattleStats of units from BATTLE_UNIT_COUNT on */
#define SECTION_COMMAND_LOW 0x18     /* CombatCommand records of entries 1..98 */
#define SECTION_COMMAND_HIGH 0x1C    /* CombatCommand records of entries from 0x63 on */
#define SECTION_ETHER 0x20           /* Ether records */
#define SECTION_ARTS 0x24            /* Arts records */
#define SECTION_SPECIAL 0x28         /* special move records */
#define SECTION_BATTLE_ITEM 0x2C     /* item records */
#define SECTION_PAIR_A 0x30          /* StatRowRecord pairs, pairSet 0 */
#define SECTION_PAIR_B 0x34          /* StatRowRecord pairs, pairSet 1 */
#define SECTION_POOL 0x38
#define SECTION_ACCESSORY 0x3C /* accessory records */
#define SECTION_WEAPON 0x40
#define SECTION_ARMOR 0x44
#define SECTION_ES_FRAME 0x48
#define SECTION_ES_GENERATOR 0x4C
#define SECTION_ES_CPU 0x50
#define SECTION_ES_DISK 0x54
#define UNIT_STATS_SIZE 0x38
#define UNIT_RECORD_END 0xBB
#define COMMAND_HIGH_FIRST 0x63
#define SECTION_SMALL_BLOCK 0x74
#define PAIR_ENTRY_COUNT 0x20

#endif /* INCLUDE_OV02_BATTLE_DATA_RECORDS_H */
