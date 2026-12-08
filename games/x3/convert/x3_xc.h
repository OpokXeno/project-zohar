/* The Xc container of Episode III: the form of the game's packed and sectioned data files.
 *
 * Header, little endian:
 *
 *   +0x00 "Xc"        +0x02 u16 version   +0x04 u32 unpacked size   +0x08 u32 stored size
 *   +0x0C s16 section count               +0x0E u16 "Xp" when section names follow, else 0
 *   +0x10 0x30 bytes  the section names, each ending with a zero byte, only with "Xp"
 *
 * The payload follows the header: at 0x40 with names, at 0x10 without (the event packs). The
 * header and the stored size together are the length of the file. The version says how the
 * payload is stored:
 *
 *   0x0001  as it is
 *   0x0101  LZ with 12-bit distances: a copy is two bytes LLLLDDDD DDDDDDDD, length L + 3 and
 *   0x0201  distance D, and D = 0 ends the stream. No file of the discs uses these two
 *   0x0301  LZ with 16-bit distances: a copy is a byte n and a little-endian word d, length
 *           n + 1 and distance d + 1, and n = 0 ends the stream (the event packs)
 *   0x0401  LZ with both copy forms (the field maps): the flag bit after the bit of a copy
 *           selects the form, set for the two-byte copy with distance D + 1, clear for the
 *           three-byte copy of 0x0301
 *
 * In every LZ form a flag byte gives eight items from bit 7 down: a set bit a literal byte, a
 * clear bit a copy from the output already written, which may overlap itself.
 *
 * The decoder here is written from the description of the format and checks every bound: an
 * input that ends early, a copy before the start of the output, an output longer than the
 * header says, a stream that ends short of the unpacked size or does not end on its last byte.
 * A copy of 0x0401 announced by bit 0 of a flag byte has no bit left for its form. The game's
 * decoder reads the long form there and then loses its place: the end code is read as the game
 * reads it, any other copy there is refused (no file of the discs has one).
 *
 * The unpacked payload of a file with names starts with a table of one pair of words per section:
 * the offset of the section from the start of the payload and its size, 0 for an empty section. */
#ifndef ZOHAR_X3_XC_H
#define ZOHAR_X3_XC_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x3 {

const uint16_t kXcStored = 0x0001;
const uint16_t kXcLz12 = 0x0101;
const uint16_t kXcLz12B = 0x0201;
const uint16_t kXcLz16 = 0x0301;
const uint16_t kXcLzTwoForms = 0x0401;

const size_t kXcNamedHeaderSize = 0x40;
const size_t kXcShortHeaderSize = 0x10;

struct XcHeader {
    uint16_t version = 0;
    uint32_t unpacked_size = 0;
    uint32_t stored_size = 0;
    int16_t section_count = 0;
    bool named = false;       /* the tag "Xp" and the name area follow */
    size_t header_size = 0;   /* 0x40 with names, 0x10 without */
    std::vector<std::string> names;
};

struct XcSection {
    std::string name;
    uint32_t offset = 0; /* from the start of the payload */
    uint32_t size = 0;   /* 0 for an empty section */
};

/* True when the bytes start with the magic of the container. */
bool is_xc(const uint8_t *data, size_t size);

/* Reads the header. size may be larger than the container: the length the header states
 * (header_size + stored_size) must fit in it. False with the reason in why. */
bool xc_header(const uint8_t *data, size_t size, XcHeader &header, std::string &why);

/* The length of the container that starts at data, from its header, or 0 when the bytes are
 * no container that fits in size. */
size_t xc_length(const uint8_t *data, size_t size);

/* Unpacks the payload of a whole container into out (unpacked_size bytes). header receives the
 * header when given. False with the reason in why. */
bool xc_unpack(const uint8_t *data, size_t size, std::vector<uint8_t> &out, std::string &why,
               XcHeader *header = nullptr);

/* Unpacks one LZ stream of a version into out, which receives exactly unpacked_size bytes.
 * consumed receives the bytes of the stream read up to its end code. */
bool xc_decode_stream(uint16_t version, const uint8_t *stream, size_t size, size_t unpacked_size,
                      std::vector<uint8_t> &out, size_t &consumed, std::string &why);

/* The sections of an unpacked payload, by the names of the header. Checks that every section
 * lies inside the payload. */
bool xc_sections(const XcHeader &header, const uint8_t *payload, size_t size, std::vector<XcSection> &sections,
                 std::string &why);

} // namespace x3

#endif
