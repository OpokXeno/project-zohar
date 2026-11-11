/* zscript: an offline reader of the Episode I script volumes in a converted pack.
 *
 *   zscript list   <main.zpk> [text]                 keys of the pack that contain the text
 *   zscript info   <main.zpk> <key>                  classes, methods and constant strings
 *   zscript disasm <main.zpk> <key> [class [method]] a listing of the bytecode
 *   zscript jumps  <main.zpk> [start volume]         jump calls per volume and the chain from
 *                                                    the opening script
 *   zscript strings <source> <key> [class]           the string literals of a volume, numbered
 *   zscript replace <source> <key> <class> <number> <text> <out.evt> [--expect <hash>]
 *                                                    a copy of the volume with one literal replaced
 *   zscript relayout <main.zpk>                      checks that every volume rewrites byte for byte
 *
 * <source> is a pack, or a volume file (then <key> only names it in messages). "strings" and
 * "replace" are the tools of a translation: see tests/data/x1_translation_sample/README.txt.
 *
 * A script volume (".evt") is an FL00 container of Java class files of version 45.3. The
 * container is little-endian, the class files are big-endian. The constant texts of the
 * volumes end with a NUL byte that their length counts, which the game's loader removes.
 *
 * This reader shares no code with the game's machine. The test of the machine compares the
 * digest that "info" prints with the same digest computed from the machine's class
 * database, so two independent readers have to agree on every volume the test loads. */
#include "zohar/zbc.h"
#include "zohar/zfs.h"

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {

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
    void skip(size_t count) {
        if (need(count))
            at += count;
    }
};

uint16_t le16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}
uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

/* FNV-1a over 32 bits, the digest that the machine's test computes too. */
struct Digest {
    uint32_t value = 2166136261u;
    void add(const void *bytes, size_t count) {
        const uint8_t *p = static_cast<const uint8_t *>(bytes);
        for (size_t i = 0; i < count; i++) {
            value ^= p[i];
            value *= 16777619u;
        }
    }
    void add(const std::string &text) { add(text.data(), text.size()); }
};

/* ---- The pack ---- */

struct Pack {
    ZpkPack *pack = nullptr;
    ~Pack() {
        if (pack)
            zpk_close(pack);
    }
    bool open(const char *path) {
        int error = 0;
        pack = zpk_open(path, &error);
        if (!pack)
            std::fprintf(stderr, "zscript: cannot open the pack %s (error %d)\n", path, error);
        return pack != nullptr;
    }
    std::vector<std::string> keys() const {
        std::vector<std::string> out;
        uint64_t count = zpk_entry_count(pack);
        for (uint64_t i = 0; i < count; i++) {
            ZpkEntryInfo info;
            if (zpk_entry_info(pack, i, &info) == 0 && info.key)
                out.emplace_back(info.key);
        }
        return out;
    }
    bool read(const std::string &key, std::vector<uint8_t> &out) const {
        int64_t index = zpk_find(pack, key.c_str(), 0);
        ZpkEntryInfo info;
        if (index < 0 || zpk_entry_info(pack, static_cast<uint64_t>(index), &info) != 0)
            return false;
        out.resize(static_cast<size_t>(info.size));
        return out.empty() || zpk_read(pack, static_cast<uint64_t>(index), 0, out.data(), out.size()) == 0;
    }
};

/* ---- The FL00 container ---- */

struct VolumeEntry {
    std::string group, name;
    uint32_t offset = 0, length = 0;
};

struct Volume {
    std::vector<uint8_t> data;
    std::vector<VolumeEntry> entries;
    uint32_t group_count = 0;
};

bool read_name(const std::vector<uint8_t> &data, uint32_t offset, uint32_t length, std::string &out) {
    if (offset > data.size() || length > data.size() - offset)
        return false;
    out.assign(reinterpret_cast<const char *>(data.data()) + offset, length);
    return true;
}

bool parse_volume(Volume &volume, std::string &error) {
    const std::vector<uint8_t> &d = volume.data;
    if (d.size() < 12 || std::memcmp(d.data(), "FL00", 4) != 0) {
        error = "not an FL00 volume";
        return false;
    }
    volume.group_count = le16(d.data() + 6);
    size_t at = 12;
    for (uint32_t g = 0; g < volume.group_count; g++) {
        if (at + 8 > d.size()) {
            error = "the group table passes the end of the volume";
            return false;
        }
        std::string group;
        uint32_t entry_count = le16(d.data() + at + 6);
        if (!read_name(d, le32(d.data() + at), le16(d.data() + at + 4), group)) {
            error = "a group name lies outside the volume";
            return false;
        }
        at += 8;
        for (uint32_t e = 0; e < entry_count; e++) {
            VolumeEntry entry;
            if (at + 16 > d.size()) {
                error = "the entry table passes the end of the volume";
                return false;
            }
            entry.group = group;
            entry.offset = le32(d.data() + at + 8);
            entry.length = le32(d.data() + at + 12);
            if (!read_name(d, le32(d.data() + at), le16(d.data() + at + 4), entry.name) || entry.offset > d.size() ||
                entry.length > d.size() - entry.offset) {
                error = "an entry lies outside the volume";
                return false;
            }
            volume.entries.push_back(entry);
            at += 16;
        }
    }
    return true;
}

/* ---- Class files ---- */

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

struct Constant {
    size_t offset = 0; /* of the tag byte, inside the class file */
    uint8_t tag = 0;
    uint16_t a = 0, b = 0; /* the indices of the entry */
    uint32_t value = 0;    /* Integer and Float bits */
    std::string text;      /* Utf8, as the game's loader takes it */
};

struct Member {
    uint16_t access = 0;
    std::string name, descriptor;
    bool has_code = false;
    uint16_t max_stack = 0, max_locals = 0;
    size_t code_at = 0; /* inside the class file */
    uint32_t code_length = 0;
    std::optional<uint16_t> constant_value;
};

struct ClassFile {
    const uint8_t *bytes = nullptr;
    size_t size = 0;
    std::vector<Constant> constants;
    uint16_t access = 0, this_index = 0, super_index = 0;
    std::vector<uint16_t> interfaces;
    std::vector<Member> fields, methods;
    size_t pool_end = 0; /* the offset of the access flags, right after the constant pool */

