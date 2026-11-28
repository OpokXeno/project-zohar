/* Class files as text: the listing and the assembler of zgc_class_text.h. */
#include "engine/zgc_class_text.h"

#include "zohar/zbc.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>

namespace zgc {

namespace {

enum : uint8_t {
    TAG_UTF8 = 1,
    TAG_INTEGER = 3,
    TAG_FLOAT = 4,
    TAG_LONG = 5,
    TAG_DOUBLE = 6,
    TAG_CLASS = 7,
    TAG_STRING = 8,
    TAG_FIELD = 9,
    TAG_METHOD = 10,
    TAG_INTERFACE_METHOD = 11,
    TAG_NAME_AND_TYPE = 12
};

const uint16_t ACC_STATIC = 0x0008;

/* ---- Bytes ---- */

struct Reader {
    const uint8_t *data = nullptr;
    size_t size = 0;
    size_t at = 0;
    bool failed = false;

    bool need(size_t count) {
        if (failed || count > size - at) {
            failed = true;
            return false;
        }
        return true;
    }
    uint8_t u1() { return need(1) ? data[at++] : 0; }
    uint16_t u2() {
        if (!need(2))
            return 0;
        uint16_t value = static_cast<uint16_t>(data[at] << 8 | data[at + 1]);
        at += 2;
        return value;
    }
    uint32_t u4() {
        if (!need(4))
            return 0;
        uint32_t value = static_cast<uint32_t>(data[at]) << 24 | static_cast<uint32_t>(data[at + 1]) << 16 |
                         static_cast<uint32_t>(data[at + 2]) << 8 | data[at + 3];
        at += 4;
        return value;
    }
};

struct Writer {
    std::vector<uint8_t> bytes;
    void u1(uint32_t v) { bytes.push_back(static_cast<uint8_t>(v)); }
    void u2(uint32_t v) {
        u1(v >> 8);
        u1(v);
    }
    void u4(uint32_t v) {
        u2(v >> 16);
        u2(v);
    }
    void put(const std::string &s) { bytes.insert(bytes.end(), s.begin(), s.end()); }
    void put(const std::vector<uint8_t> &b) { bytes.insert(bytes.end(), b.begin(), b.end()); }
    void set_u4(size_t at, uint32_t v) {
        for (int k = 0; k < 4; k++)
            bytes[at + static_cast<size_t>(k)] = static_cast<uint8_t>(v >> (24 - 8 * k));
    }
};

/* ---- The model of a class file ---- */

struct Constant {
    uint8_t tag = 0;
    std::string bytes; /* Utf8: as stored */
    uint32_t value = 0;
    uint16_t a = 0, b = 0;
};

struct LineEntry {
    uint16_t pc = 0, line = 0;
};

struct Attribute {
    uint16_t name = 0;
    std::vector<uint8_t> bytes;
};

struct Member {
    uint16_t access = 0, name = 0, descriptor = 0;
    std::vector<Attribute> attributes;
};

struct ClassFile {
    uint16_t minor = 0, major = 0;
    std::vector<Constant> pool; /* index 0 unused */
    uint16_t access = 0, this_class = 0, super_class = 0;
    std::vector<uint16_t> interfaces;
    std::vector<Member> fields, methods;
    std::vector<Attribute> attributes;
};

bool read_attributes(Reader &r, std::vector<Attribute> &out) {
    uint16_t count = r.u2();
    for (uint16_t i = 0; i < count && !r.failed; i++) {
        Attribute a;
        a.name = r.u2();
        uint32_t length = r.u4();
        if (!r.need(length))
            return false;
        a.bytes.assign(r.data + r.at, r.data + r.at + length);
        r.at += length;
        out.push_back(std::move(a));
    }
    return !r.failed;
}

bool parse_class(const uint8_t *data, size_t size, ClassFile &cls, std::string &error) {
    Reader r{data, size, 0, false};
    if (r.u4() != 0xCAFEBABEu) {
        error = "no class file magic";
        return false;
    }
    cls.minor = r.u2();
    cls.major = r.u2();
    uint16_t count = r.u2();
    if (count == 0) {
        error = "the constant pool has no entries";
        return false;
    }
    cls.pool.assign(count, Constant());
    for (uint16_t i = 1; i < count && !r.failed; i++) {
        Constant &c = cls.pool[i];
        c.tag = r.u1();
        switch (c.tag) {
        case TAG_UTF8: {
            uint16_t length = r.u2();
            if (!r.need(length))
                break;
            c.bytes.assign(reinterpret_cast<const char *>(data) + r.at, length);
            r.at += length;
            break;
        }
        case TAG_INTEGER:
        case TAG_FLOAT: c.value = r.u4(); break;
        case TAG_CLASS:
        case TAG_STRING: c.a = r.u2(); break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD:
        case TAG_NAME_AND_TYPE:
            c.a = r.u2();
            c.b = r.u2();
            break;
        case TAG_LONG:
        case TAG_DOUBLE: error = "the pool holds a 64-bit constant, which the listing does not show"; return false;
        default: error = "unknown constant tag " + std::to_string(c.tag); return false;
        }
    }
    cls.access = r.u2();
    cls.this_class = r.u2();
    cls.super_class = r.u2();
    uint16_t interface_count = r.u2();
    for (uint16_t i = 0; i < interface_count && !r.failed; i++)
        cls.interfaces.push_back(r.u2());
    for (int pass = 0; pass < 2 && !r.failed; pass++) {
        std::vector<Member> &members = pass == 0 ? cls.fields : cls.methods;
        uint16_t member_count = r.u2();
        for (uint16_t i = 0; i < member_count && !r.failed; i++) {
            Member m;
            m.access = r.u2();
            m.name = r.u2();
            m.descriptor = r.u2();
            if (!read_attributes(r, m.attributes))
                break;
            members.push_back(std::move(m));
        }
    }
    if (!r.failed)
        read_attributes(r, cls.attributes);
    if (r.failed) {
        error = "the class file is cut short";
        return false;
    }
    if (r.at != size) {
        error = "bytes follow the end of the class file";
        return false;
    }
    /* Every reference of the pool names an entry of the right kind. */
    auto is = [&](uint16_t index, uint8_t tag) { return index > 0 && index < count && cls.pool[index].tag == tag; };
    for (uint16_t i = 1; i < count; i++) {
        const Constant &c = cls.pool[i];
        bool ok = true;
        switch (c.tag) {
        case TAG_CLASS:
        case TAG_STRING: ok = is(c.a, TAG_UTF8); break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD: ok = is(c.a, TAG_CLASS) && is(c.b, TAG_NAME_AND_TYPE); break;
        case TAG_NAME_AND_TYPE: ok = is(c.a, TAG_UTF8) && is(c.b, TAG_UTF8); break;
        default: break;
        }
        if (!ok) {
            error = "constant " + std::to_string(i) + " refers to an entry of the wrong kind";
            return false;
        }
    }
    return true;
}

void write_attributes(Writer &w, const std::vector<Attribute> &attributes) {
    w.u2(static_cast<uint32_t>(attributes.size()));
    for (const Attribute &a : attributes) {
        w.u2(a.name);
        w.u4(static_cast<uint32_t>(a.bytes.size()));
        w.put(a.bytes);
    }
}

std::vector<uint8_t> write_class(const ClassFile &cls) {
    Writer w;
    w.u4(0xCAFEBABEu);
    w.u2(cls.minor);
    w.u2(cls.major);
    w.u2(static_cast<uint32_t>(cls.pool.size()));
    for (size_t i = 1; i < cls.pool.size(); i++) {
        const Constant &c = cls.pool[i];
        w.u1(c.tag);
        switch (c.tag) {
        case TAG_UTF8:
            w.u2(static_cast<uint32_t>(c.bytes.size()));
            w.put(c.bytes);
            break;
        case TAG_INTEGER:
        case TAG_FLOAT: w.u4(c.value); break;
        case TAG_CLASS:
        case TAG_STRING: w.u2(c.a); break;
        default:
            w.u2(c.a);
            w.u2(c.b);
            break;
        }
    }
    w.u2(cls.access);
    w.u2(cls.this_class);
    w.u2(cls.super_class);
    w.u2(static_cast<uint32_t>(cls.interfaces.size()));
    for (uint16_t i : cls.interfaces)
        w.u2(i);
    for (int pass = 0; pass < 2; pass++) {
        const std::vector<Member> &members = pass == 0 ? cls.fields : cls.methods;
        w.u2(static_cast<uint32_t>(members.size()));
        for (const Member &m : members) {
            w.u2(m.access);
            w.u2(m.name);
            w.u2(m.descriptor);
            write_attributes(w, m.attributes);
        }
    }
    write_attributes(w, cls.attributes);
    return w.bytes;
}

/* A class file whose pool count is 0, which the games' volumes hold in place of some classes: its
 * references name no constant, so it is kept as its bytes. */
bool is_stub(const uint8_t *data, size_t size) {
    return size >= 10 && data[0] == 0xCA && data[1] == 0xFE && data[2] == 0xBA && data[3] == 0xBE && data[8] == 0 &&
           data[9] == 0;
}

/* ---- Texts ---- */

std::string hex(uint32_t value) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "0x%x", value);
    return buffer;
}

/* The text of a Utf8 constant for the listing, and whether it is shown as stored ("raw"): with
 * terminated texts, a text whose last byte is the zero is shown without it. */
std::string utf8_text(const ClassDialect &dialect, const std::string &stored, bool &raw) {
    raw = false;
    if (!dialect.terminated_texts)
        return stored;
    if (!stored.empty() && stored.back() == '\0')
        return stored.substr(0, stored.size() - 1);
    raw = true;
    return stored;
}

std::string stored_of(const ClassDialect &dialect, const std::string &text) {
    return dialect.terminated_texts ? text + '\0' : text;
}

/* A name that the listing may write without quotes. */
bool bare_name(const std::string &name) {
    if (name.empty() || name[0] == '#' || name[0] == '"' || name[0] == ';' || name == "-")
        return false;
    for (unsigned char c : name)
        if (c <= 0x20 || c >= 0x7f || c == '"' || c == ':')
            return false;
    return true;
}

std::string float_text(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    if (!std::isfinite(value))
        return "bits " + hex(bits);
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.9g", static_cast<double>(value));
    /* The shortest text that reads back as the same bits. */
    for (int digits = 1; digits <= 9; digits++) {
        char shorter[48];
        std::snprintf(shorter, sizeof(shorter), "%.*g", digits, static_cast<double>(value));
        float back = std::strtof(shorter, nullptr);
        uint32_t back_bits;
        std::memcpy(&back_bits, &back, sizeof(back_bits));
        if (back_bits == bits) {
            std::snprintf(buffer, sizeof(buffer), "%s", shorter);
            break;
        }
    }
    std::string text = buffer;
    if (text.find_first_of(".eE") == std::string::npos)
        text += ".0";
    return text;
}

/* ---- Access flags ---- */

enum class FlagsOf { Class, Field, Method, Inner };

struct FlagName {
    uint16_t bit;
    const char *name;
};

const FlagName kFlagNames[] = {{0x0001, "public"},    {0x0002, "private"},   {0x0004, "protected"},
                               {0x0008, "static"},    {0x0010, "final"},     {0x0020, "synchronized"},
                               {0x0040, "volatile"},  {0x0080, "transient"}, {0x0100, "native"},
                               {0x0200, "interface"}, {0x0400, "abstract"}};

