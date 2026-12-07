/*
 * OV02 original TU 42: 0x00a8ed30..0x00a8ee98 (8 functions): one-line wrappers that pass a unit's table slot to the
 * camera shot submitters of main
 */
#include "common.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/unit_target_submit.h"

s32 x3_camShotSubmitTargetPrimary(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetPrimary for the unit's table slot. */
void x3_unitCamShotTargetPrimary(BattleUnit *targetBattleUnit) {
    x3_camShotSubmitTargetPrimary(targetBattleUnit->stats->tblSlot);
}

s32 x3_camShotSubmitTargetSecondary(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetSecondary for the unit's table slot. */
void x3_unitCamShotTargetSecondary(BattleUnit *targetBattleUnit) {
    x3_camShotSubmitTargetSecondary(targetBattleUnit->stats->tblSlot);
}

s32 x3_camShotSubmitTargetLatched(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetLatched for the unit's table slot. */
void x3_unitCamShotTargetLatched(BattleUnit *targetBattleUnit) {
    x3_camShotSubmitTargetLatched(targetBattleUnit->stats->tblSlot);
}

s32 x3_camShotSubmitTargetLatchedSecond(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetLatchedSecond for the unit's table slot. */
void x3_unitCamShotTargetLatchedSecond(BattleUnit *targetBattleUnit) {
    x3_camShotSubmitTargetLatchedSecond(targetBattleUnit->stats->tblSlot);
}

s32 x3_camShotSubmitTargetIfSet(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetIfSet for the unit's table slot, when the unit is not null. */
void x3_unitCamShotTargetIfSet(BattleUnit *targetBattleUnit) {
    if (targetBattleUnit != 0) {
        x3_camShotSubmitTargetIfSet(targetBattleUnit->stats->tblSlot);
    }
}

s32 x3_camShotSubmitNotAllFlagged(void);
s32 x3_camShotSubmitAllFlagged(void);

/* Starts the all-flagged shot list when every non-null unit of side 0 has targeting flag 0x4000, else the
 * not-all-flagged list. */
void x3_unitCamShotAllFlagged(void) {
    BattleUnit **units;
    s32 x3_battleUnitCount;
    s32 allFlagged;
    BattleUnit **cursor;
    s32 remaining;
    BattleUnit *battleUnit;

    x3_battleUnitCount = x3_unitTblGet(0, &units);
    allFlagged = 1;
    if (x3_battleUnitCount > 0) {
        cursor = units;
        remaining = x3_battleUnitCount;
        do {
            battleUnit = *cursor;
            cursor += 1;
            if (battleUnit != 0) {
                allFlagged = !(battleUnit->targetingFlags & 0x4000) ? 0 : allFlagged;
            }
            remaining -= 1;
        } while (remaining != 0);
    }
    if (allFlagged != 0) {
        x3_camShotSubmitAllFlagged();
        return;
    }
    x3_camShotSubmitNotAllFlagged();
}

s32 x3_camShotFinishScene(void);

/* Ends the camera shot sequence through camShotFinishScene. */
void x3_unitCamShotFinish(void) {
    x3_camShotFinishScene();
}

s32 x3_camShotSubmitTargetTertiary(s16 targetId);

/* Starts the camera shot list of camShotSubmitTargetTertiary for the unit's table slot. */
void x3_unitCamShotTargetTertiary(BattleUnit *targetBattleUnit) {
    x3_camShotSubmitTargetTertiary(targetBattleUnit->stats->tblSlot);
}
