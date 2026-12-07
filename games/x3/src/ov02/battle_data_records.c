/*
 * Battle data tables: the record accessors of the battle overlay. Original TU 9, 0x00a84170..0x00a84998
 * (28 functions). Each accessor reads one table of the overlay's data section, selected by its section id,
 * and returns the record of an entry number (1-based; entry 0 means "no record").
 */
#include "common.h"
#include "shared.h"
#include "ov02/battle_data_records.h"
#include "main/battle_shared.h"

/* Section ids of battleDataSectionTable, one per table; the accessors return the record type of that section. */
#define SECTION_RECORD14 0x10
#define SECTION_UNIT_COMMANDS 0x14 /* s16 keys of the E.S. units, 0xE bytes each */
#define SECTION_DROP 0x58
#define SECTION_FORM 0x5C
#define SECTION_WORD 0x60
#define SECTION_GROUP 0x68
#define SECTION_SHORT 0x6C
#define SECTION_BLOCK 0x70

/* Record strides of the tables above (the struct sizes of ov02/battle_data_records.h where they match). */
#define COMMAND_RECORD_SIZE 0x20
#define UNIT_COMMAND_LIST_SIZE 0x0E
#define POOL_ENTRY_SIZE 0x14
#define WEAPON_ENTRY_SIZE 0x1C
#define ARMOR_ENTRY_SIZE 0x18
#define EQUIP_ENTRY_SIZE 0x14
#define ES_DISK_ENTRY_SIZE 0x18
#define FORM_ENTRY_SIZE 0x2C
#define DROP_RECORD_SIZE 0x14
#define GROUP_ENTRY_SIZE 0x14
#define BLOCK_ENTRY_SIZE 8
#define STAT_ROW_SIZE 8

/* Entry numbers of the first unit records and the first entries of the second command table. */
#define BLOCK_ENTRY_COUNT 0x190
#define SMALL_BLOCK_ENTRY_COUNT 0x40

/* Kinds of battleEntryByteByKind: the table each entryKind reads. */
#define ENTRY_KIND_ITEM 1
#define ENTRY_KIND_WEAPON 2
#define ENTRY_KIND_ARMOR 3
#define ENTRY_KIND_ACCESSORY 4
#define ENTRY_KIND_ES_FRAME 5
#define ENTRY_KIND_ES_GENERATOR 6
#define ENTRY_KIND_ES_CPU 7
#define ENTRY_KIND_ES_DISK 8
#define ENTRY_KIND_SMALL_BLOCK 9

/* The section table of the overlay: the file starts with the offset of each section, read in place from the loaded
 * battle data file. */
u8 *x3_battleDataSectionGet(s32 sectionOffset) {
    return &x3_battleDataSectionTable[*(s32 *)(x3_battleDataSectionTable + sectionOffset)];
}

/* A text record of a table: field 1 selects the description (offsets[1]), any other field the name (offsets[0]). */
char *x3_battleNameOrHelpGet(u8 *table, s16 *offsets, s32 textField) {
    if (textField == 1) {
        return (char *)table + offsets[1];
    }
    return (char *)table + offsets[0];
}

/* The same body as battleNameOrHelpGet; the original keeps both functions. */
char *x3_battleNameOrHelpGetB(u8 *table, s16 *offsets, s32 textField) {
    if (textField == 1) {
        return (char *)table + offsets[1];
    }
    return (char *)table + offsets[0];
}

/* The stats of a battle unit: entries 1..17 are in the low unit table, the rest in the high one. */
BattleStats *x3_batUnitRecordGet(s32 entryNumber) {
    s32 index;
    s32 section;

    if (entryNumber == 0) {
        return 0;
    }
    if (entryNumber < BATTLE_UNIT_COUNT) {
        index = entryNumber - 1;
        section = SECTION_UNIT_STATS_LOW;
    } else {
        if (entryNumber >= UNIT_RECORD_END) {
            return 0;
        }
        index = entryNumber - BATTLE_UNIT_COUNT;
        section = SECTION_UNIT_STATS_HIGH;
    }
    return (BattleStats *)(x3_battleDataSectionGet(section) + index * UNIT_STATS_SIZE);
}

