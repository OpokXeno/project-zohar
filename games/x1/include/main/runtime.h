#ifndef INCLUDE_MAIN_RUNTIME_H
#define INCLUDE_MAIN_RUNTIME_H

#include "shared.h"
#include "main/jni.h"

/*
 * The jump a script has asked for. Runtime.jumpCF, jumpEvent and evsExit do not jump at once.
 * They store the destination and the entrance, install a reset hook that the script system
 * runs after the thread loop, and block the calling thread. This reports the request:
 * returns 1 when a jump hook is installed and gives its destination (the event or scene id
 * with the event base added for jumpEvent) and entrance (negative for none), else 0.
 */
int x1_RuntimeJumpPending(int *destination, int *entrance);

/* The story flags are the 0x10000 bytes of the save block that start at 0x74: 0x80000 bits. The
   flag functions work on fields of at most 32 bits. */
#define RUNTIME_FLAG_BITS 0x80000
#define RUNTIME_FLAG_MAX_WIDTH 32

/* GameLoopState.flags */
#define RUNTIME_GAME_FLAG_PLAYER_CONTROL_OFF 0x8000 /* set by setPlayerControl(false) */
#define RUNTIME_GAME_FLAG_MINIGAME 0x4000000        /* set while minigameExec runs */
#define RUNTIME_PLAYER_FLAG_CONTROLLABLE 0x20       /* GameLoopState.camera_flags: the camera follows the player (GAME_CAMERA_FLAG_TRACK_PLAYER) */

/* Functions and data used by other translation units. */
extern void x1_Java_xeno_util_Runtime_jump_sub(int destination, int argument);
void x1_Java_xeno_util_Runtime_jumpCF__II(JThread *thread, VMSlot *arguments, VMSlot *result);

#endif /* INCLUDE_MAIN_RUNTIME_H */