const char *flag_name(uint16_t bit, FlagsOf of) {
    if (bit == 0x0020 && of == FlagsOf::Class)
        return "super";
    for (const FlagName &f : kFlagNames)
        if (f.bit == bit)
            return f.name;
    return nullptr;
}

std::string flags_text(uint16_t access, FlagsOf of) {
    std::string out;
    uint16_t rest = 0;
    for (int bit = 0; bit < 16; bit++) {
        uint16_t b = static_cast<uint16_t>(1u << bit);
        if (!(access & b))
            continue;
        const char *name = flag_name(b, of);
        if (name) {
            out += name;
            out += ' ';
        } else {
            rest = static_cast<uint16_t>(rest | b);
        }
    }
    if (rest)
        out += hex(rest) + " ";
    return out;
}

/* A word of access flags, or false when the word is none. */
bool flag_word(const std::string &word, FlagsOf of, uint16_t &bits) {
    if (word == "super" && of == FlagsOf::Class) {
        bits = 0x0020;
        return true;
    }
    if (word == "synchronized" && of == FlagsOf::Class)
        return false;
    for (const FlagName &f : kFlagNames)
        if (word == f.name) {
            bits = f.bit;
            return true;
        }
    if (word.size() > 2 && word[0] == '0' && (word[1] == 'x' || word[1] == 'X')) {
        char *end = nullptr;
        unsigned long value = std::strtoul(word.c_str() + 2, &end, 16);
        if (end && *end == 0 && value <= 0xFFFF) {
            bits = static_cast<uint16_t>(value);
            return true;
        }
    }
    return false;
}

/* ---- Descriptors ---- */

/* The slots of one type at text[at], and its end. -1 for a malformed type. */
int type_slots(const std::string &text, size_t &at) {
    if (at >= text.size())
        return -1;
    char c = text[at];
    if (c == '[') {
        while (at < text.size() && text[at] == '[')
            at++;
        if (type_slots(text, at) < 0)
            return -1;
        return 1;
    }
    if (c == 'L') {
        size_t end = text.find(';', at);
        if (end == std::string::npos || end == at + 1)
            return -1;
        at = end + 1;
        return 1;
    }
    at++;
    switch (c) {
    case 'B':
    case 'C':
    case 'F':
    case 'I':
    case 'S':
    case 'Z': return 1;
    case 'J':
    case 'D': return 2;
    default: return -1;
    }
}

bool field_descriptor(const std::string &text, int &slots) {
    size_t at = 0;
    slots = type_slots(text, at);
    return slots > 0 && at == text.size();
}

bool method_descriptor(const std::string &text, int &arguments, int &result) {
    if (text.empty() || text[0] != '(')
        return false;
    size_t at = 1;
    arguments = 0;
    while (at < text.size() && text[at] != ')') {
        int s = type_slots(text, at);
        if (s < 0)
            return false;
        arguments += s;
    }
    if (at >= text.size())
        return false;
    at++;
    if (at < text.size() && text[at] == 'V' && at + 1 == text.size()) {
        result = 0;
        return true;
    }
    result = type_slots(text, at);
    return result > 0 && at == text.size();
}

} // namespace

std::string quote_text(const std::string &bytes) {
    std::string out = "\"";
    for (unsigned char c : bytes) {
        if (c == '\n')
            out += "\\n";
        else if (c == '\t')
            out += "\\t";
        else if (c == '\r')
            out += "\\r";
        else if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20 || c >= 0x7f) {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "\\x%02x", c);
            out += buffer;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out + "\"";
}

bool unquote_text(const std::string &text, std::string &bytes) {
    bytes.clear();
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c != '\\') {
            bytes += c;
            continue;
        }
        if (++i >= text.size())
            return false;
        switch (text[i]) {
        case 'n': bytes += '\n'; break;
        case 't': bytes += '\t'; break;
        case 'r': bytes += '\r'; break;
        case '"': bytes += '"'; break;
        case '\\': bytes += '\\'; break;
        case 'x': {
            int value = 0;
            for (int k = 1; k <= 2; k++) {
                if (i + static_cast<size_t>(k) >= text.size())
                    return false;
                char d = text[i + static_cast<size_t>(k)];
                int digit = d >= '0' && d <= '9'   ? d - '0'
                            : d >= 'a' && d <= 'f' ? d - 'a' + 10
                            : d >= 'A' && d <= 'F' ? d - 'A' + 10
                                                   : -1;
                if (digit < 0)
                    return false;
                value = value * 16 + digit;
            }
            bytes += static_cast<char>(value);
            i += 2;
            break;
        }
        default: return false;
        }
    }
    return true;
}

namespace {

/* ---- The pool by value ---- */

std::string lp(const std::string &s) {
    return std::to_string(s.size()) + ":" + s;
}

/* A constant named by its value, as the listing writes it. tag 0 is a bare index ("#12"). Texts
 * are the bytes as stored (with the zero of a terminated text). */
struct Value {
    uint8_t tag = 0;
    std::string s1, s2, s3;
    uint32_t number = 0;
    int index = -1; /* "#N" given before the value, or alone */
};

std::string value_key(const Value &v) {
    switch (v.tag) {
    case TAG_UTF8: return "U" + lp(v.s1);
    case TAG_INTEGER: return "I" + std::to_string(v.number);
    case TAG_FLOAT: return "F" + std::to_string(v.number);
    case TAG_CLASS: return "C" + lp(v.s1);
    case TAG_STRING: return "S" + lp(v.s1);
    case TAG_NAME_AND_TYPE: return "N" + lp(v.s1) + lp(v.s2);
    case TAG_FIELD:
    case TAG_METHOD:
    case TAG_INTERFACE_METHOD: return std::string(1, static_cast<char>('a' + v.tag)) + lp(v.s1) + lp(v.s2) + lp(v.s3);
    default: return std::string();
    }
}

struct Pool {
    std::vector<Constant> items{Constant()};
    std::map<std::string, uint16_t> first;

