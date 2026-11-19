/* Movies of the game on the video and render services, see x1_movie.h. */
#include "x1_movie.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_run_report.h"
#include "x1_sound_hw.h"

#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"
#include "zohar/zv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The game plays one movie at a time per player. The monitor units of a map add one each,
 * and a map has 64 units at most. */
#define MOVIE_SLOTS (64 + 8)
#define MOVIE_PATH_MAX 256
#define MOVIE_SIGNATURE "ipum"

/* A movie has one of two decoders: the picture decoder of a picture stream or of a
 * replacement movie, or the reader of a program stream, which also hands out the sound. */
typedef struct Decoder {
    ZvMovie *pictures;
    ZvPss *stream;
} Decoder;

typedef struct Movie {
    const void *work; /* the key, null for a free slot */
    Decoder decoder;
    int has_sound; /* the program stream has sound for the stream voices */
    int sample_rate;
    ZrImage *image;
    int width, height;    /* size of the image */
    int has_picture;      /* the image holds a decoded picture */
    unsigned char *alpha; /* the picture with the thresholds applied */
    char key[MOVIE_PATH_MAX];
    /* A movie opened from memory: the caller's bytes, read in place. */
    const void *memory;
    int64_t memory_size;
} Movie;

static Movie movies[MOVIE_SLOTS];

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x1.movie");
    return channel;
}

static Movie *find(const void *work) {
    int index;

    if (work == 0)
        return 0;
    for (index = 0; index < MOVIE_SLOTS; index++) {
        if (movies[index].work == work)
            return &movies[index];
    }
    return 0;
}

static void close_decoder(Decoder *decoder) {
    if (decoder->pictures != 0)
        zv_close(decoder->pictures);
    if (decoder->stream != 0)
        zv_pss_close(decoder->stream);
    decoder->pictures = 0;
    decoder->stream = 0;
}

/* Fills info from an open decoder. head is the start of the movie's bytes. */
static void decoder_info(const Decoder *decoder, const char head[4], X1MovieInfo *info) {
    int64_t pictures = -1;

    memset(info, 0, sizeof(*info));
    if (decoder->stream != 0)
        zv_pss_info(decoder->stream, &info->width, &info->height, 0, 0, &pictures);
    else
        zv_info(decoder->pictures, &info->width, &info->height, 0, 0, &pictures);
    info->pictures = pictures < 0 || pictures > INT32_MAX ? -1 : (int)pictures;
    info->is_stream = memcmp(head, MOVIE_SIGNATURE, 4) == 0;
}

/* Opens the movie in memory with the picture decoder. Returns 0 or -1. */
static int open_memory_decoder(const void *data, int64_t size, Decoder *decoder, X1MovieInfo *info) {
    ZvOpenParams params;
    char head[4];

    decoder->pictures = 0;
    decoder->stream = 0;
    memset(head, 0, sizeof(head));
    if (size >= (int64_t)sizeof(head))
        memcpy(head, data, sizeof(head));
    memset(&params, 0, sizeof(params));
    params.kind = ZV_KIND_AUTO;
    decoder->pictures = zv_open_memory(data, size, &params);
    if (decoder->pictures == 0) {
        zlog_write(log_channel(), ZLOG_WARN, "a movie of %lld bytes in memory is not one this build decodes",
                   (long long)size);
        return -1;
    }
    if (info != 0)
        decoder_info(decoder, head, info);
    return 0;
}

/* Opens the file at key with the decoder of its kind. Returns 0 or -1. */
static int open_decoder(const char *key, Decoder *decoder, X1MovieInfo *info) {
    ZfsSystem *files = x1_files_system();
    ZfsFile *file;
    ZvOpenParams params;
    char head[4];

    decoder->pictures = 0;
    decoder->stream = 0;
    if (files == 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "no file system is set, cannot open %s", key);
        return -1;
    }
    file = zfs_open(files, key);
    if (file == 0)
        return -1;
    memset(head, 0, sizeof(head));
    if (zfs_size(file) >= (int64_t)sizeof(head))
        zfs_read(file, 0, head, sizeof(head));
    memset(&params, 0, sizeof(params));
    /* Either decoder takes the file, also when it refuses it. */
    if (zv_pss_probe(file)) {
        params.kind = ZV_KIND_PSS;
        decoder->stream = zv_pss_open(file, &params);
    } else {
        params.kind = ZV_KIND_AUTO;
        decoder->pictures = zv_open(file, &params);
    }
    if (decoder->pictures == 0 && decoder->stream == 0) {
        zlog_write(log_channel(), ZLOG_WARN, "%s is not a movie this build decodes", key);
        return -1;
    }
    if (info != 0)
        decoder_info(decoder, head, info);
    return 0;
}

