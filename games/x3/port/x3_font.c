/* The glyph sheets of the loaded font, see x3_font.h. */
#include "x3_font.h"

#include "x3_files.h"
#include "x3_frame.h"
#include "x3_symbols.h"
#include "zohar/zlog.h"

#include <stdlib.h>
#include <string.h>

/* The twin's layout, as engine/include/engine/zgc_font_twin.h documents it. */
#define TWIN_MAGIC 0x314E465Au /* "ZFN1" */
#define TWIN_VERSION 1u
#define TWIN_HEADER_SIZE 64u
#define TWIN_MAX_SHEETS 4
#define TWIN_PATH_PREFIX "twin:"
#define TWIN_KEY_SIZE 16

static struct {
    const unsigned char *data; /* from zfs_twin_open, null without a twin */
    size_t size;
    ZfsSystem *files; /* where data must be released */
    char path[64];    /* the font's game path, for the dump of the images */
    int sheet_count, sheet_width, sheet_height;
    const unsigned char *sheets;
    /* The images belong to one render context. uploaded says whether an image holds the
     * current twin's sheet. */
    ZrContext *context;
    ZrImage *images[TWIN_MAX_SHEETS];
    int image_width, image_height;
    unsigned char uploaded[TWIN_MAX_SHEETS];
} twin;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x3.font");
    return channel;
}

static unsigned int get_u16(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8;
}
static unsigned int get_u32(const unsigned char *p) {
    return p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24;
}

static void destroy_images(void) {
    int i;
    for (i = 0; i < TWIN_MAX_SHEETS; i++) {
        zr_image_destroy(twin.images[i]);
        twin.images[i] = 0;
    }
    twin.context = 0;
}

void x3_font_twin_drop(void) {
    x3_symbols_forget();
    if (twin.data)
        zfs_twin_release(twin.files, twin.data);
    twin.data = 0;
    twin.sheets = 0;
    twin.sheet_count = 0;
    memset(twin.uploaded, 0, sizeof(twin.uploaded));
}

int x3_font_twin_select(const char *game_path) {
    ZfsSystem *files = x3_files_system();
    ZfsFile *file;
    char name[160];
    unsigned char key[TWIN_KEY_SIZE];
    const void *data = 0;
    size_t size = 0;
    const unsigned char *bytes;
    unsigned int sheet_offset, sheet_bytes;
    int result;

    x3_font_twin_drop();
    if (!files)
        return Z_ERROR_NOT_FOUND;
    snprintf(name, sizeof(name), TWIN_PATH_PREFIX "%s", game_path);
    file = zfs_open(files, name);
    if (!file) {
        zlog_write(log_channel(), ZLOG_ERROR, "no entry '%s': the render pack is missing or older than the game", name);
        return Z_ERROR_NOT_FOUND;
    }
    result = zfs_size(file) == TWIN_KEY_SIZE ? zfs_read(file, 0, key, TWIN_KEY_SIZE) : Z_ERROR_FORMAT;
    zfs_close(file);
    if (result == Z_OK)
        result = zfs_twin_open(files, key, &data, &size);
    if (result != Z_OK) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' cannot be read (%d)", game_path, result);
        return result;
    }
    bytes = data;
    if (size < TWIN_HEADER_SIZE || get_u32(bytes) != TWIN_MAGIC || get_u32(bytes + 4) != TWIN_VERSION ||
        get_u32(bytes + 24) != size) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' is not a font twin of version %u", game_path,
                   TWIN_VERSION);
        zfs_twin_release(files, data);
        return Z_ERROR_FORMAT;
    }
    twin.sheet_count = (int)get_u16(bytes + 28);
    twin.sheet_width = (int)get_u16(bytes + 30);
    twin.sheet_height = (int)get_u16(bytes + 32);
    sheet_offset = get_u32(bytes + 56);
    sheet_bytes = (unsigned int)twin.sheet_width * (unsigned int)twin.sheet_height;
    if (twin.sheet_count < 1 || twin.sheet_count > TWIN_MAX_SHEETS || sheet_bytes == 0 || sheet_offset > size ||
        (size - sheet_offset) / sheet_bytes < (size_t)twin.sheet_count) {
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' has sizes that do not fit its data", game_path);
        zfs_twin_release(files, data);
        twin.sheet_count = 0;
        return Z_ERROR_CORRUPT;
    }
    twin.data = bytes;
    twin.size = size;
    twin.files = files;
    snprintf(twin.path, sizeof(twin.path), "%s", game_path);
    twin.sheets = bytes + sheet_offset;
    return Z_OK;
}

