/*
 * Declarations of src/main/enemy_2.c: the enemy command queue.
 */

#ifndef SRC_MAIN_ENEMY_2_H
#define SRC_MAIN_ENEMY_2_H

#include "shared.h"
#include "main/enemy_2.h"
#include "main/act_2.h"
#include "main/act_1.h"
#include "main/enemy_1.h"
#include "main/game_loop_state.h"
#include "main/set_motion.h"

#define ENEMY_ACTION_SLOT_COUNT 4

/* The bit Enemy_Command_Sac_Move and Enemy_Command_Sac_Turn set in
 * EnemyWorkEntry.state_flags to ask Script_Action for a timed move or turn. */
#define ENEMY_TURN_REQUEST ENEMY_STATE_FLAG_SCRIPT_ACTIVE

extern Actor x1_actor[ACTOR_COUNT];
extern EnemyWorkEntry x1_enepc[ENEMY_COUNT];

void x1_Enemy_Init(Actor *x1_actor);
void x1_Enemy_Pause(Actor *x1_actor);
void x1_Enemy_Command_Sac_Turn(Actor *x1_actor, int duration, float angle_degrees, float angle_mode, short axis);

#endif /* SRC_MAIN_ENEMY_2_H */
