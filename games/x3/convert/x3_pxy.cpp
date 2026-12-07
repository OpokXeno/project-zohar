#include "x3_pxy.h"

namespace x3 {

namespace {

uint32_t u32_at(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

const size_t kHeaderSecondModel = 0xD0, kHeaderWater = 0xC0;

} // namespace

void model_chain(const uint8_t *data, size_t size, std::vector<ModelPlace> &places) {
    size_t offset = 0;
    for (uint32_t ordinal = 0; offset < size; ordinal++) {
        size_t length = 0;
        if (!zgc::is_pxy(data + offset, size - offset, length))
            return;
        places.push_back({offset, length, ordinal});
        /* The second model's offset counts from the start of the model that names it. A zero or an
         * offset that does not move forward ends the chain. */
        const uint32_t next = u32_at(data + offset + kHeaderSecondModel);
        if (next == 0 || next >= size - offset)
            return;
        offset += next;
    }
}

void scan_models(const uint8_t *data, size_t size, std::vector<ModelPlace> &places) {
    for (size_t at = 0; at + 16 <= size;) {
        size_t length = 0;
        if (!zgc::is_pxy(data + at, size - at, length)) {
            at += 16;
            continue;
        }
        const size_t first = places.size();
        model_chain(data + at, size - at, places);
        size_t end = at + 16;
        for (size_t i = first; i < places.size(); i++) {
            places[i].offset += at;
            if (places[i].offset + places[i].length > end)
                end = places[i].offset + places[i].length;
        }
        at = (end + 15) & ~static_cast<size_t>(15);
    }
}

void PxyForms::add(const zgc::PxyFile &model, const uint8_t *data, uint32_t ordinal) {
    models++;
    map_models += (model.flags & 1) ? 1 : 0;
    second_models += ordinal ? 1 : 0;
    no_water += u32_at(data + kHeaderWater) == 0 ? 1 : 0;
    for (const zgc::PxyMesh &mesh : model.meshes) {
        for (const zgc::PxyMaterial &m : mesh.materials) {
            materials++;
            vertex_format[m.vertex_format]++;
            frame_materials += m.frames.empty() ? 0 : 1;
        }
        for (const zgc::PxyBatch &b : mesh.batches) {
            batches++;
            fixed_point_batches += b.fixed_point ? 1 : 0;
            no_normal_batches += b.no_normals ? 1 : 0;
            float_batches += (!b.fixed_point && !b.no_normals) ? 1 : 0;
            if (b.no_normals)
                ((model.flags & 1) ? no_normal_map_batches : no_normal_lit_batches)++;
        }
    }
}

void PxyForms::merge(const PxyForms &o) {
    models += o.models;
    map_models += o.map_models;
    second_models += o.second_models;
    no_water += o.no_water;
    materials += o.materials;
    for (const auto &v : o.vertex_format)
        vertex_format[v.first] += v.second;
    batches += o.batches;
    float_batches += o.float_batches;
    fixed_point_batches += o.fixed_point_batches;
    no_normal_batches += o.no_normal_batches;
    no_normal_map_batches += o.no_normal_map_batches;
    no_normal_lit_batches += o.no_normal_lit_batches;
    frame_materials += o.frame_materials;
}

uint32_t unknown_vertex_format(const zgc::PxyFile &model) {
    uint32_t unknown = 0;
    for (const zgc::PxyMesh &mesh : model.meshes)
        for (const zgc::PxyMaterial &m : mesh.materials)
            unknown |= m.vertex_format & ~kPxyKnownVertexFormat;
    return unknown;
}

} // namespace x3