/* ---- The program stream movie opened last: its counters and the frame clock ---- */

static struct {
    const void *work; /* null once the movie is closed */
    X1MovieStreamStats stats;
} stream_state;

static struct {
    const void *work; /* the movie the clock follows, or null */
    ZrtClockMode previous;
    uint64_t rendered;   /* the voice bank's frame count seen last */
    uint64_t changed_at; /* host time when that count changed */
    uint64_t first;      /* the frame count when the clock was taken */
    uint64_t last;       /* the value returned last */
} sound_clock;

/* The time source of the frame clock: nanoseconds of sound mixed since the clock was taken,
 * carried on with the host's timer since the mixer's last block. It never runs backward:
 * when the sound device falls behind, the value waits for it. */
static uint64_t sound_clock_ns(void *user) {
    ZaBank *bank = x1_sound_hw_bank();
    uint64_t now = zp_time_ns();
    uint64_t rendered = bank != 0 ? za_bank_frames_rendered(bank) : sound_clock.rendered;
    uint64_t value;

    (void)user;
    if (rendered != sound_clock.rendered) {
        sound_clock.rendered = rendered;
        sound_clock.changed_at = now;
    }
    value = (rendered - sound_clock.first) * 1000000000ull / ZA_OUTPUT_RATE + (now - sound_clock.changed_at);
    if (value < sound_clock.last)
        value = sound_clock.last;
    sound_clock.last = value;
    return value;
}

void x1_movie_clock_follow_sound(const void *work, int follow) {
    ZaBank *bank = x1_sound_hw_bank();

    if (follow) {
        if (sound_clock.work != 0 || work == 0 || bank == 0 || zrt_clock_mode() == ZRT_CLOCK_STEP)
            return;
        sound_clock.work = work;
        sound_clock.previous = zrt_clock_mode();
        sound_clock.first = sound_clock.rendered = za_bank_frames_rendered(bank);
        sound_clock.changed_at = zp_time_ns();
        sound_clock.last = 0;
        zrt_clock_set_audio_source(sound_clock_ns, 0);
        zrt_clock_set_mode(ZRT_CLOCK_AUDIO);
        return;
    }
    if (sound_clock.work == 0 || (work != 0 && work != sound_clock.work))
        return;
    sound_clock.work = 0;
    /* The mode is given back unless somebody else changed it in the meantime. */
    if (zrt_clock_mode() == ZRT_CLOCK_AUDIO)
        zrt_clock_set_mode(sound_clock.previous);
    zrt_clock_set_audio_source(0, 0);
}

int x1_movie_clock_follows_sound(void) {
    return sound_clock.work != 0;
}

void x1_movie_stream_stats(X1MovieStreamStats *out) {
    *out = stream_state.stats;
    out->open = stream_state.work != 0;
}

/* Makes the image fit a picture of the given size. */
static int fit_image(Movie *movie, int width, int height) {
    if (movie->image != 0 && movie->width == width && movie->height == height)
        return 0;
    if (movie->image != 0)
        zr_image_destroy(movie->image);
    free(movie->alpha);
    movie->alpha = 0;
    movie->image = 0;
    movie->has_picture = 0;
    movie->width = width;
    movie->height = height;
    if (width <= 0 || height <= 0)
        return -1;
    movie->image = zr_image_create(x1_frame_session()->render, width, height);
    return movie->image != 0 ? 0 : -1;
}

