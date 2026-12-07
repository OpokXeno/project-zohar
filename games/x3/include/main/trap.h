#ifndef INCLUDE_MAIN_TRAP_H
#define INCLUDE_MAIN_TRAP_H

typedef int s32;

/* Native clearTrap: counts the traps whose update is trapStageStun, flagging each with 0x100000 so it cuts its timer to
 * 30 frames and stuns nobody more. */
s32 x3_trapClearAll(void);

#endif /* INCLUDE_MAIN_TRAP_H */
