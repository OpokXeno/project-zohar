/* The script volumes of Episode I: FL00 containers of Java class files of version 45.3, read and
 * written offline, for the tools (zscript) and the text hooks of mods that read and replace the
 * string literals of a volume (x1_text_forms.cpp, ZGameModding.text_export and text_import).
 *
 * The container is little-endian, the class files are big-endian. The constant texts of the
 * volumes end with a NUL byte that their length counts, which the game's loader removes. This
 * reader shares no code with the game's script machine. */
#ifndef ZOHAR_X1_SCRIPT_VOLUME_H
#define ZOHAR_X1_SCRIPT_VOLUME_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace x1::script {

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

inline uint16_t le16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}
inline uint32_t le32(const uint8_t *p) {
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

/* Reads the record table of volume.data. False with the reason in error. */
bool parse_volume(Volume &volume, std::string &error);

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

/* Reads one class file; the pointers of cls reach into bytes. */
bool parse_class(const uint8_t *bytes, size_t size, ClassFile &cls, std::string &error);

/* FNV-1a over 32 bits of a literal's bytes: the guard of a replacement, so that a recipe made for
 * one version of the data does not replace a literal it was not meant for. */
uint32_t literal_hash(const std::string &text);

/* Writes the volume again with new entry data, in the layout the volumes have: the record table,
 * the data of the entries in record order each on a 4-byte boundary, the name table on a 4-byte
 * boundary, and the total size in the header. False with a reason when the volume does not have
 * that layout. */
bool relayout(const Volume &volume, const std::vector<std::vector<uint8_t>> &data, std::vector<uint8_t> &out,
              std::string &error);
/* The bytes of each entry of a volume, in entry order. */
std::vector<std::vector<uint8_t>> entry_data(const Volume &volume);

/* A volume with its classes. */
struct LoadedVolume {
    Volume volume;
    std::vector<ClassFile> classes; /* one per entry, in entry order */
};
/* Parses the volume and the classes of out.volume.data. False with the reason in error. */
bool parse_loaded_volume(LoadedVolume &out, std::string &error);

/* The scene volumes had class images of this size on the console. The port loads a volume of any
 * size, but a translation that stays below it also fits the original's memory plan. */
const size_t kOriginalClassImage = 0x2D000;

/* A copy of the volume with string literal number (its index in the constant pool of class
 * class_name) replaced by text. expect, when not null, is the hash the old literal must have. The
 * literal gets a text constant of its own at the end of the pool, and its string constant points
 * there. False with the reason in error. */
bool replace_literal(const LoadedVolume &volume, const std::string &class_name, unsigned long number,
                     const std::string &text, const uint32_t *expect, std::vector<uint8_t> &out, std::string &error);

/* Several literals of a volume replaced at once, each as replace_literal does it. A literal whose
 * text is already the new one is left as it is; changed counts the others. With none changed, out
 * is the volume's own bytes. False with the reason in error. */
struct LiteralEdit {
    std::string class_name;
    unsigned long index = 0;
    std::string text;
};
bool replace_literals(const LoadedVolume &volume, const std::vector<LiteralEdit> &edits, std::vector<uint8_t> &out,
                      size_t &changed, std::string &error);

} // namespace x1::script

#endif
