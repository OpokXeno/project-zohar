/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_BATTLE_H
#define INCLUDE_OV02_ROBO_BATTLE_H

#include "shared.h"
#include "ov02/robo.h"

typedef unsigned int u32;

#include "ov02/robo_map.h"

struct BattleActor;
struct BattleUnit;

/* The enemy unit slots: ROBO_BATTLE_UNIT_COUNT less ROBO_BATTLE_PLAYER_COUNT of robo_battle_table.h. */
#define ROBO_ENEMY_SLOT_COUNT 9

/* The enemy ids of the battle about to start (0xAC7DD0, right after gRoboBattleTable): one per enemy unit slot. */
typedef struct RoboEnemyList {
    int ids[ROBO_ENEMY_SLOT_COUNT];
    int count;
} RoboEnemyList;

extern RoboEnemyList x3_gRoboEnemyList;

void *x3_roboBattleUnitGet(u32 battleSlotIndex, const char *caller_file, s32 caller_line);
/* The battle actor of the unit, or 0. */
struct BattleActor *x3_roboBattleActorFindByUnit(struct BattleUnit *entry);
RoboBattleState *x3_roboBattleStateBlockGet(void);
/* The actor's slot in the battle table, or -1. */
int x3_roboBattleUnitSlot(struct BattleActor *actor);
int x3_roboCurrentIsPlayer(struct BattleActor *actor);
int x3_roboCurrentIsEnemy(struct BattleActor *actor);
void x3_roboBattleStart(void);
/* Brings the reserve actor into the battle if it is flagged for it. */
void x3_roboBattleReserveReplace(struct BattleActor *actor);

s32 x3_roboBattleFrameCountGet(void);
s32 x3_roboSerialGet(void);

/* Functions of ov02/robo_battle. */
void x3_roboBattleStartup(void);
void x3_roboEnemyListBuild(void);
void x3_roboBattleMainLoop(void);
void x3_roboSceneHookCall(void);

/* Selects the camera shot of an E.S. step (ov02/battle_camera_shot). */
void x3_battleCameraShotSet(s32 armMode, BattleActor *firstActor, BattleActor *secondActor);
extern void (*gRoboSceneHookTable[1])(void);
s32 x3_roboRemainingEnemiesGet(void);
void x3_roboRemainingEnemiesSet(s32 remainingEnemies);
s32 x3_roboStartModeGet(void);
void x3_roboBattleExitRequest(void);
void x3_roboSoftResetAllowSet(void);
void x3_roboSoftResetAllowClear(void);
void x3_roboBattleTurnBegin(void);
void x3_roboDeadListAdd(BattleActor *battleUnit);
void x3_roboNoopStep(void);
void x3_roboPlayerMoveFromPad(BattleActor *actor, PadRecord *pad);
void *x3_roboCurrentBattleUnitGet(s32 battleSlot);
s32 x3_roboUnitTblIndexFind(BattleActor *actor);
s32 x3_roboFirstSlotForSide(s32 isPlayer);
s32 x3_roboEndSlotForSide(s32 isPlayer);
s32 x3_roboSlotCountForSide(s32 isPlayer);
void x3_roboGetSideRange(BattleActor *actor, s32 sameSide, s32 *sideFirstSlot, s32 *sideEndSlot);
s32 x3_roboQueryDisabled(void);
void x3_roboUnitTableSerialBump(void);
s32 x3_roboPlayerAliveScan(s32 *aliveCount);
s32 x3_roboEnemyAliveScan(s32 *aliveCount);
void *x3_roboCurrentMotionActorGet(s32 battleSlot);
s32 x3_roboCurrentBattleKeyGet(s32 battleSlot);
void x3_roboCurrentPercentRatio(s32 battleSlot, f32 *ratio, f32 *limit);
void x3_roboEffectsCleanup(s32 active);
void x3_roboResumeRequest(s32 resumeAction);
s32 x3_roboIsEnabled(void);
void x3_roboParamEnsureActive(void);

#endif /* INCLUDE_OV02_ROBO_BATTLE_H */
