#include "x1_model_twin.h"

#include <xxhash.h>

#include <cmath>
#include <cstring>
#include <map>

namespace x1 {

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
};
/* The array bit of each entry of ModelTwinBlock::first. */
const uint32_t kFirstBit[8] = {kModelTwinNormals,       kModelTwinFloatColors, kModelTwinByteColors,
                               kModelTwinNormalIndices, kModelTwinFaceNormals, kModelTwinSkin,
                               kModelTwinSkin,          kModelTwinMorph};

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

template <typename IO, typename T> void visit_material(IO &io, T &m) {
    visit_texture(io, m.texture);
    visit_texture(io, m.reflection);
    io.u32(m.flags);
    io.u32(m.source);
    visit_floats(io, m.color, 4);
    visit_floats(io, m.specular, 4);
    io.f32(m.specular_exponent);
    io.f32(m.alpha_scale);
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

/* Writes a window from register values. rebase is what the bases count from. */
bool fill_texture(ModelTwinTexture &t, uint64_t tex0, uint64_t tex1, uint64_t clamp, uint32_t rebase,
                  std::string &error) {
    LexTex0 r = lex_decode_tex0(tex0);
    LexClamp c = lex_decode_clamp(clamp);
    bool indexed = is_indexed_format(r.psm);
    if (r.tbp0 < rebase || (indexed && r.cbp < rebase)) {
        error = "a texture base lies below the texture area";
        return false;
    }
    t.mode = 1;
    t.image = kModelTwinImageUnresolved;
    t.base_block = r.tbp0 - rebase;
    t.buffer_width = r.tbw;
    t.pixel_format = r.psm;
    t.palette_block = indexed ? r.cbp - rebase : kModelTwinNone;
    t.log2_width = r.tw;
    t.log2_height = r.th;
    t.wrap_s = c.wms;
    t.wrap_t = c.wmt;
    t.min_u = c.minu;
    t.max_u = c.maxu;
    t.min_v = c.minv;
    t.max_v = c.maxv;
    axis_window(c.wms, c.minu, c.maxu, r.tw, t.x, t.width);
    axis_window(c.wmt, c.minv, c.maxv, r.th, t.y, t.height);
    t.filter = static_cast<uint32_t>(tex1);
    t.alpha_from_texture = r.tcc;
    t.function = r.tfx;
    t.palette_format = r.cpsm;
    t.palette_storage = r.csm;
    t.palette_offset = r.csa;
    t.palette_load = r.cld;
    return true;
}

template <typename T> void append(std::vector<T> &to, const std::vector<T> &from) {
    to.insert(to.end(), from.begin(), from.end());
}

/* The scale of the stand-in for a normal that the host cannot hold, see wide_normals. */
const int kWideNormalShift = -32;

/* The number the console's units read a float word as (rule R1 of zgs_console_float.h): an
 * exponent field of all ones is no infinity and no NaN but (1 + f 2^-23) 2^128 with the sign,
 * and a denormal is zero. */
double console_value(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, 4);
    const uint32_t exponent = bits & 0x7F800000u;
    double magnitude;
    if (exponent == 0x7F800000u)
        magnitude = std::ldexp(1.0 + static_cast<double>(bits & 0x007FFFFFu) * 0x1p-23, 128);
    else if (exponent == 0)
        magnitude = 0.0;
    else
        return static_cast<double>(value);
    return (bits & 0x80000000u) ? -magnitude : magnitude;
}

