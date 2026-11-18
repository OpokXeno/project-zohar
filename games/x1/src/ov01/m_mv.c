/*
 * OV01 original TU 19: 0x00a32e78..0x00a332e0 (8 functions)
 *
 * The movie player of the battle: a picture stream movie (main/xgl_1.c) shown in a frame
 * rectangle over the battle, started by the effect scripts' MOVIE command (main/sc_get.c)
 * and advanced once per frame by MBattleExec.
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_1.h"
#include "main/xgl_dma.h"
#include "x1_movie.h"
#include "x1_run_report.h"
#include "zohar/zr.h"

static int mvFlags_00A43720 = 0;

#define MV_FLAG_INITIALIZED 0x1
#define MV_FLAG_PLAYING 0x2
#define MV_FLAG_SKIP_ENABLED 0x4
#define MV_PLAYING_BIT 1

/*
 * MvPlayOptions.flags: MV_PLAY_FRAME_MOVIE_SIZE sizes the frame to the movie,
 * MV_PLAY_FRAME_FULL uses the full 512x448 frame at the origin.
 */
#define MV_PLAY_FRAME_MOVIE_SIZE 0x1
#define MV_PLAY_FRAME_FULL 0x2
#define MV_FULL_FRAME_WIDTH 0x200
#define MV_FULL_FRAME_HEIGHT 0x1C0
/* The largest decode strip MMvPlay2 accepts, in 16-byte units. */
#define MV_DECODE_BUFFER_LIMIT 0xC00

/* The corner of the frame rectangle in the drawing space of the original, 4 fraction bits:
 * the pixel offset (0x7000, 0x7200) less half a pixel. */
#define MV_FRAME_ORIGIN_X 0x6FF8
#define MV_FRAME_ORIGIN_Y 0x71F7

#define MV_PAD_SKIP_HELD 0x100
#define MV_PAD_SKIP_PRESSED 0x40

typedef struct MvPlayOptions {
    int flags;
    const char *filename;
    int frame_x;
    int frame_y;
    int frame_width;
    int frame_height;
} MvPlayOptions;

/*
 * The play state MMvPlay2 sets up: the options, the movie's name, its work record and the
 * sprite that shows its picture. The original sent that sprite as a list of register
 * writes for the graphics chip, textured with the buffer the decoder wrote into: no blend,
 * texels addressed in whole units, the movie's size stretched over the frame rectangle.
 */
typedef struct MvPlayState {
    MvPlayOptions options;
    char filename[0x80];
    XglMovieWork movie;
    X1MovieSprite sprite;
} MvPlayState;

static MvPlayState mvParams;

void x1_MMvStop(void);
int x1_MMvPlay2(MvPlayOptions *options);

int x1_MMvInit(void) {
    mvFlags_00A43720 = MV_FLAG_INITIALIZED | MV_FLAG_SKIP_ENABLED;
    return 1;
}

/*
 * Advances the movie by one frame while playing. A skip press stops it; otherwise the next
 * picture is decoded and drawn in the frame rectangle, and the movie is closed at its end.
 */
void x1_MMvExec(void) {
    int finished;

    if (mvFlags_00A43720 & MV_FLAG_PLAYING) {
        if ((mvFlags_00A43720 & MV_FLAG_SKIP_ENABLED) && (x1_PadData.half_28 & MV_PAD_SKIP_HELD) &&
            (x1_PadData.half_2a & MV_PAD_SKIP_PRESSED)) {
            x1_MMvStop();
            return;
        }

        finished = x1_xglMoviePlay(&mvParams.movie);
        x1_movie_draw(&mvParams.movie, &mvParams.sprite);

        if (finished) {
            x1_xglMovieClose(&mvParams.movie);
            mvFlags_00A43720 &= ~MV_FLAG_PLAYING;
        }
    }
}

/* Plays a movie in the full 512x448 frame at the origin. */
int x1_MMvPlay(const char *filename) {
    MvPlayOptions options;

    memset(&options, 0, sizeof(options));
    options.flags = MV_PLAY_FRAME_FULL;
    options.filename = filename;
    return x1_MMvPlay2(&options);
}

extern const char x1_mvMMvPlayNowPlayingWaitForTheText[];
extern const char x1_mvMMvPlayFailedToOpenText[];
extern const char x1_mvMMvPlayCouldNotPlayTheMovieText[];
extern const char x1_mvMMvPlayTheSizeOfTheDecodeText[];
extern void x1_MOutputDebugStringWarn(const char *format, ...);

/*
 * Starts a movie: copies the options and filename into the play state, opens the movie,
 * checks its decode strip size and sets the frame rectangle. Returns 1 when playback starts,
 * 0 otherwise.
 *
 * The original gave the decoder a work area and two staging buffers at fixed addresses of
 * the main memory and had it write each picture into a buffer of the video memory. The
 * port's player keeps the picture in the work record's image, which the sprite draws.
 */
