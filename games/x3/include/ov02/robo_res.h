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
void *x3_RgDispModelFindByName(s32 key);
void x3_battleResourceRetain(void *section);
void x3_battleResourceRelease(void *section);
void x3_RgDispModelBindNamed(s32 name, s32 modelName);

/* Functions of ov02/robo_res. */
void x3_RgDispModelCreateIfMissing(s32 name);
void x3_RgDispModelBindRecord(s32 name, void *dispModelHandle);
void *x3_battleFileLoadNew(s8 *dirName, s8 *fileName);
void x3_battleFileLoadInto(s8 *dirName, s8 *fileName, void *loadAddress);
void x3_RgDispModelSetLocalByName(s32 name);
s32 x3_RgDispModelIsBusy(void);
void x3_RgDispModelWaitIdle(void);
void x3_roboEffectRefsReset(void);

#endif
