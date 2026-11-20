/* zconv glyphs: new or redrawn glyphs of a font for a translation's override folder.
 *
 *   zconv glyphs <main.zpk> <patch.txt> <override folder>
 *   zconv glyphcells <main.zpk> <font path> escape <xx> | cell <n> [count]
 *
 * A glyph patch is a text file that names a font and the glyphs it draws:
 *
 *   # a comment
 *   font data\font1.tex
 *   glyph escape b0          a glyph of the proportional block, written #b0 in the game's text
 *   width auto               its width entry: auto (the inked columns), none, or <left> <right>
 *   |       ####         |   24 rows of 20 pixels between bars: ' ' transparent, '.' '+' '#'
 *   ...                      the grey levels 1 to 3
 *   glyph cell 283           any cell of the font by number (no width entry)
 *   image a_glyph.png        instead of rows: a 20 x 24 picture beside the patch, its grey
 *                            rounded to the four levels
 *
 * "glyphs" reads the font file from the user's main pack, draws the glyphs into its sheets and
 * writes into the override folder what the game reads of a font: the font file with its width
 * table (data/font1.tex), the font's twin under its content key, and the path entry that leads
 * the program from the font file to the twin (twin/data/font1.tex). The patch holds only the
 * glyphs it draws, so it carries none of the game's own glyphs. "glyphcells" prints cells of
 * a font in the patch's form, as a start for a redrawn glyph.
 *
 * The layout of a font, the cells and the width table are in engine/include/engine/zgc_font_twin.h
 * and tests/data/x1_translation_sample/README.txt. */
#include "glyphs.h"

#include "x1_convert.h"
#include "x1_font_twin.h"
#include "zohar/zfs.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

const char zconv_glyphs_usage[] =
    "  zconv glyphs <main.zpk> <patch.txt> <folder>\n"
    "                               draw the glyphs of a glyph patch into a font of the main pack and\n"
    "                               write the font, its twin and the twin's path entry into an\n"
    "                               override folder\n"
    "  zconv glyphcells <main.zpk> <font path> escape <xx>|cell <n> [count]\n"
    "                               print cells of a font in the form of a glyph patch\n";

