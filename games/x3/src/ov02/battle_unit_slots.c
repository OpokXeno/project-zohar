/*
 * OV02 original TU 15: 0x00a86bf8..0x00a871b0 (10 functions)
 */
#include "common.h"
#include "ov02/battle_data_records.h"
#include "main/partyRoster.h"
#include "ov02/unit_tbl.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "ov02/exp_record.h"
#include "ov02/boost_gauge.h"
#include "ov02/battle_unit_slots.h"
#include "ov02/calc.h"
#include "ov02/battle_unit_equip.h"

/* Equipment kinds of battleEntryEquip: the BattleStats field each one sets. */
#define EQUIP_KIND_WEAPON 2
#define EQUIP_KIND_ARMOR 3
#define EQUIP_KIND_ACCESSORY 4
#define EQUIP_KIND_FRAME 5
#define EQUIP_KIND_GENERATOR 6
#define EQUIP_KIND_CPU 7
#define EQUIP_KIND_DISK 8

/* Array sizes of BattleStats.accessories[3] and BattleStats.disks[10]. */
#define BATTLE_ACCESSORY_COUNT 3
#define BATTLE_DISK_COUNT 10

/* unitMotionResultGet and unitMotionFlagBitsGet only look at the first eight unit indexes. */
#define UNIT_MOTION_INDEX_LIMIT 8

/* Unit ids 1..UNIT_POOL_SIZE index the unit pool (unitGetValueById). */
#define UNIT_POOL_SIZE 0xC2

extern XenoActor *x3_gUnitActorTable[];

/* Copies the motion actor of every battle unit of unitTblGet(2) into gUnitActorTable (0 for an empty slot),
 * then ends the table with 0. Returns the table. */
