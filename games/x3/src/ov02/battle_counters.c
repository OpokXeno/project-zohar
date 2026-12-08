/*
 * The battle counters: statistics of all battles (battles fought, escapes, uses of each ether, tech attack and special
 * attack, boosts, charges), kept in gBattleCounters and filled at the end of a battle; they are not part of the save
 * image.
 */
#include "common.h"
#include "main/gameLoopRuntime.h"
#include "ov02/battle_counters.h"
#include "ov02/exp_record.h"
#include "ov02/robo_battle.h"
#include "ov02/battleMapRecord.h"
#include "ov02/battle_advance.h"
#include "main/battle_shared.h"
#include "ov02/robo.h"
#include "ov02/calc.h"

/* Player counters (unit ids 1..10) and E.S. counters (unit ids 13..16), in BattleCounterBody. */
#define PLAYER_COUNTER_COUNT 0xAU
#define ES_UNIT_FIRST_ID 0xD
#define ES_COUNTER_COUNT 4U
#define PLAYER_ACCESSORY_COUNT 3
#define ES_DISK_COUNT 10


/* Clears the whole battle counter block (sizeof of BattleCounterBlock). */
void x3_battleCountersClear(void) {
    memset(&x3_gBattleCounters, 0, sizeof(x3_gBattleCounters));
}

BattleCounterBlock *x3_battleCountersGet(void) {
    return &x3_gBattleCounters;
}

typedef struct BattleIdList {
    s32 ids[30];
} BattleIdList;

extern const BattleIdList x3_gBossFormationIds;

/* Counts one battle in mode battleMode (0: character battle, 1: E.S. battle), its frames and turns; a battle whose
 * advance block entry is in gBossFormationIds also counts as a boss battle. */
void x3_battleCountersAddBattle(s32 battleMode) {
    BattleIdList bossIds;
    BattleCounterBlock *counterRecord;
    s32 isBossBattle;
    s32 *idCursor;
    s32 frameCount;
    s32 turnCount;

    counterRecord = x3_battleCountersGet();
    bossIds = x3_gBossFormationIds;

    isBossBattle = 0;
    idCursor = bossIds.ids;
    while (*idCursor != 0) {
        if (*idCursor == x3_advanceBlockGet()->blockEntryNumber) {
            isBossBattle = 1;
            break;
        }
        idCursor++;
    }

    counterRecord->battleCount += 1;
    if (x3_advanceStatusGet() == ADVANCE_STATUS_ESCAPED) {
        counterRecord->escapeCount += 1;
    }

    if (battleMode == 0) {
        frameCount = x3_battleSceneFrameCountGet();
        turnCount = x3_advanceBlockGet()->roundCount + 1;
    } else {
        frameCount = x3_roboBattleFrameCountGet();
        turnCount = x3_roboSerialGet();
    }

    counterRecord->body.modes[battleMode].count += 1;
    counterRecord->body.modes[battleMode].frames += frameCount;
    counterRecord->body.modes[battleMode].turns += turnCount;
    if (isBossBattle) {
        counterRecord->body.modes[battleMode].bossCount += 1;
        counterRecord->body.modes[battleMode].bossFrames += frameCount;
        counterRecord->body.modes[battleMode].bossTurns += turnCount;
    }
}

/* Counts one battle entry of unit counterId: a party unit (1..10) or an E.S. unit (13..16). */
void x3_counterBlockIncrementById(s32 counterId) {
    BattleCounterBlock *battleCounters;

    battleCounters = x3_battleCountersGet();
    if (counterId - 1 < PLAYER_COUNTER_COUNT) {
        battleCounters->body.players[counterId - 1].battleEntryCount += 1;
        return;
    }
    if (counterId - ES_UNIT_FIRST_ID < ES_COUNTER_COUNT) {
        battleCounters->body.es[counterId - ES_UNIT_FIRST_ID].battleEntryCount += 1;
    }
}

/* Counts one use of action number id by a party unit, in the array of its command kind (1 arts, 2 ether, 4 special). */
void x3_battleCountersAddAction(BattleUnit *actorUnit, CombatCommand *command, s32 id) {
    BattleCounterBlock *battleCounters;

    battleCounters = x3_battleCountersGet();
    if (actorUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
        switch (command->kind) {
        case 1: battleCounters->body.artsUses[id - 1] += 1; break;
        case 2: battleCounters->body.etherUses[id - 1] += 1; break;
        case 4: battleCounters->body.specialUses[id - 1] += 1; break;
        }
    }
}

