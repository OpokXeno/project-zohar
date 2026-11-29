#include "zohar/zsv.h"

#include "zohar/zlog.h"

#include <xxhash.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

const uint32_t kMagic = 0x3156535Au; /* "ZSV1" */
/* Version 2 adds the sections after the payload; version 1 files have none and are still read. */
const uint32_t kVersion = 2;
const uint32_t kVersionNoSections = 1;
const size_t kHeaderSize = 64;
const uint32_t kMaxPayload = 16u << 20;
/* A section's header: its tag, its size and the XXH3-128 hash of its data, seeded with the tag and
 * the size so that the hash covers all three. */
const size_t kSectionHeaderSize = 24;
const uint32_t kMaxSection = 16u << 20;

void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t section_seed(uint32_t tag, uint32_t size) {
    return static_cast<uint64_t>(tag) | (static_cast<uint64_t>(size) << 32);
}

void section_hash(uint32_t tag, const void *data, uint32_t size, uint8_t out[16]) {
    XXH128_canonical_t hash;
    XXH128_canonicalFromHash(&hash, XXH3_128bits_withSeed(data, size, section_seed(tag, size)));
    std::memcpy(out, hash.digest, 16);
}

struct Section {
    uint32_t tag = 0;
    std::vector<uint8_t> data;
};

/* The sections after the payload of an open file, count of them: each read whole and checked. A
 * section that is cut, too large or does not match its hash ends the walk, since the place of the
 * next one cannot be trusted. */
void read_sections(std::FILE *f, uint32_t count, const std::filesystem::path &file, std::vector<Section> *out) {
    for (uint32_t i = 0; i < count && i < ZSV_SECTIONS_MAX; i++) {
        uint8_t header[kSectionHeaderSize];
        if (std::fread(header, 1, kSectionHeaderSize, f) != kSectionHeaderSize) {
            zlog_write(zlog_channel("save"), ZLOG_WARN, "%s: section %u of %u is missing", file.string().c_str(), i,
                       count);
            return;
        }
        Section section;
        section.tag = get_u32(header);
        uint32_t size = get_u32(header + 4);
        bool whole = section.tag != 0 && size <= kMaxSection;
        if (whole) {
            section.data.resize(size);
            whole = std::fread(section.data.data(), 1, size, f) == size;
        }
        uint8_t hash[16];
        if (whole) {
            section_hash(section.tag, section.data.data(), size, hash);
            whole = std::memcmp(hash, header + 8, 16) == 0;
        }
        if (!whole) {
            zlog_write(zlog_channel("save"), ZLOG_WARN, "%s: section %u of %u is damaged and left out",
                       file.string().c_str(), i, count);
            return;
        }
        out->push_back(std::move(section));
    }
}

} // namespace

struct ZsvStore {
    std::filesystem::path folder;
    char game_id[8] = {};
    char data_set_id[16] = {};
    int slots = 0;

    std::filesystem::path path(int slot, const char *suffix) const {
        char name[64];
        if (slot == ZSV_SLOT_AUTOSAVE)
            std::snprintf(name, sizeof(name), "autosave.zsav%s", suffix);
        else
            std::snprintf(name, sizeof(name), "slot%03d.zsav%s", slot, suffix);
        return folder / name;
    }

    /* A numbered slot or the autosave slot. */
    bool has(int slot) const {
        return slot == ZSV_SLOT_AUTOSAVE || (slot >= 0 && slot < slots);
    }

    /* Loads and checks one file. Returns ZSV_SLOT_ state: a whole file of this game with another
     * data set id is ZSV_SLOT_OTHER_DATA_SET, and its payload is not handed out. The validity is the
     * payload's alone; sections, when asked for, are read from a valid file and a damaged one is left
     * out. */
    int load(const std::filesystem::path &file, std::vector<uint8_t> *payload, uint64_t *time,
             std::vector<Section> *sections = nullptr) const {
        if (sections)
            sections->clear();
        std::FILE *f = std::fopen(file.string().c_str(), "rb");
        if (!f)
            return ZSV_SLOT_ABSENT;
        uint8_t header[kHeaderSize];
        int state = ZSV_SLOT_CORRUPT;
        uint32_t version = 0;
        if (std::fread(header, 1, kHeaderSize, f) == kHeaderSize && get_u32(header) == kMagic &&
            ((version = get_u32(header + 4)) == kVersion || version == kVersionNoSections) &&
            std::memcmp(header + 8, game_id, 8) == 0) {
            uint32_t size = get_u32(header + 40);
            if (size <= kMaxPayload) {
                std::vector<uint8_t> data(size);
                if (std::fread(data.data(), 1, size, f) == size) {
                    XXH128_canonical_t hash;
                    XXH128_canonicalFromHash(&hash, XXH3_128bits(data.data(), size));
                    if (std::memcmp(hash.digest, header + 44, 16) != 0) {
                        /* damaged */
                    } else if (std::memcmp(header + 16, data_set_id, 16) != 0) {
                        state = ZSV_SLOT_OTHER_DATA_SET;
                    } else {
                        state = ZSV_SLOT_VALID;
                        if (time)
                            *time = get_u32(header + 32) | (static_cast<uint64_t>(get_u32(header + 36)) << 32);
                        if (payload)
                            *payload = std::move(data);
                        if (sections && version >= kVersion)
                            read_sections(f, get_u32(header + 60), file, sections);
                    }
                }
            }
        }
        std::fclose(f);
        return state;
    }

