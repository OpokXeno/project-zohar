#include "common.h"

typedef int s32;

static s32 gGameRoutineTop;
static s32 gGameRoutineRepeatRequest;
extern s32 x3_gGameRoutines[];

/* Clears the game routine stack: index 0, no repeat request, and all eight routine words. */
void x3_gameRoutineStackReset(void) {
    gGameRoutineTop = 0;
    gGameRoutineRepeatRequest = 0;
    memset(x3_gGameRoutines, 0, 0x20);
}

/* Replaces the current (top) routine and sets the repeat request. */
void x3_gameRoutineReplace(s32 routine, s32 repeatRequest) {
    gGameRoutineRepeatRequest = repeatRequest;
    x3_gGameRoutines[gGameRoutineTop] = routine;
}

typedef unsigned long long u64;

/* Work frame of one routine (16 bytes, used by the routine for its own state; a pushed routine starts with a copy). */
typedef struct GameRoutineFrame {
    u64 registersLow;
    u64 registersHigh;
} GameRoutineFrame;

extern GameRoutineFrame x3_gGameRoutineFrameTable[];

/* Pushes a routine: copies the top frame to the next index and stores the routine there. Returns 0 when the stack
 * is full (index 7), else 1. */
s32 x3_gameRoutineStackPush(s32 routine, s32 repeatRequest) {
    s32 topSlotIndex = gGameRoutineTop;
    s32 pushedSlotIndex;
    s32 *repeatRequestPtr = &gGameRoutineRepeatRequest;

    if (topSlotIndex >= 7) {
        return 0;
    }
    pushedSlotIndex = topSlotIndex + 1;
    x3_gGameRoutineFrameTable[pushedSlotIndex] = x3_gGameRoutineFrameTable[pushedSlotIndex - 1];
    gGameRoutineTop = pushedSlotIndex;
    x3_gGameRoutines[pushedSlotIndex] = routine;
    *repeatRequestPtr = repeatRequest;
    return 1;
}

/* Pops the top routine, or at index 0 clears routine 0 when it is set; sets the repeat request. Returns 0 when there is
 * nothing to pop, else 1. */
s32 x3_gameRoutineStackPop(s32 repeatRequest) {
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
s32 x3_gameRoutineStackRun(void) {
    s32 topSlotIndex = gGameRoutineTop;

    if (x3_gGameRoutines[topSlotIndex] == 0) {
        return 0;
    }
    do {
        s32 runningSlotIndex = gGameRoutineTop;

        gGameRoutineRepeatRequest = 0;
        ((void (*)(GameRoutineFrame *))x3_gGameRoutines[runningSlotIndex])(&x3_gGameRoutineFrameTable[runningSlotIndex]);
    } while (gGameRoutineRepeatRequest != 0);
    return 1;
}

s32 x3_gGameRoutines[8];
GameRoutineFrame x3_gGameRoutineFrameTable[9];
