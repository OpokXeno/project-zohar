#ifndef INCLUDE_MAIN_GAME_PAUSE_DISP_H
#define INCLUDE_MAIN_GAME_PAUSE_DISP_H

/* Functions of src/main/game_pause_disp.c that other files call. */

/* Names of the map object resources, loaded in order (defined here with the pause data). */
extern const char *x2_mapObjectResourceNames[];

void x2_pauseStart(void);
void x2_GamePauseDispBG(void);
void x2_pauseDrawScreen(void);
void x2_GamePauseDispEvent(int skip_hidden);
/* PORT: keeps the picture under a movie's pause screen that is about to be drawn, and draws the
 * screen again while it stands when the button symbols shown change. */
void x2_GamePauseDispKeep(void);
void x2_GamePauseDispFollow(int skip_hidden);

#endif /* INCLUDE_MAIN_GAME_PAUSE_DISP_H */
