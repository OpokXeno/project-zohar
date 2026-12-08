#ifndef INCLUDE_MAIN_HUDSCENECALLS_H
#define INCLUDE_MAIN_HUDSCENECALLS_H

#include "shared.h"

/* Calls that the battle HUD files make into the scene and reticle code (the scene tables of the battle HUD and the
 * target reticle). The definitions are in the files of the battle HUD group, the shapes below are the ones the callers
 * of the nj widgets use. */

/* Gives the reticle the actor it follows (0 for none) and sets its colour set. */
struct XenoActor;
void x3_reticleAssignActor(struct XenoActor *actor);
void x3_reticleSetColourSet(s32 colourSet);
/* Clears the slot groups of the scene tables. */
void x3_sceneSlotGroupsReset(void);
/* Stores value in word tableIndex of the scene word table, wrapped selects the wrapping store. */
void x3_sceneWordTableStore(s32 tableIndex, s32 value, s32 wrapped);
/* Sets word tableIndex of the value table. */
void x3_valueTableSet(s32 tableIndex, s32 tableValue);

#endif /* INCLUDE_MAIN_HUDSCENECALLS_H */