/* How many ethers, tech attacks and special attacks the owner has learned. */
s32 x3_counterCountOwnerSlots(s32 owner) {
    s32 itemNumber;
    s32 slotNumber;
    s32 actionKeyNumber;
    s32 itemScan;
    s32 slotScan;
    s32 actionKeyScan;
    s32 matchingSlotCount;

    itemScan = 0;
    matchingSlotCount = 0;
    do {
        itemNumber = itemScan;
        itemScan += 1;
        if (x3_techAttackIsLearned(owner, itemNumber) != 0) {
            matchingSlotCount = matchingSlotCount + 1;
        }
    } while (itemScan < ITEM_NUMBER_COUNT);
    slotScan = 0;
    do {
        slotNumber = slotScan;
        slotScan += 1;
        if (x3_etherIsLearned(owner, slotNumber) != 0) {
            matchingSlotCount = matchingSlotCount + 1;
        }
    } while (slotScan < SLOT_NUMBER_COUNT);
    actionKeyScan = 0;
    do {
        actionKeyNumber = actionKeyScan;
        actionKeyScan += 1;
        if (x3_specialAttackIsLearned(owner, actionKeyNumber) != 0) {
            matchingSlotCount = matchingSlotCount + 1;
        }
    } while (actionKeyScan < ACTION_KEY_NUMBER_COUNT);
    return matchingSlotCount;
}

/* Counts one boost. */
void x3_counterBlockIncrementBoost(void) {
    BattleCounterBlock *battleCounters;

    battleCounters = x3_battleCountersGet();
    battleCounters->boostCount += 1;
}

/* Counts one charge. */
void x3_counterBlockIncrementCharge(void) {
    BattleCounterBlock *battleCounters;

    battleCounters = x3_battleCountersGet();
    battleCounters->chargeCount += 1;
}

/* Copies the party, E.S., gold and owned number flags into the battle counter block at the end of a battle. */
void x3_battleCountersCollect(void) {
    BattleCounterBlock *counterRecord;
    BattleStats *unitStats;
    s32 id;
    s32 i;
    s32 j;

    counterRecord = x3_battleCountersGet();
    for (id = 1, i = 0; id < 0xB; id++, i++) {
        unitStats = x3_battleEntrySlot(id);
        counterRecord->body.players[i].level = unitStats->expLevel;
        counterRecord->body.players[i].skillCount = x3_counterCountOwnerSlots(id);
        counterRecord->body.players[i].weaponLeft = unitStats->weapons[0];
        counterRecord->body.players[i].weaponRight = unitStats->weapons[1];
        counterRecord->body.players[i].armor = unitStats->armor;
        for (j = 0; j < PLAYER_ACCESSORY_COUNT; j++) {
            counterRecord->body.players[i].accessories[j] = unitStats->accessories[j];
        }
    }
    for (i = 0, id = 0xD; id < 0x11; id++, i++) {
        unitStats = x3_battleEntrySlot(id);
        counterRecord->body.es[i].weaponLeft = unitStats->weapons[0];
        counterRecord->body.es[i].weaponRight = unitStats->weapons[1];
        counterRecord->body.es[i].frame = unitStats->frame;
        counterRecord->body.es[i].generator = unitStats->generator;
        counterRecord->body.es[i].cpu = unitStats->cpu;
        for (j = 0; j < ES_DISK_COUNT; j++) {
            counterRecord->body.es[i].disks[j] = unitStats->disks[j];
        }
    }
    counterRecord->gold = x3_itemCountGet(10, 0);
    for (id = 1; id < 0x11; id++) {
        for (j = 0; j < ITEM_NUMBER_COUNT; j++) {
            if (x3_techAttackIsLearned(id, j + 1) != 0) {
                counterRecord->body.artsUses[j] |= BATTLE_COUNTER_OWNED_FLAG;
            }
        }
        for (j = 0; j < SLOT_NUMBER_COUNT; j++) {
            if (x3_etherIsLearned(id, j + 1) != 0) {
                counterRecord->body.etherUses[j] |= BATTLE_COUNTER_OWNED_FLAG;
            }
        }
        for (j = 0; j < ACTION_KEY_NUMBER_COUNT; j++) {
            if (x3_specialAttackIsLearned(id, j + 1) != 0) {
                counterRecord->body.specialUses[j] |= BATTLE_COUNTER_OWNED_FLAG;
            }
        }
    }
}

/* Boss formation ids, 0-terminated. */
const BattleIdList x3_gBossFormationIds = {{1, 14, 15, 35, 71, 78,  80,  128, 130, 192, 218, 245, 246, 247, 248,
                                         9, 16, 29, 34, 79, 214, 215, 216, 217, 219, 241, 242, 243, 244, 0}};