/* The starting equipment record (0x14 bytes) of a party unit. */
u8 *x3_battleStartEquipmentGet(s32 entryNumber) {
    if (entryNumber >= BATTLE_UNIT_COUNT) {
        return 0;
    }
    return x3_battleDataSectionGet(SECTION_RECORD14) + ((entryNumber - 1) * 0x14);
}

/* The command list of a unit of any kind: 7 s16 command numbers per entry (section 0x14). */
s16 *x3_unitCommandListGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (s16 *)(x3_battleDataSectionGet(SECTION_UNIT_COMMANDS) + ((entryNumber - 1) * UNIT_COMMAND_LIST_SIZE));
}

/* The command record of an entry: the low table holds entries 1..98, the high table the rest from 0x63 on. */
CombatCommand *x3_battleCommandEntryGet(s32 entryNumber) {
    s32 sectionOffset;
    s32 entryWithinSection;

    if (entryNumber == 0) {
        return 0;
    }
    if (entryNumber >= COMMAND_HIGH_FIRST) {
        entryWithinSection = entryNumber - COMMAND_HIGH_FIRST;
        sectionOffset = SECTION_COMMAND_HIGH;
    } else {
        entryWithinSection = entryNumber - 1;
        sectionOffset = SECTION_COMMAND_LOW;
    }
    return (CombatCommand *)(x3_battleDataSectionGet(sectionOffset) + (entryWithinSection << 5));
}

/* The Arts record of an entry of the Arts table (section 0x24). */
CombatCommand *x3_battleArtsEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (CombatCommand *)x3_battleDataSectionGet(SECTION_ARTS) + (entryNumber - 1);
}

/* The Ether record of an entry (section 0x20); the table is read one record back, as the original does. */
CombatCommand *x3_battleEtherEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (CombatCommand *)((x3_battleDataSectionGet(SECTION_ETHER) + (entryNumber << 5)) - COMMAND_RECORD_SIZE);
}

/* The special move record of an entry (section 0x28). */
CombatCommand *x3_battleSpecialEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (CombatCommand *)x3_battleDataSectionGet(SECTION_SPECIAL) + (entryNumber - 1);
}

/* The item record of an entry (section 0x2C). */
CombatCommand *x3_battleItemRecordGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (CombatCommand *)x3_battleDataSectionGet(SECTION_BATTLE_ITEM) + (entryNumber - 1);
}

/* The StatRowRecord of an entry of pair pairSet 0 or 1 (pairSet 1 uses the second table). */
StatRowRecord *x3_battlePairEntryGet(s32 pairSet, s32 entryNumber) {
    if (entryNumber >= PAIR_ENTRY_COUNT) {
        return 0;
    }
    return (StatRowRecord *)(x3_battleDataSectionGet(pairSet == 1 ? SECTION_PAIR_B : SECTION_PAIR_A) +
                             entryNumber * STAT_ROW_SIZE);
}

/* The skill (passive ability) record of an entry number. */
ItemPoolEntry *x3_battleSkillEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (ItemPoolEntry *)(x3_battleDataSectionGet(SECTION_POOL) + ((entryNumber - 1) * POOL_ENTRY_SIZE));
}

/* The accessory record of an entry (section 0x3C). */
EquipRecord *x3_battleAccessoryEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ACCESSORY) + ((entryNumber - 1) * EQUIP_ENTRY_SIZE));
}

/* The weapon record of an entry (section 0x40, 0x1C-byte records). */
EquipRecord *x3_battleWeaponEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_WEAPON) + ((entryNumber - 1) * WEAPON_ENTRY_SIZE));
}

/* The armor record of an entry (section 0x44, 0x18-byte records). */
EquipRecord *x3_battleArmorEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ARMOR) + ((entryNumber - 1) * ARMOR_ENTRY_SIZE));
}

/* The E.S. frame record of an entry (section 0x48). */
EquipRecord *x3_battleEsFrameEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ES_FRAME) + ((entryNumber - 1) * EQUIP_ENTRY_SIZE));
}

/* The E.S. generator record of an entry (section 0x4C). */
EquipRecord *x3_battleEsGeneratorEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ES_GENERATOR) + ((entryNumber - 1) * EQUIP_ENTRY_SIZE));
}

/* The E.S. CPU record of an entry (section 0x50). */
EquipRecord *x3_battleEsCpuEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ES_CPU) + ((entryNumber - 1) * EQUIP_ENTRY_SIZE));
}

