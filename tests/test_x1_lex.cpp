/* The model file parser and the model twin, on models built here. */
#include "x1_lex.h"
#include "x1_model_twin.h"
#include "ztest.h"

#include <cstdint>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

using x1::LexBatch;
using x1::LexBlock;
using x1::LexFile;
using x1::LexVertexBatch;
using x1::ModelTwin;

namespace {

void put_u32(std::vector<uint8_t> &out, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        out[at + i] = static_cast<uint8_t>(v >> (8 * i));
}
void put_u64(std::vector<uint8_t> &out, size_t at, uint64_t v) {
    put_u32(out, at, static_cast<uint32_t>(v));
    put_u32(out, at + 4, static_cast<uint32_t>(v >> 32));
}
void put_f32(std::vector<uint8_t> &out, size_t at, float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    put_u32(out, at, bits);
}
uint32_t float_bits(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    return bits;
}

/* Unpack formats: the low bits of the command. */
const uint32_t kS32 = 0x0, kS8 = 0x2, kV3_32 = 0x8, kV4_32 = 0xC, kV4_8 = 0xE, kMasked = 0x10;

/* Builds a block's command stream. */
struct Stream {
    std::vector<uint8_t> bytes;
    void word(uint32_t v) {
        bytes.resize(bytes.size() + 4);
        put_u32(bytes, bytes.size() - 4, v);
    }
    void stcycl() { word(0x01000101); }
    void stmask(uint32_t mask) {
        word(0x20000000);
        word(mask);
    }
    void mscnt() { word(0x17000000); }
    void nop() { word(0); }
    /* The command word of an unpack to an address counted from the current buffer. */
    void unpack(uint32_t format, uint32_t address, uint32_t count, bool is_unsigned = false) {
        word((0x60u | format) << 24 | (count & 0xFF) << 16 | 0x8000u | (is_unsigned ? 0x4000u : 0) | address);
    }
    void floats(const std::vector<float> &values) {
        for (float f : values)
            word(float_bits(f));
    }
    void raw(const std::vector<uint8_t> &values) {
        bytes.insert(bytes.end(), values.begin(), values.end());
        while (bytes.size() % 4)
            bytes.push_back(0);
    }
    void header(uint32_t n, uint32_t morph) {
        word(0x8000 | n);
        word(n / 4 + 1);
        word(0);
        word(morph);
    }
    void pad16() {
        while (bytes.size() % 16)
            nop();
    }
};

struct BlockSpec {
    const char *name;
    uint32_t flags, material_flags;
    int32_t part;
    std::vector<uint16_t> matrices;
    uint64_t tex0, clamp;
    Stream stream;
};

const uint64_t kTex0 = 0x20007C0629340000ull;  /* 8-bit, buffer width 16, 1024 x 256, palette block 992 */
const uint64_t kClamp = 0x000002007FC007FFull; /* repeat the regions u 768..895 and v 128..255 */

/* Lays a model file out as the original files are: header, offset table, the four matrix
 * arrays, the blocks, the trailer. */
std::vector<uint8_t> build_file(const std::vector<BlockSpec> &blocks, uint32_t parts, uint32_t joints,
                                std::vector<uint32_t> *block_offsets = nullptr) {
    size_t table_end = 0xB0 + blocks.size() * 4;
    size_t matrix_start = (table_end + 15) & ~size_t{15};
    size_t at = matrix_start + (parts + joints) * 2 * 64;
    std::vector<uint8_t> f(at, 0);
    std::memcpy(f.data(), "lex", 4);
    put_u32(f, 0x04, 0x59432B39);
    put_f32(f, 0x08, 0.16f);
    std::memcpy(f.data() + 0x10, "/model", 6);
    std::memcpy(f.data() + 0x30, "tester", 6);
    f[0x3F] = 1;
    put_u32(f, 0x40, parts);
    put_u32(f, 0x44, static_cast<uint32_t>(blocks.size()));
    put_u32(f, 0x48, joints);
    put_u32(f, 0x50, static_cast<uint32_t>(matrix_start));
    put_u32(f, 0x54, static_cast<uint32_t>(matrix_start + parts * 64));
    put_u32(f, 0x58, static_cast<uint32_t>(matrix_start + parts * 128));
    put_u32(f, 0x5C, static_cast<uint32_t>(matrix_start + parts * 128 + joints * 64));
    put_u32(f, 0x60, static_cast<uint32_t>(matrix_start));
    put_f32(f, 0x70, 1.0f);
    put_f32(f, 0x80, -1.0f);
    put_f32(f, 0x9C, 2.0f);
    /* Identity matrices, with the matrix number as the x translation. */
    for (uint32_t m = 0; m < (parts + joints) * 2; m++) {
        for (int d = 0; d < 4; d++)
            put_f32(f, matrix_start + m * 64 + d * 20, 1.0f);
        put_f32(f, matrix_start + m * 64 + 48, static_cast<float>(m));
    }
    for (size_t i = 0; i < blocks.size(); i++) {
        const BlockSpec &b = blocks[i];
        size_t start = f.size();
        if (block_offsets)
            block_offsets->push_back(static_cast<uint32_t>(start));
        put_u32(f, 0xB0 + i * 4, static_cast<uint32_t>(start));
        f.resize(start + 0x190, 0);
        std::memcpy(f.data() + start, b.name, std::strlen(b.name));
        put_u32(f, start + 0x20, b.flags);
        put_u32(f, start + 0x24, 0x190);
        put_u32(f, start + 0x28, static_cast<uint32_t>(b.stream.bytes.size()));
        put_u32(f, start + 0x2C, static_cast<uint32_t>(b.part));
        for (size_t k = 0; k < b.matrices.size(); k++) {
            f[start + 0x30 + k * 2] = static_cast<uint8_t>(b.matrices[k]);
            f[start + 0x31 + k * 2] = static_cast<uint8_t>(b.matrices[k] >> 8);
        }
        put_f32(f, start + 0x70, 3.0f);
        put_f32(f, start + 0x80, -3.0f);
        put_f32(f, start + 0x9C, 4.0f);
        put_u32(f, start + 0xA0, 0xFFFFFFFFu);
        bool textured = (b.material_flags & 1) != 0;
        put_u64(f, start + 0xB0, 0x3000400000008000ull | (static_cast<uint64_t>(textured ? 0x1C : 0x0C) << 47));
        put_u64(f, start + 0xB8, 0x412);
        put_u32(f, start + 0xC0, b.material_flags);
        put_f32(f, start + 0xC4, 1.0f);
        put_u32(f, start + 0xCC, 3);
        put_f32(f, start + 0xD0, 1.15f);
        put_f32(f, start + 0xD4, 1.12f);
        put_f32(f, start + 0xD8, 1.10f);
        put_f32(f, start + 0xF0, 0.5f);
        put_f32(f, start + 0xF4, 0.5f);
        put_f32(f, start + 0xF8, 0.5f);
        for (int k = 0; k < 4; k++)
            put_f32(f, start + 0x100 + k * 4, 1.0f);
        put_u64(f, start + 0x120, b.tex0);
        put_u64(f, start + 0x128, textured ? 0x60 : 0);
        put_u64(f, start + 0x130, b.clamp);
        std::memcpy(f.data() + start + 0x150, "group", 5);
        std::memcpy(f.data() + start + 0x170, "phong1", 6);
        f.insert(f.end(), b.stream.bytes.begin(), b.stream.bytes.end());
    }
    const char trailer[16] = "MagicCarpetCome";
    f.insert(f.end(), trailer, trailer + 16);
    return f;
}

/* Test values: every one differs, so a wrong lane or a wrong vertex shows. */
std::vector<float> ramp(size_t count, float start, float step = 0.25f) {
    std::vector<float> values(count);
    for (size_t i = 0; i < count; i++)
        values[i] = start + step * static_cast<float>(i);
    return values;
}

/* A float layout strip: header, positions and normals in one unpack, then colors, optional
 * face normals, optional joint data, optional morph targets. */
struct FloatStrip {
    uint32_t n;
    std::vector<float> positions, normals_t, colors, faces, morph;
    std::vector<uint32_t> skin; /* 4 words per quadword */
    uint32_t skin_quadwords = 0, morph_quadwords = 0;
};

void add_float_strip(Stream &s, const FloatStrip &v) {
    s.stcycl();
    s.unpack(kV4_32, 0, 2 * v.n + 1);
    s.header(v.n, v.morph_quadwords ? 1 : 0);
    s.floats(v.positions);
    s.floats(v.normals_t);
    s.unpack(kV4_32, 2 * v.n + 1, v.n);
    s.floats(v.colors);
    if (!v.faces.empty()) {
        s.unpack(kV3_32, 3 * v.n + 1, v.n);
        s.floats(v.faces);
    }
    if (v.skin_quadwords) {
        s.unpack(kV4_32, 4 * v.n + 1, v.skin_quadwords);
        for (uint32_t w : v.skin)
            s.word(w);
    }
    if (v.morph_quadwords) {
        s.unpack(kV4_32, 6 * v.n + 1, v.morph_quadwords * v.n);
        s.floats(v.morph);
    }
    s.mscnt();
}

const uint64_t kBatchTex0 = 0x2000000000000000ull | (uint64_t{0x3A34} << 37) | (uint64_t{9} << 30) |
                            (uint64_t{10} << 26) | (uint64_t{0x13} << 20) | (uint64_t{16} << 14) | 0x3800;
const uint64_t kBatchClamp = 0x0000037C8037CA0Aull; /* a window that differs from the header's */

/* A material batch in the long form: nine quadwords. */
void add_long_material(Stream &s) {
    s.stcycl();
    s.unpack(kV4_32, 0, 9);
    for (uint32_t w : {0x8003u, 0x4000u, 0x4000u, 0u})
        s.word(w);
    for (uint64_t q : {uint64_t{0x1000000000008002ull}, uint64_t{0xE}, kBatchClamp, uint64_t{8}, kBatchTex0,
                       uint64_t{6}, kBatchTex0 - 0xE00 - (uint64_t{0xE00} << 37), uint64_t{6}}) {
        s.word(static_cast<uint32_t>(q));
        s.word(static_cast<uint32_t>(q >> 32));
    }
    s.floats({0.9f, 0.8f, 0.7f, 0.0f});
    s.floats({0, 0, 0, 0});
    s.floats({0.25f, 0.35f, 0.45f, 0.0f});
    for (int i = 0; i < 4; i++)
        s.word(5);
    s.mscnt();
}

/* A material batch in the short form: five quadwords and three masked patches. */
void add_short_material(Stream &s) {
    s.stcycl();
    s.unpack(kV4_32, 0, 5);
    for (uint32_t w : {0x8003u, 0x4000u, 0u, 0u})
        s.word(w);
    for (uint64_t q : {uint64_t{0x1000000000008002ull}, uint64_t{0xE}, kBatchClamp, uint64_t{8}, kBatchTex0,
                       uint64_t{6}, kBatchTex0 - 0xE00 - (uint64_t{0xE00} << 37), uint64_t{6}}) {
        s.word(static_cast<uint32_t>(q));
        s.word(static_cast<uint32_t>(q >> 32));
    }
    s.stmask(0xC0C0C0C0);
    s.unpack(kV4_32 | kMasked, 0x3C8, 1);
    s.floats({0.6f, 0.5f, 0.4f, 9.0f});
    s.unpack(kV4_32 | kMasked, 0x3CA, 1);
    s.floats({0.1f, 0.2f, 0.3f, 9.0f});
    s.stmask(0xFCFCFCFC);
    s.unpack(kV4_32 | kMasked, 0x3F0, 1);
    for (int i = 0; i < 4; i++)
        s.word(6);
    s.mscnt();
}

struct FloatModel {
    std::vector<uint8_t> file;
    std::vector<uint32_t> block_offsets;
    FloatStrip two_joints_a, two_joints_b, four_joints, one_joint, rigid;
};

FloatModel build_float_model() {
    FloatModel m;
    const uint32_t kFloat = 0x381; /* textured, float layout */
    /* Block 0: two joints per vertex, a long material batch between its two strips. */
    FloatStrip &a = m.two_joints_a;
    a.n = 4;
    a.positions = ramp(16, 1.0f);
    a.normals_t = ramp(16, 10.0f);
    a.colors = ramp(16, 100.0f);
    a.skin_quadwords = 4;
    for (uint32_t i = 0; i < 4; i++) {
        a.skin.push_back(0x2E0);
        a.skin.push_back(0x2E4);
        a.skin.push_back(float_bits(0.75f));
        a.skin.push_back(float_bits(0.25f));
    }
    FloatStrip &b = m.two_joints_b;
    b = a;
    b.n = 3;
    b.positions = ramp(12, 2.0f);
    b.normals_t = ramp(12, 20.0f);
    b.colors = ramp(12, 120.0f);
    b.skin.resize(12);
    b.skin_quadwords = 3;
    BlockSpec block0{"two_joints", 0x5, kFloat, 1, {2, 5, 6}, kTex0, kClamp, {}};
    add_float_strip(block0.stream, a);
    add_long_material(block0.stream);
    add_float_strip(block0.stream, b);
    block0.stream.pad16();

    /* Block 1: up to four joints per vertex, references then weights. */
    FloatStrip &c = m.four_joints;
    c.n = 3;
    c.positions = ramp(12, 3.0f);
    c.normals_t = ramp(12, 30.0f);
    c.colors = ramp(12, 128.0f, 0.0f);
    c.skin_quadwords = 6;
    const uint32_t references[3][4] = {{0x2E0, 0x2E4, 0x2DC, 0}, {0x2E4, 0, 0, 0}, {0x2E0, 0x2E4, 0, 0}};
    const float weights[3][4] = {{0.5f, 0.3f, 0.2f, 0}, {1.0f, 0, 0, 0}, {0.6f, 0.4f, 0, 0}};
    for (const auto &r : references)
        c.skin.insert(c.skin.end(), r, r + 4);
    for (const auto &w : weights)
        for (float f : w)
            c.skin.push_back(float_bits(f));
    BlockSpec block1{"four_joints", 0x1, kFloat, 0, {1, 5, 6}, kTex0, kClamp, {}};
    add_float_strip(block1.stream, c);
    block1.stream.pad16();

    /* Block 2: one joint per vertex, drawn on both sides. */
    FloatStrip &d = m.one_joint;
    d.n = 3;
    d.positions = ramp(12, 4.0f);
    d.normals_t = ramp(12, 40.0f);
    d.colors = ramp(12, 128.0f, 0.0f);
    d.skin_quadwords = 3;
    d.skin = {0x2E4, 0, 0, 0, 0x2E0, 0, 0, 0, 0x2E4, 0, 0, 0};
    BlockSpec block2{"one_joint", 0x203, kFloat | 0x8, 0, {1, 5, 6}, kTex0, kClamp, {}};
    add_float_strip(block2.stream, d);
    block2.stream.pad16();

    /* Block 3: rigid, untextured, with face normals and morph targets. */
    FloatStrip &e = m.rigid;
    e.n = 5;
    e.positions = ramp(20, 5.0f);
    e.normals_t = ramp(20, 50.0f);
    e.colors = ramp(20, 90.0f);
    e.faces = ramp(15, 7.0f);
    e.morph_quadwords = 4;
    e.morph = ramp(80, 60.0f);
    BlockSpec block3{"rigid", 0x0, 0x80 | 0x8 | 0x800, 1, {2}, 0, 0, {}};
    block3.stream.nop();
    add_float_strip(block3.stream, e);
    block3.stream.pad16();

    m.file = build_file({block0, block1, block2, block3}, 2, 2, &m.block_offsets);
    return m;
}

struct MapStrip {
    uint32_t n;
    std::vector<float> positions, t, faces;
    std::vector<uint8_t> indices, colors;
};

void add_map_strip(Stream &s, const MapStrip &v, bool unsigned_colors) {
    s.stcycl();
    if (!v.indices.empty())
        s.stmask(0xC0C0C0C0);
    s.unpack(kV4_32, 0, v.n + 1);
    s.header(v.n, 0);
    s.floats(v.positions);
    s.unpack(kS32, v.n + 1, v.n);
    s.floats(v.t);
    if (!v.indices.empty()) {
        s.unpack(kS8 | kMasked, v.n + 1, v.n);
        s.raw(v.indices);
    }
    s.unpack(kV4_8, 2 * v.n + 1, v.n, unsigned_colors);
    s.raw(v.colors);
    if (!v.faces.empty()) {
        s.unpack(kV3_32, 3 * v.n + 1, v.n);
        s.floats(v.faces);
    }
    s.mscnt();
}

struct MapModel {
    std::vector<uint8_t> file;
    std::vector<uint32_t> block_offsets;
    MapStrip lit_a, lit_b, plain;
};

MapModel build_map_model() {
    MapModel m;
    /* Block 0: normal indices, unsigned colors, face normals, a short material batch. */
    MapStrip &a = m.lit_a;
    a.n = 5;
    a.positions = ramp(20, -4.0f);
    a.t = ramp(5, 0.125f, 0.125f);
    a.indices = {24, 39, 7, 113, 255};
    a.colors = {96, 96, 96, 128, 1, 2, 3, 4, 200, 210, 220, 255, 0, 0, 0, 0, 128, 127, 129, 130};
    a.faces = ramp(15, 9.0f);
    MapStrip &b = m.lit_b;
    b.n = 3;
    b.positions = ramp(12, -8.0f);
    b.t = ramp(3, 0.5f, 0.125f);
    b.indices = {0, 1, 2};
    b.colors = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120};
    b.faces = ramp(9, 19.0f);
    BlockSpec block0{"lit", 0x400, 0x10319, 0, {1}, kTex0, kClamp, {}};
    add_map_strip(block0.stream, a, true);
    add_short_material(block0.stream);
    add_map_strip(block0.stream, b, true);
    block0.stream.pad16();

