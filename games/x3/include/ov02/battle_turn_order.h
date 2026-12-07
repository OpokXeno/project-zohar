/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_BATTLE_TURN_ORDER_H
#define INCLUDE_OV02_BATTLE_TURN_ORDER_H

/* The turn order, the Boost grid and the virtual pad helpers, with the step stack type shared with other files. */

#include "shared.h"
#include "ov02/robo.h"
#include "ov02/unit_tbl.h"

struct SaveStack;

/* A step of the battle step chain: battleStackSetSuccessorStep and battleStackPush take one, and the chain driver calls
 * it with its stack. */
typedef void (*SaveStackStep)(struct SaveStack *context);

/* The step stack of a battle step chain, which is also a callback slot of battle_slot.c: the claim word, the step the
 * update sweep runs (the top of the stack) and the draw hook, then SAVE_STACK_LEVELS levels and the depth. A level
 * holds the step that was the top when the level was pushed and the level's own cells. */
#define SAVE_STACK_LEVELS 4      /* levels of a SaveStack (a push to this depth is refused) */
#define SAVE_STACK_LEVEL_CELLS 5 /* cells of a level, the saved step among them */

typedef struct SaveStackLevel {
    SaveStackStep savedStep;
    int slots[SAVE_STACK_LEVEL_CELLS - 1];
} SaveStackLevel;

struct SaveStack {
    int claimAndSkipFlags;
    SaveStackStep step; /* the top: the step battleStackSetSuccessorStep stores and battleStackPush pushes */
    SaveStackStep drawHook;
    SaveStackLevel levels[SAVE_STACK_LEVELS];
    int count;
};

void x3_battleTablesReset(void);
int x3_battleStartModeGet(void);
void x3_battleTurnOrderInit(void);
void x3_battleTurnOrderNewRound(void);
void x3_battleTurnOrderAddSide(s32 side);
int x3_battleTurnOrderIsDone(void);
void x3_battleTurnOrderInsert(BattleUnit *battleUnit);
int x3_battleCounterGetRemaining(void);
int x3_battleUnitCount(void);
void x3_battleEmptyHook(void);
void x3_battleVPadReset(void);
void x3_dataVPadModeSet(int newPadMode);
void x3_dataVPadSet(int virtualPad);
unsigned short x3_dataVPadReadButtons(int kind);
unsigned short x3_dataVPadReadTailWord(int kind);
int x3_battleStackGetSlot(struct SaveStack *stack, int cellInLevel);
int x3_battleStackSetSlot(struct SaveStack *stack, int cellInLevel, int cellValue);
BattleUnit *x3_boostGridCellGet(int row, int column);
void x3_boostGridRemove(BattleUnit *battleUnit);
BattleUnit *x3_battleUnitGet(int unitNumber);
int x3_boostGridStore(BattleUnit *battleUnit, int boostColumn);
s32 x3_calcBoostChk(BattleUnit *unit, s32 boostColumn);
BattleUnit *x3_battleTurnOrderNext(s32 *cursor);

/* Boost grid of boostGridCellGet: cell = row (side) * 2 + column (Boost column). */
#define BATTLE_TABLE_COLUMN_COUNT 2

#endif
