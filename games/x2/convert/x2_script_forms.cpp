/* Episode II's scripts as editable forms: see x2_script_forms.h. */
#include "x2_script_forms.h"

#include "engine/zgc_class_text.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace x2 {

namespace {

/* The instructions of the script machine: the mnemonics of its debugger and the length of each in
 * 16-bit words, opcode included (0 for switch, whose length is 5 + 4 per case). An instruction of
 * length 3 has one 32-bit operand, low half first. */
struct Op {
    const char *name;
    int length;
};

const Op kOps[] = {{"nop", 1},
                   {"binary", 3},
                   {"nop2", 3},
                   {"push", 3},
                   {"push4", 3},
                   {"nop5", 3},
                   {"push6", 3},
                   {"push7", 3},
                   {"push_global", 3},
                   {"push_local", 3},
                   {"store_global", 1},
                   {"store_local", 1},
                   {"store_global_keep", 1},
                   {"store_local_keep", 1},
                   {"jump", 3},
                   {"jump_if_zero", 3},
                   {"jump_if_not_zero", 3},
                   {"enter_frame", 1},
                   {"call", 3},
                   {"return", 1},
                   {"return_value", 1},
                   {"call_native", 3},
                   {"spawn", 1},
                   {"kill_thread", 1},
                   {"dup", 1},
                   {"drop", 1},
                   {"load_global", 1},
                   {"load_local", 1},
                   {"end", 1},
                   {"yield", 1},
                   {"wait_frames", 1},
                   {"send", 1},
                   {"receive", 1},
                   {"inc_global", 1},
                   {"inc_local", 1},
                   {"dec_global", 1},
                   {"dec_local", 1},
                   {"switch", 0},
                   {"push_0", 1},
                   {"push_0b", 1},
                   {"push_1", 1},
                   {"push_2", 1},
                   {"push_3", 1},
                   {"push_4", 1},
                   {"push_5", 1},
                   {"push_6", 1}};
const int kOpCount = static_cast<int>(sizeof(kOps) / sizeof(kOps[0]));

enum : int {
    OP_NOP = 0x00,
    OP_BINARY = 0x01,
    OP_PUSH6 = 0x06,
    OP_PUSH7 = 0x07,
    OP_JUMP = 0x0e,
    OP_JUMP_IF_ZERO = 0x0f,
    OP_JUMP_IF_NOT_ZERO = 0x10,
    OP_CALL = 0x12,
    OP_CALL_NATIVE = 0x15,
    OP_SWITCH = 0x25
};

bool is_code_target(int op) {
    return op == OP_JUMP || op == OP_JUMP_IF_ZERO || op == OP_JUMP_IF_NOT_ZERO || op == OP_CALL || op == OP_PUSH7;
}

/* The operators of binary, from 1. */
const char *const kOperators[] = {nullptr, "add", "sub", "mul", "div", "mod", "or", "and", "shr", "shl",
                                  "neg",   "eq",  "gt",  "lt",  "ge",  "le",  "ne", "lor", "land"};
const int kOperatorCount = static_cast<int>(sizeof(kOperators) / sizeof(kOperators[0]));

/* A library key: the tag of an entry and its number. */
const uint32_t kKeyTagMask = 0xF00000, kKeyTagEntry = 0x200000;

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}
void put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int k = 0; k < 4; k++)
        out.push_back(static_cast<uint8_t>(v >> (8 * k)));
}
void pad4(std::vector<uint8_t> &out) {
    while (out.size() % 4)
        out.push_back(0);
}

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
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

/* ---- Images ---- */

struct Image {
    uint32_t flags = 0;
    int32_t entry = 0;
    std::vector<uint16_t> code;
    std::vector<uint32_t> globals;
    std::vector<std::pair<std::string, int32_t>> names;
    std::vector<std::pair<std::string, std::string>> imports;
    std::string source;
};

/* The file of an image, in the layout of the game's files: the header of 16 words, the code
 * (padded with a nop to a multiple of 4 bytes), the globals, the name table and its texts, the
 * import words and their texts (the owners in the order of first use, then the methods, each text
 * once), the source name; each part from a multiple of 4 bytes. */
