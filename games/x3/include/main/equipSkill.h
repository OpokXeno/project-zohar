/* header_harvest: hand-maintained (owner header of main/equipSkill; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_EQUIPSKILL_H
#define INCLUDE_MAIN_EQUIPSKILL_H

/* Types owned by main/equipSkill and shared with other TUs: ItemData, the record itemDataGet returns (its members are
   the ov02 data records). The character block the equipment slots live in is BattleStats (main/battle_stats.h), which
   unitGetValueById returns. */

#include "shared.h"
#include "ov02/battle_data_records.h"
#include "main/pagedTable.h"

/* The EquipRecord of an item as main reads it: only 2-aligned, so price (+0x08) reads compile to lwl/lwr. */
typedef EquipRecord ItemEquipRecord __attribute__((aligned(2)));

/* The record itemDataGet returns for an item: its layout is chosen by the category the item belongs to. */
typedef union ItemData {
    CombatCommand consumable;                                        /* category 0 */
    ItemEquipRecord equipment __attribute__((packed, aligned(2)));   /* categories 1..7 */
} ItemData;

/* Unit skills of an E.S. unit (character id 0xD and up): equipment slot 9 (equipSlotGet) holds its category 6 part,
   whose EquipRecord.capacity bounds the summed cost, and slots 10..19 hold category 7 skills (EquipRecord.cost).
   gBattleRosterTable.characters[character].skillCount and skillCost keep their number and summed cost. */

/* The two-byte equipment descriptor of an item id (gEquipDescriptors, 0xAE entries; equipDescriptorGet). */
typedef struct EquipDescriptor {
    /* +0x00: 0 = an item for equipment slot 6, 1 = for slot 5 (itemEquipSlotGet, the shop equip list); bit 0 is
       the flag battleEntryEquip is passed when the item is put on or taken off; equipCandidatesCollect tests bit 1 */
    u8 flags;
    u8 pairedItemId; /* +0x01: the item equipped with it in the other slot of the 5/6 pair, 0 = none */
} EquipDescriptor;

s32 x3_inventoryHeldItemsCollect(u8 *itemIds, s32 category);
s32 x3_slotKindResolve(s32 pagedEntryId);
s32 x3_itemEquipSlotGet(s32 category, s32 itemId);
s32 x3_itemCharacterCanEquip(s32 character, s32 category, s32 itemId);
s16 *x3_equipSlotGet(s32 character, s32 slot);
s32 x3_equipItemIsWorn(s32 character, s32 slotKind, s32 itemId);
s32 x3_equipSlotItemSet(s32 character, s32 slot, s32 itemId, s32 clear);
s32 x3_equipSlotCommand(s32 character, s32 slot, s32 itemId);
s8 x3_equipPairSlotOpen(s32 character);
ItemData *x3_itemDataGet(s32 category, s32 itemId);
s32 x3_itemPriceGet(s32 category, ItemData *item);
char *x3_itemTextGet(s32 category, s32 itemId, s32 textKind);
s32 x3_inventoryCountGet(s32 category, s32 item);
s32 x3_inventoryCountAdd(s32 category, s32 itemId, s32 delta);
s32 x3_itemPartyUse(ItemData *item, s32 itemId);
s32 x3_itemCharacterUse(s32 character, s32 itemId);
s32 x3_characterSlotValuesCollect(s32 character, u8 *values);
s32 x3_equipCandidatesCollect(s32 character, u8 *itemIds, s32 slot);
void x3_equipMenuTableFill(PagedTable *table, s32 character, u8 *itemIds, s32 slot);
s32 x3_equipItemWearerCount(s32 slotKind, s32 itemId);
s32 x3_equipItemWornByParty(s32 slotKind, s32 itemId);
s32 x3_skillBoardRowAvailable(s32 character, s32 page, s32 row);
/* Tests bit column of the skill-board byte at page and row of character. */
s32 x3_skillBoardRowBitTest(s32 character, s32 page, s32 row, s32 column);
/* Skill-board nibble of character at page and row: one learned bit per column. */
s32 x3_skillBoardRowNibbleGet(s32 character, s32 page, s32 row);
/* Type, value and cost of the skill-board node at page, row and column of character. */
u8 x3_skillBoardNodeTypeGet(s32 character, s32 page, s32 row, s32 column);
s32 x3_skillBoardNodeValueGet(s32 character, s32 page, s32 row, s32 column);
u16 x3_skillBoardNodeCostGet(s32 character, s32 page, s32 row, s32 column);
s32 x3_skillBoardRowVisible(s32 character, s32 page, s32 row);
EquipDescriptor *x3_equipDescriptorGet(s32 itemId);
s32 x3_unitSkillsClear(s32 character);
s32 x3_unitSkillHas(s32 character, s32 itemId);
s32 x3_unitSkillAnyHas(s32 itemId);
s32 x3_unitSkillInstall(s32 character, s32 itemId);
s32 x3_unitSkillInstallUnchecked(s32 character, s32 itemId);
void x3_unitSkillRemove(s32 character, s32 itemId);
s32 x3_unitSkillToggle(s32 character, s32 itemId);
s32 x3_recordActiveSlotCount(s32 recordNumber);

/* Learns node column of skill-board row (character, page, row). */
void x3_skillBoardNodeLearn(s32 character, s32 page, s32 row, s32 column);
/* Tests / learns the node of the last row of a skill-board page. */
s32 x3_skillBoardLastRowNodeTest(s32 character, s32 page);
void x3_skillBoardLastRowNodeLearn(s32 character, s32 page);
/* Uses ether slotId of casterId on character; returns nonzero when it was used. */
s32 x3_etherHealUse(s32 casterId, s32 character, s32 slotId);

#endif /* INCLUDE_MAIN_EQUIPSKILL_H */
