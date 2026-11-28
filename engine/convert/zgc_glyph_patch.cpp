#include "engine/zgc_glyph_patch.h"

#include "zohar/zr.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace zgc {

namespace {

const uint32_t kCellsPerSheet = kFontCellsPerRow * kFontCellRows;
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

void cell_origin(uint32_t cell, uint32_t &sheet, uint32_t &x, uint32_t &y) {
    sheet = cell / kCellsPerSheet;
    x = (cell % kFontCellsPerRow) * kFontCellWidth;
    y = (cell / kFontCellsPerRow % kFontCellRows) * kFontCellHeight;
}

bool fail(std::string &error, const std::string &where, int line, const std::string &why) {
    error = where + " line " + std::to_string(line) + ": " + why;
    return false;
}

/* The grey of a picture as stb takes it for one channel: (77 red + 150 green + 29 blue) / 256. */
bool read_picture(const std::filesystem::path &path, std::vector<uint8_t> &levels, std::string &why) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    int w = 0, h = 0;
    uint8_t *rgba = nullptr;
    if (bytes.empty() || zr_image_read_png(bytes.data(), bytes.size(), &w, &h, nullptr, nullptr, &rgba) != Z_OK) {
        why = "cannot read the picture " + path.string();
        return false;
    }
    bool ok = w == static_cast<int>(kFontCellWidth) && h == static_cast<int>(kFontCellHeight);
    if (ok) {
        levels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (size_t i = 0; i < levels.size(); i++) {
            const uint8_t *p = rgba + i * 4;
            const int grey = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
            levels[i] = static_cast<uint8_t>((grey + 42) / 85);
        }
    } else {
        why = "the picture " + path.string() + " is not 20 x 24 pixels";
    }
    zr_image_free_png(rgba);
    return ok;
}

bool parse_patch(const GlyphPatchRules *rules, const std::string &path, Patch &patch, std::string &error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot read " + path;
        return false;
    }
    std::string text;
    int number = 0;
    Glyph *open = nullptr;
    auto finish = [&]() -> bool {
        if (open && open->levels.size() != static_cast<size_t>(kFontCellWidth) * kFontCellHeight)
            return fail(error, path, open->line, "the glyph needs 24 rows of 20 pixels or an image");
        return true;
    };
    while (std::getline(in, text)) {
        number++;
        if (!text.empty() && text.back() == '\r')
            text.pop_back();
        if (text.empty() || text[0] == '#')
            continue;
        if (text[0] == '|') {
            if (!rules)
                continue;
            if (!open)
                return fail(error, path, number, "a row outside a glyph");
            if (text.size() != kFontCellWidth + 2 || text.back() != '|')
                return fail(error, path, number, "a row has 20 pixels between two bars");
            if (open->levels.size() >= static_cast<size_t>(kFontCellWidth) * kFontCellHeight)
                return fail(error, path, number, "more than 24 rows");
            for (size_t i = 1; i <= kFontCellWidth; i++) {
                const char *level = std::strchr(kLevels, text[i]);
                if (!level || !*level)
                    return fail(error, path, number, "a pixel is one of ' ', '.', '+' and '#'");
                open->levels.push_back(static_cast<uint8_t>(level - kLevels));
            }
            continue;
        }
        char word[32] = {}, kind[32] = {}, value[300] = {};
        int fields = std::sscanf(text.c_str(), "%31s %31s %299s", word, kind, value);
        std::string w = word;
        if (w == "font" && fields >= 2) {
            patch.font = kind;
        } else if (w == "glyph" && fields == 3 && rules) {
            if (!finish())
                return false;
            patch.glyphs.emplace_back();
            open = &patch.glyphs.back();
            open->line = number;
            char *end = nullptr;
            const uint32_t cells = kFontSheetCount * kCellsPerSheet;
            if (!std::strcmp(kind, rules->code_word)) {
                unsigned long code = std::strtoul(value, &end, 16);
                if (*end || code >= rules->code_count)
                    return fail(error, path, number,
                                std::string("a code is hexadecimal below ") + std::to_string(rules->code_count));
                open->cell = rules->layout.first_proportional_cell + static_cast<uint32_t>(code);
                open->slot = static_cast<int>(rules->slot_of(static_cast<uint32_t>(code)));
            } else if (!std::strcmp(kind, "cell")) {
                unsigned long cell = std::strtoul(value, &end, 10);
                if (*end || cell >= cells)
                    return fail(error, path, number, "a cell is a number from 0 to " + std::to_string(cells - 1));
                open->cell = static_cast<uint32_t>(cell);
            } else {
                return fail(error, path, number,
                            std::string("a glyph is 'glyph ") + rules->code_word + " <code>' or 'glyph cell <n>'");
            }
        } else if (w == "glyph" && !rules) {
            continue;
        } else if (w == "width" && open) {
            if (open->slot < 0)
                return fail(error, path, number, "only a glyph of the proportional block has a width entry");
            if (!std::strcmp(kind, "none"))
                open->no_width = true;
            else if (std::strcmp(kind, "auto") != 0) {
                open->left = std::atoi(kind);
                open->right = std::atoi(value);
                if (open->left < 1 || open->left > open->right || open->right >= static_cast<int>(kFontCellWidth))
                    return fail(error, path, number,
                                "the width is 'auto', 'none' or <left> <right> with 1 <= left <= right <= 19");
            }
        } else if (w == "image" && open && fields >= 2) {
            std::string why;
            std::filesystem::path picture = std::filesystem::path(path).parent_path() / kind;
            if (!read_picture(picture, open->levels, why))
                return fail(error, path, number, why);
        } else if (rules || (w != "width" && w != "image")) {
            return fail(error, path, number, "not a line of a glyph patch");
        }
    }
    if (!finish())
        return false;
    if (patch.font.empty())
        return fail(error, path, number, "the patch names no font ('font <game path>')");
    if (rules && patch.glyphs.empty())
        return fail(error, path, number, "the patch has no glyph");
    return true;
}

} // namespace