int x1_movie_open(const void *work, const char *path, X1MovieInfo *info) {
    Movie *movie;
    X1MovieInfo local;
    size_t length;
    size_t index;
    int slot;

    if (work == 0 || path == 0)
        return -1;
    x1_movie_close(work);
    length = strlen(path);
    if (length >= MOVIE_PATH_MAX) {
        zlog_write(log_channel(), ZLOG_WARN, "movie name of %u bytes is too long", (unsigned int)length);
        return -1;
    }
    movie = 0;
    for (slot = 0; slot < MOVIE_SLOTS; slot++) {
        if (movies[slot].work == 0) {
            movie = &movies[slot];
            break;
        }
    }
    if (movie == 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "too many open movies, cannot open %s", path);
        return -1;
    }
    memset(movie, 0, sizeof(*movie));
    /* The name rules of the game's file layer (xglCdOpenFile). */
    if (path[0] == '\\') {
        memcpy(movie->key, path + 1, length);
    } else {
        memcpy(movie->key, path, length + 1);
        for (index = 0; index < length; index++) {
            if (movie->key[index] == '/')
                movie->key[index] = '\\';
        }
    }
    if (open_decoder(movie->key, &movie->decoder, &local) != 0) {
        x1_run_report_movie(movie->key, X1_RUN_MOVIE_FAILED);
        return -1;
    }
    movie->work = work;
    x1_run_report_movie(movie->key, X1_RUN_MOVIE_OPENED);
    if (movie->decoder.stream != 0) {
        ZvPssAudioInfo sound;

        memset(&stream_state, 0, sizeof(stream_state));
        stream_state.work = work;
        /* The player relies on what every movie of the game has: stereo sound in the
         * driver's format with blocks of 1024 bytes. Anything else plays without sound. */
        if (zv_pss_audio_info(movie->decoder.stream, &sound) == Z_OK) {
            if (sound.format == ZV_PSS_AUDIO_FORMAT_ADPCM && sound.channels == 2 &&
                sound.interleave == X1_MOVIE_SOUND_INTERLEAVE && sound.sample_rate > 0) {
                movie->has_sound = 1;
                movie->sample_rate = (int)sound.sample_rate;
                stream_state.stats.sample_rate = movie->sample_rate;
            } else {
                zlog_write(log_channel(), ZLOG_WARN,
                           "%s: sound of format 0x%x with %u channels and interleave %u is not played", movie->key,
                           sound.format, sound.channels, sound.interleave);
            }
        }
    }
    /* A file that does not state its size gets its image with the first picture. */
    if (local.width > 0 && local.height > 0 && fit_image(movie, local.width, local.height) != 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "no image for %s", movie->key);
        x1_movie_close(work);
        return -1;
    }
    if (info != 0)
        *info = local;
    return 0;
}

/* Takes a free slot of the table for work, or returns null. */
static Movie *take_slot(const void *work) {
    int slot;

    for (slot = 0; slot < MOVIE_SLOTS; slot++) {
        if (movies[slot].work == 0) {
            memset(&movies[slot], 0, sizeof(movies[slot]));
            return &movies[slot];
        }
    }
    (void)work;
    return 0;
}

int x1_movie_open_memory(const void *work, const void *data, int64_t size, X1MovieInfo *info) {
    Movie *movie;
    X1MovieInfo local;

    if (work == 0 || data == 0 || size <= 0)
        return -1;
    x1_movie_close(work);
    movie = take_slot(work);
    if (movie == 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "too many open movies, cannot open a movie in memory");
        return -1;
    }
    if (open_memory_decoder(data, size, &movie->decoder, &local) != 0)
        return -1;
    movie->work = work;
    movie->memory = data;
    movie->memory_size = size;
    snprintf(movie->key, sizeof(movie->key), "(%lld bytes in memory)", (long long)size);
    if (local.width > 0 && local.height > 0 && fit_image(movie, local.width, local.height) != 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "no image for a movie in memory");
        x1_movie_close(work);
        return -1;
    }
    if (info != 0)
        *info = local;
    return 0;
}

void x1_movie_release_memory(const void *block, size_t size) {
    const unsigned char *start = block;
    int index;

    if (block == 0 || size == 0)
        return;
    for (index = 0; index < MOVIE_SLOTS; index++) {
        Movie *movie = &movies[index];
        const unsigned char *key = movie->work;
        const unsigned char *data = movie->memory;

        if (key == 0)
            continue;
        if ((key >= start && key < start + size) || (data != 0 && data >= start && data < start + size))
            x1_movie_close(movie->work);
    }
}