    bool stub() const { return constants.empty(); }
    const std::string &utf8(uint16_t index) const {
        static const std::string none;
        return index < constants.size() && constants[index].tag == TAG_UTF8 ? constants[index].text : none;
    }
    std::string class_name(uint16_t index) const {
        if (index == 0 || index >= constants.size() || constants[index].tag != TAG_CLASS)
            return std::string();
        return utf8(constants[index].a);
    }
    std::string name() const { return class_name(this_index); }
    std::string super() const { return class_name(super_index); }
    /* Class, member name and descriptor of a field or method reference. */
    bool member_ref(uint16_t index, std::string &owner, std::string &member, std::string &descriptor) const {
        if (index >= constants.size())
            return false;
        const Constant &c = constants[index];
        if (c.tag != TAG_FIELD && c.tag != TAG_METHOD && c.tag != TAG_INTERFACE_METHOD)
            return false;
        owner = class_name(c.a);
        if (c.b >= constants.size() || constants[c.b].tag != TAG_NAME_AND_TYPE)
            return false;
        member = utf8(constants[c.b].a);
        descriptor = utf8(constants[c.b].b);
        return true;
    }
};

void read_attributes(Reader &r, ClassFile &cls, Member *member) {
    uint16_t count = r.u2();
    for (uint16_t i = 0; i < count && !r.failed; i++) {
        const std::string &name = cls.utf8(r.u2());
        uint32_t length = r.u4();
        size_t end = r.at + length;
        if (member && name == "Code") {
            member->has_code = true;
            member->max_stack = r.u2();
            member->max_locals = r.u2();
            member->code_length = r.u4();
            member->code_at = r.at;
        } else if (member && name == "ConstantValue") {
            member->constant_value = r.u2();
        }
        if (end < r.at || end > r.size)
            r.failed = true;
        else
            r.at = end;
    }
}

bool parse_class(const uint8_t *bytes, size_t size, ClassFile &cls, std::string &error) {
    Reader r{bytes, size, 0, false};
    cls.bytes = bytes;
    cls.size = size;
    if (r.u4() != 0xCAFEBABEu) {
        error = "no class file magic";
        return false;
    }
    r.u2();
    r.u2();
    uint16_t count = r.u2();
    cls.constants.resize(count);
    for (uint16_t i = 1; i < count && !r.failed; i++) {
        Constant &c = cls.constants[i];
        c.offset = r.at;
        c.tag = r.u1();
        switch (c.tag) {
        case TAG_UTF8: {
            uint16_t length = r.u2();
            if (!r.need(length))
                break;
            const char *text = reinterpret_cast<const char *>(bytes) + r.at;
            if (length == 0) {
                /* The game's loader measures an empty constant as a C string, so it takes the
                 * bytes of the next constant up to the first zero. */
                size_t n = 0;
                while (r.at + n < size && text[n] != 0)
                    n++;
                c.text.assign(text, n);
            } else {
                c.text.assign(text, static_cast<size_t>(length) - 1);
            }
            r.skip(length);
            break;
        }
        case TAG_INTEGER:
        case TAG_FLOAT: c.value = r.u4(); break;
        case TAG_LONG:
        case TAG_DOUBLE:
            r.u4();
            r.u4();
            i++;
            break;
        case TAG_CLASS:
        case TAG_STRING: c.a = r.u2(); break;
        case TAG_FIELD:
        case TAG_METHOD:
        case TAG_INTERFACE_METHOD:
        case TAG_NAME_AND_TYPE:
            c.a = r.u2();
            c.b = r.u2();
            break;
        default: error = "unknown constant tag " + std::to_string(c.tag); return false;
        }
    }
    cls.pool_end = r.at;
    cls.access = r.u2();
    cls.this_index = r.u2();
    cls.super_index = r.u2();
    uint16_t interface_count = r.u2();
    for (uint16_t i = 0; i < interface_count && !r.failed; i++)
        cls.interfaces.push_back(r.u2());
    for (int pass = 0; pass < 2; pass++) {
        std::vector<Member> &members = pass == 0 ? cls.fields : cls.methods;
        uint16_t member_count = r.u2();
        for (uint16_t i = 0; i < member_count && !r.failed; i++) {
            Member m;
            m.access = r.u2();
            m.name = cls.utf8(r.u2());
            m.descriptor = cls.utf8(r.u2());
            read_attributes(r, cls, &m);
            members.push_back(m);
        }
    }
    read_attributes(r, cls, nullptr);
    if (r.failed) {
        error = "the class file is cut short";
        return false;
    }
    return true;
}

struct LoadedVolume {
    std::string key;
    Volume volume;
    std::vector<ClassFile> classes; /* one per entry, in entry order */
};

bool parse_loaded_volume(LoadedVolume &out);

bool load_volume(const Pack &pack, const std::string &key, LoadedVolume &out) {
    out.key = key;
    if (!pack.read(key, out.volume.data)) {
        std::fprintf(stderr, "zscript: %s is not in the pack\n", key.c_str());
        return false;
    }
    return parse_loaded_volume(out);
}

/* Parses the volume and the classes of out.volume.data. */
bool parse_loaded_volume(LoadedVolume &out) {
    std::string error;
    const std::string &key = out.key;
    if (!parse_volume(out.volume, error)) {
        std::fprintf(stderr, "zscript: %s: %s\n", key.c_str(), error.c_str());
        return false;
    }
    out.classes.resize(out.volume.entries.size());
    for (size_t i = 0; i < out.volume.entries.size(); i++) {
        const VolumeEntry &entry = out.volume.entries[i];
        if (!parse_class(out.volume.data.data() + entry.offset, entry.length, out.classes[i], error)) {
            std::fprintf(stderr, "zscript: %s: %s/%s: %s\n", key.c_str(), entry.group.c_str(), entry.name.c_str(),
                         error.c_str());
            return false;
        }
    }
    return true;
}

/* ---- Text helpers ---- */

