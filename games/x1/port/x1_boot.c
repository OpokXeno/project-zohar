/* Start-up glue of the port, see x1_boot.h: the destinations of the title screen, stand-ins
 * for the parts of the start-up path that are not ported yet, and the pictures of
 * standalone texture sets. */
#include "x1_boot.h"

#include "x1_files.h"
#include "x1_frame.h"
#include "zohar/zlog.h"

#include <stdlib.h>
#include <string.h>

#define X1_PENDING __attribute__((weak))

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.boot");
    return channel;
}

/* ---- Where the title screen leads ---- */

/* The play session of main/game.c and the logo movies of ov02/logo.c. */
void x1_Game(void);
void x1_Logo(void);

static const X1TitleDestination destinations[X1_TITLE_SELECT_COUNT] = {
    [X1_TITLE_SELECT_NONE] = {2, 0, "title"},
    [X1_TITLE_SELECT_GAME] = {1, x1_Game, "game"},
    [X1_TITLE_SELECT_LOGO] = {2, x1_Logo, "logo"},
};

const X1TitleDestination *x1_title_destination(int selection) {
    if (selection < 0 || selection >= X1_TITLE_SELECT_COUNT)
        return 0;
    return &destinations[selection];
}

/* ---- Stand-ins ----
 *
 * Weak definitions of functions whose files are not in the build yet. The real function
 * replaces its stand-in at link time, and the stand-in is then deleted here. */

/* The load screen (main/file.c). 0 is its answer for "nothing was loaded", with which the
 * title screen starts over. */
X1_PENDING int x1_MenuFileMain(int mode) {
    (void)mode;
    zlog_write(log_channel(), ZLOG_WARN, "not ported: the load screen (MenuFileMain). Back to the title screen");
    return 0;
}

/* Initialisations of the system library that the start-up calls in the original order. */
X1_PENDING void x1_xglPacketInit(void) {}
X1_PENDING void x1_xglMenuInitial(void) {}

/*
 * What the set-up of a new session (TitleGameInit, then PartyDataInit of main/party.c)
 * needs from files that are not ported: for the linker alone, names that other functions
 * of main/party.c use. The values they hold are not a session's state yet.
 */
X1_PENDING unsigned char x1__CountTime[8]; /* the play time clock, an XglClock */
X1_PENDING int x1_MenuMaryIdChange(int id) {
    return id;
}

/* ---- Texture set twins ---- */

/* The twin's layout, as games/x1/convert/x1_texture_twin.h documents it. */
#define TWIN_MAGIC 0x3158545Au /* "ZTX1" */
#define TWIN_VERSION 1u
#define TWIN_HEADER_SIZE 32u
#define TWIN_RECORD_SIZE 48u
#define TWIN_FORMAT_RGBA 3u
#define TWIN_PATH_PREFIX "twin:"
#define TWIN_KEY_SIZE 16

typedef struct TextureSetImage {
    int width, height;
    unsigned int base_block, buffer_width, pixel_format, palette_block;
    const unsigned char *rgba;
    ZrImage *image;
    ZrContext *context; /* the context the image belongs to */
} TextureSetImage;

struct X1TextureSet {
    const unsigned char *data; /* from zfs_twin_open */
    ZfsSystem *files;          /* where data must be released */
    unsigned int count;
    TextureSetImage images[];
};

static unsigned int get_u16(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8;
}
static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

X1TextureSet *x1_texture_set_open(const char *game_path) {
    ZfsSystem *files = x1_files_system();
    ZfsFile *file;
    X1TextureSet *set;
    char name[160];
    unsigned char key[TWIN_KEY_SIZE];
    const void *data = 0;
    const unsigned char *bytes;
    size_t size = 0;
    unsigned int count, i;
    int result;

    if (!files)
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

int x1_texture_set_count(const X1TextureSet *set) {
    return set ? (int)set->count : 0;
}

/* The first image with these window values, the palette included when match_palette is set. */
static ZrImage *texture_set_find(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, int match_palette, unsigned int palette_block, int *width,
                                 int *height) {
    const ZGameRunArgs *session = x1_frame_session();
    unsigned int i;

    if (!set || !session || !session->render)
        return 0;
    for (i = 0; i < set->count; i++) {
        TextureSetImage *image = &set->images[i];
        if (image->base_block != base_block || image->buffer_width != buffer_width ||
            image->pixel_format != pixel_format || (match_palette && image->palette_block != palette_block))
            continue;
        /* An image of a context that was destroyed went with it. */
        if (image->image && image->context != session->render)
            image->image = 0;
        if (!image->image) {
            image->image = zr_image_create(session->render, image->width, image->height);
            if (!image->image)
                return 0;
            image->context = session->render;
            zr_image_update(image->image, image->rgba);
        }
        if (width)
            *width = image->width;
        if (height)
            *height = image->height;
        return image->image;
    }
    return 0;
}

ZrImage *x1_texture_set_image(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                              unsigned int pixel_format, int *width, int *height) {
    return texture_set_find(set, base_block, buffer_width, pixel_format, 0, 0, width, height);
}

ZrImage *x1_texture_set_image_palette(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *width, int *height) {
    return texture_set_find(set, base_block, buffer_width, pixel_format, 1, palette_block, width, height);
}

void x1_texture_set_close(X1TextureSet *set) {
    const ZGameRunArgs *session = x1_frame_session();
    unsigned int i;

    if (!set)
        return;
    for (i = 0; i < set->count; i++)
        if (set->images[i].image && session && set->images[i].context == session->render)
            zr_image_destroy(set->images[i].image);
    zfs_twin_release(set->files, set->data);
    free(set);
}