    /* The file a read of the slot reads: the slot file, or its backup when the slot file is damaged.
     * Returns the ZSV_SLOT_ state of the slot as zsv_slot_read sees it. */
    int load_slot(int slot, std::vector<uint8_t> *payload, std::vector<Section> *sections) const {
        int state = load(path(slot, ""), payload, nullptr, sections);
        if (state == ZSV_SLOT_CORRUPT && load(path(slot, ".bak"), payload, nullptr, sections) == ZSV_SLOT_VALID)
            return ZSV_SLOT_VALID;
        return state;
    }
};

ZsvStore *zsv_store_open(const char *folder, const char *game_id, const char *data_set_id, int slot_count) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec || slot_count <= 0 || slot_count > 999)
        return nullptr;
    ZsvStore *s = new ZsvStore();
    s->folder = folder;
    std::strncpy(s->game_id, game_id ? game_id : "", sizeof(s->game_id));
    std::strncpy(s->data_set_id, data_set_id ? data_set_id : "", sizeof(s->data_set_id));
    s->slots = slot_count;
    return s;
}

void zsv_store_close(ZsvStore *s) {
    delete s;
}

int zsv_slot_count(const ZsvStore *s) {
    return s->slots;
}

int zsv_slot_info(ZsvStore *s, int slot, ZsvSlotInfo *out) {
    if (!s->has(slot))
        return Z_ERROR_RANGE;
    *out = {};
    std::vector<uint8_t> payload;
    uint64_t time = 0;
    int state = s->load(s->path(slot, ""), &payload, &time);
    if (state != ZSV_SLOT_VALID) {
        /* A missing or damaged slot file with a good backup is still a usable slot. */
        int backup = s->load(s->path(slot, ".bak"), &payload, &time);
        if (backup == ZSV_SLOT_VALID && state == ZSV_SLOT_CORRUPT) {
            out->from_backup = true;
            state = ZSV_SLOT_VALID;
        }
    }
    out->state = state;
    if (state == ZSV_SLOT_VALID) {
        out->size = static_cast<uint32_t>(payload.size());
        out->write_time = time;
    }
    return Z_OK;
}

int zsv_slot_read(ZsvStore *s, int slot, void *block, uint32_t size) {
    if (!s->has(slot))
        return Z_ERROR_RANGE;
    std::vector<uint8_t> payload;
    int state = s->load(s->path(slot, ""), &payload, nullptr);
    if (state == ZSV_SLOT_ABSENT)
        return Z_ERROR_NOT_FOUND;
    if (state == ZSV_SLOT_OTHER_DATA_SET) {
        zlog_write(zlog_channel("save"), ZLOG_WARN, "slot %d holds a save of another data set, it is not read", slot);
        return Z_ERROR_UNSUPPORTED;
    }
    if (state == ZSV_SLOT_CORRUPT) {
        if (s->load(s->path(slot, ".bak"), &payload, nullptr) != ZSV_SLOT_VALID)
            return Z_ERROR_CORRUPT;
        zlog_write(zlog_channel("save"), ZLOG_WARN, "slot %d is damaged, its backup was read", slot);
    }
    if (payload.size() != size)
        return Z_ERROR_FORMAT;
    std::memcpy(block, payload.data(), size);
    return Z_OK;
}

int zsv_slot_write(ZsvStore *s, int slot, const void *block, uint32_t size) {
    return zsv_slot_write_sections(s, slot, block, size, nullptr, 0);
}