void x1_movie_release_all_memory(void) {
    int index;

    for (index = 0; index < MOVIE_SLOTS; index++) {
        if (movies[index].work != 0 && movies[index].memory != 0)
            x1_movie_close(movies[index].work);
    }
}

/* The alpha rule of the original's decoder, which marked dark pixels as transparent. */
static const unsigned char *apply_thresholds(Movie *movie, const unsigned char *rgba, int threshold0, int threshold1) {
    size_t count = (size_t)movie->width * (size_t)movie->height;
    size_t index;
    unsigned char *out;

    if (movie->alpha == 0)
        movie->alpha = malloc(count * 4);
    if (movie->alpha == 0)
        return rgba;
    out = movie->alpha;
    memcpy(out, rgba, count * 4);
    for (index = 0; index < count; index++, out += 4) {
        if (out[0] < threshold0 && out[1] < threshold0 && out[2] < threshold0)
            out[0] = out[1] = out[2] = out[3] = 0;
        else if (out[0] < threshold1 && out[1] < threshold1 && out[2] < threshold1)
            out[3] = 0x40;
    }
    return movie->alpha;
}

int x1_movie_next(const void *work, int threshold0, int threshold1, void *copy, int *index) {
    Movie *movie = find(work);
    ZvPicture picture;
    const unsigned char *pixels;
    int result;

    if (movie == 0 || (movie->decoder.pictures == 0 && movie->decoder.stream == 0))
        return Z_ERROR_INVALID_ARGUMENT;
    memset(&picture, 0, sizeof(picture));
    if (movie->decoder.stream != 0)
        result = zv_pss_next_picture(movie->decoder.stream, &picture);
    else
        result = zv_next_picture(movie->decoder.pictures, &picture);
    if (result != 1)
        return result;
    if (movie->decoder.stream != 0 && stream_state.work == work)
        stream_state.stats.pictures++;
    if (fit_image(movie, picture.width, picture.height) != 0)
        return Z_ERROR_INVALID_ARGUMENT;
    pixels = picture.rgba;
    if (threshold0 > 0 || threshold1 > 0)
        pixels = apply_thresholds(movie, pixels, threshold0, threshold1);
    zr_image_update(movie->image, pixels);
    movie->has_picture = 1;
    if (copy != 0)
        memcpy(copy, pixels, (size_t)picture.width * (size_t)picture.height * 4);
    if (index != 0)
        *index = (int)picture.index;
    return 1;
}

int x1_movie_rewind(const void *work) {
    Movie *movie = find(work);
    Decoder decoder;

    if (movie == 0)
        return -1;
    /* A fresh decoder on the same file or bytes. The image and its picture stay. */
    if (movie->memory != 0) {
        if (open_memory_decoder(movie->memory, movie->memory_size, &decoder, 0) != 0)
            return -1;
    } else if (open_decoder(movie->key, &decoder, 0) != 0) {
        return -1;
    }
    close_decoder(&movie->decoder);
    movie->decoder = decoder;
    return 0;
}

void x1_movie_close(const void *work) {
    Movie *movie = find(work);

    if (movie == 0)
        return;
    x1_run_report_movie(movie->key, X1_RUN_MOVIE_CLOSED);
    x1_movie_clock_follow_sound(work, 0);
    if (stream_state.work == work)
        stream_state.work = 0;
    close_decoder(&movie->decoder);
    if (movie->image != 0)
        zr_image_destroy(movie->image);
    free(movie->alpha);
    memset(movie, 0, sizeof(*movie));
}

int x1_movie_sound_info(const void *work, X1MovieSound *out) {
    Movie *movie = find(work);

    if (movie == 0 || !movie->has_sound)
        return -1;
    if (out != 0) {
        out->sample_rate = movie->sample_rate;
        out->channels = 2;
    }
    return 0;
}

int x1_movie_sound_read(const void *work, void *out, int bytes) {
    Movie *movie = find(work);
    int count;

    if (movie == 0 || !movie->has_sound || out == 0 || bytes < 0)
        return Z_ERROR_INVALID_ARGUMENT;
    count = zv_pss_read_audio(movie->decoder.stream, out, bytes, 0);
    if (stream_state.work == work) {
        if (count > 0)
            stream_state.stats.sound_read += count;
        if (count >= 0 && count < bytes)
            stream_state.stats.sound_ended = 1;
    }
    return count;
}