    const std::string &utf8(uint16_t index) const {
        static const std::string none;
        return index < items.size() && items[index].tag == TAG_UTF8 ? items[index].bytes : none;
    }
    Value value_of(uint16_t index) const {
        Value v;
        if (index == 0 || index >= items.size())
            return v;
        const Constant &c = items[index];
        v.tag = c.tag;
        switch (c.tag) {
        case TAG_UTF8: v.s1 = c.bytes; break;
        case TAG_INTEGER:
        case TAG_FLOAT: v.number = c.value; break;
        case TAG_CLASS:
        case TAG_STRING: v.s1 = utf8(c.a); break;
        case TAG_NAME_AND_TYPE:
            v.s1 = utf8(c.a);
            v.s2 = utf8(c.b);
            break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD: {
            v.s1 = c.a < items.size() ? utf8(items[c.a].a) : std::string();
            if (c.b < items.size()) {
                v.s2 = utf8(items[c.b].a);
                v.s3 = utf8(items[c.b].b);
            }
            break;
        }
        default: v.tag = 0; break;
        }
        return v;
    }
    void index_all() {
        first.clear();
        for (size_t i = 1; i < items.size(); i++) {
            Value v = value_of(static_cast<uint16_t>(i));
            if (v.tag)
                first.emplace(value_key(v), static_cast<uint16_t>(i));
        }
    }
    /* Whether the value resolves to this index without an explicit "#N". */
    bool first_is(uint16_t index) const {
        Value v = value_of(index);
        auto it = first.find(value_key(v));
        return it != first.end() && it->second == index;
    }
    bool full() const { return items.size() >= 0xFFFF; }
    uint16_t append(const Constant &c) {
        items.push_back(c);
        uint16_t index = static_cast<uint16_t>(items.size() - 1);
        Value v = value_of(index);
        first.emplace(value_key(v), index);
        return index;
    }
    /* The index of a value: the one given with "#N" when it holds that value, else the first
     * entry that holds it, else a new entry at the end. 0 when the pool is full. */
    uint16_t resolve(const Value &v) {
        if (v.tag == 0)
            return v.index > 0 && static_cast<size_t>(v.index) < items.size() ? static_cast<uint16_t>(v.index) : 0;
        const std::string key = value_key(v);
        if (v.index > 0 && static_cast<size_t>(v.index) < items.size() &&
            value_key(value_of(static_cast<uint16_t>(v.index))) == key)
            return static_cast<uint16_t>(v.index);
        auto it = first.find(key);
        if (it != first.end())
            return it->second;
        Constant c;
        c.tag = v.tag;
        auto text = [&](const std::string &s) {
            Value u;
            u.tag = TAG_UTF8;
            u.s1 = s;
            return resolve(u);
        };
        auto ref = [&](uint8_t tag, const std::string &a, const std::string &b) {
            Value u;
            u.tag = tag;
            u.s1 = a;
            u.s2 = b;
            return resolve(u);
        };
        switch (v.tag) {
        case TAG_UTF8: c.bytes = v.s1; break;
        case TAG_INTEGER:
        case TAG_FLOAT: c.value = v.number; break;
        case TAG_CLASS:
        case TAG_STRING: c.a = text(v.s1); break;
        case TAG_NAME_AND_TYPE:
            c.a = text(v.s1);
            c.b = text(v.s2);
            break;
        default:
            c.a = ref(TAG_CLASS, v.s1, std::string());
            c.b = ref(TAG_NAME_AND_TYPE, v.s2, v.s3);
            break;
        }
        bool complete = true;
        if (v.tag == TAG_CLASS || v.tag == TAG_STRING)
            complete = c.a != 0;
        else if (v.tag != TAG_UTF8 && v.tag != TAG_INTEGER && v.tag != TAG_FLOAT)
            complete = c.a != 0 && c.b != 0;
        if (full() || !complete)
            return 0;
        return append(c);
    }
};

/* ---- The instruction table of zbc.h, by name ---- */

struct OpInfo {
    bool known = false;
    bool implemented = false;
    ZbcOperand operand = ZBC_NONE;
    const char *name = nullptr;
};

struct OpTable {
    OpInfo ops[256];
    std::map<std::string, uint8_t> by_name;
    OpTable() {
        uint8_t code[16] = {};
        for (int op = 0; op < 256; op++) {
            code[0] = static_cast<uint8_t>(op);
            ZbcInstruction d;
            zbc_decode(code, sizeof(code), 0, &d);
            OpInfo &info = ops[op];
            info.known = d.known;
            info.implemented = d.implemented;
            info.operand = d.operand;
            info.name = d.name;
            if (d.known && d.name)
                by_name[d.name] = static_cast<uint8_t>(op);
        }
    }
};

const OpTable &op_table() {
    static const OpTable table;
    return table;
}

const char *const kArrayTypes[12] = {nullptr, nullptr,  nullptr, nullptr, "boolean", "char",
                                     "float", "double", "byte",  "short", "int",     "long"};

int32_t s4(const uint8_t *p) {
    return static_cast<int32_t>(zbc_read_u32(p));
}

/* The stack slots an instruction takes and leaves, for the opcodes whose effect is fixed. pop is
 * -1 for those that depend on their operand. */
void fixed_effect(uint8_t op, int &pop, int &push) {
    static const struct Effect {
        signed char pop, push;
    } table[256] = {
        /* 0x00 */ {0, 0},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 2},
        {0, 2},
        {0, 1},
        /* 0x0c */ {0, 1},
        {0, 1},
        {0, 2},
        {0, 2},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 2},
        {0, 1},
        {0, 2},
        {0, 1},
        /* 0x18 */ {0, 2},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 2},
        {0, 2},
        {0, 2},
        {0, 2},
        {0, 1},
        {0, 1},
        /* 0x24 */ {0, 1},
        {0, 1},
        {0, 2},
        {0, 2},
        {0, 2},
        {0, 2},
        {0, 1},
        {0, 1},
        {0, 1},
        {0, 1},
        {2, 1},
        {2, 2},
        /* 0x30 */ {2, 1},
        {2, 2},
        {2, 1},
        {2, 1},
        {2, 1},
        {2, 1},
        {1, 0},
        {2, 0},
        {1, 0},
        {2, 0},
        {1, 0},
        {1, 0},
        /* 0x3c */ {1, 0},
        {1, 0},
        {1, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {1, 0},
        {1, 0},
        {1, 0},
        {1, 0},
        {2, 0},
        /* 0x48 */ {2, 0},
        {2, 0},
        {2, 0},
        {1, 0},
        {1, 0},
        {1, 0},
        {1, 0},
        {3, 0},
        {4, 0},
        {3, 0},
        {4, 0},
        {3, 0},
        /* 0x54 */ {3, 0},
        {3, 0},
        {3, 0},
        {1, 0},
        {2, 0},
        {1, 2},
        {2, 3},
        {3, 4},
        {2, 4},
        {3, 5},
        {4, 6},
        {2, 2},
        /* 0x60 */ {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        /* 0x6c */ {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {1, 1},
        {2, 2},
        {1, 1},
        {2, 2},
        /* 0x78 */ {2, 1},
        {3, 2},
        {2, 1},
        {3, 2},
        {2, 1},
        {3, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        {2, 1},
        {4, 2},
        /* 0x84 */ {0, 0},
        {1, 2},
        {1, 1},
        {1, 2},
        {2, 1},
        {2, 1},
        {2, 2},
        {1, 1},
        {1, 2},
        {1, 2},
        {2, 1},
        {2, 2},
        /* 0x90 */ {2, 1},
        {1, 1},
        {1, 1},
        {1, 1},
        {4, 1},
        {2, 1},
        {2, 1},
        {4, 1},
        {4, 1},
        {1, 0},
        {1, 0},
        {1, 0},
        /* 0x9c */ {1, 0},
        {1, 0},
        {1, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {2, 0},
        {0, 0},
        /* 0xa8 */ {0, 1},
        {0, 0},
        {1, 0},
        {1, 0},
        {1, 0},
        {2, 0},
        {1, 0},
        {2, 0},
        {1, 0},
        {0, 0},
        {-1, 0},
        {-1, 0},
        /* 0xb4 */ {-1, 0},
        {-1, 0},
        {-1, 0},
        {-1, 0},
        {-1, 0},
        {-1, 0},
        {0, 0},
        {0, 1},
        {1, 1},
        {1, 1},
        {1, 1},
        {1, 0},
        /* 0xc0 */ {1, 1},
        {1, 1},
        {1, 0},
        {1, 0},
        {0, 0},
        {-1, 0},
        {1, 0},
        {1, 0},
        {0, 0},
        {0, 1},
    };
    pop = table[op].pop;
    push = table[op].push;
}

bool ends_flow(uint8_t op) {
    return op == 0xa7 || op == 0xc8 || op == 0xa9 || op == 0xaa || op == 0xab || (op >= 0xac && op <= 0xb1) ||
           op == 0xbf;
}

/* The local slots an instruction uses: the highest index + 1, or 0. */
int locals_used(uint8_t op, int index) {
    if (op >= 0x15 && op <= 0x19)
        return index + ((op == 0x16 || op == 0x18) ? 2 : 1);
    if (op >= 0x36 && op <= 0x3a)
        return index + ((op == 0x37 || op == 0x39) ? 2 : 1);
    if (op >= 0x1a && op <= 0x2d) {
        int group = (op - 0x1a) / 4, n = (op - 0x1a) % 4;
        return n + ((group == 1 || group == 3) ? 2 : 1);
    }
    if (op >= 0x3b && op <= 0x4e) {
        int group = (op - 0x3b) / 4, n = (op - 0x3b) % 4;
        return n + ((group == 1 || group == 3) ? 2 : 1);
    }
    if (op == 0x84 || op == 0xa9)
        return index + 1;
    return 0;
}

} // namespace

namespace {

/* ---- The listing ---- */

struct Lister {
    const ClassDialect &dialect;
    const ClassFile &cls;
    Pool pool;
    std::string out;
    std::string error;

    Lister(const ClassDialect &d, const ClassFile &c) : dialect(d), cls(c) {
        pool.items = c.pool;
        pool.index_all();
    }

    std::string text_of(uint16_t utf8_index, bool &raw) const { return utf8_text(dialect, pool.utf8(utf8_index), raw); }
    /* A name (a class, a member, a descriptor) as a token, or empty when it cannot be one. */
    std::string name_token(uint16_t utf8_index) const {
        bool raw = false;
        std::string text = text_of(utf8_index, raw);
        if (raw)
            return "raw " + quote_text(text);
        return bare_name(text) && text != "raw" ? text : quote_text(text);
    }
    std::string prefix(uint16_t index) const {
        return pool.first_is(index) ? std::string() : "#" + std::to_string(index) + " ";
    }

    /* The value of a constant as the listing writes it, with "#N" when the value alone would
     * name another entry or cannot be written. */
    std::string value(uint16_t index) const {
        if (index == 0 || index >= pool.items.size())
            return "#" + std::to_string(index);
        const Constant &c = pool.items[index];
        std::string text;
        switch (c.tag) {
        case TAG_UTF8: {
            bool raw = false;
            std::string t = utf8_text(dialect, c.bytes, raw);
            text = (raw ? "raw " : "") + quote_text(t);
            break;
        }
        case TAG_INTEGER: text = "int " + std::to_string(static_cast<int32_t>(c.value)); break;
        case TAG_FLOAT: text = "float " + float_text(c.value); break;
        case TAG_CLASS: text = name_token(c.a); break;
        case TAG_STRING: {
            bool raw = false;
            std::string t = text_of(c.a, raw);
            text = (raw ? "raw " : "") + quote_text(t);
            break;
        }
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD: {
            const Constant &owner = pool.items[c.a];
            const Constant &nat = pool.items[c.b];
            bool raw1 = false, raw2 = false, raw3 = false;
            std::string o = text_of(owner.a, raw1), n = text_of(nat.a, raw2), d = text_of(nat.b, raw3);
            if (raw1 || raw2 || raw3 || !bare_name(o) || !bare_name(n) || !bare_name(d) ||
                n.find('.') != std::string::npos || n.find('(') != std::string::npos)
                break;
            text = c.tag == TAG_FIELD ? o + "." + n + " " + d : o + "." + n + d;
            break;
        }
        default: break;
        }
        if (text.empty())
            return "#" + std::to_string(index);
        return prefix(index) + text;
    }
    /* A Utf8 constant used as a name, with "#N" when the name alone would give another entry. */
    std::string name(uint16_t index) const { return prefix(index) + name_token(index); }
    std::string class_name(uint16_t index) const {
        if (index == 0)
            return "-";
        return value(index);
    }

    void line(const std::string &text) { out += text + "\n"; }

    bool attribute_is(const Attribute &a, const char *name) const {
        return pool.utf8(a.name) == stored_of(dialect, name);
    }

    bool field(const Member &f) {
        std::string text = ".field " + flags_text(f.access, FlagsOf::Field) + name(f.descriptor) + " " + name(f.name);
        for (const Attribute &a : f.attributes) {
            if (attribute_is(a, "ConstantValue") && a.bytes.size() == 2 && pool.first_is(a.name)) {
                text += " = " + value(static_cast<uint16_t>(a.bytes[0] << 8 | a.bytes[1]));
            } else if (attribute_is(a, "Synthetic") && a.bytes.empty() && pool.first_is(a.name)) {
                text += " synthetic";
            } else {
                error = "field " + pool.utf8(f.name) + " has an attribute the listing does not show";
                return false;
            }
        }
        line(text);
        return true;
    }

    bool method(const Member &m) {
        std::string head = name(m.name);
        std::string desc = name(m.descriptor);
        bool bare = pool.first_is(m.name) && pool.first_is(m.descriptor) && head.find('"') == std::string::npos &&
                    desc.find('"') == std::string::npos;
        line(".method " + flags_text(m.access, FlagsOf::Method) + (bare ? head + desc : head + " " + desc));
        for (const Attribute &a : m.attributes) {
            if (!attribute_is(a, "Code") || !pool.first_is(a.name) || &a != &m.attributes.front()) {
                error = "method " + pool.utf8(m.name) + " has an attribute the listing does not show";
                return false;
            }
            if (!code(m, a))
                return false;
        }
        line(".end method");
        return true;
    }

    bool code(const Member &m, const Attribute &a) {
        Reader r{a.bytes.data(), a.bytes.size(), 0, false};
        uint16_t max_stack = r.u2(), max_locals = r.u2();
        uint32_t length = r.u4();
        if (r.failed || !r.need(length)) {
            error = "the code of " + pool.utf8(m.name) + " is cut short";
            return false;
        }
        const uint8_t *code = a.bytes.data() + r.at;
        r.at += length;
        if (r.u2() != 0) {
            error = "the method " + pool.utf8(m.name) + " has an exception table, which the listing does not show";
            return false;
        }
        std::vector<Attribute> inner;
        if (!read_attributes(r, inner) || r.at != a.bytes.size()) {
            error = "the code attribute of " + pool.utf8(m.name) + " is malformed";
            return false;
        }
        std::vector<LineEntry> lines;
        bool has_table = false;
        for (const Attribute &t : inner) {
            if (!attribute_is(t, "LineNumberTable") || has_table || !pool.first_is(t.name)) {
                error = "the code of " + pool.utf8(m.name) + " has an attribute the listing does not show";
                return false;
            }
            has_table = true;
            Reader lr{t.bytes.data(), t.bytes.size(), 0, false};
            uint16_t count = lr.u2();
            for (uint16_t i = 0; i < count && !lr.failed; i++) {
                LineEntry e;
                e.pc = lr.u2();
                e.line = lr.u2();
                lines.push_back(e);
            }
            if (lr.failed || lr.at != t.bytes.size()) {
                error = "the line table of " + pool.utf8(m.name) + " is malformed";
                return false;
            }
        }
        for (size_t i = 1; i < lines.size(); i++)
            if (lines[i].pc < lines[i - 1].pc) {
                error = "the line table of " + pool.utf8(m.name) + " is not in the order of the code";
                return false;
            }
        line("    .limit stack " + std::to_string(max_stack));
        line("    .limit locals " + std::to_string(max_locals));
        if (has_table && lines.empty())
            line("    .lines");

        /* Instruction starts and branch targets. */
        struct Ins {
            ZbcInstruction d;
            std::vector<std::pair<int64_t, uint32_t>> cases; /* key, target */
            uint32_t default_target = 0;
            int interface_count = 0;
        };
        std::vector<Ins> list;
        std::set<uint32_t> starts, targets;
        for (uint32_t pc = 0; pc < length;) {
            Ins ins;
            zbc_decode(code, length, pc, &ins.d);
            const ZbcInstruction &d = ins.d;
            if (!d.known || d.operand == ZBC_WIDE || pc + d.length > length) {
                error = "the code of " + pool.utf8(m.name) + " holds an instruction the listing does not show at " +
                        std::to_string(pc);
                return false;
            }
            starts.insert(pc);
            if (d.operand == ZBC_BRANCH || d.operand == ZBC_BRANCH4)
                targets.insert(static_cast<uint32_t>(d.value));
            if (d.operand == ZBC_TABLE || d.operand == ZBC_LOOKUP) {
                uint32_t at = (pc + 4) & ~3u;
                for (uint32_t p = pc + 1; p < at; p++)
                    if (code[p] != 0) {
                        error = "a switch of " + pool.utf8(m.name) + " has padding that is not zero";
                        return false;
                    }
                ins.default_target = static_cast<uint32_t>(static_cast<int64_t>(pc) + s4(code + at));
                if (d.operand == ZBC_TABLE) {
                    int32_t low = s4(code + at + 4), high = s4(code + at + 8);
                    if (high < low || static_cast<int64_t>(high) - low >= 65536) {
                        error = "a damaged switch in " + pool.utf8(m.name);
                        return false;
                    }
                    for (int64_t k = low; k <= high; k++)
                        ins.cases.push_back(
                            {k, static_cast<uint32_t>(pc + s4(code + at + 12 + 4 * static_cast<uint32_t>(k - low)))});
                } else {
                    int32_t pairs = s4(code + at + 4);
                    if (pairs < 0 || pairs >= 65536) {
                        error = "a damaged switch in " + pool.utf8(m.name);
                        return false;
                    }
                    for (int32_t k = 0; k < pairs; k++)
                        ins.cases.push_back(
                            {s4(code + at + 8 + 8 * static_cast<uint32_t>(k)),
                             static_cast<uint32_t>(pc + s4(code + at + 12 + 8 * static_cast<uint32_t>(k)))});
                }
                targets.insert(ins.default_target);
                for (auto &c : ins.cases)
                    targets.insert(c.second);
            }
            if (d.operand == ZBC_INTERFACE)
                ins.interface_count = code[pc + 3];
            list.push_back(ins);
            pc += d.length;
        }
        for (uint32_t t : targets)
            if (!starts.count(t)) {
                error =
                    "a branch of " + pool.utf8(m.name) + " goes to " + std::to_string(t) + ", which is no instruction";
                return false;
            }
        for (const LineEntry &e : lines)
            if (!starts.count(e.pc)) {
                error = "the line table of " + pool.utf8(m.name) + " names " + std::to_string(e.pc) +
                        ", which is no instruction";
                return false;
            }
        if (dialect.implemented_only)
            for (const Ins &ins : list)
                if (!ins.d.implemented) {
                    line("    ; The game's machine steps over the instructions it does not run by one byte.");
                    line("    .allow unrun");
                    break;
                }
        auto label = [](uint32_t pc) { return "L" + std::to_string(pc); };
        size_t next_line = 0;
        for (const Ins &ins : list) {
            const ZbcInstruction &d = ins.d;
            if (targets.count(d.pc))
                line(label(d.pc) + ":");
            while (next_line < lines.size() && lines[next_line].pc == d.pc)
                line("    .line " + std::to_string(lines[next_line++].line));
            std::string text = std::string("    ") + d.name;
            switch (d.operand) {
            case ZBC_NONE: break;
            case ZBC_LOCAL:
            case ZBC_BYTE: text += " " + std::to_string(d.value); break;
            case ZBC_SHORT:
                text +=
                    " " + std::to_string(dialect.sipush_unsigned && d.opcode == 0x11 ? (d.value & 0xFFFF) : d.value);
                break;
            case ZBC_CONST1:
            case ZBC_CONST2:
            case ZBC_INTERFACE:
            case ZBC_MULTIARRAY: {
                text += " " + value(static_cast<uint16_t>(d.value));
                if (d.operand == ZBC_MULTIARRAY)
                    text += " " + std::to_string(d.second);
                if (d.operand == ZBC_INTERFACE) {
                    Value v = pool.value_of(static_cast<uint16_t>(d.value));
                    int arguments = 0, result = 0;
                    bool raw = false;
                    std::string desc = utf8_text(dialect, v.s3, raw);
                    if (!method_descriptor(desc, arguments, result) || arguments + 1 != ins.interface_count ||
                        code[d.pc + 4] != 0) {
                        error = "an interface call of " + pool.utf8(m.name) + " has a count the listing does not show";
                        return false;
                    }
                }
                break;
            }
            case ZBC_BRANCH:
            case ZBC_BRANCH4: text += " " + label(static_cast<uint32_t>(d.value)); break;
            case ZBC_IINC: text += " " + std::to_string(d.value) + " " + std::to_string(d.second); break;
            case ZBC_ATYPE:
                if (d.value < 4 || d.value > 11) {
                    error = "an array of an unknown type in " + pool.utf8(m.name);
                    return false;
                }
                text += std::string(" ") + kArrayTypes[d.value];
                break;
            case ZBC_TABLE:
            case ZBC_LOOKUP:
                line(text);
                for (const auto &c : ins.cases)
                    line("        " + std::to_string(c.first) + ": " + label(c.second));
                text = "        default: " + label(ins.default_target);
                break;
            case ZBC_WIDE: break;
            }
            line(text);
        }
        if (next_line != lines.size()) {
            error = "the line table of " + pool.utf8(m.name) + " is not in the order of the code";
            return false;
        }
        return true;
    }

    bool pool_section() {
        line(".pool");
        for (size_t i = 1; i < pool.items.size(); i++) {
            const Constant &c = pool.items[i];
            std::string text = "    #" + std::to_string(i) + " ";
            switch (c.tag) {
            case TAG_UTF8: {
                bool raw = false;
                std::string t = utf8_text(dialect, c.bytes, raw);
                text += std::string("Utf8 ") + (raw ? "raw " : "") + quote_text(t);
                break;
            }
            case TAG_INTEGER: text += "Integer " + std::to_string(static_cast<int32_t>(c.value)); break;
            case TAG_FLOAT: text += "Float " + float_text(c.value); break;
            case TAG_CLASS: text += "Class #" + std::to_string(c.a); break;
            case TAG_STRING: text += "String #" + std::to_string(c.a); break;
            case TAG_FIELD: text += "Fieldref #" + std::to_string(c.a) + " #" + std::to_string(c.b); break;
            case TAG_METHOD: text += "Methodref #" + std::to_string(c.a) + " #" + std::to_string(c.b); break;
            case TAG_INTERFACE_METHOD:
                text += "InterfaceMethodref #" + std::to_string(c.a) + " #" + std::to_string(c.b);
                break;
            case TAG_NAME_AND_TYPE: text += "NameAndType #" + std::to_string(c.a) + " #" + std::to_string(c.b); break;
            default: error = "the pool holds a constant the listing does not show"; return false;
            }
            line(text);
        }
        line(".end pool");
        return true;
    }

    bool run(const std::string &title) {
        line("; " + title);
        line("; A listing of the class: edit the code above the pool, which keeps the order of the stored");
        line("; pool. Texts, numbers, classes and members are written by their value, branches by labels.");
        line("");
        line(".class " + flags_text(cls.access, FlagsOf::Class) + class_name(cls.this_class));
        line(".version " + std::to_string(cls.major) + " " + std::to_string(cls.minor));
        line(".super " + class_name(cls.super_class));
        for (uint16_t i : cls.interfaces)
            line(".implements " + class_name(i));
        for (const Attribute &a : cls.attributes) {
            if (attribute_is(a, "SourceFile") && a.bytes.size() == 2 && pool.first_is(a.name)) {
                line(".source " + value(static_cast<uint16_t>(a.bytes[0] << 8 | a.bytes[1])));
            } else if (attribute_is(a, "InnerClasses") && pool.first_is(a.name)) {
                Reader r{a.bytes.data(), a.bytes.size(), 0, false};
                uint16_t count = r.u2();
                if (count == 0)
                    line(".inner none");
                for (uint16_t k = 0; k < count && !r.failed; k++) {
                    uint16_t inner = r.u2(), outer = r.u2(), inner_name = r.u2(), flags = r.u2();
                    line(".inner " + class_name(inner) + " " + class_name(outer) + " " +
                         (inner_name ? name(inner_name) : std::string("-")) + " " + flags_text(flags, FlagsOf::Inner));
                }
                if (r.failed || r.at != a.bytes.size()) {
                    error = "the inner classes of the class are malformed";
                    return false;
                }
            } else {
                error = "the class has an attribute the listing does not show";
                return false;
            }
        }
        if (!cls.fields.empty())
            line("");
        for (const Member &f : cls.fields)
            if (!field(f))
                return false;
        for (const Member &m : cls.methods) {
            line("");
            if (!method(m))
                return false;
        }
        line("");
        return pool_section();
    }
};

} // namespace

bool class_to_text(const uint8_t *data, size_t size, const ClassDialect &dialect, const std::string &title,
                   std::string &text, std::string &error) {
    if (is_stub(data, size)) {
        text = "; " + title + "\n; A stub: a class file with an empty constant pool, kept as its bytes.\n\n.stub ";
        for (size_t i = 0; i < size; i++) {
            char buffer[4];
            std::snprintf(buffer, sizeof(buffer), "%02x", data[i]);
            text += buffer;
        }
        text += "\n";
        return true;
    }
    ClassFile cls;
    if (!parse_class(data, size, cls, error))
        return false;
    Lister lister(dialect, cls);
    if (!lister.run(title)) {
        error = lister.error;
        return false;
    }
    /* Trailing blanks of a line would be lost to editors that strip them. */
    std::string out;
    out.reserve(lister.out.size());
    size_t at = 0;
    while (at < lister.out.size()) {
        size_t end = lister.out.find('\n', at);
        std::string l = lister.out.substr(at, end - at);
        while (!l.empty() && l.back() == ' ')
            l.pop_back();
        out += l + "\n";
        at = end + 1;
    }
    text = std::move(out);
    return true;
}

bool class_members(const uint8_t *data, size_t size, const ClassDialect &dialect, std::string &name,
                   ClassMembers &members, std::string &error) {
    ClassFile cls;
    if (!parse_class(data, size, cls, error))
        return false;
    Pool pool;
    pool.items = cls.pool;
    bool raw = false;
    auto text = [&](uint16_t index) { return utf8_text(dialect, pool.utf8(index), raw); };
    auto class_text = [&](uint16_t index) {
        return index && index < pool.items.size() && pool.items[index].tag == TAG_CLASS ? text(pool.items[index].a)
                                                                                        : std::string();
    };
    name = class_text(cls.this_class);
    members = ClassMembers();
    members.super = class_text(cls.super_class);
    for (const Member &m : cls.methods)
        members.methods.insert(text(m.name) + text(m.descriptor));
    for (const Member &f : cls.fields)
        members.fields.insert(text(f.name) + " " + text(f.descriptor));
    return true;
}

namespace {

/* ---- Reading a listing ---- */

using Token = ListingToken;

bool tokenize(const std::string &line, std::vector<Token> &out, std::string &error) {
    out.clear();
    size_t i = 0;
    while (i < line.size()) {
        char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == ';')
            break;
        Token t;
        if (c == '"') {
            size_t j = i + 1;
            std::string inside;
            bool closed = false;
            while (j < line.size()) {
                if (line[j] == '\\' && j + 1 < line.size()) {
                    inside += line[j];
                    inside += line[j + 1];
                    j += 2;
                    continue;
                }
                if (line[j] == '"') {
                    closed = true;
                    break;
                }
                inside += line[j++];
            }
            if (!closed) {
                error = "a text has no closing quote";
                return false;
            }
            if (!unquote_text(inside, t.text)) {
                error = "a text has a malformed escape (\\n, \\t, \\r, \\\", \\\\ or \\x with two hex digits)";
                return false;
            }
            t.quoted = true;
            i = j + 1;
        } else {
            size_t j = i;
            while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r' && line[j] != '"')
                j++;
            t.text = line.substr(i, j - i);
            i = j;
        }
        out.push_back(std::move(t));
    }
    return true;
}

bool parse_int(const std::string &text, int64_t &value) {
    if (text.empty())
        return false;
    errno = 0;
    char *end = nullptr;
    long long v = std::strtoll(text.c_str(), &end, 0);
    if (errno || !end || *end)
        return false;
    value = v;
    return true;
}

bool is_identifier(const std::string &text) {
    if (text.empty() || !(std::isalpha(static_cast<unsigned char>(text[0])) || text[0] == '_'))
        return false;
    for (char c : text)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
            return false;
    return true;
}

struct Errors {
    std::vector<std::string> list;
    void add(int line, const std::string &message) {
        if (list.size() < 40)
            list.push_back("line " + std::to_string(line) + ": " + message);
    }
    bool any() const { return !list.empty(); }
    std::string text() const {
        std::string out;
        for (const std::string &l : list)
            out += (out.empty() ? "" : "\n") + l;
        return out;
    }
};

struct Cursor {
    const std::vector<Token> &tokens;
    size_t at = 0;
    bool done() const { return at >= tokens.size(); }
    const Token *peek() const { return done() ? nullptr : &tokens[at]; }
    bool word(const char *w) const { return !done() && !tokens[at].quoted && tokens[at].text == w; }
};

enum class Want { Name, Class, Constant, Field, Method, InterfaceMethod };

/* One value of the kind wanted, with "#N" before it or alone (alone only where nothing else follows
 * on the line, for the instructions). */
bool parse_value(Cursor &c, Want want, const ClassDialect &dialect, bool alone_allowed, Value &v, std::string &error) {
    v = Value();
    const Token *t = c.peek();
    if (!t) {
        error = "a value is missing";
        return false;
    }
    if (!t->quoted && t->text.size() > 1 && t->text[0] == '#') {
        int64_t index = 0;
        if (!parse_int(t->text.substr(1), index) || index <= 0 || index >= 0xFFFF) {
            error = "\"" + t->text + "\" is no constant number";
            return false;
        }
        v.index = static_cast<int>(index);
        c.at++;
        if (c.done()) {
            if (!alone_allowed) {
                error = "a value must follow " + t->text;
                return false;
            }
            return true;
        }
        t = c.peek();
    }
    int keep_index = v.index;
    auto text_value = [&](uint8_t tag, std::string &into) {
        const Token *x = c.peek();
        bool raw = false;
        if (x && !x->quoted && x->text == "raw" && c.at + 1 < c.tokens.size() && c.tokens[c.at + 1].quoted) {
            raw = true;
            c.at++;
            x = c.peek();
        }
        if (!x) {
            error = "a value is missing";
            return false;
        }
        if (!x->quoted && (x->text.empty() || x->text[0] == '#')) {
            error = "\"" + x->text + "\" is no name";
            return false;
        }
        into = raw ? x->text : stored_of(dialect, x->text);
        v.tag = tag;
        c.at++;
        return true;
    };
    switch (want) {
    case Want::Name: return text_value(TAG_UTF8, v.s1);
    case Want::Class: return text_value(TAG_CLASS, v.s1);
    case Want::Constant: {
        if (t->quoted || (t->text == "raw" && !t->quoted)) {
            bool ok = text_value(TAG_STRING, v.s1);
            v.index = keep_index;
            return ok;
        }
        if (t->text == "int") {
            c.at++;
            int64_t n = 0;
            if (c.done() || !parse_int(c.peek()->text, n) || n < INT32_MIN || n > UINT32_MAX) {
                error = "int takes a 32-bit number";
                return false;
            }
            c.at++;
            v.tag = TAG_INTEGER;
            v.number = static_cast<uint32_t>(n);
            v.index = keep_index;
            return true;
        }
        if (t->text == "float") {
            c.at++;
            if (c.word("bits")) {
                c.at++;
                int64_t n = 0;
                if (c.done() || !parse_int(c.peek()->text, n) || n < 0 || n > UINT32_MAX) {
                    error = "float bits takes a 32-bit number";
                    return false;
                }
                v.number = static_cast<uint32_t>(n);
            } else {
                if (c.done()) {
                    error = "float takes a number";
                    return false;
                }
                const std::string &s = c.peek()->text;
                char *end = nullptr;
                errno = 0;
                float f = std::strtof(s.c_str(), &end);
                if (s.empty() || !end || *end || errno) {
                    error = "\"" + s + "\" is no float number";
                    return false;
                }
                std::memcpy(&v.number, &f, sizeof(f));
            }
            c.at++;
            v.tag = TAG_FLOAT;
            v.index = keep_index;
            return true;
        }
        if (t->text == "class") {
            c.at++;
            bool ok = text_value(TAG_CLASS, v.s1);
            v.index = keep_index;
            return ok;
        }
        error = "a constant is a text in quotes, int N, float X or class NAME";
        return false;
    }
    case Want::Field:
    case Want::Method:
    case Want::InterfaceMethod: {
        if (t->quoted) {
            error = "a member is written owner.name";
            return false;
        }
        std::string whole = t->text, owner, member, desc;
        c.at++;
        if (want == Want::Field) {
            size_t dot = whole.rfind('.');
            if (dot == std::string::npos || dot == 0 || dot + 1 == whole.size() || c.done()) {
                error = "a field is written owner.name descriptor";
                return false;
            }
            owner = whole.substr(0, dot);
            member = whole.substr(dot + 1);
            desc = c.peek()->text;
            c.at++;
            v.tag = TAG_FIELD;
        } else {
            size_t paren = whole.find('(');
            size_t dot = paren == std::string::npos ? std::string::npos : whole.rfind('.', paren);
            if (dot == std::string::npos || dot == 0 || dot + 1 == paren) {
                error = "a method is written owner.name(descriptor)result";
                return false;
            }
            owner = whole.substr(0, dot);
            member = whole.substr(dot + 1, paren - dot - 1);
            desc = whole.substr(paren);
            v.tag = want == Want::Method ? TAG_METHOD : TAG_INTERFACE_METHOD;
        }
        v.s1 = stored_of(dialect, owner);
        v.s2 = stored_of(dialect, member);
        v.s3 = stored_of(dialect, desc);
        v.index = keep_index;
        return true;
    }
    }
    return false;
}

bool parse_flags(Cursor &c, FlagsOf of, uint16_t &access) {
    access = 0;
    uint16_t bits = 0;
    while (!c.done() && !c.peek()->quoted && flag_word(c.peek()->text, of, bits)) {
        access = static_cast<uint16_t>(access | bits);
        c.at++;
    }
    return true;
}

struct PInstr {
    uint8_t op = 0;
    int64_t a = 0, b = 0;
    std::string label;
    Value value;
    bool has_value = false;
    std::vector<std::pair<int64_t, std::string>> cases;
    std::vector<int> case_lines;
    std::string default_label;
    bool open = false; /* a switch that takes case lines */
    uint32_t pc = 0, size = 0;
    uint16_t index = 0;
};

struct PItem {
    enum Kind { Label, Line, Instr } kind = Instr;
    int line = 0;
    std::string name;
    int64_t number = 0;
    PInstr ins;
};

struct PMethod {
    int line = 0;
    uint16_t access = 0;
    Value name, desc;
    bool has_code = false, empty_lines = false, allow_unrun = false;
    int64_t limit_stack = 0, limit_locals = 0;
    std::vector<PItem> items;
};

struct PField {
    int line = 0;
    uint16_t access = 0;
    Value desc, name;
    std::vector<std::pair<bool, Value>> attributes; /* true: ConstantValue, false: Synthetic */
};

struct PInner {
    Value inner, outer, name;
    bool has_inner = false, has_outer = false, has_name = false;
    uint16_t flags = 0;
};

struct PAttribute {
    bool source = false;
    int line = 0;
    Value value;
    std::vector<PInner> inners;
};

struct PPool {
    int line = 0;
    Constant c;
};

struct PClass {
    bool has_class = false;
    int class_line = 0;
    uint16_t access = 0;
    Value this_class, super_class;
    bool has_super = false, super_none = false;
    int64_t major = 45, minor = 3;
    std::vector<std::pair<int, Value>> interfaces;
    std::vector<PField> fields;
    std::vector<PMethod> methods;
    std::vector<PAttribute> attributes;
    bool has_pool = false;
    std::vector<PPool> pool;
};

bool parse_listing(const std::string &text, const ClassDialect &dialect, PClass &out, Errors &errors) {
    enum class State { Top, Method, Pool } state = State::Top;
    const OpTable &ops = op_table();
    std::vector<Token> tokens;
    size_t at = 0;
    int number = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        number++;
        std::string error;
        if (!tokenize(line, tokens, error)) {
            errors.add(number, error);
            continue;
        }
        if (tokens.empty())
            continue;
        Cursor c{tokens, 0};
        const std::string head = tokens[0].quoted ? std::string() : tokens[0].text;
        auto fail = [&](const std::string &message) { errors.add(number, message); };
        auto rest_empty = [&]() {
            if (!c.done())
                fail("\"" + c.peek()->text + "\" is too much on the line");
        };

        if (state == State::Pool) {
            if (head == ".end" && tokens.size() == 2 && tokens[1].text == "pool") {
                state = State::Top;
                continue;
            }
            int64_t index = 0;
            if (head.size() < 2 || head[0] != '#' || !parse_int(head.substr(1), index) ||
                index != static_cast<int64_t>(out.pool.size()) + 1 || tokens.size() < 3) {
                fail("a pool line is #N KIND VALUE, with N counting from 1");
                continue;
            }
            PPool p;
            p.line = number;
            const std::string kind = tokens[1].text;
            c.at = 2;
            auto ref = [&](uint16_t &into) {
                int64_t n = 0;
                if (c.done() || c.peek()->text.size() < 2 || c.peek()->text[0] != '#' ||
                    !parse_int(c.peek()->text.substr(1), n) || n <= 0 || n >= 0xFFFF) {
                    fail(kind + " takes constant numbers #N");
                    return false;
                }
                into = static_cast<uint16_t>(n);
                c.at++;
                return true;
            };
            bool ok = true;
            if (kind == "Utf8") {
                p.c.tag = TAG_UTF8;
                bool raw = c.word("raw");
                if (raw)
                    c.at++;
                if (c.done() || !c.peek()->quoted) {
                    fail("Utf8 takes a text in quotes");
                    continue;
                }
                p.c.bytes = raw ? c.peek()->text : stored_of(dialect, c.peek()->text);
                c.at++;
            } else if (kind == "Integer" || kind == "Float") {
                Value v;
                std::vector<Token> shifted(tokens.begin() + 1, tokens.end());
                shifted[0].text = kind == "Integer" ? "int" : "float";
                Cursor sc{shifted, 0};
                if (!parse_value(sc, Want::Constant, dialect, false, v, error)) {
                    fail(error);
                    continue;
                }
                p.c.tag = v.tag;
                p.c.value = v.number;
                c.at = sc.at + 1;
            } else if (kind == "Class" || kind == "String") {
                p.c.tag = kind == "Class" ? TAG_CLASS : TAG_STRING;
                ok = ref(p.c.a);
            } else if (kind == "Fieldref" || kind == "Methodref" || kind == "InterfaceMethodref" ||
                       kind == "NameAndType") {
                p.c.tag = kind == "Fieldref"             ? TAG_FIELD
                          : kind == "Methodref"          ? TAG_METHOD
                          : kind == "InterfaceMethodref" ? TAG_INTERFACE_METHOD
                                                         : TAG_NAME_AND_TYPE;
                ok = ref(p.c.a) && ref(p.c.b);
            } else {
                fail("\"" + kind + "\" is no kind of constant");
                continue;
            }
            if (!ok)
                continue;
            rest_empty();
            out.pool.push_back(p);
            continue;
        }

        if (state == State::Method) {
            PMethod &m = out.methods.back();
            if (head == ".end") {
                if (tokens.size() != 2 || tokens[1].text != "method")
                    fail("a method ends with .end method");
                state = State::Top;
                continue;
            }
            /* A case line of the switch before it. */
            if (!m.items.empty() && m.items.back().kind == PItem::Instr && m.items.back().ins.open &&
                tokens.size() == 2 && head.size() > 1 && head.back() == ':') {
                PInstr &sw = m.items.back().ins;
                std::string key = head.substr(0, head.size() - 1);
                if (!is_identifier(tokens[1].text)) {
                    fail("a case is KEY: LABEL");
                    continue;
                }
                if (key == "default") {
                    if (!sw.default_label.empty())
                        fail("the switch has a second default");
                    sw.default_label = tokens[1].text;
                    sw.open = false;
                    continue;
                }
                int64_t k = 0;
                if (!parse_int(key, k) || k < INT32_MIN || k > INT32_MAX) {
                    fail("\"" + key + "\" is no 32-bit case key");
                    continue;
                }
                sw.cases.push_back({k, tokens[1].text});
                sw.case_lines.push_back(number);
                continue;
            }
            if (!m.items.empty() && m.items.back().kind == PItem::Instr)
                m.items.back().ins.open = false;
            if (tokens.size() == 1 && head.size() > 1 && head.back() == ':') {
                std::string name = head.substr(0, head.size() - 1);
                if (!is_identifier(name)) {
                    fail("\"" + name + "\" is no label name (letters, digits and _)");
                    continue;
                }
                PItem item;
                item.kind = PItem::Label;
                item.line = number;
                item.name = name;
                m.items.push_back(item);
                continue;
            }
            if (head == ".limit") {
                int64_t n = 0;
                if (tokens.size() != 3 || (tokens[1].text != "stack" && tokens[1].text != "locals") ||
                    !parse_int(tokens[2].text, n) || n < 0 || n > 0xFFFF) {
                    fail(".limit stack N or .limit locals N, N from 0 to 65535");
                    continue;
                }
                (tokens[1].text == "stack" ? m.limit_stack : m.limit_locals) = n;
                m.has_code = true;
                continue;
            }
            if (head == ".allow") {
                if (tokens.size() != 2 || tokens[1].text != "unrun")
                    fail(".allow unrun is the only .allow");
                m.allow_unrun = true;
                continue;
            }
            if (head == ".lines") {
                m.empty_lines = true;
                m.has_code = true;
                continue;
            }
            if (head == ".line") {
                int64_t n = 0;
                if (tokens.size() != 2 || !parse_int(tokens[1].text, n) || n < 0 || n > 0xFFFF) {
                    fail(".line takes a line number from 0 to 65535");
                    continue;
                }
                PItem item;
                item.kind = PItem::Line;
                item.line = number;
                item.number = n;
                m.items.push_back(item);
                m.has_code = true;
                continue;
            }
            auto found = ops.by_name.find(head);
            if (found == ops.by_name.end()) {
                fail("\"" + head + "\" is no instruction");
                continue;
            }
            PItem item;
            item.line = number;
            PInstr &ins = item.ins;
            ins.op = found->second;
            const OpInfo &info = ops.ops[ins.op];
            if (dialect.implemented_only && !info.implemented && !m.allow_unrun) {
                fail(head + " is an instruction the game's script machine does not run (.allow unrun lets it stand)");
                continue;
            }
            c.at = 1;
            bool ok = true;
            auto number_operand = [&](int64_t low, int64_t high, int64_t &into, const char *what) {
                int64_t n = 0;
                if (c.done() || !parse_int(c.peek()->text, n) || n < low || n > high) {
                    fail(head + " takes " + what + " from " + std::to_string(low) + " to " + std::to_string(high));
                    return false;
                }
                into = n;
                c.at++;
                return true;
            };
            switch (info.operand) {
            case ZBC_NONE: break;
            case ZBC_LOCAL: ok = number_operand(0, 255, ins.a, "a local number"); break;
            case ZBC_BYTE: ok = number_operand(-128, 127, ins.a, "a number"); break;
            case ZBC_SHORT: ok = number_operand(-32768, 65535, ins.a, "a number"); break;
            case ZBC_CONST1:
            case ZBC_CONST2:
            case ZBC_INTERFACE:
            case ZBC_MULTIARRAY: {
                Want want = Want::Class;
                if (ins.op == 0x12 || ins.op == 0x13)
                    want = Want::Constant;
                else if (ins.op >= 0xb2 && ins.op <= 0xb5)
                    want = Want::Field;
                else if (ins.op >= 0xb6 && ins.op <= 0xb8)
                    want = Want::Method;
                else if (ins.op == 0xb9)
                    want = Want::InterfaceMethod;
                if (ins.op == 0x14) {
                    fail("64-bit constants are not supported");
                    ok = false;
                    break;
                }
                std::vector<Token> operand(tokens.begin() + 1, tokens.end());
                if (info.operand == ZBC_MULTIARRAY) {
                    int64_t n = 0;
                    if (operand.size() < 2 || !parse_int(operand.back().text, n) || n < 1 || n > 255) {
                        fail(head + " takes a class and a count of dimensions from 1 to 255");
                        ok = false;
                        break;
                    }
                    ins.b = n;
                    operand.pop_back();
                }
                Cursor oc{operand, 0};
                if (!parse_value(oc, want, dialect, true, ins.value, error)) {
                    fail(error);
                    ok = false;
                    break;
                }
                if (oc.at != operand.size()) {
                    fail("\"" + operand[oc.at].text + "\" is too much on the line");
                    ok = false;
                    break;
                }
                ins.has_value = true;
                c.at = tokens.size();
                break;
            }
            case ZBC_BRANCH:
            case ZBC_BRANCH4:
                if (c.done() || !is_identifier(c.peek()->text)) {
                    fail(head + " takes a label");
                    ok = false;
                    break;
                }
                ins.label = c.peek()->text;
                c.at++;
                break;
            case ZBC_IINC:
                ok = number_operand(0, 255, ins.a, "a local number") && number_operand(-128, 127, ins.b, "a step");
                break;
            case ZBC_ATYPE: {
                int code = 0;
                for (int k = 4; k <= 11; k++)
                    if (!c.done() && c.peek()->text == kArrayTypes[k])
                        code = k;
                if (!code) {
                    fail("newarray takes boolean, char, float, double, byte, short, int or long");
                    ok = false;
                    break;
                }
                ins.a = code;
                c.at++;
                break;
            }
            case ZBC_TABLE:
            case ZBC_LOOKUP: ins.open = true; break;
            case ZBC_WIDE:
                fail("wide is not supported: the game's machine does not widen");
                ok = false;
                break;
            }
            if (ins.op == 0xa8 || ins.op == 0xc9 || ins.op == 0xa9) {
                fail(head + " is not supported");
                ok = false;
            }
            if (!ok)
                continue;
            rest_empty();
            m.items.push_back(item);
            m.has_code = true;
            continue;
        }

        /* The top level. */
        c.at = 1;
        std::string error2;
        if (head == ".class") {
            if (out.has_class)
                fail("a second .class");
            out.has_class = true;
            out.class_line = number;
            parse_flags(c, FlagsOf::Class, out.access);
            if (!parse_value(c, Want::Class, dialect, false, out.this_class, error2))
                fail(error2);
            rest_empty();
        } else if (head == ".version") {
            if (tokens.size() != 3 || !parse_int(tokens[1].text, out.major) || !parse_int(tokens[2].text, out.minor) ||
                out.major < 0 || out.major > 0xFFFF || out.minor < 0 || out.minor > 0xFFFF)
                fail(".version MAJOR MINOR");
        } else if (head == ".super") {
            out.has_super = true;
            if (c.word("-")) {
                out.super_none = true;
                c.at++;
            } else if (!parse_value(c, Want::Class, dialect, false, out.super_class, error2)) {
                fail(error2);
            }
            rest_empty();
        } else if (head == ".implements") {
            Value v;
            if (!parse_value(c, Want::Class, dialect, false, v, error2))
                fail(error2);
            else
                out.interfaces.push_back({number, v});
            rest_empty();
        } else if (head == ".field") {
            PField f;
            f.line = number;
            parse_flags(c, FlagsOf::Field, f.access);
            if (!parse_value(c, Want::Name, dialect, false, f.desc, error2) ||
                !parse_value(c, Want::Name, dialect, false, f.name, error2)) {
                fail(error2);
                continue;
            }
            bool ok = true;
            while (!c.done() && ok) {
                if (c.word("=")) {
                    c.at++;
                    Value v;
                    if (!parse_value(c, Want::Constant, dialect, false, v, error2)) {
                        fail(error2);
                        ok = false;
                    }
                    f.attributes.push_back({true, v});
                } else if (c.word("synthetic")) {
                    c.at++;
                    f.attributes.push_back({false, Value()});
                } else {
                    fail("\"" + c.peek()->text + "\" is too much on the line");
                    ok = false;
                }
            }
            if (ok)
                out.fields.push_back(f);
        } else if (head == ".method") {
            PMethod m;
            m.line = number;
            parse_flags(c, FlagsOf::Method, m.access);
            const Token *t = c.peek();
            if (t && !t->quoted && t->text[0] != '#' && t->text.find('(') != std::string::npos && t->text != "raw") {
                size_t paren = t->text.find('(');
                m.name.tag = TAG_UTF8;
                m.name.s1 = stored_of(dialect, t->text.substr(0, paren));
                m.desc.tag = TAG_UTF8;
                m.desc.s1 = stored_of(dialect, t->text.substr(paren));
                c.at++;
            } else if (!parse_value(c, Want::Name, dialect, false, m.name, error2) ||
                       !parse_value(c, Want::Name, dialect, false, m.desc, error2)) {
                fail(error2);
            }
            rest_empty();
            out.methods.push_back(m);
            state = State::Method;
        } else if (head == ".source") {
            PAttribute a;
            a.source = true;
            a.line = number;
            if (!parse_value(c, Want::Name, dialect, false, a.value, error2))
                fail(error2);
            rest_empty();
            out.attributes.push_back(a);
        } else if (head == ".inner") {
            if (out.attributes.empty() || out.attributes.back().source)
                out.attributes.push_back(PAttribute());
            PAttribute &a = out.attributes.back();
            a.line = a.line ? a.line : number;
            if (c.word("none") && tokens.size() == 2)
                continue;
            PInner in;
            bool ok = true;
            auto optional = [&](Want want, Value &v, bool &has) {
                if (c.word("-")) {
                    c.at++;
                    has = false;
                    return true;
                }
                has = true;
                if (!parse_value(c, want, dialect, false, v, error2)) {
                    fail(error2);
                    return false;
                }
                return true;
            };
            ok = optional(Want::Class, in.inner, in.has_inner) && optional(Want::Class, in.outer, in.has_outer) &&
                 optional(Want::Name, in.name, in.has_name);
            if (!ok)
                continue;
            parse_flags(c, FlagsOf::Inner, in.flags);
            rest_empty();
            a.inners.push_back(in);
        } else if (head == ".pool") {
            if (out.has_pool)
                fail("a second .pool");
            out.has_pool = true;
            state = State::Pool;
        } else {
            fail("\"" + (head.empty() ? tokens[0].text : head) + "\" is no directive here");
        }
    }
    if (state == State::Method)
        errors.add(out.methods.back().line, "the method has no .end method");
    if (state == State::Pool)
        errors.add(number, "the pool has no .end pool");
    if (!out.has_class)
        errors.add(1, "the listing has no .class");
    return !errors.any();
}

/* The bytes of a ".stub" listing. False when the listing is no stub; error is set when it is a
 * malformed one. */
bool stub_from_text(const std::string &text, std::vector<uint8_t> &out, std::string &error) {
    std::vector<Token> tokens;
    size_t at = 0;
    int number = 0;
    bool stub = false;
    error.clear();
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        number++;
        std::string reason;
        if (!tokenize(line, tokens, reason) || tokens.empty())
            continue;
        if (tokens[0].text != ".stub")
            return stub ? (error = "line " + std::to_string(number) + ": a stub listing holds only .stub", true)
                        : false;
        stub = true;
        const std::string hex_text = tokens.size() == 2 ? tokens[1].text : std::string();
        out.clear();
        for (size_t i = 0; i + 1 < hex_text.size() + (hex_text.size() % 2); i += 2) {
            unsigned value = 0;
            if (std::sscanf(hex_text.c_str() + i, "%2x", &value) != 1)
                break;
            out.push_back(static_cast<uint8_t>(value));
        }
        if (hex_text.empty() || hex_text.size() % 2 || out.size() * 2 != hex_text.size() ||
            !is_stub(out.data(), out.size()))
            error = "line " + std::to_string(number) + ": .stub takes the bytes of a stub class in hex digits";
    }
    return stub;
}