/* The E.S. disk record of an entry (section 0x54, 0x18-byte records). */
EquipRecord *x3_battleEsDiskEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (EquipRecord *)(x3_battleDataSectionGet(SECTION_ES_DISK) + ((entryNumber - 1) * ES_DISK_ENTRY_SIZE));
}

/* The experience needed for a level (4-byte words, one per level). */
u8 *x3_battleExpNeededGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return x3_battleDataSectionGet(SECTION_WORD) + ((entryNumber - 1) * 4);
}

/* The growth record of a party form. */
PartyGrowthEntry *x3_battleGrowthEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (PartyGrowthEntry *)(x3_battleDataSectionGet(SECTION_FORM) + ((entryNumber - 1) * FORM_ENTRY_SIZE));
}

/* The drop record of an enemy unit: only unit entries from BATTLE_UNIT_COUNT on have one. */
DropRecord *x3_battleDropRecordGet(s32 entryNumber) {
    if (entryNumber < BATTLE_UNIT_COUNT) {
        return 0;
    }
    return (DropRecord *)x3_battleDataSectionGet(SECTION_DROP) + (entryNumber - BATTLE_UNIT_COUNT);
}

/* The record of a level: what each party member learns at it. */
LearnGroup *x3_battleLevelLearnEntryGet(s32 entryNumber) {
    if (entryNumber == 0) {
        return 0;
    }
    return (LearnGroup *)(x3_battleDataSectionGet(SECTION_GROUP) + ((entryNumber - 1) * GROUP_ENTRY_SIZE));
}

/* The behaviour flags (s16) of an enemy; only unit entries from BATTLE_UNIT_COUNT on have one. */
s16 *x3_battleEnemyFlagsGet(s32 entryNumber) {
    if (entryNumber < BATTLE_UNIT_COUNT) {
        return 0;
    }
    return (s16 *)(x3_battleDataSectionGet(SECTION_SHORT) + ((entryNumber - BATTLE_UNIT_COUNT) * 2));
}

/* The enemy formation of an entry (1..BLOCK_ENTRY_COUNT). */
BlockEntry *x3_battleFormationEntryGet(s32 entryNumber) {
    u32 zeroBasedEntry;

    zeroBasedEntry = entryNumber - 1;
    if (zeroBasedEntry >= BLOCK_ENTRY_COUNT) {
        return 0;
    }
    return (BlockEntry *)(x3_battleDataSectionGet(SECTION_BLOCK) + ((entryNumber - 1) * BLOCK_ENTRY_SIZE));
}

/* The key item record of an entry (1..SMALL_BLOCK_ENTRY_COUNT). */
u8 *x3_battleKeyItemEntryGet(s32 entryNumber) {
    u32 zeroBasedEntry;

    zeroBasedEntry = entryNumber - 1;
    if (zeroBasedEntry >= SMALL_BLOCK_ENTRY_COUNT) {
        return 0;
    }
    return x3_battleDataSectionGet(SECTION_SMALL_BLOCK) + ((entryNumber - 1) * BLOCK_ENTRY_SIZE);
}

/* The unk_0E byte of an entry of the table the entryKind selects (ENTRY_KIND_*), 0 for an unknown entryKind. */
s32 x3_battleEntryByteByKind(s32 entryKind, s32 entryNumber) {
    s32 entryByte;

    switch (entryKind) {
    case ENTRY_KIND_ITEM: entryByte = (s8)x3_battleItemRecordGet(entryNumber)->templateId; break;
    case ENTRY_KIND_WEAPON: entryByte = x3_battleWeaponEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ARMOR: entryByte = x3_battleArmorEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ACCESSORY: entryByte = x3_battleAccessoryEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ES_FRAME: entryByte = x3_battleEsFrameEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ES_GENERATOR: entryByte = x3_battleEsGeneratorEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ES_CPU: entryByte = x3_battleEsCpuEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_ES_DISK: entryByte = x3_battleEsDiskEntryGet(entryNumber)->unk_0E; break;
    case ENTRY_KIND_SMALL_BLOCK: entryByte = *(s8 *)(x3_battleKeyItemEntryGet(entryNumber) + 4); break;
    default: entryByte = 0; break;
    }
    return entryByte;
}
