/* The game's two movie players on the video and render services.
 *
 * The picture stream player (xglMovie*) plays "ipum" files: short clips of intra-coded
 * pictures, used by the logo screen, the field movie code, the battle movie code and the
 * monitor units of a map. The program stream player (xglMpeg2*) plays the cut-scene movies
 * with their sound.
 *
 * The original read both kinds from the disc through a stream ring, decoded them with the
 * console's picture decoder and transferred every decoded picture into the flip buffer of
 * the video memory. Here a movie file is opened through the port's movie module
 * (x1_movie.h), which decodes it with the video services and keeps the current picture in a
 * runtime image. The functions keep their return values and the members of the work records
 * that the callers set and read. One call of a play function still means one picture: the
 * callers pace the movie with their own frame loop, and the frame rate a file states plays
 * no part. */
#include "common.h"
#include "shared.h"
#include "main/xgl_1.h"
#include "xgl_1.h"
#include "x1_movie.h"
#include "zohar/zlog.h"

/* The "XTX" signature word of the texture header written by xglMovieMakeXtxHeader and the
 * offset of the pixel data. */
#define XTX_HEADER_IDENTITY 0x5000585458
#define XTX_DATA_OFFSET 0x30

/* The "ipum" signature of the movie source header. */
#define MOVIE_SIGNATURE_IPUM 0x6d757069
/* A strip is one 16-pixel-high row of macroblocks, each macroblock 16x16 RGBA32 pixels. */
#define MOVIE_MACROBLOCK_SHIFT 4
#define MOVIE_MACROBLOCK_QWORD_SHIFT 6
/* The frame count of a replacement movie that does not state one. Such a movie plays until
 * its file ends. */
#define MOVIE_FRAME_COUNT_UNKNOWN 0x7fff

/* The sprite of the program stream picture: the whole 512 by 448 picture, half a pixel up
 * and left so that pixel centres meet texel centres. */
#define MPEG_SPRITE_X0 (0x6ff8 - X1_MOVIE_ORIGIN_X)
#define MPEG_SPRITE_Y0 (0x71f7 - X1_MOVIE_ORIGIN_Y)
#define MPEG_SPRITE_X1 (0x8ff8 - X1_MOVIE_ORIGIN_X)
#define MPEG_SPRITE_Y1 (0x8df7 - X1_MOVIE_ORIGIN_Y)
#define MPEG_SPRITE_TEXEL_U 0x2000
#define MPEG_SPRITE_TEXEL_V 0x1c00
#define MPEG_SPRITE_DEPTH 0xf00000
#define MPEG_SPRITE_COLOR 0x80808080u

/* Sizes of the buffers the original carved out of the movie arena. Only their sum is left,
 * as the return value of xglMpeg2InfoInit2. */
#define MPEG_WORK_SIZE 0xFD768
#define MPEG_VIDEO_BUFFER_SIZE 0xE0000
#define MPEG_PACKET_BUFFER_SIZE 0x15040
#define MPEG_READ_BUFFER_SIZE 0x4000
#define MPEG_FEED_BUFFER_SIZE 0x80000
#define MPEG_SOUND_BUFFER_SIZE 0x20000
#define MPEG_RING_BUFFER_SIZE 0x100000
#define MPEG_ARENA_ALIGN(size) (((size) + 0x3F) & ~0x3F)

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x1.movie");
    return channel;
}

/* Sets the size members of the work record from a picture size and a frame count. */
static void movie_set_size(XglMovieWork *info, int width, int height, int frame_count) {
    info->width = width;
    info->stripQwords = (info->width >> MOVIE_MACROBLOCK_SHIFT) << MOVIE_MACROBLOCK_QWORD_SHIFT;
    info->height = height;
    info->imageQwords = (info->height >> MOVIE_MACROBLOCK_SHIFT) * info->stripQwords;
    info->frameCount = frame_count;
    info->currentFrame = 0;
    info->bufferIndex = 0;
}

