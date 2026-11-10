/* The model of the texture memory and the texture set parser. */
#include "x1_gsmem.h"
#include "x1_xtx.h"
#include "ztest.h"

#include <algorithm>
#include <cstdint>
#include <vector>

using x1::TexelPlace;
using x1::TextureMemory;

/* The layout written out by hand, apart from the generated tables of the model. */
static const uint8_t kBlockOrderWide[4][8] = {
    {0, 1, 4, 5, 16, 17, 20, 21},
    {2, 3, 6, 7, 18, 19, 22, 23},
    {8, 9, 12, 13, 24, 25, 28, 29},
    {10, 11, 14, 15, 26, 27, 30, 31},
};
static const uint8_t kBlockOrderTall[8][4] = {
    {0, 2, 8, 10},    {1, 3, 9, 11},    {4, 6, 12, 14},   {5, 7, 13, 15},
    {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31},
};
/* Bytes of an even 8-bit column, 16 x 4 pixels. An odd column has its row pairs exchanged
 * and takes the other byte of each pair. */
static const uint8_t kColumnBytes8[4][16] = {
    {0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54},
    {8, 12, 24, 28, 40, 44, 56, 60, 10, 14, 26, 30, 42, 46, 58, 62},
    {33, 37, 49, 53, 1, 5, 17, 21, 35, 39, 51, 55, 3, 7, 19, 23},
    {41, 45, 57, 61, 9, 13, 25, 29, 43, 47, 59, 63, 11, 15, 27, 31},
};

static uint32_t noise(uint32_t &state) {
    state = state * 1664525u + 1013904223u;
    return state ^ (state >> 15);
}

/* The write path of the 8-bit format, built from the hand-written tables only. */
static void write_t8(TextureMemory &memory, uint32_t tbp_block, uint32_t tbw, uint32_t width, uint32_t height,
                     const uint8_t *pixels) {
    uint8_t *bytes = reinterpret_cast<uint8_t *>(memory.words());
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint32_t page = (y / 64) * (tbw / 2) + x / 128;
            uint32_t block = kBlockOrderWide[(y % 64) / 16][(x % 128) / 16];
            uint32_t column = (y % 16) / 4;
            uint32_t byte = column & 1 ? kColumnBytes8[(y % 4) ^ 2][x % 16] ^ 1u : kColumnBytes8[y % 4][x % 16];
            size_t at = (static_cast<size_t>(tbp_block) + page * 32 + block) * 256 + column * 64 + byte;
            /* The memory is little-endian words, as is every machine this test runs on. */
            bytes[at] = pixels[y * width + x];
        }
    }
}

/* Every pixel of a page must have its own place, and the places must fill the page. */
template <typename Place>
static void check_page_bijection(Place place, uint32_t width, uint32_t height, uint32_t bits) {
    const uint32_t page_bits = 8192 * 8;
    std::vector<uint8_t> used(page_bits / bits, 0);
    uint32_t collisions = 0, outside = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            TexelPlace p = place(x, y);
            uint32_t unit = (p.word * 32 + p.shift) / bits;
            if (p.shift % bits != 0 || p.shift >= 32 || unit >= used.size())
                outside++;
            else if (used[unit]++)
                collisions++;
        }
    }
    ZTEST_CHECK_EQ(width * height, used.size());
    ZTEST_CHECK_EQ(outside, 0);
    ZTEST_CHECK_EQ(collisions, 0);
    ZTEST_CHECK_EQ(std::count(used.begin(), used.end(), 1), static_cast<long long>(used.size()));
}

