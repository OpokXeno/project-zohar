#include "x1_lex.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace x1 {

namespace {

const int32_t kMaxCount = 65536; /* parts, joints and blocks of a file */
const char kTrailer[16] = {'M', 'a', 'g', 'i', 'c', 'C', 'a', 'r', 'p', 'e', 't', 'C', 'o', 'm', 'e', 0};

/* Commands of the vertex interface that the streams use. */
const uint32_t kVifNop = 0x00, kVifStcycl = 0x01, kVifMscnt = 0x17, kVifStmask = 0x20;

/* The input buffer is addressed with 10 bits. */
const uint32_t kBufferQuadwords = 1024;
/* Addresses of the vertex program's memory that the short material form patches, and the
 * base of the joint matrices that a joint reference counts from. */
const uint32_t kAddressMaterialColor = 0x3C8, kAddressSecondColor = 0x3CA, kAddressMaterialTag = 0x3F0;
const uint32_t kAddressJointBase = 0x2DC;

const uint32_t kNormalTableSize = 114, kNormalIndexNone = 255;

uint32_t u16_at(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8);
}
uint32_t u32_at(const uint8_t *p) {
    return u16_at(p) | (u16_at(p + 2) << 16);
}
uint64_t u64_at(const uint8_t *p) {
    return u32_at(p) | (static_cast<uint64_t>(u32_at(p + 4)) << 32);
}
float as_float(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}
float f32_at(const uint8_t *p) {
    return as_float(u32_at(p));
}
void floats_at(const uint8_t *p, float *out, size_t count) {
    for (size_t i = 0; i < count; i++)
        out[i] = f32_at(p + i * 4);
}
/* Copies a fixed-size name field and ends it. */
template <size_t N> void name_at(const uint8_t *p, size_t field, char (&out)[N]) {
    size_t n = field < N - 1 ? field : N - 1;
    std::memcpy(out, p, n);
    out[n] = 0;
}
std::string hex(uint64_t v) {
    char text[32];
    std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(v));
    return text;
}

/* The model of the vertex program's input buffer for one batch. Each lane remembers whether
 * the batch wrote it and with which unpack format. */
struct InputBuffer {
    uint32_t value[kBufferQuadwords][4];
    uint8_t written[kBufferQuadwords]; /* one bit per lane */
    uint8_t format[kBufferQuadwords][4];
    uint8_t consumed[kBufferQuadwords];
    std::vector<uint16_t> touched;
    uint32_t unpack_count = 0;
    uint32_t first_unpack_count = 0; /* quadwords of the batch's first unpack */

    InputBuffer() {
        std::memset(written, 0, sizeof(written));
        std::memset(consumed, 0, sizeof(consumed));
    }
    void clear() {
        for (uint16_t a : touched) {
            written[a] = 0;
            consumed[a] = 0;
        }
        touched.clear();
        unpack_count = 0;
        first_unpack_count = 0;
    }
    /* True when every quadword of the range has all the lanes of the mask written. */
    bool has(uint32_t first, uint32_t count, uint32_t lanes) const {
        if (first + count > kBufferQuadwords)
            return false;
        for (uint32_t a = first; a < first + count; a++)
            if ((written[a] & lanes) != lanes)
                return false;
        return true;
    }
    /* True when no quadword of the range has any lane of the mask written. */
    bool lacks(uint32_t first, uint32_t count, uint32_t lanes) const {
        for (uint32_t a = first; a < first + count && a < kBufferQuadwords; a++)
            if (written[a] & lanes)
                return false;
        return true;
    }
    void consume(uint32_t first, uint32_t count) {
        for (uint32_t a = first; a < first + count && a < kBufferQuadwords; a++)
            consumed[a] = 1;
    }
    float f(uint32_t a, uint32_t lane) const { return as_float(value[a][lane]); }
    uint64_t lo(uint32_t a) const { return value[a][0] | (static_cast<uint64_t>(value[a][1]) << 32); }
    uint64_t hi(uint32_t a) const { return value[a][2] | (static_cast<uint64_t>(value[a][3]) << 32); }
};

/* Format byte of a lane: the low five bits of the unpack command and the unsigned bit. */
const uint8_t kFormatUnsigned = 0x20;
bool format_is_32bit(uint8_t format) {
    return (format & 3) == 0;
}

} // namespace

LexTex0 lex_decode_tex0(uint64_t v) {
    LexTex0 t;
    t.tbp0 = v & 0x3FFF;
    t.tbw = (v >> 14) & 0x3F;
    t.psm = (v >> 20) & 0x3F;
    t.tw = (v >> 26) & 0xF;
    t.th = (v >> 30) & 0xF;
    t.tcc = (v >> 34) & 1;
    t.tfx = (v >> 35) & 3;
    t.cbp = (v >> 37) & 0x3FFF;
    t.cpsm = (v >> 51) & 0xF;
    t.csm = (v >> 55) & 1;
    t.csa = (v >> 56) & 0x1F;
    t.cld = (v >> 61) & 7;
    return t;
}

uint64_t lex_encode_tex0(const LexTex0 &t) {
    return static_cast<uint64_t>(t.tbp0 & 0x3FFF) | static_cast<uint64_t>(t.tbw & 0x3F) << 14 |
           static_cast<uint64_t>(t.psm & 0x3F) << 20 | static_cast<uint64_t>(t.tw & 0xF) << 26 |
           static_cast<uint64_t>(t.th & 0xF) << 30 | static_cast<uint64_t>(t.tcc & 1) << 34 |
           static_cast<uint64_t>(t.tfx & 3) << 35 | static_cast<uint64_t>(t.cbp & 0x3FFF) << 37 |
           static_cast<uint64_t>(t.cpsm & 0xF) << 51 | static_cast<uint64_t>(t.csm & 1) << 55 |
           static_cast<uint64_t>(t.csa & 0x1F) << 56 | static_cast<uint64_t>(t.cld & 7) << 61;
}

