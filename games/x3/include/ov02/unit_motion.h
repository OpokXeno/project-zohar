/* header_harvest: hand-maintained (the functions of ov02/unit_motion). */
#ifndef INCLUDE_OV02_UNIT_MOTION_H
#define INCLUDE_OV02_UNIT_MOTION_H

#include "shared.h"
#include "ov02/unit_tbl.h"
#include "ov02/calc_hit.h"
#include "main/xenoActor.h"
s32 x3_unitActorKeyNext(BattleUnit *battleUnit);
void x3_unitClearSlotCounters(BattleUnit *battleUnit);
void x3_unitResetActor(struct XenoActor *actor);
void x3_unitResetMotion(BattleUnit *battleUnit);
void x3_unitSetMotionPhase(BattleUnit *battleUnit, s32 phase);
void x3_unitSetupPhaseActor(BattleUnit *battleUnit, int selector);
void x3_unitStartDeadMotion(BattleUnit *battleUnit);
s32 x3_unitIsActorDone(BattleUnit *battleUnit);
void x3_unitRefreshPhase(BattleUnit *battleUnit);
void x3_unitSetModeMotion(BattleUnit *battleUnit, CombatCommand *command, s32 mode, s32 flag);

#endif /* INCLUDE_OV02_UNIT_MOTION_H */
