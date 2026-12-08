#ifndef INCLUDE_MAIN_YG2PATH_H
#define INCLUDE_MAIN_YG2PATH_H

#include "shared.h"

/* Functions of src/main/yg2path.c that other files call. */

/* Origin of the 2D sprites on screen (read by render_sprite.c). */
extern int x2_renderOriginX;
extern int x2_renderOriginY;

void x2_yg2PathClearProgress(void);
void x2_yg2PathInit(void);
void x2_yg2PathRun(void);
void x2_yg2PathDrawFrame(void);
int x2_yg2PathGetCitizenFlag(u32 index);
/* Finds the line starting with pattern, then copies its quoted text to out; returns the position after the text. */
char *x2_yg2PathReadTaggedText(char *text, const char *pattern, char *out);

#endif /* INCLUDE_MAIN_YG2PATH_H */
