#include "common.h"
#include "shared.h"
#include "ov02/battle_slot.h"
#include "ov02/battleStepStack.h"

struct SaveStack;

#include "ov02/battle_turn_order.h"

/* Creates the step stack of a battle step chain: takes a save stack from battleCallbackSlotClaim (battle_slot.h) and
 * resets its depth and top. */
struct SaveStack *x3_battleStackNew(void) {
    struct SaveStack *stack;

    stack = x3_battleCallbackSlotClaim();
    if (stack != 0) {
        stack->count = 0;
        stack->top = 0;
        stack->unmodeled_08 = 0;
    }
    return stack;
}

/* Sets the successor step of a battle step stack: stores successorStep at +0x04.
 * Its callers pass step functions. */
void x3_battleStackSetSuccessorStep(struct SaveStack *stack, SaveStackStep successorStep) {
    stack->step = successorStep;
}

/* Pushes a step on the stack: keeps the top in the cell below the new level and makes pushedStep the top.
 * The depth stops at SAVE_STACK_LEVELS - 1; a push that reaches the limit leaves the top alone. */
void x3_battleStackPush(struct SaveStack *stack, SaveStackStep pushedStep) {
    int depth;
    int *savedTop;

    depth = stack->count;
    stack->count = depth + 1;
    savedTop = &stack->cells[depth * SAVE_STACK_LEVEL_CELLS - 1];
    *savedTop = stack->top;
    if (depth + 1 >= SAVE_STACK_LEVELS) {
        stack->count = SAVE_STACK_LEVELS - 1;
        return;
    }
    stack->step = pushedStep;
}

/* Pops a step: restores the top kept by the last push. */
void x3_battleStackPop(struct SaveStack *stack) {
    int depth;
    int *savedTop;

    depth = stack->count - 1;
    stack->count = depth;
    if (depth < 0) {
        stack->count = 0;
        return;
    }
    savedTop = &stack->cells[depth * SAVE_STACK_LEVEL_CELLS - 1];
    stack->top = *savedTop;
}