/*
 * Prepares a movie for playback: the file at path when path is set, otherwise the stream
 * data already in memory at info->source. Returns 1 when the source is not a movie.
 *
 * The original opened a disc stream with info->source as its ring buffer and compared the
 * signature of the header that arrived there. A path now opens the file through the movie
 * module, and the size and the frame count come from the file. A file that is missing or
 * that the decoder refuses gives the same 1 as a wrong signature did. A replacement movie
 * in another container is accepted, with the frame count its container states.
 *
 * The video services open movies from files only. Stream data in memory is checked and
 * measured as before, but it gets no decoder, see xglMoviePlay.
 */
int x1_xglMovieOpen(XglMovieWork *info, const char *path) {
    XglMovieSourceHeader *source;
    X1MovieInfo movie;
    int frame_count;

    if (path) {
        info->streamOpen = 1;
        if (x1_movie_open(info, path, &movie) != 0) {
            x1_xglMovieClose(info);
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
        x1_xglMovieClose(info);
        return 1;
    }
    movie_set_size(info, source->width, source->height, source->frameCount);
    zlog_write(log_channel(), ZLOG_WARN, "a %dx%d movie in memory was opened, its pictures are not decoded yet",
               info->width, info->height);
    return 0;
}

/*
 * Decodes the next picture. Returns 1 when the last picture is reached, -1 when no picture
 * could be decoded and 0 otherwise.
 *
 * The call that decodes the last picture is the one that returns 1. With loop set the movie
 * then starts over and the next call decodes the first picture again. Without it the
 * current frame stays at the frame count and later calls return 1 without a new picture.
 *
 * The original transferred the picture to the buffer that transMode selected, and the
 * caller drew a sprite textured with that buffer. The picture now goes to the work record's
 * image, which the caller draws with x1_movie_draw. MOVIE_TRANS_MEMORY copies the pixels to
 * the caller's memory as well and exchanges the two image addresses after every picture.
 *
 * The thresholds were set in the picture decoder before every picture. They mark dark
 * pixels as transparent, which the field movie code uses to lay a movie over the scene.
 *
 * The original returned -1 when the disc stream had not delivered the data in time ("frame
 * drop") and the caller showed the picture before once more. A file of the virtual file
 * system is always there, so -1 now only reports a damaged file or a record without a movie.
 */
int x1_xglMoviePlay(XglMovieWork *info) {
    unsigned char *destination;
    int result;

    if (info->streamOpen) {
        if (info->currentFrame >= info->frameCount && info->loop == 0)
            return 1;
        destination = 0;
        if (info->transMode == MOVIE_TRANS_MEMORY)
            destination = info->imageAddress[info->bufferIndex];
        result = x1_movie_next(info, info->threshold0, info->threshold1, destination, 0);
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
    } else {
        /* Stream data in memory: the frame counter runs, no picture is decoded. */
        if (info->currentFrame < 0)
            return -1;
        if (info->transMode == MOVIE_TRANS_MEMORY)
            info->bufferIndex ^= 1;
        info->currentFrame++;
    }
    if (info->currentFrame >= info->frameCount) {
        if (info->loop == 0) {
            info->currentFrame = info->frameCount;
        } else {
            info->currentFrame = 0;
            if (info->streamOpen && x1_movie_rewind(info) != 0)
                return -1;
        }
        return 1;
    }
    return 0;
}

/* Closes the movie if one is open: the decoder stops and the picture's image is destroyed.
 * Returns 0. The original returned -1 when its picture decoder did not answer the reset. */
int x1_xglMovieClose(XglMovieWork *info) {
    x1_movie_close(info);
    return 0;
}

/* Sets the defaults of a movie work record: no current frame, pictures copied to memory, no
 * loop and no transparency thresholds. The caller then sets what differs. */
void x1_xglMovieInfoInit(XglMovieWork *info) {
    info->packetAddress[0] = 0;
    info->packetAddress[1] = 0;
    info->transMode = info->currentFrame = -1;
    info->loop = 0;
    info->threshold1 = 0;
    info->threshold0 = 0;
}

/*
 * Fills an XTX texture header for the movie frame and returns the address just past it.
 *
 * The header describes one 32-bit image of the movie's size whose pixels follow it in
 * memory, which is where a caller points imageAddress for MOVIE_TRANS_MEMORY. The bytes are
 * those of the original, so a caller's check of the signature still holds. A caller that
 * drew with this texture set binds the image of the work record (x1_movie_image) instead.
 */
XglXtxHeader *x1_xglMovieMakeXtxHeader(XglMovieWork *info, XglXtxHeader *header) {
    unsigned int base = info->imageQwords;
    XglXtxEntry *entry = &header->x1_image;

    header->identity = XTX_HEADER_IDENTITY;
    header->imageCount = 0x1000000001;
    entry->imageWidth = 0x40000 + info->width;
    entry->imageHeight = info->height;
    entry->imageReserved = 0;
    entry->imageQwordOffset = base + 2;
    header->dataOffset = XTX_DATA_OFFSET;
    header->zero28 = 0;
    header->zero30 = 0;
    entry = &header->texture;
    entry->imageWidth = 0;
    entry->imageHeight = 0x50000001 + base;
    entry->imageReserved = 0x8000 + base;
    entry->imageQwordOffset = 0x08000000;
    header->zero48 = 0;
    return header + 1;
}

/*
 * The sound of a program stream movie. Not connected yet: the three functions below mark
 * the places where the original talked to the sound driver.
 *
 * At open the original created a stereo stream voice of the sound driver with four chunks
 * of 4 KiB (SsdInitVagStreamStereo) and waited for the driver's answer.
 */
static void movie_audio_open(XglMovieInfo *info) {
    info->audioSampleRate = 0;
}

/*
 * Once per picture. The stream's sound packets (private stream 1, compressed stereo sound
 * of the driver's own format) were collected in a ring of 128 KiB while the stream was
 * split. The first packet carries a header of 0x2C bytes with the sample rate at +0x10,
 * every later one a header of 4 bytes. With the first picture the original started the
 * voice at full volume and at the pitch (rate << 12) / 48000 (SsdPlayVagStream). Then,
 * whenever the ring held more than 4 KiB and the driver reported room
 * (SsdGetVagStreamStatusStereo), it handed the next 4 KiB to the driver
 * (SsdSetVagStreamDataStereo).
 */
static void movie_audio_feed(XglMovieInfo *info) {
    (void)info;
}

/* At close the original stopped the voice and disposed of it (SsdStopVagStream,
 * SsdDisposeVagStream), waiting for the driver's answer each time. */
static void movie_audio_close(XglMovieInfo *info) {
    (void)info;
}

/*
 * Opens the program stream movie at path. Returns -1 if it cannot be opened.
 *
 * The original opened a disc stream, filled half of its ring, created the kit's decoder
 * with callbacks for the picture data, the sound packets, missing data and errors, and
 * created the sound stream. The size of the picture, which the decoder reported after the
 * first sequence header, is known here at once.
 */
int x1_xglMpeg2Open(XglMovieInfo *info, const char *path) {
    X1MovieInfo movie;

    info->isOpen = 0;
    if (x1_movie_open(info, path, &movie) != 0)
        return -1;
    info->isOpen = 1;
    info->errorState = 0;
    info->mpeg.width = movie.width;
    info->mpeg.height = movie.height;
    info->mpeg.frameCount = 0;
    info->mpeg.pictureType = 0;
    movie_audio_open(info);
    return 0;
}

/*
 * Draws the picture as the original did: one sprite over the whole 512 by 448 picture,
 * textured with the movie picture through a linear filter, not blended, with the alpha test
 * "greater than 0" and the depth test "greater" at depth 0xF00000.
 *
 * The original queued the sprite in the model library's direct list (layer 5), which was
 * drawn in the render step of the frame. The sprite now goes into the frame at once, from
 * the calling thread.
 */
static void mpeg2_draw(XglMovieInfo *info) {
    X1MovieSprite sprite;

    memset(&sprite, 0, sizeof(sprite));
    sprite.x0 = MPEG_SPRITE_X0;
    sprite.y0 = MPEG_SPRITE_Y0;
    sprite.x1 = MPEG_SPRITE_X1;
    sprite.y1 = MPEG_SPRITE_Y1;
    sprite.texel_u = MPEG_SPRITE_TEXEL_U;
    sprite.texel_v = MPEG_SPRITE_TEXEL_V;
    sprite.z = MPEG_SPRITE_DEPTH;
    sprite.rgba = MPEG_SPRITE_COLOR;
    sprite.blend = ZR_BLEND_NONE;
    sprite.alpha_greater = 1;
    sprite.depth_greater = 1;
    sprite.linear = 1;
    x1_movie_draw(info, &sprite);
}

/*
 * Decodes the next picture, feeds the sound stream and draws the picture. Returns 1 at the
 * end of the stream and -1 on a decode error. mpeg.frameCount is the number of the picture
 * shown, which the field movie code compares with the times of its captions.
 *
 * The original also returned -1 when the disc stream reported a read error or ran dry at
 * its end, which the field movie code answers with its seek error screen. Neither can
 * happen with a file of the virtual file system.
 */
int x1_xglMpeg2Play(XglMovieInfo *info) {
    int result;
    int index;

    if (!info->isOpen)
        return -1;
    result = x1_movie_next(info, 0, 0, 0, &index);
    if (result == -1)
        return 1;
    if (result != 1) {
        x1_printf("the movie picture could not be decoded\n");
        return -1;
    }
    info->mpeg.frameCount = index;
    movie_audio_feed(info);
    mpeg2_draw(info);
    return 0;
}

/* Tears down the decoder, the sound stream and the picture's image. */
int x1_xglMpeg2Close(XglMovieInfo *info) {
    movie_audio_close(info);
    x1_movie_close(info);
    info->isOpen = 0;
    return 0;
}

/*
 * Resets the work record of a program stream movie.
 *
 * The original laid out the decoder's buffers in arena, each aligned to 64 bytes, with the
 * disc stream ring of ring_size bytes last, and returned the aligned end of that ring. The
 * port's decoder has its own memory, so arena is not touched. The return value is still the
 * end of the region the original would have used, for an arena that is aligned to 64 bytes.
 */
void *x1_xglMpeg2InfoInit2(void *info, void *arena, int ring_size) {
    XglMovieInfo *movie;
    unsigned char *next;

    movie = info;
    movie->errorState = 0;
    movie->audioSampleRate = 0;
    movie->isOpen = 0;
    next = arena;
    next += MPEG_ARENA_ALIGN(MPEG_WORK_SIZE);
    next += MPEG_ARENA_ALIGN(MPEG_VIDEO_BUFFER_SIZE);
    next += MPEG_ARENA_ALIGN(MPEG_PACKET_BUFFER_SIZE);
    next += MPEG_ARENA_ALIGN(MPEG_READ_BUFFER_SIZE);
    next += MPEG_ARENA_ALIGN(MPEG_FEED_BUFFER_SIZE);
    next += MPEG_ARENA_ALIGN(MPEG_SOUND_BUFFER_SIZE);
    next += MPEG_ARENA_ALIGN(ring_size);
    return next;
}

void x1_xglMpeg2InfoInit(void *info, void *arena) {
    x1_xglMpeg2InfoInit2(info, arena, MPEG_RING_BUFFER_SIZE);
}

/* The original initialised the console's picture decoder here, once at boot. */
int x1_xglMovieInit(void) {
    return 0;
}
