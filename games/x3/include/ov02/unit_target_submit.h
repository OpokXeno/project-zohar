/* header_harvest: hand-maintained (the functions of ov02/unit_target_submit). */
#ifndef INCLUDE_OV02_UNIT_TARGET_SUBMIT_H
#define INCLUDE_OV02_UNIT_TARGET_SUBMIT_H

#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_unitCamShotAllFlagged(void);
void x3_unitCamShotFinish(void);
void x3_unitCamShotTargetIfSet(BattleUnit *targetBattleUnit);
void x3_unitCamShotTargetLatched(BattleUnit *targetBattleUnit);
void x3_unitCamShotTargetLatchedSecond(BattleUnit *targetBattleUnit);
void x3_unitCamShotTargetPrimary(BattleUnit *targetBattleUnit);
void x3_unitCamShotTargetSecondary(BattleUnit *targetBattleUnit);
void x3_unitCamShotTargetTertiary(BattleUnit *targetBattleUnit);

#endif /* INCLUDE_OV02_UNIT_TARGET_SUBMIT_H */
