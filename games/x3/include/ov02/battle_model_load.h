/* header_harvest: hand-maintained (the functions of ov02/battle_model_load). */
#ifndef INCLUDE_OV02_BATTLE_MODEL_LOAD_H
#define INCLUDE_OV02_BATTLE_MODEL_LOAD_H

#include "shared.h"
#include "ov02/battleMapRecord.h"
#include "ov02/unit_tbl.h"

struct SbImageHeader;

void x3_sbScriptImageInit(void);
void x3_battleModelBlocksAlloc(void);
s32 x3_mapModelKeyMake(s32 battleHandleIndex);
void x3_actionDispatchDefault(s32 kind, s32 value);
void x3_unitModelLoad(s32 kind, s32 value);
void x3_unitModelPreload(s32 actionKind, s32 actionValue);
s32 x3_unitMotionFileKeyGet(s32 kind);
s32 x3_weaponModelFileKeyGet(s32 id);
void x3_actionModelLoad(s32 kind, s32 value);
s32 x3_handleMakeType06(s32 battleHandleIndex);
void x3_battleDataSectionsLoad(void);
s32 x3_battleMapModelBind(struct BattleMapRecord *monster);
struct SbImageHeader *x3_sbScriptImageGet(void);
s32 x3_unitModelBind(BattleUnit *unit, s32 key);
s32 x3_unitBodyFileKeyGet(s32 kind);
s32 x3_actionModelBind(BattleUnit *unit, s32 kind, s32 id);

#endif /* INCLUDE_OV02_BATTLE_MODEL_LOAD_H */
