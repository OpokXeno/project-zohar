#include "engine/zgc_pxy.h"

#include <cmath>

#include <cstring>

namespace zgc {

namespace {

const size_t kHeaderSize = 0x4b0, kRangeSize = 0x20, kTableMaterialSize = 0x60, kGeometrySize = 0x70,
             kMatrixSize = 0x40, kMeshEntrySize = 0x20, kPartSize = 0x60;
const uint32_t kMaxCount = 1u << 20;
/* The commands of a mesh stream. */
const uint32_t kVifNop = 0x00, kVifStcycl = 0x01, kVifMscnt = 0x17, kVifUnpack = 0x60;
/* The memory of the vertex program a batch is unpacked to, in quadwords. */
const uint32_t kBatchQuadwords = 1024;

uint32_t u32_at(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}
float f32_at(const uint8_t *p) {
    uint32_t bits = u32_at(p);
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}
float as_float(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}
std::string text_at(const uint8_t *p, size_t room) {
    const char *text = reinterpret_cast<const char *>(p);
    std::string out(text, strnlen(text, room));
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}
void floats_at(const uint8_t *p, float *out, size_t count) {
    for (size_t i = 0; i < count; i++)
        out[i] = f32_at(p + i * 4);
}

/* The memory of one batch: the words the unpack commands wrote, and which quadwords they wrote. */
struct BatchMemory {
    uint32_t words[kBatchQuadwords][4];
    uint8_t written[kBatchQuadwords];
    uint32_t top; /* one past the highest quadword written */
    void clear() {
        std::memset(written, 0, sizeof(written));
        top = 0;
    }
};

/* ITOF12 of the vector unit: the word as a signed integer with 12 fraction bits. Exact for the
 * 16-bit values the files hold. */
float itof12(uint32_t bits) {
    return static_cast<float>(static_cast<int32_t>(bits)) * (1.0f / 4096.0f);
}

/* A product as the vector unit gives it: rounded toward zero, and zero below the smallest normal
 * magnitude (engine/zgs_console_float.h, rules R2 and R7). The double product of two floats is exact. */
float console_multiply(float a, float b) {
    const double exact = static_cast<double>(a) * static_cast<double>(b);
    float result = static_cast<float>(exact);
    if (std::fabs(static_cast<double>(result)) > std::fabs(exact))
        result = std::nextafter(result, 0.0f);
    if (std::fabs(result) < 1.17549435e-38f)
        result = 0.0f;
    return result;
}

uint64_t row_value(const uint32_t row[4]) {
    return row[0] | static_cast<uint64_t>(row[1]) << 32;
}

} // namespace

bool is_pxy(const uint8_t *data, size_t size, size_t &length) {
    if (size < kHeaderSize || data[0] != 'p' || data[1] != 'x' || data[2] != 'y' || data[3] != 0)
        return false;
    length = u32_at(data + 0x0c);
    return length >= kHeaderSize && length <= size;
}

bool PxyFile::fail(const std::string &text) {
    error_ = text;
    return false;
}

bool PxyFile::read_mesh(const uint8_t *data, size_t size, PxyMesh &mesh, const std::string &name) {
    static thread_local BatchMemory memory;
    uint64_t end = static_cast<uint64_t>(mesh.offset) + static_cast<uint64_t>(mesh.quadwords) * 16;
    if (mesh.offset % 4 != 0 || end > size)
        return fail(name + " has its data outside the file");
    size_t at = mesh.offset;
    bool open = false;
    int32_t material = -1;
    memory.clear();
    while (at + 4 <= end) {
        uint32_t code = u32_at(data + at);
        uint32_t command = code >> 24, count = (code >> 16) & 0xff, immediate = code & 0xffff;
        at += 4;
        if (command == kVifNop)
            continue;
        if (command == kVifStcycl) {
            memory.clear();
            open = true;
            continue;
        }
        if ((command & 0x60) == kVifUnpack) {
            uint32_t lanes = ((command >> 2) & 3) + 1, shift = command & 3;
            uint32_t rows = count ? count : 256, address = immediate & 0x3ff;
            if (!open || shift > 2 || (command & 0x10))
                return fail(name + " has an unpack the reader does not know");
            /* Bit 14 of the immediate: the 16-bit and 8-bit lanes widen without their sign. */
            const bool widen_unsigned = (immediate & 0x4000) != 0;
            uint32_t lane_bytes = 4u >> shift;
            size_t bytes = (static_cast<size_t>(rows) * lanes * lane_bytes + 3) & ~static_cast<size_t>(3);
            if (at + bytes > end || address + rows > kBatchQuadwords)
                return fail(name + " has an unpack outside its data");
            const uint8_t *source = data + at;
            for (uint32_t r = 0; r < rows; r++) {
                uint32_t *row = memory.words[address + r];
                for (uint32_t l = 0; l < 4; l++)
                    row[l] = 0;
                for (uint32_t l = 0; l < lanes; l++) {
                    const uint8_t *p = source + (static_cast<size_t>(r) * lanes + l) * lane_bytes;
                    if (lane_bytes == 4)
                        row[l] = u32_at(p);
                    else if (lane_bytes == 2)
                        row[l] = widen_unsigned ? static_cast<uint32_t>(p[0] | p[1] << 8)
                                                : static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(p[0] | p[1] << 8)));
                    else
                        row[l] = widen_unsigned ? p[0] : static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(p[0])));
                }
                /* One lane (S-32, S-16, S-8) is written to all four. */
                if (lanes == 1)
                    row[1] = row[2] = row[3] = row[0];
                memory.written[address + r] = static_cast<uint8_t>(lanes);
            }
            if (address + rows > memory.top)
                memory.top = address + rows;
            at += bytes;
            continue;
        }
        if (command != kVifMscnt)
            return fail(name + " has a command the reader does not know");
        if (!open || memory.top == 0 || !memory.written[0])
            return fail(name + " ends a batch without data");
        open = false;
        const uint32_t *head = memory.words[0];
        if (!(head[0] & 0x8000)) {
            /* A material batch. */
            PxyMaterial m;
            uint32_t rows = memory.words[1][0] & 0x7fff, second = 2 + rows;
            if (rows < 7 || rows > 10 || second + 6 > memory.top)
                return fail(name + " has a material batch of a form the reader does not know");
            m.kind = head[0];
            m.word1 = head[1];
            m.word2 = head[2];
            m.u_scale = as_float(head[3]);
            m.v_scale = as_float(memory.words[1][3]);
            m.register_rows = rows;
            m.tex0 = row_value(memory.words[2]);
            m.tex0_second = row_value(memory.words[3]);
            m.clamp = row_value(memory.words[4]);
            m.alpha = row_value(memory.words[5]);
            m.alpha_second = memory.words[6][0];
            m.alpha_second_fix = as_float(memory.words[6][1]);
            m.tex1 = memory.words[7][0];
            m.tex1_upper[0] = memory.words[7][1];
            m.tex1_upper[1] = memory.words[7][3];
            m.tex1_second = memory.words[8][0];
            m.tex1_second_upper[0] = memory.words[8][1];
            m.tex1_second_upper[1] = memory.words[8][3];
            /* The rows past the seventh carry their register number: the clamp register of the
             * second texture, and the two registers with the addresses of the mipmap levels. */
            for (uint32_t row = 9; row < second; row++) {
                uint32_t number = memory.words[row][2];
                if (number == 0x09)
                    m.clamp_second = row_value(memory.words[row]);
                else if (number == 0x34)
                    m.miptbp1 = row_value(memory.words[row]);
                else if (number == 0x36)
                    m.miptbp2 = row_value(memory.words[row]);
                else
                    return fail(name + " has a material batch with a register the reader does not know");
            }
            const uint32_t(*tail)[4] = memory.words + second + 1;
            m.flags = tail[0][0];
            m.vertex_format = tail[0][1];
            m.value1 = as_float(tail[0][2]);
            m.opacity = as_float(tail[0][3]);
            for (int i = 0; i < 3; i++)
                m.highlight[i] = as_float(tail[1][i]);
            m.highlight_count = tail[1][3];
            for (int i = 0; i < 4; i++) {
                m.color[i] = as_float(tail[2][i]);
                m.window[i] = as_float(tail[3][i]);
            }
            /* The scroll: the quadword of each value in the words of the register rows that the
             * rasteriser does not read, and the lane in the next row's (the program turned the
             * quadword that many times). */
            const uint32_t scroll_words[4][2][2] = {{{2, 3}, {3, 3}}, {{4, 3}, {5, 3}}, {{2, 2}, {4, 2}}, {{5, 2}, {6, 2}}};
            for (int k = 0; k < 4; k++) {
                uint32_t quadword = memory.words[scroll_words[k][0][0]][scroll_words[k][0][1]] & 0xffff;
                uint32_t lane = memory.words[scroll_words[k][1][0]][scroll_words[k][1][1]] & 0xffff;
                m.scroll_slot[k] = quadword < 8 ? static_cast<uint8_t>(quadword * 4 + (lane & 3)) : kPxyScrollNone;
            }
            m.second_u_scale = as_float(memory.words[7][2]);
            m.second_v_scale = as_float(memory.words[8][2]);
            {
                /* The program read the quadword named by the fourth row's third word and turned it
                 * as many lanes as the last word of the row before the flags says. */
                uint32_t quadword = memory.words[3][2] & 0xffff;
                uint32_t lane = memory.words[second][3] & 0xffff;
                m.opacity_slot = quadword < 8 ? static_cast<uint8_t>(quadword * 4 + (lane & 3)) : kPxyScrollNone;
            }
            m.fade_start = as_float(tail[4][2]);
            m.fade_range = as_float(tail[4][3]);
            uint32_t frames = tail[4][0];
            if (second + 6 + frames > memory.top)
                return fail(name + " has a frame list outside its material batch");
            for (uint32_t f = 0; f < frames; f++)
                m.frames.push_back(row_value(memory.words[second + 6 + f]));
            m.quadwords = memory.top;
            mesh.materials.push_back(m);
            material = static_cast<int32_t>(mesh.materials.size()) - 1;
            continue;
        }
        /* A vertex batch. */
        uint32_t n = head[0] & 0x7fff, type = head[3];
        uint32_t skin = type >> 1;
        if (material < 0)
            return fail(name + " has vertices before its first material");
        if (n == 0 || 2 * n + 1 > memory.top || (skin != 0 && skin != 1 && skin != 2 && skin != 4))
            return fail(name + " has a vertex batch of a form the reader does not know");
        PxyBatch batch;
        batch.material = static_cast<uint32_t>(material);
        batch.first_vertex = mesh.vertex_count;
        batch.vertex_count = n;
        batch.vertex_type = type;
        batch.end_mark = head[1];
        bool per_vertex_color = (type & 1) != 0;
        uint32_t colors_at = 2 * n + 1, faces_at = 3 * n + 1, weights_at = 4 * n + 1, joints_at = 5 * n + 1;
        if (colors_at + (per_vertex_color ? n : 1) > kBatchQuadwords || !memory.written[colors_at])
            return fail(name + " has a vertex batch without colors");
        batch.face_vectors = skin == 0 && faces_at + n <= kBatchQuadwords && memory.written[faces_at] != 0;
        /* The embossed routines read three quadwords per vertex after the joint references. */
        const uint32_t emboss_at = 6 * n + 1, kind = mesh.materials[static_cast<size_t>(material)].kind;
        batch.emboss_vectors = (kind == 4 || kind == 9 || kind == 12) && emboss_at + 3 * n <= kBatchQuadwords &&
                               memory.written[emboss_at] != 0;
        if (skin != 0 && (joints_at + n > kBatchQuadwords || !memory.written[joints_at]))
            return fail(name + " has a skinned batch without joint references");
        if (skin >= 2 && (weights_at + n > kBatchQuadwords || !memory.written[weights_at]))
            return fail(name + " has a skinned batch without weights");
        /* The two new forms of Episode III (see zgc_pxy.h). */
        batch.fixed_point = (mesh.materials[static_cast<size_t>(material)].vertex_format & kPxyVertexFixedPoint) != 0;
        batch.no_normals = memory.written[n + 1] == 1;
        const float scale = as_float(head[2]);
        for (uint32_t v = 0; v < n; v++) {
            const uint32_t *position = memory.words[1 + v], *normal = memory.words[n + 1 + v];
            uint32_t normal_bits[4];
            for (int l = 0; l < 4; l++) {
                if (batch.fixed_point) {
                    /* ITOF12 of both, then the position's x, y and z times the header's scale. */
                    float p = itof12(position[l]), q = itof12(normal[l]);
                    mesh.positions.push_back(l < 3 ? console_multiply(p, scale) : p);
                    mesh.normals.push_back(q);
                    std::memcpy(&normal_bits[l], &q, 4);
                } else {
                    mesh.positions.push_back(as_float(position[l]));
                    mesh.normals.push_back(as_float(normal[l]));
                    normal_bits[l] = normal[l];
                }
            }
            mesh.restart.push_back(static_cast<uint8_t>(normal_bits[3] & 1));
            const uint32_t *color = memory.words[colors_at + (per_vertex_color ? v : 0)];
            for (int l = 0; l < 4; l++)
                mesh.colors.push_back(static_cast<uint8_t>(color[l]));
            for (int l = 0; l < 4; l++)
                mesh.face_vectors.push_back(batch.face_vectors ? as_float(memory.words[faces_at + v][l]) : 0.0f);
            for (uint32_t k = 0; k < 3; k++)
                for (int l = 0; l < 3; l++)
                    mesh.emboss_vectors.push_back(
                        batch.emboss_vectors ? as_float(memory.words[emboss_at + 3 * v + k][l]) : 0.0f);
            for (int l = 0; l < 4; l++) {
                float weight = 0.0f;
                if (skin == 1)
                    weight = l == 0 ? 1.0f : 0.0f;
                else if (skin >= 2 && static_cast<uint32_t>(l) < skin)
                    weight = as_float(memory.words[weights_at + v][l]);
                mesh.weights.push_back(weight);
                mesh.joints.push_back(skin != 0 ? static_cast<uint8_t>(memory.words[joints_at + v][l]) : 0xff);
            }
        }
        /* A vertex that starts a strip and the one after it close no triangle. */
        uint32_t since = 0;
        for (uint32_t v = 0; v < n; v++) {
            since = (v == 0 || mesh.restart[batch.first_vertex + v]) ? 0 : since + 1;
            if (since >= 2)
                mesh.triangle_count++;
        }
        mesh.skinned = mesh.skinned || skin != 0;
        mesh.has_face_vectors = mesh.has_face_vectors || batch.face_vectors;
        mesh.has_emboss_vectors = mesh.has_emboss_vectors || batch.emboss_vectors;
        mesh.fixed_point_batches += batch.fixed_point ? 1 : 0;
        mesh.no_normal_batches += batch.no_normals ? 1 : 0;
        mesh.vertex_count += n;
        mesh.batches.push_back(batch);
    }
    return true;
}