/* ---- Assembling ---- */

struct Assembler {
    const ClassDialect &dialect;
    const ClassFinder &find;
    Errors &errors;
    PClass &p;
    Pool pool;
    ClassFile cls;
    std::string own_name;
    ClassMembers own;

    Assembler(const ClassDialect &d, const ClassFinder &f, Errors &e, PClass &pc)
        : dialect(d), find(f), errors(e), p(pc) {}

    std::string plain(const std::string &stored) const {
        bool raw = false;
        return utf8_text(dialect, stored, raw);
    }

    uint16_t resolve(int line, const Value &v, std::initializer_list<uint8_t> tags, const char *what) {
        uint16_t index = pool.resolve(v);
        if (index == 0) {
            if (v.tag == 0)
                errors.add(line, "#" + std::to_string(v.index) + " names no constant of the pool");
            else
                errors.add(line, "the constant pool is full");
            return 0;
        }
        uint8_t tag = pool.items[index].tag;
        if (tags.size() && std::find(tags.begin(), tags.end(), tag) == tags.end()) {
            errors.add(line, "#" + std::to_string(index) + " is no " + what);
            return 0;
        }
        return index;
    }
    uint16_t utf8(int line, const char *text) {
        Value v;
        v.tag = TAG_UTF8;
        v.s1 = stored_of(dialect, text);
        return resolve(line, v, {TAG_UTF8}, "text");
    }