/* Replaces each normal of a vertex array (3 floats per vertex) that has a lane with an
 * exponent field of all ones by a finite stand-in with the same light, and returns their
 * number.
 *
 * The host reads such a lane as a NaN or an infinity, the console as a number near 2^128
 * (R1). The retail data has them in the vertex normals of eve107.esd (38 vertices of the
 * blocks vx_02_back_mod, vx_02_back, vx_02_eye1 and vx_02_eye of its models eve107c,
 * eve107c02, eve107a02 and eve107a, all lanes 0xFFC00000, -1.5 2^128) and of mobj_106.lex
 * (two vertices that close strips of one triangle of zero area), and the vertex programs
 * read them. The light program of those blocks (LightTex)
 * takes the dot product of the normal with each light direction with the unit's
 * multiply-adds, clamps a negative result to 0 and weights the light colors with it (the
 * scene renderer's stage_colors). Each product of a lane near 2^128 with a direction lane of
 * at most 1 is below the largest magnitude, so a partial sum that overflows is clamped (R2)
 * with its sign and the last product cannot turn it: the dot product has the sign of the
 * exact one, and its magnitude is at least about 2^128 times the sum of the direction's
 * lanes. A positive weight that large saturates every channel of the color whose light
 * color, material color and vertex color are not zero (255), and a negative one leaves the
 * ambient term, as for a normal that faces away. So the console's color of such a vertex
 * depends on the light directions, through the sign of each dot product.
 *
 * The stand-in is the console's value of every lane times 2^-32 (a lane near 2^128 becomes
 * a float near 2^96). Scaling by a power of two changes no rounding, so every dot product is
 * the console's times 2^-32 where the console does not clamp, and has its sign where it
 * does, and products near 2^99 do not overflow the host's light sums. The colors then match
 * the console's whenever a positive dot product saturates on both, that is unless the
 * direction's lanes cancel to within about 2^-80 without cancelling exactly. Their sum is a
 * multiple of the unit in the last place of the smallest lane, so that needs a lane below
 * about 2^-57. The point lights (offsets with lanes far above 1, whose products with such a
 * lane clamp one by one), the normalisation and the highlight programs (a reflection built
 * from the normal, squared) need the console's clamps themselves: the scene renderer takes
 * every vertex with such a normal through the console's arithmetic (zr_scene.cpp,
 * ConsoleNumber) and reads the stand-in back as the console's value. */
uint32_t wide_normals(std::vector<float> &normals) {
    uint32_t replaced = 0;
    for (size_t i = 0; i + 3 <= normals.size(); i += 3) {
        bool wide = false;
        for (int k = 0; k < 3; k++)
            wide |= !std::isfinite(normals[i + k]);
        if (!wide)
            continue;
        for (int k = 0; k < 3; k++)
            normals[i + k] = static_cast<float>(std::ldexp(console_value(normals[i + k]), kWideNormalShift));
        replaced++;
    }
    return replaced;
}

} // namespace

void model_content_key(const LexFile &file, const uint8_t *data, uint8_t key[16]) {
    XXH3_state_t *state = XXH3_createState();
    XXH3_128bits_reset(state);
    size_t table_end = kLexHeaderSize + file.blocks().size() * 4;
    XXH3_128bits_update(state, data + 0x40, table_end - 0x40);
    for (const LexBlock &b : file.blocks()) {
        const uint8_t *p = data + b.file_offset;
        uint32_t flags = b.flags & ~kLexBlockHidden;
        uint8_t flag_bytes[4];
        for (int i = 0; i < 4; i++)
            flag_bytes[i] = static_cast<uint8_t>(flags >> (8 * i));
        XXH3_128bits_update(state, flag_bytes, 4);
        XXH3_128bits_update(state, p + 0x2C, 0x70 - 0x2C);
        XXH3_128bits_update(state, p + 0xB0, 0xC4 - 0xB0);
        XXH3_128bits_update(state, p + 0x120, 0x150 - 0x120);
        XXH3_128bits_update(state, p + 0x16C, 4);
        XXH3_128bits_update(state, p + b.data_offset, static_cast<size_t>(b.data_size));
    }
    XXH128_canonical_t canonical;
    XXH128_canonicalFromHash(&canonical, XXH3_128bits_digest(state));
    XXH3_freeState(state);
    std::memcpy(key, canonical.digest, 16);
}

