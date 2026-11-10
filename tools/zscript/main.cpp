/* zscript: an offline reader of the Episode I script volumes in a converted pack.
 *
 *   zscript list   <main.zpk> [text]                 keys of the pack that contain the text
 *   zscript info   <main.zpk> <key>                  classes, methods and constant strings
 *   zscript disasm <main.zpk> <key> [class [method]] a listing of the bytecode
 *   zscript jumps  <main.zpk> [start volume]         jump calls per volume and the chain from
 *                                                    the opening script
 *
 * A script volume (".evt") is an FL00 container of Java class files of version 45.3. The
 * container is little-endian, the class files are big-endian. The constant texts of the
 * volumes end with a NUL byte that their length counts, which the game's loader removes.
 *
 * This reader shares no code with the game's machine. The test of the machine compares the
 * digest that "info" prints with the same digest computed from the machine's class
 * database, so two independent readers have to agree on every volume the test loads. */
#include "zohar/zfs.h"

#include <algorithm>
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

bool load_volume(const Pack &pack, const std::string &key, LoadedVolume &out) {
    std::string error;
    out.key = key;
    if (!pack.read(key, out.volume.data)) {
        std::fprintf(stderr, "zscript: %s is not in the pack\n", key.c_str());
        return false;
    }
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

enum Operand {
    NONE,
    LOCAL,      /* u1 local index */
    BYTE,       /* s1 value */
    SHORT,      /* s2 value */
    CONST1,     /* u1 constant index */
    CONST2,     /* u2 constant index */
    BRANCH,     /* s2 offset */
    BRANCH4,    /* s4 offset */
    IINC,       /* u1 local, s1 step */
    ATYPE,      /* u1 primitive type */
    TABLE,      /* tableswitch */
    LOOKUP,     /* lookupswitch */
    INTERFACE,  /* u2 constant index, count, zero */
    MULTIARRAY, /* u2 constant index, dimensions */
    WIDE
};

struct Instruction {
    const char *name;
    Operand operand;
    bool implemented; /* the game's interpreter has a case for it */
};

const Instruction *instruction(uint8_t opcode) {
    static Instruction table[256];
    static bool ready = false;
    if (!ready) {
        struct Row {
            int opcode;
            const char *name;
            Operand operand;
            bool implemented;
        };
        static const Row rows[] = {
            {0x00, "nop", NONE, true},
            {0x01, "aconst_null", NONE, true},
            {0x02, "iconst_m1", NONE, true},
            {0x03, "iconst_0", NONE, true},
            {0x04, "iconst_1", NONE, true},
            {0x05, "iconst_2", NONE, true},
            {0x06, "iconst_3", NONE, true},
            {0x07, "iconst_4", NONE, true},
            {0x08, "iconst_5", NONE, true},
            {0x09, "lconst_0", NONE, false},
            {0x0a, "lconst_1", NONE, false},
            {0x0b, "fconst_0", NONE, true},
            {0x0c, "fconst_1", NONE, true},
            {0x0d, "fconst_2", NONE, true},
            {0x0e, "dconst_0", NONE, false},
            {0x0f, "dconst_1", NONE, false},
            {0x10, "bipush", BYTE, true},
            {0x11, "sipush", SHORT, true},
            {0x12, "ldc", CONST1, true},
            {0x13, "ldc_w", CONST2, true},
            {0x14, "ldc2_w", CONST2, false},
            {0x15, "iload", LOCAL, true},
            {0x16, "lload", LOCAL, false},
            {0x17, "fload", LOCAL, true},
            {0x18, "dload", LOCAL, false},
            {0x19, "aload", LOCAL, true},
            {0x1a, "iload_0", NONE, true},
            {0x1b, "iload_1", NONE, true},
            {0x1c, "iload_2", NONE, true},
            {0x1d, "iload_3", NONE, true},
            {0x1e, "lload_0", NONE, false},
            {0x1f, "lload_1", NONE, false},
            {0x20, "lload_2", NONE, false},
            {0x21, "lload_3", NONE, false},
            {0x22, "fload_0", NONE, true},
            {0x23, "fload_1", NONE, true},
            {0x24, "fload_2", NONE, true},
            {0x25, "fload_3", NONE, true},
            {0x26, "dload_0", NONE, false},
            {0x27, "dload_1", NONE, false},
            {0x28, "dload_2", NONE, false},
            {0x29, "dload_3", NONE, false},
            {0x2a, "aload_0", NONE, true},
            {0x2b, "aload_1", NONE, true},
            {0x2c, "aload_2", NONE, true},
            {0x2d, "aload_3", NONE, true},
            {0x2e, "iaload", NONE, true},
            {0x2f, "laload", NONE, false},
            {0x30, "faload", NONE, true},
            {0x31, "daload", NONE, false},
            {0x32, "aaload", NONE, true},
            {0x33, "baload", NONE, true},
            {0x34, "caload", NONE, true},
            {0x35, "saload", NONE, true},
            {0x36, "istore", LOCAL, true},
            {0x37, "lstore", LOCAL, false},
            {0x38, "fstore", LOCAL, true},
            {0x39, "dstore", LOCAL, false},
            {0x3a, "astore", LOCAL, true},
            {0x3b, "istore_0", NONE, true},
            {0x3c, "istore_1", NONE, true},
            {0x3d, "istore_2", NONE, true},
            {0x3e, "istore_3", NONE, true},
            {0x3f, "lstore_0", NONE, false},
            {0x40, "lstore_1", NONE, false},
            {0x41, "lstore_2", NONE, false},
            {0x42, "lstore_3", NONE, false},
            {0x43, "fstore_0", NONE, true},
            {0x44, "fstore_1", NONE, true},
            {0x45, "fstore_2", NONE, true},
            {0x46, "fstore_3", NONE, true},
            {0x47, "dstore_0", NONE, false},
            {0x48, "dstore_1", NONE, false},
            {0x49, "dstore_2", NONE, false},
            {0x4a, "dstore_3", NONE, false},
            {0x4b, "astore_0", NONE, true},
            {0x4c, "astore_1", NONE, true},
            {0x4d, "astore_2", NONE, true},
            {0x4e, "astore_3", NONE, true},
            {0x4f, "iastore", NONE, true},
            {0x50, "lastore", NONE, false},
            {0x51, "fastore", NONE, true},
            {0x52, "dastore", NONE, false},
            {0x53, "aastore", NONE, true},
            {0x54, "bastore", NONE, true},
            {0x55, "castore", NONE, true},
            {0x56, "sastore", NONE, true},
            {0x57, "pop", NONE, true},
            {0x58, "pop2", NONE, true},
            {0x59, "dup", NONE, true},
            {0x5a, "dup_x1", NONE, true},
            {0x5b, "dup_x2", NONE, true},
            {0x5c, "dup2", NONE, true},
            {0x5d, "dup2_x1", NONE, true},
            {0x5e, "dup2_x2", NONE, true},
            {0x5f, "swap", NONE, true},
            {0x60, "iadd", NONE, true},
            {0x61, "ladd", NONE, false},
            {0x62, "fadd", NONE, true},
            {0x63, "dadd", NONE, false},
            {0x64, "isub", NONE, true},
            {0x65, "lsub", NONE, false},
            {0x66, "fsub", NONE, true},
            {0x67, "dsub", NONE, false},
            {0x68, "imul", NONE, true},
            {0x69, "lmul", NONE, false},
            {0x6a, "fmul", NONE, true},
            {0x6b, "dmul", NONE, false},
            {0x6c, "idiv", NONE, true},
            {0x6d, "ldiv", NONE, false},
            {0x6e, "fdiv", NONE, true},
            {0x6f, "ddiv", NONE, false},
            {0x70, "irem", NONE, true},
            {0x71, "lrem", NONE, false},
            {0x72, "frem", NONE, true},
            {0x73, "drem", NONE, false},
            {0x74, "ineg", NONE, true},
            {0x75, "lneg", NONE, false},
            {0x76, "fneg", NONE, true},
            {0x77, "dneg", NONE, false},
            {0x78, "ishl", NONE, true},
            {0x79, "lshl", NONE, false},
            {0x7a, "ishr", NONE, true},
            {0x7b, "lshr", NONE, false},
            {0x7c, "iushr", NONE, true},
            {0x7d, "lushr", NONE, false},
            {0x7e, "iand", NONE, true},
            {0x7f, "land", NONE, false},
            {0x80, "ior", NONE, true},
            {0x81, "lor", NONE, false},
            {0x82, "ixor", NONE, true},
            {0x83, "lxor", NONE, false},
            {0x84, "iinc", IINC, true},
            {0x85, "i2l", NONE, false},
            {0x86, "i2f", NONE, true},
            {0x87, "i2d", NONE, false},
            {0x88, "l2i", NONE, false},
            {0x89, "l2f", NONE, false},
            {0x8a, "l2d", NONE, false},
            {0x8b, "f2i", NONE, true},
            {0x8c, "f2l", NONE, false},
            {0x8d, "f2d", NONE, false},
            {0x8e, "d2i", NONE, false},
            {0x8f, "d2l", NONE, false},
            {0x90, "d2f", NONE, false},
            {0x91, "i2b", NONE, false},
            {0x92, "i2c", NONE, true},
            {0x93, "i2s", NONE, true},
            {0x94, "lcmp", NONE, false},
            {0x95, "fcmpl", NONE, true},
            {0x96, "fcmpg", NONE, true},
            {0x97, "dcmpl", NONE, false},
            {0x98, "dcmpg", NONE, false},
            {0x99, "ifeq", BRANCH, true},
            {0x9a, "ifne", BRANCH, true},
            {0x9b, "iflt", BRANCH, true},
            {0x9c, "ifge", BRANCH, true},
            {0x9d, "ifgt", BRANCH, true},
            {0x9e, "ifle", BRANCH, true},
            {0x9f, "if_icmpeq", BRANCH, true},
            {0xa0, "if_icmpne", BRANCH, true},
            {0xa1, "if_icmplt", BRANCH, true},
            {0xa2, "if_icmpge", BRANCH, true},
            {0xa3, "if_icmpgt", BRANCH, true},
            {0xa4, "if_icmple", BRANCH, true},
            {0xa5, "if_acmpeq", BRANCH, true},
            {0xa6, "if_acmpne", BRANCH, true},
            {0xa7, "goto", BRANCH, true},
            {0xa8, "jsr", BRANCH, true},
            {0xa9, "ret", LOCAL, true},
            {0xaa, "tableswitch", TABLE, true},
            {0xab, "lookupswitch", LOOKUP, true},
            {0xac, "ireturn", NONE, true},
            {0xad, "lreturn", NONE, false},
            {0xae, "freturn", NONE, true},
            {0xaf, "dreturn", NONE, false},
            {0xb0, "areturn", NONE, true},
            {0xb1, "return", NONE, true},
            {0xb2, "getstatic", CONST2, true},
            {0xb3, "putstatic", CONST2, true},
            {0xb4, "getfield", CONST2, true},
            {0xb5, "putfield", CONST2, true},
            {0xb6, "invokevirtual", CONST2, true},
            {0xb7, "invokespecial", CONST2, true},
            {0xb8, "invokestatic", CONST2, true},
            {0xb9, "invokeinterface", INTERFACE, true},
            {0xbb, "new", CONST2, true},
            {0xbc, "newarray", ATYPE, true},
            {0xbd, "anewarray", CONST2, true},
            {0xbe, "arraylength", NONE, true},
            {0xbf, "athrow", NONE, false},
            {0xc0, "checkcast", CONST2, true},
            {0xc1, "instanceof", CONST2, true},
            {0xc2, "monitorenter", NONE, false},
            {0xc3, "monitorexit", NONE, false},
            {0xc4, "wide", WIDE, true},
            {0xc5, "multianewarray", MULTIARRAY, false},
            {0xc6, "ifnull", BRANCH, true},
            {0xc7, "ifnonnull", BRANCH, true},
            {0xc8, "goto_w", BRANCH4, true},
            {0xc9, "jsr_w", BRANCH4, true},
        };
        for (const Row &row : rows)
            table[row.opcode] = Instruction{row.name, row.operand, row.implemented};
        ready = true;
    }
    return table[opcode].name ? &table[opcode] : nullptr;
}

/* One decoded instruction of a method. */
struct Decoded {
    uint32_t pc = 0;
    uint8_t opcode = 0;
    uint32_t length = 1;
    int32_t value = 0;  /* local index, immediate, constant index or branch target */
    int32_t second = 0; /* iinc step */
    bool known = false;
};

uint32_t be32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
           p[3];
}