    bool build_pool() {
        if (!p.has_pool)
            return true;
        for (const PPool &e : p.pool)
            pool.items.push_back(e.c);
        const size_t count = pool.items.size();
        auto is = [&](uint16_t index, uint8_t tag) {
            return index > 0 && index < count && pool.items[index].tag == tag;
        };
        for (size_t i = 1; i < count; i++) {
            const Constant &c = pool.items[i];
            bool ok = true;
            switch (c.tag) {
            case TAG_CLASS:
            case TAG_STRING: ok = is(c.a, TAG_UTF8); break;
            case TAG_FIELD:
            case TAG_METHOD:
            case TAG_INTERFACE_METHOD: ok = is(c.a, TAG_CLASS) && is(c.b, TAG_NAME_AND_TYPE); break;
            case TAG_NAME_AND_TYPE: ok = is(c.a, TAG_UTF8) && is(c.b, TAG_UTF8); break;
            default: break;
            }
            if (!ok)
                errors.add(p.pool[i - 1].line, "the constant refers to an entry of the wrong kind");
        }
        pool.index_all();
        return !errors.any();
    }

    const ClassMembers *class_by_name(const std::string &name) const {
        if (name == own_name)
            return &own;
        return find ? find(name) : nullptr;
    }

    void check_member(int line, const std::string &owner, const std::string &name, const std::string &desc,
                      bool field) {
        if (!find || owner.empty() || owner[0] == '[')
            return;
        std::string at = owner;
        for (int depth = 0; depth < 64 && !at.empty(); depth++) {
            const ClassMembers *m = class_by_name(at);
            if (!m) {
                errors.add(line, "no class the game loads with this script is named " + at);
                return;
            }
            if (field ? m->fields.count(name + " " + desc) : m->methods.count(name + desc))
                return;
            at = m->super;
        }
        errors.add(line, std::string(field ? "the field " : "the method ") + owner + "." + name + (field ? " " : "") +
                             desc + " is in no class of " + owner + " and its super classes");
    }