    /* Block 1: no normal indices, colors widened with their sign. */
    MapStrip &c = m.plain;
    c.n = 4;
    c.positions = ramp(16, 12.0f);
    c.t = ramp(4, 0.75f, -0.125f);
    c.colors = {127, 127, 127, 127, 128, 128, 128, 128, 255, 0, 255, 0, 1, 2, 3, 4};
    BlockSpec block1{"plain", 0x0, 0x11, 1, {2}, kTex0, kClamp, {}};
    add_map_strip(block1.stream, c, false);
    block1.stream.pad16();

    m.file = build_file({block0, block1}, 2, 0, &m.block_offsets);
    return m;
}

template <typename T> bool same(const std::vector<T> &a, const std::vector<T> &b) {
    return a == b;
}
/* Lane 3 of every quadword, and the other three lanes. */
std::vector<float> lane3(const std::vector<float> &quadwords) {
    std::vector<float> out;
    for (size_t i = 3; i < quadwords.size(); i += 4)
        out.push_back(quadwords[i]);
    return out;
}
std::vector<float> lanes012(const std::vector<float> &quadwords) {
    std::vector<float> out;
    for (size_t i = 0; i < quadwords.size(); i++)
        if (i % 4 != 3)
            out.push_back(quadwords[i]);
    return out;
}
template <typename T> std::vector<T> slice(const std::vector<T> &v, size_t first, size_t count) {
    return std::vector<T>(v.begin() + static_cast<std::ptrdiff_t>(first),
                          v.begin() + static_cast<std::ptrdiff_t>(first + count));
}

