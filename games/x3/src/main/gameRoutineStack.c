/* The step stack of the play session. For the port the steps are typed function pointers instead of code addresses
 * kept in words, and the sizes of the tables come from their types. */
#include "common.h"
#include "main/gameRoutineStack.h"

#define GAME_ROUTINE_COUNT 8

static int gGameRoutineTop;
static int gGameRoutineRepeatRequest;
GameRoutine x3_gGameRoutines[GAME_ROUTINE_COUNT];

/* The step on top of the stack, for the port's own readers (the autosave condition, the run report). */
GameRoutine x3_gameRoutineCurrent(void) {
    return x3_gGameRoutines[gGameRoutineTop];
}
/* One frame more than routines, as in the original. */
GameRoutineFrame x3_gGameRoutineFrameTable[GAME_ROUTINE_COUNT + 1];

/* Clears the game routine stack: index 0, no repeat request, and all eight routines. */
void x3_gameRoutineStackReset(void) {
    gGameRoutineTop = 0;
    gGameRoutineRepeatRequest = 0;
    memset(x3_gGameRoutines, 0, sizeof(x3_gGameRoutines));
}

/* Replaces the current (top) routine and sets the repeat request. */
void x3_gameRoutineReplace(GameRoutine routine, int repeatRequest) {
    gGameRoutineRepeatRequest = repeatRequest;
    x3_gGameRoutines[gGameRoutineTop] = routine;
}

/* Pushes a routine: copies the top frame to the next index and stores the routine there. Returns 0 when the stack
 * is full (index 7), else 1. */
int x3_gameRoutineStackPush(GameRoutine routine, int repeatRequest) {
    int topSlotIndex = gGameRoutineTop;
    int pushedSlotIndex;

    if (topSlotIndex >= GAME_ROUTINE_COUNT - 1) {
        return 0;
    }
    pushedSlotIndex = topSlotIndex + 1;
    x3_gGameRoutineFrameTable[pushedSlotIndex] = x3_gGameRoutineFrameTable[pushedSlotIndex - 1];
    gGameRoutineTop = pushedSlotIndex;
    x3_gGameRoutines[pushedSlotIndex] = routine;
    gGameRoutineRepeatRequest = repeatRequest;
    return 1;
}

/* Pops the top routine, or at index 0 clears routine 0 when it is set; sets the repeat request. Returns 0 when there is
 * nothing to pop, else 1. */
int x3_gameRoutineStackPop(int repeatRequest) {
    gGameRoutineRepeatRequest = repeatRequest;
    if (gGameRoutineTop != 0) {
        gGameRoutineTop--;
    } else {
        if (x3_gGameRoutines[0] == 0) {
            return 0;
        }
        x3_gGameRoutines[0] = 0;
    }
    return 1;
}

/* Runs the current routine with its frame, again while it sets the repeat request. Returns 0 when there is none. */
int x3_gameRoutineStackRun(void) {
    if (x3_gGameRoutines[gGameRoutineTop] == 0) {
        return 0;
    }
    do {
        int runningSlotIndex = gGameRoutineTop;

        gGameRoutineRepeatRequest = 0;
        x3_gGameRoutines[runningSlotIndex](&x3_gGameRoutineFrameTable[runningSlotIndex]);
    } while (gGameRoutineRepeatRequest != 0);
    return 1;
}
