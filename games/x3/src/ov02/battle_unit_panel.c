/*
 * OV02 original TU 21: 0x00a89f50..0x00a8a110 (7 functions)
 */
#include "common.h"
#include "main/battle_shared.h"
#include "shared.h"
#include "ov02/battle_turn_order.h"
#include "ov02/robo.h"
#include "ov02/battle_unit_panel.h"

void x3_reticlePoint(struct XenoActor *actor, s32 colourSet);
void x3_hudTargetPanelSetVisible(s32 bitOn);
void x3_hudReticlesSetVisible(s32 bitOn);

/* Turns on the two block flags 0x40 and 0x1000 of the scene state. */
void x3_sceneEnableBlockFlags(void) {
    x3_hudReticlesSetVisible(1);
    x3_hudTargetPanelSetVisible(1);
}

void x3_sceneFlagsClearSlots(void);

/* Turns both block flags off and clears the scene slots. */
void x3_sceneDisableBlockFlags(void) {
    x3_hudReticlesSetVisible(0);
    x3_hudTargetPanelSetVisible(0);
    x3_sceneFlagsClearSlots();
}

void x3_sceneIndexFlagSet(s32 slotNumber);
void x3_sceneRecordFlagSet(s32 recordNumber);

/*
 * Highlights the panel of one unit: sets its actor level, flags its slot number in the unit
 * list and its record in the table grid. The slot number counts the present units before it.
 */
void x3_vpadUnitPanelHighlight(BattleUnit *panelUnit) {
    s32 slotNumber = 0;
    s32 i;
    s32 column;
    BattleUnit *candidate;

    x3_reticlePoint(panelUnit->motionActor, (panelUnit->stats->lookupKey < BATTLE_UNIT_COUNT) * 2);
    for (i = 0; i < x3_battleUnitCount(); i++) {
        candidate = x3_battleUnitGet(i);
        if (candidate != 0) {
            if (candidate == panelUnit) {
                x3_sceneIndexFlagSet(slotNumber++);
            } else {
                slotNumber++;
            }
        }
    }
    /* kept: 2 rows; the row count of the grid is not proven here. */
    for (i = 0; i < 2; i++) {
        for (column = 0; column < BATTLE_TABLE_COLUMN_COUNT; column++) {
            candidate = x3_boostGridCellGet(i, column);
            if (candidate != 0 && candidate == panelUnit) {
                x3_sceneRecordFlagSet((panelUnit->stats->lookupKey < BATTLE_UNIT_COUNT) ^ 1);
            }
        }
    }
}

/* Clears the scene slots, then highlights the unit's panel. */
void x3_sceneResetAndRun(BattleUnit *panelUnit) {
    x3_sceneFlagsClearSlots();
    x3_vpadUnitPanelHighlight(panelUnit);
}

/* Clears the scene slots and enables the motion actor of one unit at level 1. */
void x3_sceneActorResetFlags(BattleUnit *sceneUnit) {
    x3_sceneFlagsClearSlots();
    x3_reticlePoint(sceneUnit->motionActor, 1);
}

/* Clears the scene slots only. */
void x3_sceneResetBlockFlags(void) {
    x3_sceneFlagsClearSlots();
}

/* Highlights the panel of one unit (vpadUnitPanelHighlight without clearing the slots). */
void x3_sceneRunDefault(BattleUnit *panelUnit) {
    x3_vpadUnitPanelHighlight(panelUnit);
}