/* Builds a twin, writes it, reads it back and checks that a second write gives the same bytes. */
bool round_trip(const LexFile &file, const std::vector<uint8_t> &data, ModelTwin &back, std::vector<uint8_t> &bytes) {
    ModelTwin twin;
    std::string error;
    std::vector<uint8_t> again;
    if (!x1::build_model_twin(file, data.data(), twin, error) || !x1::write_model_twin(twin, bytes, error) ||
        !x1::parse_model_twin(bytes.data(), bytes.size(), back, error) || !x1::write_model_twin(back, again, error)) {
        fprintf(stderr, "round trip: %s\n", error.c_str());
        return false;
    }
    return bytes == again;
}

void test_registers() {
    x1::LexTex0 t = x1::lex_decode_tex0(kTex0);
    ZTEST_CHECK_EQ(t.tbp0, 0);
    ZTEST_CHECK_EQ(t.tbw, 16);
    ZTEST_CHECK_EQ(t.psm, 0x13);
    ZTEST_CHECK_EQ(t.tw, 10);
    ZTEST_CHECK_EQ(t.th, 8);
    ZTEST_CHECK_EQ(t.tcc, 1);
    ZTEST_CHECK_EQ(t.tfx, 0);
    ZTEST_CHECK_EQ(t.cbp, 992);
    ZTEST_CHECK_EQ(t.cld, 1);
    ZTEST_CHECK(x1::lex_encode_tex0(t) == kTex0);
    x1::LexClamp c = x1::lex_decode_clamp(kClamp);
    ZTEST_CHECK_EQ(c.wms, 3);
    ZTEST_CHECK_EQ(c.wmt, 3);
    ZTEST_CHECK_EQ(c.minu, 127);
    ZTEST_CHECK_EQ(c.maxu, 768);
    ZTEST_CHECK_EQ(c.minv, 127);
    ZTEST_CHECK_EQ(c.maxv, 128);
    ZTEST_CHECK(x1::lex_encode_clamp(c) == kClamp);
    ZTEST_CHECK_STR(x1::lex_unpack_name(0x0C).c_str(), "V4-32");
    ZTEST_CHECK_STR(x1::lex_unpack_name(0x12).c_str(), "S-8 masked");
}