void model_twin_selectors(uint32_t flags, uint32_t material_flags, ModelTwinBlock &block) {
    bool skinned = (flags & kLexBlockSkinned) != 0;
    bool map_layout = (material_flags & kLexMaterialMapLayout) != 0;
    block.joint_mode = !skinned ? 0 : (flags & kLexBlockOneJoint) ? 1 : (flags & kLexBlockTwoJoints) ? 2 : 4;
    block.family = skinned ? kFamilyEnv : kFamilyPlain;
    /* A map block without normal indices has nothing a point light could use. */
    bool unlit_map = (material_flags & (kLexMaterialNormalIndices | kLexMaterialMapLayout)) == kLexMaterialMapLayout;
    block.point_light_family = skinned ? kFamilyAddEnv : unlit_map ? kFamilyPlain : kFamilyAdd;
    if (map_layout)
        block.variant = kVariantVertexColor;
    else if (material_flags & kLexMaterialReflection)
        block.variant = kVariantReflection;
    else if (material_flags & kLexMaterialSpecular)
        block.variant = (material_flags & kLexMaterialOneStripSpecular) ? kVariantSpecular : kVariantSpecularTwoStrips;
    else
        block.variant = kVariantLight;
    if (skinned) {
        /* Four slots per joint count: up to four joints, then one, then two. */
        uint32_t base = block.joint_mode == 1 ? 4 : block.joint_mode == 2 ? 8 : 0;
        block.slot = base + (block.variant == kVariantVertexColor ? 0 : block.variant - 1);
    } else {
        /* Slot 1 is the indexed program, which no file uses. */
        block.slot = block.variant == kVariantVertexColor ? ((flags & kLexBlockIndexed) ? 1 : 0) : block.variant + 1;
    }
    block.sides = (flags & kLexBlockBothSides) ? kSidesBackThenFront
                  : (flags & kLexBlockBack)    ? kSidesBack
                  : (flags & kLexBlockFace)    ? kSidesFront
                                               : kSidesDefault;
}

