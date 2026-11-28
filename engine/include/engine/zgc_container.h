/* Container files that both games read as lists of members, split into their members and joined
 * back, for the mods that replace members one by one (zgame.h, ZGameModding). Two layouts:
 *
 *   An offset archive: a 32-bit word with the size of the offset table (four bytes per member),
 *   the offsets of members 1 to n (member 0 starts at 0) and the end of the last member, all
 *   counted from the data, which starts at a 64-byte boundary after the table. Episode I's scene
 *   archives may hold members packed (zgc_arx.h).
 *
 *   A chunk list, the effect files of both games: chunks with a 64-byte header whose first word
 *   is the size of the chunk, header included. Headers of kind 1 and 2 are stepped over by their
 *   64 bytes, kind 0 ends the list. Every other chunk is a member, header included.
 *
 * A split gives the members as the game takes them; a join of the members of a split gives the
 * file back byte for byte: a member equal to the one the split gave keeps its stored form. */
#ifndef ZOHAR_ZGC_CONTAINER_H
#define ZOHAR_ZGC_CONTAINER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

/* A member given to a join: its bytes. */
struct MemberBytes {
    const uint8_t *data = nullptr;
    size_t size = 0;
};

/* Where the data of an offset archive starts, after a table of table_size bytes: the readers of
 * the two games round it up in slightly different ways, which differ only for a table whose size
 * is a multiple of 64. */
enum class ArchiveDataStart {
    After64,     /* (table_size + 0x40) & ~0x3f */
    RoundUp64,   /* (table_size + 0x3f) & ~0x3f */
    After64Plus3 /* (table_size + 0x43) & ~0x3f */
};

struct ArchiveLayout {
    ArchiveDataStart start = ArchiveDataStart::After64;
    /* The game expands a member stored packed (zgc_arx.h) and reads one stored as it is. A split
     * gives such a member expanded, and a join stores a new member as it is. */
    bool packed_members = false;
    /* Every member is stored padded with zeros to a multiple of this many bytes. */
    size_t member_alignment = 64;
};

/* The start of the data of an offset archive whose table has table_size bytes. */
size_t archive_data_start(uint32_t table_size, ArchiveDataStart start);
/* The members of an offset archive. False, with the reason, when the table does not lie in the
 * file or a packed member does not expand. */
bool archive_split(const uint8_t *data, size_t size, const ArchiveLayout &layout,
                   std::vector<std::vector<uint8_t>> &members, std::string &error);
bool archive_join(const uint8_t *original, size_t size, const ArchiveLayout &layout,
                  const std::vector<MemberBytes> &members, std::vector<uint8_t> &out, std::string &error);

/* The offset of each member of a chunk list in the file: member n starts at offsets[n]. */
bool chunk_list_offsets(const uint8_t *data, size_t size, std::vector<size_t> &offsets, std::string &error);

/* The members of a chunk list. A new member is padded with zeros to a multiple of 64 bytes and its
 * first word becomes its size; the size in a file header (kind 1) that held the size of the file
 * becomes that of the new file. */
bool chunk_list_split(const uint8_t *data, size_t size, std::vector<std::vector<uint8_t>> &members, std::string &error);
bool chunk_list_join(const uint8_t *original, size_t size, const std::vector<MemberBytes> &members,
                     std::vector<uint8_t> &out, std::string &error);

} // namespace zgc

#endif
