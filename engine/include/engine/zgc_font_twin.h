/* The font twin: the glyph sheets of a font file of the games, decoded for the renderer.
 *
 * A font file is two upload packets and a table:
 *
 *   0x00000  32 bytes   packet header (three empty transfer codes, a direct transfer of
 *                       15,361 quadwords, an image tag of 15,360 quadwords)
 *   0x00020  245,760    upload block 0: 320 x 192 pixels of 32 bits
 *   0x3C020  32 bytes   packet header, the same
 *   0x3C040  245,760    upload block 1: 320 x 192 pixels of 32 bits
 *   0x78040  2 per glyph  pairs (left, right): the inked columns of the proportional glyphs.
 *                       Episode I has 256 pairs, Episode II 384
 *
 * The console sampled each upload block as a 4-bit indexed texture 640 x 768 with a buffer
 * width of 640. A 4-bit texel holds two pixels of two bits, each of another sheet, and one of
 * two 16-color palettes made one of them visible: the first palette maps index i to grey
 * level i & 3, the second to grey level i >> 2. The two blocks therefore hold four sheets:
 *
 *   sheet 0  block 0, low two bits      sheet 1  block 0, high two bits
 *   sheet 2  block 1, low two bits      sheet 3  block 1, high two bits
 *
 * which is the number the drawing code formed from its two attribute bits (bit 1 the block,
 * bit 0 the palette). The builder performs the uploads into the model of the texture memory,
 * reads them back as 4-bit texels and resolves them through the two palettes, uploaded the
 * same way from the colors of the game's palette packet. The run time never sees any of this.
 *
 * Twin layout, version 1. All values little-endian.
 *
 *   +0   u32     magic "ZFN1"
 *   +4   u32     version
 *   +8   u8[16]  content key: XXH3-128 of the whole font file, canonical form
 *   +24  u32     size of the twin in bytes
 *   +28  u16     sheet count (4)
 *   +30  u16     sheet width in pixels (640)
 *   +32  u16     sheet height in pixels (768)
 *   +34  u16     cell width (20)
 *   +36  u16     cell height (24)
 *   +38  u16     cells per row of a sheet (32)
 *   +40  u16     cell rows of a sheet (32)
 *   +42  u16     size of a small glyph (8): the last cell rows of the last sheet hold strips of
 *                small square glyphs that the game addresses by pixel
 *   +44  u16     first cell of the proportional block (3776)
 *   +46  u16     first cell of the small glyph strips (4032)
 *   +48  u32     offset of the width table
 *   +52  u32     entries of the width table (256)
 *   +56  u32     offset of sheet 0. The sheets follow each other without gaps
 *   +60  u32     reserved, zero
 *   width table: per proportional slot two bytes, the first and the last inked column of the
 *                glyph inside its cell, copied from the font file
 *   sheets:      sheet width * sheet height bytes each, row by row from the top. One byte of
 *                coverage per pixel: the four grey levels spread to 0, 85, 170 and 255
 *
 * Cell n lies on sheet n / (cells per row * cell rows), at column n % cells per row and row
 * (n / cells per row) % cell rows of that sheet, so its top left pixel is (column * cell width,
 * row * cell height). The original palettes gave grey level g the color (85 g, 85 g, 85 g)
 * with alpha 128 on the original scale, and level 0 no color and alpha 0. */
#ifndef ZOHAR_ZGC_FONT_TWIN_H
#define ZOHAR_ZGC_FONT_TWIN_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

const uint32_t kFontTwinMagic = 0x314E465Au; /* "ZFN1" */
const uint32_t kFontTwinVersion = 1;
const size_t kFontTwinHeaderSize = 64;

/* The font file. */
const size_t kFontPacketHeaderSize = 0x20;
const size_t kFontBlockOffset[2] = {0x00020, 0x3C040};
const uint32_t kFontBlockWidth = 320, kFontBlockHeight = 192;
const size_t kFontWidthTableOffset = 0x78040;

/* What differs between the games: how many pairs the width table has, and where the drawing
 * code of the game finds the proportional glyphs and the strips of small glyphs, as cell
 * numbers. The twin carries the two cell numbers for tools. */
struct FontFileLayout {
    uint32_t width_entries;
    uint32_t first_proportional_cell;
    uint32_t first_small_cell;
    size_t file_size() const { return kFontWidthTableOffset + static_cast<size_t>(width_entries) * 2; }
};

/* The sheets. */
const uint32_t kFontSheetCount = 4;
const uint32_t kFontSheetWidth = 640, kFontSheetHeight = 768;
const uint32_t kFontCellWidth = 20, kFontCellHeight = 24;
const uint32_t kFontCellsPerRow = 32, kFontCellRows = 32;
const uint32_t kFontSmallGlyph = 8;

/* A twin read back. The pointers reach into the twin's bytes. */
struct FontTwinView {
    uint32_t version = 0;
    uint8_t content_key[16] = {};
    uint32_t sheet_count = 0, sheet_width = 0, sheet_height = 0;
    uint32_t cell_width = 0, cell_height = 0, cells_per_row = 0, cell_rows = 0;
    uint32_t small_glyph = 0, first_proportional_cell = 0, first_small_cell = 0;
    uint32_t width_entries = 0;
    const uint8_t *widths = nullptr; /* width_entries pairs */
    const uint8_t *sheets = nullptr; /* sheet_count sheets */

    const uint8_t *sheet(uint32_t index) const {
        return sheets + static_cast<size_t>(index) * sheet_width * sheet_height;
    }
    uint32_t cell_count() const { return sheet_count * cells_per_row * cell_rows; }
    /* Where a cell is. False for a cell the twin does not have. */
    bool cell_rect(uint32_t cell, uint32_t &sheet_index, uint32_t &x, uint32_t &y) const;
};

/* The content key of an asset whose span is all its bytes. */
void content_key(const void *data, size_t size, uint8_t out[16]);

/* True when the bytes have the size and the two packet headers of a font file. */
bool is_font_file(const FontFileLayout &layout, const uint8_t *data, size_t size, std::string *why = nullptr);

/* Decodes the four sheets of a font file: 640 * 768 bytes of coverage each. */
bool decode_font_sheets(const FontFileLayout &layout, const uint8_t *data, size_t size,
                        std::vector<uint8_t> sheets[kFontSheetCount], std::string &error);

/* Builds the twin of a font file. The content key is computed from the bytes given. */
bool build_font_twin(const FontFileLayout &layout, const uint8_t *data, size_t size, std::vector<uint8_t> &twin,
                     std::string &error);

/* Writes a twin from four decoded coverage sheets (kFontSheetWidth * kFontSheetHeight bytes each)
 * and a width table of layout.width_entries pairs: for a game whose font file has another form
 * than the one above (Episode III), and by build_font_twin. */
void assemble_font_twin(const FontFileLayout &layout, const uint8_t content_key[16],
                        const std::vector<uint8_t> sheets[kFontSheetCount], const uint8_t *widths,
                        std::vector<uint8_t> &twin);

/* Checks a twin and gives access to its parts. */
bool parse_font_twin(const uint8_t *twin, size_t size, FontTwinView &view, std::string &error);

/* The reverse of the decoding, for tests and tools: arranges four coverage sheets and a width
 * table as a font file. Coverage is rounded to the nearest of the four grey levels. */
std::vector<uint8_t> encode_font_file(const FontFileLayout &layout, const std::vector<uint8_t> sheets[kFontSheetCount],
                                      const uint8_t *widths);

} // namespace zgc

#endif
