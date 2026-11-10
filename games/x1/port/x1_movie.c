/* Movies of the game on the video and render services, see x1_movie.h. */
#include "x1_movie.h"
#include "x1_files.h"
#include "x1_frame.h"

#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zv.h"

#include <stdlib.h>
#include <string.h>

/* The game plays one movie at a time per player. The monitor units of a map add a few. */
#define MOVIE_SLOTS 16
#define MOVIE_PATH_MAX 256
#define MOVIE_SIGNATURE "ipum"

typedef struct Movie {
    const void *work; /* the key, null for a free slot */
    ZvMovie *decoder;
    ZrImage *image;
    int width, height;    /* size of the image */
    int has_picture;      /* the image holds a decoded picture */
    unsigned char *alpha; /* the picture with the thresholds applied */
    char key[MOVIE_PATH_MAX];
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

static ZvMovie *open_decoder(const char *key, X1MovieInfo *info) {
    ZfsSystem *files = x1_files_system();
    ZfsFile *file;
    ZvMovie *decoder;
    ZvOpenParams params;
    char head[4];
    int64_t pictures = -1;

    if (files == 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "no file system is set, cannot open %s", key);
        return 0;
    }
    file = zfs_open(files, key);
    if (file == 0)
        return 0;
    memset(head, 0, sizeof(head));
    if (zfs_size(file) >= (int64_t)sizeof(head))
        zfs_read(file, 0, head, sizeof(head));
    memset(&params, 0, sizeof(params));
    params.kind = ZV_KIND_AUTO;
    /* The decoder takes the file, also when it refuses it. */
    decoder = zv_open(file, &params);
    if (decoder == 0) {
        zlog_write(log_channel(), ZLOG_WARN, "%s is not a movie this build decodes", key);
        return 0;
    }
    if (info != 0) {
        memset(info, 0, sizeof(*info));
        zv_info(decoder, &info->width, &info->height, 0, 0, &pictures);
        info->pictures = pictures < 0 || pictures > INT32_MAX ? -1 : (int)pictures;
        info->is_stream = memcmp(head, MOVIE_SIGNATURE, sizeof(head)) == 0;
    }
    return decoder;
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
    movie->decoder = open_decoder(movie->key, &local);
    if (movie->decoder == 0)
        return -1;
    movie->work = work;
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

    if (movie == 0 || movie->decoder == 0)
        return Z_ERROR_INVALID_ARGUMENT;
    memset(&picture, 0, sizeof(picture));
    result = zv_next_picture(movie->decoder, &picture);
    if (result != 1)
        return result;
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
    ZvMovie *decoder;

    if (movie == 0)
        return -1;
    /* A fresh decoder on the same file. The image and its picture stay. */
    decoder = open_decoder(movie->key, 0);
    if (decoder == 0)
        return -1;
    zv_close(movie->decoder);
    movie->decoder = decoder;
    return 0;
}

void x1_movie_close(const void *work) {
    Movie *movie = find(work);

    if (movie == 0)
        return;
    zv_close(movie->decoder);
    if (movie->image != 0)
        zr_image_destroy(movie->image);
    free(movie->alpha);
    memset(movie, 0, sizeof(*movie));
}

ZrImage *x1_movie_image(const void *work) {
    Movie *movie = find(work);

    return movie != 0 ? movie->image : 0;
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
    zr_2d_set_state(frame, &state);
    zr_2d_sprite(frame, corners);
}
