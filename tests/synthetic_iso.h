/* Builds a small ISO 9660 image in memory for the disc tests. */
#ifndef ZOHAR_SYNTHETIC_ISO_H
#define ZOHAR_SYNTHETIC_ISO_H

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace synthetic_iso {

const int kSector = 2048;

inline void put_u32_both(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = static_cast<uint8_t>(v >> (8 * i));
        p[7 - i] = static_cast<uint8_t>(v >> (8 * i));
    }
}

inline size_t put_record(uint8_t *p, const std::string &name, uint32_t lba, uint32_t size, bool dir) {
    size_t length = 33 + name.size();
    if (length & 1)
        length++;
    std::memset(p, 0, length);
    p[0] = static_cast<uint8_t>(length);
    put_u32_both(p + 2, lba);
    put_u32_both(p + 10, size);
    p[25] = dir ? 2 : 0;
    p[32] = static_cast<uint8_t>(name.size());
    std::memcpy(p + 33, name.data(), name.size());
    return length;
}

struct FileSpec {
    std::string name;
    std::vector<uint8_t> data;
};

/* Layout: descriptor at 16, root directory at 18, sub directory "DATA" at 19, files from 20.
 * Root files go in the root, sub files in DATA. */
inline std::vector<uint8_t> build(const std::vector<FileSpec> &root_files, const std::vector<FileSpec> &sub_files,
                                  const char *volume_id = "SYNTHETIC") {
    std::vector<uint8_t> image(20 * kSector, 0);
    uint32_t next = 20;
    auto place = [&](const FileSpec &f) {
        uint32_t lba = next;
        uint32_t sectors = static_cast<uint32_t>((f.data.size() + kSector - 1) / kSector);
        image.resize(static_cast<size_t>(next + sectors) * kSector, 0);
        if (!f.data.empty())
            std::memcpy(&image[static_cast<size_t>(lba) * kSector], f.data.data(), f.data.size());
        next += sectors;
        return lba;
    };
    std::vector<uint32_t> root_lbas, sub_lbas;
    for (const FileSpec &f : root_files)
        root_lbas.push_back(place(f));
    for (const FileSpec &f : sub_files)
        sub_lbas.push_back(place(f));

    uint8_t *root = &image[18 * kSector];
    size_t pos = 0;
    pos += put_record(root + pos, std::string(1, '\0'), 18, kSector, true);
    pos += put_record(root + pos, std::string(1, '\1'), 18, kSector, true);
    pos += put_record(root + pos, "DATA", 19, kSector, true);
    for (size_t i = 0; i < root_files.size(); i++)
        pos += put_record(root + pos, root_files[i].name + ";1", root_lbas[i],
                          static_cast<uint32_t>(root_files[i].data.size()), false);
    uint8_t *sub = &image[19 * kSector];
    pos = 0;
    pos += put_record(sub + pos, std::string(1, '\0'), 19, kSector, true);
    pos += put_record(sub + pos, std::string(1, '\1'), 18, kSector, true);
    for (size_t i = 0; i < sub_files.size(); i++)
        pos += put_record(sub + pos, sub_files[i].name + ";1", sub_lbas[i],
                          static_cast<uint32_t>(sub_files[i].data.size()), false);

    uint8_t *pvd = &image[16 * kSector];
    pvd[0] = 1;
    std::memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 1;
    std::memset(pvd + 40, ' ', 32);
    std::memcpy(pvd + 40, volume_id, std::strlen(volume_id));
    put_u32_both(pvd + 80, next);
    put_record(pvd + 156, std::string(1, '\0'), 18, kSector, true);
    uint8_t *term = &image[17 * kSector];
    term[0] = 255;
    std::memcpy(term + 1, "CD001", 5);
    return image;
}

inline std::vector<uint8_t> pattern(size_t size, uint32_t seed) {
    std::vector<uint8_t> data(size);
    uint32_t x = seed * 2654435761u + 1;
    for (size_t i = 0; i < size; i++) {
        x = x * 1664525u + 1013904223u;
        /* Runs of equal bytes make the data compressible. */
        data[i] = static_cast<uint8_t>((x >> 24) & ((i / 512) % 2 ? 0xFF : 0x03));
    }
    return data;
}

} // namespace synthetic_iso

#endif