/* A constant text for a listing: quotes, escapes, and bytes above ASCII as they are (EUC-JP). */
std::string quoted(const std::string &text, size_t limit = 96) {
    std::string out = "\"";
    for (size_t i = 0; i < text.size(); i++) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (i >= limit) {
            out += "...";
            break;
        }
        if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else if (c == '\t')
            out += "\\t";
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

float float_of(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

/* The name the machine builds to find the C function of a native method. */
std::string native_symbol(const std::string &owner, const std::string &name, const std::string &descriptor) {
    std::string out = "Java_";
    for (char c : owner)
        out += c == '/' ? '_' : c;
    out += '_';
    out += name;
    out += "__";
    for (size_t i = 1; i < descriptor.size() && descriptor[i] != ')'; i++) {
        char c = descriptor[i];
        out += c == '[' ? 'a' : (c == '/' || c == ';') ? '_' : c;
    }
    return out;
}

/* Number of argument slots of a method descriptor. */
int argument_slots(const std::string &descriptor) {
    int slots = 0;
    for (size_t i = 1; i < descriptor.size() && descriptor[i] != ')'; i++) {
        char c = descriptor[i];
        if (c == 'J' || c == 'D')
            slots += 2;
        else
            slots += 1;
        while (i < descriptor.size() && descriptor[i] == '[')
            i++;
        if (i < descriptor.size() && descriptor[i] == 'L')
            while (i < descriptor.size() && descriptor[i] != ';')
                i++;
    }
    return slots;
}

/* ---- The instruction table ---- */

/* The decoding is the base library's, which the debug panels use too. */
using Decoded = ZbcInstruction;

Decoded decode(const uint8_t *code, uint32_t code_length, uint32_t pc) {
    Decoded d;
    zbc_decode(code, code_length, pc, &d);
    return d;
}

std::string constant_text(const ClassFile &cls, uint16_t index) {
    char buffer[64];
    if (index >= cls.constants.size())
        return "#" + std::to_string(index) + " (outside the pool)";
    const Constant &c = cls.constants[index];
    switch (c.tag) {
    case TAG_INTEGER: std::snprintf(buffer, sizeof(buffer), "int %d", static_cast<int32_t>(c.value)); return buffer;
    case TAG_FLOAT:
        std::snprintf(buffer, sizeof(buffer), "float %g", static_cast<double>(float_of(c.value)));
        return buffer;
    case TAG_STRING: return quoted(cls.utf8(c.a));
    case TAG_CLASS: return cls.utf8(c.a);
    case TAG_FIELD:
    case TAG_METHOD:
    case TAG_INTERFACE_METHOD: {
        std::string owner, member, descriptor;
        if (cls.member_ref(index, owner, member, descriptor))
            return owner + "." + member + (c.tag == TAG_FIELD ? " " : "") + descriptor;
        break;
    }
    default: break;
    }
    return "#" + std::to_string(index);
}

/* ---- The set of volumes that a class name may come from, for naming natives ---- */

struct Library {
    /* class name -> method name + descriptor -> access flags */
    std::map<std::string, std::map<std::string, uint16_t>> methods;
    std::map<std::string, std::string> supers;

    void add(const LoadedVolume &v) {
        for (const ClassFile &cls : v.classes) {
            if (cls.stub())
                continue;
            std::string name = cls.name();
            if (methods.count(name))
                continue; /* the first volume wins, as in the machine's class search */
            supers[name] = cls.super();
            auto &table = methods[name];
            for (const Member &m : cls.methods)
                table[m.name + m.descriptor] = m.access;
        }
    }
    /* The class that declares the method, searching the super classes as the machine does. */
    bool resolve(std::string owner, const std::string &member, const std::string &descriptor, std::string &declarer,
                 uint16_t &access) const {
        for (int depth = 0; depth < 64 && !owner.empty(); depth++) {
            auto it = methods.find(owner);
            if (it == methods.end())
                return false;
            auto found = it->second.find(member + descriptor);
            if (found != it->second.end()) {
                declarer = owner;
                access = found->second;
                return true;
            }
            auto up = supers.find(owner);
            owner = up == supers.end() ? std::string() : up->second;
        }
        return false;
    }
};

const uint16_t ACC_STATIC = 0x0008, ACC_NATIVE = 0x0100;

/* ---- info ---- */

std::string access_text(uint16_t access) {
    std::string out;
    if (access & 0x0001)
        out += "public ";
    if (access & 0x0002)
        out += "private ";
    if (access & 0x0004)
        out += "protected ";
    if (access & ACC_STATIC)
        out += "static ";
    if (access & 0x0010)
        out += "final ";
    if (access & ACC_NATIVE)
        out += "native ";
    if (access & 0x0400)
        out += "abstract ";
    return out;
}

/* The digest lines of one class. The machine's test builds the same text from its records:
 *   C <name> <super or -> <static fields> <instance fields> <methods>
 *   M <name> <descriptor> <access, 4 hex digits> <code length> <max stack> <max locals> <code digest, 8 hex digits>
 *   S <constant index> <text>                 one per String constant, in index order */
void class_digest(const ClassFile &cls, Digest &classes, Digest &strings) {
    char line[256];
    int statics = 0;
    for (const Member &f : cls.fields)
        statics += (f.access & ACC_STATIC) ? 1 : 0;
    std::string super = cls.super();
    classes.add("C " + cls.name() + " " + (super.empty() ? "-" : super));
    std::snprintf(line, sizeof(line), " %d %d %d\n", statics, static_cast<int>(cls.fields.size()) - statics,
                  static_cast<int>(cls.methods.size()));
    classes.add(line);
    for (const Member &m : cls.methods) {
        Digest code;
        if (m.has_code)
            code.add(cls.bytes + m.code_at, m.code_length & 0xffff);
        classes.add("M " + m.name + " " + m.descriptor);
        std::snprintf(line, sizeof(line), " %04x %u %u %u %08x\n", m.access, m.code_length & 0xffff, m.max_stack,
                      m.max_locals, m.has_code ? code.value : 0u);
        classes.add(line);
    }
    for (size_t i = 1; i < cls.constants.size(); i++) {
        if (cls.constants[i].tag != TAG_STRING)
            continue;
        std::snprintf(line, sizeof(line), "S %u ", static_cast<unsigned>(i));
        strings.add(line);
        strings.add(cls.utf8(cls.constants[i].a));
        strings.add("\n");
    }
}

int command_info(const Pack &pack, const std::string &key) {
    LoadedVolume v;
    if (!load_volume(pack, key, v))
        return 1;
    Digest classes, strings;
    size_t real = 0, stubs = 0, methods = 0, natives = 0, fields = 0, string_count = 0, code_bytes = 0;
    std::printf("volume %s: %zu bytes, %u groups, %zu entries\n", key.c_str(), v.volume.data.size(),
                v.volume.group_count, v.volume.entries.size());
    for (size_t i = 0; i < v.classes.size(); i++) {
        const ClassFile &cls = v.classes[i];
        const VolumeEntry &entry = v.volume.entries[i];
        if (cls.stub()) {
            stubs++;
            std::printf("  stub   %s/%s\n", entry.group.c_str(), entry.name.c_str());
            continue;
        }
        size_t class_strings = 0, class_natives = 0, class_code = 0;
        for (const Constant &c : cls.constants)
            class_strings += c.tag == TAG_STRING ? 1 : 0;
        for (const Member &m : cls.methods) {
            class_natives += (m.access & ACC_NATIVE) ? 1 : 0;
            class_code += m.code_length;
        }
        real++;
        methods += cls.methods.size();
        natives += class_natives;
        fields += cls.fields.size();
        string_count += class_strings;
        code_bytes += class_code;
        class_digest(cls, classes, strings);
        std::printf("  class  %-40s extends %-24s fields %3zu methods %3zu (native %2zu) constants %4zu strings %4zu "
                    "code %6zu\n",
                    cls.name().c_str(), cls.super().empty() ? "-" : cls.super().c_str(), cls.fields.size(),
                    cls.methods.size(), class_natives, cls.constants.size(), class_strings, class_code);
    }
    std::printf("totals: classes %zu, stubs %zu, fields %zu, methods %zu, natives %zu, strings %zu, code bytes %zu\n",
                real, stubs, fields, methods, natives, string_count, code_bytes);
    std::printf("digest: classes %08x strings %08x\n", classes.value, strings.value);
    return 0;
}

/* ---- disasm ---- */

void disasm_method(const ClassFile &cls, const Member &m, const Library &library) {
    std::printf("  %s%s%s", access_text(m.access).c_str(), m.name.c_str(), m.descriptor.c_str());
    if (!m.has_code) {
        if (m.access & ACC_NATIVE)
            std::printf("    ; %s", native_symbol(cls.name(), m.name, m.descriptor).c_str());
        std::printf("\n");
        return;
    }
    std::printf("    ; stack %u, locals %u, %u bytes\n", m.max_stack, m.max_locals, m.code_length);
    const uint8_t *code = cls.bytes + m.code_at;
    uint32_t length = m.code_length;
    for (uint32_t pc = 0; pc < length;) {
        Decoded d = decode(code, length, pc);
        std::printf("    %5u  ", pc);
        if (!d.known) {
            std::printf("?? 0x%02x              ; no such instruction, the machine skips one byte\n", d.opcode);
            pc += 1;
            continue;
        }
        std::printf("%-16s", d.name);
        struct Context {
            const ClassFile *cls;
        } context = {&cls};
        auto constant = [](void *user, uint16_t index, char *text, size_t size) {
            std::snprintf(text, size, "%s", constant_text(*static_cast<Context *>(user)->cls, index).c_str());
        };
        size_t need = zbc_operand_text(&d, code, length, true, constant, &context, nullptr, 0);
        std::vector<char> operands(need + 1);
        zbc_operand_text(&d, code, length, true, constant, &context, operands.data(), operands.size());
        std::printf("%s", operands.data());
        if ((d.operand == ZBC_CONST2 || d.operand == ZBC_INTERFACE) && d.opcode >= 0xb6 && d.opcode <= 0xb9) {
            std::string owner, member, descriptor, declarer;
            uint16_t access = 0;
            if (cls.member_ref(static_cast<uint16_t>(d.value), owner, member, descriptor)) {
                if (!library.resolve(owner, member, descriptor, declarer, access))
                    std::printf("    ; not found in the loaded volumes");
                else if (access & ACC_NATIVE)
                    std::printf("    ; native %s", native_symbol(declarer, member, descriptor).c_str());
                else if (declarer != owner)
                    std::printf("    ; in %s", declarer.c_str());
            }
        }
        if (!d.implemented)
            std::printf("    ; not implemented, the machine skips one byte");
        std::printf("\n");
        /* The machine steps over an instruction it does not implement by one byte. The
         * listing follows the instruction's real length, which is what the compiler wrote. */
        pc += d.length ? d.length : 1;
    }
}

bool load_libraries(const Pack &pack, const std::string &key, std::vector<LoadedVolume> &storage, Library &library) {
    /* The machine searches the two library volumes before the scene volume. */
    static const char *const library_keys[] = {"data\\system.evt", "data\\base.evt"};
    storage.reserve(3);
    for (const char *library_key : library_keys) {
        if (key == library_key)
            continue;
        storage.emplace_back();
        if (!load_volume(pack, library_key, storage.back()))
            return false;
        library.add(storage.back());
    }
    return true;
}

int command_disasm(const Pack &pack, const std::string &key, const char *class_filter, const char *method_filter) {
    std::vector<LoadedVolume> libraries;
    Library library;
    LoadedVolume v;
    if (!load_volume(pack, key, v) || !load_libraries(pack, key, libraries, library))
        return 1;
    library.add(v);
    int shown = 0;
    for (const ClassFile &cls : v.classes) {
        if (cls.stub() || (class_filter && cls.name() != class_filter))
            continue;
        std::printf("class %s extends %s\n", cls.name().c_str(), cls.super().empty() ? "-" : cls.super().c_str());
        if (!method_filter) {
            for (const Member &f : cls.fields) {
                std::printf("  %s%s %s", access_text(f.access).c_str(), f.descriptor.c_str(), f.name.c_str());
                if (f.constant_value)
                    std::printf(" = %s", constant_text(cls, *f.constant_value).c_str());
                std::printf("\n");
            }
        }
        for (const Member &m : cls.methods) {
            if (method_filter && m.name != method_filter)
                continue;
            disasm_method(cls, m, library);
            shown++;
        }
        std::printf("\n");
    }
    if (shown == 0) {
        std::fprintf(stderr, "zscript: nothing matches in %s\n", key.c_str());
        return 1;
    }
    return 0;
}

/* ---- jumps ---- */

/* The natives that leave the running script: a jump to a field place, a jump to an event
 * scene, the return to the saved event, a map change, and the development loader of a
 * script by name. The battle native is listed too, because the chain to follow ends at the
 * first battle. */
struct JumpNative {
    const char *owner, *name, *descriptor, *label;
};
const JumpNative jump_natives[] = {
    {"xeno/util/Runtime", "jumpCF", "(II)V", "jumpCF"},
    {"xeno/util/Runtime", "jumpEvent", "(I)V", "jumpEvent"},
    {"xeno/util/Runtime", "evsExit", "()V", "evsExit"},
    {"xeno/util/Runtime", "setLocation", "(III)V", "setLocation"},
    {"xeno/util/Runtime", "setMap", "(II)V", "setMap"},
    {"xeno/util/Runtime", "execBattle", "(II)V", "execBattle"},
    {"xeno/Stage", "play", "(Ljava/lang/String;)V", "Stage.play"},
};

struct Argument {
    bool known = false;
    bool is_text = false;
    int32_t value = 0;
    std::string text;
};

struct JumpCall {
    std::string class_name, method;
    uint32_t pc = 0;
    const JumpNative *native = nullptr;
    std::vector<Argument> arguments;
};

/* The constant that an instruction pushes, when it pushes exactly one constant. */
bool pushed_constant(const ClassFile &cls, const Decoded &d, Argument &out) {
    out = Argument();
    if (d.opcode >= 0x02 && d.opcode <= 0x08) {
        out.known = true;
        out.value = static_cast<int32_t>(d.opcode) - 3;
        return true;
    }
    if (d.opcode == 0x10 || d.opcode == 0x11) {
        out.known = true;
        /* The machine does not extend the sign of a sipush operand. */
        out.value = d.opcode == 0x11 ? (d.value & 0xffff) : d.value;
        return true;
    }
    if (d.opcode == 0x12 || d.opcode == 0x13) {
        uint16_t index = static_cast<uint16_t>(d.value);
        if (index >= cls.constants.size())
            return false;
        const Constant &c = cls.constants[index];
        if (c.tag == TAG_INTEGER) {
            out.known = true;
            out.value = static_cast<int32_t>(c.value);
            return true;
        }
        if (c.tag == TAG_STRING) {
            out.known = true;
            out.is_text = true;
            out.text = cls.utf8(c.a);
            return true;
        }
    }
    return false;
}

/* An instruction that pushes one value and pops none, whatever the value is. */
bool pushes_one(const Decoded &d) {
    uint8_t op = d.opcode;
    return (op >= 0x01 && op <= 0x08) || (op >= 0x0b && op <= 0x0d) || op == 0x10 || op == 0x11 || op == 0x12 ||
           op == 0x13 || op == 0x15 || op == 0x17 || op == 0x19 || (op >= 0x1a && op <= 0x1d) ||
           (op >= 0x22 && op <= 0x25) || (op >= 0x2a && op <= 0x2d) || op == 0xb2;
}

void find_jumps(const LoadedVolume &v, const Library &library, std::vector<JumpCall> &out) {
    for (const ClassFile &cls : v.classes) {
        if (cls.stub())
            continue;
        for (const Member &m : cls.methods) {
            if (!m.has_code)
                continue;
            const uint8_t *code = cls.bytes + m.code_at;
            std::vector<Decoded> list;
            for (uint32_t pc = 0; pc < m.code_length;) {
                Decoded d = decode(code, m.code_length, pc);
                list.push_back(d);
                pc += d.known && d.length ? d.length : 1;
            }
            for (size_t i = 0; i < list.size(); i++) {
                const Decoded &d = list[i];
                if (d.opcode < 0xb6 || d.opcode > 0xb8)
                    continue;
                std::string owner, member, descriptor, declarer;
                uint16_t access = 0;
                if (!cls.member_ref(static_cast<uint16_t>(d.value), owner, member, descriptor) ||
                    !library.resolve(owner, member, descriptor, declarer, access))
                    continue;
                for (const JumpNative &native : jump_natives) {
                    if (declarer != native.owner || member != native.name || descriptor != native.descriptor)
                        continue;
                    JumpCall call;
                    call.class_name = cls.name();
                    call.method = m.name + m.descriptor;
                    call.pc = d.pc;
                    call.native = &native;
                    /* The arguments are the values on top of the stack. They are known when the
                     * instructions right before the call each push one constant. */
                    int count = argument_slots(descriptor);
                    call.arguments.resize(static_cast<size_t>(count));
                    bool exact = true;
                    for (int a = count - 1; a >= 0; a--) {
                        size_t back = static_cast<size_t>(count - a);
                        if (!exact || back > i)
                            break;
                        const Decoded &push = list[i - back];
                        if (!pushes_one(push)) {
                            exact = false;
                            break;
                        }
                        pushed_constant(cls, push, call.arguments[static_cast<size_t>(a)]);
                    }
                    out.push_back(call);
                }
            }
        }
    }
}

std::string argument_text(const Argument &a) {
    if (!a.known)
        return "?";
    if (a.is_text)
        return quoted(a.text);
    return std::to_string(a.value);
}

/* A scene resource script: the commands that matter for following the chain. */
struct SceneScript {
    std::string script; /* the volume it starts */
    std::string map;
    std::vector<std::string> movies;
    bool event_battle = false;
};

bool read_scene_script(const Pack &pack, const std::string &key, SceneScript &out) {
    std::vector<uint8_t> data;
    if (!pack.read(key, data))
        return false;
    std::string text(data.begin(), data.end());
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        std::vector<std::string> words;
        size_t p = 0;
        while (p < line.size()) {
            while (p < line.size() && (line[p] == ' ' || line[p] == '\t' || line[p] == '\r'))
                p++;
            size_t start = p;
            while (p < line.size() && line[p] != ' ' && line[p] != '\t' && line[p] != '\r')
                p++;
            if (p > start)
                words.push_back(line.substr(start, p - start));
        }
        if (words.empty() || words[0][0] == ';')
            continue;
        if (words[0] == "#end")
            break;
        size_t command = 0;
        if (std::all_of(words[0].begin(), words[0].end(), [](char c) { return c >= '0' && c <= '9'; }))
            command = 1;
        if (command >= words.size())
            continue;
        const std::string &name = words[command];
        std::string argument = command + 1 < words.size() ? words[command + 1] : std::string();
        if (name == "script")
            out.script = argument;
        else if (name == "loadmap")
            out.map = argument;
        else if (name == "mpeg2" || name == "mpeg2_btl" || name == "mpeg2_nofade")
            out.movies.push_back(argument);
        else if (name == "event_btl")
            out.event_battle = true;
    }
    return true;
}

/* The key of the resource script of an event id: "cf" for a field place, "ev" for an event
 * scene, and the last four decimal digits. */
std::string scene_script_key(bool event, int32_t id) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "data\\scene\\%s%04d.txt", event ? "ev" : "cf", (id & ~0xF0000) % 10000);
    return buffer;
}

