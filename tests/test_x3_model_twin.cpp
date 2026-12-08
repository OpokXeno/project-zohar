/* Episode III's model twins: the two new vertex forms of its models (fixed point, and without normals)
 * read from made batch streams the way the vector unit writes its memory, the vertex-format word kept
 * in the twin, and, when Episode III's converted data are there, every fixed-point vertex of the
 * characters and weapons inside the bounding box its model states and every model of the packs given
 * a twin. */
#include "engine/zgc_model_twin.h"
#include "engine/zgc_pxy_twin.h"
#include "x3_model_twin.h"
#include "x3_pxy.h"
#include "x3_xc.h"
#include "zohar/zfs.h"
#include "ztest.h"

#include <cmath>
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

/* A batch stream: each batch opens with STCYCL and ends with MSCNT. */
struct Stream {
    std::vector<uint32_t> words;
    void open() { words.push_back(0x01000404u); }
    void unpack32(uint32_t address, const std::vector<std::vector<uint32_t>> &rows) {
        words.push_back(0x6C000000u | static_cast<uint32_t>(rows.size()) << 16 | address);
        for (const std::vector<uint32_t> &row : rows)
            for (int l = 0; l < 4; l++)
                words.push_back(row[l]);
    }
    /* V4-16, signed: four 16-bit lanes a row. */
    void unpack16(uint32_t address, const std::vector<std::vector<int16_t>> &rows) {
        words.push_back(0x6D000000u | static_cast<uint32_t>(rows.size()) << 16 | address);
        std::vector<uint16_t> halves;
        for (const std::vector<int16_t> &row : rows)
            for (int l = 0; l < 4; l++)
                halves.push_back(static_cast<uint16_t>(row[l]));
        for (size_t i = 0; i < halves.size(); i += 2)
            words.push_back(halves[i] | static_cast<uint32_t>(i + 1 < halves.size() ? halves[i + 1] : 0) << 16);
    }
    /* S-32: one lane a row. */
    void unpack_scalar(uint32_t address, const std::vector<uint32_t> &values) {
        words.push_back(0x60000000u | static_cast<uint32_t>(values.size()) << 16 | address);
        for (uint32_t v : values)
            words.push_back(v);
    }
    void close() { words.push_back(0x17000000u); }
};

void material_batch(Stream &s, uint32_t vertex_format) {
    std::vector<std::vector<uint32_t>> rows(15, std::vector<uint32_t>(4, 0));
    rows[0] = {7, 0, 0, bits(1.0f)};
    rows[1] = {7, 0, 0, bits(1.0f)};
    rows[10] = {0, vertex_format, 0, bits(1.0f)}; /* the flags and the vertex-format word */
    rows[12] = {bits(0.5f), bits(0.25f), bits(0.75f), bits(1.0f)};
    rows[13] = {bits(0.0f), bits(1.0f), bits(0.0f), bits(1.0f)};
    s.open();
    s.unpack32(0, rows);
    s.close();
}

const float kScale = 1.1f;
/* The fixed-point rows of vertex v: position, then normal. */
std::vector<int16_t> fixed_position(uint32_t v) { return {int16_t(4097 + v), int16_t(-2048), int16_t(-1 - int(v)), 2048}; }
std::vector<int16_t> fixed_normal(uint32_t v) { return {0, 4096, int16_t(-4096), int16_t(1024 * v + 1)}; }

/* A batch of 3 fixed-point vertices: header z the scale, positions and normals V4-16 at 1. */
void fixed_batch(Stream &s) {
    const uint32_t n = 3;
    s.open();
    s.unpack32(0, {{n | 0x8000u, 0, bits(kScale), 1}});
    std::vector<std::vector<int16_t>> rows;
    for (uint32_t v = 0; v < n; v++)
        rows.push_back(fixed_position(v));
    for (uint32_t v = 0; v < n; v++)
        rows.push_back(fixed_normal(v));
    s.unpack16(1, rows);
    std::vector<std::vector<uint32_t>> colors(n, {0x80, 0x40, 0x20, 0x80});
    s.unpack32(2 * n + 1, colors);
    s.close();
}

