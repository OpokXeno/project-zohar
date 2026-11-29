/* The text of the games as people read it: the bytes the games' fonts draw (EUC-JP with the fonts'
 * control codes) turned into UTF-8 with tags, and back. Shared by the games' text hooks
 * (zgame.h, ZGameModding.text_export, text_import); docs/base/text-forms.md describes the form.
 *
 *   a printable ASCII character        itself
 *   a two-byte EUC-JP character        the same character in UTF-8, when the font draws it
 *   0x0a, 0x09                         a line break, a tab
 *   a control code of the font         {XX YY ...}: the code and its operand bytes in hexadecimal; a
 *                                      code whose operands are all printable characters alone, {XX}
 *   a byte that is no character        {XX}, the same form
 *   '{' and '}'                        {{ and }}
 *   Episode I: #xx, ##                 the glyph escape #xx as the character its glyph shows
 *                                      (#23 is a), or {#xx}; ## is #
 *   {jis} at the start                 a text written in Japanese that the game's font does not
 *                                      draw (Episode II's English font holds Latin letters in the
 *                                      kana rows): its two-byte characters as the JIS characters
 *                                      they were written as
 *
 * Decoding gives a character only where encoding that character gives the same bytes again, so
 * every text decodes and encodes back byte for byte. */
#ifndef ZOHAR_ZGC_GAME_TEXT_H
#define ZOHAR_ZGC_GAME_TEXT_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace zgc {

const uint32_t kNoGlyph = 0, kJisGlyph = 0xFFFFFFFFu;

/* The mark at the start of a text written in Japanese for another font than the one that draws it
 * (see the form above): its two-byte characters are the JIS X 0208 characters it was written with. */
const char kJisMark[] = "{jis}";

/* What a game's font takes. */
struct GameTextFont {
    /* The operand bytes of each control code (bytes below 0x20), 255 for the two whose count
     * depends on the operands: 8 (a position, 1 + the sizes of the parts its flag byte names) and
     * 21 (a configuration, 1 + its first operand). */
    const uint8_t *control_sizes = nullptr;  /* 32 entries */
    const uint8_t *position_sizes = nullptr; /* 8 entries, the size of each part of code 8 */
    /* Whether the font draws the two-byte character high, low (both 0xa1 or more). */
    bool (*draws)(uint8_t high, uint8_t low) = nullptr;
    /* A font whose glyphs differ from JIS X 0208 at some codes: the character the glyph of high, low
     * shows, kNoGlyph where the font draws nothing, kJisGlyph where it draws the JIS character. */
    uint32_t (*glyph_char)(uint8_t high, uint8_t low) = nullptr;
    /* Episode I's glyph escapes: '#' and two hexadecimal digits select glyph xx of the font's
     * proportional block, "##" is '#'. escape_chars[xx] is the Unicode character the glyph shows,
     * 0 for one written as a tag. Null for a font without escapes. */
    const uint32_t *escape_chars = nullptr;
};

/* The readable form of bytes in the game's encoding. */
std::string decode_game_text(const GameTextFont &font, const std::string &bytes);
/* The bytes of a readable text. False with the reason in error: an unknown tag, a brace not
 * closed, a character the font cannot draw (named with its code point). */
bool encode_game_text(const GameTextFont &font, const std::string &text, std::string &bytes, std::string &error);

/* The size of the control code at p (the code and its operands), at most left. */
size_t game_text_control_size(const GameTextFont &font, const uint8_t *p, size_t left);

} // namespace zgc

#endif