std::string volume_short_name(const std::string &key) {
    size_t slash = key.find_last_of('\\');
    size_t dot = key.find_last_of('.');
    size_t start = slash == std::string::npos ? 0 : slash + 1;
    return key.substr(start, dot == std::string::npos || dot < start ? std::string::npos : dot - start);
}

struct Destination {
    std::string label;  /* how the jump reads */
    std::string script; /* the resource script key, empty when unknown */
    std::string volume; /* the volume the resource script starts, empty when unknown */
};

Destination destination_of(const Pack &pack, const JumpCall &call, std::map<std::string, SceneScript> &scenes) {
    Destination out;
    std::string name = call.native->label;
    bool event = name == "jumpEvent";
    out.label = name + "(";
    for (size_t i = 0; i < call.arguments.size(); i++)
        out.label += (i ? ", " : "") + argument_text(call.arguments[i]);
    out.label += ")";
    if (name == "Stage.play") {
        if (!call.arguments.empty() && call.arguments[0].known)
            out.volume = call.arguments[0].text;
        return out;
    }
    if ((name != "jumpCF" && name != "jumpEvent" && name != "setLocation") || call.arguments.empty() ||
        !call.arguments[0].known)
        return out;
    out.script = scene_script_key(event, call.arguments[0].value);
    auto it = scenes.find(out.script);
    if (it == scenes.end()) {
        SceneScript scene;
        if (!read_scene_script(pack, out.script, scene))
            scene.script.clear();
        it = scenes.emplace(out.script, scene).first;
    }
    out.volume = it->second.script;
    return out;
}

