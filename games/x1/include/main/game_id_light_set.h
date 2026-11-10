#ifndef INCLUDE_MAIN_GAME_ID_LIGHT_SET_H
#define INCLUDE_MAIN_GAME_ID_LIGHT_SET_H

#include "shared.h"
#include "main/act_1.h"
#include "main/Undulate.h"

typedef unsigned int IdLightQuadword __attribute__((mode(TI)));

typedef struct IdLightPair {
    IdLightQuadword color;
    IdLightQuadword direction;
} IdLightPair;

/* A light preset as main/game_bg_draw_type.c declares its table (0xF0 bytes): ambient, then
 * colour and direction pairs. It has the size and layout of a StudioLight, as which
 * GameIdLightSet reads the table. */
typedef struct IdLightSet {
    IdLightQuadword ambientColor;
    IdLightPair lights[3];
    IdLightQuadword unmodeled_70[8];
} IdLightSet;

/*
 * Updates the actor's light from the light id of the floor under it. A null query probes
 * the floor light layer at the actor's position with the built-in query block.
 */
void x1_GameIdLightSet(Actor *x1_actor, UnduParam *query);

#endif /* INCLUDE_MAIN_GAME_ID_LIGHT_SET_H */