std::vector<uint8_t> build_image(const Image &image) {
    std::vector<uint8_t> out(0x40, 0);
    for (uint16_t w : image.code) {
        out.push_back(static_cast<uint8_t>(w));
        out.push_back(static_cast<uint8_t>(w >> 8));
    }
    if (image.code.size() % 2) {
        out.push_back(0);
        out.push_back(0);
    }
    const uint32_t global_offset = static_cast<uint32_t>(out.size());
    for (uint32_t g : image.globals)
        put32(out, g);
    const uint32_t name_offset = static_cast<uint32_t>(out.size());
    std::vector<uint8_t> texts;
    std::vector<uint32_t> text_at;
    for (const auto &n : image.names) {
        text_at.push_back(static_cast<uint32_t>(8 * image.names.size() + texts.size()));
        texts.insert(texts.end(), n.first.begin(), n.first.end());
        texts.push_back(0);
    }
    for (size_t i = 0; i < image.names.size(); i++) {
        put32(out, text_at[i]);
        put32(out, static_cast<uint32_t>(image.names[i].second));
    }
    out.insert(out.end(), texts.begin(), texts.end());
    pad4(out);
    const uint32_t import_offset = static_cast<uint32_t>(out.size());
    std::vector<uint8_t> strings;
    std::map<std::string, uint32_t> owners, methods;
    auto put = [&](std::map<std::string, uint32_t> &seen, const std::string &s) {
        auto it = seen.find(s);
        if (it != seen.end())
            return it->second;
        uint32_t at = static_cast<uint32_t>(strings.size());
        strings.insert(strings.end(), s.begin(), s.end());
        strings.push_back(0);
        seen[s] = at;
        return at;
    };
    for (const auto &i : image.imports)
        put(owners, i.first);
    for (const auto &i : image.imports) {
        uint32_t method = put(methods, i.second);
        put32(out, owners[i.first] << 16 | method);
    }
    out.insert(out.end(), strings.begin(), strings.end());
    pad4(out);
    const uint32_t source_offset = static_cast<uint32_t>(out.size());
    out.insert(out.end(), image.source.begin(), image.source.end());
    out.push_back(0);
    pad4(out);
    const uint32_t header[11] = {0x20204253u,
                                 image.flags,
                                 static_cast<uint32_t>(image.entry),
                                 static_cast<uint32_t>(image.names.size()),
                                 static_cast<uint32_t>(image.imports.size()),
                                 0x40,
                                 global_offset,
                                 name_offset,
                                 name_offset,
                                 import_offset,
                                 source_offset};
    for (int k = 0; k < 11; k++)
        for (int b = 0; b < 4; b++)
            out[static_cast<size_t>(4 * k + b)] = static_cast<uint8_t>(header[k] >> (8 * b));
    return out;
}

bool parse_image(const uint8_t *d, size_t size, Image &image, std::string &error) {
    if (!is_script_image(d, size) || size < 0x40) {
        error = "not a script image";
        return false;
    }
    uint32_t h[11];
    for (int k = 0; k < 11; k++)
        h[k] = le32(d + 4 * k);
    const uint32_t name_count = h[3], import_count = h[4], code_offset = h[5], global_offset = h[6], name_offset = h[8],
                   import_offset = h[9], source_offset = h[10];
    if (code_offset != 0x40 || global_offset < code_offset || name_offset < global_offset || import_offset > size ||
        source_offset > size || name_offset > size || (global_offset - code_offset) % 4 ||
        (name_offset - global_offset) % 4 || name_count > size / 8 || import_count > size / 4 ||
        name_offset + 8 * static_cast<uint64_t>(name_count) > size ||
        import_offset + 4 * static_cast<uint64_t>(import_count) > size) {
        error = "the image's header does not fit its file";
        return false;
    }
    image.flags = h[1];
    image.entry = static_cast<int32_t>(h[2]);
    for (uint32_t at = code_offset; at < global_offset; at += 2)
        image.code.push_back(static_cast<uint16_t>(d[at] | d[at + 1] << 8));
    for (uint32_t at = global_offset; at < name_offset; at += 4)
        image.globals.push_back(le32(d + at));
    for (uint32_t i = 0; i < name_count; i++) {
        std::string name;
        if (!c_string(d, size, name_offset + static_cast<size_t>(le32(d + name_offset + 8 * i)), name)) {
            error = "a name lies outside the image";
            return false;
        }
        image.names.push_back({name, static_cast<int32_t>(le32(d + name_offset + 8 * i + 4))});
    }
    const size_t strings = import_offset + 4 * static_cast<size_t>(import_count);
    for (uint32_t i = 0; i < import_count; i++) {
        uint32_t word = le32(d + import_offset + 4 * i);
        std::string owner, method;
        if (!c_string(d, size, strings + (word >> 16), owner) ||
            !c_string(d, size, strings + (word & 0xFFFF), method)) {
            error = "an engine call's name lies outside the image";
            return false;
        }
        image.imports.push_back({owner, method});
    }
    if (!c_string(d, size, source_offset, image.source)) {
        error = "the source name lies outside the image";
        return false;
    }
    /* The code's padding: a final nop that makes the code a multiple of 4 bytes. */
    std::vector<uint8_t> again = build_image(image);
    if (again.size() != size || std::memcmp(again.data(), d, size) != 0) {
        Image unpadded = image;
        if (!unpadded.code.empty() && unpadded.code.back() == 0) {
            unpadded.code.pop_back();
            again = build_image(unpadded);
        }
        if (again.size() != size || std::memcmp(again.data(), d, size) != 0) {
            error = "the image does not have the layout of the game's images";
            return false;
        }
    }
    return true;
}

int32_t code_s32(const std::vector<uint16_t> &code, size_t at) {
    return static_cast<int32_t>(static_cast<uint32_t>(code[at]) | static_cast<uint32_t>(code[at + 1]) << 16);
}

/* The texts of a message library: entry n, or empty for none. */
bool library_entries(const uint8_t *d, size_t size, std::vector<std::string> &entries, uint32_t &flags,
                     uint32_t &name_count, std::string &error);

