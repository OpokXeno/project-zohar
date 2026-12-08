/* The glyph and mark sheets of the loaded font, see x3_font.h. */
#include "x3_font.h"

#include "x3_picture.h"
#include "x3_release.h"

#include <stdlib.h>
#include <string.h>

#define FONT_TWIN_PATH_US "mnu\\us\\font1.bin"
#define FONT_TWIN_PATH_JP "mnu\\jp\\font1.bin"
static const char *font_twin_path(void) {
    return x3_release_is_japanese() ? FONT_TWIN_PATH_JP : FONT_TWIN_PATH_US;
}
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
    ZrImage *glyph_image[4];
    ZrImage *mark_image;
    char keys[5];            /* the owner keys of the images: one per palette sheet, then the marks */
    unsigned int generation; /* counts the changes of the bytes and the colours */
} built;

void x3_font_bytes_set(const unsigned char *font_bytes) {
    built.generation++;
    built.bytes = font_bytes;
    memset(built.glyph_image, 0, sizeof(built.glyph_image));
    built.mark_image = 0;
}

void x3_font_colors_set(const unsigned int colors[4]) {
    if (built.colors_set && memcmp(built.colors, colors, sizeof(built.colors)) == 0)
        return;
    memcpy(built.colors, colors, sizeof(built.colors));
    built.colors_set = 1;
    built.generation++;
    memset(built.glyph_image, 0, sizeof(built.glyph_image));
    built.mark_image = 0;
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
    if (built.glyph_image[palette] == image)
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
    {
        ZrTwinImage twin;

        twin.path = font_twin_path();
        twin.index = palette;
        twin.window = "font glyph sheet";
        zr_image_update_twin(image, rgba, &twin);
    }
    free(rgba);
    built.glyph_image[palette] = image;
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
    if (built.mark_image == image)
        return image;
    rgba = malloc((size_t)FONT_MARK_WIDTH * FONT_MARK_HEIGHT * 4);
    if (!rgba)
        return 0;
    for (i = 0; i < FONT_MARK_WIDTH * FONT_MARK_HEIGHT; i++) {
        unsigned int bit = (built.bytes[FONT_MARK_PLANE_OFFSET + i / 8] >> (7 - i % 8)) & 1;

        /* A set pixel was the texel 0xFF, level 3 in palette 0, a clear one level 0. */
        put_color(rgba + (size_t)i * 4, built.colors[bit ? 3 : 0]);
    }
    {
        ZrTwinImage twin;

        twin.path = font_twin_path();
        twin.index = 4;
        twin.window = "font mark sheet";
        zr_image_update_twin(image, rgba, &twin);
    }
    free(rgba);
    built.mark_image = image;
    return image;
}
