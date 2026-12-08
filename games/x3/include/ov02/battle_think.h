/* header_harvest: hand-maintained (the functions of ov02/battle_think). */
#ifndef INCLUDE_OV02_BATTLE_THINK_H
#define INCLUDE_OV02_BATTLE_THINK_H

#include "ov02/calc_hit.h"

#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "shared.h"

void x3_sbLastResultClear(void);
s32 x3_sbLastResultGet(void);
void x3_unitThinkStart(BattleUnit *unit);
void x3_unitThinkBoost(BattleUnit *unit);
s32 x3_unitParaFieldGet(s32 unitIndex, s32 fieldId);
void x3_unitParaFieldSet(s32 index, s32 field, s32 value);
s32 x3_boostGaugeGetField(s32 gaugeIndex, s32 gaugeFieldId);
void x3_boostGaugeSetField(s32 gaugeIndex, s32 gaugeFieldId, s32 gaugeByteValue);
void x3_unitThinkEnemy(BattleUnit *unit);
void x3_thinkSendEnd(BattleUnit *unit);

/* An event of a unit that the script is told about: 1 its turn, 2 a hit, 4 its turn in the order. */
typedef struct ScriptEvent {
    BattleUnit *unit;       /* +0x00 */
    BattleUnit *attacker;   /* +0x04: event 2 */
    CombatCommand *command; /* +0x08: event 2 */
    s32 commandId;          /* +0x0C: event 2 */
} ScriptEvent;

void x3_unitScriptEventSend(s32 kind, ScriptEvent *event);
s32 x3_combatCommandFieldSelect(CombatCommand *command, s32 field);
void x3_sbThreadPostValue(s32 postedValue, s32 unused);
void x3_thinkDispatch(BattleUnit *unit, BattleCommand *record);
s32 x3_unitCommandUsable(BattleUnit *unit, BattleCommand *record);

#endif /* INCLUDE_OV02_BATTLE_THINK_H */
