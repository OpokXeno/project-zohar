/* header_harvest: hand-maintained (tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MOVIEPLAYER_H
#define INCLUDE_MAIN_MOVIEPLAYER_H

/* The player of a movie (moviePlayer.c). */
typedef struct MoviePlayer MoviePlayer;

/* The movie player record moviePlayerSetupObject fills in: the player, the stamp of the current picture, the origin
 * the picture is placed at, the picture size (the maximum after the setup, then the size of each picture), the
 * frame-held flag, and the extra-sound flag and volume. The original's record held the handle of its movie library
 * and the address of its upload chain in place of the player. */
typedef struct MoviePlayerRecord {
    MoviePlayer *handle;         /* the player */
    int frame_stamp;             /* the index of the last picture taken, -1 until the first: passed to captionPlayIndex */
    short origin_x;              /* where the picture's top left corner goes */
    short origin_y;
    short frame_width;           /* the picture size */
    short frame_height;
    unsigned char frame_held;    /* a picture has been taken */
    unsigned char extra_enabled; /* the save's second sound format was asked for: the volume is left alone */
    unsigned char volume;        /* the level of the movie's sound, 0x7F by default */
    signed char waitFrames;      /* frames the pad is ignored for after a seek or a pause (game_movie.c) */
} MoviePlayerRecord;

int x3_moviePlayerStartFile(MoviePlayerRecord *player, const char *name);
int x3_moviePlayerUpdate(MoviePlayerRecord *player);
int x3_moviePlayerPause(MoviePlayerRecord *player, int value);
int x3_moviePlayerReleaseHandle(MoviePlayerRecord *player);
void x3_moviePlayerSetDimensions(int width, int height);
int x3_movieRenderBufferBaseSize(void);
unsigned char *x3_moviePlayerSetupObject(MoviePlayerRecord *player, unsigned char *movieWorkArea, int extraEnabled);
void x3_moviePlayerSetSize(void);
void x3_moviePlayerInit(void);
void x3_moviePlayerTerminate(void);

#endif