void x1_movie_sound_queued(const void *work, int bytes) {
    if (work != 0 && stream_state.work == work)
        stream_state.stats.sound_queued += bytes;
}

ZrImage *x1_movie_image(const void *work) {
    Movie *movie = find(work);

    return movie != 0 ? movie->image : 0;
}

int x1_movie_stream_open(void) {
    return stream_state.work != 0;
}

int x1_movie_open_count(void) {
    int index;
    int count = 0;

    for (index = 0; index < MOVIE_SLOTS; index++) {
        if (movies[index].work != 0)
            count++;
    }
    return count;
}

void x1_movie_draw(const void *work, const X1MovieSprite *sprite) {
    Movie *movie = find(work);
    ZrFrame *frame;
    ZrState state;
    Zr2dVertex corners[2];
    float texels_u = (float)sprite->texel_u / 16.0f;
    float texels_v = (float)sprite->texel_v / 16.0f;
    float share_u = 1.0f;
    float share_v = 1.0f;

    if (movie == 0 || movie->image == 0 || !movie->has_picture || texels_u <= 0.0f || texels_v <= 0.0f)
        return;
    /* The part of the sprite that the picture covers. */
    if (texels_u > (float)movie->width) {
        share_u = (float)movie->width / texels_u;
        texels_u = (float)movie->width;
    }
    if (texels_v > (float)movie->height) {
        share_v = (float)movie->height / texels_v;
        texels_v = (float)movie->height;
    }
    memset(corners, 0, sizeof(corners));
    corners[0].x = sprite->x0;
    corners[0].y = sprite->y0;
    corners[1].x = sprite->x0 + (int)((float)(sprite->x1 - sprite->x0) * share_u);
    corners[1].y = sprite->y0 + (int)((float)(sprite->y1 - sprite->y0) * share_v);
    corners[1].s = texels_u / (float)movie->width;
    corners[1].t = texels_v / (float)movie->height;
    corners[0].q = corners[1].q = 1.0f;
    corners[0].z = corners[1].z = sprite->z;
    corners[0].rgba = corners[1].rgba = sprite->rgba;
    corners[0].fog = corners[1].fog = 255;

    zr_state_default(&state);
    state.blend = sprite->blend;
    state.fixed_alpha = sprite->fixed_alpha;
    state.depth_test = sprite->depth_greater ? ZR_DEPTH_GREATER : ZR_DEPTH_ALWAYS;
    state.depth_write = 0;
    if (sprite->alpha_greater) {
        state.alpha_test = ZR_ATEST_GREATER;
        state.alpha_ref = 0;
        state.alpha_fail = ZR_AFAIL_KEEP;
    }
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.filter_linear = sprite->linear;
    /* The original wrapped at the edge of the 512 pixel buffer. The image ends with the
     * picture, so the edge texels are held instead. */
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = movie->image;
    frame = x1_frame_current();
    if (x1_frame_picture_extend() != 0 && sprite->blend == ZR_BLEND_NONE && !sprite->alpha_greater &&
        sprite->x0 <= 0 && sprite->y0 <= 0 && sprite->x1 >= ZR_GAME_WIDTH * 16 && sprite->y1 >= ZR_GAME_HEIGHT * 16) {
        /* A movie that replaces the whole original picture keeps its shape in the middle of a
         * wider one, and the sides beside it are black. */
        const int extend = x1_frame_picture_extend();
        ZrState plain;
        Zr2dVertex side[2];
        int i;

        zr_state_default(&plain);
        plain.depth_test = state.depth_test;
        plain.depth_write = 0;
        zr_2d_set_state(frame, &plain);
        for (i = 0; i < 2; i++) {
            memset(side, 0, sizeof(side));
            side[0].x = (i == 0 ? -extend : ZR_GAME_WIDTH) * 16;
            side[1].x = (i == 0 ? 0 : ZR_GAME_WIDTH + extend) * 16;
            side[1].y = ZR_GAME_HEIGHT * 16;
            side[0].z = side[1].z = sprite->z;
            side[0].rgba = side[1].rgba = 0x80000000u;
            side[0].q = side[1].q = 1.0f;
            side[0].fog = side[1].fog = 255;
            zr_2d_sprite(frame, side);
        }
    }
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
}
