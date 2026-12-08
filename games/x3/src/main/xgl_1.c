/*
 * The picture stream player (xglMovie*): plays "ipum" files, clips of intra-coded pictures, from
 * memory. No function of the game calls it: the movies of the game play through the player of
 * moviePlayer.c. It is kept whole with the memory-card start-up that shares the file.
 *
 * The original fed the stream from memory through a transfer chain to the console's picture
 * decoder and took the decoded 16-pixel strips out of it with another transfer, then either
 * sent them to the picture memory or copied them to memory. Here the movie is opened through the
 * port's movie module (x3_movie.h), which decodes it with the video services and keeps the
 * current picture in a runtime image. The functions keep their return values and the members of
 * the work record that a caller sets and reads: the size and frame count, the current frame, the
 * two image buffers and the buffer index. One call of xglMoviePlay still means one picture.
 */
#include "common.h"
#include "shared.h"
#include "main/mcSaveImage.h"
#include "main/xgl_1.h"
#include "main/xgl_mc_request.h"
#include "x3_movie.h"
#include "zohar/zlog.h"

extern void x3_xglMcReset(void);

/* Memory-card start-up (not part of the movie player): the card, the request reset
 * (xglMcReset), then the clear of gSaveImage. */
void x3_xglMcInitial(void) {
    x3_xglMcCardInit();
    x3_xglMcReset();
    memset(&x3_gSaveImage, 0, sizeof(x3_gSaveImage));
}

/* transMode values: which picture-memory buffer the original uploaded a decoded strip to, or
 * memory only. In the port every picture goes to the record's image (x3_movie_image). With
 * MOVIE_TRANS_MEMORY it is copied to the image buffer of activeBuffer as well. */
#define MOVIE_TRANS_BUFFER_0 0
#define MOVIE_TRANS_BUFFER_1 1
#define MOVIE_TRANS_BITBLTBUF 2
#define MOVIE_TRANS_MEMORY 0xff
/* A strip is one 16-pixel-high row of macroblocks, each macroblock 16x16 RGBA32 pixels: 0x40
 * quadwords. */
#define MOVIE_MACROBLOCK_SHIFT 4
#define MOVIE_MACROBLOCK_QWORD_SHIFT 6
/* "ipum" */
#define MOVIE_SIGNATURE_IPUM 0x6d757069

static int log_channel(void) {
    return zlog_channel("x3.movie");
}

/*
 * Opens a movie whose source is in memory at movieSourceHeader (movieSourceBytes bytes): checks
 * the "ipum" header and takes the size, frame count and strip sizes. A bad signature resets the
 * player and returns 1.
 *
 * With streamName null the original set up the transfer chain from the bytes after the header.
 * The port opens a decoder that reads the movie in place, so it must stay where it is while it
 * plays. With a name the original set up nothing and only checked the header (this build has no
 * branch that opens a stream by name): the port opens no decoder then, and xglMoviePlay
 * reports -1.
 */
int x3_xglMovieOpen(XglMovieWork *movie, const char *streamName) {
    XglMovieSourceHeader *movieHeader;
    X3MovieInfo info;

    if (streamName == 0) {
        movie->streamOpen = 0;
        movie->bitPosition = 0;
    }
    movieHeader = movie->movieSourceHeader;
    if (movieHeader->signature != MOVIE_SIGNATURE_IPUM) {
        x3_xglMovieIpuReset(movie);
        return 1;
    }
    movie->width = movieHeader->width;
    /* macroblocks per strip, 0x40 quadwords each */
    movie->stripQwords = (movie->width >> MOVIE_MACROBLOCK_SHIFT) << MOVIE_MACROBLOCK_QWORD_SHIFT;
    movie->height = movieHeader->height;
    movie->imageQwords = (movie->height >> MOVIE_MACROBLOCK_SHIFT) * movie->stripQwords;
    movie->frameCount = movieHeader->frameCount;
    movie->currentFrame = 0;
    movie->activeBuffer = 0;
    if (streamName == 0 && x3_movie_open_memory(movie, movieHeader, movie->movieSourceBytes, &info) != 0)
        zlog_write(log_channel(), ZLOG_WARN, "a %dx%d movie in memory could not be opened, it shows no picture",
                   movie->width, movie->height);
    return 0;
}