std::string number_text(int32_t v, bool as_hex) {
    char buffer[24];
    if (as_hex)
        std::snprintf(buffer, sizeof(buffer), "0x%x", static_cast<uint32_t>(v));
    else
        std::snprintf(buffer, sizeof(buffer), "%d", v);
    return buffer;
}

bool label_word(const std::string &text) {
    if (text.empty() || !(std::isalpha(static_cast<unsigned char>(text[0])) || text[0] == '_'))
        return false;
    for (char c : text)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
            return false;
    return true;
}

/* A label of the form the listing gives positions without a name: "L" and digits. */
bool generated_label(const std::string &text) {
    if (text.size() < 2 || text[0] != 'L')
        return false;
    for (size_t i = 1; i < text.size(); i++)
        if (!std::isdigit(static_cast<unsigned char>(text[i])))
            return false;
    return true;
}

} // namespace

bool is_script_image(const void *data, size_t size) {
    return data && size >= 4 && std::memcmp(data, "SB  ", 4) == 0;
}

bool is_message_library(const void *data, size_t size) {
    return data && size >= 4 && std::memcmp(data, "SBL ", 4) == 0;
}

bool image_to_text(const uint8_t *data, size_t size, const std::string &title, const std::vector<uint8_t> *library,
                   std::string &text, std::string &error) {
    Image image;
    if (!parse_image(data, size, image, error))
        return false;
    std::vector<std::string> messages;
    if (library) {
        uint32_t flags = 0, names = 0;
        std::string reason;
        if (!library_entries(library->data(), library->size(), messages, flags, names, reason))
            messages.clear();
    }
    /* Decode, and find the code positions. */
    struct Ins {
        uint32_t pos;
        int op;
        int32_t operand = 0;
        std::vector<std::pair<int32_t, int32_t>> cases;
        int32_t default_target = 0;
    };
    std::vector<Ins> list;
    std::set<int32_t> starts;
    const std::vector<uint16_t> &code = image.code;
    for (size_t pos = 0; pos < code.size();) {
        Ins ins;
        ins.pos = static_cast<uint32_t>(pos);
        ins.op = code[pos];
        if (ins.op >= kOpCount) {
            error = "an unknown opcode " + std::to_string(ins.op) + " at " + std::to_string(pos);
            return false;
        }
        size_t length = static_cast<size_t>(kOps[ins.op].length);
        if (ins.op == OP_SWITCH) {
            if (pos + 5 > code.size()) {
                error = "a switch passes the end of the code";
                return false;
            }
            int32_t count = code_s32(code, pos + 1);
            if (count < 0 || pos + 5 + 4 * static_cast<size_t>(count) > code.size()) {
                error = "a switch passes the end of the code";
                return false;
            }
            ins.default_target = code_s32(code, pos + 3);
            for (int32_t k = 0; k < count; k++)
                ins.cases.push_back({code_s32(code, pos + 5 + 4 * static_cast<size_t>(k)),
                                     code_s32(code, pos + 7 + 4 * static_cast<size_t>(k))});
            length = 5 + 4 * static_cast<size_t>(count);
        } else if (length == 3) {
            if (pos + 3 > code.size()) {
                error = "an instruction passes the end of the code";
                return false;
            }
            ins.operand = code_s32(code, pos + 1);
        }
        starts.insert(static_cast<int32_t>(pos));
        list.push_back(ins);
        pos += length;
    }
    /* A final nop that only pads the code is left to the assembler. */
    std::set<int32_t> targets;
    for (const Ins &ins : list) {
        if (is_code_target(ins.op))
            targets.insert(ins.operand);
        if (ins.op == OP_SWITCH) {
            targets.insert(ins.default_target);
            for (const auto &c : ins.cases)
                targets.insert(c.second);
        }
    }
    for (const auto &n : image.names)
        targets.insert(n.second);
    targets.insert(image.entry);
    if (!list.empty() && list.back().op == OP_NOP && code.size() % 2 == 0 && !targets.count(list.back().pos))
        list.pop_back();
    const int32_t end =
        list.empty()
            ? 0
            : static_cast<int32_t>(list.back().pos + (list.back().op == OP_SWITCH ? 5 + 4 * list.back().cases.size()
                                                                                  : kOps[list.back().op].length));
    for (int32_t t : targets)
        if (!starts.count(t) && t != end) {
            /* push7 may push a position that is no instruction: it is then shown as a number. */
            bool only_push7 = true;
            for (const Ins &ins : list)
                if (ins.op != OP_PUSH7 && ((is_code_target(ins.op) && ins.operand == t) || ins.default_target == t))
                    only_push7 = false;
            for (const auto &n : image.names)
                if (n.second == t)
                    only_push7 = false;
            if (t == image.entry || !only_push7) {
                error = "the code position " + std::to_string(t) + " is no instruction";
                return false;
            }
        }
    /* Labels: a name of the name table where one names the position, else L and the position. */
    std::map<int32_t, std::string> labels;
    std::set<std::string> used;
    for (const auto &n : image.names)
        if (label_word(n.first) && !generated_label(n.first) && !labels.count(n.second) && !used.count(n.first) &&
            (starts.count(n.second) || n.second == end)) {
            labels[n.second] = n.first;
            used.insert(n.first);
        }
    for (int32_t t : targets)
        if (!labels.count(t) && (starts.count(t) || t == end))
            labels[t] = "L" + std::to_string(t);
    auto label = [&](int32_t pos) { return labels.count(pos) ? labels[pos] : std::to_string(pos); };

    /* The imports, unless they are the order in which the code first calls them. */
    std::vector<std::pair<std::string, std::string>> first_use;
    std::set<int32_t> seen;
    for (const Ins &ins : list)
        if (ins.op == OP_CALL_NATIVE) {
            if (ins.operand < 0 || static_cast<size_t>(ins.operand) >= image.imports.size()) {
                error = "call_native at " + std::to_string(ins.pos) + " names no engine call of the image";
                return false;
            }
            if (seen.insert(ins.operand).second)
                first_use.push_back(image.imports[static_cast<size_t>(ins.operand)]);
        }

    std::string out;
    auto line = [&](const std::string &l) { out += l + "\n"; };
    line("; " + title);
    line("; A listing of the image: positions are labels, engine calls owner.method, and push6 of a");
    line("; library key shows the text of that entry of the place's message library.");
    line("");
    line(".image");
    line(".flags " + number_text(static_cast<int32_t>(image.flags), true));
    line(".source " + zgc::quote_text(image.source));
    line(".entry " + label(image.entry));
    for (size_t g = 0; g < image.globals.size(); g += 8) {
        std::string l = ".globals";
        for (size_t k = g; k < std::min(image.globals.size(), g + 8); k++)
            l += " " + number_text(static_cast<int32_t>(image.globals[k]), false);
        line(l);
    }
    for (const auto &n : image.names)
        line(".name " + zgc::quote_text(n.first) + " " + label(n.second));
    if (first_use != image.imports)
        for (const auto &i : image.imports)
            line(".import " + i.first + "." + i.second);
    line("");
    for (const Ins &ins : list) {
        if (labels.count(static_cast<int32_t>(ins.pos)))
            line(labels[static_cast<int32_t>(ins.pos)] + ":");
        std::string l = std::string("    ") + kOps[ins.op].name;
        if (ins.op == OP_SWITCH) {
            for (size_t k = 1; k < ins.cases.size(); k++)
                if (ins.cases[k].first <= ins.cases[k - 1].first) {
                    l += " unsorted";
                    break;
                }
            line(l);
            for (const auto &c : ins.cases)
                line("        " + std::to_string(c.first) + ": " + label(c.second));
            line("        default: " + label(ins.default_target));
            continue;
        }
        if (kOps[ins.op].length == 3) {
            if (ins.op == OP_BINARY && ins.operand > 0 && ins.operand < kOperatorCount)
                l += std::string(" ") + kOperators[ins.operand];
            else if (is_code_target(ins.op))
                l += " " + label(ins.operand);
            else if (ins.op == OP_CALL_NATIVE)
                l += " " + image.imports[static_cast<size_t>(ins.operand)].first + "." +
                     image.imports[static_cast<size_t>(ins.operand)].second;
            else
                l += " " + number_text(ins.operand, ins.op == OP_PUSH6);
            if (ins.op == OP_PUSH6 && (static_cast<uint32_t>(ins.operand) & kKeyTagMask) == kKeyTagEntry) {
                uint32_t entry = static_cast<uint32_t>(ins.operand) & ~kKeyTagMask;
                if (entry < messages.size())
                    l += "    ; " + std::to_string(entry) + ": " + zgc::quote_text(messages[entry]);
            }
        }
        line(l);
    }
    if (labels.count(end))
        line(labels[end] + ":");
    text = std::move(out);
    return true;
}

