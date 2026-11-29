/* The readable form of the games' text: see zgc_game_text.h. */
#include "engine/zgc_game_text.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace zgc {

namespace {

struct JisPair {
    uint16_t code;
    uint32_t unicode;
};

const JisPair kJis[] = {
#include "zgc_jis_table.inc"
};

/* The JIS X 0208 characters both ways. */
struct Jis {
    std::unordered_map<uint16_t, uint32_t> to_unicode;
    std::unordered_map<uint32_t, uint16_t> to_code;
    Jis() {
        for (const JisPair &p : kJis) {
            to_unicode[p.code] = p.unicode;
            to_code.emplace(p.unicode, p.code);
        }
    }
};

const Jis &jis() {
    static const Jis table;
    return table;
}

void put_utf8(std::string &out, uint32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

/* The code point at text[at], its length in n; false for bytes that are not UTF-8. */
bool get_utf8(const std::string &text, size_t at, uint32_t &c, size_t &n) {
    const uint8_t b = static_cast<uint8_t>(text[at]);
    if (b < 0x80) {
        c = b;
        n = 1;
        return true;
    }
    n = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 0;
    if (n == 0 || at + n > text.size())
        return false;
    c = b & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
    for (size_t i = 1; i < n; i++) {
        const uint8_t next = static_cast<uint8_t>(text[at + i]);
        if ((next & 0xC0) != 0x80)
            return false;
        c = c << 6 | (next & 0x3F);
    }
    return true;
}

int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

bool lower_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

const char kHex[] = "0123456789abcdef";

void put_hex(std::string &out, uint8_t b) {
    out += kHex[b >> 4];
    out += kHex[b & 15];
}

/* The escape of a code point, -1 for none. */
int escape_of(const GameTextFont &font, uint32_t c) {
    if (!font.escape_chars || c == 0)
        return -1;
    for (int xx = 0; xx < 256; xx++)
        if (font.escape_chars[xx] == c)
            return xx;
    return -1;
}

/* The characters of a font whose glyphs differ from JIS X 0208 at some codes, both ways. */
struct Glyphs {
    std::unordered_map<uint16_t, uint32_t> to_char;
    std::unordered_map<uint32_t, uint16_t> to_code;
};

const Glyphs *glyphs_of(const GameTextFont &font) {
    if (!font.glyph_char)
        return nullptr;
    static std::mutex lock;
    static std::unordered_map<uintptr_t, Glyphs> made;
    std::lock_guard<std::mutex> guard(lock);
    auto at = made.find(reinterpret_cast<uintptr_t>(font.glyph_char));
    if (at != made.end())
        return &at->second;
    Glyphs &g = made[reinterpret_cast<uintptr_t>(font.glyph_char)];
    for (int high = 0xA1; high <= 0xFE; high++)
        for (int low = 0xA1; low <= 0xFE; low++) {
            const uint32_t c = font.glyph_char(static_cast<uint8_t>(high), static_cast<uint8_t>(low));
            if (c == kJisGlyph)
                continue;
            const uint16_t code = static_cast<uint16_t>(high << 8 | low);
            g.to_char[code] = c;
            if (c != kNoGlyph)
                g.to_code.emplace(c, code);
        }
    return &g;
}

/* Whether a text was written in Japanese for another font than the one that draws it: every
 * two-byte character of it is a JIS X 0208 character, and at least one of them is a code where the
 * font draws nothing (a font that holds other glyphs at some codes, as Episode II's English font
 * holds Latin letters in the kana rows). Such a text, left in the data by the developers, is read
 * as the JIS characters it was written with, marked {jis}. */
bool written_in_jis(const GameTextFont &font, const uint8_t *p, size_t size) {
    if (!font.glyph_char)
        return false;
    bool undrawn = false;
    for (size_t i = 0; i < size;) {
        const uint8_t b = p[i];
        if (b < 0x20) {
            i += game_text_control_size(font, p + i, size - i);
            continue;
        }
        if (b >= 0xA1 && i + 1 < size && p[i + 1] >= 0xA1) {
            const uint16_t code = static_cast<uint16_t>(b << 8 | p[i + 1]);
            if (jis().to_unicode.find(code) == jis().to_unicode.end())
                return false;
            if (font.glyph_char(b, p[i + 1]) == kNoGlyph)
                undrawn = true;
            i += 2;
            continue;
        }
        if (b >= 0x80)
            return false;
        i++;
    }
    return undrawn;
}

/* The character the font draws for code: 0 for none. */
uint32_t char_of(const GameTextFont &font, uint16_t code) {
    if (const Glyphs *g = glyphs_of(font)) {
        auto at = g->to_char.find(code);
        if (at != g->to_char.end())
            return at->second;
    }
    auto at = jis().to_unicode.find(code);
    return at == jis().to_unicode.end() ? 0 : at->second;
}

/* Whether the font gives code point c by a two-byte character, which then is in code. */
bool euc_of(const GameTextFont &font, uint32_t c, uint16_t &code) {
    if (const Glyphs *g = glyphs_of(font)) {
        auto own = g->to_code.find(c);
        if (own != g->to_code.end()) {
            code = own->second;
            return true;
        }
    }
    auto at = jis().to_code.find(c);
    if (at == jis().to_code.end())
        return false;
    code = at->second;
    if (char_of(font, code) != c)
        return false;
    return !font.draws || font.draws(static_cast<uint8_t>(code >> 8), static_cast<uint8_t>(code));
}

} // namespace

size_t game_text_control_size(const GameTextFont &font, const uint8_t *p, size_t left) {
    if (left == 0)
        return 0;
    size_t operands = 0;
    const uint8_t code = p[0];
    if (code < 0x20 && font.control_sizes) {
        operands = font.control_sizes[code];
        if (operands == 255) {
            operands = 0;
            if (code == 8 && left > 1 && font.position_sizes) {
                operands = 1;
                for (int bit = 0; bit < 8; bit++)
                    if (p[1] & (1u << bit))
                        operands += font.position_sizes[bit];
            } else if (code == 21 && left > 1) {
                operands = static_cast<size_t>(p[1]) + 1;
            }
        }
    }
    return operands + 1 < left ? operands + 1 : left;
}

std::string decode_game_text(const GameTextFont &font, const std::string &bytes) {
    std::string out;
    const uint8_t *p = reinterpret_cast<const uint8_t *>(bytes.data());
    const size_t size = bytes.size();
    const bool jis_text = written_in_jis(font, p, size);
    if (jis_text)
        out += kJisMark;
    for (size_t i = 0; i < size;) {
        const uint8_t b = p[i];
        if (b == '\n' || b == '\t') {
            out += static_cast<char>(b);
            i++;
        } else if (b < 0x20 || b == 0x7F) {
            /* A control code with its operands, when one of them is no printable character: a code
             * followed by plain letters (text written for code of the game that reads the code
             * itself) keeps the letters readable. Either way the bytes come back the same. */
            size_t n = b == 0x7F ? 1 : game_text_control_size(font, p + i, size - i);
            bool printable = true;
            for (size_t k = 1; k < n; k++)
                printable = printable && p[i + k] >= 0x20 && p[i + k] < 0x7F;
            if (printable)
                n = 1;
            out += '{';
            for (size_t k = 0; k < n; k++) {
                if (k)
                    out += ' ';
                put_hex(out, p[i + k]);
            }
            out += '}';
            i += n;
        } else if (b == '{' || b == '}') {
            out += static_cast<char>(b);
            out += static_cast<char>(b);
            i++;
        } else if (b == '#' && font.escape_chars) {
            if (i + 1 < size && p[i + 1] == '#') {
                out += '#';
                i += 2;
            } else if (i + 2 < size && hex_value(static_cast<char>(p[i + 1])) >= 0 &&
                       hex_value(static_cast<char>(p[i + 2])) >= 0) {
                const int xx = hex_value(static_cast<char>(p[i + 1])) * 16 + hex_value(static_cast<char>(p[i + 2]));
                const uint32_t c = font.escape_chars[xx];
                uint16_t code = 0;
                if (c >= 0x80 && escape_of(font, c) == xx && !euc_of(font, c, code) &&
                    lower_hex(static_cast<char>(p[i + 1])) && lower_hex(static_cast<char>(p[i + 2]))) {
                    put_utf8(out, c);
                } else {
                    out += "{#";
                    out += static_cast<char>(p[i + 1]);
                    out += static_cast<char>(p[i + 2]);
                    out += '}';
                }
                i += 3;
            } else {
                out += "{23}";
                i++;
            }
        } else if (b < 0x80) {
            out += static_cast<char>(b);
            i++;
        } else if (b >= 0xA1 && i + 1 < size && p[i + 1] >= 0xA1) {
            const uint16_t code = static_cast<uint16_t>(b << 8 | p[i + 1]);
            if (jis_text) {
                put_utf8(out, jis().to_unicode.at(code));
                i += 2;
                continue;
            }
            const uint32_t c = char_of(font, code);
            uint16_t back = 0;
            if (c != 0 && euc_of(font, c, back) && back == code && escape_of(font, c) < 0) {
                put_utf8(out, c);
            } else {
                out += '{';
                put_hex(out, b);
                out += ' ';
                put_hex(out, p[i + 1]);
                out += '}';
            }
            i += 2;
        } else {
            out += '{';
            put_hex(out, b);
            out += '}';
            i++;
        }
    }
    return out;
}

bool encode_game_text(const GameTextFont &font, const std::string &text, std::string &bytes, std::string &error) {
    bytes.clear();
    const bool jis_text = text.compare(0, std::strlen(kJisMark), kJisMark) == 0;
    for (size_t i = jis_text ? std::strlen(kJisMark) : 0; i < text.size();) {
        const char ch = text[i];
        if (ch == '{') {
            if (i + 1 < text.size() && text[i + 1] == '{') {
                bytes += '{';
                i += 2;
                continue;
            }
            const size_t end = text.find('}', i + 1);
            if (end == std::string::npos) {
                error = "a { is not closed (write {{ for the character {)";
                return false;
            }
            const std::string tag = text.substr(i + 1, end - i - 1);
            if (font.escape_chars && tag.size() == 3 && tag[0] == '#' && hex_value(tag[1]) >= 0 &&
                hex_value(tag[2]) >= 0) {
                bytes += '#';
                bytes += tag[1];
                bytes += tag[2];
            } else {
                /* Bytes in hexadecimal, separated by spaces. */
                std::string tagged;
                size_t k = 0;
                while (k < tag.size()) {
                    if (tag[k] == ' ') {
                        k++;
                        continue;
                    }
                    if (k + 1 >= tag.size() || hex_value(tag[k]) < 0 || hex_value(tag[k + 1]) < 0 ||
                        (k + 2 < tag.size() && tag[k + 2] != ' ')) {
                        tagged.clear();
                        break;
                    }
                    tagged += static_cast<char>(hex_value(tag[k]) * 16 + hex_value(tag[k + 1]));
                    k += 2;
                }
                if (tagged.empty()) {
                    error = "{" + tag + "} is no tag: a tag holds bytes in hexadecimal, such as {0c 80 80 80}" +
                            std::string(font.escape_chars ? ", or a glyph escape such as {#b0}" : "") +
                            " (write {{ and }} for the characters { and })";
                    return false;
                }
                bytes += tagged;
            }
            i = end + 1;
            continue;
        }
        if (ch == '}') {
            if (i + 1 < text.size() && text[i + 1] == '}') {
                bytes += '}';
                i += 2;
                continue;
            }
            error = "a } stands alone (write }} for the character })";
            return false;
        }
        uint32_t c = 0;
        size_t n = 0;
        if (!get_utf8(text, i, c, n)) {
            error = "the text is not UTF-8";
            return false;
        }
        if (c == '\n' || c == '\t') {
            bytes += static_cast<char>(c);
        } else if (c < 0x20 || c == 0x7F) {
            char why[96];
            std::snprintf(why, sizeof(why), "the control character U+%04X is no text (write it as a tag {%02x})",
                          static_cast<unsigned>(c), static_cast<unsigned>(c));
            error = why;
            return false;
        } else if (c < 0x80) {
            bytes += static_cast<char>(c);
            if (c == '#' && font.escape_chars)
                bytes += '#';
        } else if (jis_text) {
            auto at = jis().to_code.find(c);
            if (at == jis().to_code.end()) {
                std::string shown;
                put_utf8(shown, c);
                char why[160];
                std::snprintf(why, sizeof(why), "the character %s (U+%04X) is no JIS X 0208 character, which a text marked {jis} holds",
                              shown.c_str(), static_cast<unsigned>(c));
                error = why;
                return false;
            }
            bytes += static_cast<char>(at->second >> 8);
            bytes += static_cast<char>(at->second & 0xFF);
        } else {
            uint16_t code = 0;
            const int xx = escape_of(font, c);
            if (xx >= 0 && !euc_of(font, c, code)) {
                bytes += '#';
                bytes += kHex[xx >> 4];
                bytes += kHex[xx & 15];
            } else if (euc_of(font, c, code)) {
                bytes += static_cast<char>(code >> 8);
                bytes += static_cast<char>(code & 0xFF);
            } else {
                std::string shown;
                put_utf8(shown, c);
                char why[160];
                std::snprintf(why, sizeof(why), "the font of the game cannot draw the character %s (U+%04X)",
                              shown.c_str(), static_cast<unsigned>(c));
                error = why;
                return false;
            }
        }
        i += n;
    }
    return true;
}

} // namespace zgc