namespace {

const uint32_t kCellsPerSheet = x1::kFontCellsPerRow * x1::kFontCellRows;
const char kLevels[] = " .+#";

struct Glyph {
    uint32_t cell = 0;
    int slot = -1;             /* the width entry, -1 for none */
    int left = -1, right = -1; /* -1: auto */
    bool no_width = false;
    std::vector<uint8_t> levels; /* cell width * cell height, 0 to 3 */
    int line = 0;
};

struct Patch {
    std::string font;
    std::vector<Glyph> glyphs;
};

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

bool fail(const std::string &where, int line, const std::string &why) {
    std::fprintf(stderr, "zconv: %s line %d: %s\n", where.c_str(), line, why.c_str());
    return false;
}

bool read_picture(const std::filesystem::path &path, std::vector<uint8_t> &levels, std::string &why) {
    int w = 0, h = 0, channels = 0;
    unsigned char *pixels = stbi_load(path.string().c_str(), &w, &h, &channels, 1);
    if (!pixels) {
        why = "cannot read the picture " + path.string();
        return false;
    }
    bool ok = w == static_cast<int>(x1::kFontCellWidth) && h == static_cast<int>(x1::kFontCellHeight);
    if (ok) {
        levels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (size_t i = 0; i < levels.size(); i++)
            levels[i] = static_cast<uint8_t>((pixels[i] + 42) / 85);
    } else {
        why = "the picture " + path.string() + " is not 20 x 24 pixels";
    }
    stbi_image_free(pixels);
    return ok;
}

bool parse_patch(const std::string &path, Patch &patch) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "zconv: cannot read %s\n", path.c_str());
        return false;
    }
    std::string text;
    int number = 0;
    Glyph *open = nullptr;
    auto finish = [&]() -> bool {
        if (open && open->levels.size() != static_cast<size_t>(x1::kFontCellWidth) * x1::kFontCellHeight)
            return fail(path, open->line, "the glyph needs 24 rows of 20 pixels or an image");
        return true;
    };
    while (std::getline(in, text)) {
        number++;
        if (!text.empty() && text.back() == '\r')
            text.pop_back();
        if (text.empty() || text[0] == '#')
            continue;
        if (text[0] == '|') {
            if (!open)
                return fail(path, number, "a row outside a glyph");
            if (text.size() != x1::kFontCellWidth + 2 || text.back() != '|')
                return fail(path, number, "a row has 20 pixels between two bars");
            if (open->levels.size() >= static_cast<size_t>(x1::kFontCellWidth) * x1::kFontCellHeight)
                return fail(path, number, "more than 24 rows");
            for (size_t i = 1; i <= x1::kFontCellWidth; i++) {
                const char *level = std::strchr(kLevels, text[i]);
                if (!level || !*level)
                    return fail(path, number, "a pixel is one of ' ', '.', '+' and '#'");
                open->levels.push_back(static_cast<uint8_t>(level - kLevels));
            }
            continue;
        }
        char word[32] = {}, kind[32] = {}, value[300] = {};
        int fields = std::sscanf(text.c_str(), "%31s %31s %299s", word, kind, value);
        std::string w = word;
        if (w == "font" && fields >= 2) {
            patch.font = kind;
        } else if (w == "glyph" && fields == 3) {
            if (!finish())
                return false;
            patch.glyphs.emplace_back();
            open = &patch.glyphs.back();
            open->line = number;
            char *end = nullptr;
            if (!std::strcmp(kind, "escape")) {
                unsigned long xx = std::strtoul(value, &end, 16);
                if (*end || xx > 0xFF)
                    return fail(path, number, "an escape is two hexadecimal digits");
                open->cell = x1::kFontFirstProportionalCell + static_cast<uint32_t>(xx);
                open->slot = escape_slot(static_cast<unsigned>(xx));
            } else if (!std::strcmp(kind, "cell")) {
                unsigned long cell = std::strtoul(value, &end, 10);
                if (*end || cell >= x1::kFontSheetCount * kCellsPerSheet)
                    return fail(path, number, "a cell is a number from 0 to 4095");
                open->cell = static_cast<uint32_t>(cell);
            } else {
                return fail(path, number, "a glyph is 'glyph escape <xx>' or 'glyph cell <n>'");
            }
        } else if (w == "width" && open) {
            if (open->slot < 0)
                return fail(path, number, "only a glyph of the proportional block (escape) has a width entry");
            if (!std::strcmp(kind, "none"))
                open->no_width = true;
            else if (std::strcmp(kind, "auto") != 0) {
                open->left = std::atoi(kind);
                open->right = std::atoi(value);
                if (open->left < 1 || open->left > open->right || open->right >= static_cast<int>(x1::kFontCellWidth))
                    return fail(path, number,
                                "the width is 'auto', 'none' or <left> <right> with 1 <= left <= right <= 19");
            }
        } else if (w == "image" && open && fields >= 2) {
            std::string why;
            std::filesystem::path picture = std::filesystem::path(path).parent_path() / kind;
            if (!read_picture(picture, open->levels, why))
                return fail(path, number, why);
        } else {
            return fail(path, number, "not a line of a glyph patch");
        }
    }
    if (!finish())
        return false;
    if (patch.font.empty())
        return fail(path, number, "the patch names no font ('font data\\font1.tex')");
    if (patch.glyphs.empty())
        return fail(path, number, "the patch has no glyph");
    return true;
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

bool write_file(const std::filesystem::path &path, const void *data, size_t size) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    out.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    if (!out) {
        std::fprintf(stderr, "zconv: cannot write %s\n", path.string().c_str());
        return false;
    }
    return true;
}

/* A game path as a path below an override folder: '\' and ':' are separators. */
std::filesystem::path folder_path(const std::filesystem::path &folder, const std::string &key) {
    std::filesystem::path out = folder;
    std::string piece;
    for (char c : key + '\\') {
        if (c == '\\' || c == ':') {
            if (!piece.empty())
                out /= piece;
            piece.clear();
        } else {
            piece += c;
        }
    }
    return out;
}

