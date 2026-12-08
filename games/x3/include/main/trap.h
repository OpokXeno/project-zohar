#ifndef INCLUDE_MAIN_TRAP_H
#define INCLUDE_MAIN_TRAP_H

#include "shared.h"
#include "main/mapUnitKinds.h"
#include "main/rg_dispmodel.h"

/* Native clearTrap: counts the traps whose update is trapStageStun, flagging each with 0x100000 so it cuts its timer to
 * 30 frames and stuns nobody more. */
s32 x3_trapClearAll(void);

/* Ground binder of kind 0x10000 (traps, bits 0x102, class 3): stores the ground mesh id in the unit and restarts the
 * collision object of the actor with it. */
void x3_trapBindGround(RgDispModel *slot, s32 layerId);

#endif /* INCLUDE_MAIN_TRAP_H */
