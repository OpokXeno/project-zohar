#include "engine/zgc_xtx.h"

namespace zgc {

namespace {

const size_t kHeaderSize = 16, kEntrySize = 20, kPacketHeaderSize = 32;
const uint32_t kMaxRects = 4096;
const uint32_t kVifDirect = 0x50; /* the command byte of the fourth code of a packet */
const uint32_t kGifImage = 2;     /* the data format field of the tag */

uint32_t u16_at(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8);
}
uint32_t u32_at(const uint8_t *p) {
    return u16_at(p) | (u16_at(p + 2) << 16);
}

} // namespace

bool XtxFile::fail(const std::string &text) {
    error_ = text;
    rects_.clear();
    return false;
}

bool XtxFile::parse(const uint8_t *data, size_t size) {
    rects_.clear();
    error_.clear();
    if (size < kHeaderSize || data[0] != 'X' || data[1] != 'T' || data[2] != 'X' || data[3] != 0)
        return fail("not an XTX file");
    if (u32_at(data + 4) != size)
        return fail("the size in the header is not the size of the file");
    uint32_t count = u32_at(data + 8);
    uint64_t table = u32_at(data + 12);
    if (count > kMaxRects || table < kHeaderSize || table + static_cast<uint64_t>(count) * kEntrySize > size)
        return fail("the rectangle table is outside the file");
    rects_.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = data + table + static_cast<size_t>(i) * kEntrySize;
        XtxRect &r = rects_[i];
        std::string name = "rectangle " + std::to_string(i);
        r.width = u16_at(e);
        r.stored_buffer_width = u16_at(e + 2);
        r.buffer_width = r.stored_buffer_width ? r.stored_buffer_width : (r.width + 63) / 64;
        r.height = u16_at(e + 4);
        r.vram_offset = u32_at(e + 8);
        r.data_quadwords = u32_at(e + 12);
        r.data_offset = u32_at(e + 16);
        if (r.width == 0 || r.height == 0)
            return fail(name + " is empty");
        if (r.vram_offset % TextureMemory::kWordsPerBlock != 0)
            return fail(name + " does not start on a block of the memory");
        uint64_t packet_bytes = static_cast<uint64_t>(r.data_quadwords) * 16;
        uint64_t pixel_bytes = static_cast<uint64_t>(r.width) * r.height * 4;
        if (r.data_offset > size || packet_bytes > size - r.data_offset)
            return fail(name + " has its data outside the file");
        if (packet_bytes < kPacketHeaderSize + pixel_bytes)
            return fail(name + " has less data than its pixels need");
        const uint8_t *packet = data + r.data_offset;
        if (packet[15] != kVifDirect || ((u32_at(packet + 0x14) >> 26) & 3) != kGifImage)
            return fail(name + " does not start with an image transfer header");
        const uint8_t *pixels = packet + kPacketHeaderSize;
        r.pixels.resize(static_cast<size_t>(r.width) * r.height);
        for (size_t p = 0; p < r.pixels.size(); p++)
            r.pixels[p] = u32_at(pixels + p * 4);
    }
    return true;
}

bool XtxFile::load_into(TextureMemory &memory) const {
    bool all = true;
    for (const XtxRect &r : rects_)
        all &= memory.write_rect_ct32(r.vram_offset, r.buffer_width, r.width, r.height, r.pixels.data());
    return all;
}

} // namespace zgc