void test_float_layout() {
    FloatModel m = build_float_model();
    LexFile file;
    ZTEST_CHECK(file.parse(m.file.data(), m.file.size()));
    if (!file.error().empty())
        fprintf(stderr, "%s\n", file.error().c_str());
    for (const x1::LexNote &n : file.notes())
        fprintf(stderr, "note %s: %s\n", n.kind.c_str(), n.text.c_str());
    ZTEST_CHECK(file.notes().empty());
    ZTEST_CHECK_EQ(file.blocks().size(), 4);
    if (file.blocks().size() != 4)
        return;

    const x1::LexHeader &h = file.header();
    ZTEST_CHECK_STR(h.name, "/model");
    ZTEST_CHECK_STR(h.artist, "tester");
    ZTEST_CHECK_EQ(h.part_count, 2);
    ZTEST_CHECK_EQ(h.joint_count, 2);
    ZTEST_CHECK_EQ(h.timestamp, 0x59432B39);
    ZTEST_CHECK(file.has_trailer());
    ZTEST_CHECK_EQ(file.matrices().size(), 8 * 16);
    ZTEST_CHECK(file.matrices()[5 * 16 + 12] == 5.0f);

    /* Block 0: two strips with a long material batch between them. */
    const LexBlock &b0 = file.blocks()[0];
    ZTEST_CHECK_STR(b0.name, "two_joints");
    ZTEST_CHECK_STR(b0.group_name, "group");
    ZTEST_CHECK_STR(b0.material_name, "phong1");
    ZTEST_CHECK_EQ(b0.flags, 5);
    ZTEST_CHECK_EQ(b0.part_id, 1);
    ZTEST_CHECK_EQ(b0.matrix_index_count, 3);
    ZTEST_CHECK_EQ(b0.matrix_indices[2], 6);
    ZTEST_CHECK_EQ(b0.prim, 0x1C);
    ZTEST_CHECK_EQ(b0.material_flags, 0x381);
    ZTEST_CHECK_EQ(b0.specular_exponent, 3);
    ZTEST_CHECK(b0.color[1] == 1.12f && b0.second_color[2] == 0.5f && b0.multiply_color[3] == 1.0f);
    ZTEST_CHECK(b0.tex0 == kTex0 && b0.tex1 == 0x60 && b0.clamp == kClamp);
    ZTEST_CHECK(b0.box_max[0] == 3.0f && b0.box_min[0] == -3.0f && b0.sphere[3] == 4.0f);
    ZTEST_CHECK_EQ(b0.layout, x1::kLexLayoutFloat);
    ZTEST_CHECK_EQ(b0.batches.size(), 3);
    ZTEST_CHECK_EQ(b0.vertex_batch_count, 2);
    ZTEST_CHECK_EQ(b0.material_batch_count, 1);
    ZTEST_CHECK_EQ(b0.vertex_count, 7);
    ZTEST_CHECK_EQ(b0.triangle_count, 3);
    ZTEST_CHECK_EQ(b0.counts.unpack, 7);
    ZTEST_CHECK_EQ(b0.counts.unpack_format[kV4_32], 7);
    ZTEST_CHECK_EQ(b0.counts.mscnt, 3);
    ZTEST_CHECK_EQ(b0.counts.stcycl, 3);
    if (b0.batches.size() == 3) {
        const LexVertexBatch &v = b0.batches[0].vertex;
        ZTEST_CHECK(!b0.batches[0].is_material);
        ZTEST_CHECK_EQ(v.vertex_count, 4);
        ZTEST_CHECK(same(v.positions, m.two_joints_a.positions));
        ZTEST_CHECK(same(v.tex_t, lane3(m.two_joints_a.normals_t)));
        ZTEST_CHECK(same(v.normals, lanes012(m.two_joints_a.normals_t)));
        ZTEST_CHECK(same(v.colors_float, m.two_joints_a.colors));
        ZTEST_CHECK(v.colors_byte.empty() && v.face_normals.empty() && v.normal_indices.empty() && v.morph.empty());
        ZTEST_CHECK_EQ(v.joints_per_vertex, 2);
        ZTEST_CHECK_EQ(v.joint_addresses[0], 0x2E0);
        ZTEST_CHECK_EQ(v.joint_indices[0], 1);
        ZTEST_CHECK_EQ(v.joint_indices[1], 2);
        ZTEST_CHECK_EQ(v.joint_indices[2], 0xFF);
        ZTEST_CHECK(v.weights[0] == 0.75f && v.weights[1] == 0.25f && v.weights[2] == 0.0f);
        ZTEST_CHECK(b0.batches[1].is_material);
        const x1::LexMaterialBatch &mb = b0.batches[1].material;
        ZTEST_CHECK(mb.long_form);
        ZTEST_CHECK(mb.tex0 == kBatchTex0 && mb.clamp == kBatchClamp);
        ZTEST_CHECK(mb.color[0] == 0.9f && mb.second_color[2] == 0.45f);
        ZTEST_CHECK_EQ(mb.tag[0], 5);
        ZTEST_CHECK_EQ(mb.color_lanes, 0xF);
        ZTEST_CHECK(same(b0.batches[2].vertex.positions, m.two_joints_b.positions));
        ZTEST_CHECK(b0.batches[2].stream_offset > b0.batches[1].stream_offset);
    }

    /* Block 1: four joints, a list that ends at the first zero reference. */
    const LexBlock &b1 = file.blocks()[1];
    if (b1.batches.size() == 1) {
        const LexVertexBatch &v = b1.batches[0].vertex;
        ZTEST_CHECK_EQ(v.joints_per_vertex, 4);
        const uint8_t expect[12] = {1, 2, 0, 0xFF, 2, 0xFF, 0xFF, 0xFF, 1, 2, 0xFF, 0xFF};
        ZTEST_CHECK(!std::memcmp(v.joint_indices.data(), expect, 12));
        ZTEST_CHECK(v.weights[0] == 0.5f && v.weights[1] == 0.3f && v.weights[2] == 0.2f && v.weights[3] == 0.0f);
        ZTEST_CHECK(v.weights[4] == 1.0f && v.weights[8] == 0.6f && v.weights[9] == 0.4f);
    } else {
        ZTEST_CHECK(false);
    }

    /* Block 2: one joint. */
    const LexBlock &b2 = file.blocks()[2];
    if (b2.batches.size() == 1) {
        const LexVertexBatch &v = b2.batches[0].vertex;
        ZTEST_CHECK_EQ(v.joints_per_vertex, 1);
        ZTEST_CHECK_EQ(v.joint_indices[0], 2);
        ZTEST_CHECK_EQ(v.joint_indices[4], 1);
        ZTEST_CHECK(v.weights[0] == 1.0f && v.weights[1] == 0.0f);
    } else {
        ZTEST_CHECK(false);
    }

    /* Block 3: rigid with face normals and morph targets. */
    const LexBlock &b3 = file.blocks()[3];
    ZTEST_CHECK_EQ(b3.prim, 0x0C);
    ZTEST_CHECK_EQ(b3.counts.nop, 3); /* one in front and two to fill the last 16 bytes */
    if (b3.batches.size() == 1) {
        const LexVertexBatch &v = b3.batches[0].vertex;
        ZTEST_CHECK_EQ(b3.batches[0].stream_offset, 4);
        ZTEST_CHECK_EQ(v.joints_per_vertex, 0);
        ZTEST_CHECK(same(v.face_normals, m.rigid.faces));
        ZTEST_CHECK_EQ(v.morph_quadwords, 4);
        ZTEST_CHECK(v.morph_enabled);
        ZTEST_CHECK(same(v.morph, m.rigid.morph));
        ZTEST_CHECK_EQ(b3.counts.unpack_format[kV3_32], 1);
    } else {
        ZTEST_CHECK(false);
    }

    /* The twin. */
    ModelTwin twin;
    std::vector<uint8_t> bytes;
    ZTEST_CHECK(round_trip(file, m.file, twin, bytes));
    ZTEST_CHECK_EQ(twin.blocks.size(), 4);
    ZTEST_CHECK_EQ(twin.runs.size(), 5);
    ZTEST_CHECK_EQ(twin.vertex_count(), 4 + 3 + 3 + 3 + 5);
    ZTEST_CHECK_EQ(twin.part_count, 2);
    ZTEST_CHECK_EQ(twin.joint_count, 2);
    ZTEST_CHECK(twin.matrices == file.matrices());
    ZTEST_CHECK(!std::strcmp(twin.name, "/model"));
    if (twin.blocks.size() != 4 || twin.runs.size() != 5)
        return;
    const x1::ModelTwinBlock &t0 = twin.blocks[0];
    ZTEST_CHECK(!std::strcmp(t0.name, "two_joints"));
    ZTEST_CHECK_EQ(t0.flags, 5);
    ZTEST_CHECK_EQ(t0.part_id, 1);
    ZTEST_CHECK_EQ(t0.material_flags, 0x381);
    ZTEST_CHECK_EQ(t0.vertex_layout, x1::kLexLayoutFloat | x1::kModelTwinLayoutSkin);
    ZTEST_CHECK_EQ(t0.joint_mode, 2);
    ZTEST_CHECK_EQ(t0.family, x1::kFamilyEnv);
    ZTEST_CHECK_EQ(t0.point_light_family, x1::kFamilyAddEnv);
    ZTEST_CHECK_EQ(t0.variant, x1::kVariantLight);
    ZTEST_CHECK_EQ(t0.slot, 8);
    ZTEST_CHECK_EQ(t0.run_count, 2);
    ZTEST_CHECK_EQ(t0.vertex_count, 7);
    ZTEST_CHECK_EQ(t0.arrays, x1::kModelTwinNormals | x1::kModelTwinFloatColors | x1::kModelTwinSkin);
    ZTEST_CHECK_EQ(t0.matrix_indices[1], 5);
    ZTEST_CHECK_EQ(t0.first[4], x1::kModelTwinNone);
    /* The two runs of block 0 have different materials: the header's and the batch's. */
    ZTEST_CHECK(twin.runs[0].material != twin.runs[1].material);
    ZTEST_CHECK_EQ(twin.runs[1].first_vertex, 4);
    ZTEST_CHECK_EQ(twin.runs[1].vertex_count, 3);
    const x1::ModelTwinMaterial &head = twin.materials[twin.runs[0].material];
    ZTEST_CHECK_EQ(head.texture.mode, 1);
    ZTEST_CHECK_EQ(head.texture.image, x1::kModelTwinImageUnresolved);
    ZTEST_CHECK_EQ(head.texture.base_block, 0);
    ZTEST_CHECK_EQ(head.texture.buffer_width, 16);
    ZTEST_CHECK_EQ(head.texture.pixel_format, 0x13);
    ZTEST_CHECK_EQ(head.texture.palette_block, 992);
    ZTEST_CHECK_EQ(head.texture.log2_width, 10);
    ZTEST_CHECK_EQ(head.texture.log2_height, 8);
    ZTEST_CHECK_EQ(head.texture.x, 768);
    ZTEST_CHECK_EQ(head.texture.y, 128);
    ZTEST_CHECK_EQ(head.texture.width, 128);
    ZTEST_CHECK_EQ(head.texture.height, 128);
    ZTEST_CHECK_EQ(head.texture.filter, 0x60);
    ZTEST_CHECK_EQ(head.source, 0);
    ZTEST_CHECK(head.color[0] == 1.15f && head.specular[0] == 0.5f && head.specular_exponent == 3.0f);
    const x1::ModelTwinMaterial &changed = twin.materials[twin.runs[1].material];
    ZTEST_CHECK_EQ(changed.source, 1);
    ZTEST_CHECK_EQ(changed.texture.base_block, 0);
    ZTEST_CHECK_EQ(changed.texture.palette_block, 0x3A34 - 0x3800);
    ZTEST_CHECK_EQ(changed.texture.log2_height, 9);
    ZTEST_CHECK(changed.color[0] == 0.9f && changed.specular[1] == 0.35f && changed.specular_exponent == 5.0f);
    /* The blocks 1 and 2 use the header material of block 0: equal materials are stored once. */
    ZTEST_CHECK_EQ(twin.runs[2].material, twin.runs[0].material);
    ZTEST_CHECK(twin.runs[3].material != twin.runs[0].material); /* other material flags */

    const x1::ModelTwinBlock &t1 = twin.blocks[1], &t2 = twin.blocks[2], &t3 = twin.blocks[3];
    ZTEST_CHECK_EQ(t1.joint_mode, 4);
    ZTEST_CHECK_EQ(t1.slot, 0);
    ZTEST_CHECK_EQ(t1.first_vertex, 7);
    ZTEST_CHECK_EQ(t1.first[5], 7);
    ZTEST_CHECK_EQ(t2.joint_mode, 1);
    ZTEST_CHECK_EQ(t2.variant, x1::kVariantSpecularTwoStrips);
    ZTEST_CHECK_EQ(t2.slot, 6);
    ZTEST_CHECK_EQ(t2.sides, x1::kSidesBackThenFront);
    ZTEST_CHECK_EQ(t3.family, x1::kFamilyPlain);
    ZTEST_CHECK_EQ(t3.point_light_family, x1::kFamilyAdd);
    ZTEST_CHECK_EQ(t3.variant, x1::kVariantSpecular);
    ZTEST_CHECK_EQ(t3.slot, 3);
    ZTEST_CHECK_EQ(t3.joint_mode, 0);
    ZTEST_CHECK_EQ(t3.vertex_layout,
                   x1::kLexLayoutFloat | x1::kModelTwinLayoutMorph | x1::kModelTwinLayoutMorphEnabled);
    ZTEST_CHECK_EQ(t3.arrays,
                   x1::kModelTwinNormals | x1::kModelTwinFloatColors | x1::kModelTwinFaceNormals | x1::kModelTwinMorph);
    ZTEST_CHECK_EQ(t3.morph_quadwords, 4);
    ZTEST_CHECK_EQ(t3.first[4], 0);
    ZTEST_CHECK_EQ(t3.first[7], 0);
    ZTEST_CHECK_EQ(t3.first[5], x1::kModelTwinNone);
    ZTEST_CHECK_EQ(twin.materials[twin.runs[4].material].texture.mode, 0);

    /* The arrays of the twin are the strips one after the other. */
    ZTEST_CHECK(same(slice(twin.positions, 0, 16), m.two_joints_a.positions));
    ZTEST_CHECK(same(slice(twin.positions, 16, 12), m.two_joints_b.positions));
    ZTEST_CHECK(same(slice(twin.positions, 4 * t3.first_vertex, 20), m.rigid.positions));
    ZTEST_CHECK(same(slice(twin.tex_t, t3.first_vertex, 5), lane3(m.rigid.normals_t)));
    ZTEST_CHECK(same(slice(twin.normals, 3 * t3.first[0], 15), lanes012(m.rigid.normals_t)));
    ZTEST_CHECK(same(slice(twin.colors_float, 4 * t3.first[1], 20), m.rigid.colors));
    ZTEST_CHECK(same(twin.face_normals, m.rigid.faces));
    ZTEST_CHECK(same(twin.morph, m.rigid.morph));
    ZTEST_CHECK_EQ(twin.joint_indices.size(), 4 * 13);
    ZTEST_CHECK_EQ(twin.joint_indices[4 * 7 + 2], 0);
    ZTEST_CHECK(twin.joint_weights[4 * 7 + 2] == 0.2f);
    ZTEST_CHECK(twin.colors_byte.empty() && twin.normal_indices.empty());

    /* The content key ignores what the game changes in place and nothing else. */
    uint8_t key[16], other[16];
    x1::model_content_key(file, m.file.data(), key);
    ZTEST_CHECK(!std::memcmp(key, twin.content_key, 16));
    std::vector<uint8_t> changed_file = m.file;
    size_t block = m.block_offsets[1];
    changed_file[block + 0x20] |= 0x8;           /* the hidden bit */
    put_f32(changed_file, block + 0x100, 0.5f);  /* multiply color */
    put_f32(changed_file, block + 0x110, 0.25f); /* scroll */
    LexFile changed_parse;
    ZTEST_CHECK(changed_parse.parse(changed_file.data(), changed_file.size()));
    x1::model_content_key(changed_parse, changed_file.data(), other);
    ZTEST_CHECK(!std::memcmp(key, other, 16));
    changed_file = m.file;
    changed_file[block + 0x190 + 0x20] ^= 1; /* a position */
    ZTEST_CHECK(changed_parse.parse(changed_file.data(), changed_file.size()));
    x1::model_content_key(changed_parse, changed_file.data(), other);
    ZTEST_CHECK(std::memcmp(key, other, 16) != 0);
    changed_file = m.file;
    changed_file[block + 0xC1] ^= 0x8; /* a material flag */
    ZTEST_CHECK(changed_parse.parse(changed_file.data(), changed_file.size()));
    x1::model_content_key(changed_parse, changed_file.data(), other);
    ZTEST_CHECK(std::memcmp(key, other, 16) != 0);
}