LexClamp lex_decode_clamp(uint64_t v) {
    LexClamp c;
    c.wms = v & 3;
    c.wmt = (v >> 2) & 3;
    c.minu = (v >> 4) & 0x3FF;
    c.maxu = (v >> 14) & 0x3FF;
    c.minv = (v >> 24) & 0x3FF;
    c.maxv = (v >> 34) & 0x3FF;
    return c;
}

uint64_t lex_encode_clamp(const LexClamp &c) {
    return static_cast<uint64_t>(c.wms & 3) | static_cast<uint64_t>(c.wmt & 3) << 2 |
           static_cast<uint64_t>(c.minu & 0x3FF) << 4 | static_cast<uint64_t>(c.maxu & 0x3FF) << 14 |
           static_cast<uint64_t>(c.minv & 0x3FF) << 24 | static_cast<uint64_t>(c.maxv & 0x3FF) << 34;
}

void LexStreamCounts::add(const LexStreamCounts &other) {
    nop += other.nop;
    stcycl += other.stcycl;
    stmask += other.stmask;
    mscnt += other.mscnt;
    unpack += other.unpack;
    for (int i = 0; i < 32; i++)
        unpack_format[i] += other.unpack_format[i];
}

std::string lex_unpack_name(uint32_t format) {
    static const char *const kElements[4] = {"S", "V2", "V3", "V4"};
    static const char *const kWidths[4] = {"32", "16", "8", "5"};
    std::string name = std::string(kElements[(format >> 2) & 3]) + "-" + kWidths[format & 3];
    if (format & 0x10)
        name += " masked";
    return name;
}

bool LexFile::fail(const std::string &text) {
    error_ = text;
    blocks_.clear();
    matrices_.clear();
    return false;
}

void LexFile::note(const char *kind, int block, const std::string &text) {
    note_counts_[kind]++;
    if (notes_.size() < kMaxStoredNotes)
        notes_.push_back({kind, block, text});
}

