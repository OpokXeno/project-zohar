#include "x3_font_twin.h"

namespace x3 {

bool decode_font_sheets(const uint8_t *data, size_t size, std::vector<uint8_t> sheets[zgc::kFontSheetCount],
                        std::string &why) {
    if (size != kFontFileSize) {
        why = "the size is not that of a font file";
        return false;
    }
    const size_t sheet_bytes = static_cast<size_t>(zgc::kFontSheetWidth) * zgc::kFontSheetHeight;
    for (uint32_t s = 0; s < zgc::kFontSheetCount; s++)
        sheets[s].assign(sheet_bytes, 0);
    /* The four ink levels spread to the full scale of coverage. */
    static const uint8_t kCoverage[4] = {0, 85, 170, 255};
    for (uint32_t image = 0; image < kFontImages; image++) {
        const uint8_t *texels = data + static_cast<size_t>(image) * kFontImageSize;
        const uint32_t x0 = image % zgc::kFontCellsPerRow * zgc::kFontCellWidth;
        const uint32_t y0 = image / zgc::kFontCellsPerRow * zgc::kFontCellHeight;
        for (uint32_t y = 0; y < zgc::kFontCellHeight; y++) {
            for (uint32_t x = 0; x < zgc::kFontCellWidth; x++) {
                const uint8_t byte = texels[y * zgc::kFontCellWidth + x];
                const size_t at = static_cast<size_t>(y0 + y) * zgc::kFontSheetWidth + x0 + x;
                for (uint32_t plane = 0; plane < zgc::kFontSheetCount; plane++)
                    sheets[plane][at] = kCoverage[(byte >> (plane * 2)) & 3];
            }
        }
    }
    /* The marks take cell rows 30 and 31 of the first sheet, which must be empty. */
    const uint32_t mark_x = kFontLayout.first_small_cell % zgc::kFontCellsPerRow * zgc::kFontCellWidth;
    const uint32_t mark_y = kFontLayout.first_small_cell / zgc::kFontCellsPerRow * zgc::kFontCellHeight;
    for (uint32_t y = mark_y; y < zgc::kFontSheetHeight; y++) {
        for (uint32_t x = mark_x; x < zgc::kFontSheetWidth; x++) {
            if (sheets[0][static_cast<size_t>(y) * zgc::kFontSheetWidth + x] != 0) {
                why = "plane 0 has ink in the cells the mark sheet takes";
                return false;
            }
        }
    }
    const uint8_t *marks = data + kFontMarkSheetOffset;
    for (uint32_t y = 0; y < kFontMarkSheetHeight; y++) {
        for (uint32_t x = 0; x < kFontMarkSheetWidth; x++) {
            const bool set = (marks[y * (kFontMarkSheetWidth / 8) + x / 8] >> (7 - x % 8)) & 1;
            sheets[0][static_cast<size_t>(mark_y + y) * zgc::kFontSheetWidth + mark_x + x] = set ? 255 : 0;
        }
    }
    return true;
}

bool build_font_twin(const uint8_t *data, size_t size, std::vector<uint8_t> &twin, std::string &why) {
    std::vector<uint8_t> sheets[zgc::kFontSheetCount];
    if (!decode_font_sheets(data, size, sheets, why))
        return false;
    uint8_t key[16];
    zgc::content_key(data, size, key);
    zgc::assemble_font_twin(kFontLayout, key, sheets, data + kFontSpanTableOffset, twin);
    return true;
}

} // namespace x3
