/* Episode II integration test for x2_quick_heal_run on synthetic battle data, character & E.S. parties. */
#include "x2_quick_heal.h"
#include "main/menu_selection.h"
#include "main/pt_member.h"
#include "ov01/calc.h"
#include "ov01/data_box.h"
#include "ov01/data_file_load.h"
#include "ov01/data_record_get.h"
#include "ztest.h"

#include <string.h>

static PartyMember s_members[10];
static PartyMemberExpPoints s_limits[10];
static PartyTakenBits s_buffers[10];

extern unsigned short x2_dataBoxQuantityTable1[256];

static void init_batdat(void) {
    UsableItemRecord *it;
    EtherRecord *eth;
    TecRecord *tec;

    memset(&batDat, 0, sizeof(batDat));
    /* Place each table inside batDat.bytes cleanly. */
    batDat.header.tableOffset[0] = 0x100;  /* TecRecord (0x20 bytes each) */
    batDat.header.tableOffset[4] = 0x1000; /* EtherRecord (0x0C bytes each) */
    batDat.header.tableOffset[5] = 0x1800; /* SkillRecord (0x0C bytes each) */
    batDat.header.tableOffset[6] = 0x2000; /* EsAccessoryRecord (0x10 bytes each) */
    batDat.header.tableOffset[7] = 0x2800; /* UsableItemRecord (0x10 bytes each) */

    /* Tec 1: single HP item (effectFlags 0x01). */
    tec = x2_tecRecordGet(1);
    tec->type = 2;
    tec->kindBits.effectFlags = 0x01;

    /* Tec 2: single HP+EP item (effectFlags 0x03). */
    tec = x2_tecRecordGet(2);
    tec->type = 2;
    tec->kindBits.effectFlags = 0x03;

    /* Tec 3: all-party HP+EP item (flags 8, effectFlags 0x03). */
    tec = x2_tecRecordGet(3);
    tec->flags = TEC_TARGET_ALL;
    tec->type = 2;
    tec->kindBits.effectFlags = 0x03;

    /* Tec 4: single healing ether (Medica: Eatk * 10, cost 4 EP). */
    tec = x2_tecRecordGet(4);
    tec->type = 1;
    tec->kindBits.kind = 2;
    tec->epCost = 4;
    tec->power = 10;

    /* Tec 5: full single healing ether (Medica Rest: 100% maxHp, cost 12 EP). */
    tec = x2_tecRecordGet(5);
    tec->type = 1;
    tec->kindBits.kind = 2;
    tec->hitFlags = 0x400;
    tec->epCost = 12;
    tec->power = 20;

    /* Tec 6: all-party healing ether (Medica All: Eatk * 8, cost 8 EP). */
    tec = x2_tecRecordGet(6);
    tec->flags = TEC_TARGET_ALL;
    tec->type = 1;
    tec->kindBits.kind = 2;
    tec->epCost = 8;
    tec->power = 8;

    /* Items 1..4: character pure HP items (25%, 50%, 75%, 100%). */
    for (int id = 1; id <= 4; id++) {
        it = x2_usableItemRecordGet(id);
        it->entry = 1;
        it->amount = (short)id;
    }
    /* Item 8: character single HP+EP (100%). */
    it = x2_usableItemRecordGet(8);
    it->entry = 2;
    it->amount = 4;
    /* Item 21: character all-party HP+EP (100%). */
    it = x2_usableItemRecordGet(21);
    it->entry = 3;
    it->amount = 4;
    /* Item 30: E.S. single HP+EP (50%). */
    it = x2_usableItemRecordGet(30);
    it->entry = 2;
    it->amount = 2;
    /* Item 32: E.S. all-party HP+EP (100%). */
    it = x2_usableItemRecordGet(32);
    it->entry = 3;
    it->amount = 4;

    /* Ethers 1, 2, 3 -> Tec 4, 5, 6. */
    eth = x2_etherRecordGet(1);
    eth->tecIndex = 4;
    eth = x2_etherRecordGet(2);
    eth->tecIndex = 5;
    eth = x2_etherRecordGet(3);
    eth->tecIndex = 6;
}

static void setup_slot(int id, int max_hp, int hp, short max_ep, short ep, short eatk) {
    StatBlock *s = x2_battleSlotGet(id);
    memset(s, 0, sizeof(*s));
    s->key = (short)id;
    s->maxHp = max_hp;
    s->hp = hp;
    s->maxEp = max_ep;
    s->ep = ep;
    s->magAttack = eatk;
    memset(x2_slotRecordByIndex(id), 0, sizeof(SlotRecord));
}

static void setup_party(int split_mode) {
    int i;
    memset(&x2_ptState, 0, sizeof(x2_ptState));
    memset(s_members, 0, sizeof(s_members));
    memset(s_limits, 0, sizeof(s_limits));
    memset(s_buffers, 0, sizeof(s_buffers));
    memset(x2_dataBoxQuantityTable1, 0, sizeof(x2_dataBoxQuantityTable1));
    x2_selectionFlagTableInit();

    /* Front characters: IDs 1, 2, 3 (active), 6 (reserve). */
    const int front_ids[4] = {1, 2, 3, 6};
    for (i = 0; i < 4; i++) {
        s_members[i].id = front_ids[i];
        s_members[i].limits = &s_limits[i];
        s_members[i].buffer = &s_buffers[i];
        x2_ptState.slots[i] = &s_members[i];
    }
    x2_ptState.counts[1] = 4;

    /* Back E.S. units: IDs 11, 12 (active), 13 (reserve). */
    const int back_ids[3] = {11, 12, 13};
    for (i = 0; i < 3; i++) {
        s_members[7 + i].id = back_ids[i];
        s_members[7 + i].limits = &s_limits[7 + i];
        s_members[7 + i].buffer = &s_buffers[7 + i];
        x2_ptState.slots[7 + i] = &s_members[7 + i];
    }
    x2_ptState.counts[2] = 3;
    x2_ptState.counts[0] = 7;
    x2_ptState.splitMode = split_mode;
    x2_ptRefresh();
}

