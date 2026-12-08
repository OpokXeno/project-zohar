/*
 * Equipment of the battle units: the weapon equip of a stat slot, the weapon, armor, frame and generator applied to the
 * stats, the stat delta lists, and the default armor and armor model checks.
 */
#include "common.h"
#include "ov02/calc.h"
#include "ov02/battle_data_records.h"
#include "ov02/robo.h"
#include "shared.h"
#include "ov02/battle_unit_equip.h"

/* Equipment slots of a unit: two weapons, then two more weapon slots (BattleStats.weapons[4]). */
#define BATTLE_WEAPON_SLOTS 4
/* Battle entry keys run 1..10 (the default armor letters below have ten entries). */
#define BATTLE_ENTRY_KEY_COUNT 10
/* Caps of the BattleStats fields (padTests.h): 999 for the shorts, 99 for the rate bytes. */
#define BATTLE_STAT_MAX 999
#define BATTLE_RATE_MAX 99

/* Each equipment template or profile entry holds four StatDelta records (deltas[4]). */
#define BATTLE_STAT_DELTA_COUNT 4

/* StatDelta.kind values: which BattleStats field an equipped item changes. */
#define STAT_DELTA_PHYS_ATTACK 1
#define STAT_DELTA_PHYS_DEFENCE 2
#define STAT_DELTA_MAG_ATTACK 3
#define STAT_DELTA_MAG_DEFENCE 4
#define STAT_DELTA_MAX_BREAK 5
#define STAT_DELTA_HIT_RATE 6
#define STAT_DELTA_EVADE_RATE 7
#define STAT_DELTA_ROLL_BIAS 8
#define STAT_DELTA_CRIT_RATE 9

/* Stores a weapon id into one weapon slot of a battle entry and copies its joint from the weapon's template. */
void x3_battleEntryWeaponEquip(s32 entryKey, s32 weaponId, s32 weaponSlot) {
    if (weaponSlot < BATTLE_WEAPON_SLOTS) {
        x3_battleEntrySlot(entryKey)->weapons[weaponSlot] = weaponId;
        if (weaponId != 0) {
            x3_battleEntrySlot(entryKey)->joints[weaponSlot] = x3_battleWeaponEntryGet(weaponId)->joint;
        }
    }
}

/* Applies the weapon, armor, frame and generator of a unit to its stats. */
void x3_battleUnitApplyEquipment(BattleUnit *battleUnit) {
    s32 i;

    for (i = 0; i < BATTLE_WEAPON_SLOTS; i++) {
        if (battleUnit->stats->weapons[i] != 0) {
            x3_battleUnitApplyStatDeltas(battleUnit, x3_battleWeaponEntryGet(battleUnit->stats->weapons[i])->deltas);
        }
    }
    if (battleUnit->stats->armor != 0) {
        x3_battleUnitApplyStatDeltas(battleUnit, x3_battleArmorEntryGet(battleUnit->stats->armor)->deltas);
    }
    if (battleUnit->stats->frame != 0) {
        battleUnit->stats->maxHp = x3_battleEsFrameEntryGet(battleUnit->stats->frame)->maxHp;
    }
    if (battleUnit->stats->generator != 0) {
        battleUnit->stats->maxEp = x3_battleEsGeneratorEntryGet(battleUnit->stats->generator)->maxEp;
    }
}

