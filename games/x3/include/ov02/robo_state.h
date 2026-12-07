/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_STATE_H
#define INCLUDE_OV02_ROBO_STATE_H

/* The battle flow of ov02/robo_state. */

void x3_roboBattleFlowInit(void);

/* Functions of ov02/robo_state. */
void x3_roboBattleFlowStep(PadRecord *voiceFlags);
void x3_roboBattleFlowSetInputActive(s32 resetSound);
void x3_roboBattleFlowStubEnter(void *flowState);
void x3_roboBattleFlowAnimaBonusStep(void *flowState);
void x3_roboBattleFlowTraceAttackIdle(void *flowState);
void x3_roboBattleFlowFinishUnit(void *flowState);
void x3_roboBattleFlowStubLeave(void *flowState);
void x3_roboBattleFlowSetScriptIfActive(void *flowState);
void x3_roboBattleFlowChargeNext(void *flowState);
void x3_roboBattleFlowSetScriptOnIdle(void *flowState);
void x3_roboBattleFlowRunSeqSetScript(void *flowState);
void x3_roboBattleFlowSetScriptOnFlag(void *flowState);
void x3_roboBattleFlowPlayerWin(void *flowState);
void x3_roboBattleFlowPlayerLose(void *flowState);
void x3_roboBattleFlowPlayerEscape(void *flowState);
void x3_roboBattleFlowPlayerAdvance(s32 *flowStep);
void x3_roboBattleFlowSetState(s32 level, const char *file, s32 line);
void x3_roboBattleFlowEndTurnUnits(void);
s32 x3_roboBattleFlowSkipRequested(void);
void x3_roboBattleFlowResetSlots(void);
void x3_roboBattleFlowDeadWaitStart(void);
void x3_roboBattleFlowDeadWaitTick(void);
void x3_roboBattleFlowSelectEndState(void);
void x3_roboBattleFlowReserveUnits(void);
void x3_roboBattleFlowFinishAllUnits(void);
s32 x3_roboFlowPhaseGet(void);
s32 x3_roboFlowPhaseIsIdle(void);

#endif
