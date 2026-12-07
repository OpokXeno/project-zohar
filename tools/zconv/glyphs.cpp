/* zconv glyphcells: cells of a font of Episode I in the form of a glyph patch, as a start for a
 * redrawn glyph.
 *
 *   zconv glyphcells <main.zpk> <font path> escape <xx> | cell <n> [count]
 *
 * A glyph patch (engine/include/engine/zgc_glyph_patch.h) is applied to the game's font by "zmod
 * recipe" and its "glyphs" line (docs/modding/text.md). The layout of a font, the cells and the
 * width table are in engine/include/engine/zgc_font_twin.h and
 * tests/data/x1_translation_sample/README.txt. */
#include "glyphs.h"

#include "x1_convert.h"
#include "x1_font_twin.h"
#include "zohar/zfs.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

const char zconv_glyphs_usage[] = "  zconv glyphcells <main.zpk> <font path> escape <xx>|cell <n> [count]\n"
                                  "                               print cells of a font in the form of a glyph patch\n";

namespace {

const uint32_t kCellsPerSheet = x1::kFontCellsPerRow * x1::kFontCellRows;
const char kLevels[] = " .+#";

/* The width table slot of an escape #xx: the slot row is the escape row turned over, with the
 * rows 0 and 1 swapped (xglFontCheckProportional). */
int escape_slot(unsigned xx) {
    unsigned row = ~(xx >> 5) & 7u;
    if (row < 2)
        row ^= 1;
    return static_cast<int>(row * 32 + (xx & 31));
}

void cell_origin(uint32_t cell, uint32_t &sheet, uint32_t &x, uint32_t &y) {
    sheet = cell / kCellsPerSheet;
    x = (cell % x1::kFontCellsPerRow) * x1::kFontCellWidth;
    y = (cell / x1::kFontCellsPerRow % x1::kFontCellRows) * x1::kFontCellHeight;
}

bool read_entry(const char *pack_path, const std::string &key, std::vector<uint8_t> &data) {
    int error = 0;
    ZpkPack *pack = zpk_open(pack_path, &error);
    if (!pack) {
        std::fprintf(stderr, "zconv: cannot open the pack '%s' (%d)\n", pack_path, error);
        return false;
    }
    int64_t index = zpk_find(pack, key.c_str(), 0);
    ZpkEntryInfo info;
    bool ok =
        index >= 0 && zpk_entry_info(pack, static_cast<uint64_t>(index), &info) == Z_OK && info.size < (64u << 20);
    if (ok) {
        data.resize(static_cast<size_t>(info.size));
        ok = zpk_read(pack, static_cast<uint64_t>(index), 0, data.data(), data.size()) == Z_OK;
    }
    if (!ok)
        std::fprintf(stderr, "zconv: the pack has no readable entry '%s'\n", key.c_str());
    zpk_close(pack);
    return ok;
}

bool parse_uint(const char *arg, int base, uint64_t &out) {
    if (!arg || !*arg || *arg == '-' || *arg == '+')
        return false;
    errno = 0;
    char *end = nullptr;
    unsigned long long value = std::strtoull(arg, &end, base);
    if (errno == ERANGE || !end || end == arg || *end != '\0')
        return false;
    out = static_cast<uint64_t>(value);
    return true;
}

int run_glyphcells(int argc, char **argv) {
    std::vector<uint8_t> file;
    if (!read_entry(argv[2], argv[3], file))
        return 1;
    std::vector<uint8_t> sheets[x1::kFontSheetCount];
    std::string error;
    if (!x1::decode_font_sheets(file.data(), file.size(), sheets, error)) {
        std::fprintf(stderr, "zconv: %s: %s\n", argv[3], error.c_str());
        return 1;
    }
    bool escape = !std::strcmp(argv[4], "escape");
    uint64_t first = 0, count = 1;
    if (!parse_uint(argv[5], escape ? 16 : 10, first) || (argc > 6 && !parse_uint(argv[6], 10, count))) {
        std::fprintf(stderr, "zconv: bad glyph number or count\n");
        return 2;
    }
    const uint64_t max_cells = static_cast<uint64_t>(x1::kFontSheetCount) * kCellsPerSheet;
    std::printf("font %s\n", argv[3]);
    for (uint64_t n = 0; n < count; n++) {
        if (escape && (first > 0xFF || n > 0xFF - first))
            break;
        const uint64_t base_cell = escape ? x1::kFontFirstProportionalCell : 0;
        if (first >= max_cells - base_cell || n >= max_cells - base_cell - first)
            break;
        uint32_t cell = static_cast<uint32_t>(base_cell + first + n);
        uint32_t sheet = 0, x0 = 0, y0 = 0;
        cell_origin(cell, sheet, x0, y0);
        if (escape) {
            const uint8_t *entry =
                file.data() + x1::kFontWidthTableOffset + escape_slot(static_cast<unsigned>(first + n)) * 2;
            std::printf("glyph escape %02llx\n", static_cast<unsigned long long>(first + n));
            if (entry[0])
                std::printf("width %u %u\n", entry[0], entry[1]);
            else
                std::printf("width none\n");
        } else {
            std::printf("glyph cell %u\n", cell);
        }
        for (uint32_t y = 0; y < x1::kFontCellHeight; y++) {
            std::string row = "|";
            for (uint32_t x = 0; x < x1::kFontCellWidth; x++)
                row += kLevels[(sheets[sheet][(y0 + y) * x1::kFontSheetWidth + x0 + x] + 42) / 85];
            std::printf("%s|\n", row.c_str());
        }
    }
    return 0;
}

} // namespace

int zconv_glyphs(int argc, char **argv) {
    if (argc >= 6 && !std::strcmp(argv[1], "glyphcells") &&
        (!std::strcmp(argv[4], "escape") || !std::strcmp(argv[4], "cell")))
        return run_glyphcells(argc, argv);
    return -1;
}
