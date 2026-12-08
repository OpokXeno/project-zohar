/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_ROBO_CMD_H
#define INCLUDE_OV02_ROBO_CMD_H

#include "ov02/robo.h"

/* Command ids ROBO_COMMAND_WEAPON_FIRST.. are the weapon commands, whose data queueGetSlotValue selects. */
#define ROBO_COMMAND_WEAPON_FIRST 6
#define ROBO_COMMAND_WEAPON_COUNT 6

/* What queueGetCommandInfo reports about one command (0x14 bytes, cleared as a whole). */
typedef struct RoboCommandInfo {
    int hasTech;            /* +0x00: the actor has a tech for the command */
    int affordable;         /* +0x04: the energy covers it on top of the queued commands */
    int cost;               /* +0x08: its energy cost */
    const char *name;       /* +0x0C */
    const char *secondText; /* +0x10: second string of the record */
} RoboCommandInfo;

void x3_queueReset(BattleActor *commandUnit);
void x3_queueClearCommands(BattleActor *commandUnit);
int x3_queueGetCurrent(BattleActor *commandUnit);
void x3_queueAdvance(BattleActor *commandUnit);
void x3_queueRestartWithValue(BattleActor *commandUnit, int commandId);
void x3_queuePush(BattleActor *commandUnit, int commandId);
void x3_queueSetPair(BattleActor *commandUnit, int commandTargetIndex, int secondarySlot);
void x3_queuePop(BattleActor *commandUnit);
void x3_queueAssertNotEmptyAndFlag(BattleActor *commandUnit);
int x3_queueIsEmpty(BattleActor *commandUnit);
int x3_queueIsAtStart(BattleActor *commandUnit);
int x3_queueIsExhausted(BattleActor *commandUnit);
short x3_queueGetSlotValue(BattleActor *commandUnit, int slotId);
/* The tech number of the command, 0 without one. */
int x3_queueGetTechNumber(BattleActor *commandUnit, int commandId);
/* The first weapon command id, ROBO_COMMAND_WEAPON_FIRST; the parameter is not read, the callers pass the actor. */
int x3_roboCommandWeaponFirstGet(BattleActor *unusedActor);
void x3_queueGetCommandInfo(BattleActor *commandUnit, int commandId, RoboCommandInfo *info);

/* Functions of ov02/robo_cmd. */
void x3_queueExecuteCurrent(BattleActor *commandUnit);
void x3_queueRunQueuedAttack(BattleActor *commandUnit);
void x3_queueRunLookupAttack(BattleActor *commandUnit, s32 paramIndex);
void x3_queueCommitWithMode(BattleActor *commandUnit, s32 commitMode);
void x3_queueCommitCharge(BattleActor *commandUnit);
void x3_queueSkipCurrent(BattleActor *commandUnit);
void x3_queueRunItemAttack(BattleActor *commandUnit);
void x3_queueCommitEscape(BattleActor *commandUnit);
s32 x3_queueIsValidSlot(s32 commandIndex, u32 slotNumber);
s32 x3_queueIsSlotEightCommand(s32 commandIndex, s32 slotNumber);

#endif /* INCLUDE_OV02_ROBO_CMD_H */
