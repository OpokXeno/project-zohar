/* The font twin: a synthetic font file is arranged as the console wanted it, and the twin
 * built from it gives every cell back. */
#include "x1_font_twin.h"
#include "ztest.h"

#include <cstring>
#include <string>
#include <vector>

/* The coverage a synthetic font has at a pixel of a cell: a pattern that differs between
 * cells, uses all four levels and leaves no two neighbouring cells alike. */
static uint8_t synthetic_level(uint32_t cell, uint32_t x, uint32_t y) {
    uint32_t v = cell * 2654435761u + x * 40503u + y * 9973u + (x ^ y) * cell;
    return static_cast<uint8_t>((v >> 7) & 3u);
}

int main() {
    using namespace x1;
    const size_t sheet_bytes = static_cast<size_t>(kFontSheetWidth) * kFontSheetHeight;

    /* ---- A synthetic font ---- */
    std::vector<uint8_t> sheets[kFontSheetCount];
    for (uint32_t s = 0; s < kFontSheetCount; s++)
        sheets[s].assign(sheet_bytes, 0);
    const uint32_t cells = kFontSheetCount * kFontCellsPerRow * kFontCellRows;
    for (uint32_t cell = 0; cell < cells; cell++) {
        uint32_t s = cell >> 10, cx = (cell & 31) * kFontCellWidth, cy = ((cell >> 5) & 31) * kFontCellHeight;
        for (uint32_t y = 0; y < kFontCellHeight; y++)
            for (uint32_t x = 0; x < kFontCellWidth; x++)
                sheets[s][static_cast<size_t>(cy + y) * kFontSheetWidth + cx + x] =
                    static_cast<uint8_t>(synthetic_level(cell, x, y) * 85);
    }
    uint8_t widths[kFontWidthEntries * 2];
    for (uint32_t i = 0; i < kFontWidthEntries; i++) {
        widths[i * 2] = static_cast<uint8_t>(1 + i % 7);
        widths[i * 2 + 1] = static_cast<uint8_t>(10 + i % 9);
    }
    std::vector<uint8_t> file = encode_font_file(sheets, widths);
    ZTEST_CHECK_EQ(file.size(), kFontFileSize);
    ZTEST_CHECK(is_font_file(file.data(), file.size()));
    /* The file's pixels are not the sheets in plain order: the arrangement is real. */
    ZTEST_CHECK(std::memcmp(file.data() + kFontBlockOffset[0], sheets[0].data(), 4096) != 0);

    /* ---- The twin ---- */
    std::vector<uint8_t> twin;
    std::string error;
    ZTEST_CHECK(build_font_twin(file.data(), file.size(), twin, error));
    FontTwinView view;
    ZTEST_CHECK(parse_font_twin(twin.data(), twin.size(), view, error));
    ZTEST_CHECK_EQ(view.version, kFontTwinVersion);
    ZTEST_CHECK_EQ(view.sheet_count, 4);
    ZTEST_CHECK_EQ(view.sheet_width, 640);
    ZTEST_CHECK_EQ(view.sheet_height, 768);
    ZTEST_CHECK_EQ(view.cell_width, 20);
    ZTEST_CHECK_EQ(view.cell_height, 24);
    ZTEST_CHECK_EQ(view.cell_count(), 4096);
    ZTEST_CHECK_EQ(view.small_glyph, 8);
    ZTEST_CHECK_EQ(view.first_proportional_cell, 3776);
    ZTEST_CHECK_EQ(view.first_small_cell, 4032);
    ZTEST_CHECK_EQ(view.width_entries, 256);
    ZTEST_CHECK_EQ(twin.size(), kFontTwinHeaderSize + 512 + sheet_bytes * 4);
    uint8_t key[16];
    content_key(file.data(), file.size(), key);
    ZTEST_CHECK(std::memcmp(view.content_key, key, 16) == 0);
    ZTEST_CHECK(view.widths && std::memcmp(view.widths, widths, sizeof(widths)) == 0);

    /* The font of the Japanese release has 96 pairs: the same sheets, a shorter file. */
    {
        std::vector<uint8_t> japan = zgc::encode_font_file(kFontLayoutJapan, sheets, widths);
        ZTEST_CHECK_EQ(japan.size(), kFontFileSizeJapan);
        ZTEST_CHECK(font_layout(japan.size()) == &kFontLayoutJapan && font_layout(file.size()) == &kFontLayout);
        ZTEST_CHECK(!font_layout(japan.size() + 2));
        std::vector<uint8_t> japan_twin;
        FontTwinView japan_view;
        ZTEST_CHECK(build_font_twin(japan.data(), japan.size(), japan_twin, error));
        ZTEST_CHECK(parse_font_twin(japan_twin.data(), japan_twin.size(), japan_view, error));
        ZTEST_CHECK_EQ(japan_view.width_entries, 96);
        ZTEST_CHECK(std::memcmp(japan_view.sheet(3), view.sheet(3), sheet_bytes) == 0);
    }

    /* Every cell comes back through the rectangle the twin describes. */
    uint32_t wrong_cells = 0;
    for (uint32_t cell = 0; cell < cells; cell++) {
        uint32_t s = 99, cx = 0, cy = 0;
        bool ok = view.cell_rect(cell, s, cx, cy) && s < view.sheet_count;
        for (uint32_t y = 0; ok && y < view.cell_height; y++)
            for (uint32_t x = 0; ok && x < view.cell_width; x++)
                ok = view.sheet(s)[static_cast<size_t>(cy + y) * view.sheet_width + cx + x] ==
                     synthetic_level(cell, x, y) * 85;
        wrong_cells += !ok;
    }
    ZTEST_CHECK_EQ(wrong_cells, 0);
    uint32_t s = 0, cx = 0, cy = 0;
    ZTEST_CHECK(view.cell_rect(3979, s, cx, cy)); /* the proportional capital A */
    ZTEST_CHECK_EQ(s, 3);
    ZTEST_CHECK_EQ(cx, 11 * 20);
    ZTEST_CHECK_EQ(cy, 28 * 24);
    ZTEST_CHECK(!view.cell_rect(4096, s, cx, cy));

    /* The same bytes give the same twin, other bytes another key. */
    std::vector<uint8_t> again;
    ZTEST_CHECK(build_font_twin(file.data(), file.size(), again, error) && again == twin);
    std::vector<uint8_t> other = file;
    other[kFontBlockOffset[1] + 5000] ^= 0x11;
    ZTEST_CHECK(build_font_twin(other.data(), other.size(), again, error));
    ZTEST_CHECK(std::memcmp(again.data() + 8, twin.data() + 8, 16) != 0);

    /* ---- What is not a font, and what is not a twin ---- */
    std::vector<uint8_t> bad = file;
    bad.resize(file.size() - 16);
    ZTEST_CHECK(!build_font_twin(bad.data(), bad.size(), again, error) && !error.empty());
    bad = file;
    bad[0x3C020 + 12] ^= 1;
    ZTEST_CHECK(!is_font_file(bad.data(), bad.size()));
    bad = twin;
    bad[0] = 'X';
    ZTEST_CHECK(!parse_font_twin(bad.data(), bad.size(), view, error));
    bad = twin;
    bad[4] = 99;
    ZTEST_CHECK(!parse_font_twin(bad.data(), bad.size(), view, error));
    ZTEST_CHECK(!parse_font_twin(twin.data(), twin.size() - 1, view, error));
    ZTEST_CHECK(!parse_font_twin(twin.data(), 20, view, error));
    ZTEST_END();
}