bool build_model_twin(const LexFile &file, const uint8_t *data, ModelTwin &twin, std::string &error) {
    twin = ModelTwin();
    const LexHeader &h = file.header();
    model_content_key(file, data, twin.content_key);
    twin.part_count = static_cast<uint32_t>(h.part_count);
    twin.joint_count = static_cast<uint32_t>(h.joint_count);
    twin.flags = file.has_embedded_textures() ? kModelTwinFlagEmbeddedTextures : 0;
    std::memcpy(twin.box_max, h.box_max, sizeof(twin.box_max));
    std::memcpy(twin.box_min, h.box_min, sizeof(twin.box_min));
    std::memcpy(twin.sphere, h.sphere, sizeof(twin.sphere));
    std::memcpy(twin.name, h.name, 32);
    twin.matrices = file.matrices();

    std::map<std::string, uint32_t> material_index;
    auto intern = [&](const ModelTwinMaterial &m) {
        std::vector<uint8_t> bytes;
        Writer w{bytes};
        visit_material(w, m);
        std::string key(bytes.begin(), bytes.end());
        auto found = material_index.find(key);
        if (found != material_index.end())
            return found->second;
        uint32_t index = static_cast<uint32_t>(twin.materials.size());
        twin.materials.push_back(m);
        material_index.emplace(std::move(key), index);
        return index;
    };

    for (size_t bi = 0; bi < file.blocks().size(); bi++) {
        const LexBlock &b = file.blocks()[bi];
        const std::string name = "block " + std::to_string(bi) + " (" + b.name + ")";
        ModelTwinBlock out;
        std::memcpy(out.name, b.name, 32);
        std::memcpy(out.material_name, b.material_name, 32);
        out.flags = b.flags & ~kLexBlockHidden;
        out.part_id = b.part_id;
        out.material_flags = b.material_flags;
        out.matrix_index_count = b.matrix_index_count;
        std::memcpy(out.matrix_indices, b.matrix_indices, sizeof(out.matrix_indices));
        out.gif_tag[0] = b.gif_tag[0];
        out.gif_tag[1] = b.gif_tag[1];
        std::memcpy(out.box_max, b.box_max, sizeof(out.box_max));
        std::memcpy(out.box_min, b.box_min, sizeof(out.box_min));
        std::memcpy(out.sphere, b.sphere, sizeof(out.sphere));
        std::memcpy(out.uv_scroll, b.uv_scroll, sizeof(out.uv_scroll));
        std::memcpy(out.multiply_color, b.multiply_color, sizeof(out.multiply_color));
        std::memcpy(out.shape_bytes, b.shape_bytes, 4);
        model_twin_selectors(b.flags, b.material_flags, out);
        out.first_run = static_cast<uint32_t>(twin.runs.size());
        out.first_vertex = twin.vertex_count();

        /* The material the block starts with. The model library turns texturing on by the
         * material flag alone, whatever the primitive of the file's tag says. */
        ModelTwinMaterial material;
        const bool textured = (b.material_flags & kLexMaterialTextured) != 0;
        if (textured && !fill_texture(material.texture, b.tex0, b.tex1, b.clamp, 0, error)) {
            error = name + ": " + error;
            return false;
        }
        if ((b.material_flags & kLexMaterialReflection) &&
            !fill_texture(material.reflection, b.reflection_tex0, b.reflection_tex1, b.reflection_clamp, 0, error)) {
            error = name + ": " + error;
            return false;
        }
        material.flags = b.material_flags;
        material.source = 0;
        std::memcpy(material.color, b.color, sizeof(material.color));
        std::memcpy(material.specular, b.second_color, sizeof(material.specular));
        material.specular_exponent = static_cast<float>(b.specular_exponent);
        material.alpha_scale = b.alpha_scale;
        uint32_t current = intern(material);

        bool first = true;
        for (const LexBatch &batch : b.batches) {
            if (batch.is_material) {
                /* The change applies on top of what the block had before it. */
                const LexMaterialBatch &m = batch.material;
                material.source = m.long_form ? 1 : 2;
                if (textured && !fill_texture(material.texture, m.tex0, b.tex1, m.clamp, kTextureAreaBlock, error)) {
                    error = name + ": " + error;
                    return false;
                }
                for (uint32_t lane = 0; lane < 4; lane++) {
                    if (m.color_lanes & (1u << lane))
                        material.color[lane] = m.color[lane];
                    if (m.second_color_lanes & (1u << lane))
                        material.specular[lane] = m.second_color[lane];
                }
                if (m.tag_lanes & 1)
                    material.specular_exponent = static_cast<float>(m.tag[0]);
                current = intern(material);
                continue;
            }
            const LexVertexBatch &v = batch.vertex;
            uint32_t arrays = 0;
            arrays |= v.normals.empty() ? 0 : kModelTwinNormals;
            arrays |= v.colors_float.empty() ? 0 : kModelTwinFloatColors;
            arrays |= v.colors_byte.empty() ? 0 : kModelTwinByteColors;
            arrays |= v.colors_signed ? kModelTwinByteColorsSigned : 0;
            arrays |= v.normal_indices.empty() ? 0 : kModelTwinNormalIndices;
            arrays |= v.face_normals.empty() ? 0 : kModelTwinFaceNormals;
            arrays |= v.joints_per_vertex ? kModelTwinSkin : 0;
            arrays |= v.morph_quadwords ? kModelTwinMorph : 0;
            arrays |= v.merged_upload ? kModelTwinEarlyUpload : 0;
            uint32_t layout = static_cast<uint32_t>(b.layout) | (v.joints_per_vertex ? kModelTwinLayoutSkin : 0) |
                              (v.morph_quadwords ? kModelTwinLayoutMorph : 0) |
                              (v.morph_enabled ? kModelTwinLayoutMorphEnabled : 0);
            if (first) {
                first = false;
                out.arrays = arrays;
                out.vertex_layout = layout;
                out.morph_quadwords = v.morph_quadwords;
                const uint32_t firsts[8] = {
                    static_cast<uint32_t>(twin.normals.size() / 3),
                    static_cast<uint32_t>(twin.colors_float.size() / 4),
                    static_cast<uint32_t>(twin.colors_byte.size() / 4),
                    static_cast<uint32_t>(twin.normal_indices.size()),
                    static_cast<uint32_t>(twin.face_normals.size() / 3),
                    static_cast<uint32_t>(twin.joint_indices.size() / 4),
                    static_cast<uint32_t>(twin.joint_weights.size() / 4),
                    static_cast<uint32_t>(twin.morph.size() / 4),
                };
                for (int i = 0; i < 8; i++)
                    out.first[i] = (arrays & kFirstBit[i]) ? firsts[i] : kModelTwinNone;
            } else if (arrays != out.arrays || layout != out.vertex_layout ||
                       v.morph_quadwords != out.morph_quadwords) {
                error = name + ": the strips of the block do not all carry the same arrays";
                return false;
            }
            twin.runs.push_back({current, twin.vertex_count(), v.vertex_count});
            append(twin.positions, v.positions);
            append(twin.tex_t, v.tex_t);
            std::vector<float> normals = v.normals, face_normals = v.face_normals;
            wide_normals(normals);
            wide_normals(face_normals);
            append(twin.normals, normals);
            append(twin.colors_float, v.colors_float);
            append(twin.colors_byte, v.colors_byte);
            append(twin.normal_indices, v.normal_indices);
            append(twin.face_normals, face_normals);
            append(twin.joint_indices, v.joint_indices);
            append(twin.joint_weights, v.weights);
            append(twin.morph, v.morph);
        }
        if (first)
            out.vertex_layout = static_cast<uint32_t>(b.layout);
        out.run_count = static_cast<uint32_t>(twin.runs.size()) - out.first_run;
        out.vertex_count = twin.vertex_count() - out.first_vertex;
        twin.blocks.push_back(out);
    }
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
    };
    for (const ModelTwinBinding &b : twin.bindings) {
        if (b.images.size() != twin.materials.size() * 2) {
            error = "a texture set binding does not have two images per material";
            return false;
        }
    }
    uint64_t total = kModelTwinHeaderSize;
    uint32_t offsets[kModelTwinSections];
    for (uint32_t s = 0; s < kModelTwinSections; s++) {
        if (total > 0xFFFFFFFFu || counts[s] > 0xFFFFFFFFu) {
            error = "the twin is too large";
            return false;
        }
        offsets[s] = static_cast<uint32_t>(total);
        total = (total + static_cast<uint64_t>(counts[s]) * kSectionElement[s] + 3) & ~uint64_t{3};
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
    for (uint32_t s = 0; s < kModelTwinSections; s++) {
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
        visit_material(w, m);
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
    if (twin.version != kModelTwinVersion)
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
    uint32_t offsets[kModelTwinSections], counts[kModelTwinSections];
    for (uint32_t s = 0; s < kModelTwinSections; s++) {
        r.u32(offsets[s]);
        r.u32(counts[s]);
        uint64_t length = static_cast<uint64_t>(counts[s]) * kSectionElement[s];
        if (offsets[s] % 4 != 0 || offsets[s] < kModelTwinHeaderSize || offsets[s] > size || length > size - offsets[s])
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
        visit_material(r, m);
    auto read_floats = [&](Section s, std::vector<float> &out) {
        out.resize(static_cast<size_t>(counts[s]) * (kSectionElement[s] / 4));
        r.p = bytes + offsets[s];
        visit_floats(r, out.data(), out.size());
    };
    auto read_bytes = [&](Section s, std::vector<uint8_t> &out) {
        const uint8_t *p = bytes + offsets[s];
        out.assign(p, p + static_cast<size_t>(counts[s]) * kSectionElement[s]);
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
        if (layout != kLexLayoutMap && layout != kLexLayoutFloat)
            return fail(name + " has an unknown vertex layout");
        if (b.joint_mode != 0 && b.joint_mode != 1 && b.joint_mode != 2 && b.joint_mode != 4)
            return fail(name + " has an unknown joint mode");
        if (b.matrix_index_count > kLexMaxMatrixIndices)
            return fail(name + " has too many matrix indices");
        if (b.first_run > run_count || b.run_count > run_count - b.first_run)
            return fail(name + " has runs outside the run table");
        if (b.first_vertex > vertex_count || b.vertex_count > vertex_count - b.first_vertex)
            return fail(name + " has vertices outside the vertex arrays");
        if ((b.arrays & kModelTwinMorph) ? (b.morph_quadwords != 2 && b.morph_quadwords != 4) : b.morph_quadwords != 0)
            return fail(name + " has a bad morph target size");
        for (int i = 0; i < 8; i++) {
            bool present = (b.arrays & kFirstBit[i]) != 0;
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

} // namespace x1
