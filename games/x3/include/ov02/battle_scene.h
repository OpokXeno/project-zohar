/* header_harvest: hand-maintained (the functions of ov02/battle_scene). */
#ifndef INCLUDE_OV02_BATTLE_SCENE_H
#define INCLUDE_OV02_BATTLE_SCENE_H

#include "ov02/calc_hit.h"

void x3_calcStatAtk(BattleCombatant *attacker, CombatTarget *target);
/* Awards experience and skill points to the roster and applies the learn tables (the test loop's award step). */
void x3_battleTestAwardExperience(void);

#endif /* INCLUDE_OV02_BATTLE_SCENE_H */
