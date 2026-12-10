/* Episode II's text for mods: see x2_text_forms.h. */
#include "x2_text_forms.h"

#include "x2_convert.h"

#include "engine/zgc_font_twin.h"
#include "engine/zgc_game_text.h"
#include "engine/zgc_text_table.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace x2 {

namespace {

/* ---- The font ---- */

/* The operand bytes of the font's control codes (xglFontGetSPcodeSize). */
const uint8_t kControlSizes[32] = {0, 1, 1, 1, 1, 1,   3, 0, 255, 0, 0, 0, 3, 1, 5, 3,
                                   5, 6, 2, 2, 0, 255, 4, 7, 1,   1, 0, 1, 0, 0, 0, 0};
const uint8_t kPositionSizes[8] = {2, 2, 3, 2, 2, 0, 0, 0};

/* The characters of Windows code page 1252 from 0x80 to 0x9f, 0 where it has none. */
const uint32_t kCp1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                              0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                              0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

uint32_t latin(uint32_t byte) {
    return byte < 0xA0 ? (kCp1252[byte - 0x80] ? kCp1252[byte - 0x80] : zgc::kNoGlyph) : byte;
}

/* The glyphs of the English release's fonts: the rows of the kana hold Latin letters. The font code
 * draws a code of the hiragana row with proportional glyph low + 31 and one of the katakana row
 * with low + 127 (x2_xglFontGetGlyphIndex). Glyphs 192 to 196 are a, e and e with accents, A with
 * a diaeresis and the registered sign, glyphs 197 to 255 are empty, and glyphs 256 to 381 are the
 * characters 0x80 to 0xfd of code page 1252. */
uint32_t english_glyph(uint8_t high, uint8_t low) {
    if (high == 0xA4) {
        const uint32_t glyph = low + 31u;
        static const uint32_t kAccents[5] = {0x00E4, 0x00E9, 0x00EA, 0x00C4, 0x00AE};
        if (glyph >= 192 && glyph <= 196)
            return kAccents[glyph - 192];
        return glyph >= 256 ? latin(0x80 + glyph - 256) : zgc::kNoGlyph;
    }
    if (high == 0xA5)
        return latin(0x80 + low + 127u - 256);
    return zgc::kJisGlyph;
}

const zgc::GameTextFont &jis_font() {
    static const zgc::GameTextFont f = [] {
        zgc::GameTextFont made;
        made.control_sizes = kControlSizes;
        made.position_sizes = kPositionSizes;
        return made;
    }();
    return f;
}

const zgc::GameTextFont &english_font() {
    static const zgc::GameTextFont f = [] {
        zgc::GameTextFont made = jis_font();
        made.glyph_char = english_glyph;
        return made;
    }();
    return f;
}

/* The fonts of the data of the export or import running on this thread (fonts_of). */
thread_local const zgc::GameTextFont *current_font = nullptr;

const zgc::GameTextFont &font() {
    return current_font ? *current_font : english_font();
}

std::string lower_text(std::string text) {
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return text;
}

bool ends_with(const std::string &text, const std::string &suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool read_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &out) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    out.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = out.empty() || zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

void put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int k = 0; k < 4; k++)
        out.push_back(static_cast<uint8_t>(v >> (8 * k)));
}

bool c_string(const uint8_t *data, size_t size, size_t at, std::string &out) {
    if (at >= size)
        return false;
    const void *end = std::memchr(data + at, 0, size - at);
    if (!end)
        return false;
    out.assign(reinterpret_cast<const char *>(data) + at, static_cast<const uint8_t *>(end) - (data + at));
    return true;
}

/* ---- Message libraries ---- */

bool is_message_library(const std::vector<uint8_t> &d) {
    return d.size() >= 0x40 && std::memcmp(d.data(), "SBL ", 4) == 0;
}

/* The file of a library: the header of 16 words, the offsets of the entries, the texts each with
 * its zero, padded to a multiple of 4 bytes. */
