#ifndef ENEMY_SYSTEM_INIT_H
#define ENEMY_SYSTEM_INIT_H

#include "shared.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "main/get.h"

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];
/* The records of the current preset table: AdrsEnemyPreset after its count. */
extern EnemyPreset *x1_AdrsEnemy;

void x1_ACT_updateEnemy(Actor *self);
void x1_UnduParamInit(UnduParam *query);

#endif
