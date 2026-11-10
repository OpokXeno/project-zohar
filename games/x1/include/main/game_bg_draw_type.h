#ifndef INCLUDE_MAIN_GAME_BG_DRAW_TYPE_H
#define INCLUDE_MAIN_GAME_BG_DRAW_TYPE_H

struct StageBackground;

/* The stage backgrounds (src/main/game_bg_draw_type.c). An entry installs its draw as the
 * field loop's clear callback. */
void x1_GameBgDrawType0(void);
void x1_GameBgDrawType1(void);
void x1_GameBgDrawType1Entry(void);
void x1_GameBgDrawType2(void);
void x1_GameBgDrawType2Entry(int parameter, struct StageBackground *background);

#endif /* INCLUDE_MAIN_GAME_BG_DRAW_TYPE_H */
