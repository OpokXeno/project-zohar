/* Reader of the program stream packs of the games' movies.
 *
 * Written from the MPEG-2 systems standard (ISO/IEC 13818-1) and the format notes of the
 * game: every pack is 16,384 bytes, starts with a pack header and holds whole PES packets.
 * The file ends with the program end code after the last pack. */
#ifndef ZOHAR_ZV_PSS_READER_H
#define ZOHAR_ZV_PSS_READER_H

#include "zohar/zfs.h"

#include <cstdint>

namespace zv_pss {

constexpr int kPackSize = 16384;
constexpr uint8_t kStreamPrivate1 = 0xBD;
constexpr uint8_t kStreamVideoFirst = 0xE0, kStreamVideoLast = 0xEF;
constexpr uint8_t kAudioTag[4] = {0xFF, 0xA1, 0x00, 0x00}; /* ADPCM, channel 0 */

/* The payload of one PES packet. */
struct Packet {
    uint8_t stream_id = 0;
    const uint8_t *data = nullptr; /* points into the reader, valid until the next call */
    int size = 0;
    int64_t pts = -1, dts = -1; /* 90 kHz ticks, -1 when the packet has none */
    int64_t file_offset = 0;    /* of the packet's start code */
};

enum : unsigned { kWantVideo = 1u << 0, kWantPrivate1 = 1u << 1 };

/* Walks the packs of one file. Several readers may share a file: each keeps its own place. */
class PackReader {
  public:
    explicit PackReader(ZfsFile *file);
    /* The next packet of a wanted kind. 1: a packet. 0: the end of the stream.
     * A negative ZError when the file cannot be read. */
    int next(Packet *out, unsigned wanted);
    void rewind();
    /* Bytes that were skipped because they did not belong to any packet. */
    int64_t skipped_bytes() const { return skipped_; }

  private:
    int load_pack();

    ZfsFile *file_;
    int64_t file_size_;
    int64_t next_pack_offset_ = 0;
    int64_t pack_offset_ = 0;
    int pack_bytes_ = 0;
    int cursor_ = 0;
    bool ended_ = false;
    int64_t skipped_ = 0;
    uint8_t pack_[kPackSize];
};

/* The sound header in front of the sound body, in the first audio packet. */
struct SoundHeader {
    uint32_t format = 0, sample_rate = 0, channels = 0, interleave = 0;
    int32_t loop_start = -1, loop_end = -1;
    uint32_t body_size = 0;
};

/* Reads the sound header at the start of the first audio payload, after the stream tag.
 * Returns the number of payload bytes in front of the sound body, or -1 when the payload
 * does not start with the two headers. */
int parse_sound_header(const uint8_t *payload, int size, SoundHeader *out);

/* The sound body of a movie in file order, one audio packet at a time. */
class AudioReader {
  public:
    explicit AudioReader(ZfsFile *file) : packs_(file) {}
    /* 1: a block of the body. 0: the end. Negative: a ZError. */
    int next(const uint8_t **data, int *bytes, int64_t *position, int64_t *pts);
    void rewind();
    bool has_header() const { return has_header_; }
    const SoundHeader &header() const { return header_; }
    int64_t first_pts() const { return first_pts_; }

  private:
    PackReader packs_;
    SoundHeader header_;
    bool has_header_ = false;
    bool started_ = false;
    int64_t position_ = 0;
    int64_t first_pts_ = -1;
};

} // namespace zv_pss

#endif