namespace {

bool parse_number(const std::string &text, int64_t &value) {
    if (text.empty())
        return false;
    errno = 0;
    char *end = nullptr;
    long long v = std::strtoll(text.c_str(), &end, 0);
    if (errno || !end || *end || v < INT32_MIN || v > UINT32_MAX)
        return false;
    value = v;
    return true;
}

struct Errors {
    std::vector<std::string> list;
    void add(int line, const std::string &message) {
        if (list.size() < 40)
            list.push_back("line " + std::to_string(line) + ": " + message);
    }
    std::string text() const {
        std::string out;
        for (const std::string &l : list)
            out += (out.empty() ? "" : "\n") + l;
        return out;
    }
};

/* Calls f(number, tokens) for each line of text with words. */
template <typename F> void for_lines(const std::string &text, Errors &errors, F f) {
    std::vector<zgc::ListingToken> tokens;
    size_t at = 0;
    int number = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string l = text.substr(at, end - at);
        at = end + 1;
        number++;
        std::string error;
        if (!zgc::listing_tokens(l, tokens, error)) {
            errors.add(number, error);
            continue;
        }
        if (!tokens.empty())
            f(number, tokens);
    }
}

} // namespace

bool image_from_text(const std::string &text, std::vector<uint8_t> &out, std::string &error) {
    Errors errors;
    std::map<std::string, int> op_by_name;
    for (int k = 0; k < kOpCount; k++)
        op_by_name[kOps[k].name] = k;
    struct Item {
        int line = 0;
        int op = -1;
        int64_t number = 0;
        std::string label, owner, method;
        std::vector<std::pair<int64_t, std::string>> cases;
        std::vector<int> case_lines;
        std::string default_label;
        bool open = false, unsorted = false;
        uint32_t pos = 0;
    };
    std::vector<Item> items;
    std::vector<std::pair<std::string, int>> label_at; /* label, index of the item it stands before */
    std::map<std::string, int> label_lines;
    Image image;
    bool has_image = false, has_flags = false, has_entry = false;
    std::string entry_label;
    int entry_line = 0;
    std::vector<std::pair<std::string, std::string>> names; /* name, label */
    std::vector<int> name_lines;
    std::vector<std::pair<std::string, std::string>> imports;

    for_lines(text, errors, [&](int n, const std::vector<zgc::ListingToken> &t) {
        const std::string head = t[0].quoted ? std::string() : t[0].text;
        auto fail = [&](const std::string &m) { errors.add(n, m); };
        if (!items.empty() && items.back().open && t.size() == 2 && head.size() > 1 && head.back() == ':') {
            Item &sw = items.back();
            const std::string key = head.substr(0, head.size() - 1);
            if (!label_word(t[1].text)) {
                fail("a case is KEY: LABEL");
                return;
            }
            if (key == "default") {
                sw.default_label = t[1].text;
                sw.open = false;
                return;
            }
            int64_t k = 0;
            if (!parse_number(key, k) || k > INT32_MAX) {
                fail("\"" + key + "\" is no 32-bit case key");
                return;
            }
            sw.cases.push_back({k, t[1].text});
            sw.case_lines.push_back(n);
            return;
        }
        if (!items.empty())
            items.back().open = false;
        if (t.size() == 1 && head.size() > 1 && head.back() == ':') {
            const std::string name = head.substr(0, head.size() - 1);
            if (!label_word(name)) {
                fail("\"" + name + "\" is no label name (letters, digits and _)");
                return;
            }
            if (label_lines.count(name))
                fail("the label " + name + " is defined twice");
            label_lines[name] = n;
            label_at.push_back({name, static_cast<int>(items.size())});
            return;
        }
        if (head == ".image") {
            has_image = true;
            if (t.size() != 1)
                fail(".image takes nothing");
            return;
        }
        if (head == ".flags") {
            int64_t v = 0;
            if (t.size() != 2 || !parse_number(t[1].text, v))
                fail(".flags takes a 32-bit number");
            image.flags = static_cast<uint32_t>(v);
            has_flags = true;
            return;
        }
        if (head == ".source") {
            if (t.size() != 2 || !t[1].quoted || t[1].text.find('\0') != std::string::npos)
                fail(".source takes a text in quotes");
            else
                image.source = t[1].text;
            return;
        }
        if (head == ".entry") {
            if (t.size() != 2 || !label_word(t[1].text))
                fail(".entry takes a label");
            entry_label = t.size() > 1 ? t[1].text : std::string();
            entry_line = n;
            has_entry = true;
            return;
        }
        if (head == ".globals") {
            for (size_t k = 1; k < t.size(); k++) {
                int64_t v = 0;
                if (!parse_number(t[k].text, v)) {
                    fail("\"" + t[k].text + "\" is no 32-bit number");
                    return;
                }
                image.globals.push_back(static_cast<uint32_t>(v));
            }
            return;
        }
        if (head == ".name") {
            if (t.size() != 3 || !label_word(t[2].text) || t[1].text.empty() ||
                t[1].text.find('\0') != std::string::npos) {
                fail(".name takes a name and a label");
                return;
            }
            names.push_back({t[1].text, t[2].text});
            name_lines.push_back(n);
            return;
        }
        auto native_name = [&](const std::string &word, std::string &owner, std::string &method) {
            size_t dot = word.find('.');
            if (dot == std::string::npos || dot == 0 || dot + 1 == word.size() ||
                word.find('.', dot + 1) != std::string::npos)
                return false;
            owner = word.substr(0, dot);
            method = word.substr(dot + 1);
            return true;
        };
        if (head == ".import") {
            std::string owner, method;
            if (t.size() != 2 || t[1].quoted || !native_name(t[1].text, owner, method))
                fail(".import takes owner.method");
            else
                imports.push_back({owner, method});
            return;
        }
        auto found = op_by_name.find(head);
        if (found == op_by_name.end()) {
            fail("\"" + (head.empty() ? t[0].text : head) + "\" is no instruction or directive");
            return;
        }
        Item item;
        item.line = n;
        item.op = found->second;
        const int length = kOps[item.op].length;
        if (item.op == OP_SWITCH) {
            item.open = true;
            item.unsorted = t.size() == 2 && t[1].text == "unsorted" && !t[1].quoted;
            if (t.size() != 1 && !item.unsorted)
                fail("switch takes its cases on the lines after it (and unsorted for keys that do not go up)");
        } else if (length == 1) {
            if (t.size() != 1) {
                fail(head + " takes no operand");
                return;
            }
        } else {
            if (t.size() != 2 || t[1].quoted) {
                fail(head + " takes one operand");
                return;
            }
            const std::string &word = t[1].text;
            if (is_code_target(item.op)) {
                int64_t v = 0;
                if (item.op == OP_PUSH7 && parse_number(word, v))
                    item.number = v;
                else if (label_word(word))
                    item.label = word;
                else {
                    fail(head + " takes a label");
                    return;
                }
            } else if (item.op == OP_CALL_NATIVE) {
                if (!native_name(word, item.owner, item.method)) {
                    fail("call_native takes owner.method");
                    return;
                }
            } else if (item.op == OP_BINARY && !std::isdigit(static_cast<unsigned char>(word[0])) && word[0] != '-') {
                int k = 1;
                while (k < kOperatorCount && word != kOperators[k])
                    k++;
                if (k == kOperatorCount) {
                    fail("\"" + word + "\" is no operator of binary");
                    return;
                }
                item.number = k;
            } else if (!parse_number(word, item.number)) {
                fail("\"" + word + "\" is no 32-bit number");
                return;
            }
        }
        items.push_back(item);
    });
    if (!has_image)
        errors.add(1, "the listing has no .image");
    if (!has_flags)
        image.flags = 1;
    if (!has_entry)
        errors.add(1, "the listing has no .entry");
    if (!errors.list.empty()) {
        error = errors.text();
        return false;
    }
    /* Layout. */
    uint32_t pos = 0;
    for (Item &item : items) {
        item.pos = pos;
        pos += item.op == OP_SWITCH ? 5 + 4 * static_cast<uint32_t>(item.cases.size())
                                    : static_cast<uint32_t>(kOps[item.op].length);
    }
    const uint32_t end = pos;
    std::map<std::string, uint32_t> labels;
    for (const auto &l : label_at)
        labels[l.first] = static_cast<size_t>(l.second) < items.size() ? items[static_cast<size_t>(l.second)].pos : end;
    auto target = [&](int line, const std::string &name, bool may_end) -> int32_t {
        auto it = labels.find(name);
        if (it == labels.end()) {
            errors.add(line, "no label is named " + name);
            return 0;
        }
        if (it->second == end && !may_end)
            errors.add(line, "the label " + name + " stands after the last instruction");
        return static_cast<int32_t>(it->second);
    };
    std::vector<std::pair<std::string, std::string>> table = imports;
    auto import_index = [&](const std::string &owner, const std::string &method) {
        for (size_t k = 0; k < table.size(); k++)
            if (table[k].first == owner && table[k].second == method)
                return static_cast<int32_t>(k);
        table.push_back({owner, method});
        return static_cast<int32_t>(table.size() - 1);
    };
    auto put_word = [&](int32_t v) {
        image.code.push_back(static_cast<uint16_t>(static_cast<uint32_t>(v)));
        image.code.push_back(static_cast<uint16_t>(static_cast<uint32_t>(v) >> 16));
    };
    for (Item &item : items) {
        image.code.push_back(static_cast<uint16_t>(item.op));
        if (item.op == OP_SWITCH) {
            put_word(static_cast<int32_t>(item.cases.size()));
            if (item.default_label.empty())
                errors.add(item.line, "the switch has no default: LABEL");
            put_word(item.default_label.empty() ? 0 : target(item.line, item.default_label, false));
            for (size_t k = 0; k < item.cases.size(); k++) {
                if (k > 0 && !item.unsorted && item.cases[k].first <= item.cases[k - 1].first)
                    errors.add(item.case_lines[k], "the keys of a switch go up: the machine looks them up by halves");
                put_word(static_cast<int32_t>(item.cases[k].first));
                put_word(target(item.case_lines[k], item.cases[k].second, false));
            }
            continue;
        }
        if (kOps[item.op].length != 3)
            continue;
        if (is_code_target(item.op) && !item.label.empty())
            put_word(target(item.line, item.label, false));
        else if (item.op == OP_CALL_NATIVE)
            put_word(import_index(item.owner, item.method));
        else
            put_word(static_cast<int32_t>(item.number));
    }
    image.imports = table;
    image.entry = target(entry_line, entry_label, false);
    for (size_t k = 0; k < names.size(); k++)
        image.names.push_back({names[k].first, target(name_lines[k], names[k].second, true)});
    if (items.empty())
        errors.add(1, "the image has no code");
    if (!errors.list.empty()) {
        error = errors.text();
        return false;
    }
    out = build_image(image);
    return true;
}