bool PxyFile::parse(const uint8_t *data, size_t size) {
    error_.clear();
    *this = PxyFile();
    size_t length = 0;
    if (!is_pxy(data, size, length))
        return fail("not a model file");
    size = length;
    version = f32_at(data + 4);
    flags = u32_at(data + 8);
    file_size = u32_at(data + 0x0c);
    name = text_at(data + 0x10, 0x20);
    layer_count = u32_at(data + 0x30);
    uint32_t material_count = u32_at(data + 0x38), mesh_offset = u32_at(data + 0x3c), part_offset = u32_at(data + 0x40);
    uint32_t part_count = u32_at(data + 0x48), mesh_count = u32_at(data + 0x50), range_offset = u32_at(data + 0x54);
    uint32_t material_offset = u32_at(data + 0x58), geometry_count = u32_at(data + 0x60);
    uint32_t joint_offset = u32_at(data + 0x64), part_matrix_offset = u32_at(data + 0x68);
    uint32_t geometry_offset = u32_at(data + 0x6c), default_joint_offset = u32_at(data + 0x70);
    joint_count = u32_at(data + 0x5c);
    floats_at(data + 0x80, sphere, 4);
    floats_at(data + 0x90, box_min, 4);
    floats_at(data + 0xa0, box_max, 4);
    stated_triangles = u32_at(data + 0xb4);
    second_model_offset = u32_at(data + 0xd0);
    auto table_ok = [&](uint64_t offset, uint64_t count, size_t element) {
        return count <= kMaxCount && offset <= size && count * element <= size - offset;
    };
    if (!table_ok(range_offset, 2, kRangeSize) || !table_ok(material_offset, material_count, kTableMaterialSize) ||
        !table_ok(geometry_offset, geometry_count, kGeometrySize) ||
        !table_ok(joint_offset, joint_count, kMatrixSize) || !table_ok(default_joint_offset, joint_count, kMatrixSize) ||
        !table_ok(part_matrix_offset, geometry_count, kMatrixSize) || !table_ok(mesh_offset, mesh_count, kMeshEntrySize) ||
        !table_ok(part_offset, part_count, kPartSize))
        return fail("a table is outside the file");
    opaque_first = u32_at(data + range_offset + 0x14);
    opaque_count = u32_at(data + range_offset + 0x18);
    translucent_first = u32_at(data + range_offset + kRangeSize + 0x14);
    translucent_count = u32_at(data + range_offset + kRangeSize + 0x18);
    table_materials.resize(material_count);
    for (uint32_t i = 0; i < material_count; i++) {
        const uint8_t *r = data + material_offset + static_cast<size_t>(i) * kTableMaterialSize;
        PxyTableMaterial &m = table_materials[i];
        m.name = text_at(r, 0x20);
        m.flags = u32_at(r + 0x20);
        m.type = u32_at(r + 0x24);
        m.texture_word = u32_at(r + 0x28);
        m.mode = u32_at(r + 0x2c);
        m.opacity = f32_at(r + 0x3c);
        floats_at(r + 0x40, m.window, 4);
    }
    geometry.resize(geometry_count);
    for (uint32_t i = 0; i < geometry_count; i++) {
        const uint8_t *r = data + geometry_offset + static_cast<size_t>(i) * kGeometrySize;
        geometry[i].name = text_at(r, 0x20);
        geometry[i].flags = u32_at(r + 0x20);
        for (size_t j = 0; j < 0x40 && r[0x30 + j] != 0; j++)
            geometry[i].joints.push_back(static_cast<uint8_t>(r[0x30 + j] - 1));
    }
    joint_base.resize(static_cast<size_t>(joint_count) * 16);
    joint_default.resize(static_cast<size_t>(joint_count) * 16);
    part_default.resize(static_cast<size_t>(geometry_count) * 16);
    floats_at(data + joint_offset, joint_base.data(), joint_base.size());
    floats_at(data + default_joint_offset, joint_default.data(), joint_default.size());
    floats_at(data + part_matrix_offset, part_default.data(), part_default.size());
    meshes.resize(mesh_count);
    for (uint32_t i = 0; i < mesh_count; i++) {
        const uint8_t *r = data + mesh_offset + static_cast<size_t>(i) * kMeshEntrySize;
        PxyMesh &mesh = meshes[i];
        mesh.offset = u32_at(r);
        mesh.quadwords = u32_at(r + 4);
        mesh.material_index = u32_at(r + 8);
        mesh.number = u32_at(r + 0x0c);
        floats_at(r + 0x10, mesh.sphere, 4);
        if (!read_mesh(data, size, mesh, "mesh " + std::to_string(i)))
            return false;
    }
    parts.resize(part_count);
    for (uint32_t i = 0; i < part_count; i++) {
        const uint8_t *r = data + part_offset + static_cast<size_t>(i) * kPartSize;
        PxyPart &p = parts[i];
        p.mesh = u32_at(r + 4) & 0xffff;
        p.layer = r[8];
        p.geometry = u32_at(r + 0x10);
        p.flag_index = u32_at(r + 0x14);
        p.flags = u32_at(r + 0x18);
        p.style_level = u32_at(r + 0x1c);
        floats_at(r + 0x20, p.bounds_min, 4);
        floats_at(r + 0x30, p.bounds_max, 4);
        floats_at(r + 0x40, p.sphere, 4);
        if (p.mesh >= mesh_count || p.geometry >= geometry_count)
            return fail("part " + std::to_string(i) + " names a mesh or a geometry record the file does not have");
    }
    return true;
}

} // namespace zgc