int command_jumps(const Pack &pack, const char *start_volume) {
    std::vector<LoadedVolume> libraries;
    Library base_library;
    if (!load_libraries(pack, "", libraries, base_library))
        return 1;
    std::vector<std::string> keys;
    for (const std::string &key : pack.keys())
        if (key.size() > 4 && key.compare(key.size() - 4, 4, ".evt") == 0 && key != "data\\system.evt" &&
            key != "data\\base.evt")
            keys.push_back(key);
    std::sort(keys.begin(), keys.end());

    std::map<std::string, SceneScript> scenes;
    /* volume name -> its destinations, in code order */
    std::map<std::string, std::vector<Destination>> graph;
    std::map<std::string, std::string> main_class;
    size_t total = 0;
    for (const std::string &key : keys) {
        LoadedVolume v;
        if (!load_volume(pack, key, v))
            return 1;
        Library library = base_library;
        library.add(v);
        std::vector<JumpCall> calls;
        find_jumps(v, library, calls);
        std::string name = volume_short_name(key);
        for (const ClassFile &cls : v.classes)
            if (!cls.stub() && (cls.super() == "xeno/Scene" || cls.super() == "xeno/Stage") && !main_class.count(name))
                main_class[name] = cls.name() + " extends " + cls.super();
        graph[name];
        if (calls.empty())
            continue;
        std::printf("%s (%s)\n", key.c_str(), main_class.count(name) ? main_class[name].c_str() : "no main class");
        for (const JumpCall &call : calls) {
            Destination d = destination_of(pack, call, scenes);
            std::printf("  %-28s in %s.%s at %u", d.label.c_str(), call.class_name.c_str(), call.method.c_str(),
                        call.pc);
            if (!d.script.empty())
                std::printf("  -> %s -> %s", d.script.c_str() + std::strlen("data\\scene\\"),
                            d.volume.empty() ? "(no such resource script)" : d.volume.c_str());
            std::printf("\n");
            graph[name].push_back(d);
            total++;
        }
    }
    std::printf("\n%zu volumes, %zu jump calls\n", keys.size(), total);

    /* The chain. A new game starts with event id 0x100003E8, whose resource script is
     * ev1000.txt. From there each volume's jumps with constant arguments are followed, an
     * event scene first, breadth first, and every volume is visited once. */
    std::string start = start_volume ? start_volume : std::string();
    std::printf("\nchain from the opening:\n");
    if (start.empty()) {
        SceneScript opening;
        if (!read_scene_script(pack, scene_script_key(true, 1000), opening)) {
            std::fprintf(stderr, "zscript: the opening resource script ev1000.txt is not in the pack\n");
            return 1;
        }
        std::printf("  new game -> event 0x100003E8 -> ev1000.txt:");
        for (const std::string &movie : opening.movies)
            std::printf(" movie %s,", movie.c_str());
        std::printf(" script %s\n", opening.script.c_str());
        start = opening.script;
    }
    std::set<std::string> visited;
    std::vector<std::pair<std::string, int>> queue{{start, 0}};
    visited.insert(start);
    for (size_t head = 0; head < queue.size() && head < 40; head++) {
        std::string name = queue[head].first;
        int depth = queue[head].second;
        auto it = graph.find(name);
        std::printf("  %*s%s (%s)\n", depth * 2, "", name.c_str(),
                    main_class.count(name) ? main_class[name].c_str() : "not a volume of the pack");
        if (it == graph.end())
            continue;
        std::set<std::string> printed;
        for (const Destination &d : it->second) {
            std::string line = d.label;
            if (!d.script.empty()) {
                line += std::string(" -> ") + (d.script.c_str() + std::strlen("data\\scene\\"));
                const SceneScript &scene = scenes[d.script];
                for (const std::string &movie : scene.movies)
                    line += ", movie " + movie;
                if (!scene.map.empty())
                    line += ", map " + scene.map;
                if (scene.event_battle)
                    line += ", event battle";
                line += " -> " + (d.volume.empty() ? std::string("?") : d.volume);
            }
            if (!printed.insert(line).second)
                continue;
            std::printf("  %*s  %s\n", depth * 2, "", line.c_str());
            if (!d.volume.empty() && visited.insert(d.volume).second)
                queue.push_back({d.volume, depth + 1});
        }
    }
    return 0;
}

