/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SOUNDCOMMAND_H
#define INCLUDE_MAIN_SOUNDCOMMAND_H

/* Functions of src/main/soundCommand.c (the music command ring of ADX slot 0) used by other TUs. */

void x3_musicQueueUpdate(void);
int x3_musicQueuePlay(int key, int level, int fadeOutStep, int fadeInStep);
int x3_musicQueueFadeStop(int fadeStep);

#endif