    bool code(PMethod &m, Attribute &out) {
        const OpTable &ops = op_table();
        const size_t error_count = errors.list.size();
        std::vector<PItem *> list;
        /* Constants first: the size of an ldc depends on its index. */
        for (PItem &item : m.items) {
            if (item.kind != PItem::Instr)
                continue;
            PInstr &ins = item.ins;
            list.push_back(&item);
            if (!ins.has_value)
                continue;
            const uint8_t op = ins.op;
            if (op == 0x12 || op == 0x13)
                ins.index =
                    resolve(item.line, ins.value, {TAG_INTEGER, TAG_FLOAT, TAG_STRING, TAG_CLASS}, "constant for ldc");
            else if (op >= 0xb2 && op <= 0xb5)
                ins.index = resolve(item.line, ins.value, {TAG_FIELD}, "field");
            else if (op >= 0xb6 && op <= 0xb8)
                ins.index = resolve(item.line, ins.value, {TAG_METHOD}, "method");
            else if (op == 0xb9)
                ins.index = resolve(item.line, ins.value, {TAG_INTERFACE_METHOD}, "interface method");
            else
                ins.index = resolve(item.line, ins.value, {TAG_CLASS}, "class");
            if (op == 0x12 && ins.index > 255)
                ins.op = 0x13;
        }
        if (list.empty()) {
            errors.add(m.line, "the method has code directives but no instruction");
            return false;
        }
        /* Layout. */
        std::map<std::string, uint32_t> labels;
        std::map<std::string, int> label_lines;
        std::vector<LineEntry> lines;
        std::vector<int> pending_lines;
        uint32_t pc = 0;
        for (PItem &item : m.items) {
            if (item.kind == PItem::Label) {
                if (labels.count(item.name))
                    errors.add(item.line, "the label " + item.name + " is defined twice");
                labels[item.name] = pc;
                label_lines[item.name] = item.line;
                continue;
            }
            if (item.kind == PItem::Line) {
                lines.push_back({static_cast<uint16_t>(pc), static_cast<uint16_t>(item.number)});
                pending_lines.push_back(item.line);
                continue;
            }
            pending_lines.clear();
            PInstr &ins = item.ins;
            ins.pc = pc;
            const OpInfo &info = ops.ops[ins.op];
            switch (info.operand) {
            case ZBC_NONE: ins.size = 1; break;
            case ZBC_LOCAL:
            case ZBC_BYTE:
            case ZBC_CONST1:
            case ZBC_ATYPE: ins.size = 2; break;
            case ZBC_SHORT:
            case ZBC_CONST2:
            case ZBC_BRANCH:
            case ZBC_IINC: ins.size = 3; break;
            case ZBC_MULTIARRAY: ins.size = 4; break;
            case ZBC_INTERFACE:
            case ZBC_BRANCH4: ins.size = 5; break;
            case ZBC_TABLE:
            case ZBC_LOOKUP: {
                uint32_t pad = (4 - (pc + 1) % 4) % 4;
                ins.size = 1 + pad +
                           (info.operand == ZBC_TABLE ? 12 + 4 * static_cast<uint32_t>(ins.cases.size())
                                                      : 8 + 8 * static_cast<uint32_t>(ins.cases.size()));
                break;
            }
            case ZBC_WIDE: ins.size = 1; break;
            }
            pc += ins.size;
        }
        const uint32_t length = pc;
        if (!pending_lines.empty())
            errors.add(pending_lines.front(), ".line must stand before an instruction");
        if (length >= 65536)
            errors.add(m.line, "the code of the method is longer than 65535 bytes");
        auto target_of = [&](int line, const std::string &label, uint32_t &target) {
            auto it = labels.find(label);
            if (it == labels.end()) {
                errors.add(line, "no label is named " + label);
                return false;
            }
            if (it->second >= length) {
                errors.add(line, "the label " + label + " stands after the last instruction");
                return false;
            }
            target = it->second;
            return true;
        };
        /* Encoding. */
        Writer w;
        for (PItem *item : list) {
            PInstr &ins = item->ins;
            const OpInfo &info = ops.ops[ins.op];
            w.u1(ins.op);
            switch (info.operand) {
            case ZBC_NONE: break;
            case ZBC_LOCAL:
            case ZBC_BYTE:
            case ZBC_ATYPE: w.u1(static_cast<uint32_t>(ins.a)); break;
            case ZBC_SHORT: w.u2(static_cast<uint32_t>(ins.a)); break;
            case ZBC_CONST1: w.u1(ins.index); break;
            case ZBC_CONST2: w.u2(ins.index); break;
            case ZBC_MULTIARRAY:
                w.u2(ins.index);
                w.u1(static_cast<uint32_t>(ins.b));
                break;
            case ZBC_INTERFACE: {
                w.u2(ins.index);
                int arguments = 0, result = 0;
                method_descriptor(plain(pool.value_of(ins.index).s3), arguments, result);
                w.u1(static_cast<uint32_t>(arguments + 1));
                w.u1(0);
                break;
            }
            case ZBC_IINC:
                w.u1(static_cast<uint32_t>(ins.a));
                w.u1(static_cast<uint32_t>(ins.b));
                break;
            case ZBC_BRANCH:
            case ZBC_BRANCH4: {
                uint32_t target = 0;
                target_of(item->line, ins.label, target);
                int64_t offset = static_cast<int64_t>(target) - ins.pc;
                if (info.operand == ZBC_BRANCH) {
                    if (offset < -32768 || offset > 32767)
                        errors.add(item->line, "the label " + ins.label + " is too far for " + info.name +
                                                   " (goto_w reaches further)");
                    w.u2(static_cast<uint32_t>(offset));
                } else {
                    w.u4(static_cast<uint32_t>(offset));
                }
                break;
            }
            case ZBC_TABLE:
            case ZBC_LOOKUP: {
                while (w.bytes.size() % 4)
                    w.u1(0);
                uint32_t target = 0;
                if (ins.default_label.empty())
                    errors.add(item->line, "the switch has no default: LABEL");
                else
                    target_of(item->line, ins.default_label, target);
                w.u4(static_cast<uint32_t>(static_cast<int64_t>(target) - ins.pc));
                if (info.operand == ZBC_TABLE) {
                    if (ins.cases.empty()) {
                        errors.add(item->line, "tableswitch needs at least one case");
                        w.u4(0);
                        w.u4(0);
                        break;
                    }
                    w.u4(static_cast<uint32_t>(ins.cases.front().first));
                    w.u4(static_cast<uint32_t>(ins.cases.back().first));
                } else {
                    w.u4(static_cast<uint32_t>(ins.cases.size()));
                }
                for (size_t k = 0; k < ins.cases.size(); k++) {
                    const int line = ins.case_lines[k];
                    if (k > 0) {
                        int64_t previous = ins.cases[k - 1].first, key = ins.cases[k].first;
                        if (info.operand == ZBC_TABLE && key != previous + 1)
                            errors.add(line, "the keys of a tableswitch follow each other by one");
                        if (info.operand == ZBC_LOOKUP && key <= previous)
                            errors.add(line, "the keys of a lookupswitch go up");
                    }
                    target = 0;
                    target_of(line, ins.cases[k].second, target);
                    if (info.operand == ZBC_LOOKUP)
                        w.u4(static_cast<uint32_t>(ins.cases[k].first));
                    w.u4(static_cast<uint32_t>(static_cast<int64_t>(target) - ins.pc));
                }
                break;
            }
            case ZBC_WIDE: break;
            }
        }
        if (errors.list.size() != error_count)
            return false;

        /* The stack along every path, and the references. */
        std::map<uint32_t, size_t> at_pc;
        for (size_t i = 0; i < list.size(); i++)
            at_pc[list[i]->ins.pc] = i;
        std::vector<int> depth(list.size(), -1);
        std::vector<size_t> work;
        int max_depth = 0;
        auto reach = [&](size_t from, size_t to, int d) {
            if (depth[to] < 0) {
                depth[to] = d;
                work.push_back(to);
            } else if (depth[to] != d) {
                errors.add(list[to]->line, "the stack holds " + std::to_string(depth[to]) +
                                               " slots here on one path and " + std::to_string(d) +
                                               " on the path from line " + std::to_string(list[from]->line));
            }
        };
        int locals = 0;
        {
            int arguments = 0, result = 0;
            method_descriptor(plain(pool.utf8(cls.methods.back().descriptor)), arguments, result);
            locals = arguments + ((m.access & ACC_STATIC) ? 0 : 1);
        }
        for (size_t i = 0; i < list.size(); i++) {
            const PInstr &ins = list[i]->ins;
            locals = std::max(locals, locals_used(ins.op, static_cast<int>(ins.a)));
            if (ins.op >= 0xb2 && ins.op <= 0xb9 && ins.index) {
                Value v = pool.value_of(ins.index);
                check_member(list[i]->line, plain(v.s1), plain(v.s2), plain(v.s3), ins.op <= 0xb5);
            }
        }
        depth[0] = 0;
        work.push_back(0);
        while (!work.empty() && errors.list.size() == error_count) {
            size_t i = work.back();
            work.pop_back();
            const PInstr &ins = list[i]->ins;
            const int line = list[i]->line;
            int pop = 0, push = 0;
            fixed_effect(ins.op, pop, push);
            if (pop < 0) {
                Value v = pool.value_of(ins.index);
                const std::string desc = plain(v.s3);
                int arguments = 0, result = 0, size = 0;
                if (ins.op <= 0xb5) {
                    if (!field_descriptor(desc, size)) {
                        errors.add(line, "\"" + desc + "\" is no field descriptor");
                        break;
                    }
                    pop = ins.op == 0xb2 ? 0 : ins.op == 0xb3 ? size : ins.op == 0xb4 ? 1 : 1 + size;
                    push = ins.op == 0xb2 || ins.op == 0xb4 ? size : 0;
                } else if (ins.op == 0xc5) {
                    pop = static_cast<int>(ins.b);
                    push = 1;
                } else {
                    if (!method_descriptor(desc, arguments, result)) {
                        errors.add(line, "\"" + desc + "\" is no method descriptor");
                        break;
                    }
                    pop = arguments + (ins.op == 0xb8 ? 0 : 1);
                    push = result;
                }
            }
            if (depth[i] < pop) {
                errors.add(line, std::string(ops.ops[ins.op].name) + " takes " + std::to_string(pop) +
                                     " stack slots, and the stack holds " + std::to_string(depth[i]));
                break;
            }
            const int after = depth[i] - pop + push;
            max_depth = std::max(max_depth, std::max(after, depth[i]));
            const OpInfo &info = ops.ops[ins.op];
            if (info.operand == ZBC_BRANCH || info.operand == ZBC_BRANCH4)
                reach(i, at_pc[labels[ins.label]], after);
            if (info.operand == ZBC_TABLE || info.operand == ZBC_LOOKUP) {
                reach(i, at_pc[labels[ins.default_label]], after);
                for (const auto &c : ins.cases)
                    reach(i, at_pc[labels[c.second]], after);
            }
            if (!ends_flow(ins.op)) {
                if (i + 1 >= list.size()) {
                    errors.add(line, "the code runs past its last instruction (a return or a goto must end it)");
                    break;
                }
                reach(i, i + 1, after);
            }
        }
        if (errors.list.size() != error_count)
            return false;

        Writer a;
        a.u2(static_cast<uint32_t>(std::max<int64_t>(m.limit_stack, max_depth)));
        a.u2(static_cast<uint32_t>(std::max<int64_t>(m.limit_locals, locals)));
        a.u4(length);
        a.put(w.bytes);
        a.u2(0);
        if (lines.empty() && !m.empty_lines) {
            a.u2(0);
        } else {
            a.u2(1);
            a.u2(utf8(m.line, "LineNumberTable"));
            a.u4(2 + 4 * static_cast<uint32_t>(lines.size()));
            a.u2(static_cast<uint32_t>(lines.size()));
            for (const LineEntry &e : lines) {
                a.u2(e.pc);
                a.u2(e.line);
            }
        }
        out.bytes = a.bytes;
        return true;
    }

