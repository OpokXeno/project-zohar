#ifndef INCLUDE_MAIN_WINDOWFRAME_H
#define INCLUDE_MAIN_WINDOWFRAME_H

typedef int s32;

/* Prepares the font texture for upload. Returns 0 when there is no font buffer, or no movie
 * texture while a movie is active; returns 1 otherwise. */
s32 x3_fontTexturePrepare(void);

#endif /* INCLUDE_MAIN_WINDOWFRAME_H */