std::vector<uint8_t> build_library(const std::vector<std::string> &entries, uint32_t flags, uint32_t name_count) {
    std::vector<uint8_t> out;
    const uint32_t header[7] = {0x204C4253u, flags, static_cast<uint32_t>(entries.size()),           name_count,
                                0,           0x40,  static_cast<uint32_t>(0x40 + 4 * entries.size())};
    for (uint32_t w : header)
        put32(out, w);
    out.resize(0x40, 0);
    uint32_t at = 0;
    for (const std::string &e : entries) {
        put32(out, at);
        at += static_cast<uint32_t>(e.size() + 1);
    }
    for (const std::string &e : entries) {
        out.insert(out.end(), e.begin(), e.end());
        out.push_back(0);
    }
    while (out.size() % 4)
        out.push_back(0);
    return out;
}

struct Library {
    std::vector<std::string> entries;
    uint32_t flags = 0, name_count = 0;
};

/* The entries of a library, which must have the layout build_library writes, so that a library
 * written again with the same entries is the same file. */
bool read_library(const std::vector<uint8_t> &d, Library &library, std::string &error) {
    if (!is_message_library(d)) {
        error = "not a message library";
        return false;
    }
    library.flags = le32(d.data() + 4);
    const uint32_t count = le32(d.data() + 8);
    library.name_count = le32(d.data() + 12);
    const uint32_t index = le32(d.data() + 0x14), data = le32(d.data() + 0x18);
    if (index != 0x40 || count > d.size() / 4 || data != 0x40 + 4 * static_cast<uint64_t>(count) || data > d.size()) {
        error = "the library's header does not fit its file";
        return false;
    }
    library.entries.clear();
    for (uint32_t i = 0; i < count; i++) {
        std::string text;
        if (!c_string(d.data(), d.size(), data + static_cast<size_t>(le32(d.data() + index + 4 * i)), text)) {
            error = "an entry lies outside the library";
            return false;
        }
        library.entries.push_back(text);
    }
    if (build_library(library.entries, library.flags, library.name_count) != d) {
        error = "the library does not have the layout of the game's libraries";
        return false;
    }
    return true;
}

/* ---- How a script uses the entries of its library ---- */

/* The instructions of the script machine by their length in 16-bit words (0 for switch, whose
 * length is 5 + 4 per case). An instruction of length 3 has one 32-bit operand, low half first. */
const int kOpLength[] = {1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 1, 1, 3, 3, 3, 1, 3, 1, 1, 3, 1,
                         1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1};
const int kOpCount = static_cast<int>(sizeof(kOpLength) / sizeof(kOpLength[0]));
enum : int {
    OP_PUSH = 0x03,
    OP_PUSH4 = 0x04,
    OP_PUSH6 = 0x06,
    OP_CALL_NATIVE = 0x15,
    OP_SWITCH = 0x25,
    OP_PUSH_0 = 0x26
};
const uint32_t kKeyTagMask = 0xF00000, kKeyTagEntry = 0x200000;

/* The engine calls whose arguments name a file, an effect, a motion or a part: an entry passed
 * there is a name, not a text. 0 for every argument. */
struct NameArgument {
    const char *method;
    int argument;
};
const NameArgument kNameArguments[] = {
    {"setNumber", 3},        {"mpeg2", 1}, {"adx", 1},   {"adxload", 1},    {"bgm", 1},       {"ldMt", 3},
    {"ldMpDev", 2},          {"ldMnt", 1}, {"ldSnd", 1}, {"streamPlay", 0}, {"partsHide", 2}, {"partsShow", 2},
    {"setKowaremonoAll", 3},
};

struct EntryUse {
    bool text = false, name = false;
    std::string native;  /* the first engine call that shows it */
    std::string speaker; /* cfe.setMes: the entry of its name */
};

/* What the code of an image does with the keys of its library: for each engine call whose
 * arguments the code pushes as constants (value, type, ..., count), the entries among them. */
