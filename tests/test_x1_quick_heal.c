/* Episode I integration test for x1_quick_heal_run on synthetic battle data, party and inventory. */
#include "x1_overlay.h"
#include "x1_quick_heal.h"
#include "main/data.h"
#include "main/game_loop_state.h"
#include "main/party.h"
#include "main/sdv.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "ztest.h"

#include <stddef.h>
#include <string.h>

extern void *x1_dataUnitOrgGet(int entry);
extern void *x1_dataItmGet(int entry);
extern EthRecord *x1_dataEthGet(int entry);
extern TecRecord *x1_dataTecGet(int entry);

typedef struct TestItemRecord {
    int price;
    u16 use_flags;
    u8 pad_06[2];
    u8 trg_flags;
    u8 use_flags_byte;
    u8 power;
    u8 target_sel;
    u16 attributes;
    u16 value;
    short sound;
    u8 pad_12[2];
} TestItemRecord;

static void init_batdat(void) {
    TestItemRecord *it;
    EthRecord *eth;
    TecRecord *tec;

    memset(&x1_batDatBuf, 0, sizeof(x1_batDatBuf));
    x1_batDatBuf.header.techniqueOffset = (int)offsetof(BattleDataStorage, techniqueBytes);
    x1_batDatBuf.header.ethOffset = (int)offsetof(BattleDataStorage, ethBytes);
    x1_batDatBuf.header.itmOffset = (int)offsetof(BattleDataStorage, items);
    x1_batDatBuf.header.accessoryOffset = (int)offsetof(BattleDataStorage, accessories);
    x1_batDatBuf.header.skillOffset = (int)offsetof(BattleDataStorage, skillBytes);

    /* Item 1: pure-HP single (150 HP). */
    it = (TestItemRecord *)x1_dataItmGet(1);
    it->use_flags = 0x8000;
    it->trg_flags = 0x40;
    it->power = 3;
    it->attributes = 0x0001;

    /* Item 2: pure-HP single (500 HP). */
    it = (TestItemRecord *)x1_dataItmGet(2);
    it->use_flags = 0x8000;
    it->trg_flags = 0x40;
    it->power = 10;
    it->attributes = 0x0001;

    /* Item 3: pure-HP all-party (300 HP). */
    it = (TestItemRecord *)x1_dataItmGet(3);
    it->use_flags = 0x8000;
    it->trg_flags = 0x40 | CALC_TRG_ALL_PARTY;
    it->power = 6;
    it->attributes = 0x0001;

    /* Item 9: combo HP+EP single (full heal). */
    it = (TestItemRecord *)x1_dataItmGet(9);
    it->use_flags = 0x8000;
    it->trg_flags = 0x40;
    it->power = 200;
    it->attributes = 0x0001 | 0x0002;

    /* Item 10: battle-only HP item (no 0x8000 flag). */
    it = (TestItemRecord *)x1_dataItmGet(10);
    it->use_flags = 0;
    it->trg_flags = 0x40;
    it->power = 200;
    it->attributes = 0x0001;

    /* Item 36: Bio Sphere (full party HP+EP, only usable on save/event symbol). */
    it = (TestItemRecord *)x1_dataItmGet(36);
    it->use_flags = 0x8000;
    it->trg_flags = 0x40 | CALC_TRG_ALL_PARTY;
    it->power = 200;
    it->attributes = 0x0001 | 0x0002;

    /* Ether 1 (single heal, tec 1): Eatk * 10, cost 4 EP. */
    eth = x1_dataEthGet(1);
    eth->tecId = 1;
    tec = x1_dataTecGet(1);
    tec->attr = 0x40;
    tec->epCost = 4;
    tec->jobType = 1;
    tec->powLevBase = 10;

    /* Ether 4 (party heal, tec 2): Eatk * 8, cost 8 EP. */
    eth = x1_dataEthGet(4);
    eth->tecId = 2;
    tec = x1_dataTecGet(2);
    tec->attr = 0x40 | CALC_TRG_ALL_PARTY;
    tec->epCost = 8;
    tec->jobType = 1;
    tec->powLevBase = 8;

    /* Ether 0x4A (self-only heal, tec 3): 50% maxHp, cost 4 EP. */
    eth = x1_dataEthGet(0x4A);
    eth->tecId = 3;
    tec = x1_dataTecGet(3);
    tec->attr = 0x40;
    tec->epCost = 4;
    tec->jobType = 2;
    tec->powLevBase = 5;
}

static void setup_unit(int id, short max_hp, short hp, short max_ep, short ep, short eatk) {
    CalcUnitParam *u = (CalcUnitParam *)x1_dataUnitOrgGet(id);
    memset(u, 0, 0x180);
    u->maxHp = max_hp;
    u->maxEp = max_ep;
    u->magAttack = eatk;
    u->currentHp = hp;
    u->currentEp = ep;
    u->charaId = (short)id;
    u->baseCharaId = (short)id;
}

static void setup_party(void) {
    PartyDataPrefix *party = x1_PartyDataGet();
    memset(party, 0, sizeof(*party));
    /* Active party: members 1, 2; Reserve: member 3. */
    party->attack_slots[0].party_id = 1;
    party->attack_slots[1].party_id = 2;
    party->friend_mask = (1u << 0) | (1u << 1) | (1u << 2);
    memset(x1_itmBox, 0, sizeof(x1_itmBox));
    x1_GameLoopState.flags_wide = 0;
}