/* ---- Message libraries ---- */

namespace {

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
    pad4(out);
    return out;
}

} // namespace

namespace {

bool library_entries(const uint8_t *d, size_t size, std::vector<std::string> &entries, uint32_t &flags,
                     uint32_t &name_count, std::string &error) {
    if (!is_message_library(d, size) || size < 0x40) {
        error = "not a message library";
        return false;
    }
    flags = le32(d + 4);
    const uint32_t count = le32(d + 8);
    name_count = le32(d + 12);
    const uint32_t index = le32(d + 0x14), data = le32(d + 0x18);
    if (index != 0x40 || count > size / 4 || data != 0x40 + 4 * static_cast<uint64_t>(count) || data > size) {
        error = "the library's header does not fit its file";
        return false;
    }
    entries.clear();
    for (uint32_t i = 0; i < count; i++) {
        std::string text;
        if (!c_string(d, size, data + static_cast<size_t>(le32(d + index + 4 * i)), text)) {
            error = "an entry lies outside the library";
            return false;
        }
        entries.push_back(text);
    }
    std::vector<uint8_t> again = build_library(entries, flags, name_count);
    if (again.size() != size || std::memcmp(again.data(), d, size) != 0) {
        error = "the library does not have the layout of the game's libraries";
        return false;
    }
    return true;
}

} // namespace

