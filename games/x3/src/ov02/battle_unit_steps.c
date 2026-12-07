/*
 * OV02 original TU 46: 0x00a92030..0x00a92900 (10 functions)
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "main/battle_shared.h"
#include "ov02/battle_model_load.h"
#include "ov02/actionSession.h"
#include "ov02/battle_turn_order.h"
#include "ov02/exp_record.h"
#include "ov02/boost_gauge.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/calc_hit.h"
#include "ov02/battle_unit_steps.h"
#include "ov02/robo.h"
#include "main/battleMode.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_sef.h"
#include "ov02/unit_cmd.h"
#include "ov02/unit_motion.h"

/* Step: dispatches the swap entry (entry id and slot) to actionDispatchDefault. */
s32 x3_unitStepModelLoad(CommandQueue *queue, ActionStep *step) {
    x3_actionDispatchDefault(step->swap.entryId, step->swap.slot);
    return 1;
}

/* Step: creates the player unit at a percent position, binds its model and refreshes it when the bind succeeds. */
s32 x3_unitPlaceAt(CommandQueue *queue, ActionStep *step) {
    f32 xScaled;
    f32 yScaled;
    s32 placedUnitIndex;
    BattleUnit *battleUnit;
    s32 yInt;
    s32 xInt;

    placedUnitIndex = step->swap.entryId;
    xScaled = step->swap.x * 100.0f;
    yScaled = step->swap.z * 100.0f;
    battleUnit = x3_unitPlayerCreate(placedUnitIndex);
    yInt = yScaled;
    xInt = xScaled;
    x3_unitSetTargetPercent(battleUnit, xInt, yInt);
    x3_unitSetPositionPercent(battleUnit, xInt, yInt);
    x3_unitSetFacing(battleUnit, PI_F);
    x3_soundSlotSystemInit();
    if (x3_unitModelBind(battleUnit, placedUnitIndex) != 0) {
        x3_unitRefreshPhase(battleUnit);
        x3_unitSetDrawFlagTree(battleUnit);
        x3_battleActorSlotsClearFlags();
    }
    /* The loop keeps the return value load after the first restore, as in the original. */
    do {
        return 1;
    } while (0);
}

s32 x3_xglCdReadQueuedCount(s32 slot);
/* Step: ready when no primary sound slot plays and CD read queue 3 is empty. */
s32 x3_unitStepWaitDisc(CommandQueue *queue, ActionStep *step) {
    if (x3_soundSlotPrimaryActive() != 0) {
        return 0;
    }
    return x3_xglCdReadQueuedCount(3) == 0;
}

/* Step: loads the action model named by the step. */
s32 x3_unitStepActionModelLoad(CommandQueue *queue, ActionStep *step) {
    x3_actionModelLoad(step->action.kind, step->action.id);
    return 1;
}

/* Step: attaches an actor for action kind 5, then binds the action model. */
s32 x3_unitStepActionModelBind(CommandQueue *queue, ActionStep *step) {
    BattleUnit *battleUnit;
    s32 actionValue;
    s32 actionKind;

    battleUnit = step->action.unit;
    actionValue = step->action.id;
    actionKind = step->action.kind;
    if (actionKind == 5) {
        x3_actionAttachActor(battleUnit, actionValue);
    }
    x3_actionModelBind(battleUnit, actionKind, actionValue);
    return 1;
}

/* Step: nonzero when soundSlotLoadUpdate reports the sound slot load ready. */
s32 x3_unitStepWaitVoiceBanks(CommandQueue *queue, ActionStep *step) {
    return x3_soundSlotLoadUpdate() != 0;
}

/* Step: refreshes the action code of the table unit in the step's slot and clears its draw flags. */
s32 x3_unitActionInitFromTable(CommandQueue *queue, ActionStep *step) {
    BattleUnit **battleUnitTable;
    BattleUnit *battleUnit;

    x3_unitTblGet(2, &battleUnitTable);
    battleUnit = battleUnitTable[step->swap.slot];
    x3_battleUnitRefreshActionCode(battleUnit);
    x3_unitClearDrawFlagTree(battleUnit);
    return 1;
}