    bool run(std::vector<uint8_t> &out) {
        if (!build_pool())
            return false;
        cls.major = static_cast<uint16_t>(p.major);
        cls.minor = static_cast<uint16_t>(p.minor);
        cls.access = p.access;
        own_name = plain(p.this_class.s1);
        if (p.this_class.tag == 0 && p.this_class.index > 0 &&
            static_cast<size_t>(p.this_class.index) < pool.items.size())
            own_name = plain(pool.value_of(static_cast<uint16_t>(p.this_class.index)).s1);
        cls.this_class = resolve(p.class_line, p.this_class, {TAG_CLASS}, "class");
        if (!p.has_super)
            errors.add(p.class_line, "the class has no .super (- for none)");
        cls.super_class = p.super_none ? 0 : resolve(p.class_line, p.super_class, {TAG_CLASS}, "class");
        own.super = p.super_none ? std::string() : plain(pool.value_of(cls.super_class).s1);
        for (auto &i : p.interfaces)
            cls.interfaces.push_back(resolve(i.first, i.second, {TAG_CLASS}, "class"));
        for (const PField &f : p.fields) {
            Member m;
            m.access = f.access;
            m.descriptor = resolve(f.line, f.desc, {TAG_UTF8}, "text");
            m.name = resolve(f.line, f.name, {TAG_UTF8}, "text");
            int size = 0;
            if (m.descriptor && !field_descriptor(plain(pool.utf8(m.descriptor)), size))
                errors.add(f.line, "\"" + plain(pool.utf8(m.descriptor)) + "\" is no field descriptor");
            for (const auto &a : f.attributes) {
                Attribute attr;
                if (a.first) {
                    attr.name = utf8(f.line, "ConstantValue");
                    uint16_t index = resolve(f.line, a.second, {TAG_INTEGER, TAG_FLOAT, TAG_STRING}, "constant value");
                    attr.bytes = {static_cast<uint8_t>(index >> 8), static_cast<uint8_t>(index)};
                } else {
                    attr.name = utf8(f.line, "Synthetic");
                }
                m.attributes.push_back(attr);
            }
            own.fields.insert(plain(pool.utf8(m.name)) + " " + plain(pool.utf8(m.descriptor)));
            cls.fields.push_back(m);
        }
        std::vector<Member> methods;
        for (PMethod &pm : p.methods) {
            Member m;
            m.access = pm.access;
            m.name = resolve(pm.line, pm.name, {TAG_UTF8}, "text");
            m.descriptor = resolve(pm.line, pm.desc, {TAG_UTF8}, "text");
            int arguments = 0, result = 0;
            if (m.descriptor && !method_descriptor(plain(pool.utf8(m.descriptor)), arguments, result))
                errors.add(pm.line, "\"" + plain(pool.utf8(m.descriptor)) + "\" is no method descriptor");
            const std::string key = plain(pool.utf8(m.name)) + plain(pool.utf8(m.descriptor));
            if (own.methods.count(key))
                errors.add(pm.line, "the class has the method " + key + " twice");
            own.methods.insert(key);
            methods.push_back(m);
        }
        if (errors.any())
            return false;
        for (size_t k = 0; k < p.methods.size(); k++) {
            PMethod &pm = p.methods[k];
            cls.methods.push_back(methods[k]);
            if (!pm.has_code)
                continue;
            Attribute attr;
            attr.name = utf8(pm.line, "Code");
            if (code(pm, attr))
                cls.methods.back().attributes.push_back(attr);
        }
        for (const PAttribute &a : p.attributes) {
            Attribute attr;
            if (a.source) {
                attr.name = utf8(a.line, "SourceFile");
                uint16_t index = resolve(a.line, a.value, {TAG_UTF8}, "text");
                attr.bytes = {static_cast<uint8_t>(index >> 8), static_cast<uint8_t>(index)};
            } else {
                attr.name = utf8(a.line, "InnerClasses");
                Writer w;
                w.u2(static_cast<uint32_t>(a.inners.size()));
                for (const PInner &in : a.inners) {
                    w.u2(in.has_inner ? resolve(a.line, in.inner, {TAG_CLASS}, "class") : 0);
                    w.u2(in.has_outer ? resolve(a.line, in.outer, {TAG_CLASS}, "class") : 0);
                    w.u2(in.has_name ? resolve(a.line, in.name, {TAG_UTF8}, "text") : 0);
                    w.u2(in.flags);
                }
                attr.bytes = w.bytes;
            }
            cls.attributes.push_back(attr);
        }
        if (errors.any())
            return false;
        cls.pool = pool.items;
        out = write_class(cls);
        return true;
    }
};

} // namespace

bool listing_tokens(const std::string &line, std::vector<ListingToken> &tokens, std::string &error) {
    return tokenize(line, tokens, error);
}

bool class_from_text(const std::string &text, const ClassDialect &dialect, const ClassFinder &find,
                     std::vector<uint8_t> &out, std::string &error) {
    if (stub_from_text(text, out, error))
        return error.empty();
    PClass parsed;
    Errors errors;
    if (!parse_listing(text, dialect, parsed, errors)) {
        error = errors.text();
        return false;
    }
    Assembler assembler(dialect, find, errors, parsed);
    if (!assembler.run(out)) {
        error = errors.text();
        return false;
    }
    return true;
}

} // namespace zgc
