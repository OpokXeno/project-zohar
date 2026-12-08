/* The PNG reader that three screens of the game call: the title (its logo layer and its background), the captions of
 * the movies and the synopsis.
 *
 * The original linked a trimmed copy of a PNG library and of its inflate decompressor, which are not part of the game's
 * own code. Here the base's PNG reader decodes the file (zr_image_read_png, on the image library of the base). The
 * three calls keep what the game sees:
 *
 * - x3_pngContextInit prepares the context. The original's decompressor worked in a work area of the caller. The
 *   base's reader allocates its own, so the work area is not touched.
 * - x3_pngContextReadInfo reads the PNG file at context->source and writes its rows, unfiltered and one after the other,
 *   to context->pixels, within the capacity the caller gives (a picture too large for it is refused): 4 bytes a pixel (red, green, blue, alpha, the alpha from 0 to 255) for a picture with an alpha
 *   channel, 3 bytes for one without. The four PNG files of the discs are 8-bit RGBA. A picture of another kind, which
 *   only a replacement could bring, is written as the base's reader expands it: a palette as its colours (3 or 4 bytes
 *   a pixel, where the original wrote the indices), grey levels and 16-bit channels as 4 bytes a pixel.
 * - x3_pngContextReadImage turns the rows into the pixels of the console's picture memory at pixels (which may be the
 *   rows themselves): an RGB picture gets the alpha 0x80, an RGBA picture has its fully transparent pixels cleared to 0
 *   and its other alphas halved as (alpha + 1) / 2. */
#include "x3_png.h"

#include "zohar/zlog.h"
#include "zohar/zr.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The PNG signature, then chunks of a 4-byte big-endian length, a 4-byte type, the data and a 4-byte check sum. */
#define PNG_SIGNATURE_BYTES 8
#define PNG_CHUNK_OVERHEAD 12
#define PNG_GS_ALPHA_OPAQUE 0x80

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x3.png");
    return channel;
}

static uint32_t read_be32(const uint8_t *bytes) {
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

/* The size of the PNG file at bytes: its chunks up to and with IEND. 0 when it is not a PNG file. The original read the
 * chunks of the file in memory the same way, without knowing its size. */
static size_t png_file_size(const uint8_t *bytes) {
    static const uint8_t signature[PNG_SIGNATURE_BYTES] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    size_t size = PNG_SIGNATURE_BYTES;

    if (memcmp(bytes, signature, PNG_SIGNATURE_BYTES) != 0)
        return 0;
    for (;;) {
        uint32_t length = read_be32(bytes + size);

        if (length > 0x7FFFFFFFu - PNG_CHUNK_OVERHEAD || size > 0x7FFFFFFFu - PNG_CHUNK_OVERHEAD - length)
            return 0;
        if (memcmp(bytes + size + 4, "IEND", 4) == 0)
            return size + PNG_CHUNK_OVERHEAD + length;
        size += PNG_CHUNK_OVERHEAD + length;
    }
}

void x3_pngContextInit(X3PngContext *context, void *workBuffer) {
    (void)workBuffer;
    context->width = 0;
    context->height = 0;
    context->channels = 0;
}

void x3_pngContextReadInfo(X3PngContext *context, size_t capacity) {
    size_t size = png_file_size(context->source);
    uint8_t *rgba = 0;
    uint8_t *out = context->pixels;
    int width = 0;
    int height = 0;
    int channels = 0;
    bool sixteen = false;
    size_t count;
    size_t i;

    context->width = 0;
    context->height = 0;
    context->channels = 0;
    if (size == 0 || zr_image_read_png(context->source, size, &width, &height, &channels, &sixteen, &rgba) != Z_OK) {
        zlog_write(log_channel(), ZLOG_ERROR, "the picture is not a PNG file that can be read");
        return;
    }
    count = (size_t)width * (size_t)height;
    if (width <= 0 || height <= 0 || count > capacity / 4) {
        zlog_write(log_channel(), ZLOG_ERROR, "a picture of %d by %d pixels does not fit in its %zu bytes and is not read",
                   width, height, capacity);
        zr_image_free_png(rgba);
        return;
    }
    if (channels == 3 && !sixteen) {
        for (i = 0; i < count; i++) {
            out[i * 3 + 0] = rgba[i * 4 + 0];
            out[i * 3 + 1] = rgba[i * 4 + 1];
            out[i * 3 + 2] = rgba[i * 4 + 2];
        }
        context->channels = 3;
    } else {
        memcpy(out, rgba, count * 4);
        context->channels = 4;
    }
    context->width = width;
    context->height = height;
    zr_image_free_png(rgba);
}

void x3_pngContextReadImage(X3PngContext *context, void *pixels) {
    const uint8_t *rows = context->pixels;
    uint8_t *out = pixels;
    size_t count = (size_t)context->width * (size_t)context->height;
    size_t i;

    if (context->channels == 3) {
        /* Backwards, so that the pixels may be written over the rows they come from. */
        for (i = count; i-- > 0;) {
            uint8_t red = rows[i * 3 + 0];
            uint8_t green = rows[i * 3 + 1];
            uint8_t blue = rows[i * 3 + 2];

            out[i * 4 + 0] = red;
            out[i * 4 + 1] = green;
            out[i * 4 + 2] = blue;
            out[i * 4 + 3] = PNG_GS_ALPHA_OPAQUE;
        }
        return;
    }
    if (context->channels != 4)
        return;
    for (i = 0; i < count; i++) {
        uint8_t alpha = rows[i * 4 + 3];

        if (alpha == 0) {
            out[i * 4 + 0] = 0;
            out[i * 4 + 1] = 0;
            out[i * 4 + 2] = 0;
            out[i * 4 + 3] = 0;
        } else {
            out[i * 4 + 0] = rows[i * 4 + 0];
            out[i * 4 + 1] = rows[i * 4 + 1];
            out[i * 4 + 2] = rows[i * 4 + 2];
            out[i * 4 + 3] = (uint8_t)((alpha + 1) / 2);
        }
    }
}
