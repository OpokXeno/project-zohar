/* The texture set twin: a synthetic texture set is built into a twin with a 32-bit window
 * and an indexed window, and the images are compared with the pixels that went in. Then the
 * loaded set itself: which windows its uploads cover, the order of windows, the default
 * windows of a set without a model, and a set embedded in a model file. */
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

    /* ---- A loaded set: which windows its uploads cover ---- */
    {
        x1::TextureSetSource source;
        ZTEST_CHECK(source.load_xtx(file.data(), file.size(), error));
        ZTEST_CHECK_EQ(source.uploads().size(), 2);
        ZTEST_CHECK(source.covers(windows[0]) && source.covers(windows[1]) && source.covers(windows[2]));
        x1::TextureWindow w = windows[0];
        w.base_block = 512; /* nothing was sent there */
        ZTEST_CHECK(!source.covers(w));
        w = windows[0];
        w.height = 200; /* below the picture */
        ZTEST_CHECK(!source.covers(w));
        w = windows[2];
        w.palette_block = 512; /* texels that are there, a palette that is not */
        ZTEST_CHECK(!source.covers(w));
        w = windows[0];
        w.width = 0;
        ZTEST_CHECK(!source.covers(w));
        /* A block with all texture registers at zero states one 32-bit texel at the base. */
        const x1::TextureWindow zero = {0, 0, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 0, 0, 1, 1};
        uint8_t texel[4];
        ZTEST_CHECK(source.covers(zero) && source.decode(zero, texel));
        ZTEST_CHECK_EQ(texel[0] | texel[1] << 8 | texel[2] << 16, labels.pixels[0] & 0xFFFFFF);
    }

    /* ---- The order of the images of a set that models draw from ---- */
    {
        std::vector<x1::TextureWindow> list = {
            {0, 16, x1::kPixelFormatT8, 992, 768, 128, 128, 128},
            {0, 16, x1::kPixelFormatT8, 880, 0, 0, 256, 128},
            {0, 16, x1::kPixelFormatT8, 992, 768, 128, 128, 128}, /* a repeat */
            {0, 8, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 256, 0, 128, 128},
            {0, 16, x1::kPixelFormatT8, 876, 0, 0, 256, 128}, /* the same texels, another palette */
        };
        x1::sort_texture_windows(list);
        ZTEST_CHECK_EQ(list.size(), 4);
        ZTEST_CHECK_EQ(list[0].pixel_format, x1::kPixelFormatCt32);
        ZTEST_CHECK(list[1].palette_block == 876 && list[2].palette_block == 880 && list[3].x == 768);
        ZTEST_CHECK_EQ(x1::find_texture_window(list, list[2]), 2);
        x1::TextureWindow absent = list[2];
        absent.palette_block = 881;
        ZTEST_CHECK_EQ(x1::find_texture_window(list, absent), -1);
    }

    /* ---- The default windows of a set without a model: an indexed sheet of one page with a
     * palette of 256 colors and one of 16 colors ---- */
    {
        x1::TextureMemory sheet_memory;
        for (uint32_t y = 0; y < 64; y++) {
            for (uint32_t x = 0; x < 128; x++) {
                x1::TexelPlace place = x1::place_t8(2, x, y);
                sheet_memory.words()[place.word] |= ((x * 3 + y * 5) & 0xFF) << place.shift;
            }
        }
        TestRect sheet{64, 32, 1, 0, std::vector<uint32_t>(64 * 32)};
        ZTEST_CHECK(sheet_memory.read_ct32(0, 1, 0, 0, 64, 32, sheet.pixels.data()));
        TestRect small{8, 2, 1, 1088 * 64, {}};
        for (uint32_t i = 0; i < 16; i++)
            small.pixels.push_back(0x80000000u | i * 0x101010u);
        colors.vram_offset = 1024 * 64;
        std::vector<uint8_t> sheet_file = build_xtx({sheet, colors, small});
        x1::TextureSetSource source;
        ZTEST_CHECK(source.load_xtx(sheet_file.data(), sheet_file.size(), error));
        std::vector<x1::TextureWindow> defaults;
        std::vector<uint32_t> flags;
        source.default_windows(defaults, flags);
        ZTEST_CHECK_EQ(defaults.size(), 5);
        ZTEST_CHECK_EQ(flags.size(), 5);
        if (defaults.size() == 5) {
            for (int i = 0; i < 3; i++) {
                ZTEST_CHECK_EQ(flags[i], x1::kTextureImageWholeUpload);
                ZTEST_CHECK_EQ(defaults[i].pixel_format, x1::kPixelFormatCt32);
            }
            ZTEST_CHECK(defaults[0].width == 64 && defaults[1].width == 16 && defaults[2].width == 8);
            ZTEST_CHECK_EQ(flags[3], x1::kTextureImageIndexedGuess);
            ZTEST_CHECK(defaults[3].pixel_format == x1::kPixelFormatT8 && defaults[3].buffer_width == 2 &&
                        defaults[3].width == 128 && defaults[3].height == 64 && defaults[3].palette_block == 1024);
            ZTEST_CHECK(defaults[4].pixel_format == x1::kPixelFormatT4 && defaults[4].width == 128 &&
                        defaults[4].height == 128 && defaults[4].palette_block == 1088);
            ZTEST_CHECK(x1::build_texture_twin(source, defaults.data(), flags.data(), defaults.size(), twin, error));
            ZTEST_CHECK(x1::parse_texture_twin(twin.data(), twin.size(), view, error));
            ZTEST_CHECK_EQ(view.images.size(), 5);
            if (view.images.size() == 5) {
                ZTEST_CHECK_EQ(view.images[3].flags, x1::kTextureImageIndexedGuess);
                ZTEST_CHECK_EQ(view.images[0].flags, x1::kTextureImageWholeUpload);
                const x1::TextureTwinImage &indexed = view.images[3];
                int wrong = 0;
                for (uint32_t y = 0; y < 64; y++) {
                    for (uint32_t x = 0; x < 128; x++) {
                        uint32_t i = (x * 3 + y * 5) & 0xFF;
                        const uint8_t *p = indexed.rgba + (static_cast<size_t>(y) * 128 + x) * 4;
                        wrong += p[0] != i || p[1] != 255 - i || p[2] != 0x40 || p[3] != 0x80;
                    }
                }
                ZTEST_CHECK_EQ(wrong, 0);
            }
        }
    }

    /* ---- An embedded set: an 8-bit image and its palette, each sent in its own format ---- */
    {
        std::vector<uint8_t> model(0x100, 0);
        std::memcpy(model.data(), "lex", 4);
        const size_t set_at = model.size();
        put32(model, 0x6C, static_cast<uint32_t>(set_at));
        std::vector<uint8_t> set(0x38, 0);
        put32(set, 0, 2);
        put32(set, 4, 0x30);
        std::memcpy(set.data() + 0x10, "props", 5);
        auto add_image = [&](int n, uint32_t width, uint32_t height, uint32_t format, uint32_t block,
                             const std::vector<uint8_t> &pixels) {
            size_t at = set.size();
            put32(set, 0x30 + n * 4, static_cast<uint32_t>(at));
            set.resize(at + 0x40 + 32, 0);
            put32(set, at, width);
            put32(set, at + 4, height);
            put32(set, at + 8, format);
            put32(set, at + 12, 2);
            put32(set, at + 16, block);
            put32(set, at + 20, static_cast<uint32_t>(32 + pixels.size()));
            std::memcpy(set.data() + at + 0x20, "image", 5);
            set.insert(set.end(), pixels.begin(), pixels.end());
        };
        std::vector<uint8_t> indices, palette_bytes(256 * 4);
        for (uint32_t y = 0; y < 16; y++)
            for (uint32_t x = 0; x < 32; x++)
                indices.push_back(static_cast<uint8_t>(x * 7 + y * 11));
        for (uint32_t i = 0; i < 256; i++) {
            size_t at = x1::csm1_position(i) * 4;
            palette_bytes[at] = static_cast<uint8_t>(i);
            palette_bytes[at + 1] = static_cast<uint8_t>(i ^ 0x55);
            palette_bytes[at + 2] = 0x20;
            palette_bytes[at + 3] = 0x80;
        }
        add_image(0, 32, 16, x1::kPixelFormatT8, 40, indices);
        add_image(1, 16, 16, x1::kPixelFormatCt32, 48, palette_bytes);
        model.insert(model.end(), set.begin(), set.end());
        model.resize(model.size() + 8, 0); /* padding behind the set is not part of it */

        size_t offset = 0, length = 0;
        ZTEST_CHECK(x1::embedded_set_span(model.data(), model.size(), offset, length));
        ZTEST_CHECK_EQ(offset, set_at);
        ZTEST_CHECK_EQ(length, set.size());
        x1::TextureSetSource source;
        ZTEST_CHECK(source.load_embedded(model.data() + offset, length, error));
        ZTEST_CHECK_EQ(source.uploads().size(), 2);
        uint8_t key[16];
        x1::content_key(set.data(), set.size(), key);
        ZTEST_CHECK(std::memcmp(key, source.content_key(), 16) == 0);
        const x1::TextureWindow image = {40, 2, x1::kPixelFormatT8, 48, 0, 0, 32, 16};
        ZTEST_CHECK(source.covers(image));
        x1::TextureWindow elsewhere = image;
        elsewhere.base_block = 0;
        ZTEST_CHECK(!source.covers(elsewhere));
        ZTEST_CHECK(x1::build_texture_twin(source, &image, nullptr, 1, twin, error));
        ZTEST_CHECK(x1::parse_texture_twin(twin.data(), twin.size(), view, error));
        ZTEST_CHECK(std::memcmp(view.content_key, key, 16) == 0);
        ZTEST_CHECK_EQ(view.images.size(), 1);
        if (view.images.size() == 1) {
            int wrong = 0;
            for (uint32_t n = 0; n < 32 * 16; n++) {
                const uint8_t *p = view.images[0].rgba + n * 4;
                wrong += p[0] != indices[n] || p[1] != (indices[n] ^ 0x55) || p[2] != 0x20 || p[3] != 0x80;
            }
            ZTEST_CHECK_EQ(wrong, 0);
        }
        /* A model without a set, and a set cut short. */
        put32(model, 0x6C, 0);
        ZTEST_CHECK(!x1::embedded_set_span(model.data(), model.size(), offset, length));
        put32(model, 0x6C, static_cast<uint32_t>(set_at));
        ZTEST_CHECK(!x1::embedded_set_span(model.data(), set_at + set.size() - 1, offset, length));
        ZTEST_CHECK(!source.load_embedded(set.data(), set.size() - 1, error));
    }

    ZTEST_END();
}