bool parse_glyph_patch_font(const std::string &path, std::string &font, std::string &error) {
    Patch patch;
    if (!parse_patch(nullptr, path, patch, error))
        return false;
    font = patch.font;
    return true;
}

bool apply_glyph_patch(const GlyphPatchRules &rules, const std::string &path, const std::vector<uint8_t> &font_file,
                       GlyphPatchResult &result, std::string &error) {
    result = GlyphPatchResult();
    Patch patch;
    if (!parse_patch(&rules, path, patch, error))
        return false;
    result.font = patch.font;
    std::vector<uint8_t> sheets[kFontSheetCount];
    if (!decode_font_sheets(rules.layout, font_file.data(), font_file.size(), sheets, error)) {
        error = patch.font + ": " + error;
        return false;
    }
    std::vector<uint8_t> widths(static_cast<size_t>(rules.layout.width_entries) * 2);
    std::memcpy(widths.data(), font_file.data() + kFontWidthTableOffset, widths.size());
    for (const Glyph &g : patch.glyphs) {
        uint32_t sheet = 0, x0 = 0, y0 = 0;
        cell_origin(g.cell, sheet, x0, y0);
        int first = -1, last = -1;
        for (uint32_t y = 0; y < kFontCellHeight; y++) {
            for (uint32_t x = 0; x < kFontCellWidth; x++) {
                uint8_t level = g.levels[y * kFontCellWidth + x];
                sheets[sheet][(y0 + y) * kFontSheetWidth + x0 + x] = static_cast<uint8_t>(level * 85);
                if (level) {
                    first = first < 0 || static_cast<int>(x) < first ? static_cast<int>(x) : first;
                    last = static_cast<int>(x) > last ? static_cast<int>(x) : last;
                }
            }
        }
        if (g.slot < 0) {
            result.lines.push_back("glyph cell " + std::to_string(g.cell));
            continue;
        }
        if (static_cast<uint32_t>(g.slot) >= rules.layout.width_entries)
            return fail(error, path, g.line, "the glyph's width entry is past the font's table");
        uint8_t *entry = widths.data() + g.slot * 2;
        if (g.no_width) {
            entry[0] = 0;
            entry[1] = 19;
        } else if (g.left > 0) {
            entry[0] = static_cast<uint8_t>(g.left);
            entry[1] = static_cast<uint8_t>(g.right);
        } else if (first < 1) {
            /* A left edge of 0 is the engine's mark for a glyph without metrics. */
            return fail(error, path, g.line,
                        std::string(first < 0 ? "the glyph has no ink" : "the ink starts in column 0") +
                            "; give the width as <left> <right> or 'none'");
        } else {
            entry[0] = static_cast<uint8_t>(first);
            entry[1] = static_cast<uint8_t>(last);
        }
        result.lines.push_back("glyph cell " + std::to_string(g.cell) + ", width slot " + std::to_string(g.slot) +
                               ": left " + std::to_string(entry[0]) + " right " + std::to_string(entry[1]));
    }
    result.file = encode_font_file(rules.layout, sheets, widths.data());
    FontTwinView view;
    if (!build_font_twin(rules.layout, result.file.data(), result.file.size(), result.twin, error) ||
        !parse_font_twin(result.twin.data(), result.twin.size(), view, error)) {
        error = "the drawn font does not convert: " + error;
        return false;
    }
    std::memcpy(result.content_key, view.content_key, 16);
    result.glyphs = patch.glyphs.size();
    return true;
}

} // namespace zgc
