#ifndef INCLUDE_MAIN_GAME_SNAP_SHOT_H
#define INCLUDE_MAIN_GAME_SNAP_SHOT_H

#include "main/xgl_2.h"

void x1_GameSnapShotCheck(void);

/* Functions and data used by other translation units. */
extern char x1_GameMovieTransparent;
extern char x1_GameMovieAlpha;
extern short x1_GameMovieFrame;
unsigned int x1_GameSnapShotSaveThumbnail(int quality, unsigned int output_buffer);
int x1_GameSnapShotNumber(int number);
int x1_GameSnapShotSaveFile(int number, const void *data, int size);

#endif /* INCLUDE_MAIN_GAME_SNAP_SHOT_H */
