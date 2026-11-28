/* The pictures of a texture set at run time, see engine/zgs_texture_set.h. */
#include "engine/zgs_texture_set.h"

#include "zohar/zlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The twin's layout, as engine/zgc_texture_twin.h documents it. */
#define TWIN_MAGIC 0x3158545Au /* "ZTX1" */
#define TWIN_VERSION 1u
#define TWIN_HEADER_SIZE 32u
#define TWIN_RECORD_SIZE 48u
#define TWIN_FORMAT_RGBA 3u
#define TWIN_PATH_PREFIX "twin:"
#define TWIN_KEY_SIZE 16

#define SET_SLOTS 32
#define SET_PATH_BYTES 64

typedef struct TextureSetImage {
    int width, height;
    unsigned int base_block, buffer_width, pixel_format, palette_block;
    const unsigned char *rgba;
    ZrImage *image;
    ZrContext *context; /* the context the image belongs to */
} TextureSetImage;

struct ZgsTextureSet {
    const unsigned char *data; /* from zfs_twin_open */
    ZfsSystem *files;          /* where data must be released */
    char path[SET_PATH_BYTES]; /* the game path, for the dump of the images */
    unsigned int count;
    TextureSetImage images[];
};

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("engine.texture");
    return channel;
}

static unsigned int get_u16(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8;
}
static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

ZgsTextureSet *zgs_texture_set_open(ZfsSystem *files, const char *game_path) {
    ZfsFile *file;
    ZgsTextureSet *set;
    char name[160];
    unsigned char key[TWIN_KEY_SIZE];
    const void *data = 0;
    const unsigned char *bytes;
    size_t size = 0;
    unsigned int count, i;
    int result;

    if (!files || !game_path)
        return 0;
    snprintf(name, sizeof(name), TWIN_PATH_PREFIX "%s", game_path);
    file = zfs_open(files, name);
    if (!file) {
        zlog_write(log_channel(), ZLOG_ERROR, "no entry '%s': the render pack is missing or older than the game", name);
        return 0;
    }
    result = zfs_size(file) == TWIN_KEY_SIZE ? zfs_read(file, 0, key, TWIN_KEY_SIZE) : Z_ERROR_FORMAT;
    zfs_close(file);
    if (result == Z_OK)
        result = zfs_twin_open(files, key, &data, &size);
    if (result != Z_OK) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' cannot be read (%d)", game_path, result);
        return 0;
    }
    bytes = data;
    count = size >= TWIN_HEADER_SIZE ? get_u32(bytes + 28) : 0;
    if (size < TWIN_HEADER_SIZE || get_u32(bytes) != TWIN_MAGIC || get_u32(bytes + 4) != TWIN_VERSION ||
        get_u32(bytes + 24) != size || count > (size - TWIN_HEADER_SIZE) / TWIN_RECORD_SIZE) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' is not a texture set twin of version %u", game_path,
                   TWIN_VERSION);
        zfs_twin_release(files, data);
        return 0;
    }
    set = calloc(1, sizeof(*set) + count * sizeof(set->images[0]));
    if (!set) {
        zfs_twin_release(files, data);
        return 0;
    }
    set->data = bytes;
    set->files = files;
    snprintf(set->path, sizeof(set->path), "%s", game_path);
    set->count = count;
    for (i = 0; i < count; i++) {
        const unsigned char *record = bytes + TWIN_HEADER_SIZE + (size_t)i * TWIN_RECORD_SIZE;
        TextureSetImage *image = &set->images[i];
        size_t offset = get_u32(record + 16);
        size_t pixel_bytes;

        image->width = (int)get_u16(record);
        image->height = (int)get_u16(record + 2);
        image->base_block = get_u32(record + 32);
        image->buffer_width = get_u16(record + 36);
        image->pixel_format = get_u16(record + 38);
        image->palette_block = get_u32(record + 44);
        pixel_bytes = (size_t)image->width * (size_t)image->height * 4;
        if (get_u32(record + 4) != TWIN_FORMAT_RGBA || get_u32(record + 20) != 0 || pixel_bytes == 0 || offset > size ||
            size - offset < pixel_bytes) {
            zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' has an image that does not fit its data",
                       game_path);
            zfs_twin_release(files, data);
            free(set);
            return 0;
        }
        image->rgba = bytes + offset;
    }
    return set;
}

int zgs_texture_set_count(const ZgsTextureSet *set) {
    return set ? (int)set->count : 0;
}