void test_map_layout() {
    MapModel m = build_map_model();
    LexFile file;
    ZTEST_CHECK(file.parse(m.file.data(), m.file.size()));
    if (!file.error().empty())
        fprintf(stderr, "%s\n", file.error().c_str());
    for (const x1::LexNote &n : file.notes())
        fprintf(stderr, "note %s: %s\n", n.kind.c_str(), n.text.c_str());
    ZTEST_CHECK(file.notes().empty());
    ZTEST_CHECK_EQ(file.blocks().size(), 2);
    if (file.blocks().size() != 2)
        return;
    const LexBlock &b0 = file.blocks()[0];
    ZTEST_CHECK_EQ(b0.layout, x1::kLexLayoutMap);
    ZTEST_CHECK_EQ(b0.batches.size(), 3);
    ZTEST_CHECK_EQ(b0.counts.stmask, 4);
    ZTEST_CHECK_EQ(b0.counts.unpack_format[kS32], 2);
    ZTEST_CHECK_EQ(b0.counts.unpack_format[kS8 | kMasked], 2);
    ZTEST_CHECK_EQ(b0.counts.unpack_format[kV4_8], 2);
    ZTEST_CHECK_EQ(b0.counts.unpack_format[kV4_32 | kMasked], 3);
    if (b0.batches.size() == 3) {
        const LexVertexBatch &v = b0.batches[0].vertex;
        ZTEST_CHECK_EQ(v.vertex_count, 5);
        ZTEST_CHECK(same(v.positions, m.lit_a.positions));
        ZTEST_CHECK(same(v.tex_t, m.lit_a.t));
        ZTEST_CHECK(same(v.normal_indices, m.lit_a.indices));
        ZTEST_CHECK(same(v.colors_byte, m.lit_a.colors));
        ZTEST_CHECK(!v.colors_signed);
        ZTEST_CHECK(same(v.face_normals, m.lit_a.faces));
        ZTEST_CHECK(v.normals.empty() && v.colors_float.empty() && v.joint_indices.empty());
        const x1::LexMaterialBatch &mb = b0.batches[1].material;
        ZTEST_CHECK(b0.batches[1].is_material && !mb.long_form);
        ZTEST_CHECK_EQ(mb.color_lanes, 7);
        ZTEST_CHECK_EQ(mb.second_color_lanes, 7);
        ZTEST_CHECK_EQ(mb.tag_lanes, 1);
        ZTEST_CHECK(mb.color[2] == 0.4f && mb.second_color[0] == 0.1f);
        ZTEST_CHECK_EQ(mb.tag[0], 6);
    }
    const LexBlock &b1 = file.blocks()[1];
    if (b1.batches.size() == 1) {
        const LexVertexBatch &v = b1.batches[0].vertex;
        ZTEST_CHECK(v.normal_indices.empty() && v.face_normals.empty());
        ZTEST_CHECK(v.colors_signed);
        ZTEST_CHECK(same(v.colors_byte, m.plain.colors));
        ZTEST_CHECK(same(v.tex_t, m.plain.t));
    } else {
        ZTEST_CHECK(false);
    }

    ModelTwin twin;
    std::vector<uint8_t> bytes;
    ZTEST_CHECK(round_trip(file, m.file, twin, bytes));
    ZTEST_CHECK_EQ(twin.blocks.size(), 2);
    ZTEST_CHECK_EQ(twin.runs.size(), 3);
    if (twin.blocks.size() != 2 || twin.runs.size() != 3)
        return;
    const x1::ModelTwinBlock &t0 = twin.blocks[0], &t1 = twin.blocks[1];
    ZTEST_CHECK_EQ(t0.vertex_layout, x1::kLexLayoutMap);
    ZTEST_CHECK_EQ(t0.flags, 0x400);
    ZTEST_CHECK_EQ(t0.family, x1::kFamilyPlain);
    ZTEST_CHECK_EQ(t0.point_light_family, x1::kFamilyAdd);
    ZTEST_CHECK_EQ(t0.variant, x1::kVariantVertexColor);
    ZTEST_CHECK_EQ(t0.slot, 0);
    ZTEST_CHECK_EQ(t0.arrays, x1::kModelTwinByteColors | x1::kModelTwinNormalIndices | x1::kModelTwinFaceNormals);
    ZTEST_CHECK_EQ(t1.arrays, x1::kModelTwinByteColors | x1::kModelTwinByteColorsSigned);
    ZTEST_CHECK_EQ(t1.point_light_family, x1::kFamilyPlain); /* nothing for a point light to use */
    ZTEST_CHECK_EQ(t1.first[2], 8);
    ZTEST_CHECK_EQ(t1.first[3], x1::kModelTwinNone);
    ZTEST_CHECK(same(slice(twin.colors_byte, 0, 20), m.lit_a.colors));
    ZTEST_CHECK(same(slice(twin.colors_byte, 32, 16), m.plain.colors));
    ZTEST_CHECK(same(slice(twin.normal_indices, 5, 3), m.lit_b.indices));
    ZTEST_CHECK(same(slice(twin.face_normals, 15, 9), m.lit_b.faces));
    ZTEST_CHECK(same(slice(twin.tex_t, 8, 4), m.plain.t));
    ZTEST_CHECK(twin.normals.empty() && twin.colors_float.empty() && twin.joint_indices.empty() && twin.morph.empty());
    /* The short material batch patches three lanes of the colors and the exponent. */
    const x1::ModelTwinMaterial &changed = twin.materials[twin.runs[1].material];
    ZTEST_CHECK_EQ(changed.source, 2);
    ZTEST_CHECK(changed.color[0] == 0.6f && changed.color[1] == 0.5f && changed.color[2] == 0.4f &&
                changed.color[3] == 0.0f);
    ZTEST_CHECK(changed.specular[0] == 0.1f && changed.specular[2] == 0.3f);
    ZTEST_CHECK(changed.specular_exponent == 6.0f);
    ZTEST_CHECK_EQ(changed.texture.palette_block, 0x3A34 - 0x3800);
    ZTEST_CHECK(twin.runs[2].material != twin.runs[0].material && twin.runs[2].material != twin.runs[1].material);
    ZTEST_CHECK_EQ(twin.materials.size(), 3);
}

