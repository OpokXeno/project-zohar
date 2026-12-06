/* The emboss vectors of Episode II's models: the three vectors per vertex that the embossed routines
 * of the vertex programs (material kinds 4, 9 and 12) read after the joint references, read from a
 * model's batch stream into the mesh and the model twin, and back from the twin. */
#include "engine/zgc_model_twin.h"
#include "x2_model_twin.h"
#include "x2_pxy.h"
#include "ztest.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

void put_u32(std::vector<uint8_t> &b, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++)
        b[at + i] = static_cast<uint8_t>(v >> (8 * i));
}
uint32_t bits(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

/* A batch stream: each batch opens with STCYCL, writes its rows with UNPACK V4-32 and ends with
 * MSCNT. */
struct Stream {
    std::vector<uint32_t> words;
    void open() { words.push_back(0x01000404u); }
    void unpack(uint32_t address, const std::vector<std::vector<uint32_t>> &rows) {
        words.push_back(0x6C000000u | static_cast<uint32_t>(rows.size()) << 16 | address);
        for (const std::vector<uint32_t> &row : rows)
            for (int l = 0; l < 4; l++)
                words.push_back(row[l]);
    }
    void close() { words.push_back(0x17000000u); }
};

/* A material batch of a kind, with seven register rows and nothing textured. */
void material_batch(Stream &s, uint32_t kind) {
    std::vector<std::vector<uint32_t>> rows(15, std::vector<uint32_t>(4, 0));
    rows[0] = {kind, 0, 0, bits(1.0f)};
    rows[1] = {7, 0, 0, bits(1.0f)};
    rows[12] = {bits(0.5f), bits(0.25f), bits(0.75f), bits(0.4f)}; /* the color, its alpha the emboss scale */
    rows[13] = {bits(2.0f), bits(3.0f), 0, 0};                     /* the window */
    s.open();
    s.unpack(0, rows);
    s.close();
}

/* The vector k of vertex v of batch b, lane l. */
float vector_value(uint32_t b, uint32_t v, uint32_t k, uint32_t l) {
    return static_cast<float>(b * 100 + v * 10 + k) + static_cast<float>(l) * 0.25f;
}

/* A vertex batch of n vertices with a color each, its emboss vectors written at 6n + 1 and nothing
 * between the colors and them. */
void vertex_batch(Stream &s, uint32_t b, uint32_t n) {
    std::vector<std::vector<uint32_t>> rows(1 + 3 * n, std::vector<uint32_t>(4, 0));
    rows[0] = {n | 0x8000u, b == 1 ? 3u : 0u, 0, 1};
    for (uint32_t v = 0; v < n; v++) {
        rows[1 + v] = {bits(static_cast<float>(v)), bits(1.0f), bits(2.0f), bits(0.5f)};
        rows[1 + n + v] = {bits(0.0f), bits(1.0f), bits(0.0f), bits(0.25f) | (v == 0 ? 1u : 0u)};
        rows[1 + 2 * n + v] = {0x80, 0x40, 0x20, 0x80};
    }
    std::vector<std::vector<uint32_t>> vectors(3 * n, std::vector<uint32_t>(4, 0));
    for (uint32_t v = 0; v < n; v++)
        for (uint32_t k = 0; k < 3; k++)
            for (uint32_t l = 0; l < 3; l++)
                vectors[3 * v + k][l] = bits(vector_value(b, v, k, l));
    s.open();
    s.unpack(0, rows);
    s.unpack(6 * n + 1, vectors);
    s.close();
}

/* A model file of one mesh: a kind 9 material with a batch of four vertices, then a kind 0
 * material whose batch has the same rows (the vectors are not read for it). */
std::vector<uint8_t> model_file() {
    Stream s;
    material_batch(s, 9);
    vertex_batch(s, 0, 4);
    material_batch(s, 0);
    vertex_batch(s, 1, 4);
    const size_t header = 0x4b0, ranges = header, stream_at = ranges + 0x40;
    const size_t mesh_at = stream_at + ((s.words.size() * 4 + 15) & ~size_t{15});
    std::vector<uint8_t> b(mesh_at + 0x20, 0);
    std::memcpy(b.data(), "pxy", 4);
    put_u32(b, 4, bits(1.0f));
    put_u32(b, 0x0c, static_cast<uint32_t>(b.size()));
    std::memcpy(b.data() + 0x10, "emboss", 6);
    put_u32(b, 0x3c, static_cast<uint32_t>(mesh_at));
    for (size_t at : {0x40, 0x58, 0x64, 0x68, 0x6c, 0x70})
        put_u32(b, at, static_cast<uint32_t>(header));
    put_u32(b, 0x4c, static_cast<uint32_t>(stream_at));
    put_u32(b, 0x50, 1);
    put_u32(b, 0x54, static_cast<uint32_t>(ranges));
    for (size_t i = 0; i < s.words.size(); i++)
        put_u32(b, stream_at + i * 4, s.words[i]);
    put_u32(b, mesh_at, static_cast<uint32_t>(stream_at));
    put_u32(b, mesh_at + 4, static_cast<uint32_t>((mesh_at - stream_at) / 16));
    return b;
}

void test_emboss_vectors() {
    const std::vector<uint8_t> data = model_file();
    x2::PxyFile file;
    ZTEST_CHECK(file.parse(data.data(), data.size()));
    ZTEST_CHECK_EQ(file.meshes.size(), 1u);
    if (file.meshes.size() != 1)
        return;
    const x2::PxyMesh &mesh = file.meshes[0];
    ZTEST_CHECK_EQ(mesh.vertex_count, 8u);
    ZTEST_CHECK(mesh.has_emboss_vectors);
    ZTEST_CHECK_EQ(mesh.batches.size(), 2u);
    ZTEST_CHECK(mesh.batches[0].emboss_vectors && !mesh.batches[1].emboss_vectors);
    ZTEST_CHECK_EQ(mesh.emboss_vectors.size(), 8u * 9);
    bool equal = mesh.emboss_vectors.size() == 8u * 9;
    for (uint32_t v = 0; v < 8 && equal; v++)
        for (uint32_t k = 0; k < 3; k++)
            for (uint32_t l = 0; l < 3; l++)
                equal = equal && mesh.emboss_vectors[v * 9 + k * 3 + l] == (v < 4 ? vector_value(0, v, k, l) : 0.0f);
    ZTEST_CHECK(equal);

    /* The twin holds them by vertex of the twin and gives them back. */
    zgc::ModelTwin twin, back;
    std::string error;
    ZTEST_CHECK(x2::build_model_twin(file, data.data(), twin, error));
    ZTEST_CHECK_EQ(twin.version, zgc::kModelTwinVersionEmboss);
    ZTEST_CHECK(twin.emboss_vectors == mesh.emboss_vectors);
    std::vector<uint8_t> bytes;
    ZTEST_CHECK(zgc::write_model_twin(twin, bytes, error));
    ZTEST_CHECK(zgc::parse_model_twin(bytes.data(), bytes.size(), back, error));
    ZTEST_CHECK(back.emboss_vectors == twin.emboss_vectors);
    ZTEST_CHECK(back.positions == twin.positions);

    /* A twin of version 6 still reads, without the section, and cannot carry the vectors. */
    zgc::ModelTwin old = twin;
    old.version = zgc::kModelTwinVersionLevels;
    ZTEST_CHECK(!zgc::write_model_twin(old, bytes, error));
    old.emboss_vectors.clear();
    ZTEST_CHECK(zgc::write_model_twin(old, bytes, error));
    ZTEST_CHECK(zgc::parse_model_twin(bytes.data(), bytes.size(), back, error));
    ZTEST_CHECK(back.emboss_vectors.empty() && back.positions == twin.positions);

    /* A section of another size than the vertices is refused. */
    zgc::ModelTwin bad = twin;
    bad.emboss_vectors.resize(bad.emboss_vectors.size() - 9);
    ZTEST_CHECK(!zgc::write_model_twin(bad, bytes, error));

    /* A model without the embossed kinds keeps no section. */
    std::vector<uint8_t> plain = data;
    for (size_t at = 0x4f0; at + 4 <= plain.size(); at += 4)
        if (plain[at] == 9 && plain[at + 1] == 0 && plain[at + 2] == 0 && plain[at + 3] == 0) {
            plain[at] = 0;
            break;
        }
    ZTEST_CHECK(file.parse(plain.data(), plain.size()) && x2::build_model_twin(file, plain.data(), twin, error));
    ZTEST_CHECK(!file.meshes.empty() && !file.meshes[0].has_emboss_vectors && twin.emboss_vectors.empty());
}

} // namespace

int main() {
    test_emboss_vectors();
    ZTEST_END();
}
