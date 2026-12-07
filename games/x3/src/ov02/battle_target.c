/*
 * Battle target selection: the units a command can hit (battle overlay).
 */
#include "common.h"
#include "main/battle_shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_target.h"
#include "ov02/calc_hit.h"
#include "ov02/battle_data_records.h"
#include "ov02/robo.h"
#include "shared.h"

/*
 * Picks the targets of the command of record. With the flag 0x80 the picked unit and its pair are
 * the two targets; a command of the whole party (ITEM_TARGETS_PARTY) keeps every collected target.
 */
s32 x3_combatSessionPickTargets(BattleCombatant *combatant, BattleUnit *pickedUnit) {
    CombatSession *session;
    s32 i;

    session = x3_battleRecordBlockGet();
    x3_combatSessionCollectTargets(combatant, pickedUnit);
    if (combatant->command->flags & 0x80) {
        if (pickedUnit != 0) {
            for (i = 0; i < session->targetCount; i++) {
                if (session->targets[i].unit == pickedUnit) {
                    session->targets[0] = session->targets[i];
                    /* The original read the entry after the last one from the totals that follow the table. */
                    if (i + 1 < 8) {
                        session->targets[1] = session->targets[i + 1];
                    }
                }
            }
        }
        session->targetCount = 2;
    } else if (!(combatant->command->flags & ITEM_TARGETS_PARTY)) {
        session->targetCount = 1;
    }
    return session->targetCount;
}

/*
 * Fills the session with the units the command of record can hit: the picked unit when it is accepted,
 * otherwise every unit of the side the command selects (flag 4 = the attacker itself, flags 3 = both sides,
 * flag 1 = the attacker's own side, no side flag = the opposing side; flag 0x10 selects defeated units instead of live
 * ones). Returns the number of targets.
 */
s32 x3_combatSessionCollectTargets(BattleCombatant *combatant, BattleUnit *pickedUnit) {
    BattleUnit *singleTarget[1];
    BattleUnit **sideUnits;
    CombatSession *session;
    BattleUnit *attacker;
    s32 actionFlags;
    s32 accepted;
    s32 sideCount;
    s32 side;
    s32 sideIndex;

    session = x3_battleRecordBlockGet();
    actionFlags = combatant->command->flags;
    attacker = combatant->unit;
    session->targetCount = 0;
    if ((actionFlags & 0x88) == 0) {
        accepted = 0;
        if (pickedUnit != 0 && x3_unitCanBeTargeted(combatant, pickedUnit)) {
            if (actionFlags & 4) {
                if (attacker == pickedUnit) {
                    accepted = 1;
                }
            } else if (actionFlags & 0x10) {
                if (pickedUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE) {
                    accepted = 1;
                }
            } else {
                if (!(pickedUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                    accepted = 1;
                }
            }
            if (actionFlags & BATTLE_SLOT_SINGLE_REACTION) {
                if ((pickedUnit->stats->motionFlags & 0x10) &&
                    !(pickedUnit->targetingFlags & BATTLE_UNIT_FACING_AWAY)) {
                    accepted = 1;
                } else {
                    accepted = 0;
                }
            }
        }
        if (accepted == 1) {
            session->targets[session->targetCount++].unit = pickedUnit;
            return session->targetCount;
        }
    }
    if (actionFlags & 4) {
        singleTarget[0] = attacker;
        sideUnits = singleTarget;
        sideCount = 1;
    } else {
        if ((actionFlags & 3) == 3) {
            side = 2;
        } else if (actionFlags & 1) {
            if (attacker->stats->lookupKey >= BATTLE_UNIT_COUNT) {
                side = 1;
            } else {
                side = 0;
            }
        } else {
            side = attacker->stats->lookupKey < BATTLE_UNIT_COUNT;
        }
        sideCount = x3_unitTblGet(side, &sideUnits);
    }
    for (sideIndex = 0; sideIndex < sideCount; sideIndex++) {
        if (sideUnits[sideIndex] == 0 || !x3_unitCanBeTargeted(combatant, sideUnits[sideIndex])) {
            continue;
        }
        if (actionFlags & 0x10) {
            if (!(sideUnits[sideIndex]->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                continue;
            }
        } else if (sideUnits[sideIndex]->targetingFlags & BATTLE_UNIT_UNTARGETABLE) {
            continue;
        }
        if (actionFlags & BATTLE_SLOT_SINGLE_REACTION) {
            if (!(sideUnits[sideIndex]->stats->motionFlags & 0x10)) {
                continue;
            }
            if (sideUnits[sideIndex]->targetingFlags & BATTLE_UNIT_FACING_AWAY) {
                continue;
            }
        }
        session->targets[session->targetCount++].unit = sideUnits[sideIndex];
    }
    return session->targetCount;
}

/* Nonzero when the unit is not hidden by motion flag 0x400 and not untargetable by targeting flag 0x4000. */
s32 x3_unitCanBeTargeted(BattleCombatant *combatant, BattleUnit *candidate) {
    if (!(candidate->stats->motionFlags & 0x400)) {
        if (!(candidate->targetingFlags & 0x4000)) {
            return 1;
        }
    }
    return 0;
}
