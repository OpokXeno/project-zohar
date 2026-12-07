/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_BATTLE_H
#define INCLUDE_OV02_ROBO_BATTLE_H

#include "shared.h"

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

#endif /* INCLUDE_OV02_ROBO_BATTLE_H */
