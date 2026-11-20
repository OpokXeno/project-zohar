#ifndef INCLUDE_MAIN_ENEMY_1_H
#define INCLUDE_MAIN_ENEMY_1_H

#include "shared.h"

/* Functions of src/main/enemy_1.c that other files call. */

void x2_Enemy_Init(int slotIndex);
void x2_ACT_updateEnemy(int index);
int x2_uwamonoMoveAlongHeading(int index, Vector4 *target, float speed);
int x2_uwamonoCopyPointIfNear(int index, const Vector4 *point, signed char copyFlag);
int x2_TM_Check_Before_Eyes(int slotIndex, float length);
void x2_uwamonoSetMotion(int slotIndex, int motion, float speed);
void x2_Enemy_ActionReady(int slot_index, signed char action);

#endif /* INCLUDE_MAIN_ENEMY_1_H */
