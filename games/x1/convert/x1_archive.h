/* Episode I disc archives: the directory walker and data access across pieces.
 *
 * An archive group is a directory piece (XENOSAGA.n0) followed by data pieces
 * (XENOSAGA.n1 and up) that the game treats as one run of 2048-byte sectors. */
#ifndef ZOHAR_X1_ARCHIVE_H
#define ZOHAR_X1_ARCHIVE_H

#include "zohar/zd.h"

#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

struct ArchiveFile {
    std::string path;       /* full game path, for example data\font1.tex */
    uint32_t sector = 0;    /* from the start of the directory piece */
    uint32_t stored_size = 0;
    uint32_t unpacked_size = 0; /* equals stored_size when not packed */
    bool packed = false;
};

class ArchiveGroup {
  public:
    /* Opens group 0, 1 or 2 of a disc. Returns a ZError. */
    int open(ZdDisc *disc, int group);
    const std::vector<ArchiveFile> &files() const { return files_; }
    uint32_t directory_sectors() const { return directory_sectors_; }
    uint64_t total_sectors() const { return total_sectors_; }
    /* Reads stored bytes of a file. */
    int read(const ArchiveFile &file, uint64_t offset, void *out, size_t size) const;
    /* Hash of the directory sectors, part of the disc identification. */
    int directory_hash(uint8_t out[16]) const;

  private:
    struct Piece {
        ZdExtent extent;
        uint64_t first_sector;
    };
    int read_bytes(uint64_t position, void *out, size_t size) const;
    int parse_directory(const std::vector<uint8_t> &directory);

    ZdDisc *disc_ = nullptr;
    std::vector<Piece> pieces_;
    std::vector<ArchiveFile> files_;
    uint32_t directory_sectors_ = 0;
    uint64_t total_sectors_ = 0;
};

} // namespace x1

#endif
