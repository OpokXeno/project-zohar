#ifndef INCLUDE_MAIN_SET_MOTION_H
#define INCLUDE_MAIN_SET_MOTION_H

#include "shared.h"
#include "main/Undulate.h"
#include "main/act_1.h"

/* Functions and data used by other translation units. */
extern float x1_LocaterAngle[16];
extern x1_s64 x1_EneTerritoryID[20];
extern short x1_EfTab_Code[];
extern short x1_EfTab_Intr[];
extern float x1_EfTab_Scal[];
extern UnduParam x1_UnduTest;
extern UnduParam x1_UnduTemp;
extern short x1_EfTab_Loop[15];
void x1_Check_Encount(struct Actor *enemy, signed char enable, signed char command);
short x1_Get_DefaultMotion(struct Actor *x1_actor, short motion_number);
extern void x1_Set_Motion(struct Actor *x1_actor, int motion, unsigned int mode);
void x1_Homing_Search(struct Actor *enemy);
extern void x1_Homing_Add(int actor_index, float x, float y, float z, short target_index);
void x1_Actor_LookAt(struct Actor *viewer);
extern void x1_Check_Discovery(struct Actor *enemy);
int x1_Actor_LookAt_Set(struct Actor *x1_actor, signed char duration, const Vector4 *target_position);
int x1_Actor_LookAt_Release(struct Actor *x1_actor, signed char duration);
/*
 * Sound_FootStep and Enemy_ActionReady always pass 1 for `play`; when it is
 * not 1 the positional call below is skipped and the function has no other
 * effect. `ignore_se_type` is 0 at Enemy_ActionReady's one sound_index == 1
 * call and 1 everywhere else (main:0x002d3930, 0x002d396c, 0x002d3a84,
 * 0x002d06d8, 0x002d0710, 0x002d0744); when it is 0 and sound_index is 2 or
 * 4, a bank whose RES_GetEnemySeType is 1 is skipped entirely.
 */
extern void x1_EnemySound(struct Actor *x1_actor, short sound_index, signed char play, signed char ignore_se_type);
void x1_Actor_LookAt_Init(struct Actor *x1_actor);
void x1_EnemySound_StopAll(signed char which);
void x1_Enemy_FindByEar(struct Actor *enemy, const Vector4 *sound_position);

#endif /* INCLUDE_MAIN_SET_MOTION_H */
