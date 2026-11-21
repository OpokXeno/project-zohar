/*
 * The picture stream player (xglMovie*): plays "ipum" files, clips of intra-coded pictures, from
 * a disc file or from memory. The monitors of the event scenes (cfePlugIn.c, cfeEvaluate.c) and
 * the movie test of the debug menu use it.
 *
 * The original fed the stream through a ring of two halves to the console's picture decoder
 * with one transfer channel and took the decoded 16-pixel strips out of it with another, then
 * either sent them to the picture memory or copied them to memory. Here the file is opened
 * through the port's movie module (x2_movie.h), which decodes it with the video services and
 * keeps the current picture in a runtime image. The functions keep their return values and the
 * members of the work record that the callers set and read: the size and frame count, the
 * current frame, the two image buffers and the buffer index. One call of xglMoviePlay still
 * means one picture: the callers pace the movie with their own frame loop.
 */
#include "common.h"
#include "shared.h"
#include "main/gr_screen.h"
#include "main/xgl_1.h"
#include "x2_movie.h"
#include "zohar/zlog.h"

/* transMode values: which picture-memory buffer the original uploaded a decoded strip to, or
 * memory only. In the port every picture goes to the record's image (x2_movie_image); with
 * MOVIE_TRANS_MEMORY it is copied to the image buffer of bufferIndex as well. */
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
/* The frame count of a movie file that does not state one: it plays until the file ends. */
#define MOVIE_FRAME_COUNT_UNKNOWN 0x7fff

/* "frame drop\n" and "ipu time out:%d\n" */
const char x2_frameDropMessage[16] = "frame drop\n";
const char x2_ipuTimeoutMessage[24] = "ipu time out:%d\n";

static int log_channel(void) {
    return zlog_channel("x2.movie");
}

/* Sets the size members of the work record from a picture size and a frame count. */
static void movie_set_size(XglMovieWork *info, int width, int height, int frame_count) {
    info->width = width;
    /* macroblocks per strip, 0x40 quadwords each */
    info->stripQwords = (info->width >> MOVIE_MACROBLOCK_SHIFT) << MOVIE_MACROBLOCK_QWORD_SHIFT;
    info->height = height;
    info->imageQwords = (info->height >> MOVIE_MACROBLOCK_SHIFT) * info->stripQwords;
    info->frameCount = frame_count;
    info->currentFrame = 0;
    info->bufferIndex = 0;
}

/*
 * Opens a movie: the file `name` when it is set, else the movie already in memory at
 * info->source (sourceSize bytes). Then takes the size and frame count. Returns 1 when the
 * source is not a movie.
 *
 * The original opened a disc stream with info->source as its ring and checked the "ipum"
 * header that arrived there. A file is now opened through the movie module, which reads it on
 * its own (the ring is not used), and the size and frame count come from the file; a file that
 * is missing or that the decoder refuses gives the same 1 as a wrong signature did. A movie in
 * memory is checked and measured as before and gets a decoder that reads it in place, so it
 * must stay where it is while it plays.
 */
int x2_xglMovieOpen(XglMovieWork *info, const char *name) {
    XglMovieSourceHeader *source;
    X2MovieInfo movie;
    int frame_count;

    if (name != 0) {
        info->streamOpen = 1;
        if (x2_movie_open(info, name, &movie) != 0) {
            x2_xglMovieClose(info);
            return 1;
        }
        frame_count = movie.pictures;
        if (frame_count <= 0 || frame_count > MOVIE_FRAME_COUNT_UNKNOWN)
            frame_count = MOVIE_FRAME_COUNT_UNKNOWN;
        movie_set_size(info, movie.width, movie.height, frame_count);
        return 0;
    }
    info->streamOpen = 0;
    source = info->source;
    if (source == 0 || source->signature != MOVIE_SIGNATURE_IPUM) {
        x2_xglMovieClose(info);
        return 1;
    }
    movie_set_size(info, source->width, source->height, source->frameCount);
    if (x2_movie_open_memory(info, source, info->sourceSize, &movie) != 0)
        zlog_write(log_channel(), ZLOG_WARN, "a %dx%d movie in memory could not be opened, it shows no picture",
                   info->width, info->height);
    return 0;
}

/*
 * Decodes one movie frame and advances the frame. At the end it stops (loop off) or rewinds.
 * Returns -1 when no picture could be decoded, 1 at the end, 0 otherwise.
 *
 * The call that decodes the last picture is the one that returns 1. With loop set the movie
 * then starts over and the next call decodes the first picture again. Without it the current
 * frame stays at the frame count and later calls return 1 without a new picture.
 *
 * The original sent the strips to the picture memory buffer of transMode, or with
 * MOVIE_TRANS_MEMORY copied them into the image buffer of bufferIndex, and exchanged the
 * buffers after each strip (picture memory) or each picture (memory). The picture now goes to
 * the record's image, which a caller draws (x2_movie_image); in memory mode it is also copied to
 * the image buffer, and the buffer index changes after the picture.
 *
 * The thresholds were set in the decoder before every picture: they mark dark pixels as
 * transparent. The original returned -1 when the disc stream had not delivered the data in
 * time ("frame drop") and the caller kept the picture before. A file of the virtual file
 * system is always there, so -1 now only reports a damaged file or a record without a movie.
 */
int x2_xglMoviePlay(XglMovieWork *info) {
    unsigned char *destination;
    int result;

    if (info->loop == 0 && info->currentFrame >= info->frameCount) {
        return 1;
    }
    destination = 0;
    if (info->transMode == MOVIE_TRANS_MEMORY)
        destination = info->imageAddress[info->bufferIndex];
    result = x2_movie_next(info, info->threshold0, info->threshold1, destination, 0);
    if (result < -1)
        return -1;
    if (result == 1) {
        if (info->transMode == MOVIE_TRANS_MEMORY)
            info->bufferIndex ^= 1;
        info->currentFrame++;
    } else {
        /* The file ended before the stated frame count. */
        info->currentFrame = info->frameCount;
    }
    if (info->currentFrame >= info->frameCount) {
        if (info->loop == 0) {
            info->currentFrame = info->frameCount;
        } else {
            x2_xglMovieRewind(info);
        }
        return 1;
    }
    return 0;
}

/*
 * Restarts a movie at its first frame. The original stopped both transfers, seeked a stream
 * back to its first sector, refilled the first ring half and set up the feed as xglMovieOpen
 * did. The movie module starts its decoder over; the picture shown stays until the next one.
 */
int x2_xglMovieRewind(XglMovieWork *info) {
    info->currentFrame = 0;
    if (x2_movie_rewind(info) != 0)
        return -1;
    return 0;
}

/* Closes the movie if one is open: the decoder stops and the picture's image is destroyed.
 * Returns 0. The original returned -1 when its decoder did not answer the reset. */
int x2_xglMovieClose(XglMovieWork *info) {
    x2_movie_close(info);
    return 0;
}

/* Sets the defaults of a movie init record: no packet areas, no current frame, decode to
 * memory, no loop, no thresholds, no work buffer. */
void x2_xglMovieInfoInit(XglMovieWork *info) {
    x2_xglCdStreamParamInit(&info->stream);
    info->packetAddress[0] = 0;
    info->packetAddress[1] = 0;
    /* -1: currentFrame -1, transMode MOVIE_TRANS_MEMORY (0xFF) */
    info->transMode = info->currentFrame = -1;
    info->loop = 0;
    info->threshold1 = 0;
    info->threshold0 = 0;
    info->workBuffer = 0;
}
