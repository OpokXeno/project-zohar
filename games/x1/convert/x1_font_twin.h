/* The font twin of Episode I: the shared font twin (engine/zgc_font_twin.h) with the layout of
 * this game's font files, data\font0.tex and data\font1.tex: 256 pairs in the width table, the
 * proportional glyphs from cell 3776 and the strips of small glyphs from cell 4032. */
#ifndef ZOHAR_X1_FONT_TWIN_H
#define ZOHAR_X1_FONT_TWIN_H

#include "engine/zgc_font_twin.h"

namespace x1 {

using namespace zgc;

const uint32_t kFontWidthEntries = 256;
const uint32_t kFontFirstProportionalCell = 3776, kFontFirstSmallCell = 4032;
const FontFileLayout kFontLayout = {kFontWidthEntries, kFontFirstProportionalCell, kFontFirstSmallCell};
const size_t kFontFileSize = 0x78240;

inline bool is_font_file(const uint8_t *data, size_t size, std::string *why = nullptr) {
    return zgc::is_font_file(kFontLayout, data, size, why);
}
inline bool decode_font_sheets(const uint8_t *data, size_t size, std::vector<uint8_t> sheets[kFontSheetCount],
                               std::string &error) {
    return zgc::decode_font_sheets(kFontLayout, data, size, sheets, error);
}
inline bool build_font_twin(const uint8_t *data, size_t size, std::vector<uint8_t> &twin, std::string &error) {
    return zgc::build_font_twin(kFontLayout, data, size, twin, error);
}
inline std::vector<uint8_t> encode_font_file(const std::vector<uint8_t> sheets[kFontSheetCount],
                                             const uint8_t widths[kFontWidthEntries * 2]) {
    return zgc::encode_font_file(kFontLayout, sheets, widths);
}

} // namespace x1

#endif