int x3_font_twin_ready(void) {
    return twin.data != 0;
}

int x3_font_twin_sheets(int *width, int *height) {
    if (width)
        *width = twin.data ? twin.sheet_width : 0;
    if (height)
        *height = twin.data ? twin.sheet_height : 0;
    return twin.data ? twin.sheet_count : 0;
}

const char *x3_font_twin_path(void) {
    return twin.data ? twin.path : 0;
}

const unsigned char *x3_font_twin_coverage(int sheet) {
    if (!twin.data || sheet < 0 || sheet >= twin.sheet_count)
        return 0;
    return twin.sheets + (size_t)sheet * (size_t)twin.sheet_width * (size_t)twin.sheet_height;
}

ZrImage *x3_font_twin_image(int sheet) {
    const ZGameRunArgs *session = x3_frame_session();
    const unsigned char *coverage = x3_font_twin_coverage(sheet);
    unsigned char *rgba;
    size_t count, i;

    if (!coverage || !session || !session->render)
        return 0;
    /* Images of another session or of a font of another size are of no use. */
    if (twin.context != session->render || twin.image_width != twin.sheet_width ||
        twin.image_height != twin.sheet_height) {
        destroy_images();
        memset(twin.uploaded, 0, sizeof(twin.uploaded));
        twin.context = session->render;
        twin.image_width = twin.sheet_width;
        twin.image_height = twin.sheet_height;
    }
    if (twin.images[sheet] && twin.uploaded[sheet])
        return twin.images[sheet];
    if (!twin.images[sheet])
        twin.images[sheet] = zr_image_create(twin.context, twin.sheet_width, twin.sheet_height);
    if (!twin.images[sheet])
        return 0;
    /* What the two palettes of the original gave: grey of the level, opaque unless the level is 0. */
    count = (size_t)twin.sheet_width * (size_t)twin.sheet_height;
    rgba = malloc(count * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < count; i++) {
        unsigned char level = coverage[i];
        rgba[i * 4 + 0] = level;
        rgba[i * 4 + 1] = level;
        rgba[i * 4 + 2] = level;
        rgba[i * 4 + 3] = level ? X3_FONT_OPAQUE_ALPHA : 0;
    }
    {
        ZrTwinImage image;

        image.path = twin.path;
        image.index = sheet;
        image.window = "font sheet";
        zr_image_update_twin(twin.images[sheet], rgba, &image);
    }
    free(rgba);
    twin.uploaded[sheet] = 1;
    return twin.images[sheet];
}

/* ---- Sheets built from the font file's own bytes ---- */

#include "x3_picture.h"

#define FONT_MARK_PLANE_OFFSET 0x78400
#define FONT_MARK_WIDTH 512
#define FONT_MARK_HEIGHT 32
#define FONT_SHEET_WIDTH (X3_FONT_CELL_WIDTH * X3_FONT_SHEET_COLUMNS)
#define FONT_SHEET_HEIGHT (X3_FONT_CELL_HEIGHT * (X3_FONT_GLYPH_COUNT / X3_FONT_SHEET_COLUMNS))
#define FONT_GLYPH_BYTES (X3_FONT_GLYPH_WIDTH * X3_FONT_GLYPH_HEIGHT)

static struct {
    const unsigned char *bytes;
    unsigned int colors[4];
    int colors_set;
    unsigned char glyph_built[4];
    unsigned char mark_built;
    char keys[5];            /* the owner keys of the images: one per palette sheet, then the marks */
    unsigned int generation; /* counts the changes of the bytes and the colours */
} built;

void x3_font_bytes_set(const unsigned char *font_bytes) {
    built.generation++;
    built.bytes = font_bytes;
    memset(built.glyph_built, 0, sizeof(built.glyph_built));
    built.mark_built = 0;
}

void x3_font_colors_set(const unsigned int colors[4]) {
    if (built.colors_set && memcmp(built.colors, colors, sizeof(built.colors)) == 0)
        return;
    memcpy(built.colors, colors, sizeof(built.colors));
    built.colors_set = 1;
    built.generation++;
    memset(built.glyph_built, 0, sizeof(built.glyph_built));
    built.mark_built = 0;
}

