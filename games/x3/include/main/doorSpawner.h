#ifndef INCLUDE_MAIN_DOORSPAWNER_H
#define INCLUDE_MAIN_DOORSPAWNER_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Cuts every running stun of a cast character with at most 300 frames left down to 2 frames (called when the field
 * resumes after a battle); returns how many were cut. */
s32 x3_castCharacterStunsCut(void);

void x3_castCharacterBindGround(RgDispModel *slot, s32 newResourceId);

/* Ground binder of kind 0x100 (doors, bits 0, class 3): resets the collision object of the actor, binds the ground mesh
 * of the given keep id and saves the radius. */
void x3_doorBindGround(RgDispModel *slot, s32 newResourceId);

#endif /* INCLUDE_MAIN_DOORSPAWNER_H */
