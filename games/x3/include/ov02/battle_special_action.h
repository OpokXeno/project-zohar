/* header_harvest: hand-maintained (the special actions of the commands: Steal, the special sequences 0x41 to 0x44 and
 * their prompts). */
#ifndef INCLUDE_OV02_BATTLE_SPECIAL_ACTION_H
#define INCLUDE_OV02_BATTLE_SPECIAL_ACTION_H

#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"
#include "shared.h"

void x3_battleSpecialActionArm(BattleCombatant *unit);
s32 x3_battleSpecialActionUpdate(BattleCombatant *attacker);
void x3_battleSpecialActionPromptArm(BattleUnit *handle);
s32 x3_battleSpecialActionPromptConsume(void);
void x3_battleUnitTrySteal(BattleUnit *battleUnit, int percent);
s32 x3_battleStealMessageDone(void);

#endif /* INCLUDE_OV02_BATTLE_SPECIAL_ACTION_H */