int run_glyphs(const char *pack_path, const char *patch_path, const char *folder) {
    Patch patch;
    if (!parse_patch(patch_path, patch))
        return 1;
    std::vector<uint8_t> file;
    if (!read_entry(pack_path, patch.font, file))
        return 1;
    std::vector<uint8_t> sheets[x1::kFontSheetCount];
    std::string error;
    if (!x1::decode_font_sheets(file.data(), file.size(), sheets, error)) {
        std::fprintf(stderr, "zconv: %s: %s\n", patch.font.c_str(), error.c_str());
        return 1;
    }
    uint8_t widths[x1::kFontWidthEntries * 2];
    std::memcpy(widths, file.data() + x1::kFontWidthTableOffset, sizeof(widths));
    for (const Glyph &g : patch.glyphs) {
        uint32_t sheet = 0, x0 = 0, y0 = 0;
        cell_origin(g.cell, sheet, x0, y0);
        int first = -1, last = -1;
        for (uint32_t y = 0; y < x1::kFontCellHeight; y++) {
            for (uint32_t x = 0; x < x1::kFontCellWidth; x++) {
                uint8_t level = g.levels[y * x1::kFontCellWidth + x];
                sheets[sheet][(y0 + y) * x1::kFontSheetWidth + x0 + x] = static_cast<uint8_t>(level * 85);
                if (level) {
                    first = first < 0 || static_cast<int>(x) < first ? static_cast<int>(x) : first;
                    last = static_cast<int>(x) > last ? static_cast<int>(x) : last;
                }
            }
        }
        if (g.slot < 0)
            continue;
        uint8_t *entry = widths + g.slot * 2;
        if (g.no_width) {
            entry[0] = 0;
            entry[1] = 19;
        } else if (g.left > 0) {
            entry[0] = static_cast<uint8_t>(g.left);
            entry[1] = static_cast<uint8_t>(g.right);
        } else if (first < 1) {
            /* A left edge of 0 is the engine's mark for a glyph without metrics. */
            std::fprintf(stderr, "zconv: %s line %d: %s; give the width as <left> <right> or 'none'\n", patch_path,
                         g.line, first < 0 ? "the glyph has no ink" : "the ink starts in column 0");
            return 1;
        } else {
            entry[0] = static_cast<uint8_t>(first);
            entry[1] = static_cast<uint8_t>(last);
        }
        std::printf("glyph cell %u, width slot %d: left %u right %u, advance %u pixels\n", g.cell, g.slot, entry[0],
                    entry[1], entry[0] ? entry[1] - entry[0] + 3u : 5u);
    }
    std::vector<uint8_t> font = x1::encode_font_file(sheets, widths);
    std::vector<uint8_t> twin;
    x1::FontTwinView view;
    if (!x1::build_font_twin(font.data(), font.size(), twin, error) ||
        !x1::parse_font_twin(twin.data(), twin.size(), view, error)) {
        std::fprintf(stderr, "zconv: the drawn font does not convert: %s\n", error.c_str());
        return 1;
    }
    const std::filesystem::path root = folder;
    const std::string key = x1::hash_text(view.content_key);
    if (!write_file(folder_path(root, patch.font), font.data(), font.size()) ||
        !write_file(folder_path(root, "twin:" + patch.font), view.content_key, sizeof(view.content_key)) ||
        !write_file(root / key, twin.data(), twin.size()))
        return 1;
    std::printf("%s: %zu glyphs drawn, twin %s, written to %s\n", patch.font.c_str(), patch.glyphs.size(), key.c_str(),
                folder);
    return 0;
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
    unsigned long first = std::strtoul(argv[5], nullptr, escape ? 16 : 10);
    unsigned long count = argc > 6 ? std::strtoul(argv[6], nullptr, 10) : 1;
    std::printf("font %s\n", argv[3]);
    for (unsigned long n = 0; n < count; n++) {
        uint32_t cell = static_cast<uint32_t>(escape ? x1::kFontFirstProportionalCell + first + n : first + n);
        if ((escape && first + n > 0xFF) || cell >= x1::kFontSheetCount * kCellsPerSheet)
            break;
        uint32_t sheet = 0, x0 = 0, y0 = 0;
        cell_origin(cell, sheet, x0, y0);
        if (escape) {
            const uint8_t *entry =
                file.data() + x1::kFontWidthTableOffset + escape_slot(static_cast<unsigned>(first + n)) * 2;
            std::printf("glyph escape %02lx\n", first + n);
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
    if (argc == 5 && !std::strcmp(argv[1], "glyphs"))
        return run_glyphs(argv[2], argv[3], argv[4]);
    if (argc >= 6 && !std::strcmp(argv[1], "glyphcells") &&
        (!std::strcmp(argv[4], "escape") || !std::strcmp(argv[4], "cell")))
        return run_glyphcells(argc, argv);
    return -1;
}
