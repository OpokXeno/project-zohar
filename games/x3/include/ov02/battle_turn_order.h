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

/* Save stack of SAVE_STACK_LEVELS levels. `top` is the live value and `count` the depth. Level L has
 * SAVE_STACK_LEVEL_CELLS cells, cells[5L + slot]; the push from depth c keeps the old top in cells[5c - 1]
 * (unmodeled_0c for c = 0). */
struct SaveStack {
    int unmodeled_00;
    union {
        int top;
        SaveStackStep step; /* the successor step battleStackSetSuccessorStep stores, and battleStackPush pushes; the
                               same word as top */
    };
    int unmodeled_08;
    int unmodeled_0c;
    int cells[19 /* 4 levels * 5 cells - 1 */];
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
