#include "x1_gsmem.h"

#include <algorithm>

namespace x1 {

namespace {

/* Every page is 32 blocks of 64 words, and every block is 4 columns of 16 words.
 *
 * Blocks inside a page follow a Z-shaped recursive order. The 32-bit and 8-bit formats have
 * pages 8 blocks wide and 4 high (64 x 32 and 128 x 64 pixels), and the order starts by
 * stepping in x. The 4-bit format shares the page shape of the 16-bit formats, 4 blocks wide
 * and 8 high (128 x 128 pixels), and its order starts by stepping in y. Both orders are the interleaving of the bits of
 * the block coordinates, which is how the tables below are generated. */
struct Tables {
    uint8_t block_wide[4][8];  /* [block y][block x], pages of 8 x 4 blocks */
    uint8_t block_tall[8][4];  /* [block y][block x], pages of 4 x 8 blocks */
    uint8_t column_word[2][8]; /* word inside a column of 8 x 2 32-bit pixels */

    constexpr Tables() : block_wide(), block_tall(), column_word() {
        for (uint32_t by = 0; by < 4; by++)
            for (uint32_t bx = 0; bx < 8; bx++)
                block_wide[by][bx] = static_cast<uint8_t>((bx & 1) | ((by & 1) << 1) | ((bx & 2) << 1) |
                                                          ((by & 2) << 2) | ((bx & 4) << 2));
        for (uint32_t by = 0; by < 8; by++)
            for (uint32_t bx = 0; bx < 4; bx++)
                block_tall[by][bx] = static_cast<uint8_t>((by & 1) | ((bx & 1) << 1) | ((by & 2) << 1) |
                                                          ((bx & 2) << 2) | ((by & 4) << 2));
        /* A column holds two rows of eight 32-bit pixels. Its words run in 2 x 2 groups:
         *    0  1  4  5  8  9 12 13
         *    2  3  6  7 10 11 14 15 */
        for (uint32_t y = 0; y < 2; y++)
            for (uint32_t x = 0; x < 8; x++)
                column_word[y][x] = static_cast<uint8_t>((x & 1) | (y << 1) | ((x >> 1) << 2));
    }
};

constexpr Tables kTables;

/* The indexed formats put four rows in a column, 16 pixels wide for 8 bits and 32 wide for
 * 4 bits. A pixel's word is the one a 32-bit pixel at (x mod 8, y mod 2) would use, and the
 * pixels that share a word take its bytes or nibbles ("lanes") in turn: x / 8 picks a pair
 * of lanes and one more bit picks the lane inside the pair. In some row pairs the two
 * halves of each group of eight pixels trade places. With `lower` = the row is in the lower
 * pair of its column and `odd` = the column is an odd one of its block:
 *
 *   8 bits: the halves trade places when lower,         the lane bit is lower xor odd
 *   4 bits: the halves trade places when lower xor odd, the lane bit is lower
 *
 * The 8-bit result for an even column, as byte numbers inside the column:
 *    0  4 16 20 32 36 48 52    2  6 18 22 34 38 50 54
 *    8 12 24 28 40 44 56 60   10 14 26 30 42 46 58 62
 *   33 37 49 53  1  5 17 21   35 39 51 55  3  7 19 23
 *   41 45 57 61  9 13 25 29   43 47 59 63 11 15 27 31
 * An odd 8-bit column has the same picture with the odd and even bytes exchanged. The 4-bit
 * even column is the same picture in nibbles, 32 pixels wide, and in its odd column the
 * halves trade places in the upper row pair instead of the lower. Both rules were settled against the game's own
 * sheets: only these combinations give unbroken pictures. */
TexelPlace place_in_indexed_block(uint32_t x, uint32_t y, bool four_bit) {
    uint32_t column = y >> 2;
    uint32_t lower = (y >> 1) & 1;
    uint32_t odd = column & 1;
    uint32_t trade = four_bit ? lower ^ odd : lower;
    uint32_t lane_bit = four_bit ? lower : lower ^ odd;
    uint32_t word = kTables.column_word[y & 1][(x & 7) ^ (trade << 2)];
    uint32_t lane = ((x >> 3) << 1) | lane_bit;
    return {column * 16 + word, lane * (four_bit ? 4u : 8u)};
}

uint32_t pages_per_row_indexed(uint32_t buffer_width) {
    return std::max<uint32_t>(1, buffer_width >> 1);
}

} // namespace

TexelPlace place_ct32(uint32_t buffer_width, uint32_t x, uint32_t y) {
    uint32_t page = (y >> 5) * buffer_width + (x >> 6);
    uint32_t block = kTables.block_wide[(y >> 3) & 3][(x >> 3) & 7];
    uint32_t word = ((y >> 1) & 3) * 16 + kTables.column_word[y & 1][x & 7];
    return {(page * 32 + block) * 64 + word, 0};
}

TexelPlace place_t8(uint32_t buffer_width, uint32_t x, uint32_t y) {
    uint32_t page = (y >> 6) * pages_per_row_indexed(buffer_width) + (x >> 7);
    uint32_t block = kTables.block_wide[(y >> 4) & 3][(x >> 4) & 7];
    TexelPlace in = place_in_indexed_block(x & 15, y & 15, false);
    return {(page * 32 + block) * 64 + in.word, in.shift};
}

TexelPlace place_t4(uint32_t buffer_width, uint32_t x, uint32_t y) {
    uint32_t page = (y >> 7) * pages_per_row_indexed(buffer_width) + (x >> 7);
    uint32_t block = kTables.block_tall[(y >> 4) & 7][(x >> 5) & 3];
    TexelPlace in = place_in_indexed_block(x & 31, y & 15, true);
    return {(page * 32 + block) * 64 + in.word, in.shift};
}

TextureMemory::TextureMemory(size_t word_count) : words_(word_count, 0) {}

void TextureMemory::clear() {
    std::fill(words_.begin(), words_.end(), 0u);
}

bool TextureMemory::write_rect_ct32(uint32_t base_word_offset, uint32_t buffer_width, uint32_t width, uint32_t height,
                                    const uint32_t *pixels) {
    if (base_word_offset % kWordsPerBlock != 0 || buffer_width == 0)
        return false;
    bool inside = true;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            uint64_t at = static_cast<uint64_t>(base_word_offset) + place_ct32(buffer_width, x, y).word;
            if (at < words_.size())
                words_[at] = pixels[static_cast<size_t>(y) * width + x];
            else
                inside = false;
        }
    }
    return inside;
}