/* Printed when the picture decoder did not answer in time. */
const char x3_gMovieIpuTimeoutFormat[24] = "ipu time out:%d\n";

/*
 * Decodes one movie frame and advances the frame. At the end it stops (loop off) or rewinds.
 * Returns -1 when no picture could be decoded, 1 at the end, 0 otherwise.
 *
 * The call that decodes the last picture is the one that returns 1. With loop set the movie
 * then starts over and the next call decodes the first picture again. Without it the current
 * frame stays at the frame count and later calls return 1 without a new picture.
 *
 * The original sent the strips to the picture memory buffer of transMode, or with
 * MOVIE_TRANS_MEMORY copied them into the image buffer of activeBuffer, and exchanged the
 * buffers after each strip (picture memory) or each picture (memory). The picture now goes to
 * the record's image, which a caller draws (x3_movie_image). In memory mode it is also copied to
 * the image buffer, and the buffer index changes after the picture.
 *
 * The thresholds were set in the decoder before every picture: they mark dark pixels as
 * transparent. The original returned -1 when the decoder did not answer. -1 now reports a
 * damaged movie or a record without a movie.
 */
int x3_xglMoviePlay(XglMovieWork *movie) {
    unsigned char *destination;
    int result;

    if (movie->loop == 0 && movie->currentFrame >= movie->frameCount) {
        return 1;
    }
    destination = 0;
    if (movie->transMode == MOVIE_TRANS_MEMORY)
        destination = movie->imageAddress[movie->activeBuffer];
    result = x3_movie_next(movie, movie->ipuThresholdLow, movie->ipuThresholdHigh, destination, 0);
    if (result < -1)
        return -1;
    if (result == 1) {
        if (movie->transMode == MOVIE_TRANS_MEMORY)
            movie->activeBuffer ^= 1;
        movie->currentFrame++;
    } else {
        /* The movie ended before the stated frame count. */
        movie->currentFrame = movie->frameCount;
    }
    if (movie->currentFrame >= movie->frameCount) {
        if (movie->loop == 0) {
            movie->currentFrame = movie->frameCount;
        } else {
            x3_xglMovieRewind(movie);
        }
        return 1;
    }
    return 0;
}

/* Path prefix of the movie files; moviePlayer.c points gMoviePathPrefix here. */
const char x3_gMoviePathPrefixText[8] = "mov\\";

/* Rewinds the movie to its first frame. The original stopped both transfers and restarted the
 * chain from the header. The movie module starts its decoder over. The picture shown stays until
 * the next one. Returns 0. */
int x3_xglMovieRewind(XglMovieWork *movie) {
    movie->currentFrame = 0;
    if (movie->streamOpen == 0) {
        movie->bitPosition = 0;
    }
    x3_movie_rewind(movie);
    return 0;
}

/* Resets the player: the original stopped the decoder's input and reset the decoder. The port
 * closes the decoder of the record and destroys its image. Returns 0. The original returned -1
 * when its decoder did not answer the reset. */
int x3_xglMovieIpuReset(XglMovieWork *movie) {
    x3_movie_close(movie);
    return 0;
}

/* Sets the defaults of a movie work record: no packet areas, no current frame, decode to
 * memory, no loop, no thresholds, no decode buffer. */
void x3_xglMovieInfoInit(XglMovieWork *movie) {
    movie->packetAddress[0] = 0;
    movie->packetAddress[1] = 0;
    /* -1: currentFrame -1, transMode MOVIE_TRANS_MEMORY (0xFF) */
    movie->transMode = movie->currentFrame = -1;
    movie->loop = 0;
    movie->ipuThresholdHigh = 0;
    movie->ipuThresholdLow = 0;
    movie->decodeBuffer = 0;
}
