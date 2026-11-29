#include "x1_script_volume.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <utility>

namespace x1::script {

namespace {

bool read_name(const std::vector<uint8_t> &data, uint32_t offset, uint32_t length, std::string &out) {
    if (offset > data.size() || length > data.size() - offset)
        return false;
    out.assign(reinterpret_cast<const char *>(data.data()) + offset, length);
    return true;
}

} // namespace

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

namespace {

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

} // namespace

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
/* FNV-1a over 32 bits of a literal's bytes: the guard of "replace --expect", so that a recipe
 * made for one version of the data does not replace a literal it was not meant for. */
uint32_t literal_hash(const std::string &text) {
    Digest d;
    d.add(text);
    return d.value;
}

namespace {

void put_le32(std::vector<uint8_t> &d, size_t at, uint32_t value) {
    for (int k = 0; k < 4; k++)
        d[at + static_cast<size_t>(k)] = static_cast<uint8_t>(value >> (8 * k));
}
size_t align4(size_t value) {
    return (value + 3) & ~static_cast<size_t>(3);
}

} // namespace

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

bool parse_loaded_volume(LoadedVolume &out, std::string &error) {
    if (!parse_volume(out.volume, error))
        return false;
    out.classes.assign(out.volume.entries.size(), ClassFile());
    for (size_t i = 0; i < out.volume.entries.size(); i++) {
        const VolumeEntry &entry = out.volume.entries[i];
        if (!parse_class(out.volume.data.data() + entry.offset, entry.length, out.classes[i], error)) {
            error = entry.group + "/" + entry.name + ": " + error;
            return false;
        }
    }
    return true;
}

bool replace_literal(const LoadedVolume &v, const std::string &class_name, unsigned long index, const std::string &text,
                     const uint32_t *expect, std::vector<uint8_t> &out, std::string &error) {
    if (text.empty() || text.find('\0') != std::string::npos || text.size() + 1 > 0xFFFF) {
        /* The game takes a literal of length 1 (only the NUL) for a null string, and a zero byte
         * would end the text early. */
        error = "the new text must have 1 to 65534 bytes and no zero byte";
        return false;
    }
    size_t which = SIZE_MAX;
    for (size_t i = 0; i < v.classes.size(); i++)
        if (!v.classes[i].stub() && v.classes[i].name() == class_name)
            which = i;
    if (which == SIZE_MAX) {
        error = "the volume has no class " + class_name;
        return false;
    }
    const ClassFile &cls = v.classes[which];
    if (index == 0 || index >= cls.constants.size() || cls.constants[index].tag != TAG_STRING) {
        error = "constant " + std::to_string(index) + " of " + class_name + " is not a string literal";
        return false;
    }
    const std::string &old_text = cls.utf8(cls.constants[index].a);
    if (expect && literal_hash(old_text) != *expect) {
        char text_hash[64];
        std::snprintf(text_hash, sizeof(text_hash), "%08x, not %08x", literal_hash(old_text), *expect);
        error = "literal " + std::to_string(index) + " of " + class_name + " has the hash " + text_hash +
                ": another version of the data?";
        return false;
    }
    if (cls.constants.size() >= 0xFFFF) {
        error = "the constant pool of " + class_name + " is full";
        return false;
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
    if (!relayout(v.volume, data, out, error)) {
        error = "the volume cannot be rewritten: " + error;
        return false;
    }
    /* Read the copy back: the literal must have the new text and nothing else may differ. */
    LoadedVolume check;
    check.volume.data = out;
    std::string why;
    if (!parse_loaded_volume(check, why) || check.classes.size() != v.classes.size() ||
        check.classes[which].utf8(check.classes[which].constants[index].a) != text) {
        error = "the rewritten volume does not read back";
        return false;
    }
    return true;
}

bool replace_literals(const LoadedVolume &v, const std::vector<LiteralEdit> &edits, std::vector<uint8_t> &out,
                      size_t &changed, std::string &error) {
    changed = 0;
    std::vector<std::vector<uint8_t>> data = entry_data(v.volume);
    /* The edits of each class: the new text constants go to the end of its pool, in the order of the
     * edits, and each string constant points to its own. */
    std::map<size_t, std::vector<const LiteralEdit *>> by_class;
    for (const LiteralEdit &edit : edits) {
        size_t which = SIZE_MAX;
        for (size_t i = 0; i < v.classes.size(); i++)
            if (!v.classes[i].stub() && v.classes[i].name() == edit.class_name)
                which = i;
        if (which == SIZE_MAX) {
            error = "the volume has no class " + edit.class_name;
            return false;
        }
        const ClassFile &cls = v.classes[which];
        if (edit.index == 0 || edit.index >= cls.constants.size() || cls.constants[edit.index].tag != TAG_STRING) {
            error = "constant " + std::to_string(edit.index) + " of " + edit.class_name + " is not a string literal";
            return false;
        }
        if (edit.text.empty() || edit.text.find('\0') != std::string::npos || edit.text.size() + 1 > 0xFFFF) {
            error = "a new text must have 1 to 65534 bytes and no zero byte";
            return false;
        }
        if (cls.utf8(cls.constants[edit.index].a) != edit.text)
            by_class[which].push_back(&edit);
    }
    for (const auto &entry : by_class) {
        const ClassFile &cls = v.classes[entry.first];
        if (cls.constants.size() + entry.second.size() > 0xFFFF) {
            error = "the constant pool of " + cls.name() + " is full";
            return false;
        }
        std::vector<uint8_t> bytes(cls.bytes, cls.bytes + cls.size);
        std::vector<uint8_t> added;
        uint16_t next = static_cast<uint16_t>(cls.constants.size());
        for (const LiteralEdit *edit : entry.second) {
            const size_t pointer = cls.constants[edit->index].offset + 1;
            bytes[pointer] = static_cast<uint8_t>(next >> 8);
            bytes[pointer + 1] = static_cast<uint8_t>(next);
            added.push_back(TAG_UTF8);
            added.push_back(static_cast<uint8_t>((edit->text.size() + 1) >> 8));
            added.push_back(static_cast<uint8_t>(edit->text.size() + 1));
            added.insert(added.end(), edit->text.begin(), edit->text.end());
            added.push_back(0);
            next++;
            changed++;
        }
        bytes[8] = static_cast<uint8_t>(next >> 8);
        bytes[9] = static_cast<uint8_t>(next);
        bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(cls.pool_end), added.begin(), added.end());
        data[entry.first] = std::move(bytes);
    }
    if (changed == 0) {
        out = v.volume.data;
        return true;
    }
    if (!relayout(v.volume, data, out, error)) {
        error = "the volume cannot be rewritten: " + error;
        return false;
    }
    LoadedVolume check;
    check.volume.data = out;
    std::string why;
    if (!parse_loaded_volume(check, why) || check.classes.size() != v.classes.size()) {
        error = "the rewritten volume does not read back";
        return false;
    }
    return true;
}

} // namespace x1::script
