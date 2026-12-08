/* header_harvest: hand-maintained (the functions of ov02/battle_menu). */
#ifndef INCLUDE_OV02_BATTLE_MENU_H
#define INCLUDE_OV02_BATTLE_MENU_H

#include "ov02/unit_tbl.h"
#include "shared.h"
#include "ov02/calc_hit.h"

void x3_vpadArtsMenuClose(void);
void x3_vpadEtherMenuClose(void);
void x3_vpadBattleItemMenuClose(void);
void x3_vpadActionMenuClose(void);
void x3_vpadReserveMenuClose(void);
void x3_vpadSmallMenuClose(void);
void x3_vpadArtsMenuBuild(BattleUnit *battleUnit);
void x3_buildSmallSlotTable(BattleUnit *battleUnit);
void x3_unitShowCommandName(BattleUnit *battleUnit, s32 slotIndex, CombatCommand *action);
void x3_vpadActionMenuBuild(BattleUnit *battleUnit);
void x3_vpadBattleItemMenuBuild(BattleUnit *battleUnit);
void x3_vpadReservePanelsUpdate(BattleUnit *battleUnit);
void x3_vpadEtherMenuBuild(BattleUnit *battleUnit);
s8 x3_vpadEtherMenuSelect(BattleUnit *battleUnit);
s32 x3_activeSlotGetNumber(BattleUnit *unit);
s32 x3_activeSlotGetValue(BattleUnit *unit);
s8 x3_vpadActionMenuSelect(BattleUnit *unit);
s8 x3_vpadBattleItemMenuSelect(BattleUnit *unit);
s8 x3_vpadArtsMenuSelect(BattleUnit *unit);

#endif /* INCLUDE_OV02_BATTLE_MENU_H */