bool entry_uses(const std::vector<uint8_t> &d, const Library &library, std::vector<EntryUse> &uses) {
    uses.assign(library.entries.size(), EntryUse());
    if (d.size() < 0x40 || std::memcmp(d.data(), "SB  ", 4) != 0)
        return false;
    const uint32_t import_count = le32(d.data() + 16), code_offset = le32(d.data() + 20),
                   global_offset = le32(d.data() + 24), import_offset = le32(d.data() + 36);
    if (code_offset != 0x40 || global_offset < code_offset || global_offset > d.size() || import_offset > d.size() ||
        import_offset + 4 * static_cast<uint64_t>(import_count) > d.size())
        return false;
    std::vector<std::string> methods;
    const size_t strings = import_offset + 4 * static_cast<size_t>(import_count);
    for (uint32_t i = 0; i < import_count; i++) {
        const uint32_t word = le32(d.data() + import_offset + 4 * i);
        std::string owner, method;
        c_string(d.data(), d.size(), strings + (word >> 16), owner);
        c_string(d.data(), d.size(), strings + (word & 0xFFFF), method);
        methods.push_back(owner + "." + method);
    }
    std::vector<uint16_t> code;
    for (uint32_t at = code_offset; at + 1 < global_offset; at += 2)
        code.push_back(static_cast<uint16_t>(d[at] | d[at + 1] << 8));
    struct Ins {
        int op;
        int32_t operand;
    };
    std::vector<Ins> list;
    for (size_t pos = 0; pos < code.size();) {
        const int op = code[pos];
        if (op >= kOpCount)
            return false;
        size_t length = static_cast<size_t>(kOpLength[op]);
        int32_t operand = 0;
        if (op == OP_SWITCH) {
            if (pos + 5 > code.size())
                return false;
            const int32_t count = static_cast<int32_t>(code[pos + 1] | static_cast<uint32_t>(code[pos + 2]) << 16);
            if (count < 0)
                return false;
            length = 5 + 4 * static_cast<size_t>(count);
        } else if (length == 3) {
            if (pos + 3 > code.size())
                return false;
            operand = static_cast<int32_t>(code[pos + 1] | static_cast<uint32_t>(code[pos + 2]) << 16);
        }
        list.push_back({op, operand});
        pos += length;
    }
    auto constant = [&](size_t k, int32_t &value) {
        const Ins &ins = list[k];
        if (ins.op == OP_PUSH || ins.op == OP_PUSH4 || ins.op == OP_PUSH6) {
            value = ins.operand;
            return true;
        }
        if (ins.op >= OP_PUSH_0 && ins.op <= OP_PUSH_0 + 7) {
            value = ins.op == OP_PUSH_0 || ins.op == OP_PUSH_0 + 1 ? 0 : ins.op - OP_PUSH_0 - 1;
            return true;
        }
        return false;
    };
    auto entry_of = [&](size_t k) -> int {
        if (list[k].op != OP_PUSH6)
            return -1;
        const uint32_t key = static_cast<uint32_t>(list[k].operand);
        if ((key & kKeyTagMask) != kKeyTagEntry)
            return -1;
        const uint32_t n = key & ~kKeyTagMask;
        return n < library.entries.size() ? static_cast<int>(n) : -1;
    };
    for (size_t k = 0; k < list.size(); k++) {
        if (list[k].op != OP_CALL_NATIVE || list[k].operand < 0 ||
            static_cast<size_t>(list[k].operand) >= methods.size())
            continue;
        const std::string &call = methods[static_cast<size_t>(list[k].operand)];
        const std::string method = call.substr(call.find('.') + 1);
        int32_t count = 0;
        if (k == 0 || !constant(k - 1, count) || count < 0 || count > 16 || k < 1 + 2 * static_cast<size_t>(count))
            continue;
        std::vector<int> args(static_cast<size_t>(count) + 1, -1);
        bool simple = true;
        for (int a = count; a >= 1 && simple; a--) {
            const size_t value = k - 1 - 2 * static_cast<size_t>(count - a + 1);
            int32_t type = 0;
            simple = constant(value + 1, type) &&
                     (constant(value, type) || list[value].op == 0x08 || list[value].op == 0x09);
            args[static_cast<size_t>(a)] = entry_of(value);
        }
        if (!simple)
            continue;
        for (int a = 1; a <= count; a++) {
            const int e = args[static_cast<size_t>(a)];
            if (e < 0)
                continue;
            bool name = false;
            for (const NameArgument &n : kNameArguments)
                if (method == n.method && (n.argument == 0 || n.argument == a))
                    name = true;
            EntryUse &use = uses[static_cast<size_t>(e)];
            if (name) {
                use.name = true;
                continue;
            }
            if (!use.text) {
                use.native = call;
                if (method == "setMes" && count == 5 && a == 1 && args[4] >= 0)
                    use.speaker = library.entries[static_cast<size_t>(args[4])];
            }
            use.text = true;
        }
    }
    return true;
}

