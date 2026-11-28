/* The font twin of Episode I: the shared font twin (engine/zgc_font_twin.h) with the layout of
 * this game's font files, data\font0.tex and data\font1.tex: the proportional glyphs from cell
 * 3776 and the strips of small glyphs from cell 4032. The width table of the North American
 * release has 256 pairs, that of the Japanese release 96: its proportional glyphs are only the
 * Latin letters, digits and a few signs of the kanji rows 0xA1, 0xA3 and 0xA7. A font file is
 * told by its size. */
#ifndef ZOHAR_X1_FONT_TWIN_H
#define ZOHAR_X1_FONT_TWIN_H

#include "engine/zgc_font_twin.h"

namespace x1 {

using namespace zgc;

const uint32_t kFontWidthEntries = 256;
const uint32_t kFontFirstProportionalCell = 3776, kFontFirstSmallCell = 4032;
const FontFileLayout kFontLayout = {kFontWidthEntries, kFontFirstProportionalCell, kFontFirstSmallCell};
const size_t kFontFileSize = 0x78240;
const uint32_t kFontWidthEntriesJapan = 96;
const FontFileLayout kFontLayoutJapan = {kFontWidthEntriesJapan, kFontFirstProportionalCell, kFontFirstSmallCell};
const size_t kFontFileSizeJapan = 0x78100;

/* The layout of a font file of this size, null for a size of neither release. */
inline const FontFileLayout *font_layout(size_t size) {
    if (size == kFontFileSize)
        return &kFontLayout;
    if (size == kFontFileSizeJapan)
        return &kFontLayoutJapan;
    return nullptr;
}

inline bool is_font_file(const uint8_t *data, size_t size, std::string *why = nullptr) {
    return zgc::is_font_file(kFontLayout, data, size, why);
}
inline bool decode_font_sheets(const uint8_t *data, size_t size, std::vector<uint8_t> sheets[kFontSheetCount],
                               std::string &error) {
    return zgc::decode_font_sheets(kFontLayout, data, size, sheets, error);
}
inline bool build_font_twin(const uint8_t *data, size_t size, std::vector<uint8_t> &twin, std::string &error) {
    const FontFileLayout *layout = font_layout(size);
    return zgc::build_font_twin(layout ? *layout : kFontLayout, data, size, twin, error);
}
inline std::vector<uint8_t> encode_font_file(const std::vector<uint8_t> sheets[kFontSheetCount],
                                             const uint8_t widths[kFontWidthEntries * 2]) {
    return zgc::encode_font_file(kFontLayout, sheets, widths);
}

} // namespace x1

#endif
