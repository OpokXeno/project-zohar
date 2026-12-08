/*
 * Roster helpers of the battle: the command kind test, the reserve members that wait outside the fight, and the Boost
 * stock awarded at a head start.
 */
#include "common.h"
#include "main/partyRoster.h"
#include "ov02/boost_gauge.h"
#include "main/battle_shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/battleMapRecord.h"
#include "ov02/calc.h"
#include "ov02/battle_roster.h"

/* True for the kinds 8, 9 and 10, 0 for the others. */
int x3_kindIsEightToTen(int commandKind) {
    switch (commandKind) {
    case 8:
    case 9:
    case 10: return 1;
    }
    return 0;
}


/* Counts the reserve members: roster entries with hp above 0 that are not in the party unit table (side 0). When
 * foundKeys is not null it clears the array first (0x28 bytes) and stores the key of each counted entry. unit is not
 * read. */
int x3_reserveMembersGet(BattleUnit *unit, int *foundKeys) {
    BattleUnit **sideUnits;
    BattleStats *rosterStats;
    int sideUnitCount;
    int rosterCount;
    int benchCount;
    int i;
    int j;
    int rosterKey;
    int *foundCursor;

    if (foundKeys != 0) {
        memset(foundKeys, 0, 10 * sizeof(int));
    }
    sideUnitCount = x3_unitTblGet(0, &sideUnits);
    i = 0;
    rosterCount = x3_battleCurrentRosterEntryCountGet();
    benchCount = 0;
    if (rosterCount > 0) {
        foundCursor = foundKeys;
        for (; i < rosterCount; i++) {
            rosterKey = x3_battleCurrentRosterEntryIdGet(i);
            for (j = 0; j < sideUnitCount; j++) {
                if (sideUnits[j] != 0 && sideUnits[j]->stats->lookupKey == rosterKey) {
                    break;
                }
            }
            if (j >= sideUnitCount) {
                rosterStats = x3_battleEntryFindByKey(rosterKey);
                if (rosterStats == 0) {
                    rosterStats = x3_battleEntrySlot(rosterKey);
                }
                if (rosterStats->hp > 0) {
                    if (foundKeys != 0) {
                        *foundCursor = rosterKey;
                    }
                    foundCursor++;
                    benchCount++;
                }
            }
        }
    }
    return benchCount;
}

/* At a head start (thread flag 8) awards one to three Boost stock to the party: 1 for a roll of 0 to 0x50, 2 for 0x51
 * to 0x5F, 3 from 0x60. */
int x3_battleStartBoostAward(void) {
    int awardedStock;
    int roll;

    if (!(x3_gBattleRequest.battleFlags & 8))
        return 0;
    awardedStock = 3;
    roll = x3_rnd(100);
    if (roll < 0x60)
        awardedStock = (roll >= 0x51) ? 2 : 1;
    x3_boostGaugeAddStock(x3_gBoostGaugeTable, awardedStock);
    return awardedStock;
}