static void test_bijection() {
    check_page_bijection([](uint32_t x, uint32_t y) { return x1::place_ct32(8, x, y); }, 64, 32, 32);
    check_page_bijection([](uint32_t x, uint32_t y) { return x1::place_t8(16, x, y); }, 128, 64, 8);
    check_page_bijection([](uint32_t x, uint32_t y) { return x1::place_t4(16, x, y); }, 128, 128, 4);
    /* The next page to the right and the next row of pages start where they should. */
    ZTEST_CHECK_EQ(x1::place_ct32(8, 64, 0).word, 2048);
    ZTEST_CHECK_EQ(x1::place_ct32(8, 0, 32).word, 8 * 2048);
    ZTEST_CHECK_EQ(x1::place_t8(16, 128, 0).word, 2048);
    ZTEST_CHECK_EQ(x1::place_t8(16, 0, 64).word, 8 * 2048);
    ZTEST_CHECK_EQ(x1::place_t4(16, 128, 0).word, 2048);
    ZTEST_CHECK_EQ(x1::place_t4(16, 0, 128).word, 8 * 2048);
}

static void test_tables() {
    uint32_t wrong = 0;
    for (uint32_t by = 0; by < 4; by++)
        for (uint32_t bx = 0; bx < 8; bx++) {
            wrong += x1::place_ct32(8, bx * 8, by * 8).word != kBlockOrderWide[by][bx] * 64u;
            wrong += x1::place_t8(16, bx * 16, by * 16).word != kBlockOrderWide[by][bx] * 64u;
        }
    for (uint32_t by = 0; by < 8; by++)
        for (uint32_t bx = 0; bx < 4; bx++)
            wrong += x1::place_t4(16, bx * 32, by * 16).word != kBlockOrderTall[by][bx] * 64u;
    ZTEST_CHECK_EQ(wrong, 0);

    /* A 32-bit block: four columns of 8 x 2 pixels whose words run in 2 x 2 groups. */
    static const uint8_t column32[2][8] = {{0, 1, 4, 5, 8, 9, 12, 13}, {2, 3, 6, 7, 10, 11, 14, 15}};
    wrong = 0;
    for (uint32_t y = 0; y < 8; y++)
        for (uint32_t x = 0; x < 8; x++)
            wrong += x1::place_ct32(8, x, y).word != (y / 2) * 16u + column32[y % 2][x];
    ZTEST_CHECK_EQ(wrong, 0);

    /* An 8-bit block against the hand-written column. */
    wrong = 0;
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++) {
            TexelPlace p = x1::place_t8(16, x, y);
            uint32_t byte =
                (y / 4) * 64u + ((y / 4) & 1 ? kColumnBytes8[(y % 4) ^ 2][x] ^ 1u : kColumnBytes8[y % 4][x]);
            wrong += p.word * 4 + p.shift / 8 != byte;
        }
    ZTEST_CHECK_EQ(wrong, 0);

    /* A 4-bit block: eight pixels share a word, the nibble pair comes from x / 8 and the
     * nibble inside the pair from the row pair. The halves of a group of eight trade
     * places in the lower rows of even columns and in the upper rows of odd columns. */
    wrong = 0;
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 32; x++) {
            TexelPlace p = x1::place_t4(16, x, y);
            uint32_t column = y / 4, lower = (y % 4) / 2;
            uint32_t trade = lower != (column & 1) ? 4 : 0;
            uint32_t nibble = column32[y % 2][(x % 8) ^ trade] * 8u + (x / 8) * 2 + lower;
            wrong += p.word * 8 + p.shift / 4 != column * 128u + nibble;
        }
    ZTEST_CHECK_EQ(wrong, 0);
}

