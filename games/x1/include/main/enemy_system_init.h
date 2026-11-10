#ifndef INCLUDE_MAIN_ENEMY_SYSTEM_INIT_H
#define INCLUDE_MAIN_ENEMY_SYSTEM_INIT_H

#include "shared.h"

struct Actor;

/* Functions and data used by other translation units. */
struct Actor *x1_ACT_createEnemy(int number, int id);
void x1_Enemy_SystemInit(void);
int x1_Enemy_LoadPreset(void *buffer, const char *preset_name);
void x1_TM_Script_Spline_Add(int number, float x, float y, float z);

#endif /* INCLUDE_MAIN_ENEMY_SYSTEM_INIT_H */
