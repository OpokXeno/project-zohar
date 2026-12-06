/* Pictures of the battle interface and of the print module, see x1_battle_ui.h. */
#include "x1_battle_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "x1_buttons.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

/* The twin's layout, as games/x1/convert/x1_texture_twin.h documents it. */
#define TWIN_MAGIC 0x3158545Au /* "ZTX1" */
#define TWIN_VERSION 1u
#define TWIN_HEADER_SIZE 32u
#define TWIN_RECORD_SIZE 48u
#define TWIN_FORMAT_RGBA 3u
#define TWIN_PATH_PREFIX "twin:"
#define TWIN_KEY_SIZE 16

/* Twins open at the same time: the window texture, the second menu texture and the three
 * status sheets of the battle, with room for others. */
#define SET_SLOTS 8
#define SET_PATH_BYTES 64
/* Windows reported missing, so that each is logged once. */
#define MISSING_SLOTS 32

typedef struct UiImage {
    int width, height;
    unsigned int base_block, buffer_width, pixel_format, palette_block;
    int left, top; /* the image's place in the window */
    const unsigned char *rgba;
    ZrImage *image;
    ZrContext *context;
    /* The picture with the Xbox buttons (x1_battle_ui_buttons): made at its first use, in the
     * context buttons_context. buttons_none is set when the picture holds no button to paint. */
    ZrImage *buttons;
    ZrContext *buttons_context;
    int buttons_none;
} UiImage;

typedef struct UiSet {
    char path[SET_PATH_BYTES];
    const unsigned char *data;
    ZfsSystem *files;
    unsigned int count;
    UiImage *images;
} UiSet;

typedef struct Missing {
    char path[SET_PATH_BYTES];
    unsigned int base_block, buffer_width, pixel_format, palette_block;
} Missing;

static UiSet sets[SET_SLOTS];
static Missing missing[MISSING_SLOTS];
static int missing_count;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.battle_ui");
    return channel;
}

static unsigned int get_u16(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8;
}
static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

static void set_close(UiSet *set) {
    const ZGameRunArgs *session = x1_frame_session();
    unsigned int i;

    for (i = 0; i < set->count; i++) {
        if (set->images[i].image && session && set->images[i].context == session->render)
            zr_image_destroy(set->images[i].image);
        if (set->images[i].buttons && session && set->images[i].buttons_context == session->render)
            zr_image_destroy(set->images[i].buttons);
    }
    if (set->data)
        zfs_twin_release(set->files, set->data);
    free(set->images);
    memset(set, 0, sizeof(*set));
}

static int set_open(UiSet *set, const char *game_path) {
    ZfsSystem *files = x1_files_system();
    ZfsFile *file;
    char name[SET_PATH_BYTES + 8];
    unsigned char key[TWIN_KEY_SIZE];
    const void *data = 0;
    const unsigned char *bytes;
    size_t size = 0;
    unsigned int count, i;
    int result;

    if (!files)
        return -1;
    snprintf(name, sizeof(name), TWIN_PATH_PREFIX "%s", game_path);
    file = zfs_open(files, name);
    if (!file)
        return -1;
    result = zfs_size(file) == TWIN_KEY_SIZE ? zfs_read(file, 0, key, TWIN_KEY_SIZE) : Z_ERROR_FORMAT;
    zfs_close(file);
    if (result == Z_OK)
        result = zfs_twin_open(files, key, &data, &size);
    if (result != Z_OK)
        return -1;
    bytes = data;
    count = size >= TWIN_HEADER_SIZE ? get_u32(bytes + 28) : 0;
    if (size < TWIN_HEADER_SIZE || get_u32(bytes) != TWIN_MAGIC || get_u32(bytes + 4) != TWIN_VERSION ||
        get_u32(bytes + 24) != size || count > (size - TWIN_HEADER_SIZE) / TWIN_RECORD_SIZE) {
        zfs_twin_release(files, data);
        return -1;
    }
    set->images = calloc(count ? count : 1, sizeof(set->images[0]));
    if (!set->images) {
        zfs_twin_release(files, data);
        return -1;
    }
    for (i = 0; i < count; i++) {
        const unsigned char *record = bytes + TWIN_HEADER_SIZE + (size_t)i * TWIN_RECORD_SIZE;
        UiImage *image = &set->images[i];
        size_t offset = get_u32(record + 16);
        size_t pixel_bytes;

        image->width = (int)get_u16(record);
        image->height = (int)get_u16(record + 2);
        image->base_block = get_u32(record + 32);
        image->buffer_width = get_u16(record + 36);
        image->pixel_format = get_u16(record + 38);
        image->palette_block = get_u32(record + 44);
        image->left = (int)get_u16(record + 40);
        image->top = (int)get_u16(record + 42);
        pixel_bytes = (size_t)image->width * (size_t)image->height * 4;
        if (get_u32(record + 4) != TWIN_FORMAT_RGBA || pixel_bytes == 0 || offset > size ||
            size - offset < pixel_bytes) {
            free(set->images);
            set->images = 0;
            zfs_twin_release(files, data);
            return -1;
        }
        image->rgba = bytes + offset;
    }
    snprintf(set->path, sizeof(set->path), "%s", game_path);
    set->data = bytes;
    set->files = files;
    set->count = count;
    return 0;
}

static UiSet *set_find(const char *game_path) {
    int i, free_slot = -1;

    for (i = 0; i < SET_SLOTS; i++) {
        if (sets[i].data && strcmp(sets[i].path, game_path) == 0)
            return &sets[i];
        if (!sets[i].data && free_slot < 0)
            free_slot = i;
    }
    if (free_slot < 0) {
        /* The oldest goes: the sets of a battle are few, a full table means a new scene. */
        set_close(&sets[0]);
        free_slot = 0;
    }
    if (set_open(&sets[free_slot], game_path) != 0) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' cannot be read", game_path);
        return 0;
    }
    return &sets[free_slot];
}

