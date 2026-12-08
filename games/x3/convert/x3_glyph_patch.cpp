/* Glyph patches of Episode III's fonts: see x3_glyph_patch.h. */
#include "x3_glyph_patch.h"

#include "engine/zgc_glyph_patch.h"
#include "x3_font_twin.h"
#include "zohar/zr.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace x3 {

namespace {

const uint32_t kCellWidth = 20, kCellHeight = 24;
const char kLevels[] = " .+#";
/* The glyphs of the proportional block: glyph g draws picture g + 576 (FONT_GLYPH_SPAN_BASE) with
 * width entry g, for g below 0x180 (FONT_PROPORTIONAL_GLYPHS). */
const uint32_t kProportionalBase = 0x240, kProportionalGlyphs = 0x180;
/* A single byte b of a text from 0x80 is the character 0xA9 (b + 0x80) of the font code, glyph
 * b + 128 (x3_xglFontGetGlyphIndex, EUC_ROW_HALF_WIDTH). */
const uint32_t kByteGlyphBase = 128;
const uint32_t kGlyphs = 4 * kFontImages;

struct Glyph {
    uint32_t glyph = 0;
    bool fixed = false;        /* draws picture glyph */
    bool proportional = false; /* draws picture glyph + 576 and width entry glyph */
    int left = -1, right = -1; /* -1: auto */
    bool no_width = false;
    std::vector<uint8_t> levels;
    int line = 0;
};

bool fail(std::string &why, const std::string &where, int line, const std::string &text) {
    why = where + " line " + std::to_string(line) + ": " + text;
    return false;
}

bool read_picture(const std::filesystem::path &path, std::vector<uint8_t> &levels, std::string &why) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    int w = 0, h = 0;
    uint8_t *rgba = nullptr;
    if (bytes.empty() || zr_image_read_png(bytes.data(), bytes.size(), &w, &h, nullptr, nullptr, &rgba) != Z_OK) {
        why = "cannot read the picture " + path.string();
        return false;
    }
    const bool ok = w == static_cast<int>(kCellWidth) && h == static_cast<int>(kCellHeight);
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

bool parse_patch(const std::string &path, std::string &font, std::vector<Glyph> &glyphs, std::string &why) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        why = "cannot read " + path;
        return false;
    }
    std::string text;
    int number = 0;
    Glyph *open = nullptr;
    auto finish = [&]() -> bool {
        if (open && open->levels.size() != static_cast<size_t>(kCellWidth) * kCellHeight)
            return fail(why, path, open->line, "the glyph needs 24 rows of 20 pixels or an image");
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
                return fail(why, path, number, "a row outside a glyph");
            if (text.size() != kCellWidth + 2 || text.back() != '|')
                return fail(why, path, number, "a row has 20 pixels between two bars");
            if (open->levels.size() >= static_cast<size_t>(kCellWidth) * kCellHeight)
                return fail(why, path, number, "more than 24 rows");
            for (size_t i = 1; i <= kCellWidth; i++) {
                const char *level = std::strchr(kLevels, text[i]);
                if (!level || !*level)
                    return fail(why, path, number, "a pixel is one of ' ', '.', '+' and '#'");
                open->levels.push_back(static_cast<uint8_t>(level - kLevels));
            }
            continue;
        }
        char word[32] = {}, kind[300] = {}, value[300] = {};
        const int fields = std::sscanf(text.c_str(), "%31s %299s %299s", word, kind, value);
        const std::string w = word, k = kind;
        if (w == "font" && fields >= 2) {
            font = kind;
        } else if (w == "glyph" && fields == 3) {
            if (!finish())
                return false;
            glyphs.emplace_back();
            open = &glyphs.back();
            open->line = number;
            char *end = nullptr;
            if (k == "byte") {
                const unsigned long b = std::strtoul(value, &end, 16);
                if (*end || b < 0x80 || b > 0xFF)
                    return fail(why, path, number, "a byte is hexadecimal from 80 to ff");
                open->glyph = static_cast<uint32_t>(b) + kByteGlyphBase;
                open->fixed = open->proportional = true;
            } else if (k == "proportional") {
                const unsigned long g = std::strtoul(value, &end, 16);
                if (*end || g >= kProportionalGlyphs)
                    return fail(why, path, number, "a proportional glyph is hexadecimal below 180");
                open->glyph = static_cast<uint32_t>(g);
                open->proportional = true;
            } else if (k == "cell") {
                const unsigned long g = std::strtoul(value, &end, 10);
                if (*end || g >= kGlyphs)
                    return fail(why, path, number, "a cell is a glyph number from 0 to " + std::to_string(kGlyphs - 1));
                /* Plane 0 leaves pictures 960 to 1023 empty for the marks of the twin (x3_font_twin.h). */
                if (g >= kFontLayout.first_small_cell && g < kFontImages)
                    return fail(why, path, number, "the cells 960 to 1023 stay empty");
                open->glyph = static_cast<uint32_t>(g);
                open->fixed = true;
            } else {
                return fail(why, path, number,
                            "a glyph is 'glyph byte <80..ff>', 'glyph proportional <0..17f>' or "
                            "'glyph cell <n>'");
            }
        } else if (w == "width" && open && fields >= 2) {
            if (!open->proportional)
                return fail(why, path, number, "only a glyph of the proportional block has a width entry");
            if (k == "none") {
                open->no_width = true;
            } else if (k != "auto") {
                char *end_left = nullptr, *end_right = nullptr;
                const long left = std::strtol(kind, &end_left, 10), right = std::strtol(value, &end_right, 10);
                if (fields < 3 || *end_left || *end_right || left < 0 || left > right ||
                    right >= static_cast<long>(kCellWidth))
                    return fail(why, path, number,
                                "the width is 'auto', 'none' or <left> <right> with 0 <= left <= right <= 19");
                open->left = static_cast<int>(left);
                open->right = static_cast<int>(right);
            }
        } else if (w == "image" && open && fields >= 2) {
            std::string reason;
            if (!read_picture(std::filesystem::path(path).parent_path() / kind, open->levels, reason))
                return fail(why, path, number, reason);
        } else {
            return fail(why, path, number, "not a line of a glyph patch");
        }
    }
    if (!finish())
        return false;
    if (font.empty())
        return fail(why, path, number, "the patch names no font ('font <game path>')");
    if (glyphs.empty())
        return fail(why, path, number, "the patch has no glyph");
    return true;
}

