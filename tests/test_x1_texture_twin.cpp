/* The texture set twin: a synthetic texture set is built into a twin with a 32-bit window
 * and an indexed window, and the images are compared with the pixels that went in. */
#include "x1_font_twin.h"
#include "x1_gsmem.h"
#include "x1_texture_twin.h"
#include "ztest.h"

#include <cstring>
#include <vector>

static void put16(std::vector<uint8_t> &d, size_t at, uint32_t v) {
    d[at] = static_cast<uint8_t>(v);
    d[at + 1] = static_cast<uint8_t>(v >> 8);
}
static void put32(std::vector<uint8_t> &d, size_t at, uint32_t v) {
    put16(d, at, v & 0xFFFF);
    put16(d, at + 2, v >> 16);
}

struct TestRect {
    uint32_t width, height, buffer_width, vram_offset;
    std::vector<uint32_t> pixels;
};

/* Builds a texture set the way the game's files are laid out. */
static std::vector<uint8_t> build_xtx(const std::vector<TestRect> &rects) {
    size_t table_end = (16 + rects.size() * 20 + 15) / 16 * 16;
    std::vector<uint8_t> d(table_end, 0);
    d[0] = 'X', d[1] = 'T', d[2] = 'X';
    put32(d, 8, static_cast<uint32_t>(rects.size()));
    put32(d, 12, 16);
    for (size_t i = 0; i < rects.size(); i++) {
        const TestRect &r = rects[i];
        uint32_t quadwords = r.width * r.height / 4 + 2;
        size_t at = d.size(), e = 16 + i * 20;
        d.resize(at + quadwords * 16, 0);
        put16(d, e, r.width);
        put16(d, e + 2, r.buffer_width);
        put16(d, e + 4, r.height);
        put32(d, e + 8, r.vram_offset);
        put32(d, e + 12, quadwords);
        put32(d, e + 16, static_cast<uint32_t>(at));
        put32(d, at + 12, 0x50000000u | (quadwords - 1));      /* three empty codes, then the direct one */
        put32(d, at + 16, 0x8000u | (r.width * r.height / 4)); /* count and the end flag */
        put32(d, at + 20, 2u << 26);                           /* image data */
        for (size_t p = 0; p < r.pixels.size(); p++)
            put32(d, at + 32 + p * 4, r.pixels[p]);
    }
    put32(d, 4, static_cast<uint32_t>(d.size()));
    return d;
}

