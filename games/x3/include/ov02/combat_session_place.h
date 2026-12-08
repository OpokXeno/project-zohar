/* header_harvest: hand-maintained (the functions of ov02/combat_session_place). */
#ifndef INCLUDE_OV02_COMBAT_SESSION_PLACE_H
#define INCLUDE_OV02_COMBAT_SESSION_PLACE_H

#include "ov02/calc_hit.h"
#include "shared.h"

void x3_combatSessionPlaceAndStart(CombatSession *session);
void x3_combatSessionPlaceUnits(CombatSession *actor, s32 placeLayout);
void x3_combatSessionPlaceNear(CombatSession *actor);
void x3_combatSessionPlaceFar(CombatSession *actor);
/* Ends the current battle text scene (calls camShotEnd). */
void x3_battleTextSceneEnd(void);
void x3_combatSessionStartEvent(CombatSession *state);

#endif /* INCLUDE_OV02_COMBAT_SESSION_PLACE_H */
