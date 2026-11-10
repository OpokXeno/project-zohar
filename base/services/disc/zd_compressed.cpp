/* Compressed image sources: CSO and ZSO (indexed blocks, deflate or LZ4) and CHD. */
#include "zd_internal.h"

#include <libchdr/chd.h>
#include <lz4.h>
#include <miniz.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace zd {

namespace {

uint32_t read_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t read_u64(const uint8_t *p) {
    return read_u32(p) | (static_cast<uint64_t>(read_u32(p + 4)) << 32);
}

/* CSO version 1 and ZSO share one container: a 24-byte header, then a table of
 * block positions. The top bit of a position marks a block stored as it is. */
class IndexedBlocks final : public SectorSource {
  public:
    File file;
    bool lz4 = false;
    uint64_t total_bytes = 0;
    uint32_t block_size = 0;
    uint32_t align_shift = 0;
    std::vector<uint32_t> index;
    std::vector<uint8_t> packed, block;
    uint64_t cached_block = UINT64_MAX;

    int kind() const override { return lz4 ? ZD_KIND_ZSO : ZD_KIND_CSO; }
    uint64_t sector_count() const override { return total_bytes / ZD_SECTOR_SIZE; }

    int load_block(uint64_t number) {
        if (number == cached_block)
            return Z_OK;
        if (number + 1 >= index.size())
            return Z_ERROR_RANGE;
        cached_block = UINT64_MAX;
        uint32_t entry = index[number];
        bool plain = (entry & 0x80000000u) != 0;
        uint64_t start = static_cast<uint64_t>(entry & 0x7FFFFFFFu) << align_shift;
        uint64_t end = static_cast<uint64_t>(index[number + 1] & 0x7FFFFFFFu) << align_shift;
        if (end < start || end - start > packed.size())
            return Z_ERROR_CORRUPT;
        size_t packed_size = static_cast<size_t>(end - start);
        if (plain) {
            /* A stored block holds exactly one block, whatever the padding after it. */
            if (!file.read_at(start, block.data(), block_size))
                return Z_ERROR_IO;
        } else {
            if (!file.read_at(start, packed.data(), packed_size))
                return Z_ERROR_IO;
            if (lz4) {
                /* The packed size may include alignment padding, so a partial decode is accepted. */
                int n = LZ4_decompress_safe_partial(reinterpret_cast<const char *>(packed.data()),
                                                    reinterpret_cast<char *>(block.data()),
                                                    static_cast<int>(packed_size), static_cast<int>(block_size),
                                                    static_cast<int>(block_size));
                if (n != static_cast<int>(block_size))
                    return Z_ERROR_CORRUPT;
            } else {
                size_t n = tinfl_decompress_mem_to_mem(block.data(), block_size, packed.data(), packed_size, 0);
                if (n != block_size)
                    return Z_ERROR_CORRUPT;
            }
        }
        cached_block = number;
        return Z_OK;
    }

    int read(uint64_t lba, uint32_t count, void *out) override {
        uint8_t *dst = static_cast<uint8_t *>(out);
        uint64_t offset = lba * ZD_SECTOR_SIZE;
        uint64_t left = static_cast<uint64_t>(count) * ZD_SECTOR_SIZE;
        if (offset + left > total_bytes)
            return Z_ERROR_RANGE;
        while (left > 0) {
            int result = load_block(offset / block_size);
            if (result != Z_OK)
                return result;
            size_t in_block = static_cast<size_t>(offset % block_size);
            size_t n = static_cast<size_t>(std::min<uint64_t>(left, block_size - in_block));
            std::memcpy(dst, block.data() + in_block, n);
            dst += n;
            offset += n;
            left -= n;
        }
        return Z_OK;
    }
};

class ChdImage final : public SectorSource {
  public:
    chd_file *chd = nullptr;
    uint32_t hunk_bytes = 0;
    uint64_t logical_bytes = 0;
    std::vector<uint8_t> hunk;
    uint64_t cached_hunk = UINT64_MAX;

    ~ChdImage() override {
        if (chd)
            chd_close(chd);
    }
    int kind() const override { return ZD_KIND_CHD; }
    uint64_t sector_count() const override { return logical_bytes / ZD_SECTOR_SIZE; }

