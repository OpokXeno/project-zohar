/* header_harvest: hand-maintained (the functions of ov02/battle_noop_callbacks). */
#ifndef INCLUDE_OV02_BATTLE_NOOP_CALLBACKS_H
#define INCLUDE_OV02_BATTLE_NOOP_CALLBACKS_H

#include "shared.h"

void x3_sceneScriptNoOp(void);
void x3_battleCallbackNoOp(void);
s32 x3_battleAlwaysTrue(void);
s32 x3_battleAlwaysReady(void);

#endif /* INCLUDE_OV02_BATTLE_NOOP_CALLBACKS_H */