/* Adds each StatDelta of the list to its BattleStats field, clamped to the field's range. */
void x3_battleUnitApplyStatDeltas(BattleUnit *battleUnit, StatDelta *deltas) {
    BattleStats *unitBattleStats = battleUnit->stats;
    s32 i;
    s32 newRate;

    for (i = 0; i < BATTLE_STAT_DELTA_COUNT; i++) {
        switch (deltas[i].kind) {
        case STAT_DELTA_PHYS_ATTACK:
            unitBattleStats->physAttack += deltas[i].amount;
            if (unitBattleStats->physAttack < 0) {
                unitBattleStats->physAttack = 0;
            } else if (unitBattleStats->physAttack > BATTLE_STAT_MAX) {
                unitBattleStats->physAttack = BATTLE_STAT_MAX;
            }
            break;
        case STAT_DELTA_PHYS_DEFENCE:
            unitBattleStats->physDefence += deltas[i].amount;
            if (unitBattleStats->physDefence < 0) {
                unitBattleStats->physDefence = 0;
            } else if (unitBattleStats->physDefence > BATTLE_STAT_MAX) {
                unitBattleStats->physDefence = BATTLE_STAT_MAX;
            }
            break;
        case STAT_DELTA_MAG_ATTACK:
            unitBattleStats->magAttack += deltas[i].amount;
            if (unitBattleStats->magAttack < 0) {
                unitBattleStats->magAttack = 0;
            } else if (unitBattleStats->magAttack > BATTLE_STAT_MAX) {
                unitBattleStats->magAttack = BATTLE_STAT_MAX;
            }
            break;
        case STAT_DELTA_MAG_DEFENCE:
            unitBattleStats->magDefence += deltas[i].amount;
            if (unitBattleStats->magDefence < 0) {
                unitBattleStats->magDefence = 0;
            } else if (unitBattleStats->magDefence > BATTLE_STAT_MAX) {
                unitBattleStats->magDefence = BATTLE_STAT_MAX;
            }
            break;
        case STAT_DELTA_MAX_BREAK:
            unitBattleStats->maxBreak += deltas[i].amount;
            if (unitBattleStats->maxBreak < 0) {
                unitBattleStats->maxBreak = 0;
            } else if (unitBattleStats->maxBreak > BATTLE_STAT_MAX) {
                unitBattleStats->maxBreak = BATTLE_STAT_MAX;
            }
            break;
        case STAT_DELTA_HIT_RATE:
            newRate = unitBattleStats->hitRate + deltas[i].amount;
            if (newRate < 0) {
                newRate = 0;
            } else if (newRate > BATTLE_RATE_MAX) {
                newRate = BATTLE_RATE_MAX;
            }
            unitBattleStats->hitRate = newRate;
            break;
        case STAT_DELTA_EVADE_RATE:
            newRate = unitBattleStats->evadeRate + deltas[i].amount;
            if (newRate < 0) {
                newRate = 0;
            } else if (newRate > BATTLE_RATE_MAX) {
                newRate = BATTLE_RATE_MAX;
            }
            unitBattleStats->evadeRate = newRate;
            break;
        case STAT_DELTA_ROLL_BIAS:
            newRate = unitBattleStats->speed + deltas[i].amount;
            if (newRate <= 0) {
                newRate = 1;
            } else if (newRate > BATTLE_RATE_MAX) {
                newRate = BATTLE_RATE_MAX;
            }
            unitBattleStats->speed = newRate;
            break;
        case STAT_DELTA_CRIT_RATE:
            newRate = unitBattleStats->critRate + deltas[i].amount;
            if (newRate <= 0) {
                newRate = 1;
            } else if (newRate > BATTLE_RATE_MAX) {
                newRate = BATTLE_RATE_MAX;
            }
            unitBattleStats->critRate = newRate;
            break;
        }
    }
}

/* Non-zero when the entry's armor is the default armor letter of its key (A for key 1, B for key 2...). */
int x3_entryWearsDefaultArmor(int key) {
    int defaultArmorLetters[BATTLE_ENTRY_KEY_COUNT] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J'};
    int wearsDefault = 0;

    if ((unsigned int)(key - 1) >= BATTLE_ENTRY_KEY_COUNT) {
        return wearsDefault;
    }
    return x3_battleEntrySlot(key)->armor == defaultArmorLetters[key - 1];
}

int x3_storyProgressTierGet(void);

/* Non-zero in the late save-progress tiers (2 and 3). */
int x3_saveProgressIsLate(void) {
    switch (x3_storyProgressTierGet()) {
    case 0:
    case 1: return 0;
    case 2:
    case 3: return 1;
    }
    return 0;
}

/* Armor model handle of a battle entry for the three entries that have a model-specific armor (keys 1, 5 and 6). */
s32 x3_entryArmorModelGet(s32 key) {
    if ((u32)(key - 1) >= BATTLE_ENTRY_KEY_COUNT) {
        return 0;
    }
    if (key == 1) {
        switch (x3_battleEntrySlot(key)->armor) {
        case 0x4B: return 0x02000004;
        case 0x4C: return 0x02000005;
        case 0x4D: return 0x02000008;
        case 0x50: return 0x0200000A;
        }
    } else if (key == 6) {
        if (x3_battleEntrySlot(key)->armor == 0x4E) {
            return 0x02000023;
        }
    } else if (key == 5) {
        if (x3_battleEntrySlot(key)->armor == 0x4F) {
            return 0x02000048;
        }
    }
    return 0;
}