/* The default colours: white, alpha 0, 42, 85 and 128 (the original's patterns as loaded). */
static void colors_default(void) {
    static const unsigned int initial[4] = {0, 0x2AFFFFFFu, 0x55FFFFFFu, 0x80FFFFFFu};

    if (!built.colors_set)
        x3_font_colors_set(initial);
}

const unsigned char *x3_font_bytes(void) {
    return built.bytes;
}

const unsigned int *x3_font_colors(void) {
    colors_default();
    return built.colors;
}

unsigned int x3_font_generation(void) {
    return built.generation;
}

static void put_color(unsigned char *out, unsigned int color) {
    out[0] = (unsigned char)color;
    out[1] = (unsigned char)(color >> 8);
    out[2] = (unsigned char)(color >> 16);
    out[3] = (unsigned char)(color >> 24);
}

ZrImage *x3_font_glyph_sheet(int palette, int *width, int *height) {
    ZrImage *image;
    unsigned char *rgba;
    int glyph, x, y;

    if (!built.bytes || palette < 0 || palette > 3)
        return 0;
    colors_default();
    image = x3_picture_image(&built.keys[palette], FONT_SHEET_WIDTH, FONT_SHEET_HEIGHT);
    if (!image)
        return 0;
    *width = FONT_SHEET_WIDTH;
    *height = FONT_SHEET_HEIGHT;
    if (built.glyph_built[palette])
        return image;
    rgba = malloc((size_t)FONT_SHEET_WIDTH * FONT_SHEET_HEIGHT * 4);
    if (!rgba)
        return 0;
    for (glyph = 0; glyph < X3_FONT_GLYPH_COUNT; glyph++) {
        const unsigned char *texels = built.bytes + (size_t)glyph * FONT_GLYPH_BYTES;
        int cell_x = (glyph % X3_FONT_SHEET_COLUMNS) * X3_FONT_CELL_WIDTH;
        int cell_y = (glyph / X3_FONT_SHEET_COLUMNS) * X3_FONT_CELL_HEIGHT;

        for (y = 0; y < X3_FONT_CELL_HEIGHT; y++) {
            int source_y = y - 1 < 0 ? 0 : (y - 1 >= X3_FONT_GLYPH_HEIGHT ? X3_FONT_GLYPH_HEIGHT - 1 : y - 1);
            unsigned char *row = rgba + ((size_t)(cell_y + y) * FONT_SHEET_WIDTH + cell_x) * 4;

            for (x = 0; x < X3_FONT_CELL_WIDTH; x++) {
                int source_x = x - 1 < 0 ? 0 : (x - 1 >= X3_FONT_GLYPH_WIDTH ? X3_FONT_GLYPH_WIDTH - 1 : x - 1);
                unsigned int level = (texels[source_y * X3_FONT_GLYPH_WIDTH + source_x] >> (2 * palette)) & 3;

                put_color(row + x * 4, built.colors[level]);
            }
        }
    }
    zr_image_update(image, rgba);
    free(rgba);
    built.glyph_built[palette] = 1;
    return image;
}

void x3_font_glyph_origin(int index, int *u, int *v) {
    index &= X3_FONT_GLYPH_COUNT - 1;
    *u = (index % X3_FONT_SHEET_COLUMNS) * X3_FONT_CELL_WIDTH + 1;
    *v = (index / X3_FONT_SHEET_COLUMNS) * X3_FONT_CELL_HEIGHT + 1;
}

ZrImage *x3_font_mark_sheet(int *width, int *height) {
    ZrImage *image;
    unsigned char *rgba;
    int i;

    if (!built.bytes)
        return 0;
    colors_default();
    image = x3_picture_image(&built.keys[4], FONT_MARK_WIDTH, FONT_MARK_HEIGHT);
    if (!image)
        return 0;
    *width = FONT_MARK_WIDTH;
    *height = FONT_MARK_HEIGHT;
    if (built.mark_built)
        return image;
    rgba = malloc((size_t)FONT_MARK_WIDTH * FONT_MARK_HEIGHT * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < FONT_MARK_WIDTH * FONT_MARK_HEIGHT; i++) {
        unsigned int bit = (built.bytes[FONT_MARK_PLANE_OFFSET + i / 8] >> (7 - i % 8)) & 1;

        /* A set pixel was the texel 0xFF, level 3 in palette 0, a clear one level 0. */
        put_color(rgba + (size_t)i * 4, built.colors[bit ? 3 : 0]);
    }
    zr_image_update(image, rgba);
    free(rgba);
    built.mark_built = 1;
    return image;
}