/* A batch of 4 vertices without normals: the header and the positions, then t alone (S-32) with the
 * strip bit on vertex 2, then the colours. */
const float kT[4] = {0.25f, 0.5f, 0.75f, 1.0f};
void map_batch(Stream &s) {
    const uint32_t n = 4;
    std::vector<std::vector<uint32_t>> rows(1 + n, std::vector<uint32_t>(4, 0));
    rows[0] = {n | 0x8000u, 3, 0, 1};
    for (uint32_t v = 0; v < n; v++)
        rows[1 + v] = {bits(float(v)), bits(2.0f), bits(3.0f), bits(0.125f)};
    std::vector<uint32_t> t;
    for (uint32_t v = 0; v < n; v++)
        t.push_back(bits(kT[v]) | (v == 2 ? 1u : 0u));
    s.open();
    s.unpack32(0, rows);
    s.unpack_scalar(n + 1, t);
    s.unpack32(2 * n + 1, std::vector<std::vector<uint32_t>>(n, {1, 2, 3, 4}));
    s.close();
}

std::vector<uint8_t> model_file(uint32_t second_format = zgc::kPxyVertexDepthOffset) {
    Stream s;
    material_batch(s, zgc::kPxyVertexFixedPoint);
    fixed_batch(s);
    material_batch(s, second_format);
    map_batch(s);
    const size_t header = 0x4b0, ranges = header, stream_at = ranges + 0x40;
    const size_t mesh_at = stream_at + ((s.words.size() * 4 + 15) & ~size_t{15});
    std::vector<uint8_t> b(mesh_at + 0x20, 0);
    std::memcpy(b.data(), "pxy", 4);
    put_u32(b, 4, bits(0.15f));
    put_u32(b, 0x0c, static_cast<uint32_t>(b.size()));
    std::memcpy(b.data() + 0x10, "forms", 5);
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

/* The product as the vector unit rounds it: toward zero. */
float truncated_product(float a, float b) {
    const double exact = double(a) * double(b);
    float f = float(exact);
    if (std::fabs(double(f)) > std::fabs(exact))
        f = std::nextafter(f, 0.0f);
    return f;
}

void test_forms() {
    const std::vector<uint8_t> data = model_file();
    x3::ModelTwinResult result;
    std::string error;
    ZTEST_CHECK(x3::build_model_twin(data.data(), data.size(), result, error));
    const zgc::PxyFile &file = result.model;
    ZTEST_CHECK_EQ(file.meshes.size(), 1u);
    if (file.meshes.size() != 1)
        return;
    const zgc::PxyMesh &mesh = file.meshes[0];
    ZTEST_CHECK_EQ(mesh.vertex_count, 7u);
    ZTEST_CHECK_EQ(mesh.batches.size(), 2u);
    ZTEST_CHECK(mesh.batches[0].fixed_point && !mesh.batches[0].no_normals);
    ZTEST_CHECK(!mesh.batches[1].fixed_point && mesh.batches[1].no_normals);
    ZTEST_CHECK_EQ(mesh.materials[0].vertex_format, zgc::kPxyVertexFixedPoint);
    /* Fixed point: ITOF12, and x, y, z of the position times the scale, rounded toward zero. */
    bool fixed_ok = true;
    for (uint32_t v = 0; v < 3; v++) {
        const std::vector<int16_t> p = fixed_position(v), q = fixed_normal(v);
        for (int l = 0; l < 4; l++) {
            const float itof = float(p[l]) / 4096.0f;
            const float want = l < 3 ? truncated_product(itof, kScale) : itof;
            fixed_ok = fixed_ok && mesh.positions[v * 4 + l] == want && mesh.normals[v * 4 + l] == float(q[l]) / 4096.0f;
        }
        fixed_ok = fixed_ok && mesh.restart[v] == 0;
    }
    ZTEST_CHECK(fixed_ok);
    /* 4097 / 4096 times 1.1 is not exact, and its nearest float lies above it: the truncated one differs. */
    ZTEST_CHECK(mesh.positions[0] != float(double(4097.0 / 4096.0) * double(kScale)));
    /* Without normals: t replicated into the normal, the strip bit read from it. */
    bool map_ok = true;
    for (uint32_t v = 0; v < 4; v++) {
        float t;
        const uint32_t word = bits(kT[v]) | (v == 2 ? 1u : 0u);
        std::memcpy(&t, &word, 4);
        for (int l = 0; l < 4; l++)
            map_ok = map_ok && mesh.normals[(3 + v) * 4 + l] == t;
        map_ok = map_ok && mesh.restart[3 + v] == (v == 2 ? 1 : 0);
    }
    ZTEST_CHECK(map_ok);
    /* The twin: two runs for the map batch, the vertex-format words kept, mixed no-normal batch
     * vertices written with zero normals instead of replicated (t, t, t), read back the same. */
    zgc::ModelTwin twin;
    ZTEST_CHECK(zgc::parse_model_twin(result.twin.data(), result.twin.size(), twin, error));
    ZTEST_CHECK_EQ(twin.runs.size(), 3u);
    ZTEST_CHECK_EQ(twin.blocks.size(), 1u);
    if (twin.blocks.size() == 1) {
        ZTEST_CHECK((twin.blocks[0].arrays & zgc::kModelTwinNormals) != 0);
        ZTEST_CHECK_EQ(twin.normals.size(), 7u * 3u);
        bool mixed_normals_ok = twin.normals.size() == 7u * 3u;
        for (uint32_t v = 3; mixed_normals_ok && v < 7; v++) {
            mixed_normals_ok = twin.normals[v * 3 + 0] == 0.0f && twin.normals[v * 3 + 1] == 0.0f &&
                               twin.normals[v * 3 + 2] == 0.0f;
        }
        ZTEST_CHECK(mixed_normals_ok);
    }
    bool formats = false, depth = false;
    for (const zgc::ModelTwinMaterial &m : twin.materials) {
        formats = formats || m.vertex_format == zgc::kPxyVertexFixedPoint;
        depth = depth || m.vertex_format == zgc::kPxyVertexDepthOffset;
    }
    ZTEST_CHECK(formats && depth);
    /* A vertex-format bit no program reads refuses the model. */
    const std::vector<uint8_t> odd = model_file(0x11);
    x3::ModelTwinResult refused;
    ZTEST_CHECK(!x3::build_model_twin(odd.data(), odd.size(), refused, error));
    ZTEST_CHECK_EQ(refused.unknown_format, 0x10u);
}

void test_pxy_repairs() {
    const uint32_t qnan_bits = 0xFFC00000u;
    float qnan = 0.0f;
    std::memcpy(&qnan, &qnan_bits, 4);

    std::vector<uint8_t> raw(0x4b0, 0);
    std::memcpy(raw.data(), "pxy", 4);
    put_u32(raw, 0x3c, 0x4b0);
    put_u32(raw, 0x4c, 0x4b0);

    zgc::PxyFile file;
    file.file_size = raw.size();
    file.name = "repairs";

    auto make_strip_mesh = [&](const std::vector<float> &face_vecs, bool pure_no_normals, bool wide_qnan_normals) {
        zgc::PxyMesh mesh;
        mesh.materials.resize(1);
        const uint32_t count = static_cast<uint32_t>(face_vecs.empty() ? 3 : face_vecs.size() / 4);
        mesh.vertex_count = count;
        zgc::PxyBatch batch;
        batch.material = 0;
        batch.first_vertex = 0;
        batch.vertex_count = count;
        batch.face_vectors = !face_vecs.empty();
        batch.no_normals = pure_no_normals;
        mesh.batches.push_back(batch);
        if (pure_no_normals)
            mesh.no_normal_batches = 1;
        mesh.has_face_vectors = !face_vecs.empty();

        /* Strip vertices matching three non-overlapping triangles:
         *   tri 0 (i=2, even): strip_geo = (0, 0, -10000) -> unit (0, 0, -1)
         *   tri 1 (i=3, odd):  strip_geo = (0, 0, -10000) -> unit (0, 0, -1)
         *   tri 2 (i=4, even): strip_geo = (0, 0, +10000) -> unit (0, 0, +1) */
        static const float kPos[5][4] = {
            {60, 100, 0, 0}, {160, 100, 0, 0}, {60, 200, 0, 0}, {160, 200, 0, 0}, {260, 100, 0, 0},
        };
        for (uint32_t v = 0; v < count; v++) {
            mesh.positions.insert(mesh.positions.end(), kPos[v], kPos[v] + 4);
            const float nval = wide_qnan_normals ? qnan : (pure_no_normals ? 0.5f : 0.0f);
            mesh.normals.insert(mesh.normals.end(), {nval, nval, wide_qnan_normals ? qnan : (pure_no_normals ? 0.5f : 1.0f), 0.5f});
            mesh.restart.push_back(v == 0 ? 1 : 0);
            mesh.colors.insert(mesh.colors.end(), {128, 128, 128, 128});
            mesh.emboss_vectors.insert(mesh.emboss_vectors.end(), 9, 0.0f);
        }
        mesh.face_vectors = face_vecs;
        return mesh;
    };

    /* Mesh 0: majority finite face-normal sign +1; tri 1 and tri 2 are -qNaN. */
    file.meshes.push_back(make_strip_mesh({qnan, qnan, qnan, 0, qnan, qnan, qnan, 0, 0, 0, -1, 0,
                                           qnan, qnan, qnan, 0, qnan, qnan, qnan, 0},
                                          false, false));
    /* Mesh 1: majority finite face-normal sign -1; tri 1 and tri 2 are -qNaN. */
    file.meshes.push_back(make_strip_mesh({qnan, qnan, qnan, 0, qnan, qnan, qnan, 0, 0, 0, 1, 0,
                                           qnan, qnan, qnan, 0, qnan, qnan, qnan, 0},
                                          false, false));
    /* Mesh 2: all -qNaN face normals -> default sign +1. */
    file.meshes.push_back(make_strip_mesh({qnan, qnan, qnan, 0, qnan, qnan, qnan, 0, qnan, qnan, qnan, 0},
                                          false, false));
    /* Mesh 3: raw 0xffc00000 vertex normals -> wide-normal stand-in (-1.5 * 2^96). */
    file.meshes.push_back(make_strip_mesh({}, false, true));
    /* Mesh 4: pure no_normals mesh -> kModelTwinNormals omitted. */
    file.meshes.push_back(make_strip_mesh({}, true, false));

    zgc::ModelTwin twin;
    std::string error;
    ZTEST_CHECK(zgc::build_model_twin(file, raw.data(), twin, error));
    ZTEST_CHECK_EQ(twin.blocks.size(), 5u);
    if (twin.blocks.size() != 5)
        return;

    auto fn_at = [&](size_t block_idx, uint32_t v) -> const float * {
        return &twin.face_normals[(static_cast<size_t>(twin.blocks[block_idx].first[4]) + v) * 3];
    };
    auto vec3_near = [](const float *a, float x, float y, float z) {
        return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]) &&
               std::fabs(a[0] - x) < 1e-5f && std::fabs(a[1] - y) < 1e-5f && std::fabs(a[2] - z) < 1e-5f;
    };

    /* Block 0 (+1): i<2 zeroed, tri 0 finite (0,0,-1), tri 1 repaired (0,0,-1), tri 2 repaired (0,0,+1). */
    ZTEST_CHECK(vec3_near(fn_at(0, 0), 0, 0, 0));
    ZTEST_CHECK(vec3_near(fn_at(0, 1), 0, 0, 0));
    ZTEST_CHECK(vec3_near(fn_at(0, 2), 0, 0, -1));
    ZTEST_CHECK(vec3_near(fn_at(0, 3), 0, 0, -1));
    ZTEST_CHECK(vec3_near(fn_at(0, 4), 0, 0, 1));

    /* Block 1 (-1): tri 0 finite (0,0,+1), tri 1 repaired (0,0,+1), tri 2 repaired (0,0,-1). */
    ZTEST_CHECK(vec3_near(fn_at(1, 2), 0, 0, 1));
    ZTEST_CHECK(vec3_near(fn_at(1, 3), 0, 0, 1));
    ZTEST_CHECK(vec3_near(fn_at(1, 4), 0, 0, -1));

    /* Block 2 (all -qNaN -> default +1): tri 0 repaired (0,0,-1). */
    ZTEST_CHECK(vec3_near(fn_at(2, 0), 0, 0, 0));
    ZTEST_CHECK(vec3_near(fn_at(2, 1), 0, 0, 0));
    ZTEST_CHECK(vec3_near(fn_at(2, 2), 0, 0, -1));

    /* Block 3: 0xffc00000 converted to finite wide-normal stand-in (-1.5 * 2^96). */
    const float expected_wide = static_cast<float>(std::ldexp(-1.5, 96));
    const float *wn = &twin.normals[static_cast<size_t>(twin.blocks[3].first[0]) * 3];
    ZTEST_CHECK(std::isfinite(wn[0]) && std::isfinite(wn[1]) && std::isfinite(wn[2]));
    ZTEST_CHECK(wn[0] == expected_wide && wn[1] == expected_wide && wn[2] == expected_wide);

    /* Block 4: pure no_normals mesh omits kModelTwinNormals completely. */
    ZTEST_CHECK((twin.blocks[4].arrays & zgc::kModelTwinNormals) == 0);
}

