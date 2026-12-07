/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_RES_H
#define INCLUDE_OV02_ROBO_RES_H

#include "shared.h"

/* ov02/robo_res. */

/* The name string of the battle key, as batUnitNameGet returns it. */
char *x3_battleKeyNameGet(int battleKey);
char *x3_stringTableEntryGet(s32 stringIndex);
/* Starts loading the extended (special-move) effect resource (the payload section handed to battleActorFinishEntry). */
void x3_roboExtEffectLoad(void *resultData);
int x3_RgDispModelFindByName(const char *name);

#endif