/* Parses a damaged copy and expects a refusal whose text holds the given words. */
void expect_refusal(std::vector<uint8_t> file, const char *words, const char *what) {
    LexFile parsed;
    bool ok = parsed.parse(file.data(), file.size());
    ztest_checks++;
    if (ok || parsed.error().find(words) == std::string::npos) {
        ztest_failures++;
        fprintf(stderr, "%s: expected a refusal with \"%s\", got %s \"%s\"\n", what, words,
                ok ? "success" : "the refusal", parsed.error().c_str());
    }
    ZTEST_CHECK(ok || parsed.blocks().empty());
}

void test_damaged_files() {
    FloatModel m = build_float_model();
    const std::vector<uint8_t> &good = m.file;
    const size_t block0 = m.block_offsets[0], stream0 = block0 + 0x190;
    const size_t block3 = m.block_offsets[3];

    /* Every shortened copy is refused, or read with a note about what is missing. Only the
     * whole file is clean. */
    size_t refused = 0, noted = 0;
    for (size_t size = 0; size < good.size(); size++) {
        LexFile parsed;
        if (!parsed.parse(good.data(), size))
            refused++;
        else if (!parsed.notes().empty())
            noted++;
    }
    ZTEST_CHECK_EQ(refused + noted, good.size());
    ZTEST_CHECK(noted <= 16); /* only cuts inside the trailer leave a readable file */

    std::vector<uint8_t> f = good;
    f[0] = 'L';
    expect_refusal(f, "not a LEX file", "magic");
    f = good;
    f.resize(m.block_offsets[2] + 0x190 + 40); /* inside the stream of block 2 */
    expect_refusal(f, "outside the file", "truncated stream");
    f = good;
    put_u32(f, 0x44, 0x7FFFFFFF);
    expect_refusal(f, "block count", "block count");
    f = good;
    put_u32(f, 0x44, 60000);
    expect_refusal(f, "block offset table", "block table overrun");
    f = good;
    put_u32(f, 0x40, 0x10000000);
    expect_refusal(f, "part or joint count", "part count");
    f = good;
    put_u32(f, 0x40, 4000);
    expect_refusal(f, "matrix array", "matrix count overrun");
    f = good;
    put_u32(f, 0x58, static_cast<uint32_t>(f.size() - 32));
    expect_refusal(f, "matrix array C", "matrix offset");
    f = good;
    put_u32(f, 0xB4, static_cast<uint32_t>(f.size() - 0x100));
    expect_refusal(f, "block 1 is outside the file", "block offset");
    f = good;
    put_u32(f, 0xB4, 0xFFFFFFF0u);
    expect_refusal(f, "block 1 is outside the file", "block offset far outside");
    f = good;
    put_u32(f, block3 + 0x28, 0x10000);
    expect_refusal(f, "stream outside the file", "stream size overrun");
    f = good;
    put_u32(f, block3 + 0x28, 0x80000000u);
    expect_refusal(f, "bad stream offset or size", "negative stream size");
    f = good;
    put_u32(f, block3 + 0x24, 0x7FFFFFF0u);
    expect_refusal(f, "stream outside the file", "stream offset overrun");
    f = good;
    put_u32(f, block3 + 0xC0, 0x90);
    expect_refusal(f, "exactly one vertex layout", "both layouts");
    f = good;
    put_u32(f, 0xA0, static_cast<uint32_t>(f.size() - 8));
    expect_refusal(f, "block sphere table", "sphere table offset");
    f = good;
    put_u32(f, 0x6C, static_cast<uint32_t>(f.size() - 8));
    expect_refusal(f, "embedded texture set", "texture set offset");

    /* Damage inside a stream. The first unpack of block 0 is at stream offset 4. */
    f = good;
    f[stream0 + 4 + 2] = 200; /* more quadwords than the stream holds */
    expect_refusal(f, "overruns the stream", "unpack count overrun");
    f = good;
    put_u32(f, stream0 + 8, 0x8000 | 100); /* a vertex count the buffer cannot hold */
    expect_refusal(f, "overruns the input buffer", "vertex count overrun");
    f = good;
    put_u32(f, stream0 + 8, 0x8000 | 20); /* more vertices than were uploaded */
    expect_refusal(f, "without all its positions", "vertex count beyond the upload");
    f = good;
    f[stream0 + 4] = 0xFC;
    f[stream0 + 5] = 0x83; /* an address at the end of the buffer */
    expect_refusal(f, "overruns the input buffer", "unpack address overrun");
    f = good;
    f[stream0 + 3] = 0x14; /* MSCAL instead of STCYCL */
    expect_refusal(f, "unknown stream command 0x14", "unknown command");
    f = good;
    f[stream0 + 7] = 0x6F; /* the 16-bit color format */
    expect_refusal(f, "V4-5 is not supported", "unknown unpack format");
    f = good;
    put_u32(f, stream0, 0x01000404);
    expect_refusal(f, "write cycle", "write cycle");
    f = good;
    f[stream0 + 5] &= 0x7F; /* an address that does not count from the buffer */
    expect_refusal(f, "absolute address", "absolute unpack");
    {
        /* The last MSCNT of block 2 replaced by padding: the stream ends inside a batch. */
        f = good;
        size_t end = block3;
        while (f[end - 1] != 0x17)
            end -= 4;
        put_u32(f, end - 4, 0);
        expect_refusal(f, "ends inside a batch", "missing end of batch");
    }
    {
        /* A masked unpack whose mask takes values from the row register. */
        MapModel map = build_map_model();
        std::vector<uint8_t> g = map.file;
        size_t stream = map.block_offsets[0] + 0x190;
        put_u32(g, stream + 8, 0xC0C0C0C1);
        expect_refusal(g, "row or column", "row mask");
        /* A skinned block whose strips have no joint data. */
        g = map.file;
        g[map.block_offsets[1] + 0x20] = 0x3;
        expect_refusal(g, "without its joint data", "missing joint data");
    }

    /* What can be read but not explained is reported as a note. */
    f = good;
    put_u32(f, stream0 + 8 + 8, 7); /* header word 2 */
    {
        LexFile parsed;
        ZTEST_CHECK(parsed.parse(f.data(), f.size()));
        ZTEST_CHECK_EQ(parsed.note_counts().count("batch-header"), 1);
    }
    f = good;
    f.insert(f.end(), 16, 0xAA);
    {
        LexFile parsed;
        ZTEST_CHECK(parsed.parse(f.data(), f.size()));
        ZTEST_CHECK_EQ(parsed.note_counts().count("unexplained-bytes"), 1);
    }
    f = good;
    put_u32(f, m.block_offsets[2] + 0x190 + 8 + 16 * 7 + 4 + 16 * 3 + 4, 0x300); /* a reference below the joint area */
    {
        LexFile parsed;
        ZTEST_CHECK(parsed.parse(f.data(), f.size()));
        ZTEST_CHECK_EQ(parsed.note_counts().count("joint-reference"), 1);
        ZTEST_CHECK_EQ(parsed.blocks()[2].batches[0].vertex.joint_indices[0], 0xFF);
    }

    /* Random damage never takes the parser outside the file. */
    uint32_t state = 12345;
    size_t survived = 0;
    for (int round = 0; round < 4000; round++) {
        f = good;
        for (int k = 0; k < 3; k++) {
            state = state * 1664525u + 1013904223u;
            size_t at = (state >> 8) % f.size();
            state = state * 1664525u + 1013904223u;
            f[at] = static_cast<uint8_t>(state >> 16);
        }
        LexFile parsed;
        if (parsed.parse(f.data(), f.size())) {
            ModelTwin twin;
            std::string error;
            std::vector<uint8_t> bytes;
            if (x1::build_model_twin(parsed, f.data(), twin, error))
                survived += x1::write_model_twin(twin, bytes, error);
        }
    }
    ZTEST_CHECK(survived > 0);
}