/* Decodes the instruction at pc. An instruction that passes the end of the code is cut. */
Decoded decode(const uint8_t *code, uint32_t code_length, uint32_t pc) {
    Decoded d;
    d.pc = pc;
    d.opcode = code[pc];
    const Instruction *in = instruction(d.opcode);
    auto left = [&](uint32_t count) { return pc + count <= code_length; };
    if (!in)
        return d;
    d.known = true;
    switch (in->operand) {
    case NONE: break;
    case LOCAL:
    case CONST1:
    case ATYPE:
        d.length = 2;
        if (left(2))
            d.value = code[pc + 1];
        break;
    case BYTE:
        d.length = 2;
        if (left(2))
            d.value = static_cast<int8_t>(code[pc + 1]);
        break;
    case SHORT:
        d.length = 3;
        if (left(3))
            d.value = static_cast<int16_t>(code[pc + 1] << 8 | code[pc + 2]);
        break;
    case CONST2:
        d.length = 3;
        if (left(3))
            d.value = code[pc + 1] << 8 | code[pc + 2];
        break;
    case BRANCH:
        d.length = 3;
        if (left(3))
            d.value = static_cast<int32_t>(pc) + static_cast<int16_t>(code[pc + 1] << 8 | code[pc + 2]);
        break;
    case BRANCH4:
        d.length = 5;
        if (left(5))
            d.value = static_cast<int32_t>(pc + be32(code + pc + 1));
        break;
    case IINC:
        d.length = 3;
        if (left(3)) {
            d.value = code[pc + 1];
            d.second = static_cast<int8_t>(code[pc + 2]);
        }
        break;
    case INTERFACE:
        d.length = 5;
        if (left(5))
            d.value = code[pc + 1] << 8 | code[pc + 2];
        break;
    case MULTIARRAY:
        d.length = 4;
        if (left(4)) {
            d.value = code[pc + 1] << 8 | code[pc + 2];
            d.second = code[pc + 3];
        }
        break;
    case WIDE: d.length = left(2) && code[pc + 1] == 0x84 ? 6 : 4; break;
    case TABLE: {
        uint32_t base = (pc + 4) & ~3u;
        d.length = base - pc + 12;
        if (base + 12 <= code_length) {
            int32_t low = static_cast<int32_t>(be32(code + base + 4));
            int32_t high = static_cast<int32_t>(be32(code + base + 8));
            if (high >= low && static_cast<uint64_t>(high) - static_cast<uint64_t>(low) < 65536)
                d.length += static_cast<uint32_t>(high - low + 1) * 4;
        }
        break;
    }
    case LOOKUP: {
        uint32_t base = (pc + 4) & ~3u;
        d.length = base - pc + 8;
        if (base + 8 <= code_length) {
            uint32_t pairs = be32(code + base + 4);
            if (pairs < 65536)
                d.length += pairs * 8;
        }
        break;
    }
    }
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
        const Instruction *in = instruction(d.opcode);
        std::printf("    %5u  ", pc);
        if (!in) {
            std::printf("?? 0x%02x              ; no such instruction, the machine skips one byte\n", d.opcode);
            pc += 1;
            continue;
        }
        std::printf("%-16s", in->name);
        switch (in->operand) {
        case NONE: break;
        case LOCAL: std::printf("%d", d.value); break;
        case BYTE:
        case SHORT: std::printf("%d", d.value); break;
        case CONST1:
        case CONST2:
        case INTERFACE:
        case MULTIARRAY: {
            uint16_t index = static_cast<uint16_t>(d.value);
            std::printf("#%u %s", index, constant_text(cls, index).c_str());
            if (d.opcode >= 0xb6 && d.opcode <= 0xb9) {
                std::string owner, member, descriptor, declarer;
                uint16_t access = 0;
                if (cls.member_ref(index, owner, member, descriptor)) {
                    if (!library.resolve(owner, member, descriptor, declarer, access))
                        std::printf("    ; not found in the loaded volumes");
                    else if (access & ACC_NATIVE)
                        std::printf("    ; native %s", native_symbol(declarer, member, descriptor).c_str());
                    else if (declarer != owner)
                        std::printf("    ; in %s", declarer.c_str());
                }
            }
            break;
        }
        case BRANCH:
        case BRANCH4: std::printf("%d", d.value); break;
        case IINC: std::printf("%d, %d", d.value, d.second); break;
        case ATYPE: {
            static const char *const names[] = {"boolean", "char", "float", "double", "byte", "short", "int", "long"};
            if (d.value >= 4 && d.value <= 11)
                std::printf("%s", names[d.value - 4]);
            else
                std::printf("%d", d.value);
            break;
        }
        case WIDE: std::printf("; the machine does not widen, see the machine's documentation"); break;
        case TABLE: {
            uint32_t base = (pc + 4) & ~3u;
            if (base + 12 <= length) {
                int32_t low = static_cast<int32_t>(be32(code + base + 4));
                int32_t high = static_cast<int32_t>(be32(code + base + 8));
                std::printf("%d to %d, default %d", low, high, static_cast<int32_t>(pc + be32(code + base)));
                for (int64_t k = low; k <= high && base + 12 + (k - low) * 4 + 4 <= length; k++)
                    std::printf("\n           %16s%" PRId64 ": %d", "", k,
                                static_cast<int32_t>(pc + be32(code + base + 12 + (k - low) * 4)));
            }
            break;
        }
        case LOOKUP: {
            uint32_t base = (pc + 4) & ~3u;
            if (base + 8 <= length) {
                uint32_t pairs = be32(code + base + 4);
                std::printf("%u pairs, default %d", pairs, static_cast<int32_t>(pc + be32(code + base)));
                for (uint32_t k = 0; k < pairs && base + 8 + k * 8 + 8 <= length; k++)
                    std::printf("\n           %16s%d: %d", "", static_cast<int32_t>(be32(code + base + 8 + k * 8)),
                                static_cast<int32_t>(pc + be32(code + base + 12 + k * 8)));
            }
            break;
        }
        }
        if (!in->implemented)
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

int usage() {
    std::fprintf(stderr, "usage: zscript list   <main.zpk> [text]\n"
                         "       zscript info   <main.zpk> <key>\n"
                         "       zscript disasm <main.zpk> <key> [class [method]]\n"
                         "       zscript jumps  <main.zpk> [start volume]\n"
                         "A key is a game path with backslashes, such as data\\system.evt.\n");
    return 2;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3)
        return usage();
    std::string command = argv[1];
    Pack pack;
    if (!pack.open(argv[2]))
        return 1;
    if (command == "list")
        return command_list(pack, argc > 3 ? argv[3] : nullptr);
    if (command == "info" && argc > 3)
        return command_info(pack, argv[3]);
    if (command == "disasm" && argc > 3)
        return command_disasm(pack, argv[3], argc > 4 ? argv[4] : nullptr, argc > 5 ? argv[5] : nullptr);
    if (command == "jumps")
        return command_jumps(pack, argc > 3 ? argv[3] : nullptr);
    return usage();
}