int main(void) {
    ZgsQuickHealResult res;

    init_batdat();

    /* 1. Character mode: uses smallest pure-HP item (25%) instead of 100% or HP+EP items, ignores E.S. items. */
    setup_party(PARTY_SPLIT_OFF);
    setup_slot(1, 800, 650, 20, 20, 20); /* missing 150 -> 25% item heals 200 */
    setup_slot(2, 800, 800, 20, 20, 20);
    setup_slot(3, 800, 800, 20, 20, 20);
    setup_slot(6, 800, 800, 20, 20, 20);
    x2_dataBoxQuantityTable1[0] = 3;  /* item 1: 25% HP */
    x2_dataBoxQuantityTable1[3] = 3;  /* item 4: 100% HP */
    x2_dataBoxQuantityTable1[7] = 2;  /* item 8: HP+EP */
    x2_dataBoxQuantityTable1[29] = 5; /* item 30: E.S. only */

    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x2_battleSlotGet(1)->hp, 800);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(1), 2);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(4), 3);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(8), 2);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(30), 5);

    /* 2. Character mode fallback to learned Medica All when no items exist. */
    setup_party(PARTY_SPLIT_OFF);
    setup_slot(1, 800, 600, 20, 10, 15);
    setup_slot(2, 800, 600, 20, 10, 15);
    setup_slot(3, 800, 600, 20, 10, 15);
    setup_slot(6, 800, 600, 20, 20, 25); /* reserve, Eatk 25 -> Medica All heals 200 to all for 8 EP */
    x2_dataSkillLearnSet(6, 1);
    x2_dataSkillLearnSet(6, 3);

    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x2_battleSlotGet(1)->hp, 800);
    ZTEST_CHECK_EQ(x2_battleSlotGet(2)->hp, 800);
    ZTEST_CHECK_EQ(x2_battleSlotGet(3)->hp, 800);
    ZTEST_CHECK_EQ(x2_battleSlotGet(6)->hp, 800);
    ZTEST_CHECK_EQ(x2_battleSlotGet(6)->ep, 12);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);

    /* 3. E.S. mode: ignores character items, uses E.S. items first, then falls back to E.S. Zebulun (12) using
     *    MOMO's (6) learned Medica All! */
    setup_party(PARTY_SPLIT_ON);
    setup_slot(6, 800, 800, 20, 20, 25);
    setup_slot(11, 2000, 1500, 20, 20, 20); /* missing 500 */
    setup_slot(12, 2000, 1500, 20, 20, 70); /* Zebulun: Eatk 70 -> Medica All heals 560 for 8 EP */
    setup_slot(13, 2000, 1500, 20, 20, 20);
    x2_battleSlotGet(12)->linkedSlots[0] = 6;
    x2_dataSkillLearnSet(6, 3);      /* MOMO knows Medica All */
    x2_dataBoxQuantityTable1[0] = 5; /* character item -> must be ignored in E.S. mode! */

    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x2_battleSlotGet(11)->hp, 2000);
    ZTEST_CHECK_EQ(x2_battleSlotGet(12)->hp, 2000);
    ZTEST_CHECK_EQ(x2_battleSlotGet(13)->hp, 2000);
    ZTEST_CHECK_EQ(x2_battleSlotGet(12)->ep, 12);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(1), 5);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);

    /* E.S. mode with E.S. party item 32 uses item first without spending Zebulun's EP. */
    x2_battleSlotGet(11)->hp = 1000;
    x2_battleSlotGet(12)->hp = 1000;
    x2_battleSlotGet(13)->hp = 1000;
    x2_dataBoxQuantityTable1[31] = 2; /* item 32: all-E.S. 100% HP+EP */
    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(x2_battleSlotGet(11)->hp, 2000);
    ZTEST_CHECK_EQ(x2_battleSlotGet(12)->hp, 2000);
    ZTEST_CHECK_EQ(x2_battleSlotGet(13)->hp, 2000);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(res.skills_used, 0);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(32), 1);

    /* 4. Skills-first priority in character mode: uses learned Medica All before touching held Med Kits. */
    setup_party(PARTY_SPLIT_OFF);
    setup_slot(1, 800, 600, 20, 10, 15);
    setup_slot(2, 800, 600, 20, 10, 15);
    setup_slot(3, 800, 600, 20, 10, 15);
    setup_slot(6, 800, 600, 20, 20, 25);
    x2_dataSkillLearnSet(6, 3);
    x2_dataBoxQuantityTable1[0] = 5;
    x2_dataBoxQuantityTable1[3] = 5;
    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_SKILLS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(1), 5);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(4), 5);

    /* 5. Skills-first priority in E.S. mode: Zebulun casts MOMO's Medica All before spending E.S. items. */
    setup_party(PARTY_SPLIT_ON);
    setup_slot(6, 800, 800, 20, 20, 25);
    setup_slot(11, 2000, 1500, 20, 20, 20);
    setup_slot(12, 2000, 1500, 20, 20, 70);
    setup_slot(13, 2000, 1500, 20, 20, 20);
    x2_battleSlotGet(12)->linkedSlots[0] = 6;
    x2_dataSkillLearnSet(6, 3);
    x2_dataBoxQuantityTable1[31] = 2; /* item 32: all-E.S. item */
    ZTEST_CHECK_EQ(x2_quick_heal_run(ZGAME_QUICK_HEAL_SKILLS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(x2_dataBoxChkCategory1(32), 2);

    ZTEST_END();
}
