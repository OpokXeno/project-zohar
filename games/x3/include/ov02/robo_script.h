/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_SCRIPT_H
#define INCLUDE_OV02_ROBO_SCRIPT_H

/* ov02/robo_script. */

#include "ov02/robo.h"

/* void: roboDeadseqUpdateEnemy matches only with it (with int its first state store takes v1); no caller reads a
 * result. */
void x3_roboScriptEnqueueRequest(const char *name, int mode, BattleActor *actor, int arg3, int arg4);

#endif