bool library_to_text(const uint8_t *data, size_t size, const std::string &title, std::string &text,
                     std::string &error) {
    std::vector<std::string> entries;
    uint32_t flags = 0, name_count = 0;
    if (!library_entries(data, size, entries, flags, name_count, error))
        return false;
    std::string out = "; " + title + "\n";
    out += "; Entry N of the library, one per line as N \"text\". A script names entry N by the key\n";
    out += "; 0x200000 + N (push6 in its listing).\n\n";
    out += ".library\n";
    out += ".flags " + number_text(static_cast<int32_t>(flags), true) + "\n";
    out += ".name_count " + std::to_string(name_count) + "\n\n";
    for (size_t i = 0; i < entries.size(); i++)
        out += std::to_string(i) + " " + zgc::quote_text(entries[i]) + "\n";
    text = std::move(out);
    return true;
}

bool library_from_text(const std::string &text, std::vector<uint8_t> &out, std::string &error) {
    Errors errors;
    std::vector<std::string> entries;
    uint32_t flags = 1, name_count = 1;
    bool has_library = false;
    for_lines(text, errors, [&](int n, const std::vector<zgc::ListingToken> &t) {
        const std::string head = t[0].quoted ? std::string() : t[0].text;
        int64_t v = 0;
        if (head == ".library") {
            has_library = true;
            return;
        }
        if (head == ".flags" || head == ".name_count") {
            if (t.size() != 2 || !parse_number(t[1].text, v))
                errors.add(n, head + " takes a 32-bit number");
            (head == ".flags" ? flags : name_count) = static_cast<uint32_t>(v);
            return;
        }
        if (!parse_number(head, v) || t.size() != 2 || !t[1].quoted) {
            errors.add(n, "an entry is N \"text\"");
            return;
        }
        if (v != static_cast<int64_t>(entries.size())) {
            errors.add(n, "entry " + std::to_string(v) + " stands where entry " + std::to_string(entries.size()) +
                              " belongs: the entries count from 0 without a gap");
            return;
        }
        if (t[1].text.find('\0') != std::string::npos) {
            errors.add(n, "a text holds no zero byte (\\x00)");
            return;
        }
        entries.push_back(t[1].text);
    });
    if (!has_library)
        errors.add(1, "the listing has no .library");
    if (!errors.list.empty()) {
        error = errors.text();
        return false;
    }
    out = build_library(entries, flags, name_count);
    return true;
}