/* The speaker a text names at its start, "[Name]text". */
std::string speaker_of(const std::string &text) {
    if (text.size() < 3 || text[0] != '[')
        return std::string();
    const size_t end = text.find(']');
    return end == std::string::npos || end < 2 ? std::string() : text.substr(1, end - 1);
}

/* Whether a text shows something: what is left without the font's commands $...; holds a
 * character other than a space. */
bool shows_something(const std::string &text) {
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '$') {
            const size_t end = text.find(';', i);
            if (end == std::string::npos)
                return true;
            i = end;
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c > ' ')
            return true;
    }
    return false;
}

/* The libraries the game reads: those of the places (cf\en\scNNNN.sbl, beside the image
 * cf\scNNNN.sb) and of the battles (model\map\en\E2_xxx.sbl, beside model\map\E2_xxx.bin). */
struct LibraryPlace {
    std::string table;
    std::string image;
};

bool library_place(const std::string &path, LibraryPlace &place) {
    const std::string lower = lower_text(path);
    const size_t slash = path.rfind('\\');
    if (slash == std::string::npos || !ends_with(lower, ".sbl"))
        return false;
    const std::string name = path.substr(slash + 1, path.size() - slash - 5);
    if (lower.rfind("cf\\en\\", 0) == 0 && slash == 5) {
        place = {"scenes/" + name + ".csv", "cf\\" + name + ".sb"};
        return true;
    }
    if (lower.rfind("model\\map\\en\\", 0) == 0 && slash == 12) {
        place = {"battles/" + name + ".csv", "model\\map\\" + name + ".bin"};
        return true;
    }
    return false;
}

std::string table_library(const std::string &table) {
    if (table.rfind("scenes/", 0) == 0 && ends_with(table, ".csv"))
        return "cf\\en\\" + table.substr(7, table.size() - 11) + ".sbl";
    if (table.rfind("battles/", 0) == 0 && ends_with(table, ".csv"))
        return "model\\map\\en\\" + table.substr(8, table.size() - 12) + ".sbl";
    return std::string();
}

struct LibraryRow {
    size_t entry;
    std::string context;
};

/* The rows of a library: every entry but the names, the empty ones and the "NULL" that ends a list. */
std::vector<LibraryRow> library_rows(ZfsSystem *files, const Library &library, const std::string &image) {
    std::vector<EntryUse> uses;
    std::vector<uint8_t> code;
    if (!read_file(files, image, code) || !entry_uses(code, library, uses))
        uses.assign(library.entries.size(), EntryUse());
    std::vector<LibraryRow> rows;
    for (size_t i = 0; i < library.entries.size(); i++) {
        const std::string &text = library.entries[i];
        const EntryUse &use = uses[i];
        if (text.empty() || text == "NULL" || (use.name && !use.text) || !shows_something(text))
            continue;
        std::string context = zgc::decode_game_text(font(), speaker_of(text));
        if (context.empty())
            context = zgc::decode_game_text(font(), use.speaker);
        if (context.empty())
            context = use.text ? use.native : std::string("library entry");
        rows.push_back({i, context});
    }
    return rows;
}

/* ---- Movie captions ---- */

bool is_caption_file(const std::string &path) {
    const std::string lower = lower_text(path);
    return lower.rfind("movie\\en\\", 0) == 0 && ends_with(lower, ".txt") && lower.find('\\', 9) == std::string::npos;
}

struct Caption {
    size_t start, end; /* the text's bytes in the file */
    std::string time;
};

/* The captions of a file: each line that is no comment (';') with a time and a tab, the text after
 * the tabs. */
std::vector<Caption> captions_of(const std::string &file) {
    std::vector<Caption> out;
    for (size_t at = 0; at < file.size();) {
        size_t eol = file.find('\n', at);
        if (eol == std::string::npos)
            eol = file.size();
        size_t stop = eol > at && file[eol - 1] == '\r' ? eol - 1 : eol;
        if (stop > at && file[at] != ';') {
            const size_t tab = file.find('\t', at);
            if (tab != std::string::npos && tab < stop) {
                size_t text = tab;
                while (text < stop && file[text] == '\t')
                    text++;
                if (text < stop)
                    out.push_back({text, stop, file.substr(at, tab - at)});
            }
        }
        at = eol + 1;
    }
    return out;
}