/* A 512 x 128 upload of 32-bit pixels is a 1024 x 256 image of 8-bit pixels. */
static void test_sheet() {
    std::vector<uint32_t> rect(512 * 128);
    uint32_t state = 7;
    for (uint32_t &p : rect)
        p = noise(state);
    TextureMemory memory;
    ZTEST_CHECK(memory.write_rect_ct32(0, 8, 512, 128, rect.data()));
    std::vector<uint32_t> back(rect.size());
    ZTEST_CHECK(memory.read_ct32(0, 8, 0, 0, 512, 128, back.data()));
    ZTEST_CHECK(back == rect);
    /* 32 pages are filled and nothing after them. */
    ZTEST_CHECK_EQ(std::count(memory.words() + 65536, memory.words() + memory.word_count(), 0u), 65536);

    std::vector<uint8_t> as8(1024 * 256);
    ZTEST_CHECK(memory.read_t8(0, 16, 0, 0, 1024, 256, as8.data()));
    std::vector<uint8_t> rect_bytes(reinterpret_cast<const uint8_t *>(rect.data()),
                                    reinterpret_cast<const uint8_t *>(rect.data()) + rect.size() * 4);
    ZTEST_CHECK_EQ(as8.size(), rect_bytes.size());
    ZTEST_CHECK(as8 != rect_bytes);
    std::sort(as8.begin(), as8.end());
    std::sort(rect_bytes.begin(), rect_bytes.end());
    ZTEST_CHECK(as8 == rect_bytes);

    /* The same memory as 4-bit pixels is 1024 x 512 and holds every nibble once. */
    std::vector<uint8_t> as4(1024 * 512);
    ZTEST_CHECK(memory.read_t4(0, 16, 0, 0, 1024, 512, as4.data()));
    long long histogram4[16] = {}, histogram32[16] = {};
    for (uint8_t v : as4)
        histogram4[v & 15]++;
    for (uint32_t p : rect)
        for (int n = 0; n < 8; n++)
            histogram32[(p >> (4 * n)) & 15]++;
    ZTEST_CHECK(std::equal(histogram4, histogram4 + 16, histogram32));

    /* A window is the same as the matching part of the whole image. */
    std::vector<uint8_t> whole(1024 * 256), window(100 * 50);
    memory.read_t8(0, 16, 0, 0, 1024, 256, whole.data());
    ZTEST_CHECK(memory.read_t8(0, 16, 700, 130, 100, 50, window.data()));
    bool same = true;
    for (uint32_t y = 0; y < 50; y++)
        same &= std::equal(&window[y * 100], &window[y * 100] + 100, &whole[(130 + y) * 1024 + 700]);
    ZTEST_CHECK(same);

    /* Reading and writing outside the memory is reported and harmless. */
    ZTEST_CHECK(!memory.read_t8(0, 16, 0, 256, 1024, 257, std::vector<uint8_t>(1024 * 257).data()));
    TextureMemory small(2048);
    ZTEST_CHECK(small.write_rect_ct32(0, 8, 64, 32, rect.data()));
    ZTEST_CHECK(!small.write_rect_ct32(0, 8, 65, 32, rect.data()));
    ZTEST_CHECK(!small.write_rect_ct32(32, 8, 8, 8, rect.data()));
}

/* The 8-bit arrangement against a write path that shares nothing with the read tables. */
static void test_t8_cross_check() {
    std::vector<uint8_t> picture(1024 * 256);
    uint32_t state = 99;
    for (uint8_t &p : picture)
        p = static_cast<uint8_t>(noise(state));
    TextureMemory first;
    write_t8(first, 0, 16, 1024, 256, picture.data());

    /* What a converter would store in a file: the memory as a 512 x 128 rectangle. */
    std::vector<uint32_t> rect(512 * 128);
    ZTEST_CHECK(first.read_ct32(0, 8, 0, 0, 512, 128, rect.data()));
    TextureMemory second;
    ZTEST_CHECK(second.write_rect_ct32(0, 8, 512, 128, rect.data()));
    ZTEST_CHECK(std::equal(first.words(), first.words() + first.word_count(), second.words()));
    std::vector<uint8_t> back(picture.size());
    ZTEST_CHECK(second.read_t8(0, 16, 0, 0, 1024, 256, back.data()));
    ZTEST_CHECK(back == picture);

    /* A sheet of buffer width 4 at a base that is not zero. */
    TextureMemory third;
    write_t8(third, 512, 8, 512, 512, picture.data());
    std::vector<uint8_t> back512(512 * 512);
    ZTEST_CHECK(third.read_t8(512, 8, 0, 0, 512, 512, back512.data()));
    ZTEST_CHECK(std::equal(back512.begin(), back512.end(), picture.begin()));
    ZTEST_CHECK_EQ(std::count(third.words(), third.words() + 512 * 64, 0u), 512 * 64);
}