/* ---- The hooks ---- */

namespace {

bool read_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &out) {
    if (!files)
        return false;
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    int64_t size = zfs_size(f);
    bool ok = size >= 0;
    if (ok) {
        out.resize(static_cast<size_t>(size));
        ok = out.empty() || zfs_read(f, 0, out.data(), size) == Z_OK;
    }
    zfs_close(f);
    return ok;
}

/* The message library beside an image: "en\" before the file name and ".sbl" for its extension
 * (cf\sc1010.sb, cf\en\sc1010.sbl). */
std::string library_path(const std::string &image) {
    size_t slash = image.rfind('\\');
    std::string folder = slash == std::string::npos ? std::string() : image.substr(0, slash + 1);
    std::string name = slash == std::string::npos ? image : image.substr(slash + 1);
    size_t dot = name.rfind('.');
    if (dot != std::string::npos)
        name.resize(dot);
    return folder + "en\\" + name + ".sbl";
}

const char *const kImageForm = "script.txt";
const char *const kLibraryForm = "text.txt";

} // namespace

int script_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                        void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                        char *error, size_t error_size) {
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    std::string text, reason;
    const char *name = nullptr;
    if (is_script_image(data, size)) {
        std::vector<uint8_t> library;
        const bool has_library =
            read_file(files, library_path(path), library) && is_message_library(library.data(), library.size());
        if (!image_to_text(bytes, size, std::string("Episode II script image ") + path,
                           has_library ? &library : nullptr, text, reason)) {
            copy_error(error, error_size, std::string(path) + ": " + reason);
            return Z_ERROR_FORMAT;
        }
        name = kImageForm;
    } else if (is_message_library(data, size)) {
        if (!library_to_text(bytes, size, std::string("Episode II message library ") + path, text, reason)) {
            copy_error(error, error_size, std::string(path) + ": " + reason);
            return Z_ERROR_FORMAT;
        }
        name = kLibraryForm;
    } else {
        return 0;
    }
    if (form)
        form(user, name, text.data(), text.size());
    return 1;
}