bool LexFile::parse(const uint8_t *data, size_t size) {
    header_ = LexHeader();
    block_offsets_.clear();
    matrices_.clear();
    blocks_.clear();
    sphere_table_.clear();
    embedded_name_.clear();
    embedded_images_.clear();
    has_trailer_ = false;
    error_.clear();
    notes_.clear();
    note_counts_.clear();

    if (size < kLexHeaderSize || data[0] != 'l' || data[1] != 'e' || data[2] != 'x' || data[3] != 0)
        return fail("not a LEX file");
    if (size > 0x7FFFFFFFu)
        return fail("the file is too large");
    LexHeader &h = header_;
    h.timestamp = u32_at(data + 0x04);
    h.converter_version = f32_at(data + 0x08);
    h.word_0c = u32_at(data + 0x0C);
    name_at(data + 0x10, 32, h.name);
    name_at(data + 0x30, 15, h.artist);
    h.trailer_flag = data[0x3F];
    h.part_count = static_cast<int32_t>(u32_at(data + 0x40));
    h.block_count = static_cast<int32_t>(u32_at(data + 0x44));
    h.joint_count = static_cast<int32_t>(u32_at(data + 0x48));
    h.triangle_count = u32_at(data + 0x4C);
    for (int i = 0; i < 4; i++)
        h.matrix_offset[i] = u32_at(data + 0x50 + i * 4);
    h.geometry_table_offset = u32_at(data + 0x60);
    h.texture_set_offset = u32_at(data + 0x6C);
    floats_at(data + 0x70, h.box_max, 4);
    floats_at(data + 0x80, h.box_min, 4);
    floats_at(data + 0x90, h.sphere, 4);
    h.sphere_table_offset = u32_at(data + 0xA0);

    if (h.part_count < 0 || h.part_count > kMaxCount || h.joint_count < 0 || h.joint_count > kMaxCount)
        return fail("the part or joint count is out of range");
    if (h.block_count < 1 || h.block_count > kMaxCount)
        return fail("the block count is out of range");
    uint64_t table_end = kLexHeaderSize + static_cast<uint64_t>(h.block_count) * 4;
    if (table_end > size)
        return fail("the block offset table is outside the file");

    if (h.word_0c != 0)
        note("header-field", -1, "+0x0C is " + hex(h.word_0c));
    if (h.geometry_table_offset != h.matrix_offset[0])
        note("header-field", -1, "the geometry table offset differs from the matrix table offset");
    for (size_t at : {size_t{0x64}, size_t{0x68}, size_t{0xA4}, size_t{0xA8}, size_t{0xAC}})
        if (u32_at(data + at) != 0)
            note("header-field", -1, "+" + hex(at) + " is " + hex(u32_at(data + at)));

    /* The parts of the file, to check afterwards that they cover it without gaps. */
    struct Region {
        uint64_t start, end;
        const char *what;
    };
    std::vector<Region> regions;

    /* The four matrix arrays. */
    const uint32_t matrix_counts[4] = {static_cast<uint32_t>(h.part_count), static_cast<uint32_t>(h.part_count),
                                       static_cast<uint32_t>(h.joint_count), static_cast<uint32_t>(h.joint_count)};
    static const char *const kArrayNames[4] = {"matrix array A", "matrix array B", "matrix array C", "matrix array D"};
    for (int a = 0; a < 4; a++) {
        uint64_t start = h.matrix_offset[a];
        uint64_t bytes = static_cast<uint64_t>(matrix_counts[a]) * kLexMatrixSize;
        if (bytes == 0)
            continue;
        if (start < table_end || start > size || bytes > size - start)
            return fail(std::string(kArrayNames[a]) + " is outside the file");
        if (start % 4 != 0)
            return fail(std::string(kArrayNames[a]) + " is not aligned");
        regions.push_back({start, start + bytes, kArrayNames[a]});
    }
    for (int a = 0; a < 4; a++) {
        size_t count = static_cast<size_t>(matrix_counts[a]) * 16;
        size_t at = matrices_.size();
        matrices_.resize(at + count);
        if (count)
            floats_at(data + h.matrix_offset[a], matrices_.data() + at, count);
    }

    /* The header and its offset table, with the zero padding up to the first matrix. */
    uint64_t header_end = table_end;
    {
        uint64_t padded = (table_end + 15) & ~uint64_t{15};
        if (padded <= size) {
            bool zero = true;
            for (uint64_t i = table_end; i < padded; i++)
                zero &= data[i] == 0;
            if (zero)
                header_end = padded;
        }
    }
    regions.push_back({0, header_end, "header"});

    /* The blocks. */
    block_offsets_.resize(static_cast<size_t>(h.block_count));
    blocks_.resize(static_cast<size_t>(h.block_count));
    uint64_t blocks_end = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(h.block_count); i++) {
        uint32_t offset = u32_at(data + kLexHeaderSize + i * 4);
        block_offsets_[i] = offset;
        if (offset < table_end || offset > size || size - offset < kLexBlockHeaderSize || offset % 4 != 0)
            return fail("block " + std::to_string(i) + " is outside the file");
        if (!parse_block(data, size, i))
            return false;
        const LexBlock &b = blocks_[i];
        uint64_t stream = static_cast<uint64_t>(offset) + static_cast<uint32_t>(b.data_offset);
        uint64_t stream_end = stream + static_cast<uint32_t>(b.data_size);
        if (stream == static_cast<uint64_t>(offset) + kLexBlockHeaderSize) {
            regions.push_back({offset, stream_end, "block"});
        } else {
            regions.push_back({offset, static_cast<uint64_t>(offset) + kLexBlockHeaderSize, "block header"});
            regions.push_back({stream, stream_end, "block stream"});
        }
        blocks_end = std::max(blocks_end, stream_end);
    }

    /* The block sphere table. */
    if (h.sphere_table_offset != 0) {
        uint64_t start = h.sphere_table_offset;
        uint64_t bytes = static_cast<uint64_t>(h.block_count) * 16;
        if (start < table_end || start > size || bytes > size - start || start % 4 != 0)
            return fail("the block sphere table is outside the file");
        sphere_table_.resize(static_cast<size_t>(h.block_count) * 4);
        floats_at(data + start, sphere_table_.data(), sphere_table_.size());
        regions.push_back({start, start + bytes, "block sphere table"});
        blocks_end = std::max(blocks_end, start + bytes);
    }

    /* The embedded texture set. */
    uint64_t set_end = 0;
    if (h.texture_set_offset != 0) {
        if (!parse_embedded_set(data, size, set_end))
            return false;
        regions.push_back({h.texture_set_offset, set_end, "embedded texture set"});
    }

    /* The trailer follows the blocks, or the embedded texture set in two files. */
    for (uint64_t at : {blocks_end, set_end}) {
        if (at != 0 && !has_trailer_ && at <= size && size - at >= sizeof(kTrailer) &&
            !std::memcmp(data + at, kTrailer, sizeof(kTrailer))) {
            has_trailer_ = true;
            regions.push_back({at, at + sizeof(kTrailer), "trailer"});
        }
    }
    if (has_trailer_ != (h.trailer_flag != 0))
        note("trailer", -1,
             has_trailer_ ? "a trailer without the flag at +0x3F" : "the flag at +0x3F without a trailer");

    std::sort(regions.begin(), regions.end(), [](const Region &a, const Region &b) { return a.start < b.start; });
    uint64_t cursor = 0;
    for (const Region &r : regions) {
        if (r.start > cursor)
            note("unexplained-bytes", -1,
                 std::to_string(r.start - cursor) + " bytes at " + hex(cursor) + " before the " + r.what);
        else if (r.start < cursor)
            note("overlap", -1, std::string("the ") + r.what + " at " + hex(r.start) + " overlaps the part before it");
        cursor = std::max(cursor, r.end);
    }
    if (cursor < size)
        note("unexplained-bytes", -1, std::to_string(size - cursor) + " bytes at " + hex(cursor) + " at the end");
    return true;
}

