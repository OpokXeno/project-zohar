/* header_harvest: hand-maintained (the functions of ov02/battle_unit_panel). */
#ifndef INCLUDE_OV02_BATTLE_UNIT_PANEL_H
#define INCLUDE_OV02_BATTLE_UNIT_PANEL_H

#include "ov02/robo.h"
#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_sceneEnableBlockFlags(void);
void x3_sceneDisableBlockFlags(void);
void x3_sceneActorResetFlags(BattleUnit *sceneUnit);
void x3_sceneResetBlockFlags(void);
void x3_sceneRunDefault(BattleUnit *unit);
void x3_sceneResetAndRun(BattleUnit *unit);

#endif /* INCLUDE_OV02_BATTLE_UNIT_PANEL_H */
