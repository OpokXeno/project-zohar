/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SOUNDCOMMAND_H
#define INCLUDE_MAIN_SOUNDCOMMAND_H

#include "shared.h"

/* Functions of src/main/soundCommand.c (the music command ring of ADX slot 0) used by other TUs. */

void x3_musicQueueUpdate(void);
int x3_musicQueuePlay(int key, int level, int fadeOutStep, int fadeInStep);
int x3_musicQueueFadeStop(int fadeStep);

/* Queues SOUND_CMD_PAUSE on the music queue. */
s32 x3_musicQueuePause(void);

/* Restarts the volume: zero at once, a resume, then a fade to the playing level (sSoundPlayingLevel) with the requested
   step; a negative step uses SOUND_DEFAULT_FADE_STEP. */
s32 x3_musicQueueResume(s32 requestedMode);

/* Clears the ring indexes, the count, the state flags and the playing key, then stops slot 0 (the ring contents stay).
 */
void x3_musicQueueClear(void);

/* Returns the number of commands waiting in the ring (sSoundRingCount). */
s16 x3_musicQueueCountGet(void);

/* Clears the command ring, the ring indexes, the state flags, the playing key and level and the volume wait, then
 * resets the slots. */
void x3_musicQueueReset(void);

#endif