bool LexFile::parse_block(const uint8_t *data, size_t size, uint32_t index) {
    LexBlock &b = blocks_[index];
    uint32_t offset = block_offsets_[index];
    const uint8_t *p = data + offset;
    std::string name = "block " + std::to_string(index);
    b.file_offset = offset;
    name_at(p, 32, b.name);
    b.flags = u32_at(p + 0x20);
    b.data_offset = static_cast<int32_t>(u32_at(p + 0x24));
    b.data_size = static_cast<int32_t>(u32_at(p + 0x28));
    b.part_id = static_cast<int32_t>(u32_at(p + 0x2C));
    b.matrix_index_count = kLexMaxMatrixIndices;
    for (uint32_t i = 0; i < kLexMaxMatrixIndices; i++)
        b.matrix_indices[i] = static_cast<uint16_t>(u16_at(p + 0x30 + i * 2));
    for (uint32_t i = 0; i < kLexMaxMatrixIndices; i++) {
        if (b.matrix_indices[i] == 0) {
            b.matrix_index_count = i;
            break;
        }
    }
    floats_at(p + 0x70, b.box_max, 4);
    floats_at(p + 0x80, b.box_min, 4);
    floats_at(p + 0x90, b.sphere, 4);
    b.geometry_index = u32_at(p + 0xA0);
    b.vertex_index_offset = u32_at(p + 0xA4);
    b.vertex_index_count = u32_at(p + 0xA8);
    b.vertex_index_base = static_cast<uint16_t>(u16_at(p + 0xAC));
    b.gif_tag[0] = u64_at(p + 0xB0);
    b.gif_tag[1] = u64_at(p + 0xB8);
    b.prim = static_cast<uint32_t>(b.gif_tag[0] >> 47) & 0x7FF;
    b.material_flags = u32_at(p + 0xC0);
    b.alpha_scale = f32_at(p + 0xC4);
    b.word_c8 = u32_at(p + 0xC8);
    b.specular_exponent = u32_at(p + 0xCC);
    floats_at(p + 0xD0, b.color, 4);
    floats_at(p + 0xE0, b.reflection_window, 4);
    floats_at(p + 0xF0, b.second_color, 4);
    floats_at(p + 0x100, b.multiply_color, 4);
    floats_at(p + 0x110, b.uv_scroll, 4);
    b.tex0 = u64_at(p + 0x120);
    b.tex1 = u64_at(p + 0x128);
    b.clamp = u64_at(p + 0x130);
    b.reflection_tex0 = u64_at(p + 0x138);
    b.reflection_tex1 = u64_at(p + 0x140);
    b.reflection_clamp = u64_at(p + 0x148);
    name_at(p + 0x150, 28, b.group_name);
    std::memcpy(b.shape_bytes, p + 0x16C, 4);
    name_at(p + 0x170, 32, b.material_name);

    if (b.data_offset < static_cast<int32_t>(kLexBlockHeaderSize) || b.data_size < 0 || b.data_size % 4 != 0 ||
        b.data_offset % 4 != 0)
        return fail(name + " has a bad stream offset or size");
    uint64_t stream = static_cast<uint64_t>(offset) + static_cast<uint32_t>(b.data_offset);
    if (stream > size || static_cast<uint32_t>(b.data_size) > size - stream)
        return fail(name + " has its stream outside the file");

    bool is_map = (b.material_flags & kLexMaterialMapLayout) != 0;
    bool is_float = (b.material_flags & kLexMaterialFloatLayout) != 0;
    if (is_map == is_float)
        return fail(name + " does not select exactly one vertex layout (material flags " + hex(b.material_flags) + ")");
    b.layout = is_map ? kLexLayoutMap : kLexLayoutFloat;

    /* Values that the retail files never vary. A different value is not an error, but nothing
     * is known about what it would mean. */
    if (b.data_offset != static_cast<int32_t>(kLexBlockHeaderSize))
        note("block-field", static_cast<int>(index), "the stream does not follow the header");
    if (b.flags & ~(0x7u | kLexBlockBothSides | kLexBlockNoExtended))
        note("block-flags", static_cast<int>(index), "flags " + hex(b.flags));
    if ((b.flags & kLexBlockSkinned) == 0 && (b.flags & (kLexBlockOneJoint | kLexBlockTwoJoints | kLexBlockBothSides)))
        note("block-flags", static_cast<int>(index), "flags " + hex(b.flags) + " without the skin bit");
    if ((b.flags & kLexBlockOneJoint) && (b.flags & kLexBlockTwoJoints))
        note("block-flags", static_cast<int>(index), "both joint count bits");
    if (b.material_flags & ~0x7BBFFu)
        note("material-flags", static_cast<int>(index), "material flags " + hex(b.material_flags));
    if (b.matrix_index_count == kLexMaxMatrixIndices)
        note("matrix-indices", static_cast<int>(index), "no terminator in the matrix index list");
    if (b.matrix_index_count == 0 || b.matrix_indices[0] != static_cast<uint32_t>(b.part_id) + 1)
        note("matrix-indices", static_cast<int>(index), "the first matrix index is not the part");
    uint32_t matrix_total = 2 * static_cast<uint32_t>(header_.part_count + header_.joint_count);
    for (uint32_t i = 0; i < b.matrix_index_count; i++)
        if (b.matrix_indices[i] > matrix_total)
            note("matrix-indices", static_cast<int>(index),
                 "matrix index " + std::to_string(b.matrix_indices[i]) + " is outside the matrix table");
    if (b.part_id < 0 || b.part_id >= header_.part_count)
        note("block-field", static_cast<int>(index), "part " + std::to_string(b.part_id) + " does not exist");
    if (b.geometry_index != 0xFFFFFFFFu || b.vertex_index_offset != 0 || b.vertex_index_count != 0 ||
        b.vertex_index_base != 0 || u16_at(p + 0xAE) != 0)
        note("block-field", static_cast<int>(index), "the geometry table fields are used");
    if (b.word_c8 != 0)
        note("block-field", static_cast<int>(index), "+0xC8 is " + hex(b.word_c8));
    /* The tag of the strips: no loop count, end of packet, primitive given, three registers
     * (ST, RGBAQ, XYZF2), and a triangle strip with Gouraud shading with or without texture. */
    uint64_t tag_rest = b.gif_tag[0] & ~(uint64_t{0x7FF} << 47);
    if (tag_rest != 0x3000400000008000ull || b.gif_tag[1] != 0x412 || (b.prim != 0x1C && b.prim != 0x0C))
        note("gif-tag", static_cast<int>(index), "tag " + hex(b.gif_tag[0]) + " " + hex(b.gif_tag[1]));

    return parse_stream(data + stream, static_cast<size_t>(b.data_size), index);
}