/* ---- The program's text tables ---- */

struct Unit {
    const char *unit;
    const char *table;
    const char *what;
};

const Unit kUnits[] = {
    {"main", "menus.csv", "the main program"},
    {"ov01", "battle.csv", "the battle"},
    {"ov02", "title.csv", "the title"},
};

struct Cell {
    const char *unit;
    const char *key;
    int size;
};

const Cell kCells[] = {
#include "x2_text_cells.inc"
};

int cell_size(const std::string &unit, const std::string &key) {
    for (const Cell &c : kCells)
        if (unit == c.unit && key == c.key)
            return c.size;
    return 0;
}

std::vector<zgc::TableEntry> merged_table(ZfsSystem *files, const std::string &key) {
    std::vector<std::string> layers;
    for (int depth = 0; depth < 8; depth++) {
        ZfsFile *f = zfs_open_layer(files, key.c_str(), depth);
        if (!f)
            break;
        std::string text(static_cast<size_t>(zfs_size(f)), '\0');
        if (!text.empty() && zfs_read(f, 0, &text[0], static_cast<int64_t>(text.size())) != Z_OK)
            text.clear();
        zfs_close(f);
        layers.push_back(std::move(text));
    }
    std::vector<zgc::TableEntry> entries;
    std::map<std::string, size_t> at;
    for (size_t k = layers.size(); k-- > 0;) {
        for (zgc::TableEntry &e : zgc::parse_text_table(layers[k])) {
            auto known = at.find(e.key);
            if (known != at.end()) {
                const std::string source = entries[known->second].source;
                entries[known->second] = e;
                entries[known->second].source = source;
            } else {
                at[e.key] = entries.size();
                entries.push_back(std::move(e));
            }
        }
    }
    return entries;
}

std::string table_key(const Unit &u) {
    return std::string("text\\") + u.unit + ".en.txt";
}

void emit(void (*row)(void *, const ZGameTextRow *), void *user, const std::string &table, const std::string &id,
          const std::string &context, const std::string &text, const std::string &source) {
    ZGameTextRow r = {table.c_str(), id.c_str(), context.c_str(), text.c_str(), source.c_str()};
    row(user, &r);
}

/* The fonts of the data: those of the English release (english_glyph) when font1.us has them, else
 * JIS X 0208 as the Japanese release draws it. */
const zgc::GameTextFont &fonts_of(ZfsSystem *files) {
    std::vector<uint8_t> data;
    std::vector<uint8_t> sheets[zgc::kFontSheetCount];
    std::string why;
    if (!read_file(files, "font1.us", data))
        return read_file(files, "font1.tex", data) ? jis_font() : english_font();
    if (!zgc::decode_font_sheets(kFontLayout, data.data(), data.size(), sheets, why))
        return english_font();
    auto glyph = [&](uint32_t index) {
        const uint32_t cell = kFontLayout.first_proportional_cell + index;
        const uint32_t per_sheet = zgc::kFontCellsPerRow * zgc::kFontCellRows;
        const std::vector<uint8_t> &sheet = sheets[cell / per_sheet];
        const uint32_t x0 = cell % zgc::kFontCellsPerRow * zgc::kFontCellWidth,
                       y0 = cell % per_sheet / zgc::kFontCellsPerRow * zgc::kFontCellHeight;
        std::vector<uint8_t> pixels;
        for (uint32_t y = 0; y < zgc::kFontCellHeight; y++)
            for (uint32_t x = 0; x < zgc::kFontCellWidth; x++)
                pixels.push_back(sheet[(y0 + y) * zgc::kFontSheetWidth + x0 + x]);
        return pixels;
    };
    /* The English fonts hold the same mark in every slot they leave free (197 and 198 among them),
     * the Japanese ones two kana there. */
    return glyph(193) != glyph(197) && glyph(197) == glyph(198) ? english_font() : jis_font();
}

