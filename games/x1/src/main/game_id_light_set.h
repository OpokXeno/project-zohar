#ifndef MAIN_GAME_ID_LIGHT_SET_H
#define MAIN_GAME_ID_LIGHT_SET_H

#include "shared.h"
#include "main/game_id_light_set.h"
#include "main/xgl_light.h"

/* The 16 floor light presets of main/game_bg_draw_type.c. Light id N selects entry N - 1. */
extern StudioLight x1_GameIdLight[16];

StudioLight *x1_xglStudioGetLight2(void);
void x1_UnduParamInit(UnduParam *query);
float x1_UnduCheck(float *sample, void *output, UnduParam *query);

#endif
