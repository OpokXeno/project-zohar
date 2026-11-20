#ifndef INCLUDE_MAIN_SET_MOTION_H
#define INCLUDE_MAIN_SET_MOTION_H

#include "shared.h"

/* Functions of src/main/set_motion.c that other files call. */

void x2_Enemy_After_Battle(int unusedKey);
int x2_Check_Actor(const Vector4 *from, int index);
int x2_Check_EnemyFound(void);
void x2_Enemy_FindByEar(int viewerIndex, const Vector4 *viewpoint);
void x2_Check_Discovery(int index);
void x2_Check_Encount(int index, signed char takeValue, int reactionValue);
void x2_Set_Spline_By_Route(int index, short step);
void x2_Homing_Search(int index);
void x2_Homing_Add(int index, short parent, float x, float y, float z);
int x2_Get_MostNear_Actor(short index);
void x2_Actor_LookAt(int index);
int x2_Actor_LookAt_Set(int index, signed char priority, int target, Vector4 *point);
int x2_Actor_LookAt_Release(int index, signed char threshold);

#endif /* INCLUDE_MAIN_SET_MOTION_H */
