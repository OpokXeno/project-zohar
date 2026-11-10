#ifndef INCLUDE_MAIN_GAME_MOVIE_H
#define INCLUDE_MAIN_GAME_MOVIE_H

void x1_GameMovieMain(void);

/* Functions and data used by other translation units. */
void x1_GameMovieStop(void);
int x1_GameMoviePlay(char *name);
void x1_GameMpeg2Play(char *name, int mode);

#endif /* INCLUDE_MAIN_GAME_MOVIE_H */