/* Draws the levels into picture n & 1023 of plane n >> 10: two bits of each byte. */
void draw(std::vector<uint8_t> &file, uint32_t glyph, const std::vector<uint8_t> &levels) {
    const uint32_t plane = glyph >> 10;
    uint8_t *texels = file.data() + static_cast<size_t>(glyph & (kFontImages - 1)) * kFontImageSize;
    for (size_t i = 0; i < kFontImageSize; i++)
        texels[i] = static_cast<uint8_t>((texels[i] & ~(3u << (plane * 2))) | (levels[i] << (plane * 2)));
}

} // namespace

bool apply_glyph_patch(const std::string &path, const std::vector<uint8_t> &font_file, std::string &font,
                       std::vector<uint8_t> &out, std::vector<std::string> &lines, std::string &why) {
    std::vector<Glyph> glyphs;
    font.clear();
    lines.clear();
    if (!parse_patch(path, font, glyphs, why))
        return false;
    std::vector<uint8_t> twin;
    if (!build_font_twin(font_file.data(), font_file.size(), twin, why)) {
        why = font + ": " + why;
        return false;
    }
    out = font_file;
    for (const Glyph &g : glyphs) {
        if (g.fixed)
            draw(out, g.glyph, g.levels);
        if (!g.proportional) {
            lines.push_back("glyph cell " + std::to_string(g.glyph));
            continue;
        }
        draw(out, g.glyph + kProportionalBase, g.levels);
        int first = -1, last = -1;
        for (uint32_t y = 0; y < kCellHeight; y++)
            for (uint32_t x = 0; x < kCellWidth; x++)
                if (g.levels[y * kCellWidth + x]) {
                    first = first < 0 || static_cast<int>(x) < first ? static_cast<int>(x) : first;
                    last = static_cast<int>(x) > last ? static_cast<int>(x) : last;
                }
        /* The width entry: the first and the last inked column (x3_xglFontGetGlyphWidth). The game's
         * blank glyphs hold 0 and 19. */
        uint8_t *entry = out.data() + kFontSpanTableOffset + static_cast<size_t>(g.glyph) * 2;
        if (g.no_width) {
            entry[0] = 0;
            entry[1] = 19;
        } else if (g.left >= 0) {
            entry[0] = static_cast<uint8_t>(g.left);
            entry[1] = static_cast<uint8_t>(g.right);
        } else if (first < 0) {
            return fail(why, path, g.line, "the glyph has no ink: give the width as <left> <right> or 'none'");
        } else {
            entry[0] = static_cast<uint8_t>(first);
            entry[1] = static_cast<uint8_t>(last);
        }
        lines.push_back("glyph cell " + std::to_string(g.glyph + kProportionalBase) + ", width slot " +
                        std::to_string(g.glyph) + ": left " + std::to_string(entry[0]) + " right " +
                        std::to_string(entry[1]));
    }
    if (!build_font_twin(out.data(), out.size(), twin, why)) {
        why = "the drawn font does not convert: " + why;
        return false;
    }
    return true;
}

int glyph_patch(ZfsSystem *files, const char *patch_path,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*note)(void *user, const char *text), void *user, char *error, size_t error_size) {
    auto copy_error = [&](const std::string &text) {
        if (error && error_size)
            std::snprintf(error, error_size, "%s", text.c_str());
    };
    if (!files || !patch_path || !file)
        return Z_ERROR_INVALID_ARGUMENT;
    std::string font, why;
    if (!zgc::parse_glyph_patch_font(patch_path, font, why)) {
        copy_error(why);
        return Z_ERROR_FORMAT;
    }
    std::vector<uint8_t> bytes;
    if (ZfsFile *f = zfs_open(files, font.c_str())) {
        bytes.resize(static_cast<size_t>(zfs_size(f)));
        if (zfs_read(f, 0, bytes.data(), static_cast<int64_t>(bytes.size())) != Z_OK)
            bytes.clear();
        zfs_close(f);
    }
    if (bytes.empty()) {
        copy_error("the game has no font file " + font);
        return Z_ERROR_NOT_FOUND;
    }
    std::vector<uint8_t> out;
    std::vector<std::string> lines;
    if (!apply_glyph_patch(patch_path, bytes, font, out, lines, why)) {
        copy_error(why);
        return Z_ERROR_FORMAT;
    }
    if (note)
        for (const std::string &line : lines)
            note(user, line.c_str());
    file(user, font.c_str(), out.data(), out.size());
    return Z_OK;
}

} // namespace x3
