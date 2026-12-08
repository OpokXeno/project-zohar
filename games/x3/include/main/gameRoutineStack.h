/* The step stack of the play session (gameRoutineStack.c). */
#ifndef INCLUDE_MAIN_GAMEROUTINESTACK_H
#define INCLUDE_MAIN_GAMEROUTINESTACK_H

/* The work frame of one step: 16 bytes that the step uses for its own state. A pushed step starts with a copy of the
 * frame below it, which is how the debug stage menu hands its choice to gameStartSelectedMap. */
typedef union GameRoutineFrame {
    _Alignas(16) unsigned char bytes[16];
    unsigned long long words[2];
} GameRoutineFrame;

/* A step. The original kept the steps as code addresses in a table of words. In the port they are typed function
 * pointers, and every step takes its frame. */
typedef void (*GameRoutine)(GameRoutineFrame *frame);

void x3_gameRoutineStackReset(void);
void x3_gameRoutineReplace(GameRoutine routine, int repeatRequest);
int x3_gameRoutineStackPush(GameRoutine routine, int repeatRequest);
int x3_gameRoutineStackPop(int repeatRequest);
int x3_gameRoutineStackRun(void);
GameRoutine x3_gameRoutineCurrent(void);

#endif /* INCLUDE_MAIN_GAMEROUTINESTACK_H */
