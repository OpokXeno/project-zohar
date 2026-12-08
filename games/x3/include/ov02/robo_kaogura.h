#ifndef INCLUDE_OV02_ROBO_KAOGURA_H
#define INCLUDE_OV02_ROBO_KAOGURA_H

#include "ov02/robo.h"
#include "ov02/kaogura.h"

/* Functions of ov02/robo_kaogura. */
const RoboIndexRow *x3_roboScriptIndexRowGet(const BattleActor *actor);
s32 x3_roboFacePictureIndexResolve(s32 scriptArg);
s32 x3_roboVoiceLineIndexResolve(s32 scriptArg);
void x3_roboFaceCutInStart(const BattleActor *actor, s32 slot);
void x3_roboBattleFirstTwoFind(BattleActor **first, BattleActor **second);
void x3_roboStrategyLinesPlay(const BattleActor *first, const BattleActor *second);
const RoboNameEntry *x3_roboNameEntryGet(s32 entryIndex);
const FaceCutInImage *x3_roboFacePictureGet(s32 scriptArg);
const char **x3_roboVoiceLineGet(s32 scriptArg);
void x3_roboScriptBufferClear(void *scriptBuffer);

#endif
