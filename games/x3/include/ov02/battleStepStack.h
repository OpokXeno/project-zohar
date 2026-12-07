/* header_harvest: hand-maintained (the functions of ov02/obj_slot). */
#ifndef INCLUDE_OV02_BATTLESTEPSTACK_H
#define INCLUDE_OV02_BATTLESTEPSTACK_H

#include "ov02/battle_turn_order.h"

#include "shared.h"

struct SaveStack;

struct SaveStack *x3_battleStackNew(void);
void x3_battleStackPop(struct SaveStack *stack);
void x3_battleStackPush(struct SaveStack *stack, SaveStackStep pushedStep);
void x3_battleStackSetSuccessorStep(struct SaveStack *stack, SaveStackStep successorStep);

/* Levels of the save stack and the cells saved per level. */
#define SAVE_STACK_LEVELS 4      /* levels of a SaveStack (a push to this depth is refused) */
#define SAVE_STACK_LEVEL_CELLS 5 /* cells per SaveStack level */

#endif /* INCLUDE_OV02_BATTLESTEPSTACK_H */
