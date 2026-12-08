/* Episode III integration test for x3_quick_heal_run on synthetic battle data, character & E.S. rosters. */
#include "x3_quick_heal.h"
#include "main/battle_shared.h"
#include "main/equipSkill.h"
#include "main/gameLoopRuntime.h"
#include "main/partyRoster.h"
#include "ov02/battle_data_records.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "ov02/calc_hit.h"
#include "ztest.h"

#include <string.h>

static void set_section_offset(s32 section, s32 offset) {
    *(s32 *)(x3_battleDataSectionTable + section) = offset;
}

static void init_battle_data(void) {
    CombatCommand *cmd;
    EquipRecord *eq;

    memset(x3_battleDataSectionTable, 0, 0x4000);
    set_section_offset(SECTION_ETHER, 0x200);
    set_section_offset(SECTION_BATTLE_ITEM, 0x800);
    set_section_offset(SECTION_POOL, 0x1800);
    set_section_offset(SECTION_ACCESSORY, 0x1A00);
    set_section_offset(SECTION_WEAPON, 0x1C00);
    set_section_offset(SECTION_ARMOR, 0x1E00);
    set_section_offset(SECTION_ES_FRAME, 0x2000);
    set_section_offset(SECTION_ES_GENERATOR, 0x2200);
    set_section_offset(SECTION_ES_CPU, 0x2400);
    set_section_offset(SECTION_ES_DISK, 0x2600);

    /* E.S. Frame 1 (maxHp 2000) and Generator 1 (maxEp 100). */
    eq = x3_battleEsFrameEntryGet(1);
    eq->maxHp = 2000;
    eq = x3_battleEsGeneratorEntryGet(1);
    eq->maxEp = 100;

    /* Item 1: character pure HP single (25%). */
    cmd = x3_battleItemRecordGet(1);
    cmd->readyFlags = 0x01 | 0x08;
    cmd->flags = 0;
    cmd->classFlags = ITEM_RESTORES_HP;
    cmd->statBits = 1;

    /* Item 2: character pure HP single (100%). */
    cmd = x3_battleItemRecordGet(2);
    cmd->readyFlags = 0x01 | 0x08;
    cmd->flags = 0;
    cmd->classFlags = ITEM_RESTORES_HP;
    cmd->statBits = 4;

    /* Item 3: character HP+EP all-party (100%). */
    cmd = x3_battleItemRecordGet(3);
    cmd->readyFlags = 0x01 | 0x08;
    cmd->flags = ITEM_TARGETS_PARTY;
    cmd->classFlags = ITEM_RESTORES_HP | ITEM_RESTORES_EP;
    cmd->statBits = 4;

    /* Item 4: battle-only HP item (no 0x01 field flag). */
    cmd = x3_battleItemRecordGet(4);
    cmd->readyFlags = 0x02 | 0x08;
    cmd->classFlags = ITEM_RESTORES_HP;
    cmd->statBits = 4;

    /* Item 5: permanent stat-boost item with HP bit (must be ignored). */
    cmd = x3_battleItemRecordGet(5);
    cmd->readyFlags = 0x01 | 0x08;
    cmd->classFlags = ITEM_RESTORES_HP | ITEM_RESTORES_STATS;
    cmd->statBits = 4;

    /* Item 20: E.S. pure HP single (50%). */
    cmd = x3_battleItemRecordGet(20);
    cmd->readyFlags = 0x01 | 0x10;
    cmd->flags = 0;
    cmd->classFlags = ITEM_RESTORES_HP;
    cmd->statBits = 2;

    /* Item 21: E.S. pure HP all-party (100%). */
    cmd = x3_battleItemRecordGet(21);
    cmd->readyFlags = 0x01 | 0x10;
    cmd->flags = ITEM_TARGETS_PARTY;
    cmd->classFlags = ITEM_RESTORES_HP;
    cmd->statBits = 4;

    /* Ether 1 (Medica): single target, magAttack * 10, cost 4 EP. */
    cmd = x3_battleEtherEntryGet(1);
    cmd->flags = 0;
    cmd->kind = 1;
    cmd->handlerKind = 1;
    cmd->actionKind = 2;
    cmd->power = 10;
    cmd->unk_0E = 0;
    cmd->baseCost = 4;

    /* Ether 3 (Medica All): party target, magAttack * 8, cost 8 EP. */
    cmd = x3_battleEtherEntryGet(3);
    cmd->flags = ITEM_TARGETS_PARTY;
    cmd->kind = 1;
    cmd->handlerKind = 1;
    cmd->actionKind = 2;
    cmd->power = 8;
    cmd->unk_0E = 0;
    cmd->baseCost = 8;
}

static void setup_char(s32 id, s32 max_hp, s32 hp, s16 max_ep, s16 ep, s16 eatk) {
    BattleStats *s = x3_battleEntrySlot(id);
    memset(s, 0, sizeof(*s));
    s->lookupKey = (s16)id;
    s->maxHp = max_hp;
    s->hp = hp;
    s->maxEp = max_ep;
    s->ep = ep;
    s->magAttack = eatk;
    memset(&x3_gExpRecords[id - 1], 0, sizeof(x3_gExpRecords[id - 1]));
}

