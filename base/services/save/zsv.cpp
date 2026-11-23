#include "zohar/zsv.h"

#include "zohar/zlog.h"

#include <xxhash.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

const uint32_t kMagic = 0x3156535Au; /* "ZSV1" */
const uint32_t kVersion = 1;
const size_t kHeaderSize = 64;
const uint32_t kMaxPayload = 16u << 20;

void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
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
     * data set id is ZSV_SLOT_OTHER_DATA_SET, and its payload is not handed out. */
    int load(const std::filesystem::path &file, std::vector<uint8_t> *payload, uint64_t *time) const {
        std::FILE *f = std::fopen(file.string().c_str(), "rb");
        if (!f)
            return ZSV_SLOT_ABSENT;
        uint8_t header[kHeaderSize];
        int state = ZSV_SLOT_CORRUPT;
        if (std::fread(header, 1, kHeaderSize, f) == kHeaderSize && get_u32(header) == kMagic &&
            get_u32(header + 4) == kVersion && std::memcmp(header + 8, game_id, 8) == 0) {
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
                    }
                }
            }
        }
        std::fclose(f);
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
    if (!s->has(slot) || size > kMaxPayload)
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

    std::filesystem::path final_path = s->path(slot, ""), temp = s->path(slot, ".tmp"), backup = s->path(slot, ".bak");
    std::FILE *f = std::fopen(temp.string().c_str(), "wb");
    if (!f)
        return Z_ERROR_IO;
    bool ok = std::fwrite(header, 1, kHeaderSize, f) == kHeaderSize && std::fwrite(block, 1, size, f) == size;
    ok = std::fflush(f) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    /* The new file must read back whole before it replaces anything. */
    if (!ok || s->load(temp, nullptr, nullptr) != ZSV_SLOT_VALID) {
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