static void test_palette() {
    ZTEST_CHECK_EQ(x1::csm1_position(0), 0);
    ZTEST_CHECK_EQ(x1::csm1_position(7), 7);
    ZTEST_CHECK_EQ(x1::csm1_position(8), 16);
    ZTEST_CHECK_EQ(x1::csm1_position(16), 8);
    ZTEST_CHECK_EQ(x1::csm1_position(24), 24);
    ZTEST_CHECK_EQ(x1::csm1_position(0xEF), 0xF7);
    bool involution = true;
    for (uint32_t i = 0; i < 256; i++)
        involution &= x1::csm1_position(x1::csm1_position(i)) == i;
    ZTEST_CHECK(involution);

    /* A 16 x 16 palette rectangle at block 992 whose colors say where they are. */
    uint32_t stored[256];
    for (uint32_t i = 0; i < 256; i++)
        stored[i] = 0x80000000u | i;
    TextureMemory memory;
    ZTEST_CHECK(memory.write_rect_ct32(992 * 64, 8, 16, 16, stored));
    uint32_t palette[256];
    ZTEST_CHECK(memory.read_palette(992, false, palette));
    ZTEST_CHECK_EQ(palette[0] & 0xFF, 0);
    ZTEST_CHECK_EQ(palette[8] & 0xFF, 16); /* second row of the area */
    ZTEST_CHECK_EQ(palette[16] & 0xFF, 8); /* right half of the first row */
    ZTEST_CHECK_EQ(palette[31] & 0xFF, 31);
    ZTEST_CHECK_EQ(palette[0x48] & 0xFF, 0x50);
    bool swapped = true;
    for (uint32_t i = 0; i < 256; i++)
        swapped &= palette[i] == stored[x1::csm1_position(i)];
    ZTEST_CHECK(swapped);

    /* Sixteen colors in an 8 x 2 rectangle are in plain order. */
    TextureMemory memory4;
    ZTEST_CHECK(memory4.write_rect_ct32(64 * 64, 8, 8, 2, stored));
    ZTEST_CHECK(memory4.read_palette(64, true, palette));
    bool plain = true;
    for (uint32_t i = 0; i < 256; i++)
        plain &= palette[i] == (i < 16 ? stored[i] : 0u);
    ZTEST_CHECK(plain);

    /* Decoding keeps alpha on the original scale and the rescale makes 128 opaque. */
    const uint8_t indices[3] = {8, 16, 0};
    uint32_t colors[256] = {};
    colors[0] = 0x00102030u;
    colors[8] = 0x80112233u;
    colors[16] = 0xFF445566u;
    uint8_t rgba[12];
    x1::decode_indexed(indices, 3, colors, rgba);
    const uint8_t expected[12] = {0x33, 0x22, 0x11, 0x80, 0x66, 0x55, 0x44, 0xFF, 0x30, 0x20, 0x10, 0x00};
    ZTEST_CHECK(std::equal(rgba, rgba + 12, expected));
    x1::alpha_to_full_scale(rgba, 3);
    ZTEST_CHECK_EQ(rgba[3], 255);
    ZTEST_CHECK_EQ(rgba[7], 255);
    ZTEST_CHECK_EQ(rgba[11], 0);
    uint8_t half[4] = {1, 2, 3, 64};
    x1::alpha_to_full_scale(half, 1);
    ZTEST_CHECK_EQ(half[3], 127);
    ZTEST_CHECK_EQ(half[0], 1);
}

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