bool LexFile::parse_stream(const uint8_t *stream, size_t size, uint32_t index) {
    LexBlock &b = blocks_[index];
    const int block = static_cast<int>(index);
    const std::string name = "block " + std::to_string(index) + " (" + b.name + ")";
    std::unique_ptr<InputBuffer> buffer(new InputBuffer());
    InputBuffer &buf = *buffer;

    const uint32_t skin_joints = !(b.flags & kLexBlockSkinned)    ? 0
                                 : (b.flags & kLexBlockOneJoint)  ? 1
                                 : (b.flags & kLexBlockTwoJoints) ? 2
                                                                  : 4;
    uint32_t mask = 0;
    bool cycle_set = false;
    size_t pos = 0, batch_start = 0;
    bool in_batch = false;

    auto at = [&](size_t offset) { return " at stream offset " + hex(offset); };

    while (pos < size) {
        if (size - pos < 4)
            return fail(name + ": the stream is cut inside a command");
        uint32_t code = u32_at(stream + pos);
        uint32_t command = code >> 24, count = (code >> 16) & 0xFF, immediate = code & 0xFFFF;
        size_t command_at = pos;
        pos += 4;
        if (command == kVifNop) {
            b.counts.nop++;
            if (in_batch)
                note("nop-inside-batch", block, "a padding command inside a batch" + at(command_at));
            continue;
        }
        if (!in_batch) {
            in_batch = true;
            batch_start = command_at;
        }
        if (command == kVifStcycl) {
            b.counts.stcycl++;
            if (immediate != 0x0101)
                return fail(name + ": write cycle " + hex(immediate) + " is not supported" + at(command_at));
            cycle_set = true;
            continue;
        }
        if (command == kVifStmask) {
            b.counts.stmask++;
            if (size - pos < 4)
                return fail(name + ": the stream is cut inside a mask command");
            mask = u32_at(stream + pos);
            pos += 4;
            continue;
        }
        if ((command & 0xE0) == 0x60) {
            uint32_t format = command & 0x1F;
            uint32_t elements = ((command >> 2) & 3) + 1, width_code = command & 3;
            bool masked = (command & 0x10) != 0;
            if (width_code == 3)
                return fail(name + ": unpack format " + lex_unpack_name(format) + " is not supported" + at(command_at));
            if (!cycle_set)
                return fail(name + ": an unpack before the write cycle is set" + at(command_at));
            if (!(immediate & 0x8000))
                return fail(name + ": an unpack with an absolute address" + at(command_at));
            if (immediate & 0x3C00)
                note("unpack-bits", block, "unpack immediate " + hex(immediate) + at(command_at));
            uint32_t bytes_each = 4u >> width_code;
            uint32_t quadwords = count ? count : 256;
            size_t bytes = (static_cast<size_t>(quadwords) * elements * bytes_each + 3) & ~size_t{3};
            if (size - pos < bytes)
                return fail(name + ": an unpack of " + std::to_string(quadwords) + " quadwords overruns the stream" +
                            at(command_at));
            uint32_t address = immediate & 0x3FF;
            bool is_unsigned = (immediate & 0x4000) != 0;
            if (address + quadwords > kBufferQuadwords)
                return fail(name + ": an unpack overruns the input buffer" + at(command_at));
            uint32_t lane_mask = 0; /* lanes this unpack writes */
            for (uint32_t lane = 0; lane < 4; lane++) {
                if (elements != 1 && lane >= elements)
                    continue; /* a lane the format does not define */
                uint32_t field = masked ? (mask >> (2 * lane)) & 3 : 0;
                if (field == 3)
                    continue; /* write protected */
                if (field != 0)
                    return fail(name + ": mask " + hex(mask) + " takes values from the row or column registers" +
                                at(command_at));
                lane_mask |= 1u << lane;
            }
            uint8_t lane_format = static_cast<uint8_t>(format | (is_unsigned ? kFormatUnsigned : 0));
            const uint8_t *src = stream + pos;
            for (uint32_t q = 0; q < quadwords; q++) {
                uint32_t a = address + q;
                if (!buf.written[a])
                    buf.touched.push_back(static_cast<uint16_t>(a));
                for (uint32_t lane = 0; lane < 4; lane++) {
                    if (!(lane_mask & (1u << lane)))
                        continue;
                    const uint8_t *e =
                        src + (static_cast<size_t>(q) * elements + (elements == 1 ? 0 : lane)) * bytes_each;
                    uint32_t v;
                    if (bytes_each == 4)
                        v = u32_at(e);
                    else if (bytes_each == 2)
                        v = is_unsigned ? u16_at(e) : static_cast<uint32_t>(static_cast<int16_t>(u16_at(e)));
                    else
                        v = is_unsigned ? e[0] : static_cast<uint32_t>(static_cast<int8_t>(e[0]));
                    buf.value[a][lane] = v;
                    buf.format[a][lane] = lane_format;
                }
                buf.written[a] |= static_cast<uint8_t>(lane_mask);
                if (buf.written[a] == 0 && buf.touched.back() == a)
                    buf.touched.pop_back();
            }
            if (buf.unpack_count++ == 0)
                buf.first_unpack_count = quadwords;
            b.counts.unpack++;
            b.counts.unpack_format[format]++;
            pos += bytes;
            continue;
        }
        if (command != kVifMscnt)
            return fail(name + ": unknown stream command " + hex(command) + at(command_at));

        /* The end of a batch: read the input buffer back. */
        b.counts.mscnt++;
        if (!buf.has(0, 1, 0xF))
            return fail(name + ": a batch without a header" + at(batch_start));
        b.batches.emplace_back();
        LexBatch &batch = b.batches.back();
        batch.stream_offset = static_cast<uint32_t>(batch_start);
        const uint32_t *w = buf.value[0];
        buf.consume(0, 1);

        if (w[1] == 0x4000) {
            batch.is_material = true;
            LexMaterialBatch &m = batch.material;
            if (w[0] != 0x8003 || (w[2] != 0x4000 && w[2] != 0) || w[3] != 0)
                note("material-batch-header", block,
                     "header " + hex(w[0]) + " " + hex(w[2]) + " " + hex(w[3]) + at(batch_start));
            m.long_form = w[2] == 0x4000;
            if (!buf.has(1, 4, 0xF))
                return fail(name + ": a material batch without its registers" + at(batch_start));
            m.gif_tag[0] = buf.lo(1);
            m.gif_tag[1] = buf.hi(1);
            m.clamp = buf.lo(2);
            m.tex0 = buf.lo(3);
            m.tex0_flip = buf.lo(4);
            /* A tag for two address-and-data registers, then CLAMP_1 (8) and TEX0_1 (6). */
            if (m.gif_tag[0] != 0x1000000000008002ull || m.gif_tag[1] != 0xE || buf.hi(2) != 8 || buf.hi(3) != 6 ||
                buf.hi(4) != 6)
                note("material-batch-registers", block, "unexpected tag or register numbers" + at(batch_start));
            buf.consume(1, 4);
            if (m.long_form) {
                if (!buf.has(5, 4, 0xF))
                    return fail(name + ": a long material batch without its values" + at(batch_start));
                for (uint32_t lane = 0; lane < 4; lane++) {
                    m.color[lane] = buf.f(5, lane);
                    m.between[lane] = buf.f(6, lane);
                    m.second_color[lane] = buf.f(7, lane);
                    m.tag[lane] = buf.value[8][lane];
                }
                m.color_lanes = m.second_color_lanes = m.tag_lanes = 0xF;
                buf.consume(5, 4);
            } else {
                /* The short form patches lanes of three quadwords of the program's memory. */
                m.color_lanes = buf.written[kAddressMaterialColor];
                m.second_color_lanes = buf.written[kAddressSecondColor];
                m.tag_lanes = buf.written[kAddressMaterialTag];
                for (uint32_t lane = 0; lane < 4; lane++) {
                    if (m.color_lanes & (1u << lane))
                        m.color[lane] = buf.f(kAddressMaterialColor, lane);
                    if (m.second_color_lanes & (1u << lane))
                        m.second_color[lane] = buf.f(kAddressSecondColor, lane);
                    if (m.tag_lanes & (1u << lane))
                        m.tag[lane] = buf.value[kAddressMaterialTag][lane];
                }
                buf.consume(kAddressMaterialColor, 1);
                buf.consume(kAddressSecondColor, 1);
                buf.consume(kAddressMaterialTag, 1);
                if (m.color_lanes != 0x7 || m.second_color_lanes != 0x7 || m.tag_lanes != 0x1)
                    note("material-batch-short", block,
                         "a short material batch that patches other lanes than usual" + at(batch_start));
            }
            b.material_batch_count++;
        } else {
            LexVertexBatch &v = batch.vertex;
            const uint32_t n = w[0] & 0x7FFF;
            v.vertex_count = n;
            std::memcpy(v.header, w, sizeof(v.header));
            if (!(w[0] & 0x8000) || (w[0] >> 16) != 0)
                note("batch-header", block, "header word 0 is " + hex(w[0]) + at(batch_start));
            if (n < 1 || n > kLexMaxStripVertices)
                return fail(name + ": a batch of " + std::to_string(n) + " vertices overruns the input buffer" +
                            at(batch_start));
            if (n < 3)
                note("short-strip", block, "a strip of " + std::to_string(n) + " vertices" + at(batch_start));
            if (w[1] != n / 4 + 1 && w[1] != 0)
                note("batch-header", block, "header word 1 is " + hex(w[1]) + at(batch_start));
            if (w[2] != 0)
                note("batch-header", block, "header word 2 is " + hex(w[2]) + at(batch_start));
            if (w[3] > 1)
                note("batch-header", block, "header word 3 is " + hex(w[3]) + at(batch_start));
            v.morph_enabled = w[3] == 1;
            const bool is_map = b.layout == kLexLayoutMap;
            v.merged_upload = buf.first_unpack_count > (is_map ? n + 1 : 2 * n + 1);

            /* Positions and the first texture coordinate. */
            if (!buf.has(1, n, 0xF))
                return fail(name + ": a batch without all its positions" + at(batch_start));
            v.positions.resize(4 * static_cast<size_t>(n));
            for (uint32_t i = 0; i < n; i++)
                for (uint32_t lane = 0; lane < 4; lane++)
                    v.positions[4 * i + lane] = buf.f(1 + i, lane);
            if (!format_is_32bit(buf.format[1][0]))
                note("position-format", block, "positions are not 32-bit" + at(batch_start));
            buf.consume(1, n);

            /* The second array: the second texture coordinate and the normal or its index. */
            const uint32_t second = n + 1;
            if (!buf.has(second, n, 0x8))
                return fail(name + ": a batch without its second texture coordinates" + at(batch_start));
            v.tex_t.resize(n);
            for (uint32_t i = 0; i < n; i++)
                v.tex_t[i] = buf.f(second + i, 3);
            if (!is_map) {
                if (!buf.has(second, n, 0x7))
                    return fail(name + ": a float layout batch without normals" + at(batch_start));
                v.normals.resize(3 * static_cast<size_t>(n));
                for (uint32_t i = 0; i < n; i++)
                    for (uint32_t lane = 0; lane < 3; lane++)
                        v.normals[3 * i + lane] = buf.f(second + i, lane);
                if (!format_is_32bit(buf.format[second][0]))
                    note("normal-format", block, "normals are not 32-bit" + at(batch_start));
            } else {
                /* The index is there when the three lanes were written apart from lane 3. A
                 * merged upload of an early file has a float normal there instead, which the
                 * programs of the map layout do not read. */
                bool separate = buf.has(second, n, 0x7) && buf.format[second][0] != buf.format[second][3];
                bool indexed = separate && !format_is_32bit(buf.format[second][0]);
                bool wanted = (b.material_flags & kLexMaterialNormalIndices) != 0;
                if (indexed != wanted)
                    note("normal-index-flag", block,
                         std::string(indexed ? "normal indices without" : "no normal indices with") +
                             " material flag 0x10000" + at(batch_start));
                if (indexed) {
                    v.normal_indices.resize(n);
                    for (uint32_t i = 0; i < n; i++) {
                        /* The byte is unpacked with or without sign extension. */
                        const uint32_t *q = buf.value[second + i];
                        uint32_t value = q[0] & 0xFF;
                        if (q[0] != q[1] || q[0] != q[2] || (value >= kNormalTableSize && value != kNormalIndexNone) ||
                            (q[0] != value && q[0] != (value | 0xFFFFFF00u)))
                            note("normal-index-value", block,
                                 "normal index " + hex(q[0]) + " " + hex(q[1]) + " " + hex(q[2]) + at(batch_start));
                        v.normal_indices[i] = static_cast<uint8_t>(value);
                    }
                } else if (v.merged_upload && buf.has(second, n, 0x7)) {
                    v.normals.resize(3 * static_cast<size_t>(n));
                    for (uint32_t i = 0; i < n; i++)
                        for (uint32_t lane = 0; lane < 3; lane++)
                            v.normals[3 * i + lane] = buf.f(second + i, lane);
                } else if (separate) {
                    note("second-array", block,
                         "values beside the texture coordinate that are not indices" + at(batch_start));
                }
            }
            buf.consume(second, n);

            /* Colors. */
            const uint32_t colors = 2 * n + 1;
            if (buf.has(colors, n, 0xF)) {
                uint8_t format = buf.format[colors][0];
                if (!is_map || format_is_32bit(format)) {
                    /* Floats. The merged uploads of the two early map files have them in the
                     * map layout too, where the later files have bytes. */
                    if (is_map)
                        note("map-float-colors", block, "float colors in the map layout" + at(batch_start));
                    else if (!format_is_32bit(format))
                        note("color-format", block, "float layout colors are not 32-bit" + at(batch_start));
                    v.colors_float.resize(4 * static_cast<size_t>(n));
                    for (uint32_t i = 0; i < n; i++)
                        for (uint32_t lane = 0; lane < 4; lane++)
                            v.colors_float[4 * i + lane] = buf.f(colors + i, lane);
                } else {
                    v.colors_signed = !(format & kFormatUnsigned);
                    v.colors_byte.resize(4 * static_cast<size_t>(n));
                    bool in_range = true;
                    for (uint32_t i = 0; i < n; i++) {
                        for (uint32_t lane = 0; lane < 4; lane++) {
                            uint32_t c = buf.value[colors + i][lane];
                            int32_t s = static_cast<int32_t>(c);
                            in_range &= v.colors_signed ? (s >= -128 && s <= 127) : c <= 255;
                            v.colors_byte[4 * i + lane] = static_cast<uint8_t>(c);
                        }
                    }
                    if (!in_range)
                        note("color-range", block, "map layout colors outside a byte" + at(batch_start));
                }
                buf.consume(colors, n);
            } else if (buf.lacks(colors, n, 0xF)) {
                note("no-colors", block, "a batch without colors" + at(batch_start));
            } else {
                return fail(name + ": a batch with part of its colors" + at(batch_start));
            }

            /* Face normals. */
            const uint32_t faces = 3 * n + 1;
            if (buf.has(faces, n, 0x7)) {
                v.face_normals.resize(3 * static_cast<size_t>(n));
                for (uint32_t i = 0; i < n; i++)
                    for (uint32_t lane = 0; lane < 3; lane++)
                        v.face_normals[3 * i + lane] = buf.f(faces + i, lane);
                buf.consume(faces, n);
            } else if (!buf.lacks(faces, n, 0xF)) {
                return fail(name + ": a batch with part of its face normals" + at(batch_start));
            }

            /* Joint references and weights. */
            const uint32_t skin = 4 * n + 1;
            if (skin_joints) {
                uint32_t quadwords = skin_joints == 4 ? 2 * n : n;
                if (!buf.has(skin, quadwords, 0xF))
                    return fail(name + ": a skinned batch without its joint data" + at(batch_start));
                v.joints_per_vertex = skin_joints;
                v.joint_addresses.assign(4 * static_cast<size_t>(n), 0);
                v.joint_indices.assign(4 * static_cast<size_t>(n), 0xFF);
                v.weights.assign(4 * static_cast<size_t>(n), 0.0f);
                for (uint32_t i = 0; i < n; i++) {
                    const uint32_t *q = buf.value[skin + i];
                    uint32_t *address = &v.joint_addresses[4 * i];
                    float *weight = &v.weights[4 * i];
                    if (skin_joints == 1) {
                        address[0] = q[0];
                        weight[0] = 1.0f;
                        if (q[1] | q[2] | q[3])
                            note("skin-unused-lanes", block,
                                 "values beside a single joint reference" + at(batch_start));
                    } else if (skin_joints == 2) {
                        address[0] = q[0];
                        address[1] = q[1];
                        weight[0] = as_float(q[2]);
                        weight[1] = as_float(q[3]);
                    } else {
                        /* The program stops at the first reference that is 0. */
                        bool ended = false;
                        for (uint32_t k = 0; k < 4; k++) {
                            ended |= q[k] == 0;
                            if (ended) {
                                if (q[k] != 0 || buf.value[skin + n + i][k] != 0)
                                    note("skin-after-end", block,
                                         "a joint or weight after the end of a vertex's list" + at(batch_start));
                                continue;
                            }
                            address[k] = q[k];
                            weight[k] = buf.f(skin + n + i, k);
                        }
                    }
                    float sum = 0;
                    for (uint32_t k = 0; k < 4; k++) {
                        sum += weight[k];
                        if (address[k] == 0) {
                            if (k == 0 || weight[k] != 0.0f)
                                note("joint-reference", block, "a weight without a joint" + at(batch_start));
                            continue;
                        }
                        uint32_t list = (address[k] - kAddressJointBase) / 4;
                        if (address[k] < kAddressJointBase || (address[k] - kAddressJointBase) % 4 != 0 ||
                            list >= b.matrix_index_count) {
                            note("joint-reference", block, "joint reference " + hex(address[k]) + at(batch_start));
                            continue;
                        }
                        v.joint_indices[4 * i + k] = static_cast<uint8_t>(list);
                    }
                    if (std::fabs(sum - 1.0f) > 0.01f)
                        note("weight-sum", block, "weights that add up to " + std::to_string(sum) + at(batch_start));
                }
                buf.consume(skin, quadwords);
            }
            /* Whatever else lies in the joint area is not read by the block's program. It is
             * reported unless it is all zero, which the merged uploads of early files leave. */
            {
                bool any = false, nonzero = false;
                for (uint32_t a = skin; a < 6 * n + 1 && a < kBufferQuadwords; a++) {
                    if (buf.consumed[a] || !buf.written[a])
                        continue;
                    any = true;
                    for (uint32_t lane = 0; lane < 4; lane++)
                        nonzero |= (buf.written[a] & (1u << lane)) && buf.value[a][lane] != 0;
                    buf.consumed[a] = 1;
                }
                if (nonzero)
                    note("unread-joint-area", block,
                         "data in the joint area that the block's program does not read" + at(batch_start));
                else if (any && !v.merged_upload)
                    note("unread-joint-area-zero", block, "zeros in the joint area of a batch" + at(batch_start));
            }

            /* Morph targets. */
            const uint32_t morph = 6 * n + 1;
            if (buf.written[morph]) {
                uint32_t per_vertex = buf.has(morph, 4 * n, 0xF) ? 4 : 2;
                if (!buf.has(morph, per_vertex * n, 0xF))
                    return fail(name + ": a batch with part of its morph targets" + at(batch_start));
                v.morph_quadwords = per_vertex;
                v.morph.resize(4 * static_cast<size_t>(per_vertex) * n);
                for (uint32_t i = 0; i < per_vertex * n; i++)
                    for (uint32_t lane = 0; lane < 4; lane++)
                        v.morph[4 * i + lane] = buf.f(morph + i, lane);
                buf.consume(morph, per_vertex * n);
            }
            if (v.morph_enabled && v.morph_quadwords == 0)
                note("morph-flag", block, "the morph flag without morph targets" + at(batch_start));

            b.vertex_batch_count++;
            b.vertex_count += n;
            b.triangle_count += n >= 2 ? n - 2 : 0;
        }

        for (uint16_t a : buf.touched) {
            if (!buf.consumed[a]) {
                note("stray-write", block,
                     "a write to input address " + hex(a) + " that nothing reads" + at(batch_start));
                break;
            }
        }
        buf.clear();
        in_batch = false;
    }
    if (in_batch)
        return fail(name + ": the stream ends inside a batch");
    return true;
}