static void note_missing(const char *path, unsigned int base_block, unsigned int buffer_width,
                         unsigned int pixel_format, unsigned int palette_block) {
    int i;

    for (i = 0; i < missing_count; i++)
        if (missing[i].base_block == base_block && missing[i].buffer_width == buffer_width &&
            missing[i].pixel_format == pixel_format && missing[i].palette_block == palette_block &&
            strcmp(missing[i].path, path) == 0)
            return;
    if (missing_count < MISSING_SLOTS) {
        Missing *entry = &missing[missing_count++];
        snprintf(entry->path, sizeof(entry->path), "%s", path);
        entry->base_block = base_block;
        entry->buffer_width = buffer_width;
        entry->pixel_format = pixel_format;
        entry->palette_block = palette_block;
    }
    zlog_write(log_channel(), ZLOG_WARN,
               "not drawn: the twin of '%s' has no window at block 0x%X, buffer width %u, format 0x%02X, "
               "palette block 0x%X",
               path, base_block, buffer_width, pixel_format, palette_block);
}

/* The twin's name of image i of set, for zr_image_update_twin. */
static void twin_of(const UiSet *set, unsigned int i, char *window, size_t size, ZrTwinImage *twin) {
    const UiImage *image = &set->images[i];

    snprintf(window, size, "base 0x%X width %u format 0x%02X palette 0x%X", image->base_block, image->buffer_width,
             image->pixel_format, image->palette_block);
    twin->path = set->path;
    twin->index = (int)i;
    twin->window = window;
}

ZrImage *x1_battle_ui_texture(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                              unsigned int pixel_format, unsigned int palette_block, int *width, int *height) {
    return x1_battle_ui_texture_at(buffer, base_block, buffer_width, pixel_format, palette_block, 0, 0, width, height);
}

ZrImage *x1_battle_ui_texture_at(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                 int *width, int *height) {
    return x1_battle_ui_texture_of_path(buffer ? x1_picture_set_path(buffer) : 0, base_block, buffer_width,
                                        pixel_format, palette_block, left, top, width, height);
}

ZrImage *x1_battle_ui_texture_of_path(const char *path, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                      int *width, int *height) {
    const ZGameRunArgs *session = x1_frame_session();
    UiSet *set;
    unsigned int i;

    if (!path || !session || !session->render)
        return 0;
    set = set_find(path);
    if (!set)
        return 0;
    for (i = 0; i < set->count; i++) {
        UiImage *image = &set->images[i];
        if (image->base_block != base_block || image->buffer_width != buffer_width ||
            image->pixel_format != pixel_format || image->palette_block != palette_block)
            continue;
        if (image->image && image->context != session->render)
            image->image = 0;
        if (!image->image) {
            image->image = zr_image_create(session->render, image->width, image->height);
            if (!image->image)
                return 0;
            char window[96];
            ZrTwinImage twin;

            image->context = session->render;
            twin_of(set, i, window, sizeof(window), &twin);
            zr_image_update_twin(image->image, image->rgba, &twin);
        }
        if (left)
            *left = image->left;
        if (top)
            *top = image->top;
        if (width)
            *width = image->width;
        if (height)
            *height = image->height;
        return image->image;
    }
    note_missing(path, base_block, buffer_width, pixel_format, palette_block);
    return 0;
}

ZrImage *x1_battle_ui_buttons(ZrImage *drawn, int u0, int v0, int u1, int v1) {
    const ZGameRunArgs *session = x1_frame_session();
    int s;

    if (!drawn || !session || !session->render || !x1_buttons_xbox())
        return drawn;
    for (s = 0; s < SET_SLOTS; s++) {
        UiSet *set = &sets[s];
        unsigned int i;

        for (i = 0; set->data && i < set->count; i++) {
            UiImage *image = &set->images[i];
            unsigned char *rgba;
            size_t bytes;
            char window[96];
            ZrTwinImage twin;

            if (image->image != drawn)
                continue;
            if (image->buttons_none ||
                !x1_buttons_picture_part(set->path, image->base_block, image->palette_block, u0, v0, u1, v1))
                return drawn;
            if (image->buttons && image->buttons_context != session->render)
                image->buttons = 0;
            if (image->buttons)
                return image->buttons;
            bytes = (size_t)image->width * (size_t)image->height * 4;
            rgba = malloc(bytes);
            if (!rgba)
                return drawn;
            memcpy(rgba, image->rgba, bytes);
            if (x1_buttons_paint(set->path, image->base_block, image->palette_block, image->left, image->top,
                                 image->width, image->height, rgba) == 0) {
                image->buttons_none = 1;
                free(rgba);
                return drawn;
            }
            image->buttons = zr_image_create(session->render, image->width, image->height);
            if (image->buttons) {
                /* Named as the picture it is painted from: a mod that replaces that picture
                 * replaces this one too, so the mod's buttons are shown with either set. */
                image->buttons_context = session->render;
                twin_of(set, i, window, sizeof(window), &twin);
                zr_image_update_twin(image->buttons, rgba, &twin);
            }
            free(rgba);
            return image->buttons ? image->buttons : drawn;
        }
    }
    return drawn;
}

void x1_battle_ui_release(void) {
    int i;

    for (i = 0; i < SET_SLOTS; i++)
        if (sets[i].data)
            set_close(&sets[i]);
    missing_count = 0;
}