extern s32 x3_gMenuUnitKeys[32];

void x3_turnOrderApplyKeys(s32 *activeSlotLevels);


/* Copies the lookup key of every battle unit into gMenuUnitKeys and applies the panel slots. */
s32 x3_menuWepSpPanelSetUnits(CommandQueue *queue, ActionStep *step) {
    s32 *unitKeyOut;
    s32 i;
    BattleUnit *battleUnit;

    memset(x3_gMenuUnitKeys, 0, sizeof(x3_gMenuUnitKeys));
    unitKeyOut = x3_gMenuUnitKeys;
    for (i = 0; i < x3_battleUnitCount(); i++) {
        battleUnit = x3_battleUnitGet(i);
        if (battleUnit != 0) {
            *unitKeyOut = battleUnit->stats->lookupKey;
            unitKeyOut++;
        }
    }
    x3_turnOrderApplyKeys(x3_gMenuUnitKeys);
    x3_boostGaugeUpdateMax(0);
    return 1;
}

/* Applies the items of every accessory, disk and extra entry of a unit. */
void x3_unitApplyEquippedItems(BattleUnit *battleUnit) {
    s32 i;
    s32 j;
    s32 entryId;
    s32 itemId;

    if (battleUnit->stats->lookupKey >= 1 && battleUnit->stats->lookupKey <= 12) {
        for (i = 0; i < 3; i++) {
            entryId = battleUnit->stats->accessories[i];
            if (entryId != 0) {
                for (j = 0; j < 4; j++) {
                    itemId = x3_battleAccessoryEntryGet(entryId)->items[j];
                    if (itemId != 0) {
                        x3_unitApplyPoolItem(battleUnit, itemId);
                    }
                }
            }
        }
        for (i = 1; i < 0x78; i++) {
            if (x3_skillIsLearned(battleUnit->stats->lookupKey, i) != 0) {
                x3_unitApplyPoolItem(battleUnit, i);
            }
        }
    } else if (battleUnit->stats->lookupKey >= 13 && battleUnit->stats->lookupKey <= 17) {
        for (i = 0; i < 10; i++) {
            entryId = battleUnit->stats->disks[i];
            if (entryId != 0) {
                for (j = 0; j < 4; j++) {
                    itemId = x3_battleEsDiskEntryGet(entryId)->items[j];
                    if (itemId != 0) {
                        x3_unitApplyPoolItem(battleUnit, itemId);
                    }
                }
            }
        }
    } else if (battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        for (i = 0; i < 3; i++) {
            itemId = battleUnit->stats->extraEntries[i];
            if (itemId != 0) {
                x3_unitApplyPoolItem(battleUnit, itemId);
            }
        }
    }
}

/* Applies one pool item to the unit's stats; each stat is clamped after the change.
 * kept: the clamp limits (99, 100, 101, 999, 1000 and the max HP limits) have no proven names. */