/* ---- The menus' text files ----
 *
 * yosikawa\MainMenu.txd, Tutorial.txd and Location.txd: a list of the offsets of the texts from the
 * start of the file (as many as the first offset gives room for), then the texts, each ended by a
 * zero byte. The game reads each into a buffer of its own (pt_member.c, save_screen.c) and finds a
 * text by its index (txdTableEntry): the menus' names, help lines and labels, the tutorial, the
 * names of the places on the save screen. */
struct TxdFile {
    const char *path;
    const char *table;
    size_t room; /* the game's buffer for the file */
};

const TxdFile kTxdFiles[] = {
    {"yosikawa\\MainMenu.txd", "menus/MainMenu.csv", 16384},
    {"yosikawa\\Tutorial.txd", "menus/Tutorial.csv", 8192},
    {"yosikawa\\Location.txd", "menus/Location.csv", 0x800},
};

const TxdFile *txd_of_path(const std::string &path) {
    for (const TxdFile &t : kTxdFiles)
        if (path == t.path)
            return &t;
    return nullptr;
}

const TxdFile *txd_of_table(const std::string &table) {
    for (const TxdFile &t : kTxdFiles)
        if (table == t.table)
            return &t;
    return nullptr;
}

bool read_txd(const std::vector<uint8_t> &d, std::vector<std::string> &texts) {
    texts.clear();
    if (d.size() < 4)
        return false;
    const uint32_t first = le32(d.data());
    if (first % 4 || first > d.size() || first == 0)
        return false;
    for (uint32_t i = 0; i < first / 4; i++) {
        std::string text;
        if (!c_string(d.data(), d.size(), le32(d.data() + 4 * i), text))
            return false;
        texts.push_back(text);
    }
    return true;
}

/* The file of texts: the offsets, then the texts in their order. */
std::vector<uint8_t> build_txd(const std::vector<std::string> &texts) {
    std::vector<uint8_t> out;
    size_t at = 4 * texts.size();
    for (const std::string &t : texts) {
        put32(out, static_cast<uint32_t>(at));
        at += t.size() + 1;
    }
    for (const std::string &t : texts) {
        out.insert(out.end(), t.begin(), t.end());
        out.push_back(0);
    }
    return out;
}

std::string stem(const std::string &table) {
    const size_t slash = table.rfind('/');
    return table.substr(slash + 1, table.size() - slash - 5);
}

} // namespace

int text_export(ZfsSystem *files, const char *const *paths, int path_count,
                void (*row)(void *user, const ZGameTextRow *row), void *user, char *error, size_t error_size) {
    (void)error;
    (void)error_size;
    if (!files || !row || (path_count > 0 && !paths))
        return Z_ERROR_INVALID_ARGUMENT;
    std::vector<std::string> sorted;
    for (int i = 0; i < path_count; i++)
        if (paths[i])
            sorted.push_back(paths[i]);
    std::sort(sorted.begin(), sorted.end());
    current_font = &fonts_of(files);
    int count = 0;
    for (const std::string &path : sorted) {
        LibraryPlace place;
        if (library_place(path, place)) {
            std::vector<uint8_t> data;
            Library library;
            std::string why;
            if (!read_file(files, path, data) || !read_library(data, library, why))
                continue;
            const std::string name = stem(place.table);
            for (const LibraryRow &r : library_rows(files, library, place.image)) {
                emit(row, user, place.table, name + ":" + std::to_string(r.entry), r.context,
                     zgc::decode_game_text(font(), library.entries[r.entry]), path);
                count++;
            }
        } else if (const TxdFile *txd = txd_of_path(path)) {
            std::vector<uint8_t> data;
            std::vector<std::string> texts;
            if (!read_file(files, path, data) || !read_txd(data, texts))
                continue;
            const std::string name = stem(txd->table);
            for (size_t k = 0; k < texts.size(); k++) {
                emit(row, user, txd->table, name + ":" + std::to_string(k), "entry " + std::to_string(k),
                     zgc::decode_game_text(font(), texts[k]), path);
                count++;
            }
        } else if (is_caption_file(path)) {
            std::vector<uint8_t> data;
            if (!read_file(files, path, data))
                continue;
            const std::string file(data.begin(), data.end());
            const size_t slash = path.rfind('\\');
            const std::string name = path.substr(slash + 1, path.size() - slash - 5);
            const std::string table = "captions/" + name + ".csv";
            const std::vector<Caption> captions = captions_of(file);
            for (size_t k = 0; k < captions.size(); k++) {
                const std::string text = file.substr(captions[k].start, captions[k].end - captions[k].start);
                if (!shows_something(text))
                    continue;
                emit(row, user, table, name + ":" + std::to_string(k + 1), "at " + captions[k].time,
                     zgc::decode_game_text(font(), text), path);
                count++;
            }
        }
    }
    for (const Unit &u : kUnits) {
        const std::string key = table_key(u);
        for (const zgc::TableEntry &e : merged_table(files, key)) {
            std::string context = u.what;
            if (!e.source.empty())
                context += ", " + e.source;
            emit(row, user, u.table, e.key, context, zgc::decode_game_text(font(), e.bytes), key);
            count++;
        }
    }
    return count;
}