int script_import_forms(ZfsSystem *, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                        int count, void (*replace)(void *user, const void *data, size_t size), void *user, char *error,
                        size_t error_size) {
    const bool image = is_script_image(data, size), library = is_message_library(data, size);
    const char *wanted = image ? kImageForm : library ? kLibraryForm : nullptr;
    const ZGameFormFile *listing = nullptr;
    for (int k = 0; k < count && wanted; k++)
        if (forms[k].name && std::strcmp(forms[k].name, wanted) == 0)
            listing = &forms[k];
    if (!listing)
        return Z_ERROR_UNSUPPORTED;
    std::string text(static_cast<const char *>(listing->data), listing->size), reason;
    std::vector<uint8_t> out;
    if (!(image ? image_from_text(text, out, reason) : library_from_text(text, out, reason))) {
        std::string prefixed;
        size_t at = 0;
        while (at < reason.size()) {
            size_t end = reason.find('\n', at);
            if (end == std::string::npos)
                end = reason.size();
            prefixed += std::string(prefixed.empty() ? "" : "\n") + wanted + ": " + reason.substr(at, end - at);
            at = end + 1;
        }
        copy_error(error, error_size, std::string(path) + ":\n" + prefixed);
        return Z_ERROR_FORMAT;
    }
    if (out.size() == size && std::memcmp(out.data(), data, size) == 0)
        return Z_OK;
    if (replace)
        replace(user, out.data(), out.size());
    return Z_OK;
}

namespace {

/* FNV-1a over 32 bits of a text's bytes, the hash that a replacement may require (as Episode I's). */
uint32_t text_hash(const std::string &text) {
    uint32_t value = 2166136261u;
    for (unsigned char c : text) {
        value ^= c;
        value *= 16777619u;
    }
    return value;
}

const char *const kLibraryScope = "library";

const char *const kNotLibrary = "not a message library: the texts of a place lie in its library, cf\\en\\scNNNN.sbl "
                                "beside cf\\scNNNN.sb, and those of a battle in model\\map\\en\\";

} // namespace

int script_strings(const char *, const void *data, size_t size, void (*string)(void *user, const ZGameScriptString *s),
                   void *user, char *error, size_t error_size) {
    std::vector<std::string> entries;
    uint32_t flags = 0, names = 0;
    std::string reason;
    if (!is_message_library(data, size)) {
        copy_error(error, error_size, kNotLibrary);
        return Z_ERROR_FORMAT;
    }
    if (!library_entries(static_cast<const uint8_t *>(data), size, entries, flags, names, reason)) {
        copy_error(error, error_size, reason);
        return Z_ERROR_FORMAT;
    }
    for (size_t i = 0; i < entries.size() && string; i++) {
        ZGameScriptString s = {kLibraryScope, static_cast<int>(i), text_hash(entries[i]), entries[i].data(),
                               entries[i].size()};
        string(user, &s);
    }
    return static_cast<int>(entries.size());
}

int script_replace(const char *, const void *data, size_t size, const char *scope, int number, const void *text,
                   size_t text_size, const uint32_t *expect_hash,
                   void (*out)(void *user, const void *data, size_t size), void *user, char *error, size_t error_size) {
    std::vector<std::string> entries;
    uint32_t flags = 0, names = 0;
    std::string reason;
    if (!out || !scope || !text || number < 0)
        return Z_ERROR_INVALID_ARGUMENT;
    if (!is_message_library(data, size)) {
        copy_error(error, error_size, kNotLibrary);
        return Z_ERROR_FORMAT;
    }
    if (!library_entries(static_cast<const uint8_t *>(data), size, entries, flags, names, reason)) {
        copy_error(error, error_size, reason);
        return Z_ERROR_FORMAT;
    }
    if (std::strcmp(scope, kLibraryScope) != 0 || static_cast<size_t>(number) >= entries.size()) {
        copy_error(error, error_size,
                   std::string("the library has no string ") + scope + " " + std::to_string(number) +
                       " (its strings are library 0 to " + std::to_string(entries.size()) + ")");
        return Z_ERROR_NOT_FOUND;
    }
    std::string &entry = entries[static_cast<size_t>(number)];
    if (expect_hash && text_hash(entry) != *expect_hash) {
        char buffer[160];
        std::snprintf(buffer, sizeof(buffer), "string %d of the library has the hash %08x, not %08x: other data?",
                      number, text_hash(entry), *expect_hash);
        copy_error(error, error_size, buffer);
        return Z_ERROR_FORMAT;
    }
    entry.assign(static_cast<const char *>(text), text_size);
    if (entry.find('\0') != std::string::npos) {
        copy_error(error, error_size, "a text of a library holds no zero byte");
        return Z_ERROR_FORMAT;
    }
    std::vector<uint8_t> bytes = build_library(entries, flags, names);
    out(user, bytes.data(), bytes.size());
    return Z_OK;
}

} // namespace x2