    int read(uint64_t lba, uint32_t count, void *out) override {
        uint8_t *dst = static_cast<uint8_t *>(out);
        uint64_t offset = lba * ZD_SECTOR_SIZE;
        uint64_t left = static_cast<uint64_t>(count) * ZD_SECTOR_SIZE;
        if (offset + left > logical_bytes)
            return Z_ERROR_RANGE;
        while (left > 0) {
            uint64_t number = offset / hunk_bytes;
            if (number != cached_hunk) {
                cached_hunk = UINT64_MAX;
                if (chd_read(chd, static_cast<uint32_t>(number), hunk.data()) != CHDERR_NONE)
                    return Z_ERROR_CORRUPT;
                cached_hunk = number;
            }
            size_t in_hunk = static_cast<size_t>(offset % hunk_bytes);
            size_t n = static_cast<size_t>(std::min<uint64_t>(left, hunk_bytes - in_hunk));
            std::memcpy(dst, hunk.data() + in_hunk, n);
            dst += n;
            offset += n;
            left -= n;
        }
        return Z_OK;
    }
};

} // namespace

std::unique_ptr<SectorSource> open_cso(const char *path, int *error) {
    auto image = std::make_unique<IndexedBlocks>();
    if (!image->file.open(path)) {
        *error = Z_ERROR_NOT_FOUND;
        return nullptr;
    }
    uint8_t header[24];
    *error = Z_ERROR_FORMAT;
    if (!image->file.read_at(0, header, sizeof(header)))
        return nullptr;
    if (!std::memcmp(header, "ZISO", 4))
        image->lz4 = true;
    else if (std::memcmp(header, "CISO", 4) != 0)
        return nullptr;
    image->total_bytes = read_u64(header + 8);
    image->block_size = read_u32(header + 16);
    uint8_t version = header[20];
    image->align_shift = header[21];
    *error = Z_ERROR_UNSUPPORTED;
    /* Version 2 of CSO mixes LZ4 and deflate blocks and is not handled. */
    if (version > 1 || image->block_size < ZD_SECTOR_SIZE || image->block_size > (1u << 20) ||
        image->block_size % ZD_SECTOR_SIZE != 0 || image->align_shift > 16 || image->total_bytes == 0)
        return nullptr;
    uint64_t blocks = (image->total_bytes + image->block_size - 1) / image->block_size;
    if (blocks > (1u << 26))
        return nullptr;
    std::vector<uint8_t> raw((blocks + 1) * 4);
    *error = Z_ERROR_CORRUPT;
    if (!image->file.read_at(24, raw.data(), raw.size()))
        return nullptr;
    image->index.resize(blocks + 1);
    for (uint64_t i = 0; i <= blocks; i++)
        image->index[i] = read_u32(&raw[i * 4]);
    image->block.resize(image->block_size);
    image->packed.resize(static_cast<size_t>(image->block_size) * 2 + 64);
    *error = Z_OK;
    return image;
}

std::unique_ptr<SectorSource> open_chd(const char *path, int *error) {
    {
        File probe;
        if (!probe.open(path)) {
            *error = Z_ERROR_NOT_FOUND;
            return nullptr;
        }
        uint8_t magic[8];
        if (!probe.read_at(0, magic, 8) || std::memcmp(magic, "MComprHD", 8) != 0) {
            *error = Z_ERROR_FORMAT;
            return nullptr;
        }
    }
    auto image = std::make_unique<ChdImage>();
    if (chd_open(path, CHD_OPEN_READ, nullptr, &image->chd) != CHDERR_NONE) {
        image->chd = nullptr;
        *error = Z_ERROR_CORRUPT;
        return nullptr;
    }
    const chd_header *header = chd_get_header(image->chd);
    image->hunk_bytes = header->hunkbytes;
    image->logical_bytes = header->logicalbytes;
    /* A DVD image has 2048-byte units. A CD image (2448-byte frames) is not a disc this reader handles. */
    if (image->hunk_bytes == 0 || header->unitbytes != ZD_SECTOR_SIZE) {
        *error = Z_ERROR_UNSUPPORTED;
        return nullptr;
    }
    image->hunk.resize(image->hunk_bytes);
    *error = Z_OK;
    return image;
}

} // namespace zd