static void test_xtx() {
    /* A 128 x 64 picture of 8-bit pixels is one page, a 64 x 32 rectangle. Its palette is a
     * second rectangle whose buffer width is left to be worked out. */
    std::vector<uint8_t> picture(128 * 64);
    uint32_t state = 5;
    for (uint8_t &p : picture)
        p = static_cast<uint8_t>(noise(state));
    TextureMemory source;
    write_t8(source, 0, 2, 128, 64, picture.data());
    TestRect sheet{64, 32, 8, 0, std::vector<uint32_t>(64 * 32)};
    source.read_ct32(0, 8, 0, 0, 64, 32, sheet.pixels.data());
    TestRect colors{16, 16, 0, 4096, std::vector<uint32_t>(256)};
    for (uint32_t i = 0; i < 256; i++)
        colors.pixels[i] = 0x80000000u | (i * 0x010203u);
    std::vector<uint8_t> file = build_xtx({sheet, colors});

    x1::XtxFile xtx;
    ZTEST_CHECK(xtx.parse(file.data(), file.size()));
    ZTEST_CHECK_EQ(xtx.rects().size(), 2);
    if (xtx.rects().size() == 2) {
        const x1::XtxRect &a = xtx.rects()[0], &b = xtx.rects()[1];
        ZTEST_CHECK_EQ(a.width, 64);
        ZTEST_CHECK_EQ(a.height, 32);
        ZTEST_CHECK_EQ(a.buffer_width, 8);
        ZTEST_CHECK_EQ(a.vram_offset, 0);
        ZTEST_CHECK_EQ(a.data_quadwords, 64 * 32 / 4 + 2);
        ZTEST_CHECK_EQ(a.data_offset, 0x40);
        ZTEST_CHECK(a.pixels == sheet.pixels);
        ZTEST_CHECK_EQ(b.width, 16);
        ZTEST_CHECK_EQ(b.stored_buffer_width, 0);
        ZTEST_CHECK_EQ(b.buffer_width, 1);
        ZTEST_CHECK_EQ(b.vram_offset, 4096);
        ZTEST_CHECK_EQ(b.data_offset, 0x40 + 0x2020);
    }
    TextureMemory memory;
    ZTEST_CHECK(xtx.load_into(memory));
    std::vector<uint8_t> back(picture.size());
    ZTEST_CHECK(memory.read_t8(0, 2, 0, 0, 128, 64, back.data()));
    ZTEST_CHECK(back == picture);
    uint32_t palette[256];
    ZTEST_CHECK(memory.read_palette(64, false, palette));
    ZTEST_CHECK_EQ(palette[8], colors.pixels[16]);
    ZTEST_CHECK_EQ(palette[200], colors.pixels[x1::csm1_position(200)]);
    TextureMemory small(4096);
    ZTEST_CHECK(!xtx.load_into(small));

    /* Damaged files. */
    std::vector<uint8_t> bad = file;
    bad[1] = 'Z';
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    ZTEST_CHECK(xtx.rects().empty());
    ZTEST_CHECK(!xtx.error().empty());
    bad = file;
    put32(bad, 4, static_cast<uint32_t>(file.size()) + 16); /* a size that is not the file's */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    ZTEST_CHECK(!xtx.parse(file.data(), file.size() - 16)); /* cut short */
    ZTEST_CHECK(!xtx.parse(file.data(), 8));
    ZTEST_CHECK(!xtx.parse(file.data(), 0));
    bad = file;
    put32(bad, 8, 0x0FFFFFFF); /* a table that runs past the end */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 12, 0xFFFFFFF0u); /* a table that is nowhere */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 16 + 20 + 16, static_cast<uint32_t>(file.size()) - 16); /* rectangle outside the file */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 16 + 20 + 16, 0xFFFFFFF0u);
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 16 + 12, 0xFFFFFFFFu); /* a packet length that wraps */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put16(bad, 16 + 4, 64); /* more pixels than the packet holds */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put16(bad, 16, 0); /* no width */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 16 + 8, 100); /* not on a block */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    bad[0x40 + 15] = 0; /* no transfer header */
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    bad = file;
    put32(bad, 0x40 + 20, 0);
    ZTEST_CHECK(!xtx.parse(bad.data(), bad.size()));
    /* A sound file parses again after the failures. */
    ZTEST_CHECK(xtx.parse(file.data(), file.size()));
    ZTEST_CHECK(xtx.error().empty());
}

int main() {
    test_bijection();
    test_tables();
    test_sheet();
    test_t8_cross_check();
    test_palette();
    test_xtx();
    ZTEST_END();
}