int zsv_slot_write_sections(ZsvStore *s, int slot, const void *block, uint32_t size, const ZsvSection *sections,
                            int count) {
    if (!s->has(slot) || size > kMaxPayload || count < 0 || count > ZSV_SECTIONS_MAX || (count > 0 && !sections))
        return Z_ERROR_RANGE;
    for (int i = 0; i < count; i++) {
        if (sections[i].tag == 0 || sections[i].size > kMaxSection || (sections[i].size > 0 && !sections[i].data))
            return Z_ERROR_RANGE;
        for (int j = 0; j < i; j++)
            if (sections[j].tag == sections[i].tag)
                return Z_ERROR_RANGE;
    }
    /* The sections of the slot that belong to it and that this write does not give again. */
    std::vector<Section> before, kept;
    if (s->load_slot(slot, nullptr, &before) == ZSV_SLOT_VALID) {
        for (Section &section : before) {
            bool given = false;
            for (int i = 0; i < count; i++)
                given = given || sections[i].tag == section.tag;
            if (ZSV_SECTION_KEPT(section.tag) && !given)
                kept.push_back(std::move(section));
        }
    }
    const size_t total = static_cast<size_t>(count) + kept.size();
    if (total > static_cast<size_t>(ZSV_SECTIONS_MAX))
        return Z_ERROR_RANGE;
    uint8_t header[kHeaderSize] = {};
    put_u32(header, kMagic);
    put_u32(header + 4, kVersion);
    std::memcpy(header + 8, s->game_id, 8);
    std::memcpy(header + 16, s->data_set_id, 16);
    uint64_t now = static_cast<uint64_t>(std::time(nullptr));
    put_u32(header + 32, static_cast<uint32_t>(now));
    put_u32(header + 36, static_cast<uint32_t>(now >> 32));
    put_u32(header + 40, size);
    XXH128_canonical_t hash;
    XXH128_canonicalFromHash(&hash, XXH3_128bits(block, size));
    std::memcpy(header + 44, hash.digest, 16);
    put_u32(header + 60, static_cast<uint32_t>(total));

    std::filesystem::path final_path = s->path(slot, ""), temp = s->path(slot, ".tmp"), backup = s->path(slot, ".bak");
    std::FILE *f = std::fopen(temp.string().c_str(), "wb");
    if (!f)
        return Z_ERROR_IO;
    bool ok = std::fwrite(header, 1, kHeaderSize, f) == kHeaderSize && std::fwrite(block, 1, size, f) == size;
    auto put_section = [&](uint32_t tag, const void *data, uint32_t length) {
        uint8_t section[kSectionHeaderSize];
        put_u32(section, tag);
        put_u32(section + 4, length);
        section_hash(tag, data, length, section + 8);
        return std::fwrite(section, 1, kSectionHeaderSize, f) == kSectionHeaderSize &&
               (length == 0 || std::fwrite(data, 1, length, f) == length);
    };
    for (int i = 0; ok && i < count; i++)
        ok = put_section(sections[i].tag, sections[i].data, sections[i].size);
    for (size_t i = 0; ok && i < kept.size(); i++)
        ok = put_section(kept[i].tag, kept[i].data.data(), static_cast<uint32_t>(kept[i].data.size()));
    ok = std::fflush(f) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    /* The new file must read back whole, its sections included, before it replaces anything. */
    std::vector<Section> written;
    if (!ok || s->load(temp, nullptr, nullptr, &written) != ZSV_SLOT_VALID || written.size() != total) {
        std::remove(temp.string().c_str());
        return Z_ERROR_IO;
    }
    std::error_code ec;
    /* The current slot file, if it is good, becomes the backup, also when it belongs to another data
     * set. A damaged one does not replace a good backup. The backup is made as a second name of the
     * slot file (or a copy where the file system has no such names) that then replaces the old backup,
     * and the new file replaces the slot file in one rename: at every moment of the write, a crash
     * included, the slot file is whole, either the old one or the new one. */
    int current = s->load(final_path, nullptr, nullptr);
    if (current == ZSV_SLOT_VALID || current == ZSV_SLOT_OTHER_DATA_SET) {
        std::filesystem::path backup_temp = s->path(slot, ".bak.tmp");
        std::filesystem::remove(backup_temp, ec);
        ec.clear();
        std::filesystem::create_hard_link(final_path, backup_temp, ec);
        if (ec) {
            ec.clear();
            std::filesystem::copy_file(final_path, backup_temp, ec);
        }
        if (!ec)
            std::filesystem::rename(backup_temp, backup, ec);
        if (ec) {
            std::filesystem::remove(backup_temp, ec);
            std::remove(temp.string().c_str());
            return Z_ERROR_IO;
        }
    }
    std::filesystem::rename(temp, final_path, ec);
    return ec ? Z_ERROR_IO : Z_OK;
}

int zsv_slot_delete(ZsvStore *s, int slot) {
    if (!s->has(slot))
        return Z_ERROR_RANGE;
    std::error_code ec;
    bool existed = std::filesystem::remove(s->path(slot, ""), ec);
    existed = std::filesystem::remove(s->path(slot, ".bak"), ec) || existed;
    return existed ? Z_OK : Z_ERROR_NOT_FOUND;
}

int zsv_slot_section(ZsvStore *s, int slot, uint32_t tag, void *data, uint32_t capacity, uint32_t *size) {
    if (size)
        *size = 0;
    if (!s->has(slot) || tag == 0)
        return Z_ERROR_RANGE;
    std::vector<Section> sections;
    int state = s->load_slot(slot, nullptr, &sections);
    if (state == ZSV_SLOT_ABSENT)
        return Z_ERROR_NOT_FOUND;
    if (state == ZSV_SLOT_OTHER_DATA_SET)
        return Z_ERROR_UNSUPPORTED;
    if (state == ZSV_SLOT_CORRUPT)
        return Z_ERROR_CORRUPT;
    for (const Section &section : sections) {
        if (section.tag != tag)
            continue;
        const uint32_t length = static_cast<uint32_t>(section.data.size());
        if (size)
            *size = length;
        if (!data)
            return Z_OK;
        if (capacity < length)
            return Z_ERROR_RANGE;
        if (length > 0)
            std::memcpy(data, section.data.data(), length);
        return Z_OK;
    }
    return Z_ERROR_NOT_FOUND;
}
