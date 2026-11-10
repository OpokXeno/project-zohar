#include "x1_texture_twin.h"

#include "x1_font_twin.h"
#include "x1_gsmem.h"
#include "x1_xtx.h"

#include <cstring>

namespace x1 {

namespace {

/* data\yajima\title_obj.xtx, drawn by the title screen (src/ov02/title.c).
 *
 * The title uploads every rectangle of the set with the set's own buffer width at the word
 * address 0xE0000 plus the rectangle's address, which is block 0x3800. The menu labels are
 * then drawn with a texture base of 0x3800, a buffer width of 8 (512 pixels) and 32-bit
 * pixels, so the window starts at block 0 of the set. The label sprites take the texels from
 * (0, 0) to (120, 72): four rows of 18 pixels, one per menu entry. */
const TextureWindow kTitleObjects[] = {
    {0, 8, kPixelFormatCt32, kTextureTwinNoPalette, 0, 0, 120, 72},
};

const TextureSetSpec kSpecs[] = {
    {"data\\yajima\\title_obj.xtx", kTitleObjects, sizeof(kTitleObjects) / sizeof(kTitleObjects[0])},
};

uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}
uint32_t get_u16(const uint8_t *p) {
    return static_cast<uint32_t>(p[0] | p[1] << 8);
}
uint64_t get_u64(const uint8_t *p) {
    return get_u32(p) | static_cast<uint64_t>(get_u32(p + 4)) << 32;
}
void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}
void put_u16(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}

bool valid_format(uint32_t format) {
    return format == kPixelFormatCt32 || format == kPixelFormatT8 || format == kPixelFormatT4;
}

} // namespace

const TextureSetSpec *texture_set_specs(size_t &count) {
    count = sizeof(kSpecs) / sizeof(kSpecs[0]);
    return kSpecs;
}

const TextureSetSpec *find_texture_set_spec(const char *path) {
    for (const TextureSetSpec &spec : kSpecs)
        if (!std::strcmp(spec.path, path))
            return &spec;
    return nullptr;
}

bool build_texture_twin(const uint8_t *data, size_t size, const TextureWindow *windows, size_t window_count,
                        std::vector<uint8_t> &twin, std::string &error) {
    XtxFile file;
    if (!file.parse(data, size)) {
        error = file.error();
        return false;
    }
    TextureMemory memory;
    if (!file.load_into(memory)) {
        error = "a rectangle of the set reaches outside the texture memory";
        return false;
    }

    size_t pixel_bytes = 0;
    for (size_t i = 0; i < window_count; i++) {
        const TextureWindow &w = windows[i];
        if (!valid_format(w.pixel_format) || w.width == 0 || w.height == 0 || w.width > 0xFFFF || w.height > 0xFFFF ||
            w.x > 0xFFFF || w.y > 0xFFFF || w.buffer_width == 0 || w.buffer_width > 0xFFFF ||
            (w.pixel_format != kPixelFormatCt32 && w.palette_block == kTextureTwinNoPalette)) {
            error = "window " + std::to_string(i) + " has values out of range";
            return false;
        }
        pixel_bytes += static_cast<size_t>(w.width) * w.height * 4;
    }

    size_t records = kTextureTwinHeaderSize;
    size_t pixels_at = records + window_count * kTextureTwinRecordSize;
    twin.assign(pixels_at + pixel_bytes, 0);
    uint8_t *h = twin.data();
    put_u32(h, kTextureTwinMagic);
    put_u32(h + 4, kTextureTwinVersion);
    content_key(data, size, h + 8);
    put_u32(h + 24, static_cast<uint32_t>(twin.size()));
    put_u32(h + 28, static_cast<uint32_t>(window_count));

    size_t at = pixels_at;
    for (size_t i = 0; i < window_count; i++) {
        const TextureWindow &w = windows[i];
        size_t count = static_cast<size_t>(w.width) * w.height;
        uint8_t *rgba = twin.data() + at;
        bool inside = true;
        if (w.pixel_format == kPixelFormatCt32) {
            std::vector<uint32_t> pixels(count);
            inside = memory.read_ct32(w.base_block, w.buffer_width, w.x, w.y, w.width, w.height, pixels.data());
            decode_ct32(pixels.data(), count, rgba);
        } else {
            bool four_bit = w.pixel_format == kPixelFormatT4;
            std::vector<uint8_t> indices(count);
            uint32_t palette[256];
            inside = four_bit
                         ? memory.read_t4(w.base_block, w.buffer_width, w.x, w.y, w.width, w.height, indices.data())
                         : memory.read_t8(w.base_block, w.buffer_width, w.x, w.y, w.width, w.height, indices.data());
            inside = memory.read_palette(w.palette_block, four_bit, palette) && inside;
            decode_indexed(indices.data(), count, palette, rgba);
        }
        if (!inside) {
            error = "window " + std::to_string(i) + " reaches outside the texture memory";
            twin.clear();
            return false;
        }
        uint8_t *r = twin.data() + records + i * kTextureTwinRecordSize;
        put_u16(r, w.width);
        put_u16(r + 2, w.height);
        put_u32(r + 4, kTextureTwinFormatRgba);
        put_u32(r + 8, 0);
        put_u32(r + 12, 0);
        put_u32(r + 16, static_cast<uint32_t>(at));
        put_u32(r + 20, 0);
        put_u32(r + 32, w.base_block);
        put_u16(r + 36, w.buffer_width);
        put_u16(r + 38, w.pixel_format);
        put_u16(r + 40, w.x);
        put_u16(r + 42, w.y);
        put_u32(r + 44, w.palette_block);
        at += count * 4;
    }
    return true;
}

bool parse_texture_twin(const uint8_t *twin, size_t size, TextureTwinView &view, std::string &error) {
    view = TextureTwinView();
    if (size < kTextureTwinHeaderSize || get_u32(twin) != kTextureTwinMagic) {
        error = "not a texture set twin";
        return false;
    }
    view.version = get_u32(twin + 4);
    if (view.version != kTextureTwinVersion) {
        error = "a texture set twin of version " + std::to_string(view.version);
        return false;
    }
    if (get_u32(twin + 24) != size) {
        error = "the twin's size does not match its header";
        return false;
    }
    std::memcpy(view.content_key, twin + 8, 16);
    uint32_t count = get_u32(twin + 28);
    if (count > (size - kTextureTwinHeaderSize) / kTextureTwinRecordSize) {
        error = "the image table does not fit the twin";
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = twin + kTextureTwinHeaderSize + static_cast<size_t>(i) * kTextureTwinRecordSize;
        TextureTwinImage image;
        image.width = get_u16(r);
        image.height = get_u16(r + 2);
        uint64_t offset = get_u64(r + 16);
        uint64_t bytes = static_cast<uint64_t>(image.width) * image.height * 4;
        if (get_u32(r + 4) != kTextureTwinFormatRgba || bytes == 0 || offset > size || size - offset < bytes) {
            error = "image " + std::to_string(i) + " does not fit the twin";
            view.images.clear();
            return false;
        }
        image.window.base_block = get_u32(r + 32);
        image.window.buffer_width = get_u16(r + 36);
        image.window.pixel_format = get_u16(r + 38);
        image.window.x = get_u16(r + 40);
        image.window.y = get_u16(r + 42);
        image.window.palette_block = get_u32(r + 44);
        image.window.width = image.width;
        image.window.height = image.height;
        image.rgba = twin + offset;
        view.images.push_back(image);
    }
    return true;
}

} // namespace x1