int x1_MMvPlay2(MvPlayOptions *options) {
    MvPlayState *st;
    X1MovieSprite *sprite;
    XglMovieWork *mv;
    int h;
    int w;
    int x;
    int y;

    if (mvFlags_00A43720 & MV_FLAG_PLAYING) {
        x1_MOutputDebugStringWarn(x1_mvMMvPlayNowPlayingWaitForTheText);
        return 0;
    }
    /* Set up the play state, then open the movie into it. */
    st = &mvParams;
    memset(st, 0, sizeof(MvPlayState));
    st->options = *options;
    strncpy(st->filename, options->filename, sizeof(st->filename));
    st->filename[sizeof(st->filename) - 1] = '\0';
    mv = &st->movie;
    x1_xglMovieInfoInit(mv);
    if (x1_xglMovieOpen(mv, st->filename) != 0) {
        x1_MOutputDebugStringWarn(x1_mvMMvPlayFailedToOpenText, st->filename);
        x1_run_report_battle_note(X1_BATTLE_NOTE_SCRIPT, 0, X1_BATTLE_SCRIPT_MOVIE, 1, 0);
        return 0;
    }
    if (mv->stripQwords > MV_DECODE_BUFFER_LIMIT) {
        x1_MOutputDebugStringWarn(x1_mvMMvPlayCouldNotPlayTheMovieText);
        x1_MOutputDebugStringWarn(x1_mvMMvPlayTheSizeOfTheDecodeText);
        x1_xglMovieClose(mv);
        return 0;
    }
    /* Size the sprite's texels from the movie, then place the frame rectangle. */
    sprite = &st->sprite;
    h = mv->height;
    w = mv->width;
    sprite->texel_u = w << 4;
    sprite->texel_v = h << 4;
    sprite->rgba = 0x80808080u;
    sprite->blend = ZR_BLEND_NONE;
    /* The picture goes to the work record's image, which the sprite draws. */
    mv->transMode = MOVIE_TRANS_BUFFER_0;
    if (st->options.flags & MV_PLAY_FRAME_MOVIE_SIZE) {
        st->options.frame_width = w;
        st->options.frame_height = h;
    }
    if (st->options.flags & MV_PLAY_FRAME_FULL) {
        st->options.frame_width = MV_FULL_FRAME_WIDTH;
        st->options.frame_height = MV_FULL_FRAME_HEIGHT;
        st->options.frame_x = 0;
        st->options.frame_y = 0;
    }
    x = st->options.frame_x;
    y = st->options.frame_y;
    sprite->x0 = x * 16 + MV_FRAME_ORIGIN_X - X1_MOVIE_ORIGIN_X;
    sprite->y0 = y * 16 + MV_FRAME_ORIGIN_Y - X1_MOVIE_ORIGIN_Y;
    sprite->x1 = (x + st->options.frame_width) * 16 + MV_FRAME_ORIGIN_X - X1_MOVIE_ORIGIN_X;
    sprite->y1 = (y + st->options.frame_height) * 16 + MV_FRAME_ORIGIN_Y - X1_MOVIE_ORIGIN_Y;
    mvFlags_00A43720 |= MV_FLAG_PLAYING;
    x1_run_report_battle_note(X1_BATTLE_NOTE_SCRIPT, 0, X1_BATTLE_SCRIPT_MOVIE, 1, 1);
    return 1;
}

void x1_MMvStop(void) {
    if (mvFlags_00A43720 & MV_FLAG_PLAYING) {
        x1_xglMovieClose(&mvParams.movie);
        mvFlags_00A43720 &= ~MV_FLAG_PLAYING;
    }
}

/* Draws the movie's picture again without advancing it, on a frame that starts no logic frame. */
void x1_MMvDrawAgain(void) {
    if (mvFlags_00A43720 & MV_FLAG_PLAYING) {
        x1_movie_draw(&mvParams.movie, &mvParams.sprite);
    }
}

int x1_MMvIsPlaying(void) {
    return (mvFlags_00A43720 >> MV_PLAYING_BIT) & 1;
}

/*
 * Returns the remaining movie time and stores the current and total times in the
 * non-null outputs. All three are 0 when no movie is playing. The times are counted in
 * pictures: the movie's current picture and its picture count.
 */
int x1_MMvGetTime(int *currentTime, int *totalTime) {
    short movieCurrentTime = 0;
    short movieTotalTime = 0;

    if (mvFlags_00A43720 & MV_FLAG_PLAYING) {
        movieCurrentTime = mvParams.movie.currentFrame;
        movieTotalTime = mvParams.movie.frameCount;
    }

    if (currentTime != 0) {
        *currentTime = movieCurrentTime;
    }
    if (totalTime != 0) {
        *totalTime = movieTotalTime;
    }

    return movieTotalTime - movieCurrentTime;
}

void x1_MMvSkipEnabled(short enable) {
    if (enable != 0) {
        mvFlags_00A43720 |= MV_FLAG_SKIP_ENABLED;
    } else {
        mvFlags_00A43720 &= ~MV_FLAG_SKIP_ENABLED;
    }
}

const char x1_mvMMvPlayNowPlayingWaitForTheText[48] = "MMvPlay: Now playing, wait for the end of movie";

const char x1_mvMMvPlayFailedToOpenText[32] = "MMvPlay: Failed to open '%s'";

const char x1_mvMMvPlayCouldNotPlayTheMovieText[48] = "MMvPlay: Could not play the movie, because";

const char x1_mvMMvPlayTheSizeOfTheDecodeText[64] = "MMvPlay: the size of the decode buffer is not sufficient";