int main(void) {
    ZgsQuickHealResult res;
    CalcUnitParam *u1;
    CalcUnitParam *u2;
    CalcUnitParam *u3;

    x1_overlay_init();
    x1_overlay_load(1);
    init_batdat();

    /* 1. Pure HP items heal active and reserve members; battle-only and Bio Sphere away from save point ignored. */
    setup_party();
    setup_unit(1, 500, 380, 20, 20, 20); /* missing 120 */
    setup_unit(2, 600, 600, 20, 20, 20); /* full */
    setup_unit(3, 400, 400, 20, 20, 20); /* reserve, full */
    x1_itmBox[0] = 2;                    /* item 1: 150 HP */
    x1_itmBox[1] = 2;                    /* item 2: 500 HP */
    x1_itmBox[8] = 2;                    /* item 9: HP+EP combo */
    x1_itmBox[9] = 5;                    /* item 10: battle-only */
    x1_itmBox[35] = 2;                   /* item 36: Bio Sphere */

    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    u1 = (CalcUnitParam *)x1_dataUnitOrgGet(1);
    ZTEST_CHECK_EQ(u1->currentHp, 500);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(1), 1); /* picked smallest fit */
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(2), 2);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(9), 2);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(10), 5);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(36), 2);

    /* Calling again while everyone is full does nothing. */
    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_ALREADY_FULL);
    ZTEST_CHECK_EQ(res.items_used, 0);

    /* 2. Battle-only item and Bio Sphere (off save symbol) are skipped; falls back to set healing ethers. */
    setup_party();
    setup_unit(1, 500, 300, 20, 12, 25); /* missing 200 */
    setup_unit(2, 600, 400, 20, 20, 10); /* missing 200 */
    setup_unit(3, 400, 200, 20, 16, 25); /* reserve, missing 200; Eatk 25 -> Ether 4 heals 200 to all for 8 EP */
    u3 = (CalcUnitParam *)x1_dataUnitOrgGet(3);
    u3->etherId[0] = 1; /* single */
    u3->etherId[1] = 4; /* party */
    x1_itmBox[9] = 5;   /* battle-only only */
    x1_itmBox[35] = 2;  /* Bio Sphere off save point */

    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    u1 = (CalcUnitParam *)x1_dataUnitOrgGet(1);
    u2 = (CalcUnitParam *)x1_dataUnitOrgGet(2);
    ZTEST_CHECK_EQ(u1->currentHp, 500);
    ZTEST_CHECK_EQ(u2->currentHp, 600);
    ZTEST_CHECK_EQ(u3->currentHp, 400);
    ZTEST_CHECK_EQ(res.items_used, 0);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 8);
    ZTEST_CHECK_EQ(u3->currentEp, 8);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(10), 5);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(36), 2);

    /* 3. Items run out mid-heal, then set ether finishes; insufficient EP returns UNAVAILABLE. */
    setup_party();
    setup_unit(1, 500, 150, 20, 4, 20); /* missing 350; Eatk 20 -> Ether 1 heals 200 for 4 EP */
    setup_unit(2, 500, 500, 20, 0, 10);
    setup_unit(3, 500, 500, 20, 0, 10);
    u1 = (CalcUnitParam *)x1_dataUnitOrgGet(1);
    u1->etherId[0] = 1;
    x1_itmBox[0] = 1; /* 150 HP -> brings member 1 to 300, then Ether 1 adds 200 -> 500 */

    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(u1->currentHp, 500);
    ZTEST_CHECK_EQ(u1->currentEp, 0);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 4);

    /* Now hurt again with 0 items and 0 EP -> UNAVAILABLE. */
    u1->currentHp = 200;
    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_ITEMS_FIRST, &res), ZGAME_QUICK_HEAL_UNAVAILABLE);
    ZTEST_CHECK_EQ(u1->currentHp, 200);

    /* 4. Skills-first priority: uses set ether before items, then falls back to items when EP runs out. */
    setup_party();
    setup_unit(1, 500, 150, 20, 4, 20); /* missing 350; Ether 1 heals 200 for 4 EP, leaving 150 for item 1 */
    setup_unit(2, 500, 500, 20, 0, 10);
    setup_unit(3, 500, 500, 20, 0, 10);
    u1 = (CalcUnitParam *)x1_dataUnitOrgGet(1);
    u1->etherId[0] = 1;
    x1_itmBox[0] = 5; /* 150 HP */
    x1_itmBox[1] = 5; /* 500 HP */

    ZTEST_CHECK_EQ(x1_quick_heal_run(ZGAME_QUICK_HEAL_SKILLS_FIRST, &res), ZGAME_QUICK_HEAL_FULL);
    ZTEST_CHECK_EQ(u1->currentHp, 500);
    ZTEST_CHECK_EQ(u1->currentEp, 0);
    ZTEST_CHECK_EQ(res.skills_used, 1);
    ZTEST_CHECK_EQ(res.ep_spent, 4);
    ZTEST_CHECK_EQ(res.items_used, 1);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(1), 4);
    ZTEST_CHECK_EQ(x1_dataItmBoxChk(2), 5);

    ZTEST_END();
}