void x3_unitApplyPoolItem(BattleUnit *battleUnit, s32 poolItemId) {
    ItemPoolEntry *poolEntry;
    BattleStats *unitStats;
    s32 delta;
    s32 limit;
    s32 newStat;
    s32 flagBits;
    s32 resistIndex;

    poolEntry = x3_battleSkillEntryGet(poolItemId);
    if (poolEntry == 0) {
        return;
    }
    unitStats = battleUnit->stats;
    switch (poolEntry->kind) {
    case POOL_KIND_STAT:
        delta = poolEntry->value;
        if (poolEntry->flags & POOL_STAT_PHYS_ATTACK) {
            unitStats->physAttack += delta;
            if (unitStats->physAttack < 0) {
                unitStats->physAttack = 0;
            } else if (unitStats->physAttack >= 1000) {
                unitStats->physAttack = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_PHYS_DEFENCE) {
            unitStats->physDefence += delta;
            if (unitStats->physDefence < 0) {
                unitStats->physDefence = 0;
            } else if (unitStats->physDefence >= 1000) {
                unitStats->physDefence = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_HIT_RATE) {
            newStat = unitStats->hitRate + delta;
            if (newStat < 0) {
                newStat = 0;
            } else {
                newStat = (newStat > 99) ? 99 : newStat;
            }
            unitStats->hitRate = newStat;
        }
        if (poolEntry->flags & POOL_STAT_EVADE_RATE) {
            newStat = unitStats->evadeRate + delta;
            if (newStat < 0) {
                newStat = 0;
            } else {
                newStat = (newStat > 99) ? 99 : newStat;
            }
            unitStats->evadeRate = newStat;
        }
        if (poolEntry->flags & POOL_STAT_MAG_ATTACK) {
            unitStats->magAttack += delta;
            if (unitStats->magAttack < 0) {
                unitStats->magAttack = 0;
            } else if (unitStats->magAttack >= 1000) {
                unitStats->magAttack = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_MAG_DEFENCE) {
            unitStats->magDefence += delta;
            if (unitStats->magDefence < 0) {
                unitStats->magDefence = 0;
            } else if (unitStats->magDefence >= 1000) {
                unitStats->magDefence = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_ROLL_BIAS) {
            newStat = unitStats->speed + delta;
            if (newStat < 1) {
                newStat = 1;
            } else {
                newStat = (newStat > 99) ? 99 : newStat;
            }
            unitStats->speed = newStat;
        }
        if (poolEntry->flags & POOL_STAT_CRIT_RATE) {
            newStat = unitStats->critRate + delta;
            if (newStat < 1) {
                newStat = 1;
            } else {
                newStat = (newStat > 99) ? 99 : newStat;
            }
            unitStats->critRate = newStat;
        }
        if (poolEntry->flags & POOL_STAT_MAX_HP) {
            unitStats->maxHp += delta;
            if (unitStats->lookupKey < 13) {
                limit = 9999;
            } else if (unitStats->lookupKey < BATTLE_UNIT_COUNT) {
                limit = 99999;
            } else {
                limit = 999999;
            }
            if (unitStats->maxHp < 0) {
                unitStats->maxHp = 0;
            } else if (unitStats->maxHp > limit) {
                unitStats->maxHp = limit;
            }
        }
        if (poolEntry->flags & POOL_STAT_MAX_EP) {
            unitStats->maxEp += delta;
            if (unitStats->maxEp < 0) {
                unitStats->maxEp = 0;
            } else if (unitStats->maxEp >= 1000) {
                unitStats->maxEp = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_MAX_BREAK) {
            unitStats->maxBreak += delta;
            if (unitStats->maxBreak < 0) {
                unitStats->maxBreak = 0;
            } else if (unitStats->maxBreak >= 1000) {
                unitStats->maxBreak = 999;
            }
        }
        if (poolEntry->flags & POOL_STAT_GAUGE_PERCENT) {
            unitStats->gaugePercent += delta;
            if (unitStats->gaugePercent < 0) {
                unitStats->gaugePercent = 0;
            } else if (unitStats->gaugePercent >= 101) {
                unitStats->gaugePercent = 100;
            }
        }
        break;
    case POOL_KIND_RESIST:
        resistIndex = x3_flagsFirstSetBit(poolEntry->value);
        if (unitStats->resist[resistIndex] < poolEntry->flags) {
            unitStats->resist[resistIndex] = poolEntry->flags;
        }
        break;
    case 5:
        flagBits = poolEntry->value;
        if (poolEntry->flags & 1) {
            unitStats->unk_28 |= flagBits;
        }
        if (poolEntry->flags & 2) {
            unitStats->unk_24 |= flagBits;
        }
        break;
    }
}