bool LexFile::parse_embedded_set(const uint8_t *data, size_t size, uint64_t &end) {
    const uint64_t start = header_.texture_set_offset;
    const size_t kSetHeader = 0x30, kImageHeader = 0x40;
    if (start > size || size - start < kSetHeader || start % 4 != 0)
        return fail("the embedded texture set is outside the file");
    const uint8_t *set = data + start;
    uint32_t count = u32_at(set);
    uint32_t table = u32_at(set + 4);
    if (table != kSetHeader || u64_at(set + 8) != 0)
        note("embedded-set", -1, "unexpected header values in the embedded texture set");
    char set_name[33];
    name_at(set + 0x10, 32, set_name);
    embedded_name_ = set_name;
    if (count > 4096 || table < kSetHeader || table > size - start ||
        static_cast<uint64_t>(count) * 4 > size - start - table)
        return fail("the image table of the embedded texture set is outside the file");
    end = start + table + static_cast<uint64_t>(count) * 4;
    embedded_images_.resize(count);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t offset = u32_at(set + table + i * 4);
        if (offset > size - start || size - start - offset < kImageHeader)
            return fail("image " + std::to_string(i) + " of the embedded texture set is outside the file");
        const uint8_t *e = set + offset;
        LexEmbeddedImage &image = embedded_images_[i];
        image.offset = static_cast<uint32_t>(start + offset);
        image.width = u32_at(e);
        image.height = u32_at(e + 4);
        image.psm = u32_at(e + 8);
        image.buffer_width = u32_at(e + 12);
        image.vram_block = u32_at(e + 16);
        image.packet_bytes = u32_at(e + 20);
        name_at(e + 0x20, 32, image.name);
        if (u64_at(e + 0x18) != 0)
            note("embedded-set", -1, "unexpected header values in image " + std::to_string(i));
        if (image.packet_bytes > size - start - offset - kImageHeader)
            return fail("image " + std::to_string(i) + " of the embedded texture set has its pixels outside the file");
        end = std::max(end, start + offset + kImageHeader + image.packet_bytes);
    }
    /* The set is padded with zeros to 16 bytes. */
    uint64_t padded = (end + 15) & ~uint64_t{15};
    if (padded <= size) {
        bool zero = true;
        for (uint64_t i = end; i < padded; i++)
            zero &= data[i] == 0;
        if (zero)
            end = padded;
    }
    return true;
}

} // namespace x1