int text_import(ZfsSystem *files, const ZGameTextRow *rows, int count,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*problem)(void *user, int row, const char *text), void *user, char *error, size_t error_size) {
    (void)error;
    (void)error_size;
    if (!files || !file || count < 0 || (count > 0 && !rows))
        return Z_ERROR_INVALID_ARGUMENT;
    auto refuse = [&](int index, const std::string &why) {
        if (problem)
            problem(user, index, why.c_str());
    };
    current_font = &fonts_of(files);
    std::map<std::string, std::vector<int>> by_table;
    for (int i = 0; i < count; i++) {
        if (!rows[i].file || !rows[i].id || !rows[i].text) {
            refuse(i, "the row has no table, id or text");
            continue;
        }
        by_table[rows[i].file].push_back(i);
    }
    for (const auto &table : by_table) {
        const std::string &name = table.first;
        const Unit *unit = nullptr;
        for (const Unit &u : kUnits)
            if (name == u.table)
                unit = &u;
        if (unit) {
            const std::string key = table_key(*unit);
            std::map<std::string, zgc::TableEntry> entries;
            for (zgc::TableEntry &e : merged_table(files, key))
                entries[e.key] = e;
            std::string out = "# Entries of " + key + " that the text tables of mods change.\n";
            int changed = 0;
            for (int i : table.second) {
                auto at = entries.find(rows[i].id);
                if (at == entries.end()) {
                    refuse(i, std::string("the table ") + key + " has no entry " + rows[i].id);
                    continue;
                }
                std::string bytes, why;
                if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                    refuse(i, why);
                    continue;
                }
                if (bytes == at->second.bytes)
                    continue;
                if (zgc::text_conversions(bytes) != zgc::text_conversions(at->second.bytes)) {
                    refuse(i, "the text has the conversions \"" + zgc::text_conversions(bytes) +
                                  "\" where the game passes \"" + zgc::text_conversions(at->second.bytes) +
                                  "\" (keep %d, %s and the others, in their order)");
                    continue;
                }
                const int size = cell_size(unit->unit, rows[i].id);
                if (size > 0 && bytes.size() > static_cast<size_t>(size)) {
                    refuse(i, "the text has " + std::to_string(bytes.size()) + " bytes and the game keeps it in " +
                                  std::to_string(size));
                    continue;
                }
                out += zgc::format_table_entry(rows[i].id, bytes) + "\n";
                changed++;
            }
            if (changed)
                file(user, key.c_str(), out.data(), out.size());
            continue;
        }
        if (const TxdFile *txd = txd_of_table(name)) {
            std::vector<uint8_t> data;
            std::vector<std::string> texts;
            if (!read_file(files, txd->path, data) || !read_txd(data, texts)) {
                for (int i : table.second)
                    refuse(i, std::string("the game has no menu texts ") + txd->path);
                continue;
            }
            const std::string file_name = stem(name);
            std::vector<std::string> edited = texts;
            for (int i : table.second) {
                const std::string id = rows[i].id;
                const size_t colon = id.rfind(':');
                const size_t k = colon == std::string::npos ? SIZE_MAX : std::strtoul(id.c_str() + colon + 1, nullptr, 10);
                if (colon == std::string::npos || id.substr(0, colon) != file_name || k >= texts.size()) {
                    refuse(i, std::string("the menu texts ") + txd->path + " have no text " + id);
                    continue;
                }
                std::string bytes, why;
                if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                    refuse(i, why);
                    continue;
                }
                if (bytes.find('\0') != std::string::npos) {
                    refuse(i, "a menu text cannot hold {00}");
                    continue;
                }
                edited[k] = bytes;
            }
            if (edited == texts)
                continue;
            const std::vector<uint8_t> out = build_txd(edited);
            if (out.size() > txd->room) {
                for (int i : table.second)
                    refuse(i, std::string(txd->path) + " would be " + std::to_string(out.size()) +
                                  " bytes, more than the game's buffer of " + std::to_string(txd->room) + " for it");
                continue;
            }
            file(user, txd->path, out.data(), out.size());
            continue;
        }
        if (name.rfind("captions/", 0) == 0 && ends_with(name, ".csv")) {
            const std::string movie = stem(name);
            const std::string path = "movie\\en\\" + movie + ".txt";
            std::vector<uint8_t> data;
            if (!read_file(files, path, data)) {
                for (int i : table.second)
                    refuse(i, "the game has no captions " + path);
                continue;
            }
            std::string text(data.begin(), data.end());
            const std::vector<Caption> captions = captions_of(text);
            std::map<size_t, std::string> replaced; /* caption, bytes */
            for (int i : table.second) {
                const std::string id = rows[i].id;
                const size_t colon = id.rfind(':');
                const size_t k = colon == std::string::npos ? 0 : std::strtoul(id.c_str() + colon + 1, nullptr, 10);
                if (colon == std::string::npos || id.substr(0, colon) != movie || k == 0 || k > captions.size()) {
                    refuse(i, "the captions " + path + " have no caption " + id);
                    continue;
                }
                std::string bytes, why;
                if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                    refuse(i, why);
                    continue;
                }
                if (bytes.find_first_of(std::string("\n\r\0", 3)) != std::string::npos) {
                    refuse(i, "a caption is one line: \\n in the text starts another line on the screen");
                    continue;
                }
                replaced[k - 1] = bytes;
            }
            bool changed = false;
            for (auto at = replaced.rbegin(); at != replaced.rend(); ++at) {
                const Caption &c = captions[at->first];
                if (text.compare(c.start, c.end - c.start, at->second) == 0)
                    continue;
                text.replace(c.start, c.end - c.start, at->second);
                changed = true;
            }
            if (changed)
                file(user, path.c_str(), text.data(), text.size());
            continue;
        }
        const std::string path = table_library(name);
        std::vector<uint8_t> data;
        Library library;
        std::string why;
        if (path.empty() || !read_file(files, path, data) || !read_library(data, library, why)) {
            for (int i : table.second)
                refuse(i, path.empty()  ? "the game has no text table " + name
                          : why.empty() ? "the game has no library " + path
                                        : path + ": " + why);
            continue;
        }
        LibraryPlace place;
        library_place(path, place);
        std::set<size_t> known;
        for (const LibraryRow &r : library_rows(files, library, place.image))
            known.insert(r.entry);
        const std::string place_name = stem(name);
        bool changed = false;
        for (int i : table.second) {
            const std::string id = rows[i].id;
            const size_t colon = id.rfind(':');
            const size_t entry =
                colon == std::string::npos ? SIZE_MAX : std::strtoul(id.c_str() + colon + 1, nullptr, 10);
            if (colon == std::string::npos || id.substr(0, colon) != place_name || !known.count(entry)) {
                refuse(i, "the library " + path + " has no text " + id);
                continue;
            }
            std::string bytes;
            if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                refuse(i, why);
                continue;
            }
            if (bytes.find('\0') != std::string::npos || bytes.empty()) {
                refuse(i, "a text of a library has at least one byte and no {00}");
                continue;
            }
            if (library.entries[entry] != bytes) {
                library.entries[entry] = bytes;
                changed = true;
            }
        }
        if (changed) {
            const std::vector<uint8_t> out = build_library(library.entries, library.flags, library.name_count);
            file(user, path.c_str(), out.data(), out.size());
        }
    }
    return Z_OK;
}

const zgc::GameTextFont &text_font(ZfsSystem *files) {
    return fonts_of(files);
}

} // namespace x2
