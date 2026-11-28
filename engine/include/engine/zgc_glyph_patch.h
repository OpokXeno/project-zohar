/* Glyph patches: new or redrawn glyphs of a font file of the games (engine/zgc_font_twin.h), for a
 * translation's mod. Shared by the games' modding hooks (zgame.h, ZGameModding.glyph_patch).
 *
 * A glyph patch is a text file that names a font and the glyphs it draws:
 *
 *   # a comment
 *   font data\font1.tex
 *   glyph escape b0          a glyph of the proportional block by the game's code for it (the
 *                            word and the rule that turns the code into a cell and a width
 *                            entry belong to the game: GlyphPatchRules)
 *   width auto               its width entry: auto (the inked columns), none, or <left> <right>
 *   |       ####         |   24 rows of 20 pixels between bars: ' ' transparent, '.' '+' '#'
 *   ...                      the grey levels 1 to 3
 *   glyph cell 283           any cell of the font by number (no width entry)
 *   image a_glyph.png        instead of rows: a 20 x 24 picture beside the patch, its grey
 *                            rounded to the four levels
 *
 * The patch holds only the glyphs it draws, so it carries none of the game's own glyphs. */
#ifndef ZOHAR_ZGC_GLYPH_PATCH_H
#define ZOHAR_ZGC_GLYPH_PATCH_H

#include "engine/zgc_font_twin.h"

#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

/* What a game's patches name a proportional glyph by. */
struct GlyphPatchRules {
    FontFileLayout layout;
    const char *code_word; /* the word after "glyph": "escape" in Episode I, "proportional" in Episode II */
    uint32_t code_count;   /* the codes from 0 */
    /* The width entry of a code. Its cell is layout.first_proportional_cell + code. */
    uint32_t (*slot_of)(uint32_t code);
};

/* A patch applied to a font file. */
struct GlyphPatchResult {
    std::string font;             /* the game path the patch names */
    std::vector<uint8_t> file;    /* the font file with the glyphs drawn */
    std::vector<uint8_t> twin;    /* its twin */
    uint8_t content_key[16] = {}; /* the twin's content key */
    size_t glyphs = 0;
    std::vector<std::string> lines; /* a line per glyph with its width entry */
};

/* The game path of the font the patch at path names. False with the reason in error. */
bool parse_glyph_patch_font(const std::string &path, std::string &font, std::string &error);
/* Applies the patch at path to the bytes of the font it names. False with the reason in error (the
 * patch's file and line for a fault in it). */
bool apply_glyph_patch(const GlyphPatchRules &rules, const std::string &path, const std::vector<uint8_t> &font_file,
                       GlyphPatchResult &result, std::string &error);

} // namespace zgc

#endif