int command_list(const Pack &pack, const char *text) {
    for (const std::string &key : pack.keys())
        if (!text || key.find(text) != std::string::npos)
            std::printf("%s\n", key.c_str());
    return 0;
}

int command_cat(const Pack &pack, const char *key) {
    std::vector<uint8_t> bytes;
    if (!pack.read(key, bytes)) {
        std::fprintf(stderr, "zscript: no entry %s\n", key);
        return 1;
    }
    return std::fwrite(bytes.data(), 1, bytes.size(), stdout) == bytes.size() ? 0 : 1;
}

/* ---- Strings of a volume, for translations ---- */

/* FNV-1a over 32 bits of a literal's bytes: the guard of "replace --expect", so that a recipe
 * made for one version of the data does not replace a literal it was not meant for. */
uint32_t literal_hash(const std::string &text) {
    Digest d;
    d.add(text);
    return d.value;
}

/* A literal written as the text tables write theirs: printable ASCII as it is, every other
 * byte as an octal escape of three digits, which no following digit can extend. */
std::string escaped(const std::string &text) {
    std::string out;
    for (unsigned char c : text) {
        if (c == '\n')
            out += "\\n";
        else if (c == '\t')
            out += "\\t";
        else if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20 || c >= 0x7f) {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "\\%03o", c);
            out += buffer;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

/* The reverse of escaped, and the C escapes of the text tables (\n \t \r \\ \" \' \? \xhh \ooo).
 * Surrounding double quotes are taken off. False for a malformed escape. */
bool unescaped(const std::string &in, std::string &out) {
    std::string text = in;
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        text = text.substr(1, text.size() - 2);
    out.clear();
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c != '\\') {
            out += c;
            continue;
        }
        if (++i >= text.size())
            return false;
        c = text[i];
        switch (c) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case '\\':
        case '"':
        case '\'':
        case '?': out += c; break;
        case 'x': {
            int value = 0, digits = 0;
            while (i + 1 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) && digits < 2) {
                char d = text[++i];
                value = value * 16 + (d <= '9' ? d - '0' : (d | 0x20) - 'a' + 10);
                digits++;
            }
            if (!digits)
                return false;
            out += static_cast<char>(value);
            break;
        }
        default:
            if (c >= '0' && c <= '7') {
                int value = c - '0';
                for (int k = 0; k < 2 && i + 1 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '7'; k++)
                    value = value * 8 + (text[++i] - '0');
                out += static_cast<char>(value & 0xFF);
                break;
            }
            return false;
        }
    }
    return true;
}

