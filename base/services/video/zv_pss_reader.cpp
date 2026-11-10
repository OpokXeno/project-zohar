/* Reader of the program stream packs of the games' movies. */
#include "zv_pss_reader.h"

#include <algorithm>
#include <cstring>

namespace zv_pss {

namespace {

constexpr uint8_t kCodePackStart = 0xBA, kCodeProgramEnd = 0xB9;

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

/* The 33-bit time stamp of a PES header: 3, 15 and 15 bits, each followed by a marker bit. */
int64_t time_stamp(const uint8_t *p) {
    return static_cast<int64_t>(p[0] >> 1 & 7) << 30 | static_cast<int64_t>(p[1]) << 22 |
           static_cast<int64_t>(p[2] >> 1) << 15 | static_cast<int64_t>(p[3]) << 7 | static_cast<int64_t>(p[4] >> 1);
}

} // namespace

PackReader::PackReader(ZfsFile *file) : file_(file), file_size_(zfs_size(file)) {}

void PackReader::rewind() {
    next_pack_offset_ = 0;
    pack_offset_ = 0;
    pack_bytes_ = 0;
    cursor_ = 0;
    ended_ = false;
}

int PackReader::load_pack() {
    int64_t left = file_size_ - next_pack_offset_;
    if (left <= 0)
        return 0;
    int bytes = static_cast<int>(std::min<int64_t>(left, kPackSize));
    int result = zfs_read(file_, next_pack_offset_, pack_, bytes);
    if (result != Z_OK)
        return result;
    pack_offset_ = next_pack_offset_;
    next_pack_offset_ += bytes;
    pack_bytes_ = bytes;
    cursor_ = 0;
    return 1;
}

int PackReader::next(Packet *out, unsigned wanted) {
    for (;;) {
        if (ended_)
            return 0;
        if (cursor_ + 4 > pack_bytes_) {
            /* The few bytes that may be left cannot hold a start code. */
            skipped_ += pack_bytes_ - cursor_;
            int loaded = load_pack();
            if (loaded <= 0) {
                ended_ = true;
                return loaded;
            }
            continue;
        }
        const uint8_t *p = pack_ + cursor_;
        int left = pack_bytes_ - cursor_;
        if (p[0] != 0 || p[1] != 0 || p[2] != 1 || p[3] < kCodeProgramEnd) {
            /* Not at a system start code: stuffing or damage. Look for the next one. */
            cursor_++;
            skipped_++;
            continue;
        }
        uint8_t code = p[3];
        if (code == kCodeProgramEnd) {
            ended_ = true;
            return 0;
        }
        if (code == kCodePackStart) {
            /* An MPEG-2 pack header is 14 bytes plus its stuffing, an MPEG-1 one is 12 bytes. */
            int length = 12;
            if (left >= 14 && (p[4] & 0xC0) == 0x40)
                length = 14 + (p[13] & 7);
            cursor_ += std::min(length, left);
            continue;
        }
        /* Everything else carries a 16-bit length of what follows it: the system header, the
         * padding stream and the PES packets. */
        if (left < 6) {
            skipped_ += left;
            cursor_ = pack_bytes_;
            continue;
        }
        int length = p[4] << 8 | p[5];
        int end = 6 + length;
        bool video = code >= kStreamVideoFirst && code <= kStreamVideoLast;
        /* A video packet may leave its length open. It then runs to the end of the pack. */
        if (end > left || (video && length == 0))
            end = left;
        int64_t offset = pack_offset_ + cursor_;
        cursor_ += end;
        bool take = (video && (wanted & kWantVideo)) || (code == kStreamPrivate1 && (wanted & kWantPrivate1));
        if (!take)
            continue;
        /* The MPEG-2 PES header: two flag bytes and the length of the optional fields. */
        if (end < 9 || (p[6] & 0xC0) != 0x80)
            continue;
        int header = 9 + p[8];
        if (header > end)
            continue;
        out->stream_id = code;
        out->data = p + header;
        out->size = end - header;
        out->pts = out->dts = -1;
        if ((p[7] & 0x80) && p[8] >= 5)
            out->pts = time_stamp(p + 9);
        if ((p[7] & 0xC0) == 0xC0 && p[8] >= 10)
            out->dts = time_stamp(p + 14);
        out->file_offset = offset;
        return 1;
    }
}

int parse_sound_header(const uint8_t *payload, int size, SoundHeader *out) {
    /* "SShd", the size of the rest of the header, the header, "SSbd", the size of the body. */
    if (size < 8 || std::memcmp(payload, "SShd", 4) != 0)
        return -1;
    uint32_t header_size = le32(payload + 4);
    if (header_size < 24 || header_size > static_cast<uint32_t>(size) - 8 ||
        static_cast<uint32_t>(size) - 8 - header_size < 8)
        return -1;
    const uint8_t *h = payload + 8;
    out->format = le32(h);
    out->sample_rate = le32(h + 4);
    out->channels = le32(h + 8);
    out->interleave = le32(h + 12);
    out->loop_start = static_cast<int32_t>(le32(h + 16));
    out->loop_end = static_cast<int32_t>(le32(h + 20));
    const uint8_t *body = h + header_size;
    if (std::memcmp(body, "SSbd", 4) != 0)
        return -1;
    out->body_size = le32(body + 4);
    return static_cast<int>(8 + header_size + 8);
}

void AudioReader::rewind() {
    packs_.rewind();
    started_ = false;
    position_ = 0;
}

int AudioReader::next(const uint8_t **data, int *bytes, int64_t *position, int64_t *pts) {
    for (;;) {
        Packet packet;
        int result = packs_.next(&packet, kWantPrivate1);
        if (result <= 0)
            return result;
        /* The first four bytes of the payload name the stream inside private stream 1. */
        if (packet.size < 4 || std::memcmp(packet.data, kAudioTag, 4) != 0)
            continue;
        const uint8_t *body = packet.data + 4;
        int size = packet.size - 4;
        if (!started_) {
            SoundHeader header;
            int skip = parse_sound_header(body, size, &header);
            if (skip < 0)
                return Z_ERROR_FORMAT;
            header_ = header;
            has_header_ = true;
            started_ = true;
            first_pts_ = packet.pts;
            body += skip;
            size -= skip;
        }
        if (size == 0)
            continue;
        *data = body;
        *bytes = size;
        *position = position_;
        *pts = packet.pts;
        position_ += size;
        return 1;
    }
}

} // namespace zv_pss
