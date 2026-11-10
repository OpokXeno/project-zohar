#ifndef INCLUDE_MAIN_GAME_SNAP_SHOT_H
#define INCLUDE_MAIN_GAME_SNAP_SHOT_H

#include "main/xgl_2.h"

void x1_GameSnapShotCheck(void);

/* Functions and data used by other translation units. */
extern char x1_GameMovieTransparent;
extern char x1_GameMovieAlpha;
extern short x1_GameMovieFrame;
/* Encodes the picture reduced to 128 by 112 as a JPEG into output_buffer, returns its size. */
unsigned int x1_GameSnapShotSaveThumbnail(int quality, void *output_buffer);
int x1_GameSnapShotNumber(int number);
int x1_GameSnapShotSave(int quality, unsigned char *x1_image);
int x1_GameSnapShotSaveFile(int number, const void *data, int size);
void x1_GameSnapShotExecute(int quality, int flags);

#endif /* INCLUDE_MAIN_GAME_SNAP_SHOT_H */
