#include "engine/zgc_model_twin.h"

#include <algorithm>
#include <cstring>

namespace zgc {

namespace {

/* Element sizes of the sections in bytes. */
const size_t kSectionElement[kModelTwinSections] = {
    kModelTwinBlockSize,
    kModelTwinRunSize,
    kModelTwinMaterialSize,
    64,
    16,
    4,
    12,
    16,
    4,
    1,
    12,
    4,
    16,
    16,
    kModelTwinBindingSize,
    8,
    36,
};
enum Section {
    kSectionBlocks,
    kSectionRuns,
    kSectionMaterials,
    kSectionMatrices,
    kSectionPositions,
    kSectionTexT,
    kSectionNormals,
    kSectionFloatColors,
    kSectionByteColors,
    kSectionNormalIndices,
    kSectionFaceNormals,
    kSectionJointIndices,
    kSectionJointWeights,
    kSectionMorph,
    kSectionBindings,
    kSectionBindingImages,
    kSectionEmbossVectors,
};

/* The sections and the header of a twin of a version. */
uint32_t section_count(uint32_t version) {
    return version >= kModelTwinVersionEmboss ? kModelTwinSections : kModelTwinSections - 1;
}
size_t header_size(uint32_t version) {
    return version >= kModelTwinVersionEmboss ? kModelTwinHeaderSizeEmboss : kModelTwinHeaderSize;
}

/* Appends values to a byte vector. */
struct Writer {
    std::vector<uint8_t> &out;
    void u32(uint32_t v) {
        for (int i = 0; i < 4; i++)
            out.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
    void u16(uint16_t v) {
        out.push_back(static_cast<uint8_t>(v));
        out.push_back(static_cast<uint8_t>(v >> 8));
    }
    void u64(uint64_t v) {
        u32(static_cast<uint32_t>(v));
        u32(static_cast<uint32_t>(v >> 32));
    }
    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void f32(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, 4);
        u32(bits);
    }
    void bytes(const void *p, size_t n) {
        const uint8_t *b = static_cast<const uint8_t *>(p);
        out.insert(out.end(), b, b + n);
    }
};

/* Reads the same values back. The caller checks the bounds first. */
struct Reader {
    const uint8_t *p;
    void u32(uint32_t &v) {
        v = static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
            static_cast<uint32_t>(p[3]) << 24;
        p += 4;
    }
    void u16(uint16_t &v) {
        v = static_cast<uint16_t>(p[0] | p[1] << 8);
        p += 2;
    }
    void u64(uint64_t &v) {
        uint32_t lo, hi;
        u32(lo);
        u32(hi);
        v = lo | static_cast<uint64_t>(hi) << 32;
    }
    void i32(int32_t &v) {
        uint32_t u;
        u32(u);
        v = static_cast<int32_t>(u);
    }
    void f32(float &v) {
        uint32_t bits;
        u32(bits);
        std::memcpy(&v, &bits, 4);
    }
    void bytes(void *out, size_t n) {
        std::memcpy(out, p, n);
        p += n;
    }
};

/* One description of each record serves the writer and the reader. T is the record for the
 * reader and the const record for the writer. */
template <typename IO, typename T> void visit_floats(IO &io, T *values, size_t count) {
    for (size_t i = 0; i < count; i++)
        io.f32(values[i]);
}

template <typename IO, typename T> void visit_texture(IO &io, T &t) {
    io.u32(t.mode);
    io.u32(t.image);
    io.u32(t.base_block);
    io.u32(t.buffer_width);
    io.u32(t.pixel_format);
    io.u32(t.palette_block);
    io.u32(t.log2_width);
    io.u32(t.log2_height);
    io.u32(t.wrap_s);
    io.u32(t.wrap_t);
    io.u32(t.min_u);
    io.u32(t.max_u);
    io.u32(t.min_v);
    io.u32(t.max_v);
    io.u32(t.x);
    io.u32(t.y);
    io.u32(t.width);
    io.u32(t.height);
    io.u32(t.filter);
    io.u32(t.alpha_from_texture);
    io.u32(t.function);
    io.u32(t.palette_format);
    io.u32(t.palette_storage);
    io.u32(t.palette_offset);
    io.u32(t.palette_load);
    io.u32(t.status);
}

template <typename IO, typename T> void visit_material(IO &io, T &m, uint32_t version) {
    visit_texture(io, m.texture);
    visit_texture(io, m.reflection);
    io.u32(m.flags);
    io.u32(m.source);
    visit_floats(io, m.color, 4);
    visit_floats(io, m.specular, 4);
    io.f32(m.specular_exponent);
    io.f32(m.alpha_scale);
    if (version < kModelTwinVersionExtended)
        return;
    io.u32(m.kind);
    io.u32(m.blend);
    io.u32(m.blend_second);
    io.f32(m.blend_second_fix);
    visit_floats(io, m.window, 4);
    io.u32(m.frame_first);
    io.u32(m.frame_count);
    io.f32(m.value1);
    io.u32(m.word1);
    io.u32(m.word2);
    io.f32(m.u_scale);
    io.f32(m.v_scale);
    io.bytes(m.scroll_slots, 4);
    if (version < kModelTwinVersionScroll)
        return;
    io.f32(m.second_u_scale);
    io.f32(m.second_v_scale);
    io.u32(m.filter_upper[0]);
    io.u32(m.filter_upper[1]);
    if (version < kModelTwinVersionFade)
        return;
    io.f32(m.fade_start);
    io.f32(m.fade_range);
    io.bytes(&m.opacity_slot, 1);
    io.bytes(m.padding, 3);
    io.u32(m.reserved_fade);
}

/* The size of an element of a section in a twin of a version. */
size_t section_element(uint32_t version, uint32_t section) {
    if (section == kSectionMaterials && version >= kModelTwinVersionFade)
        return kModelTwinMaterialSizeFade;
    if (section == kSectionMaterials && version >= kModelTwinVersionScroll)
        return kModelTwinMaterialSizeScroll;
    if (section == kSectionMaterials && version >= kModelTwinVersionExtended)
        return kModelTwinMaterialSizeExtended;
    return kSectionElement[section];
}

template <typename IO, typename T> void visit_block(IO &io, T &b) {
    io.bytes(b.name, 32);
    io.bytes(b.material_name, 32);
    io.u32(b.first_run);
    io.u32(b.run_count);
    io.u32(b.vertex_layout);
    io.u32(b.joint_mode);
    io.u32(b.first_vertex);
    io.u32(b.vertex_count);
    io.u32(b.arrays);
    for (int i = 0; i < 8; i++)
        io.u32(b.first[i]);
    io.u32(b.morph_quadwords);
    io.u32(b.family);
    io.u32(b.point_light_family);
    io.u32(b.variant);
    io.u32(b.slot);
    io.u32(b.sides);
    io.u32(b.flags);
    io.i32(b.part_id);
    io.u32(b.material_flags);
    io.u32(b.matrix_index_count);
    for (int i = 0; i < 32; i++)
        io.u16(b.matrix_indices[i]);
    io.u64(b.gif_tag[0]);
    io.u64(b.gif_tag[1]);
    visit_floats(io, b.box_max, 4);
    visit_floats(io, b.box_min, 4);
    visit_floats(io, b.sphere, 4);
    visit_floats(io, b.uv_scroll, 4);
    visit_floats(io, b.multiply_color, 4);
    io.bytes(b.shape_bytes, 4);
}
} // namespace

const uint32_t kModelTwinFirstBit[8] = {kModelTwinNormals,       kModelTwinFloatColors, kModelTwinByteColors,
                                        kModelTwinNormalIndices, kModelTwinFaceNormals, kModelTwinSkin,
                                        kModelTwinSkin,          kModelTwinMorph};

std::string model_twin_material_key(const ModelTwinMaterial &material, uint32_t version) {
    std::vector<uint8_t> bytes;
    Writer w{bytes};
    visit_material(w, material, version);
    return std::string(bytes.begin(), bytes.end());
}

namespace {

bool is_indexed_format(uint32_t psm) {
    /* 8-bit and 4-bit indices, alone or in the upper byte of a 32-bit word. */
    return psm == 0x13 || psm == 0x14 || psm == 0x1B || psm == 0x24 || psm == 0x2C;
}

/* The texels one axis can reach. */
void axis_window(uint32_t wrap, uint32_t low, uint32_t high, uint32_t log2_size, uint32_t &start, uint32_t &length) {
    if (wrap == 2) { /* clamp to the region low..high */
        start = low;
        length = high >= low ? high - low + 1 : 0;
    } else if (wrap == 3) { /* repeat a region: low is the mask, high the fixed bits */
        start = high;
        length = low + 1;
    } else {
        start = 0;
        length = 1u << log2_size;
    }
}

uint32_t field(uint64_t value, int shift, int bits) {
    return static_cast<uint32_t>((value >> shift) & ((uint64_t{1} << bits) - 1));
}

} // namespace

bool model_twin_texture(ModelTwinTexture &t, uint64_t tex0, uint64_t tex1, uint64_t clamp, uint32_t rebase,
                        std::string &error) {
    uint32_t tbp0 = field(tex0, 0, 14), psm = field(tex0, 20, 6), cbp = field(tex0, 37, 14);
    uint32_t wms = field(clamp, 0, 2), wmt = field(clamp, 2, 2);
    uint32_t minu = field(clamp, 4, 10), maxu = field(clamp, 14, 10), minv = field(clamp, 24, 10),
             maxv = field(clamp, 34, 10);
    bool indexed = is_indexed_format(psm);
    if (tbp0 < rebase || (indexed && cbp < rebase)) {
        error = "a texture base lies below the texture area";
        return false;
    }
    t.mode = 1;
    t.image = kModelTwinImageUnresolved;
    t.base_block = tbp0 - rebase;
    t.buffer_width = field(tex0, 14, 6);
    t.pixel_format = psm;
    t.palette_block = indexed ? cbp - rebase : kModelTwinNone;
    t.log2_width = field(tex0, 26, 4);
    t.log2_height = field(tex0, 30, 4);
    t.wrap_s = wms;
    t.wrap_t = wmt;
    t.min_u = minu;
    t.max_u = maxu;
    t.min_v = minv;
    t.max_v = maxv;
    axis_window(wms, minu, maxu, t.log2_width, t.x, t.width);
    axis_window(wmt, minv, maxv, t.log2_height, t.y, t.height);
    t.filter = static_cast<uint32_t>(tex1);
    t.alpha_from_texture = field(tex0, 34, 1);
    t.function = field(tex0, 35, 2);
    t.palette_format = field(tex0, 51, 4);
    t.palette_storage = field(tex0, 55, 1);
    t.palette_offset = field(tex0, 56, 5);
    t.palette_load = field(tex0, 61, 3);
    return true;
}

bool model_texture_window(const ModelTwinTexture &t, TextureWindow &w) {
    if (t.mode != 1)
        return false;
    w = {t.base_block, t.buffer_width, t.pixel_format, t.palette_block, t.x, t.y, t.width, t.height};
    return true;
}

void model_twin_windows(const ModelTwin &twin, std::vector<TextureWindow> &windows) {
    TextureWindow w;
    for (const ModelTwinMaterial &m : twin.materials) {
        if (model_texture_window(m.texture, w))
            windows.push_back(w);
        if (model_texture_window(m.reflection, w))
            windows.push_back(w);
    }
}

uint32_t model_twin_bind(ModelTwin &twin, const uint8_t set_key[16], uint32_t pairing, const TextureWindow *images,
                         size_t image_count, std::vector<uint32_t> *missing) {
    const bool first = twin.bindings.empty();
    ModelTwinBinding binding;
    std::memcpy(binding.set_key, set_key, 16);
    binding.pairing = pairing;
    uint32_t unresolved = 0;
    for (size_t mi = 0; mi < twin.materials.size(); mi++) {
        ModelTwinMaterial &m = twin.materials[mi];
        bool material_missing = false;
        for (ModelTwinTexture *t : {&m.texture, &m.reflection}) {
            uint32_t image = kModelTwinImageUnresolved;
            TextureWindow w;
            const bool textured = model_texture_window(*t, w);
            for (size_t i = 0; textured && i < image_count; i++) {
                if (texture_window_equal(images[i], w)) {
                    image = static_cast<uint32_t>(i);
                    break;
                }
            }
            if (textured && image == kModelTwinImageUnresolved) {
                unresolved++;
                material_missing = true;
            }
            binding.images.push_back(image);
            if (first && textured) {
                t->image = image;
                t->status = image == kModelTwinImageUnresolved ? kModelTextureNotInSet : kModelTextureResolved;
            }
        }
        if (material_missing && missing)
            missing->push_back(static_cast<uint32_t>(mi));
    }
    twin.bindings.push_back(std::move(binding));
    return unresolved;
}

bool write_model_twin(const ModelTwin &twin, std::vector<uint8_t> &bytes, std::string &error) {
    bytes.clear();
    const size_t counts[kModelTwinSections] = {
        twin.blocks.size(),
        twin.runs.size(),
        twin.materials.size(),
        twin.matrices.size() / 16,
        twin.positions.size() / 4,
        twin.tex_t.size(),
        twin.normals.size() / 3,
        twin.colors_float.size() / 4,
        twin.colors_byte.size() / 4,
        twin.normal_indices.size(),
        twin.face_normals.size() / 3,
        twin.joint_indices.size() / 4,
        twin.joint_weights.size() / 4,
        twin.morph.size() / 4,
        twin.bindings.size(),
        twin.bindings.size() * twin.materials.size(),
        twin.emboss_vectors.size() / 9,
    };
    const uint32_t sections = section_count(twin.version);
    if (sections < kModelTwinSections && !twin.emboss_vectors.empty()) {
        error = "emboss vectors need a twin of version 7";
        return false;
    }
    for (const ModelTwinBinding &b : twin.bindings) {
        if (b.images.size() != twin.materials.size() * 2) {
            error = "a texture set binding does not have two images per material";
            return false;
        }
    }
    uint64_t total = header_size(twin.version);
    uint32_t offsets[kModelTwinSections];
    for (uint32_t s = 0; s < sections; s++) {
        if (total > 0xFFFFFFFFu || counts[s] > 0xFFFFFFFFu) {
            error = "the twin is too large";
            return false;
        }
        offsets[s] = static_cast<uint32_t>(total);
        total = (total + static_cast<uint64_t>(counts[s]) * section_element(twin.version, s) + 3) & ~uint64_t{3};
    }
    if (total > 0xFFFFFFFFu) {
        error = "the twin is too large";
        return false;
    }
    bytes.reserve(static_cast<size_t>(total));
    Writer w{bytes};
    w.u32(kModelTwinMagic);
    w.u32(twin.version);
    w.bytes(twin.content_key, 16);
    w.u32(static_cast<uint32_t>(total));
    w.u32(static_cast<uint32_t>(twin.blocks.size()));
    w.u32(static_cast<uint32_t>(twin.runs.size()));
    w.u32(static_cast<uint32_t>(twin.materials.size()));
    w.u32(twin.vertex_count());
    w.u32(twin.part_count);
    w.u32(twin.joint_count);
    w.u32(twin.flags);
    visit_floats(w, twin.box_max, 4);
    visit_floats(w, twin.box_min, 4);
    visit_floats(w, twin.sphere, 4);
    w.bytes(twin.name, 32);
    for (uint32_t s = 0; s < sections; s++) {
        w.u32(offsets[s]);
        w.u32(static_cast<uint32_t>(counts[s]));
    }
    auto pad = [&]() {
        while (bytes.size() % 4)
            bytes.push_back(0);
    };
    for (const ModelTwinBlock &b : twin.blocks)
        visit_block(w, b);
    for (const ModelTwinRun &r : twin.runs) {
        w.u32(r.material);
        w.u32(r.first_vertex);
        w.u32(r.vertex_count);
    }
    for (const ModelTwinMaterial &m : twin.materials)
        visit_material(w, m, twin.version);
    const std::vector<float> *const float_sections[] = {&twin.matrices, &twin.positions, &twin.tex_t, &twin.normals,
                                                        &twin.colors_float};
    for (const std::vector<float> *values : float_sections)
        visit_floats(w, values->data(), values->size());
    w.bytes(twin.colors_byte.data(), twin.colors_byte.size());
    pad();
    w.bytes(twin.normal_indices.data(), twin.normal_indices.size());
    pad();
    visit_floats(w, twin.face_normals.data(), twin.face_normals.size());
    w.bytes(twin.joint_indices.data(), twin.joint_indices.size());
    pad();
    visit_floats(w, twin.joint_weights.data(), twin.joint_weights.size());
    visit_floats(w, twin.morph.data(), twin.morph.size());
    for (size_t i = 0; i < twin.bindings.size(); i++) {
        w.bytes(twin.bindings[i].set_key, 16);
        w.u32(twin.bindings[i].pairing);
        w.u32(static_cast<uint32_t>(i * twin.materials.size()));
    }
    for (const ModelTwinBinding &b : twin.bindings)
        for (uint32_t image : b.images)
            w.u32(image);
    visit_floats(w, twin.emboss_vectors.data(), twin.emboss_vectors.size());
    if (bytes.size() != total) {
        error = "an array of the twin does not hold whole elements";
        bytes.clear();
        return false;
    }
    /* What the reader would refuse is not written. */
    ModelTwin check;
    if (!parse_model_twin(bytes.data(), bytes.size(), check, error)) {
        bytes.clear();
        return false;
    }
    return true;
}

bool parse_model_twin(const uint8_t *bytes, size_t size, ModelTwin &twin, std::string &error) {
    twin = ModelTwin();
    auto fail = [&](const std::string &text) {
        error = text;
        twin = ModelTwin();
        return false;
    };
    if (size < kModelTwinHeaderSize)
        return fail("the twin is shorter than its header");
    Reader r{bytes};
    uint32_t magic, total, block_count, run_count, material_count, vertex_count;
    r.u32(magic);
    r.u32(twin.version);
    if (magic != kModelTwinMagic)
        return fail("not a model twin");
    if (twin.version != kModelTwinVersion && twin.version != kModelTwinVersionExtended &&
        twin.version != kModelTwinVersionScroll && twin.version != kModelTwinVersionFade &&
        twin.version != kModelTwinVersionLevels && twin.version != kModelTwinVersionEmboss)
        return fail("model twin version " + std::to_string(twin.version) + " is not supported");
    r.bytes(twin.content_key, 16);
    r.u32(total);
    r.u32(block_count);
    r.u32(run_count);
    r.u32(material_count);
    r.u32(vertex_count);
    r.u32(twin.part_count);
    r.u32(twin.joint_count);
    r.u32(twin.flags);
    visit_floats(r, twin.box_max, 4);
    visit_floats(r, twin.box_min, 4);
    visit_floats(r, twin.sphere, 4);
    r.bytes(twin.name, 32);
    if (total != size)
        return fail("the size in the twin's header is not the size of the twin");
    const uint32_t sections = section_count(twin.version);
    const size_t header = header_size(twin.version);
    if (size < header)
        return fail("the twin is shorter than its header");
    uint32_t offsets[kModelTwinSections] = {}, counts[kModelTwinSections] = {};
    for (uint32_t s = 0; s < sections; s++) {
        r.u32(offsets[s]);
        r.u32(counts[s]);
        uint64_t length = static_cast<uint64_t>(counts[s]) * section_element(twin.version, s);
        if (offsets[s] % 4 != 0 || offsets[s] < header || offsets[s] > size || length > size - offsets[s])
            return fail("section " + std::to_string(s) + " of the twin is outside it");
    }
    if (counts[kSectionBlocks] != block_count || counts[kSectionRuns] != run_count ||
        counts[kSectionMaterials] != material_count || counts[kSectionPositions] != vertex_count ||
        counts[kSectionTexT] != vertex_count)
        return fail("the section sizes do not agree with the twin's header");
    if (counts[kSectionJointIndices] != counts[kSectionJointWeights])
        return fail("the joint index and weight sections differ in size");
    if (counts[kSectionMatrices] != 2 * (static_cast<uint64_t>(twin.part_count) + twin.joint_count))
        return fail("the matrix section does not hold the matrices of the parts and joints");
    if (counts[kSectionEmbossVectors] != 0 && counts[kSectionEmbossVectors] != vertex_count)
        return fail("the emboss vector section does not hold one element per vertex");

    twin.blocks.resize(block_count);
    r.p = bytes + offsets[kSectionBlocks];
    for (ModelTwinBlock &b : twin.blocks)
        visit_block(r, b);
    twin.runs.resize(run_count);
    r.p = bytes + offsets[kSectionRuns];
    for (ModelTwinRun &run : twin.runs) {
        r.u32(run.material);
        r.u32(run.first_vertex);
        r.u32(run.vertex_count);
    }
    twin.materials.resize(material_count);
    r.p = bytes + offsets[kSectionMaterials];
    for (ModelTwinMaterial &m : twin.materials)
        visit_material(r, m, twin.version);
    auto read_floats = [&](Section s, std::vector<float> &out) {
        out.resize(static_cast<size_t>(counts[s]) * (section_element(twin.version, s) / 4));
        r.p = bytes + offsets[s];
        visit_floats(r, out.data(), out.size());
    };
    auto read_bytes = [&](Section s, std::vector<uint8_t> &out) {
        const uint8_t *p = bytes + offsets[s];
        out.assign(p, p + static_cast<size_t>(counts[s]) * section_element(twin.version, s));
    };
    read_floats(kSectionMatrices, twin.matrices);
    read_floats(kSectionPositions, twin.positions);
    read_floats(kSectionTexT, twin.tex_t);
    read_floats(kSectionNormals, twin.normals);
    read_floats(kSectionFloatColors, twin.colors_float);
    read_bytes(kSectionByteColors, twin.colors_byte);
    read_bytes(kSectionNormalIndices, twin.normal_indices);
    read_floats(kSectionFaceNormals, twin.face_normals);
    read_bytes(kSectionJointIndices, twin.joint_indices);
    read_floats(kSectionJointWeights, twin.joint_weights);
    read_floats(kSectionMorph, twin.morph);
    read_floats(kSectionEmbossVectors, twin.emboss_vectors);
    if (counts[kSectionBindingImages] != static_cast<uint64_t>(counts[kSectionBindings]) * material_count)
        return fail("the binding image section does not hold one element per binding and material");
    twin.bindings.resize(counts[kSectionBindings]);
    for (size_t i = 0; i < twin.bindings.size(); i++) {
        ModelTwinBinding &b = twin.bindings[i];
        uint32_t first_image;
        r.p = bytes + offsets[kSectionBindings] + i * kModelTwinBindingSize;
        r.bytes(b.set_key, 16);
        r.u32(b.pairing);
        r.u32(first_image);
        if (first_image != i * material_count)
            return fail("a texture set binding does not start where its images are");
        b.images.resize(static_cast<size_t>(material_count) * 2);
        r.p = bytes + offsets[kSectionBindingImages] + static_cast<size_t>(first_image) * 8;
        for (uint32_t &image : b.images)
            r.u32(image);
    }
    for (size_t mi = 0; mi < twin.materials.size(); mi++) {
        const ModelTwinTexture *textures[2] = {&twin.materials[mi].texture, &twin.materials[mi].reflection};
        for (int k = 0; k < 2; k++) {
            const ModelTwinTexture &t = *textures[k];
            if (t.status > kModelTextureNotInSet ||
                (t.status == kModelTextureResolved) != (t.image != kModelTwinImageUnresolved))
                return fail("material " + std::to_string(mi) + " has a texture status that does not fit its image");
            if (!twin.bindings.empty() && t.mode == 1 && twin.bindings[0].images[mi * 2 + k] != t.image)
                return fail("material " + std::to_string(mi) + " does not repeat the image of the first binding");
        }
    }

    for (size_t bi = 0; bi < twin.blocks.size(); bi++) {
        const ModelTwinBlock &b = twin.blocks[bi];
        const std::string name = "twin block " + std::to_string(bi);
        uint32_t layout = b.vertex_layout & kModelTwinLayoutMask;
        if (layout != kModelTwinLayoutMap && layout != kModelTwinLayoutFloat)
            return fail(name + " has an unknown vertex layout");
        if (b.joint_mode != 0 && b.joint_mode != 1 && b.joint_mode != 2 && b.joint_mode != 4)
            return fail(name + " has an unknown joint mode");
        if (b.matrix_index_count > kModelTwinMaxMatrixIndices)
            return fail(name + " has too many matrix indices");
        if (b.first_run > run_count || b.run_count > run_count - b.first_run)
            return fail(name + " has runs outside the run table");
        if (b.first_vertex > vertex_count || b.vertex_count > vertex_count - b.first_vertex)
            return fail(name + " has vertices outside the vertex arrays");
        if ((b.arrays & kModelTwinMorph) ? (b.morph_quadwords != 2 && b.morph_quadwords != 4) : b.morph_quadwords != 0)
            return fail(name + " has a bad morph target size");
        for (int i = 0; i < 8; i++) {
            bool present = (b.arrays & kModelTwinFirstBit[i]) != 0;
            if (!present) {
                if (b.first[i] != kModelTwinNone)
                    return fail(name + " places an array it does not have");
                continue;
            }
            uint64_t per_vertex = i == 7 ? b.morph_quadwords : 1;
            uint64_t available = counts[kSectionNormals + i];
            if (b.first[i] > available || static_cast<uint64_t>(b.vertex_count) * per_vertex > available - b.first[i])
                return fail(name + " has an array outside its section");
        }
        uint32_t cursor = b.first_vertex;
        for (uint32_t i = 0; i < b.run_count; i++) {
            const ModelTwinRun &run = twin.runs[b.first_run + i];
            if (run.material >= material_count)
                return fail(name + " has a run with a material outside the table");
            if (run.first_vertex != cursor || run.vertex_count > b.first_vertex + b.vertex_count - cursor)
                return fail(name + " has runs that do not follow each other inside the block");
            cursor += run.vertex_count;
        }
        if (cursor != b.first_vertex + b.vertex_count)
            return fail(name + " has vertices outside its runs");
    }
    return true;
}

} // namespace zgc
