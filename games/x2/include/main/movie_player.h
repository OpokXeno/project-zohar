#ifndef INCLUDE_MAIN_MOVIE_PLAYER_H
#define INCLUDE_MAIN_MOVIE_PLAYER_H

/* A movie covers the 512x448 picture. */
#define MOVIE_WIDTH 512
#define MOVIE_HEIGHT 448

/* The player of a movie (movie_player.c). */
typedef struct MoviePlayer MoviePlayer;

/* The movie player record game_movie keeps. handle is the player. frame_stamp: the index of the last picture taken,
 * -1 from the start of a file until its first picture. extra_enabled: the save's second sound format was asked for.
 * volume is the level of the movie's sound. */
typedef struct MoviePlayerRecord {
    MoviePlayer *handle;
    int frame_stamp;
    unsigned char frame_held;
    unsigned char extra_enabled;
    unsigned char volume;
} MoviePlayerRecord;

/* Functions of src/main/movie_player.c that other files call. */

void x2_xglMovieInit(void);
void x2_moviePlayerLibraryInit(void);
int x2_moviePlayerStartFile(MoviePlayerRecord *player, const char *name);
int x2_moviePlayerUpdate(MoviePlayerRecord *player);
int x2_moviePlayerPause(MoviePlayerRecord *player, int on);
int x2_moviePlayerDestroy(MoviePlayerRecord *player);
int x2_movieRenderBufferSize(int include_extra);
unsigned char *x2_movieRenderBufferAlloc(MoviePlayerRecord *record, unsigned char *cursor, int extra_enabled);

#endif /* INCLUDE_MAIN_MOVIE_PLAYER_H */
