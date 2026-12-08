/* Glyph patches of Episode III's fonts (zgame.h, ZGameModding.glyph_patch, docs/x3/tables.md).
 *
 * The patch has the text form of the other games' patches (engine/zgc_glyph_patch.h), with the words
 * of Episode III's font (x3_font_twin.h):
 *
 *   font mnu\us\font1.bin
 *   glyph byte e9            the glyph a single byte of a text from 0x80 draws, the character of the
 *                            Windows-1252 block: glyph b + 128, drawn in the fixed picture and in the
 *                            proportional picture, with its width entry
 *   glyph proportional 41    a glyph below 0x180 by its glyph number (hexadecimal): the proportional
 *                            picture and the width entry
 *   glyph cell 283           any picture of the font by glyph number 0 to 4095 (no width entry)
 *   width auto               auto (the inked columns), none, or <left> <right> from 0 to 19
 *   |       ####         |   24 rows of 20 pixels between bars: ' ' '.' '+' '#' the levels 0 to 3
 *   image a_glyph.png        instead of rows: a 20 x 24 picture beside the patch
 *
 * The program builds the font's sheets from the font file itself when the game loads it
 * (xgl_font.c, x3_font_bytes_set), so the patch gives only the font file, which a mod puts in place
 * of the game's. */
#ifndef ZOHAR_X3_GLYPH_PATCH_H
#define ZOHAR_X3_GLYPH_PATCH_H

#include "zohar/zgame.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x3 {

/* Applies the patch at path to the bytes of the font it names. False with the reason (the patch's
 * file and line for a fault in it). lines gets a line for each glyph drawn. */
bool apply_glyph_patch(const std::string &path, const std::vector<uint8_t> &font_file, std::string &font,
                       std::vector<uint8_t> &out, std::vector<std::string> &lines, std::string &why);

int glyph_patch(ZfsSystem *files, const char *patch_path,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*note)(void *user, const char *text), void *user, char *error, size_t error_size);

} // namespace x3

#endif