int main() {
    /* A picture of 120 x 72 like the title's labels, at the start of the set, and a palette of
     * 256 colors behind the pages that the picture takes with its buffer width of 512 pixels.
     * Red is the low byte, alpha is on the 0..128 scale. */
    TestRect labels{120, 72, 8, 0, {}};
    for (uint32_t y = 0; y < 72; y++)
        for (uint32_t x = 0; x < 120; x++)
            labels.pixels.push_back(x | y << 8 | ((x + y) & 0xFF) << 16 | (x % 129) << 24);
    const uint32_t palette_block = 1024;
    TestRect colors{16, 16, 1, palette_block * 64, {}};
    for (uint32_t i = 0; i < 256; i++)
        colors.pixels.push_back(0);
    for (uint32_t i = 0; i < 256; i++)
        colors.pixels[x1::csm1_position(i)] = i | (255 - i) << 8 | 0x40u << 16 | 0x80u << 24;
    std::vector<uint8_t> file = build_xtx({labels, colors});

    const x1::TextureWindow windows[] = {
        {0, 8, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 0, 0, 120, 72},
        {0, 8, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 100, 54, 20, 18},
        {0, 8, x1::kPixelFormatT8, palette_block, 0, 0, 64, 32},
    };
    std::vector<uint8_t> twin;
    std::string error;
    ZTEST_CHECK(x1::build_texture_twin(file.data(), file.size(), windows, 3, twin, error));
    ZTEST_CHECK(error.empty());

    x1::TextureTwinView view;
    ZTEST_CHECK(x1::parse_texture_twin(twin.data(), twin.size(), view, error));
    ZTEST_CHECK_EQ(view.version, x1::kTextureTwinVersion);
    ZTEST_CHECK_EQ(view.images.size(), 3);
    uint8_t key[16];
    x1::content_key(file.data(), file.size(), key);
    ZTEST_CHECK(std::memcmp(key, view.content_key, 16) == 0);
    if (view.images.size() == 3) {
        const x1::TextureTwinImage &whole = view.images[0], &part = view.images[1], &indexed = view.images[2];
        ZTEST_CHECK_EQ(whole.width, 120);
        ZTEST_CHECK_EQ(whole.height, 72);
        ZTEST_CHECK_EQ(whole.window.base_block, 0);
        ZTEST_CHECK_EQ(whole.window.buffer_width, 8);
        ZTEST_CHECK_EQ(whole.window.pixel_format, x1::kPixelFormatCt32);
        ZTEST_CHECK_EQ(whole.window.palette_block, x1::kTextureTwinNoPalette);
        /* The 32-bit window gives back the upload: bytes R, G, B, A with alpha unchanged. */
        int wrong = 0;
        for (uint32_t y = 0; y < 72; y++) {
            for (uint32_t x = 0; x < 120; x++) {
                const uint8_t *p = whole.rgba + (static_cast<size_t>(y) * 120 + x) * 4;
                wrong += p[0] != x || p[1] != y || p[2] != ((x + y) & 0xFF) || p[3] != x % 129;
            }
        }
        ZTEST_CHECK_EQ(wrong, 0);
        /* A window inside the picture. */
        ZTEST_CHECK_EQ(part.window.x, 100);
        ZTEST_CHECK_EQ(part.window.y, 54);
        wrong = 0;
        for (uint32_t y = 0; y < 18; y++)
            for (uint32_t x = 0; x < 20; x++)
                wrong += std::memcmp(part.rgba + (static_cast<size_t>(y) * 20 + x) * 4,
                                     whole.rgba + (static_cast<size_t>(y + 54) * 120 + x + 100) * 4, 4) != 0;
        ZTEST_CHECK_EQ(wrong, 0);
        /* The indexed window is stored resolved: every pixel is a color of the palette. */
        ZTEST_CHECK_EQ(indexed.window.pixel_format, x1::kPixelFormatT8);
        ZTEST_CHECK_EQ(indexed.window.palette_block, palette_block);
        wrong = 0;
        for (size_t i = 0; i < 64 * 32; i++) {
            const uint8_t *p = indexed.rgba + i * 4;
            wrong += p[1] != 255 - p[0] || p[2] != 0x40 || p[3] != 0x80;
        }
        ZTEST_CHECK_EQ(wrong, 0);
    }

    /* The table of the game's sets names the title's labels. */
    const x1::TextureSetSpec *spec = x1::find_texture_set_spec("data\\yajima\\title_obj.xtx");
    ZTEST_CHECK(spec != nullptr && spec->window_count == 1);
    ZTEST_CHECK(x1::find_texture_set_spec("data\\absent.xtx") == nullptr);
    if (spec) {
        std::vector<uint8_t> title_twin;
        ZTEST_CHECK(
            x1::build_texture_twin(file.data(), file.size(), spec->windows, spec->window_count, title_twin, error));
        ZTEST_CHECK(x1::parse_texture_twin(title_twin.data(), title_twin.size(), view, error));
        ZTEST_CHECK(view.images.size() == 1 && view.images[0].width == 120 && view.images[0].height == 72);
    }

    /* Refusals: a file that is no texture set, a window outside the memory, an indexed window
     * without a palette, and damaged twins. */
    std::vector<uint8_t> bad = file;
    bad[0] = 'Y';
    ZTEST_CHECK(!x1::build_texture_twin(bad.data(), bad.size(), windows, 3, twin, error));
    ZTEST_CHECK(!error.empty());
    const x1::TextureWindow outside = {0x7FF, 8, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 0, 0, 512, 512};
    ZTEST_CHECK(!x1::build_texture_twin(file.data(), file.size(), &outside, 1, twin, error));
    const x1::TextureWindow no_palette = {0, 8, x1::kPixelFormatT8, x1::kTextureTwinNoPalette, 0, 0, 16, 16};
    ZTEST_CHECK(!x1::build_texture_twin(file.data(), file.size(), &no_palette, 1, twin, error));
    ZTEST_CHECK(x1::build_texture_twin(file.data(), file.size(), windows, 3, twin, error));
    ZTEST_CHECK(!x1::parse_texture_twin(twin.data(), twin.size() - 1, view, error));
    bad = twin;
    bad[0] ^= 1;
    ZTEST_CHECK(!x1::parse_texture_twin(bad.data(), bad.size(), view, error));
    bad = twin;
    bad[4] = 9;
    ZTEST_CHECK(!x1::parse_texture_twin(bad.data(), bad.size(), view, error));
    bad = twin;
    put32(bad, 32 + 16, static_cast<uint32_t>(twin.size())); /* the first image's pixels start at the end */
    ZTEST_CHECK(!x1::parse_texture_twin(bad.data(), bad.size(), view, error));
    ZTEST_CHECK(view.images.empty());

    ZTEST_END();
}