ZrImage *zgs_texture_set_image(ZgsTextureSet *set, ZrContext *context, unsigned int base_block,
                               unsigned int buffer_width, unsigned int pixel_format, int match_palette,
                               unsigned int palette_block, int *width, int *height) {
    unsigned int i;

    if (!set || !context)
        return 0;
    for (i = 0; i < set->count; i++) {
        TextureSetImage *image = &set->images[i];
        if (image->base_block != base_block || image->buffer_width != buffer_width ||
            image->pixel_format != pixel_format || (match_palette && image->palette_block != palette_block))
            continue;
        /* An image of a context that was destroyed went with it. */
        if (image->image && image->context != context)
            image->image = 0;
        if (!image->image) {
            image->image = zr_image_create(context, image->width, image->height);
            if (!image->image)
                return 0;
            char window[96];
            ZrTwinImage twin;

            image->context = context;
            snprintf(window, sizeof(window), "base 0x%X width %u format 0x%02X palette 0x%X", image->base_block,
                     image->buffer_width, image->pixel_format, image->palette_block);
            twin.path = set->path;
            twin.index = (int)i;
            twin.window = window;
            zr_image_update_twin(image->image, image->rgba, &twin);
        }
        if (width)
            *width = image->width;
        if (height)
            *height = image->height;
        return image->image;
    }
    return 0;
}

void zgs_texture_set_close(ZgsTextureSet *set, ZrContext *context) {
    unsigned int i;

    if (!set)
        return;
    for (i = 0; i < set->count; i++)
        if (set->images[i].image && context && set->images[i].context == context)
            zr_image_destroy(set->images[i].image);
    zfs_twin_release(set->files, set->data);
    free(set);
}

/* ---- Texture sets read to a buffer of the game ---- */

typedef struct BufferSet {
    const void *buffer;
    ZgsTextureSet *set;
    char path[SET_PATH_BYTES];
} BufferSet;

static BufferSet sets[SET_SLOTS];

static BufferSet *set_slot(const void *buffer) {
    int i;

    for (i = 0; i < SET_SLOTS; i++)
        if (sets[i].set && sets[i].buffer == buffer)
            return &sets[i];
    return 0;
}

int zgs_texture_buffer_load(ZfsSystem *files, ZrContext *context, const void *buffer, const char *game_path) {
    BufferSet *slot;
    ZgsTextureSet *set;
    int i;

    if (!buffer || !game_path)
        return -1;
    slot = set_slot(buffer);
    /* The same file read again to the same buffer keeps its set and its images. */
    if (slot && strcmp(slot->path, game_path) == 0)
        return zgs_texture_set_count(slot->set);
    zgs_texture_buffer_release(context, buffer);
    set = zgs_texture_set_open(files, game_path);
    if (!set)
        return -1;
    for (i = 0; i < SET_SLOTS; i++)
        if (!sets[i].set)
            break;
    if (i == SET_SLOTS) {
        zlog_write(log_channel(), ZLOG_ERROR, "no room for the texture set %s", game_path);
        zgs_texture_set_close(set, context);
        return -1;
    }
    sets[i].buffer = buffer;
    sets[i].set = set;
    snprintf(sets[i].path, sizeof(sets[i].path), "%s", game_path);
    return zgs_texture_set_count(set);
}

ZgsTextureSet *zgs_texture_buffer_set(const void *buffer) {
    BufferSet *slot = set_slot(buffer);
    return slot ? slot->set : 0;
}

const char *zgs_texture_buffer_path(const void *buffer) {
    BufferSet *slot = set_slot(buffer);
    return slot ? slot->path : 0;
}

void zgs_texture_buffer_release(ZrContext *context, const void *buffer) {
    BufferSet *slot = set_slot(buffer);

    if (slot) {
        zgs_texture_set_close(slot->set, context);
        memset(slot, 0, sizeof(*slot));
    }
}

void zgs_texture_buffer_release_range(ZrContext *context, const void *start, size_t size) {
    const unsigned char *low = start;
    int i;

    if (!start)
        return;
    for (i = 0; i < SET_SLOTS; i++) {
        const unsigned char *buffer = sets[i].buffer;

        if (sets[i].set && buffer >= low && (size_t)(buffer - low) < size) {
            zgs_texture_set_close(sets[i].set, context);
            memset(&sets[i], 0, sizeof(sets[i]));
        }
    }
}

int zgs_texture_buffer_count(void) {
    int i, count = 0;

    for (i = 0; i < SET_SLOTS; i++)
        if (sets[i].set)
            count++;
    return count;
}
