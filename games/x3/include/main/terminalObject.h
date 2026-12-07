#ifndef INCLUDE_MAIN_TERMINALOBJECT_H
#define INCLUDE_MAIN_TERMINALOBJECT_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Restarts the effect of the terminal object with a new kind: resets its collision state, mode and scale. */
void x3_terminalRestartEffect(RgDispModel *owner, s32 newEffectKind);

#endif /* INCLUDE_MAIN_TERMINALOBJECT_H */
