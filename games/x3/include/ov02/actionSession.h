/* header_harvest: hand-maintained (the functions of ov02/mons_session). */
#ifndef INCLUDE_OV02_ACTIONSESSION_H
#define INCLUDE_OV02_ACTIONSESSION_H

#include "ov02/calc_hit.h"
#include "shared.h"
#include "ov02/unit_tbl.h"

/* A command queued for a unit. */
typedef struct ActionQueuedCommand {
    BattleUnit *unit;
    BattleCommand command;
} ActionQueuedCommand;

/* Arguments of the steps unitStepActionModelLoad and unitStepActionModelBind. */
typedef struct ActionStepArgs {
    s32 kind; /* +0x00 */
    s32 id;   /* +0x04 */
    BattleUnit *unit; /* the unit of the step */
} ActionStepArgs;

/* A unit command queued as a step: the unit that runs it and the command. */
typedef struct ActionStepRequest {
    BattleUnit *unit;
    BattleUnitCommand command;
} ActionStepRequest;

/* Arguments of the steps unitStepModelLoad, unitPlaceAt, unitActionInitFromTable and menuWepSpPanelSetUnits. */
typedef struct ActionSwapArgs {
    s32 entryId; /* +0x00 */
    s32 slot;    /* +0x04 */
    float x;     /* +0x08 */
    float z;     /* +0x0C */
} ActionSwapArgs;

/* A queued step: the index into gActionSecondarySteps and the arguments of that step. */
typedef struct ActionStep {
    s32 step;             /* +0x00 */
    union {               /* +0x04 */
        Vector4 args;     /* what actionStepAddCommand copies, whatever the arguments are */
        BattleUnit *unit; /* battleTargetUnitStep */
        ActionStepArgs action;
        ActionSwapArgs swap;
        ActionStepRequest queued; /* step 1 (actionStepUnitCommand) */
    };
} ActionStep;

void x3_actionCommandQueuesInit(void);
s32 x3_actionCommandQueueEmpty(void);
s32 x3_actionCommandQueueRun(void);
void x3_actionLinkActorToTarget(s32 actorEntryId, s32 targetActorHandle);
void x3_actionSessionBegin(void);
s32 x3_actionSessionTryEnd(void);
void x3_actionSessionSetOutcomes(void);
void x3_actionSessionSetMisses(void);
void x3_actionSessionStart(BattleUnit *unit, BattleCommand *request);
s32 x3_actionSessionStep(BattleCombatant *attacker, BattleUnit *target);
void x3_actionSessionSavePositions(void);
void x3_actionSessionEnd(void);
void x3_battleUnitsFaceFront(void);
void x3_actionApplyHits(BattleCombatant *attacker);
s32 x3_combatHitStateGet(BattleCombatant *attacker, CombatTarget *target);
void x3_actionQueueReaction(BattleCombatant *attacker, CombatTarget *target);
void x3_actionApplyActorFlags(BattleCombatant *attacker);
void x3_actionApplySefFlags(BattleCombatant *attacker, CombatTarget *target);
s32 x3_actionActorHasSefFlagOne(BattleCombatant *attacker, CombatTarget *target);
s32 x3_actionActorSefFlagBit28(BattleCombatant *attacker, CombatTarget *target);
s32 x3_actionSefReady(BattleCombatant *attacker);
void x3_actionAttachActor(BattleUnit *unit, s32 spawnId);
void x3_actionDetachActor(BattleUnit *unit);
void x3_actionCommandQueueAdd(BattleUnit *unit, BattleCommand *command);
void x3_actionStepAddRequest(BattleUnit *unit, BattleCommand *command);
void x3_actionStepAddUnitCommand(BattleUnit *unit, const BattleUnitCommand *command);
void x3_actionStepAddCommand(s32 stepNumber, const void *args);
void x3_actionStepAddVector(s32 stepNumber, const void *args);
s32 x3_actionStepQueueRun(void);

#endif /* INCLUDE_OV02_ACTIONSESSION_H */