bool TextureMemory::read_ct32(uint32_t tbp_block, uint32_t tbw, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              uint32_t *out) const {
    bool inside = true;
    uint64_t base = static_cast<uint64_t>(tbp_block) * kWordsPerBlock;
    for (uint32_t j = 0; j < h; j++) {
        for (uint32_t i = 0; i < w; i++) {
            uint64_t at = base + place_ct32(tbw, x + i, y + j).word;
            uint32_t value = 0;
            if (at < words_.size())
                value = words_[at];
            else
                inside = false;
            *out++ = value;
        }
    }
    return inside;
}

bool TextureMemory::read_t8(uint32_t tbp_block, uint32_t tbw, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            uint8_t *out) const {
    bool inside = true;
    uint64_t base = static_cast<uint64_t>(tbp_block) * kWordsPerBlock;
    for (uint32_t j = 0; j < h; j++) {
        for (uint32_t i = 0; i < w; i++) {
            TexelPlace p = place_t8(tbw, x + i, y + j);
            uint64_t at = base + p.word;
            uint8_t value = 0;
            if (at < words_.size())
                value = static_cast<uint8_t>(words_[at] >> p.shift);
            else
                inside = false;
            *out++ = value;
        }
    }
    return inside;
}

bool TextureMemory::read_t4(uint32_t tbp_block, uint32_t tbw, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            uint8_t *out) const {
    bool inside = true;
    uint64_t base = static_cast<uint64_t>(tbp_block) * kWordsPerBlock;
    for (uint32_t j = 0; j < h; j++) {
        for (uint32_t i = 0; i < w; i++) {
            TexelPlace p = place_t4(tbw, x + i, y + j);
            uint64_t at = base + p.word;
            uint8_t value = 0;
            if (at < words_.size())
                value = static_cast<uint8_t>((words_[at] >> p.shift) & 15u);
            else
                inside = false;
            *out++ = value;
        }
    }
    return inside;
}

bool TextureMemory::read_palette(uint32_t cbp_block, bool four_bit, uint32_t out[256]) const {
    std::fill(out, out + 256, 0u);
    if (four_bit) {
        uint32_t colors[16];
        bool inside = read_ct32(cbp_block, 1, 0, 0, 8, 2, colors);
        std::copy(colors, colors + 16, out);
        return inside;
    }
    uint32_t colors[256];
    bool inside = read_ct32(cbp_block, 1, 0, 0, 16, 16, colors);
    for (uint32_t i = 0; i < 256; i++)
        out[i] = colors[csm1_position(i)];
    return inside;
}

void decode_ct32(const uint32_t *pixels, size_t count, uint8_t *rgba) {
    for (size_t i = 0; i < count; i++) {
        uint32_t c = pixels[i];
        rgba[i * 4 + 0] = static_cast<uint8_t>(c);
        rgba[i * 4 + 1] = static_cast<uint8_t>(c >> 8);
        rgba[i * 4 + 2] = static_cast<uint8_t>(c >> 16);
        rgba[i * 4 + 3] = static_cast<uint8_t>(c >> 24);
    }
}

void decode_indexed(const uint8_t *indices, size_t count, const uint32_t palette[256], uint8_t *rgba) {
    for (size_t i = 0; i < count; i++)
        decode_ct32(&palette[indices[i]], 1, rgba + i * 4);
}

void alpha_to_full_scale(uint8_t *rgba, size_t count) {
    for (size_t i = 0; i < count; i++) {
        uint32_t a = rgba[i * 4 + 3] * 255u / 128u;
        rgba[i * 4 + 3] = static_cast<uint8_t>(std::min(a, 255u));
    }
}

} // namespace x1