/* A volume from a pack, or from a file when source is not a pack. */
bool load_source(const char *source, const std::string &key, LoadedVolume &out) {
    int error = 0;
    ZpkPack *pack = zpk_open(source, &error);
    if (pack) {
        Pack holder;
        holder.pack = pack;
        return load_volume(holder, key, out);
    }
    std::FILE *f = std::fopen(source, "rb");
    if (!f) {
        std::fprintf(stderr, "zscript: %s is neither a pack nor a file\n", source);
        return false;
    }
    out.key = key;
    out.volume.data.clear();
    uint8_t buffer[65536];
    size_t n;
    while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0)
        out.volume.data.insert(out.volume.data.end(), buffer, buffer + n);
    std::fclose(f);
    return parse_loaded_volume(out);
}

int command_strings(const char *source, const std::string &key, const char *class_filter) {
    LoadedVolume v;
    if (!load_source(source, key, v))
        return 1;
    std::printf("# string literals of %s: class, number, hash of the bytes, text\n", key.c_str());
    for (const ClassFile &cls : v.classes) {
        if (cls.stub() || (class_filter && cls.name() != class_filter))
            continue;
        for (size_t i = 1; i < cls.constants.size(); i++) {
            if (cls.constants[i].tag != TAG_STRING)
                continue;
            const std::string &text = cls.utf8(cls.constants[i].a);
            std::printf("%s %zu %08x \"%s\"\n", cls.name().c_str(), i, literal_hash(text), escaped(text).c_str());
        }
    }
    return 0;
}

void put_le32(std::vector<uint8_t> &d, size_t at, uint32_t value) {
    for (int k = 0; k < 4; k++)
        d[at + static_cast<size_t>(k)] = static_cast<uint8_t>(value >> (8 * k));
}
size_t align4(size_t value) {
    return (value + 3) & ~static_cast<size_t>(3);
}

/* Writes the volume again with new entry data, in the layout the volumes have: the record
 * table, the data of the entries in record order each on a 4-byte boundary, the name table on
 * a 4-byte boundary, and the total size in the header. False with a reason when the volume
 * does not have that layout. */
bool relayout(const Volume &volume, const std::vector<std::vector<uint8_t>> &data, std::vector<uint8_t> &out,
              std::string &error) {
    const std::vector<uint8_t> &d = volume.data;
    size_t table_end = 12 + 8 * static_cast<size_t>(volume.group_count) + 16 * volume.entries.size();
    size_t at = table_end, names = SIZE_MAX;
    for (const VolumeEntry &entry : volume.entries) {
        if (entry.offset != (entry.length ? align4(at) : entry.offset)) {
            error = "the data of the entries is not in record order";
            return false;
        }
        at = entry.offset + entry.length;
    }
    /* The names: every name offset of the record table, the smallest is the table's start. */
    size_t record = 12;
    for (uint32_t g = 0; g < volume.group_count; g++) {
        names = std::min<size_t>(names, le32(d.data() + record));
        uint32_t count = le16(d.data() + record + 6);
        record += 8;
        for (uint32_t e = 0; e < count; e++, record += 16)
            names = std::min<size_t>(names, le32(d.data() + record));
    }
    if (names == SIZE_MAX || names != align4(at) || names > d.size()) {
        error = "the name table does not follow the data";
        return false;
    }
    out.assign(d.begin(), d.begin() + static_cast<std::ptrdiff_t>(table_end));
    std::vector<size_t> offsets;
    for (size_t i = 0; i < volume.entries.size(); i++) {
        if (!data[i].empty())
            out.resize(align4(out.size()), 0);
        offsets.push_back(out.size());
        out.insert(out.end(), data[i].begin(), data[i].end());
    }
    out.resize(align4(out.size()), 0);
    const int64_t shift = static_cast<int64_t>(out.size()) - static_cast<int64_t>(names);
    out.insert(out.end(), d.begin() + static_cast<std::ptrdiff_t>(names), d.end());
    record = 12;
    size_t index = 0;
    for (uint32_t g = 0; g < volume.group_count; g++) {
        put_le32(out, record, static_cast<uint32_t>(le32(d.data() + record) + shift));
        uint32_t count = le16(d.data() + record + 6);
        record += 8;
        for (uint32_t e = 0; e < count; e++, record += 16, index++) {
            put_le32(out, record, static_cast<uint32_t>(le32(d.data() + record) + shift));
            put_le32(out, record + 8, static_cast<uint32_t>(offsets[index]));
            put_le32(out, record + 12, static_cast<uint32_t>(data[index].size()));
        }
    }
    put_le32(out, 8, static_cast<uint32_t>(out.size()));
    return true;
}

std::vector<std::vector<uint8_t>> entry_data(const Volume &volume) {
    std::vector<std::vector<uint8_t>> data;
    for (const VolumeEntry &entry : volume.entries)
        data.emplace_back(volume.data.begin() + entry.offset, volume.data.begin() + entry.offset + entry.length);
    return data;
}

/* The scene volumes had class images of this size on the console. The port loads a volume of
 * any size, but a translation that stays below it also fits the original's memory plan. */
const size_t kOriginalClassImage = 0x2D000;

