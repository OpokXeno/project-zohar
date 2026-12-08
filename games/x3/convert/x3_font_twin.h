/* The font files of Episode III (mnu\us\font0.bin and font1.bin) and their twins.
 *
 * A font file has no header. It is three blocks at fixed offsets:
 *
 *   0x00000  1,024 glyph images of 20 x 24 bytes, one byte per texel, rows from the top. Each
 *            byte holds four pictures of two bits: bits 0 and 1 belong to plane 0, bits 2 and 3
 *            to plane 1 and so on. Each 2-bit value is an ink level from 0 to 3. The glyph
 *            index n is image n & 1023 of plane n >> 10
 *   0x78000  512 pairs: the first and the last inked column of the proportional pictures
 *   0x78400  the mark sheet: 512 x 32 pixels of one bit, 64 bytes per row, bit 7 leftmost,
 *            256 marks of 8 x 8 (mark c at column c & 63, row c >> 6)
 *   0x78C00  the end
 *
 * The twin is the shared one (engine/zgc_font_twin.h). Sheet p is plane p: cell n of a sheet is
 * image n of the plane, so the cell number of the twin is the glyph index of the game. The
 * proportional pictures start at cell 576, as in Episode II. The mark sheet goes into cell rows
 * 30 and 31 of sheet 0, which plane 0 leaves empty (images 960 to 1023): mark c lies at pixel
 * ((c & 63) * 8, 720 + (c >> 6) * 8). The width table keeps all 512 pairs. */
#ifndef ZOHAR_X3_FONT_TWIN_H
#define ZOHAR_X3_FONT_TWIN_H

#include "engine/zgc_font_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x3 {

const size_t kFontFileSize = 0x78C00;
const size_t kFontImageSize = 20 * 24;
const uint32_t kFontImages = 1024;
const size_t kFontSpanTableOffset = 0x78000;
const size_t kFontMarkSheetOffset = 0x78400;
const uint32_t kFontMarkSheetWidth = 512, kFontMarkSheetHeight = 32;

/* The layout of the twin: 512 pairs of widths, the proportional pictures from cell 576 and the
 * marks from cell 960, cell row 30 of the first sheet. */
const zgc::FontFileLayout kFontLayout = {512, 576, 960};

/* Decodes the four planes and the mark sheet into the four sheets of the twin. */
bool decode_font_sheets(const uint8_t *data, size_t size, std::vector<uint8_t> sheets[zgc::kFontSheetCount],
                        std::string &why);

/* Builds the twin of a font file. The content key is that of the bytes given. */
bool build_font_twin(const uint8_t *data, size_t size, std::vector<uint8_t> &twin, std::string &why);

} // namespace x3

#endif
