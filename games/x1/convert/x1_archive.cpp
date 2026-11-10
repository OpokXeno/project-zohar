#include "x1_archive.h"

#include <xxhash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace x1 {

namespace {
const uint8_t kRecordDirectory = 0x80;
const uint8_t kRecordPacked = 0x40;
const uint8_t kRecordLengthMask = 0x3F;
const size_t kMaxDepth = 16;
} // namespace

int ArchiveGroup::open(ZdDisc *disc, int group) {
    disc_ = disc;
    pieces_.clear();
    files_.clear();
    uint64_t sector = 0;
    for (int piece = 0; piece < 10; piece++) {
        char name[32];
        std::snprintf(name, sizeof(name), "XENOSAGA.%d%d", group, piece);
        ZdExtent extent;
        if (zd_find_file(disc, name, &extent) != Z_OK)
            break;
        if (extent.size % ZD_SECTOR_SIZE != 0)
            return Z_ERROR_CORRUPT;
        pieces_.push_back({extent, sector});
        sector += extent.size / ZD_SECTOR_SIZE;
    }
    if (pieces_.empty())
        return Z_ERROR_NOT_FOUND;
    total_sectors_ = sector;

    uint8_t first[ZD_SECTOR_SIZE];
    int result = read_bytes(0, first, sizeof(first));
    if (result != Z_OK)
        return result;
    directory_sectors_ = first[0];
    if (directory_sectors_ == 0 || directory_sectors_ > total_sectors_)
        return Z_ERROR_FORMAT;
    std::vector<uint8_t> directory(static_cast<size_t>(directory_sectors_) * ZD_SECTOR_SIZE);
    result = read_bytes(0, directory.data(), directory.size());
    if (result != Z_OK)
        return result;
    return parse_directory(directory);
}

int ArchiveGroup::parse_directory(const std::vector<uint8_t> &directory) {
    std::vector<std::string> stack;
    size_t pos = 1;
    while (pos < directory.size() && directory[pos] != 0) {
        uint8_t flags = directory[pos];
        size_t length = flags & kRecordLengthMask;
        if (flags & kRecordDirectory) {
            if (length < 2 || pos + length > directory.size())
                return Z_ERROR_FORMAT;
            size_t up = directory[pos + 1];
            if (up > stack.size())
                return Z_ERROR_FORMAT;
            stack.resize(stack.size() - up);
            stack.emplace_back(reinterpret_cast<const char *>(&directory[pos + 2]), length - 2);
            if (stack.size() > kMaxDepth)
                return Z_ERROR_FORMAT;
            pos += length;
            continue;
        }
        bool packed = (flags & kRecordPacked) != 0;
        size_t tail = packed ? 10 : 7;
        if (length < 1 || pos + length + tail > directory.size())
            return Z_ERROR_FORMAT;
        ArchiveFile file;
        file.path = "data\\"; /* the root of the tree, which has no record of its own */
        for (const std::string &part : stack) {
            file.path += part;
            file.path += '\\';
        }
        file.path.append(reinterpret_cast<const char *>(&directory[pos + 1]), length - 1);
        const uint8_t *p = &directory[pos + length];
        file.sector = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                      (static_cast<uint32_t>(p[2]) << 16);
        file.stored_size = static_cast<uint32_t>(p[3]) | (static_cast<uint32_t>(p[4]) << 8) |
                           (static_cast<uint32_t>(p[5]) << 16) | (static_cast<uint32_t>(p[6]) << 24);
        file.packed = packed;
        file.unpacked_size = packed ? (static_cast<uint32_t>(p[7]) | (static_cast<uint32_t>(p[8]) << 8) |
                                       (static_cast<uint32_t>(p[9]) << 16))
                                    : file.stored_size;
        uint64_t end_sector = file.sector + (static_cast<uint64_t>(file.stored_size) + ZD_SECTOR_SIZE - 1) / ZD_SECTOR_SIZE;
        if (file.sector < directory_sectors_ || end_sector > total_sectors_)
            return Z_ERROR_CORRUPT;
        files_.push_back(std::move(file));
        pos += length + tail;
    }
    return Z_OK;
}

int ArchiveGroup::read_bytes(uint64_t position, void *out, size_t size) const {
    uint8_t *dst = static_cast<uint8_t *>(out);
    while (size > 0) {
        /* The piece that holds this position. */
        const Piece *piece = nullptr;
        for (const Piece &p : pieces_) {
            uint64_t start = p.first_sector * ZD_SECTOR_SIZE;
            if (position >= start && position < start + p.extent.size)
                piece = &p;
        }
        if (!piece)
            return Z_ERROR_RANGE;
        uint64_t in_piece = position - piece->first_sector * ZD_SECTOR_SIZE;
        size_t n = static_cast<size_t>(std::min<uint64_t>(size, piece->extent.size - in_piece));
        int result = zd_read(disc_, &piece->extent, in_piece, dst, n);
        if (result != Z_OK)
            return result;
        dst += n;
        position += n;
        size -= n;
    }
    return Z_OK;
}

int ArchiveGroup::read(const ArchiveFile &file, uint64_t offset, void *out, size_t size) const {
    if (offset > file.stored_size || size > file.stored_size - offset)
        return Z_ERROR_RANGE;
    return read_bytes(static_cast<uint64_t>(file.sector) * ZD_SECTOR_SIZE + offset, out, size);
}

int ArchiveGroup::directory_hash(uint8_t out[16]) const {
    std::vector<uint8_t> directory(static_cast<size_t>(directory_sectors_) * ZD_SECTOR_SIZE);
    int result = read_bytes(0, directory.data(), directory.size());
    if (result != Z_OK)
        return result;
    XXH128_canonical_t canonical;
    XXH128_canonicalFromHash(&canonical, XXH3_128bits(directory.data(), directory.size()));
    std::memcpy(out, canonical.digest, 16);
    return Z_OK;
}

} // namespace x1