void test_damaged_twins() {
    MapModel m = build_map_model();
    LexFile file;
    ZTEST_CHECK(file.parse(m.file.data(), m.file.size()));
    ModelTwin twin, back;
    std::vector<uint8_t> good, bytes;
    std::string error;
    ZTEST_CHECK(round_trip(file, m.file, twin, good));

    for (size_t size = 0; size < good.size(); size += 7)
        ZTEST_CHECK(!x1::parse_model_twin(good.data(), size, back, error));
    bytes = good;
    bytes[0] = 'X';
    ZTEST_CHECK(!x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
    bytes = good;
    put_u32(bytes, 4, x1::kModelTwinVersionEmboss + 1);
    ZTEST_CHECK(!x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
    ZTEST_CHECK(error.find("version") != std::string::npos);
    /* Every section moved or grown past the end (the twin's version has no emboss vectors). */
    for (uint32_t s = 0; s + 1 < x1::kModelTwinSections; s++) {
        bytes = good;
        put_u32(bytes, 0x88 + s * 8, static_cast<uint32_t>(good.size()) + 4);
        ZTEST_CHECK(!x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
        bytes = good;
        put_u32(bytes, 0x88 + s * 8 + 4, 0x40000000);
        ZTEST_CHECK(!x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
    }
    /* Inconsistent tables are refused by the writer as well as by the reader. */
    ModelTwin bad = twin;
    bad.runs[1].material = 99;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    ZTEST_CHECK(error.find("material") != std::string::npos);
    bad = twin;
    bad.runs[1].vertex_count += 1;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.blocks[1].first_vertex += 1;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.blocks[0].first[2] = 1000;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.blocks[0].arrays |= x1::kModelTwinMorph;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.blocks[0].first_run = 3;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.blocks[0].joint_mode = 3;
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.tex_t.pop_back();
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    bad = twin;
    bad.matrices.resize(16);
    ZTEST_CHECK(!x1::write_model_twin(bad, bytes, error));
    ZTEST_CHECK(x1::write_model_twin(twin, bytes, error));
    ZTEST_CHECK(bytes == good);

    /* A block that mixes strips with and without an array has no twin. */
    MapModel mixed = build_map_model();
    {
        Stream s;
        add_map_strip(s, mixed.lit_a, true);
        MapStrip bare = mixed.lit_b;
        bare.faces.clear();
        add_map_strip(s, bare, true);
        s.pad16();
        BlockSpec block{"mixed", 0, 0x10319, 0, {1}, kTex0, kClamp, s};
        std::vector<uint8_t> data = build_file({block}, 1, 0);
        LexFile parsed;
        ZTEST_CHECK(parsed.parse(data.data(), data.size()));
        ZTEST_CHECK(!x1::build_model_twin(parsed, data.data(), bad, error));
        ZTEST_CHECK(error.find("same arrays") != std::string::npos);
    }
}

/* The windows of the materials are resolved against the image lists of texture set twins. */
void test_bindings() {
    FloatModel m = build_float_model();
    LexFile file;
    ZTEST_CHECK(file.parse(m.file.data(), m.file.size()));
    ModelTwin twin;
    std::string error;
    ZTEST_CHECK(x1::build_model_twin(file, m.file.data(), twin, error));
    std::vector<x1::TextureWindow> windows;
    x1::model_twin_windows(twin, windows);
    x1::sort_texture_windows(windows);
    ZTEST_CHECK(windows.size() >= 2);
    if (windows.size() < 2)
        return;
    const uint32_t head = twin.runs[0].material, changed = twin.runs[1].material;
    x1::TextureWindow head_window, changed_window;
    ZTEST_CHECK(x1::model_texture_window(twin.materials[head].texture, head_window));
    ZTEST_CHECK(x1::model_texture_window(twin.materials[changed].texture, changed_window));
    ZTEST_CHECK(!x1::texture_window_equal(head_window, changed_window));
    ZTEST_CHECK(head_window.x == 768 && head_window.y == 128 && head_window.width == 128 &&
                head_window.palette_block == 992 && head_window.pixel_format == x1::kPixelFormatT8);
    /* Before any binding nothing is resolved. */
    ZTEST_CHECK_EQ(twin.materials[head].texture.status, x1::kModelTextureUnbound);
    ZTEST_CHECK(twin.bindings.empty());

    /* The first set has the head's window as its image 2 and nothing for the others. */
    x1::TextureWindow other = head_window;
    other.palette_block = 4;
    const x1::TextureWindow first_set[] = {
        other, {0, 8, x1::kPixelFormatCt32, x1::kTextureTwinNoPalette, 0, 0, 8, 8}, head_window};
    uint8_t key_a[16], key_b[16];
    std::memset(key_a, 0xA1, 16);
    std::memset(key_b, 0xB2, 16);
    std::vector<uint32_t> missing;
    uint32_t unresolved = x1::model_twin_bind(twin, key_a, x1::kPairingSameName, first_set, 3, &missing);
    ZTEST_CHECK(unresolved >= 1 && unresolved == windows.size() - 1);
    ZTEST_CHECK(std::find(missing.begin(), missing.end(), changed) != missing.end());
    ZTEST_CHECK(std::find(missing.begin(), missing.end(), head) == missing.end());
    ZTEST_CHECK_EQ(twin.materials[head].texture.image, 2);
    ZTEST_CHECK_EQ(twin.materials[head].texture.status, x1::kModelTextureResolved);
    ZTEST_CHECK_EQ(twin.materials[changed].texture.image, x1::kModelTwinImageUnresolved);
    ZTEST_CHECK_EQ(twin.materials[changed].texture.status, x1::kModelTextureNotInSet);
    /* A material without a reflection map has none to resolve. */
    ZTEST_CHECK_EQ(twin.materials[head].reflection.mode, 0);
    ZTEST_CHECK_EQ(twin.materials[head].reflection.status, x1::kModelTextureUnbound);

    /* A second set with every window: its indices go into the binding, the materials keep
     * those of the first. */
    ZTEST_CHECK_EQ(x1::model_twin_bind(twin, key_b, x1::kPairingPrefix, windows.data(), windows.size()), 0);
    ZTEST_CHECK_EQ(twin.bindings.size(), 2);
    ZTEST_CHECK_EQ(twin.materials[head].texture.image, 2);
    ZTEST_CHECK_EQ(twin.materials[changed].texture.status, x1::kModelTextureNotInSet);
    ZTEST_CHECK_EQ(twin.bindings[1].images.size(), twin.materials.size() * 2);
    ZTEST_CHECK_EQ(twin.bindings[1].images[head * 2], x1::find_texture_window(windows, head_window));
    ZTEST_CHECK_EQ(twin.bindings[1].images[changed * 2], x1::find_texture_window(windows, changed_window));
    ZTEST_CHECK_EQ(twin.bindings[1].images[head * 2 + 1], x1::kModelTwinImageUnresolved);
    ZTEST_CHECK_EQ(twin.bindings[0].images[head * 2], 2);
    ZTEST_CHECK_EQ(twin.bindings[0].images[changed * 2], x1::kModelTwinImageUnresolved);

    /* The bindings survive the twin's bytes. */
    std::vector<uint8_t> bytes, damaged;
    ModelTwin back;
    ZTEST_CHECK(x1::write_model_twin(twin, bytes, error));
    ZTEST_CHECK(x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
    ZTEST_CHECK_EQ(back.version, x1::kModelTwinVersion);
    ZTEST_CHECK_EQ(back.bindings.size(), 2);
    if (back.bindings.size() == 2) {
        ZTEST_CHECK(std::memcmp(back.bindings[0].set_key, key_a, 16) == 0);
        ZTEST_CHECK(std::memcmp(back.bindings[1].set_key, key_b, 16) == 0);
        ZTEST_CHECK_EQ(back.bindings[0].pairing, x1::kPairingSameName);
        ZTEST_CHECK_EQ(back.bindings[1].pairing, x1::kPairingPrefix);
        ZTEST_CHECK(back.bindings[0].images == twin.bindings[0].images);
        ZTEST_CHECK(back.bindings[1].images == twin.bindings[1].images);
        ZTEST_CHECK_EQ(back.materials[head].texture.image, 2);
        ZTEST_CHECK_EQ(back.materials[changed].texture.status, x1::kModelTextureNotInSet);
    }

    /* Refused: a binding without its images, and a material that disagrees with binding 0. */
    ModelTwin bad = twin;
    bad.bindings[1].images.pop_back();
    ZTEST_CHECK(!x1::write_model_twin(bad, damaged, error));
    bad = twin;
    bad.materials[head].texture.image = 1;
    ZTEST_CHECK(!x1::write_model_twin(bad, damaged, error));
    ZTEST_CHECK(error.find("binding") != std::string::npos);
    bad = twin;
    bad.materials[changed].texture.status = x1::kModelTextureResolved;
    ZTEST_CHECK(!x1::write_model_twin(bad, damaged, error));

    /* The material record of version 6 keeps the upper words of TEX1, that of version 5 the
     * distance fade and the opacity track, that of version 4 the scroll, that of version 3 the
     * fields before it. */
    for (uint32_t version : {x1::kModelTwinVersionExtended, x1::kModelTwinVersionScroll, x1::kModelTwinVersionFade,
                             x1::kModelTwinVersionLevels}) {
        ModelTwin scrolled = twin;
        scrolled.version = version;
        scrolled.materials[head].u_scale = 0.125f;
        scrolled.materials[head].v_scale = 0.25f;
        const uint8_t slots[4] = {5, 9, 0xFF, 2};
        std::memcpy(scrolled.materials[head].scroll_slots, slots, 4);
        scrolled.materials[head].second_u_scale = 0.0625f;
        scrolled.materials[head].second_v_scale = -0.5f;
        scrolled.materials[head].fade_start = 13.0f;
        scrolled.materials[head].fade_range = 37.0f;
        scrolled.materials[head].opacity_slot = 20;
        if (version == x1::kModelTwinVersionLevels)
            scrolled.materials[head].filter_upper[0] = 0xFFFFFFC7u; /* K = -3.5625 */
        ZTEST_CHECK(x1::write_model_twin(scrolled, bytes, error));
        ZTEST_CHECK(x1::parse_model_twin(bytes.data(), bytes.size(), back, error));
        ZTEST_CHECK_EQ(back.version, version);
        const x1::ModelTwinMaterial &m = back.materials[head];
        ZTEST_CHECK(m.u_scale == 0.125f && m.v_scale == 0.25f);
        ZTEST_CHECK(std::memcmp(m.scroll_slots, slots, 4) == 0);
        if (version >= x1::kModelTwinVersionScroll)
            ZTEST_CHECK(m.second_u_scale == 0.0625f && m.second_v_scale == -0.5f);
        else
            ZTEST_CHECK(m.second_u_scale == 0.0f && m.second_v_scale == 0.0f);
        if (version >= x1::kModelTwinVersionFade)
            ZTEST_CHECK(m.fade_start == 13.0f && m.fade_range == 37.0f && m.opacity_slot == 20);
        else
            ZTEST_CHECK(m.fade_start == 0.0f && m.fade_range == 0.0f && m.opacity_slot == 0xFF);
        ZTEST_CHECK_EQ(m.filter_upper[0], version == x1::kModelTwinVersionLevels ? 0xFFFFFFC7u : 0u);
    }
}

} // namespace

int main() {
    test_registers();
    test_float_layout();
    test_map_layout();
    test_damaged_files();
    test_damaged_twins();
    test_bindings();
    ZTEST_END();
}
