#ifndef INCLUDE_MAIN_FADE_CTRL_H
#define INCLUDE_MAIN_FADE_CTRL_H

/* Functions of src/main/fade_ctrl.c that other files call. */

void x2_fadeReset(void);
void x2_fadeClear(void);
void x2_fadeUpdate(void);
void x2_fadeSetColor(float red, float green, float blue);
void x2_fadeStartIn(int frames);
void x2_fadeStartOut(int frames);
void x2_fadeStartColor(int frames, float red, float green, float blue);
void x2_fadeStartColorAlpha(int frames, float red, float green, float blue, float alpha);

#endif /* INCLUDE_MAIN_FADE_CTRL_H */
