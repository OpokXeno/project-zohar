#include "engine/zgc_container.h"

#include "engine/zgc_arx.h"

#include <cstring>
#include <utility>

namespace zgc {

namespace {

uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

void put_u32(uint8_t *p, uint32_t value) {
    p[0] = static_cast<uint8_t>(value);
    p[1] = static_cast<uint8_t>(value >> 8);
    p[2] = static_cast<uint8_t>(value >> 16);
    p[3] = static_cast<uint8_t>(value >> 24);
}

bool same(const MemberBytes &a, const std::vector<uint8_t> &b) {
    return a.size == b.size() && (a.size == 0 || std::memcmp(a.data, b.data(), a.size) == 0);
}

/* An offset archive's members as they are stored: where each lies in the file. */
struct StoredArchive {
    size_t data = 0;
    uint32_t count = 0;
    std::vector<size_t> begin, end; /* in the file */
};

bool archive_spans(const uint8_t *data, size_t size, const ArchiveLayout &layout, StoredArchive &out,
                   std::string &error) {
    if (size < 8) {
        error = "the file is too short for an offset table";
        return false;
    }
    const uint32_t table = get_u32(data);
    out.count = table >> 2;
    if (out.count == 0 || table > size - 4) {
        error = "the offset table does not lie in the file";
        return false;
    }
    out.data = archive_data_start(table, layout.start);
    if (out.data > size) {
        error = "the offset table does not lie in the file";
        return false;
    }
    for (uint32_t n = 0; n < out.count; n++) {
        const uint64_t begin = n == 0 ? 0 : get_u32(data + static_cast<size_t>(n) * 4);
        const uint64_t end = get_u32(data + static_cast<size_t>(n + 1) * 4);
        if (end < begin || out.data + end > size) {
            error = "member " + std::to_string(n) + " does not lie in the file";
            return false;
        }
        out.begin.push_back(out.data + static_cast<size_t>(begin));
        out.end.push_back(out.data + static_cast<size_t>(end));
    }
    return true;
}

/* A chunk list's pieces in file order: a member, or bytes kept as they are. */
struct ChunkPiece {
    size_t offset = 0, size = 0;
    bool member = false;
};

bool chunk_pieces(const uint8_t *data, size_t size, std::vector<ChunkPiece> &pieces, std::string &error) {
    const size_t kHeader = 0x40;
    size_t at = 0;
    while (size >= kHeader && at <= size - kHeader) {
        const uint32_t byte_size = get_u32(data + at);
        const uint32_t kind = static_cast<uint32_t>(data[at + 8]) | static_cast<uint32_t>(data[at + 9]) << 8;
        if (kind == 0) {
            pieces.push_back({at, size - at, false}); /* the end chunk and whatever follows it */
            return true;
        }
        if (kind == 1 || kind == 2) {
            pieces.push_back({at, kHeader, false});
            at += kHeader;
            continue;
        }
        if (kind > 10 || byte_size < kHeader || byte_size > size - at) {
            error = "the chunk at " + std::to_string(at) + " does not lie in the file";
            return false;
        }
        pieces.push_back({at, byte_size, true});
        at += byte_size;
    }
    error = "the chunk list has no end chunk";
    return false;
}

} // namespace

size_t archive_data_start(uint32_t table_size, ArchiveDataStart start) {
    const uint64_t t = table_size;
    switch (start) {
    case ArchiveDataStart::RoundUp64: return static_cast<size_t>((t + 0x3f) & ~uint64_t(0x3f));
    case ArchiveDataStart::After64Plus3: return static_cast<size_t>((t + 0x43) & ~uint64_t(0x3f));
    case ArchiveDataStart::After64: break;
    }
    return static_cast<size_t>((t + 0x40) & ~uint64_t(0x3f));
}

bool archive_split(const uint8_t *data, size_t size, const ArchiveLayout &layout,
                   std::vector<std::vector<uint8_t>> &members, std::string &error) {
    StoredArchive stored;
    if (!archive_spans(data, size, layout, stored, error))
        return false;
    members.clear();
    for (uint32_t n = 0; n < stored.count; n++) {
        const uint8_t *source = data + stored.begin[n];
        const size_t length = stored.end[n] - stored.begin[n];
        std::vector<uint8_t> member;
        if (layout.packed_members && arx_is_packed(source, length)) {
            if (!arx_expand(source, length, member)) {
                error = "member " + std::to_string(n) + " is packed and does not expand";
                return false;
            }
        } else {
            member.assign(source, source + length);
        }
        members.push_back(std::move(member));
    }
    return true;
}

bool archive_join(const uint8_t *original, size_t size, const ArchiveLayout &layout,
                  const std::vector<MemberBytes> &members, std::vector<uint8_t> &out, std::string &error) {
    StoredArchive stored;
    std::vector<std::vector<uint8_t>> taken;
    if (!archive_spans(original, size, layout, stored, error) || !archive_split(original, size, layout, taken, error))
        return false;
    if (members.size() != stored.count) {
        error = "the archive has " + std::to_string(stored.count) + " members, not " + std::to_string(members.size());
        return false;
    }
    const size_t alignment = layout.member_alignment ? layout.member_alignment : 1;
    out.assign(original, original + stored.data);
    for (uint32_t n = 0; n < stored.count; n++) {
        const size_t begin = out.size() - stored.data;
        if (begin > 0xFFFFFFFFu) {
            error = "the archive grows past 4 GiB";
            return false;
        }
        if (n > 0)
            put_u32(out.data() + static_cast<size_t>(n) * 4, static_cast<uint32_t>(begin));
        if (same(members[n], taken[n])) {
            out.insert(out.end(), original + stored.begin[n], original + stored.end[n]);
        } else {
            out.insert(out.end(), members[n].data, members[n].data + members[n].size);
            out.resize(stored.data + (out.size() - stored.data + alignment - 1) / alignment * alignment, 0);
        }
    }
    const size_t end = out.size() - stored.data;
    if (end > 0xFFFFFFFFu) {
        error = "the archive grows past 4 GiB";
        return false;
    }
    put_u32(out.data() + static_cast<size_t>(stored.count) * 4, static_cast<uint32_t>(end));
    /* Whatever followed the last member stays behind it. */
    out.insert(out.end(), original + stored.end[stored.count - 1], original + size);
    return true;
}

bool chunk_list_split(const uint8_t *data, size_t size, std::vector<std::vector<uint8_t>> &members,
                      std::string &error) {
    std::vector<ChunkPiece> pieces;
    if (!chunk_pieces(data, size, pieces, error))
        return false;
    members.clear();
    for (const ChunkPiece &p : pieces)
        if (p.member)
            members.emplace_back(data + p.offset, data + p.offset + p.size);
    return true;
}

bool chunk_list_offsets(const uint8_t *data, size_t size, std::vector<size_t> &offsets, std::string &error) {
    std::vector<ChunkPiece> pieces;
    if (!chunk_pieces(data, size, pieces, error))
        return false;
    offsets.clear();
    for (const ChunkPiece &p : pieces)
        if (p.member)
            offsets.push_back(p.offset);
    return true;
}

bool chunk_list_join(const uint8_t *original, size_t size, const std::vector<MemberBytes> &members,
                     std::vector<uint8_t> &out, std::string &error) {
    std::vector<ChunkPiece> pieces;
    if (!chunk_pieces(original, size, pieces, error))
        return false;
    size_t count = 0;
    for (const ChunkPiece &p : pieces)
        count += p.member ? 1 : 0;
    if (members.size() != count) {
        error = "the file has " + std::to_string(count) + " chunks, not " + std::to_string(members.size());
        return false;
    }
    out.clear();
    size_t n = 0;
    std::vector<size_t> file_headers; /* where the kind 1 headers went */
    for (const ChunkPiece &p : pieces) {
        if (!p.member) {
            if (original[p.offset + 8] == 1 && original[p.offset + 9] == 0)
                file_headers.push_back(out.size());
            out.insert(out.end(), original + p.offset, original + p.offset + p.size);
            continue;
        }
        const MemberBytes &m = members[n++];
        if (m.size == p.size && std::memcmp(m.data, original + p.offset, p.size) == 0) {
            out.insert(out.end(), original + p.offset, original + p.offset + p.size);
            continue;
        }
        const uint32_t kind =
            m.size >= 10 ? (static_cast<uint32_t>(m.data[8]) | static_cast<uint32_t>(m.data[9]) << 8) : 0;
        if (m.size < 0x40 || kind == 0 || kind == 1 || kind == 2 || kind > 10) {
            error = "chunk " + std::to_string(n - 1) + " has no chunk header of a kind the file can hold";
            return false;
        }
        const size_t at = out.size();
        out.insert(out.end(), m.data, m.data + m.size);
        out.resize(at + (m.size + 0x3f) / 0x40 * 0x40, 0);
        if (out.size() - at > 0xFFFFFFFFu) {
            error = "chunk " + std::to_string(n - 1) + " is larger than 4 GiB";
            return false;
        }
        put_u32(out.data() + at, static_cast<uint32_t>(out.size() - at));
    }
    /* The file header holds the size of the file. */
    for (size_t at : file_headers)
        if (get_u32(out.data() + at) == size && out.size() <= 0xFFFFFFFFu)
            put_u32(out.data() + at, static_cast<uint32_t>(out.size()));
    return true;
}

} // namespace zgc