XenoActor **x3_unitActorTableBuild(void) {
    BattleUnit **units;
    XenoActor **actorTableCursor;
    s32 battleUnitTotal;
    XenoActor *unitActor;
    s32 writtenCount;
    s32 remaining;
    BattleUnit **unitCursor;
    BattleUnit *battleUnit;

    battleUnitTotal = x3_unitTblGet(2, &units);
    writtenCount = 0;
    if (battleUnitTotal > 0) {
        unitCursor = units;
        remaining = battleUnitTotal;
        actorTableCursor = x3_gUnitActorTable;
        do {
            battleUnit = *unitCursor;
            unitCursor += 1;
            if (battleUnit != 0) {
                unitActor = battleUnit->motionActor;
                writtenCount += 1;
                *actorTableCursor = unitActor;
                actorTableCursor += 1;
            } else {
                *actorTableCursor = 0;
                actorTableCursor += 1;
                writtenCount += 1;
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    x3_gUnitActorTable[writtenCount] = 0;
    return x3_gUnitActorTable;
}

/* Refreshes the party unit count of the battle (unitPlNumGet). */
void x3_unitPlNumUpdate(void) {
    x3_unitPlNumGet();
}

/* Refreshes the enemy unit count of the battle (unitEnNumGet). */
void x3_unitEnNumUpdate(void) {
    x3_unitEnNumGet();
}

/* Result unitMotionResultGet fills for one unit. */
typedef struct UnitMotionResult {
    float ratio;                 /* +0x0: the unit's percent over 100 */
    float vectorY;               /* +0x4: y of the unit's scaled vector */
    XenoActor **motionActorSlot; /* +0x8: &BattleUnit.motionActor, 0 when the unit cannot be used */
} UnitMotionResult;

int x3_XenoActorMulVector(struct XenoActor *actor, u32 nodeKey, Vector4 *vector, int useGlobalMatrix);

/* Fills the result of one unit: its percent ratio and the y of its motion vector. motionActorSlot is 0 when the unit
 * has no usable motion actor or its motionFlags carry bit 0x400. */
void x3_unitMotionResultGet(UnitMotionResult *motionResult, s32 unitSlotNo) {
    Vector4 vector;
    BattleUnit **units;
    BattleUnit *motionUnit;

    x3_unitTblGet(2, &units);
    motionUnit = units[unitSlotNo];
    if (unitSlotNo >= UNIT_MOTION_INDEX_LIMIT || motionUnit == 0 || motionUnit->motionActor == 0 ||
        motionUnit->motionActor->rsrc[11] == 0 || (motionUnit->stats->motionFlags & 0x400)) {
        motionResult->motionActorSlot = 0;
        return;
    }
    x3_XenoActorMulVector(motionUnit->motionActor, 0, &vector, 1);
    motionResult->ratio = motionUnit->stats->percent / 100.0f;
    motionResult->motionActorSlot = &motionUnit->motionActor;
    motionResult->vectorY = vector.y;
}

/* The motionFlags bits 0x300 of a unit among the first eight indexes, 0 otherwise. */
s32 x3_unitMotionFlagBitsGet(s32 unitSlotNo) {
    BattleUnit **units;
    BattleUnit *motionUnit;

    x3_unitTblGet(2, &units);
    if (unitSlotNo < UNIT_MOTION_INDEX_LIMIT) {
        motionUnit = units[unitSlotNo];
        if (motionUnit != 0)
            return motionUnit->stats->motionFlags & 0x300;
    }
    return 0;
}

/* The BattleStats of a unit id, 0 for an id outside 1..UNIT_POOL_SIZE. */
BattleStats *x3_unitGetValueById(s32 unitId) {
    u32 unitPoolId;

    unitPoolId = unitId - 1;
    if (!(unitPoolId < UNIT_POOL_SIZE)) {
        return 0;
    }
    return x3_unitSideGet(unitId)->stats;
}

/* Puts one equipment item into the battle entry: equipKind is the BattleStats field (EQUIP_KIND_*) and equipSlot
 * the accessory or disk index where the field takes one. */
void x3_battleEntryEquip(s32 entryKey, s32 equipKind, s32 equipId, s32 equipSlot) {
    BattleStats *battleEntryStats;

    battleEntryStats = x3_battleEntrySlot(entryKey);
    switch (equipKind) {
    case EQUIP_KIND_WEAPON:
        /* The result, which the function does not return, is tested: a plain call becomes a tail call here. */
        if (((s32 (*)(s32, s32, s32))x3_battleEntryWeaponEquip)(entryKey, equipId, equipSlot) != 0) {
            break;
        }
        break;
    case EQUIP_KIND_ARMOR: battleEntryStats->armor = equipId; break;
    case EQUIP_KIND_ACCESSORY:
        if (equipSlot < BATTLE_ACCESSORY_COUNT) {
            battleEntryStats->accessories[equipSlot] = equipId;
        }
        break;
    case EQUIP_KIND_FRAME: battleEntryStats->frame = equipId; break;
    case EQUIP_KIND_GENERATOR: battleEntryStats->generator = equipId; break;
    case EQUIP_KIND_CPU: battleEntryStats->cpu = equipId; break;
    case EQUIP_KIND_DISK:
        if (equipSlot < BATTLE_DISK_COUNT) {
            battleEntryStats->disks[equipSlot] = equipId;
        }
        break;
    }
}

/* Cost in EP of an Ether entry for the unit, as entryCostGet computes it. */
s32 x3_unitEtherCostGet(s32 unitId, s32 entryId) {
    BattleUnit *sideUnit;

    sideUnit = x3_unitSideGet(unitId);
    return x3_entryCostGet(sideUnit, x3_battleEtherEntryGet(entryId));
}

static s32 gEtherTargetIds[18];

/* Uses an Ether entry of the unit on its target, or on every party roster entry when the entry targets the party. */
void x3_unitUseEtherOnTargets(s32 unitId, s32 targetId, s32 slotId) {
    BattleCombatant attacker;
    CombatTarget combatTarget;
    BattleUnit *actingUnit;
    s32 rosterTargetTotal;
    s32 i;

    actingUnit = x3_unitSideGet(unitId);
    x3_calcEp(actingUnit, -x3_entryCostGet(actingUnit, x3_battleEtherEntryGet(slotId)));
    x3_calcPara2OrgSub(actingUnit);
    attacker.unit = actingUnit;
    attacker.commandKind = 3;
    attacker.command = x3_battleEtherEntryGet(slotId);
    attacker.commandId = slotId;
    if (attacker.command->flags & ITEM_TARGETS_PARTY) {
        rosterTargetTotal = x3_battleCurrentRosterEntryCountGet();
        for (i = 0; i < rosterTargetTotal; i++) {
            gEtherTargetIds[i] = x3_battleCurrentRosterEntryIdGet(i);
        }
    } else {
        rosterTargetTotal = 1;
        gEtherTargetIds[0] = targetId;
    }
    for (i = 0; i < rosterTargetTotal; i++) {
        combatTarget.unit = x3_unitSideTouch(gEtherTargetIds[i]);
        x3_battleUnitSetValueByKind(&attacker, &combatTarget);
        combatTarget.result = x3_calcDmg(&attacker, &combatTarget);
        x3_calcHpDmg(&attacker, &combatTarget);
        x3_calcPara2OrgSub(combatTarget.unit);
    }
}

static s32 gItemTargetIds[BATTLE_UNIT_COUNT];

/* Uses an item on its target unit, or to every unit of a range when the slot targets the party. The range
 * is 13..16 when readyFlags bit 0x10 is set, else 1..10 (kept as numbers: their meaning is not proven). */
void x3_unitUseItemOnTargets(s32 unused, s32 targetId, s32 slotNumber) {
    CombatCommand *battleSlot;
    s32 *targetIdCursor;
    s32 rosterTargetTotal;
    s32 lastTargetId;
    s32 firstTargetId;
    s32 i;

    rosterTargetTotal = 0;
    battleSlot = x3_battleItemRecordGet(slotNumber);
    if (battleSlot->flags & ITEM_TARGETS_PARTY) {
        battleSlot = x3_battleItemRecordGet(slotNumber);
        if (battleSlot->readyFlags & 0x10) {
            firstTargetId = 0xD;
            lastTargetId = 0x10;
        } else {
            firstTargetId = 1;
            lastTargetId = 0xA;
        }
        for (i = firstTargetId; i <= lastTargetId; i++) {
            gItemTargetIds[rosterTargetTotal] = i;
            rosterTargetTotal++;
        }
    } else {
        rosterTargetTotal = 1;
        gItemTargetIds[0] = targetId;
    }
    if (rosterTargetTotal > 0) {
        i = rosterTargetTotal;
        targetIdCursor = gItemTargetIds;
        do {
            BattleUnit *targetBattleUnit;

            i--;
            targetBattleUnit = x3_unitSideGet(*targetIdCursor);
            targetIdCursor++;
            x3_battleSlotApply(0, targetBattleUnit, slotNumber);
            x3_calcPara2OrgSub(targetBattleUnit);
        } while (i != 0);
    }
}

/* .bss: the uninitialized data of this file, in address order. */
static s32 gEtherTargetIds[18];
static s32 gItemTargetIds[BATTLE_UNIT_COUNT];
XenoActor *x3_gUnitActorTable[10];