int command_replace(const char *source, const std::string &key, const std::string &class_name, const char *number,
                    const char *text_argument, const char *out_path, const char *expect) {
    LoadedVolume v;
    if (!load_source(source, key, v))
        return 1;
    std::string text;
    if (!unescaped(text_argument, text)) {
        std::fprintf(stderr, "zscript: the new text has a malformed escape\n");
        return 1;
    }
    if (text.empty() || text.find('\0') != std::string::npos || text.size() + 1 > 0xFFFF) {
        /* The game takes a literal of length 1 (only the NUL) for a null string, and a zero byte
         * would end the text early. */
        std::fprintf(stderr, "zscript: the new text must have 1 to 65534 bytes and no zero byte\n");
        return 1;
    }
    char *end = nullptr;
    unsigned long index = std::strtoul(number, &end, 10);
    size_t which = SIZE_MAX;
    for (size_t i = 0; i < v.classes.size(); i++)
        if (!v.classes[i].stub() && v.classes[i].name() == class_name)
            which = i;
    if (which == SIZE_MAX) {
        std::fprintf(stderr, "zscript: %s has no class %s\n", key.c_str(), class_name.c_str());
        return 1;
    }
    const ClassFile &cls = v.classes[which];
    if (!end || *end || index == 0 || index >= cls.constants.size() || cls.constants[index].tag != TAG_STRING) {
        std::fprintf(stderr, "zscript: constant %s of %s is not a string literal (see zscript strings)\n", number,
                     class_name.c_str());
        return 1;
    }
    const std::string &old_text = cls.utf8(cls.constants[index].a);
    if (expect) {
        unsigned long wanted = std::strtoul(expect, nullptr, 16);
        if (literal_hash(old_text) != wanted) {
            std::fprintf(stderr, "zscript: literal %lu of %s has the hash %08x, not %s: another version of the data?\n",
                         index, class_name.c_str(), literal_hash(old_text), expect);
            return 1;
        }
    }
    if (cls.constants.size() >= 0xFFFF) {
        std::fprintf(stderr, "zscript: the constant pool of %s is full\n", class_name.c_str());
        return 1;
    }
    /* The literal gets a text constant of its own at the end of the pool, and its string
     * constant points there. The old text stays where it is, since a name or another literal may
     * share it. Nothing in a class file refers to a byte position of the pool, so the rest of
     * the class only moves. */
    const uint8_t *bytes = cls.bytes;
    std::vector<uint8_t> changed(bytes, bytes + cls.size);
    const uint16_t new_index = static_cast<uint16_t>(cls.constants.size());
    changed[8] = static_cast<uint8_t>((new_index + 1) >> 8);
    changed[9] = static_cast<uint8_t>(new_index + 1);
    size_t pointer = cls.constants[index].offset + 1;
    changed[pointer] = static_cast<uint8_t>(new_index >> 8);
    changed[pointer + 1] = static_cast<uint8_t>(new_index);
    std::vector<uint8_t> constant = {TAG_UTF8, static_cast<uint8_t>((text.size() + 1) >> 8),
                                     static_cast<uint8_t>(text.size() + 1)};
    constant.insert(constant.end(), text.begin(), text.end());
    constant.push_back(0);
    changed.insert(changed.begin() + static_cast<std::ptrdiff_t>(cls.pool_end), constant.begin(), constant.end());

    std::vector<std::vector<uint8_t>> data = entry_data(v.volume);
    data[which] = changed;
    std::vector<uint8_t> out;
    std::string error;
    if (!relayout(v.volume, data, out, error)) {
        std::fprintf(stderr, "zscript: %s cannot be rewritten: %s\n", key.c_str(), error.c_str());
        return 1;
    }
    /* Read the copy back: the literal must have the new text and nothing else may differ. */
    LoadedVolume check;
    check.key = out_path;
    check.volume.data = out;
    if (!parse_loaded_volume(check) || check.classes.size() != v.classes.size() ||
        check.classes[which].utf8(check.classes[which].constants[index].a) != text) {
        std::fprintf(stderr, "zscript: the rewritten volume does not read back\n");
        return 1;
    }
    std::FILE *f = std::fopen(out_path, "wb");
    if (!f || std::fwrite(out.data(), 1, out.size(), f) != out.size()) {
        std::fprintf(stderr, "zscript: cannot write %s\n", out_path);
        if (f)
            std::fclose(f);
        return 1;
    }
    std::fclose(f);
    std::printf("%s: literal %lu of %s replaced, %zu bytes (was %zu)\n", out_path, index, class_name.c_str(),
                out.size(), v.volume.data.size());
    if (out.size() > kOriginalClassImage)
        std::printf("note: the volume is larger than the original's class image of %zu bytes\n", kOriginalClassImage);
    return 0;
}

int command_relayout(const Pack &pack) {
    int checked = 0, failed = 0;
    for (const std::string &key : pack.keys()) {
        if (key.size() < 4 || key.compare(key.size() - 4, 4, ".evt") != 0)
            continue;
        LoadedVolume v;
        std::vector<uint8_t> out;
        std::string error;
        if (!load_volume(pack, key, v) || !relayout(v.volume, entry_data(v.volume), out, error) ||
            out != v.volume.data) {
            std::fprintf(stderr, "zscript: %s does not rewrite byte for byte %s\n", key.c_str(), error.c_str());
            failed++;
        }
        checked++;
    }
    std::printf("relayout: %d volumes, %d differ\n", checked, failed);
    return failed ? 1 : 0;
}

int usage() {
    std::fprintf(stderr, "usage: zscript list   <main.zpk> [text]\n"
                         "       zscript cat    <main.zpk> <key>   (the entry's bytes to standard output)\n"
                         "       zscript info   <main.zpk> <key>\n"
                         "       zscript disasm <main.zpk> <key> [class [method]]\n"
                         "       zscript jumps  <main.zpk> [start volume]\n"
                         "       zscript strings <source> <key> [class]\n"
                         "       zscript replace <source> <key> <class> <number> <text> <out.evt> [--expect <hash>]\n"
                         "       zscript relayout <main.zpk>\n"
                         "<source> is a pack or a volume file. <text> takes the escapes of the text tables\n"
                         "(\\n, \\ooo, \\xhh). See tests/data/x1_translation_sample/README.txt.\n"
                         "A key is a game path with backslashes, such as data\\system.evt.\n");
    return 2;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3)
        return usage();
    std::string command = argv[1];
    if (command == "strings" && argc > 3)
        return command_strings(argv[2], argv[3], argc > 4 ? argv[4] : nullptr);
    if (command == "replace" && (argc == 8 || (argc == 10 && !std::strcmp(argv[8], "--expect"))))
        return command_replace(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argc == 10 ? argv[9] : nullptr);
    Pack pack;
    if (!pack.open(argv[2]))
        return 1;
    if (command == "list")
        return command_list(pack, argc > 3 ? argv[3] : nullptr);
    if (command == "info" && argc > 3)
        return command_info(pack, argv[3]);
    if (command == "disasm" && argc > 3)
        return command_disasm(pack, argv[3], argc > 4 ? argv[4] : nullptr, argc > 5 ? argv[5] : nullptr);
    if (command == "cat" && argc > 3)
        return command_cat(pack, argv[3]);
    if (command == "jumps")
        return command_jumps(pack, argc > 3 ? argv[3] : nullptr);
    if (command == "relayout")
        return command_relayout(pack);
    return usage();
}
