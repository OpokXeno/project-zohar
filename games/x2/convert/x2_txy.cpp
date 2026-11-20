#include "x2_txy.h"

#include "engine/zgc_font_twin.h"

#include <cstring>

namespace x2 {

namespace {

const size_t kHeaderSize = 0x90, kSetHeaderSize = 0x20, kUploadSize = 0x20, kUploadSlots = 8, kTextureSize = 0x60;
const size_t kSetSlots = 32, kTransferHeader = 0x20;
const uint32_t kMaxTextures = 65536;

uint32_t u16_at(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8);
}
uint32_t u32_at(const uint8_t *p) {
    return u16_at(p) | (u16_at(p + 2) << 16);
}

} // namespace

bool is_txy(const uint8_t *data, size_t size, size_t &length) {
    if (size < kHeaderSize || data[0] != 't' || data[1] != 'x' || data[2] != 'y' || data[3] != 0)
        return false;
    length = u32_at(data + 8);
    return length >= kHeaderSize && length <= size && u32_at(data + 4) <= kSetSlots;
}

bool TxyFile::fail(const std::string &text) {
    error_ = text;
    sets_.clear();
    return false;
}

bool TxyFile::parse(const uint8_t *data, size_t size) {
    sets_.clear();
    error_.clear();
    size_t length = 0;
    if (!is_txy(data, size, length))
        return fail("not a texture file");
    uint32_t set_count = u32_at(data + 4);
    sets_.resize(set_count);
    for (uint32_t s = 0; s < set_count; s++) {
        std::string name = "set " + std::to_string(s);
        uint64_t at = u32_at(data + 0x10 + static_cast<size_t>(s) * 4);
        if (at < kHeaderSize || at + kSetHeaderSize + kUploadSlots * kUploadSize > length)
            return fail(name + " is outside the file");
        const uint8_t *set = data + at;
        uint32_t uploads = u32_at(set + 0x14), textures = u32_at(set + 0x18);
        if (uploads > kUploadSlots || textures > kMaxTextures ||
            at + 0x120 + static_cast<uint64_t>(textures) * kTextureSize > length)
            return fail(name + " has tables outside the file");
        sets_[s].uploads.resize(uploads);
        for (uint32_t i = 0; i < uploads; i++) {
            const uint8_t *r = set + kSetHeaderSize + static_cast<size_t>(i) * kUploadSize;
            TxyUpload &u = sets_[s].uploads[i];
            u.data_offset = u32_at(r);
            u.block = u16_at(r + 4);
            u.width = u16_at(r + 8);
            u.height = u16_at(r + 12);
            uint64_t bytes = kTransferHeader + static_cast<uint64_t>(u.width) * u.height * 4;
            if (u.width == 0 || u.height == 0 || u.data_offset > length || bytes > length - u.data_offset)
                return fail(name + " has an upload outside the file");
        }
        sets_[s].textures.resize(textures);
        for (uint32_t i = 0; i < textures; i++) {
            const uint8_t *r = set + 0x120 + static_cast<size_t>(i) * kTextureSize;
            TxyTexture &t = sets_[s].textures[i];
            t.base_block = u32_at(r);
            t.pixel_format = u32_at(r + 4);
            t.width = u32_at(r + 8);
            t.height = u32_at(r + 12);
            t.palette_block = u32_at(r + 0x18);
            t.sheet_width = u32_at(r + 0x2c);
            t.set = u32_at(r + 0x30);
            t.mip_level = static_cast<int32_t>(u32_at(r + 0x34));
            const char *text = reinterpret_cast<const char *>(r + 0x40);
            t.name.assign(text, strnlen(text, 0x20));
        }
    }
    return true;
}

void txy_set_key(const uint8_t *data, size_t size, uint32_t set, uint8_t key[16]) {
    uint8_t seed[20];
    zgc::content_key(data, size, seed);
    for (int i = 0; i < 4; i++)
        seed[16 + i] = static_cast<uint8_t>(set >> (8 * i));
    zgc::content_key(seed, sizeof(seed), key);
}

bool TxySetSource::load(const TxyFile &file, const uint8_t *data, size_t size, uint32_t set, std::string &error) {
    if (set >= file.sets().size()) {
        error = "the file has no set " + std::to_string(set);
        return false;
    }
    reset();
    bool inside = true;
    std::vector<uint32_t> pixels;
    for (const TxyUpload &u : file.sets()[set].uploads) {
        const uint8_t *source = data + u.data_offset + kTransferHeader;
        pixels.resize(static_cast<size_t>(u.width) * u.height);
        for (size_t p = 0; p < pixels.size(); p++)
            pixels[p] = u32_at(source + p * 4);
        /* Every upload has the buffer width of the area, 512 pixels. */
        const uint32_t buffer_width = 8;
        uint32_t word = u.block * zgc::TextureMemory::kWordsPerBlock;
        inside = memory_.write_rect_ct32(word, buffer_width, u.width, u.height, pixels.data()) && inside;
        for (uint32_t y = 0; y < u.height; y++)
            for (uint32_t x = 0; x < u.width; x++)
                mark(word + zgc::place_ct32(buffer_width, x, y).word);
        uploads_.push_back({u.block, buffer_width, u.width, u.height, zgc::kPixelFormatCt32});
    }
    if (!inside) {
        error = "an upload of set " + std::to_string(set) + " reaches outside the texture memory";
        return false;
    }
    txy_set_key(data, size, set, key_);
    return true;
}

void txy_windows(const TxyFile &file, const TxySetSource &source, uint32_t set,
                 std::vector<zgc::TextureWindow> &windows) {
    windows.clear();
    if (set >= file.sets().size())
        return;
    for (const TxyTexture &t : file.sets()[set].textures) {
        if (t.set != set || t.mip_level > 0 || t.width == 0 || t.height == 0)
            continue;
        bool indexed = t.pixel_format == zgc::kPixelFormatT8 || t.pixel_format == zgc::kPixelFormatT4;
        if (!indexed && t.pixel_format != zgc::kPixelFormatCt32)
            continue;
        zgc::TextureWindow w = {t.base_block, t.sheet_width / 64, t.pixel_format,
                                indexed ? t.palette_block : zgc::kTextureTwinNoPalette, 0, 0, t.width, t.height};
        if (source.covers(w))
            windows.push_back(w);
    }
    zgc::sort_texture_windows(windows);
}

} // namespace x2