void test_data(bool &ran) {
#ifdef ZOHAR_X3_DATA_DIR
    int open_error = 0;
    ZpkPack *pack = zpk_open(ZOHAR_X3_DATA_DIR "/main.zpk", &open_error);
    if (!pack)
        return;
    ran = true;
    uint64_t fixed = 0, outside = 0, models = 0, failed = 0;
    std::vector<uint8_t> data, payload;
    for (uint64_t index = 0; index < zpk_entry_count(pack); index++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, index, &info) != Z_OK)
            continue;
        const std::string path = info.key;
        if (path.size() < 4 || (path.compare(path.size() - 4, 4, ".chr") && path.compare(path.size() - 4, 4, ".wpn")))
            continue;
        data.resize(info.size);
        std::string why;
        x3::XcHeader header;
        std::vector<x3::XcSection> sections;
        if (zpk_read(pack, index, 0, data.data(), data.size()) != Z_OK ||
            !x3::xc_unpack(data.data(), data.size(), payload, why, &header) ||
            !x3::xc_sections(header, payload.data(), payload.size(), sections, why))
            continue;
        for (const x3::XcSection &s : sections) {
            if (s.name != "pxy" || s.size == 0)
                continue;
            x3::ModelTwinResult result;
            models++;
            if (!x3::build_model_twin(payload.data() + s.offset, s.size, result, why)) {
                failed++;
                continue;
            }
            const zgc::PxyFile &m = result.model;
            for (const zgc::PxyMesh &mesh : m.meshes)
                for (const zgc::PxyBatch &b : mesh.batches)
                    for (uint32_t v = 0; b.fixed_point && v < b.vertex_count; v++) {
                        fixed++;
                        const float *p = &mesh.positions[(b.first_vertex + v) * 4];
                        for (int l = 0; l < 3; l++) {
                            const float margin = 0.02f * (m.box_max[l] - m.box_min[l]) + 1e-3f;
                            if (p[l] < m.box_min[l] - margin || p[l] > m.box_max[l] + margin) {
                                outside++;
                                break;
                            }
                        }
                    }
        }
    }
    zpk_close(pack);
    std::printf("characters and weapons: %llu models, %llu without a twin, %llu fixed-point vertices, %llu outside "
                "their box\n",
                (unsigned long long)models, (unsigned long long)failed, (unsigned long long)fixed,
                (unsigned long long)outside);
    ZTEST_CHECK_EQ(failed, 0u);
    ZTEST_CHECK(fixed > 0);
    ZTEST_CHECK_EQ(outside, 0u);
#else
    (void)ran;
#endif
}

} // namespace

int main() {
    test_forms();
    test_pxy_repairs();
    bool ran = false;
    test_data(ran);
    if (!ran && ztest_failures == 0) {
        std::printf("%d checks on made data passed, no Episode III data: skipped\n", ztest_checks);
        return 77;
    }
    ZTEST_END();
}