static void setup_es(s32 id, s32 hp) {
    BattleStats *s = x3_battleEntrySlot(id);
    memset(s, 0, sizeof(*s));
    s->lookupKey = (s16)id;
    s->frame = 1;
    s->generator = 1;
    s->maxHp = 2000;
    s->hp = hp;
    s->maxEp = 100;
    s->ep = 100;
}

static void learn_ether(s32 char_id, s32 ether_id) {
    x3_gExpRecords[char_id - 1].learnedEthers[(ether_id - 1) / 8] |= (u8)(1u << ((ether_id - 1) % 8));
}

static void setup_rosters(u8 current_roster) {
    memset(&x3_gBattleRosterTable, 0, sizeof(x3_gBattleRosterTable));
    memset(x3_gInventoryTable, 0, 0x6C0);

    /* Roster 0: chars 1, 2, 3 (active), 4 (reserve). */
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIdCount = 4;
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIds[0] = 1;
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIds[1] = 2;
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIds[2] = 3;
    x3_gBattleRosterTable.rosterPair.rosters[0].entryIds[3] = 4;

    /* Roster 1: E.S. 13, 14 (active). */
    x3_gBattleRosterTable.rosterPair.rosters[1].entryIdCount = 2;
    x3_gBattleRosterTable.rosterPair.rosters[1].entryIds[0] = 13;
    x3_gBattleRosterTable.rosterPair.rosters[1].entryIds[1] = 14;

    x3_gBattleRosterTable.currentRosterIndex = current_roster;
}

int main(void) {
    ZgsQuickHealResult res;

    init_battle_data();

    /* 1. Character mode: smallest pure HP item heals injured member; battle-only, stat-boost, combo, and E.S. items
     * untouched. */
    setup_rosters(0);
    setup_char(1, 800, 620, 40, 40, 20); /* missing 180 -> item 1 (25% = 200) fits cleanly */
    setup_char(2, 800, 800, 40, 40, 20);
    setup_char(3, 800, 800, 40, 40, 20);
    setup_char(4, 800, 800, 40, 40, 20);
    x3_itemCountSet(0, 1, 3);
    x3_itemCountSet(0, 2, 3);
    x3_itemCountSet(0, 3, 2);
    x3_itemCountSet(0, 4, 5);
    x3_itemCountSet(0, 5, 5);
    x3_itemCountSet(0, 20, 5);

    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(1)->hp, 800);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 1), 2);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 2), 3);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 3), 2);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 4), 5);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 5), 5);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 20), 5);

    /* 2. Character mode fallback to learned Medica All (reserve member 4 casts it). */
    setup_rosters(0);
    setup_char(1, 800, 600, 40, 10, 10);
    setup_char(2, 800, 600, 40, 10, 10);
    setup_char(3, 800, 600, 40, 10, 10);
    setup_char(4, 800, 600, 40, 30, 25); /* Eatk 25 -> Medica All heals 200 to all for 8 EP */
    learn_ether(4, 1);
    learn_ether(4, 3);
    x3_itemCountSet(0, 4, 5); /* battle-only ignored */
    x3_itemCountSet(0, 5, 5); /* stat-boost ignored */

    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(1)->hp, 800);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(2)->hp, 800);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(3)->hp, 800);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(4)->hp, 800);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(4)->ep, 22);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);

    /* 3. E.S. mode: ignores character items and character ethers, uses E.S. items only. */
    setup_rosters(1);
    setup_char(1, 800, 800, 40, 40, 25);
    setup_char(3, 800, 800, 40, 40, 25);
    setup_char(4, 800, 800, 40, 40, 25);
    setup_char(6, 800, 800, 40, 40, 25);
    setup_char(7, 800, 800, 40, 40, 25);
    learn_ether(4, 3);
    setup_es(13, 1200);
    setup_es(14, 1400);
    x3_itemCountSet(0, 2, 5);  /* character item: ignored */
    x3_itemCountSet(0, 21, 2); /* E.S. party 100% item */

    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(13)->hp, 2000);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(14)->hp, 2000);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(res.skills_used, 0);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 2), 5);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 21), 1);

    /* E.S. mode with no E.S. items returns UNAVAILABLE (no field ethers in E.S. mode). */
    x3_battleEntrySlot(13)->hp = 1000;
    x3_itemCountSet(0, 21, 0);
    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_UNAVAILABLE);
    ZTEST_CHECK_EQ(x3_battleEntrySlot(13)->hp, 1000);

    /* 4. Skills-first priority in character mode: casts Medica All first without consuming held items. */
    setup_rosters(0);
    setup_char(1, 800, 600, 40, 10, 10);
    setup_char(2, 800, 600, 40, 10, 10);
    setup_char(3, 800, 600, 40, 10, 10);
    setup_char(4, 800, 600, 40, 30, 25);
    learn_ether(4, 3);
    x3_itemCountSet(0, 1, 5);
    x3_itemCountSet(0, 2, 5);
    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_SKILLS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 1), 5);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 2), 5);

    /* 5. Skills-first priority in E.S. mode falls back to E.S. items (no field ethers for E.S.). */
    setup_rosters(1);
    setup_es(13, 1200);
    setup_es(14, 1400);
    x3_itemCountSet(0, 21, 2);
    ZTEST_CHECK_EQ(x3_quick_heal_run(ZGAME_QUICK_HEAL_SKILLS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(res.skills_used, 0);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(x3_inventoryCountGet(0, 21), 1);

    ZTEST_END();
}
