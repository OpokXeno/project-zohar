/* The texture set twin of Episode I: the pictures of a standalone texture set file, decoded
 * for the renderer.
 *
 * A texture set file ("XTX", see x1_xtx.h) is a list of 32-bit uploads into the console's
 * texture memory. What a picture looks like is decided by the code that draws from it: the
 * base of the window it samples, the buffer width, the pixel format and, for the indexed
 * formats, the palette. The builder therefore takes a list of windows, one per picture that
 * the game's drawing code uses, performs the uploads into the model of the texture memory
 * (x1_gsmem.h) and reads each window back in its format.
 *
 * The windows of the sets that have a twin are listed in x1_texture_twin.cpp, each with the
 * place in the game's code where its values come from.
 *
 * Twin layout, version 1. All values little-endian.
 *
 *   +0   u32     magic "ZTX1"
 *   +4   u32     version
 *   +8   u8[16]  content key: XXH3-128 of the whole texture set file, canonical form
 *   +24  u32     size of the twin in bytes
 *   +28  u32     image count
 *   +32  image records, 48 bytes each:
 *          +0   u16  width in pixels
 *          +2   u16  height in pixels
 *          +4   u32  format of the stored pixels: always 3, RGBA with 4 bytes per pixel
 *          +8   u32  palette entries stored with the image: always 0
 *          +12  u32  flags: zero
 *          +16  u64  offset of the pixels from the start of the twin
 *          +24  u64  offset of a palette: zero
 *        the window of the original texture memory that the image was read from, which is
 *        what identifies the image to the code that draws it:
 *          +32  u32  base of the window in blocks of 64 words, counted from the address the
 *                    set's first word is loaded to (the drawing code's base less the load
 *                    base of the set)
 *          +36  u16  buffer width in units of 64 pixels
 *          +38  u16  pixel format of the window, by the console's code: 0 for 32-bit pixels,
 *                    0x13 for 8-bit indices, 0x14 for 4-bit indices
 *          +40  u16  x of the window's left edge inside the texture
 *          +42  u16  y of its top edge
 *          +44  u32  base of the palette in blocks, counted like the window base, or
 *                    0xFFFFFFFF for a window without a palette
 *   pixels: per image width * height * 4 bytes, row by row from the top, in the order red,
 *           green, blue, alpha. Alpha is on the original scale, where 128 is opaque. Indexed
 *           windows are stored resolved through their palette.
 *
 * The run time finds an image by its window values and never looks at the original file's
 * pixels. */
#ifndef ZOHAR_X1_TEXTURE_TWIN_H
#define ZOHAR_X1_TEXTURE_TWIN_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

const uint32_t kTextureTwinMagic = 0x3158545Au; /* "ZTX1" */
const uint32_t kTextureTwinVersion = 1;
const size_t kTextureTwinHeaderSize = 32;
const size_t kTextureTwinRecordSize = 48;
const uint32_t kTextureTwinFormatRgba = 3;
const uint32_t kTextureTwinNoPalette = 0xFFFFFFFFu;

/* The console's codes of the pixel formats a window can have. */
const uint32_t kPixelFormatCt32 = 0x00, kPixelFormatT8 = 0x13, kPixelFormatT4 = 0x14;

/* One picture of a set, as the drawing code selects it. */
struct TextureWindow {
    uint32_t base_block;    /* from the set's load address, in blocks */
    uint32_t buffer_width;  /* in units of 64 pixels */
    uint32_t pixel_format;  /* kPixelFormat */
    uint32_t palette_block; /* kTextureTwinNoPalette for 32-bit windows */
    uint32_t x, y, width, height;
};

/* A file that gets a texture set twin, and its windows. */
struct TextureSetSpec {
    const char *path; /* game path */
    const TextureWindow *windows;
    size_t window_count;
};

/* The table of the sets with a twin. */
const TextureSetSpec *texture_set_specs(size_t &count);
/* The entry of a game path, or null. */
const TextureSetSpec *find_texture_set_spec(const char *path);

/* A twin read back. The pointers reach into the twin's bytes. */
struct TextureTwinImage {
    uint32_t width = 0, height = 0;
    TextureWindow window = {};
    const uint8_t *rgba = nullptr;
};
struct TextureTwinView {
    uint32_t version = 0;
    uint8_t content_key[16] = {};
    std::vector<TextureTwinImage> images;
};

/* Builds the twin of a texture set file from its windows. The content key is computed from
 * the bytes given. Fails when the file is not a texture set or a window reaches outside the
 * texture memory. */
bool build_texture_twin(const uint8_t *data, size_t size, const TextureWindow *windows, size_t window_count,
                        std::vector<uint8_t> &twin, std::string &error);

/* Checks a twin and gives access to its images. */
bool parse_texture_twin(const uint8_t *twin, size_t size, TextureTwinView &view, std::string &error);

} // namespace x1

#endif
