/* The scene renderer: readers of the model and texture set twins, and the vertex stage of
 * the plain program family, see zr_scene.h.
 *
 * The twin layouts read here are the ones the converter documents: a model twin "ZMD1" of
 * version 2 and a texture set twin "ZTX1" of version 1. All values are little-endian.
 *
 * What the vertex stage computes follows the description of the original's vertex programs:
 * one multiplication by the block's clip matrix, a clip test of x, y and z against w, the
 * divide, scale and offset, the conversion to fixed point by truncation, texture coordinates
 * with the UV scroll, the fog value from Q, and the color of the lighting variant with its
 * clamps. A triangle is dropped whole when one of its three vertices fails the clip test. */
#include "zohar/zr_scene.h"

#include "zohar/zlog.h"

#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static_assert(std::endian::native == std::endian::little, "the twin readers assume a little-endian host");

namespace {

/* ---- Twin layouts ---- */

const uint32_t kModelMagic = 0x31444D5Au; /* "ZMD1" */
const uint32_t kModelVersion = 2;
const size_t kModelHeaderSize = 0x108;
const size_t kModelBlockSize = 0x148;
const size_t kModelRunSize = 12;
const size_t kModelMaterialSize = 0x100;
const size_t kModelBindingSize = 24;
const uint32_t kModelSections = 16;
const uint32_t kNone = 0xFFFFFFFFu;

/* Sections of a model twin, in the order of its table, and the size of an element. */
enum {
    kSecBlocks,
    kSecRuns,
    kSecMaterials,
    kSecMatrices,
    kSecPositions,
    kSecTexT,
    kSecNormals,
    kSecFloatColors,
    kSecByteColors,
    kSecNormalIndices,
    kSecFaceNormals,
    kSecJointIndices,
    kSecJointWeights,
    kSecMorph,
    kSecBindings,
    kSecBindingImages
};
const size_t kSectionElement[kModelSections] = {
    kModelBlockSize, kModelRunSize, kModelMaterialSize, 64, 16, 4, 12, 16, 4, 1, 12, 4, 16, 16, kModelBindingSize, 8};

const uint32_t kTextureMagic = 0x3158545Au; /* "ZTX1" */
const uint32_t kTextureVersion = 1;
const size_t kTextureHeaderSize = 32;
const size_t kTextureRecordSize = 48;
const uint32_t kTextureFormatRgba = 3;

/* Wrap modes of a texture window. */
enum { kWrapRepeat = 0, kWrapClamp = 1, kWrapRegionClamp = 2, kWrapRegionRepeat = 3 };

uint32_t get_u16(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8;
}
uint32_t get_u32(const uint8_t *p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}
uint64_t get_u64(const uint8_t *p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}
float get_f32(const uint8_t *p) {
    float v;
    std::memcpy(&v, p, 4);
    return v;
}

int log_channel() {
    static const int channel = zlog_channel("render.scene");
    return channel;
}

void key_text(const uint8_t key[16], char out[33]) {
    for (int i = 0; i < 16; i++)
        std::snprintf(out + i * 2, 3, "%02x", key[i]);
}

/* A texture window as a material states it. */
struct Window {
    uint32_t mode = 0, image = kNone;
    uint32_t base_block = 0, buffer_width = 0, pixel_format = 0, palette_block = kNone;
    uint32_t log2_width = 0, log2_height = 0, wrap_s = 0, wrap_t = 0;
    uint32_t x = 0, y = 0, width = 0, height = 0;
    uint32_t filter = 0, alpha_from_texture = 0, function = 0;
};

struct Material {
    Window texture, reflection;
    uint32_t flags = 0;
    float color[4] = {}, specular[4] = {};
    float specular_exponent = 0, alpha_scale = 0;
};

struct Run {
    uint32_t material, first_vertex, vertex_count;
};

struct Block {
    ZrModelBlockInfo info = {};
    uint32_t first_vertex = 0;
    uint32_t first[8] = {}; /* where the block starts in the sections 6 to 13 */
};

struct Binding {
    uint8_t key[16];
    uint32_t pairing;
    const uint8_t *images; /* 8 bytes per material */
};

/* The images of the materials for one bound texture set. */
struct BoundSet {
    uint64_t serial = 0;
    std::vector<uint32_t> images; /* 2 per material: main and reflection window */
    int missing = 0;
};

/* Where a twin's bytes come from. */
struct TwinBytes {
    ZfsSystem *fs = nullptr;
    const void *mapped = nullptr; /* from zfs_twin_open */
    std::vector<uint32_t> owned;  /* a copy, aligned for float access */
    const uint8_t *data = nullptr;
    size_t size = 0;

    void release() {
        if (mapped)
            zfs_twin_release(fs, mapped);
        mapped = nullptr;
        data = nullptr;
    }
    void copy(const void *bytes, size_t count) {
        owned.assign((count + 3) / 4, 0);
        if (count != 0)
            std::memcpy(owned.data(), bytes, count);
        data = reinterpret_cast<const uint8_t *>(owned.data());
        size = count;
    }
    /* Takes data from zfs_twin_open. Data that is not aligned for floats is copied. */
    void take(ZfsSystem *system, const void *bytes, size_t count) {
        if (reinterpret_cast<uintptr_t>(bytes) % 4 != 0) {
            copy(bytes, count);
            zfs_twin_release(system, bytes);
            return;
        }
        fs = system;
        mapped = bytes;
        data = static_cast<const uint8_t *>(bytes);
        size = count;
    }
};

std::atomic<uint64_t> next_set_serial{1};

} // namespace

struct ZrTextureSet {
    struct Image {
        uint32_t width, height;
        uint64_t offset;
        uint32_t base_block, buffer_width, pixel_format, x, y, palette_block;
        ZrImage *image;
    };
    ZrContext *context = nullptr;
    TwinBytes bytes;
    uint8_t key[16] = {};
    uint64_t serial = 0;
    std::vector<Image> images;
};

struct ZrModel {
    ZrContext *context = nullptr;
    TwinBytes bytes;
    ZrModelInfo info = {};
    std::vector<Block> blocks;
    std::vector<Run> runs;
    std::vector<Material> materials;
    std::vector<Binding> bindings;
    const uint8_t *section[kModelSections] = {};
    uint32_t section_count[kModelSections] = {};
    std::vector<BoundSet> bound;
};

namespace {

/* ---- Reading twins ---- */

/* The 16-byte content key that the entry "twin:<path>" of a game path holds. */
bool twin_key_of_path(ZfsSystem *fs, const char *game_path, uint8_t key[16]) {
    char name[320];
    std::snprintf(name, sizeof(name), "twin:%s", game_path);
    ZfsFile *file = zfs_open(fs, name);
    if (!file) {
        zlog_write(log_channel(), ZLOG_ERROR, "no entry '%s': the render pack is missing or older than the game", name);
        return false;
    }
    bool ok = zfs_size(file) == 16 && zfs_read(file, 0, key, 16) == Z_OK;
    zfs_close(file);
    if (!ok)
        zlog_write(log_channel(), ZLOG_ERROR, "the entry '%s' does not hold a content key", name);
    return ok;
}

bool open_twin_by_key(ZfsSystem *fs, const uint8_t key[16], TwinBytes &bytes, const char *what) {
    const void *data = nullptr;
    size_t size = 0;
    int result = zfs_twin_open(fs, key, &data, &size);
    if (result != Z_OK) {
        char text[33];
        key_text(key, text);
        zlog_write(log_channel(), ZLOG_ERROR, "the %s twin %s cannot be read (%d)", what, text, result);
        return false;
    }
    bytes.take(fs, data, size);
    return true;
}

void read_window(const uint8_t *p, Window &w) {
    w.mode = get_u32(p + 0);
    w.image = get_u32(p + 4);
    w.base_block = get_u32(p + 8);
    w.buffer_width = get_u32(p + 12);
    w.pixel_format = get_u32(p + 16);
    w.palette_block = get_u32(p + 20);
    w.log2_width = get_u32(p + 24);
    w.log2_height = get_u32(p + 28);
    w.wrap_s = get_u32(p + 32);
    w.wrap_t = get_u32(p + 36);
    w.x = get_u32(p + 56);
    w.y = get_u32(p + 60);
    w.width = get_u32(p + 64);
    w.height = get_u32(p + 68);
    w.filter = get_u32(p + 72);
    w.alpha_from_texture = get_u32(p + 76);
    w.function = get_u32(p + 80);
}

void copy_name(char out[33], const uint8_t *in) {
    std::memcpy(out, in, 32);
    out[32] = 0;
}

/* Reads and checks a model twin. False with the reason in error when it is refused. */
bool parse_model(ZrModel &m, const char *&error) {
    const uint8_t *d = m.bytes.data;
    size_t size = m.bytes.size;
    if (size < kModelHeaderSize || get_u32(d) != kModelMagic) {
        error = "it is not a model twin";
        return false;
    }
    if (get_u32(d + 4) != kModelVersion) {
        error = "its version is not the one this renderer reads";
        return false;
    }
    if (get_u32(d + 0x18) != size) {
        error = "its size field does not match its data";
        return false;
    }
    std::memcpy(m.info.key, d + 8, 16);
    m.info.block_count = get_u32(d + 0x1C);
    m.info.run_count = get_u32(d + 0x20);
    m.info.material_count = get_u32(d + 0x24);
    m.info.vertex_count = get_u32(d + 0x28);
    m.info.part_count = get_u32(d + 0x2C);
    m.info.joint_count = get_u32(d + 0x30);
    m.info.flags = get_u32(d + 0x34);
    std::memcpy(m.info.box_max, d + 0x38, 16);
    std::memcpy(m.info.box_min, d + 0x48, 16);
    std::memcpy(m.info.sphere, d + 0x58, 16);
    copy_name(m.info.name, d + 0x68);
    for (uint32_t i = 0; i < kModelSections; i++) {
        uint64_t offset = get_u32(d + 0x88 + i * 8);
        uint64_t count = get_u32(d + 0x88 + i * 8 + 4);
        if (offset % 4 != 0 || offset > size || count * kSectionElement[i] > size - offset) {
            error = "a section reaches outside the twin";
            return false;
        }
        m.section[i] = d + offset;
        m.section_count[i] = static_cast<uint32_t>(count);
    }
    const uint32_t vertices = m.info.vertex_count;
    if (m.section_count[kSecBlocks] != m.info.block_count || m.section_count[kSecRuns] != m.info.run_count ||
        m.section_count[kSecMaterials] != m.info.material_count || m.section_count[kSecPositions] != vertices ||
        m.section_count[kSecTexT] != vertices ||
        m.section_count[kSecMatrices] != (static_cast<uint64_t>(m.info.part_count) + m.info.joint_count) * 2) {
        error = "its section counts do not match its header";
        return false;
    }

    m.materials.resize(m.info.material_count);
    for (uint32_t i = 0; i < m.info.material_count; i++) {
        const uint8_t *p = m.section[kSecMaterials] + i * kModelMaterialSize;
        Material &mat = m.materials[i];
        read_window(p, mat.texture);
        read_window(p + 0x68, mat.reflection);
        mat.flags = get_u32(p + 0xD0);
        std::memcpy(mat.color, p + 0xD8, 16);
        std::memcpy(mat.specular, p + 0xE8, 16);
        mat.specular_exponent = get_f32(p + 0xF8);
        mat.alpha_scale = get_f32(p + 0xFC);
    }

    m.runs.resize(m.info.run_count);
    for (uint32_t i = 0; i < m.info.run_count; i++) {
        const uint8_t *p = m.section[kSecRuns] + i * kModelRunSize;
        Run &run = m.runs[i];
        run.material = get_u32(p);
        run.first_vertex = get_u32(p + 4);
        run.vertex_count = get_u32(p + 8);
        if (run.material >= m.info.material_count || run.first_vertex > vertices ||
            run.vertex_count > vertices - run.first_vertex) {
            error = "a run names a material or vertices that the twin does not have";
            return false;
        }
    }

    /* The sections 6 to 13 in the order of a block's start indices, with the block's array
     * bit and the number of elements per vertex. Morph targets are counted per quadword. */
    static const struct {
        uint32_t section, bit;
    } kArrays[8] = {{kSecNormals, ZR_ARRAY_NORMALS},          {kSecFloatColors, ZR_ARRAY_FLOAT_COLORS},
                    {kSecByteColors, ZR_ARRAY_BYTE_COLORS},   {kSecNormalIndices, ZR_ARRAY_NORMAL_INDICES},
                    {kSecFaceNormals, ZR_ARRAY_FACE_NORMALS}, {kSecJointIndices, ZR_ARRAY_SKIN},
                    {kSecJointWeights, ZR_ARRAY_SKIN},        {kSecMorph, ZR_ARRAY_MORPH}};
    m.blocks.resize(m.info.block_count);
    for (uint32_t i = 0; i < m.info.block_count; i++) {
        const uint8_t *p = m.section[kSecBlocks] + i * kModelBlockSize;
        Block &b = m.blocks[i];
        ZrModelBlockInfo &o = b.info;
        copy_name(o.name, p);
        copy_name(o.material_name, p + 0x20);
        o.first_run = get_u32(p + 0x40);
        o.run_count = get_u32(p + 0x44);
        o.joint_mode = get_u32(p + 0x4C);
        b.first_vertex = get_u32(p + 0x50);
        o.vertex_count = get_u32(p + 0x54);
        o.arrays = get_u32(p + 0x58);
        for (int k = 0; k < 8; k++)
            b.first[k] = get_u32(p + 0x5C + k * 4);
        uint32_t morph_quadwords = get_u32(p + 0x7C);
        o.family = get_u32(p + 0x80);
        o.point_light_family = get_u32(p + 0x84);
        o.variant = get_u32(p + 0x88);
        o.sides = get_u32(p + 0x90);
        o.flags = get_u32(p + 0x94);
        o.part_id = static_cast<int32_t>(get_u32(p + 0x98));
        o.material_flags = get_u32(p + 0x9C);
        o.matrix_index_count = get_u32(p + 0xA0);
        for (int k = 0; k < 32; k++)
            o.matrix_indices[k] = static_cast<uint16_t>(get_u16(p + 0xA4 + k * 2));
        std::memcpy(o.box_max, p + 0xF4, 16);
        std::memcpy(o.box_min, p + 0x104, 16);
        std::memcpy(o.sphere, p + 0x114, 16);
        std::memcpy(o.uv_scroll, p + 0x124, 16);
        std::memcpy(o.multiply_color, p + 0x134, 16);

        if (o.first_run > m.info.run_count || o.run_count > m.info.run_count - o.first_run ||
            b.first_vertex > vertices || o.vertex_count > vertices - b.first_vertex || o.matrix_index_count > 32) {
            error = "a block names runs or vertices that the twin does not have";
            return false;
        }
        for (uint32_t r = 0; r < o.run_count; r++) {
            const Run &run = m.runs[o.first_run + r];
            if (run.first_vertex < b.first_vertex ||
                run.first_vertex + run.vertex_count > b.first_vertex + o.vertex_count) {
                error = "a run lies outside the vertices of its block";
                return false;
            }
        }
        for (int k = 0; k < 8; k++) {
            if (!(o.arrays & kArrays[k].bit))
                continue;
            uint64_t per_vertex = kArrays[k].section == kSecMorph ? morph_quadwords : 1;
            if (b.first[k] == kNone || b.first[k] > m.section_count[kArrays[k].section] ||
                o.vertex_count * per_vertex > m.section_count[kArrays[k].section] - b.first[k]) {
                error = "an array of a block reaches outside its section";
                return false;
            }
        }
        o.first_material = o.run_count ? m.runs[o.first_run].material : 0;
    }

    m.bindings.resize(m.section_count[kSecBindings]);
    for (size_t i = 0; i < m.bindings.size(); i++) {
        const uint8_t *p = m.section[kSecBindings] + i * kModelBindingSize;
        Binding &binding = m.bindings[i];
        std::memcpy(binding.key, p, 16);
        binding.pairing = get_u32(p + 16);
        uint64_t first = get_u32(p + 20);
        if (first > m.section_count[kSecBindingImages] ||
            m.info.material_count > m.section_count[kSecBindingImages] - first) {
            error = "a binding reaches outside the binding images";
            return false;
        }
        binding.images = m.section[kSecBindingImages] + first * 8;
    }
    m.info.binding_count = static_cast<uint32_t>(m.bindings.size());
    return true;
}

ZrModel *finish_model(ZrModel *m) {
    const char *error = "";
    if (!parse_model(*m, error)) {
        zlog_write(log_channel(), ZLOG_ERROR, "a model twin of %zu bytes was refused: %s", m->bytes.size, error);
        m->bytes.release();
        delete m;
        return nullptr;
    }
    return m;
}

bool parse_texture_set(ZrTextureSet &s, const char *&error) {
    const uint8_t *d = s.bytes.data;
    size_t size = s.bytes.size;
    if (size < kTextureHeaderSize || get_u32(d) != kTextureMagic) {
        error = "it is not a texture set twin";
        return false;
    }
    if (get_u32(d + 4) != kTextureVersion) {
        error = "its version is not the one this renderer reads";
        return false;
    }
    if (get_u32(d + 24) != size) {
        error = "its size field does not match its data";
        return false;
    }
    std::memcpy(s.key, d + 8, 16);
    uint64_t count = get_u32(d + 28);
    if (count * kTextureRecordSize > size - kTextureHeaderSize) {
        error = "its image records reach outside the twin";
        return false;
    }
    s.images.resize(count);
    for (uint64_t i = 0; i < count; i++) {
        const uint8_t *p = d + kTextureHeaderSize + i * kTextureRecordSize;
        ZrTextureSet::Image &image = s.images[i];
        image.width = get_u16(p);
        image.height = get_u16(p + 2);
        image.offset = get_u64(p + 16);
        image.base_block = get_u32(p + 32);
        image.buffer_width = get_u16(p + 36);
        image.pixel_format = get_u16(p + 38);
        image.x = get_u16(p + 40);
        image.y = get_u16(p + 42);
        image.palette_block = get_u32(p + 44);
        image.image = nullptr;
        uint64_t bytes = static_cast<uint64_t>(image.width) * image.height * 4;
        if (get_u32(p + 4) != kTextureFormatRgba || image.width == 0 || image.height == 0 || image.offset > size ||
            bytes > size - image.offset) {
            error = "an image has a format or pixels that this renderer does not read";
            return false;
        }
    }
    return true;
}

ZrTextureSet *finish_texture_set(ZrTextureSet *s) {
    const char *error = "";
    if (!parse_texture_set(*s, error)) {
        zlog_write(log_channel(), ZLOG_ERROR, "a texture set twin of %zu bytes was refused: %s", s->bytes.size, error);
        s->bytes.release();
        delete s;
        return nullptr;
    }
    s->serial = next_set_serial.fetch_add(1);
    return s;
}

/* The image of a set that was read from this window, or kNone. */
uint32_t find_window(const ZrTextureSet &set, const Window &w) {
    for (size_t i = 0; i < set.images.size(); i++) {
        const ZrTextureSet::Image &image = set.images[i];
        if (image.base_block == w.base_block && image.buffer_width == w.buffer_width &&
            image.pixel_format == w.pixel_format && image.palette_block == w.palette_block && image.x == w.x &&
            image.y == w.y && image.width == w.width && image.height == w.height)
            return static_cast<uint32_t>(i);
    }
    return kNone;
}

/* The images of a model's materials for a set, resolved on first use. */
const BoundSet *bound_set(ZrModel *model, ZrTextureSet *set) {
    for (const BoundSet &b : model->bound)
        if (b.serial == set->serial)
            return &b;
    BoundSet bound;
    bound.serial = set->serial;
    bound.images.assign(model->materials.size() * 2, kNone);
    const Binding *binding = nullptr;
    for (const Binding &candidate : model->bindings)
        if (std::memcmp(candidate.key, set->key, 16) == 0) {
            binding = &candidate;
            break;
        }
    uint32_t wanted = 0;
    for (size_t i = 0; i < model->materials.size(); i++) {
        const Window *windows[2] = {&model->materials[i].texture, &model->materials[i].reflection};
        for (int k = 0; k < 2; k++) {
            if (windows[k]->mode == 0)
                continue;
            wanted++;
            uint32_t image = binding ? get_u32(binding->images + i * 8 + k * 4) : find_window(*set, *windows[k]);
            if (image != kNone && image >= set->images.size())
                image = kNone;
            bound.images[i * 2 + k] = image;
            if (image == kNone)
                bound.missing++;
        }
    }
    if (!binding) {
        char model_key[33], set_key[33];
        key_text(model->info.key, model_key);
        key_text(set->key, set_key);
        zlog_write(log_channel(), ZLOG_WARN,
                   "model '%s' (%s) is drawn with texture set %s, which is none of the %zu sets its twin was "
                   "resolved against: %u of %u texture windows were found in the set by their values",
                   model->info.name, model_key, set_key, model->bindings.size(), wanted - bound.missing, wanted);
    }
    /* Sets closed since their binding leave entries behind. They are few and small. */
    model->bound.push_back(std::move(bound));
    return &model->bound.back();
}

/* ---- The scene of a frame ---- */

struct Scene {
    bool view_open = false;
    ZrViewParams view = {};
    ZrSceneStats stats = {};
    /* Work arrays of the vertex stage, kept between runs. */
    std::vector<Zr2dVertex> strip;
    std::vector<uint8_t> clip;
    std::vector<Zr2dVertex> triangles;
};

void destroy_scene(void *data) {
    delete static_cast<Scene *>(data);
}

Scene *scene_of(ZrFrame *f) {
    Scene *scene = static_cast<Scene *>(zr_frame_scene_slot(f));
    if (!scene) {
        scene = new Scene();
        zr_frame_set_scene_slot(f, scene, destroy_scene);
    }
    return scene;
}

/* Things that are reported once. */
enum {
    kReportSkinned,
    kReportPointLights,
    kReportHighlight,
    kReportSides,
    kReportShape,
    kReportProjection,
    kReportNoView,
    kReportKinds
};
std::atomic<uint32_t> reported[kReportKinds];

const char *family_name(uint32_t family) {
    static const char *const names[ZR_FAMILY_COUNT] = {"0",       "ENV", "PLAIN",   "PROREAL",
                                                       "ADD_ENV", "ADD", "TEX_ENV", "DROP"};
    return family < ZR_FAMILY_COUNT ? names[family] : "unknown";
}

/* True the first time a kind is reported for a family. */
bool first_report(int kind, uint32_t family) {
    uint32_t bit = 1u << (family < 31 ? family : 31);
    return (reported[kind].fetch_or(bit) & bit) == 0;
}

/* a * b for row vectors: a is applied first. */
void matrix_multiply(float out[16], const float a[16], const float b[16]) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            out[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] + a[i * 4 + 2] * b[2 * 4 + j] +
                             a[i * 4 + 3] * b[3 * 4 + j];
}

/* The conversion of a color lane to the byte the rasteriser gets: clamped above, cut to a
 * whole number and reduced to 8 bits, so a negative value wraps as it did in the original. */
uint32_t color_byte(float value, float limit) {
    if (!(value < limit))
        value = limit; /* also takes a value that is not a number */
    if (value < -2147483520.0f)
        value = -2147483520.0f;
    return static_cast<uint32_t>(static_cast<int32_t>(value)) & 0xFFu;
}

uint8_t clamp_byte(float value) {
    if (!(value > 0.0f))
        return 0;
    return value >= 255.0f ? 255 : static_cast<uint8_t>(value);
}

/* What a run needs besides its vertices. */
struct StageInput {
    const ZrViewParams *view;
    float clip_matrix[16];      /* the block's space to clip space */
    const float *positions;     /* x, y, z, s per vertex */
    const float *tex_t;         /* t per vertex */
    const float *normals;       /* 3 per vertex, or null */
    const float *float_colors;  /* 4 per vertex, or null */
    const uint8_t *byte_colors; /* 4 per vertex, or null */
    bool byte_colors_signed;
    float uv_scroll[2];
    float u_scale, u_offset, v_scale, v_offset; /* s and t to the coordinates of the material's image */
    float fog_params[4];
    bool fog_constant; /* the skinned families use one value per model */
    float fog_value;
    bool fog_off;
    float multiply_color[4];
    float material_color[4]; /* times the multiply color, lane w is the alpha */
    const ZrLightParams *lights;
};

/* The steps every family shares for the vertices of one strip: the multiplication by the
 * clip matrix with its clip test, the divide, the screen position in sixteenths of a pixel,
 * the depth, the texture coordinates and the fog. clip[i] is not 0 for a vertex outside
 * the clip volume. */
void stage_positions(const StageInput &in, uint32_t count, Zr2dVertex *out, uint8_t *clip) {
    const float *m = in.clip_matrix;
    const ZrViewParams &view = *in.view;
    const int32_t origin_x = static_cast<int32_t>(view.draw_origin[0] * 16.0f);
    const int32_t origin_y = static_cast<int32_t>(view.draw_origin[1] * 16.0f);
    for (uint32_t i = 0; i < count; i++) {
        const float *p = in.positions + i * 4;
        float x = ((m[0] * p[0] + m[4] * p[1]) + m[8] * p[2]) + m[12];
        float y = ((m[1] * p[0] + m[5] * p[1]) + m[9] * p[2]) + m[13];
        float z = ((m[2] * p[0] + m[6] * p[1]) + m[10] * p[2]) + m[14];
        float w = ((m[3] * p[0] + m[7] * p[1]) + m[11] * p[2]) + m[15];
        float limit = std::fabs(w);
        /* A vertex is inside while x, y and z stay within w. The comparisons are written so
         * that a value that is not a number counts as outside. */
        bool inside = std::fabs(x) <= limit && std::fabs(y) <= limit && std::fabs(z) <= limit && limit > 0.0f;
        Zr2dVertex &v = out[i];
        if (!inside) {
            clip[i] = 1;
            v = Zr2dVertex{};
            continue;
        }
        clip[i] = 0;
        float q = 1.0f / w;
        float sx = x * q * view.screen_scale[0] + view.screen_offset[0];
        float sy = y * q * view.screen_scale[1] + view.screen_offset[1];
        float sz = z * q * view.screen_scale[2] + view.screen_offset[2];
        /* Fixed point with 4 fraction bits by cutting the rest off, then the drawing offset. */
        v.x = static_cast<int32_t>(sx * 16.0f) - origin_x;
        v.y = static_cast<int32_t>(sy * 16.0f) - origin_y;
        v.z = sz <= 0.0f ? 0u : sz >= 16777215.0f ? 0xFFFFFFu : static_cast<uint32_t>(sz);
        /* The original writes s * Q, t * Q and Q. The frame takes s and t with Q beside them,
         * which is the same interpolation. */
        float s = p[3] + in.uv_scroll[0];
        float t = in.tex_t[i] + in.uv_scroll[1];
        v.s = s * in.u_scale + in.u_offset;
        v.t = t * in.v_scale + in.v_offset;
        v.q = q;
        if (in.fog_off) {
            v.fog = 255;
        } else {
            float fog = in.fog_constant ? in.fog_value : in.fog_params[2] + in.fog_params[3] * q;
            if (!in.fog_constant) {
                if (fog < in.fog_params[0])
                    fog = in.fog_params[0];
                if (fog > in.fog_params[1])
                    fog = in.fog_params[1];
            }
            v.fog = clamp_byte(fog);
        }
    }
}

/* The color of vertex i as the arrays give it, 128 for full intensity. */
inline void vertex_color(const StageInput &in, uint32_t i, float c[4]) {
    if (in.byte_colors) {
        const uint8_t *b = in.byte_colors + i * 4;
        for (int k = 0; k < 4; k++)
            c[k] = in.byte_colors_signed ? static_cast<float>(static_cast<int8_t>(b[k])) : static_cast<float>(b[k]);
    } else if (in.float_colors) {
        std::memcpy(c, in.float_colors + i * 4, 16);
    } else {
        c[0] = c[1] = c[2] = c[3] = 128.0f;
    }
}

/* The vertex color programs of the plain family: the vertex color times the multiply color
 * in all four lanes, each clamped to 255. */
void stage_color_vertex_color(const StageInput &in, uint32_t count, const uint8_t *clip, Zr2dVertex *out) {
    for (uint32_t i = 0; i < count; i++) {
        if (clip[i])
            continue;
        float c[4];
        vertex_color(in, i, c);
        out[i].rgba = color_byte(c[0] * in.multiply_color[0], 255.0f) |
                      color_byte(c[1] * in.multiply_color[1], 255.0f) << 8 |
                      color_byte(c[2] * in.multiply_color[2], 255.0f) << 16 |
                      color_byte(c[3] * in.multiply_color[3], 255.0f) << 24;
    }
}

/* The lit programs of the plain family: the dot product of the normal with each of the
 * three light directions, negative results taken as 0, weights the light colors. The sum
 * times the material color plus the ambient color, times the vertex color, is the color.
 * The alpha is the material alpha times the vertex alpha. Red, green and blue are clamped
 * to 255 and the alpha to 128. */
void stage_color_light(const StageInput &in, uint32_t count, const uint8_t *clip, Zr2dVertex *out) {
    static const ZrLightParams kNoLights = {{}, {}, {1.0f, 1.0f, 1.0f, 1.0f}, {}, 0, {}, {}};
    const ZrLightParams &l = in.lights ? *in.lights : kNoLights;
    for (uint32_t i = 0; i < count; i++) {
        if (clip[i])
            continue;
        float weight[3] = {0.0f, 0.0f, 0.0f};
        if (in.normals) {
            const float *n = in.normals + i * 3;
            for (int k = 0; k < 3; k++) {
                float dot = n[0] * l.direction[k][0] + n[1] * l.direction[k][1] + n[2] * l.direction[k][2];
                weight[k] = dot > 0.0f ? dot : 0.0f;
            }
        }
        float c[4];
        vertex_color(in, i, c);
        uint32_t rgba = 0;
        for (int k = 0; k < 3; k++) {
            float sum = weight[0] * l.color[0][k] + weight[1] * l.color[1][k] + weight[2] * l.color[2][k];
            float lit = sum * in.material_color[k] + l.ambient[k];
            rgba |= color_byte(lit * c[k], 255.0f) << (k * 8);
        }
        rgba |= color_byte(in.material_color[3] * c[3], 128.0f) << 24;
        out[i].rgba = rgba;
    }
}

/* Walks a strip and appends the triangles that survive: a triangle is dropped when one of
 * its three vertices is outside the clip volume. Returns the number of triangles dropped. */
uint32_t stage_assemble(const Zr2dVertex *strip, const uint8_t *clip, uint32_t count,
                        std::vector<Zr2dVertex> &triangles) {
    uint32_t rejected = 0;
    for (uint32_t i = 2; i < count; i++) {
        if (clip[i] | clip[i - 1] | clip[i - 2]) {
            rejected++;
            continue;
        }
        triangles.push_back(strip[i - 2]);
        triangles.push_back(strip[i - 1]);
        triangles.push_back(strip[i]);
    }
    return rejected;
}

/* Draws one item: every run of its block through the vertex stage. */
void draw_item(ZrFrame *f, Scene &scene, const ZrDrawItem &item) {
    ZrSceneStats &stats = scene.stats;
    stats.items++;
    ZrModel *model = item.model;
    uint32_t family = item.family;
    if (family < ZR_FAMILY_COUNT)
        stats.items_by_family[family]++;
    if (!model || item.block >= model->blocks.size()) {
        stats.items_skipped++;
        return;
    }
    if (family != ZR_FAMILY_PLAIN && family != ZR_FAMILY_ENV && family != ZR_FAMILY_ADD &&
        family != ZR_FAMILY_ADD_ENV) {
        if (first_report(kReportProjection, family))
            zlog_write(log_channel(), ZLOG_WARN, "not implemented: the %s family, its items are not drawn",
                       family_name(family));
        stats.items_skipped++;
        return;
    }
    const Block &block = model->blocks[item.block];
    bool skinned = family == ZR_FAMILY_ENV || family == ZR_FAMILY_ADD_ENV;
    if (skinned && first_report(kReportSkinned, family))
        zlog_write(log_channel(), ZLOG_WARN,
                   "not implemented: joints of the %s family, its blocks are drawn with the part matrix alone",
                   family_name(family));
    if ((family == ZR_FAMILY_ADD || family == ZR_FAMILY_ADD_ENV) && first_report(kReportPointLights, family))
        zlog_write(log_channel(), ZLOG_WARN, "not implemented: point lights of the %s family, they are left out",
                   family_name(family));
    if (item.variant > ZR_VARIANT_LIGHT && first_report(kReportHighlight, family))
        zlog_write(log_channel(), ZLOG_WARN,
                   "not implemented: highlights and reflections of the %s family, the blocks are drawn lit without",
                   family_name(family));
    if (item.sides != ZR_SIDES_BOTH && first_report(kReportSides, family))
        zlog_write(log_channel(), ZLOG_WARN, "not implemented: the face test of the %s family, both sides are drawn",
                   family_name(family));
    if (item.shape_weight != 0.0f && (block.info.arrays & ZR_ARRAY_MORPH) && first_report(kReportShape, family))
        zlog_write(log_channel(), ZLOG_WARN, "not implemented: the shape blend of the %s family", family_name(family));
    if (item.projection && first_report(kReportProjection, family))
        zlog_write(log_channel(), ZLOG_WARN, "not implemented: projections in the %s family", family_name(family));

    StageInput in = {};
    in.view = &scene.view;
    if (item.part_matrix)
        matrix_multiply(in.clip_matrix, item.part_matrix, scene.view.clip_matrix);
    else
        std::memcpy(in.clip_matrix, scene.view.clip_matrix, sizeof(in.clip_matrix));
    in.uv_scroll[0] = item.uv_scroll[0];
    in.uv_scroll[1] = item.uv_scroll[1];
    in.lights = item.lights;
    std::memcpy(in.multiply_color, item.multiply_color, sizeof(in.multiply_color));
    in.byte_colors_signed = (block.info.arrays & ZR_ARRAY_BYTE_COLORS_SIGNED) != 0;

    ZrState state = item.state;
    const float *fog_color = item.fog ? item.fog->color : scene.view.fog_color;
    const float *fog_params = item.fog ? item.fog->params : scene.view.fog_params;
    std::memcpy(in.fog_params, fog_params, sizeof(in.fog_params));
    in.fog_off = !state.fog || (item.flags & ZR_ITEM_NO_FOG_VALUE);
    in.fog_constant = skinned;
    in.fog_value = fog_color[3];
    if (state.fog)
        for (int k = 0; k < 3; k++)
            state.fog_color[k] = clamp_byte(fog_color[k]);
    if (!state.scissor_enable && scene.view.scissor[2] > 0) {
        state.scissor_enable = 1;
        std::memcpy(state.scissor, scene.view.scissor, sizeof(state.scissor));
    }

    const BoundSet *bound = item.texture_set ? bound_set(model, item.texture_set) : nullptr;
    bool lit = item.variant != ZR_VARIANT_VERTEX_COLOR;

    for (uint32_t r = 0; r < block.info.run_count; r++) {
        const Run &run = model->runs[block.info.first_run + r];
        const Material &material = model->materials[run.material];
        uint32_t n = run.vertex_count;
        stats.runs++;
        stats.vertices_in += n;
        if (n < 3)
            continue;
        stats.triangles_in += n - 2;

        /* The texture of the run. */
        in.u_scale = in.v_scale = 1.0f;
        in.u_offset = in.v_offset = 0.0f;
        if (!(item.flags & ZR_ITEM_STATE_TEXTURE)) {
            const Window &w = material.texture;
            ZrImage *image = nullptr;
            if (w.mode != 0 && bound) {
                uint32_t index = bound->images[run.material * 2];
                if (index != kNone)
                    image = zr_texture_set_image(item.texture_set, index);
            }
            if (image) {
                state.texture.kind = ZR_TEXTURE_IMAGE;
                state.texture.slot = 0;
                state.texture.image = image;
                state.filter_linear = (w.filter >> 5) & 1;
                state.clamp_u = w.wrap_s == kWrapClamp || w.wrap_s == kWrapRegionClamp;
                state.clamp_v = w.wrap_t == kWrapClamp || w.wrap_t == kWrapRegionClamp;
                state.texture_function = static_cast<uint8_t>(w.function & 3);
                state.texture_alpha = w.alpha_from_texture != 0;
                /* s and t count in whole textures. The image is the part of the texture that
                 * the wrap modes reach. A repeated region wraps every coordinate into
                 * itself, the other modes address texels from the texture's corner. */
                float texture_width = static_cast<float>(1u << (w.log2_width & 15));
                float texture_height = static_cast<float>(1u << (w.log2_height & 15));
                in.u_scale = texture_width / static_cast<float>(w.width);
                in.v_scale = texture_height / static_cast<float>(w.height);
                if (w.wrap_s != kWrapRegionRepeat)
                    in.u_offset = -static_cast<float>(w.x) / static_cast<float>(w.width);
                if (w.wrap_t != kWrapRegionRepeat)
                    in.v_offset = -static_cast<float>(w.y) / static_cast<float>(w.height);
            } else {
                state.texture = ZrTextureRef{};
                if (w.mode != 0)
                    stats.untextured_runs++;
            }
        }

        /* The material color of the run times the multiply color. Lane w is the alpha. */
        const float *color = (item.flags & ZR_ITEM_MATERIAL_COLOR) ? item.material_color : material.color;
        for (int k = 0; k < 3; k++)
            in.material_color[k] = color[k] * item.multiply_color[k];
        in.material_color[3] = material.alpha_scale * item.transparency * item.multiply_color[3];

        uint32_t local = run.first_vertex - block.first_vertex;
        in.positions = reinterpret_cast<const float *>(model->section[kSecPositions]) + run.first_vertex * 4ull;
        in.tex_t = reinterpret_cast<const float *>(model->section[kSecTexT]) + run.first_vertex;
        in.normals =
            (block.info.arrays & ZR_ARRAY_NORMALS)
                ? reinterpret_cast<const float *>(model->section[kSecNormals]) + (block.first[0] + local) * 3ull
                : nullptr;
        in.float_colors =
            (block.info.arrays & ZR_ARRAY_FLOAT_COLORS)
                ? reinterpret_cast<const float *>(model->section[kSecFloatColors]) + (block.first[1] + local) * 4ull
                : nullptr;
        in.byte_colors = (block.info.arrays & ZR_ARRAY_BYTE_COLORS)
                             ? model->section[kSecByteColors] + (block.first[2] + local) * 4ull
                             : nullptr;

        scene.strip.resize(n);
        scene.clip.resize(n);
        stage_positions(in, n, scene.strip.data(), scene.clip.data());
        if (lit)
            stage_color_light(in, n, scene.clip.data(), scene.strip.data());
        else
            stage_color_vertex_color(in, n, scene.clip.data(), scene.strip.data());
        scene.triangles.clear();
        uint32_t rejected = stage_assemble(scene.strip.data(), scene.clip.data(), n, scene.triangles);
        stats.triangles_rejected += rejected;
        stats.triangles_out += n - 2 - rejected;
        if (scene.triangles.empty())
            continue;
        zr_2d_set_state(f, &state);
        zr_2d_triangles(f, scene.triangles.data(), static_cast<int>(scene.triangles.size()));
        stats.draws++;
    }
}

} // namespace

/* ---- Assets ---- */

ZrModel *zr_model_open(ZrContext *c, ZfsSystem *fs, const uint8_t key[16]) {
    if (!fs || !key)
        return nullptr;
    ZrModel *m = new ZrModel();
    m->context = c;
    if (!open_twin_by_key(fs, key, m->bytes, "model")) {
        delete m;
        return nullptr;
    }
    return finish_model(m);
}

ZrModel *zr_model_open_path(ZrContext *c, ZfsSystem *fs, const char *game_path) {
    uint8_t key[16];
    if (!fs || !game_path || !twin_key_of_path(fs, game_path, key))
        return nullptr;
    return zr_model_open(c, fs, key);
}

ZrModel *zr_model_open_memory(ZrContext *c, const void *twin, size_t size) {
    if (!twin)
        return nullptr;
    ZrModel *m = new ZrModel();
    m->context = c;
    m->bytes.copy(twin, size);
    return finish_model(m);
}

void zr_model_close(ZrModel *model) {
    if (!model)
        return;
    model->bytes.release();
    delete model;
}

void zr_model_info(const ZrModel *model, ZrModelInfo *out) {
    *out = model->info;
}

int zr_model_block(const ZrModel *model, uint32_t block, ZrModelBlockInfo *out) {
    if (block >= model->blocks.size())
        return Z_ERROR_RANGE;
    *out = model->blocks[block].info;
    return Z_OK;
}

int zr_model_material(const ZrModel *model, uint32_t material, ZrModelMaterialInfo *out) {
    if (material >= model->materials.size())
        return Z_ERROR_RANGE;
    const Material &m = model->materials[material];
    out->flags = m.flags;
    out->textured = m.texture.mode != 0;
    out->alpha_test_hint = m.texture.mode != 0 && m.texture.alpha_from_texture != 0;
    std::memcpy(out->color, m.color, sizeof(out->color));
    std::memcpy(out->specular, m.specular, sizeof(out->specular));
    out->specular_exponent = m.specular_exponent;
    out->alpha_scale = m.alpha_scale;
    return Z_OK;
}

const float *zr_model_matrix(const ZrModel *model, uint32_t index) {
    if (index >= model->section_count[kSecMatrices])
        return nullptr;
    return reinterpret_cast<const float *>(model->section[kSecMatrices]) + index * 16ull;
}

int zr_model_binding(const ZrModel *model, uint32_t binding, uint8_t key_out[16], uint32_t *pairing_out) {
    if (binding >= model->bindings.size())
        return Z_ERROR_RANGE;
    if (key_out)
        std::memcpy(key_out, model->bindings[binding].key, 16);
    if (pairing_out)
        *pairing_out = model->bindings[binding].pairing;
    return Z_OK;
}

ZrTextureSet *zr_texture_set_open(ZrContext *c, ZfsSystem *fs, const uint8_t key[16]) {
    if (!fs || !key)
        return nullptr;
    ZrTextureSet *s = new ZrTextureSet();
    s->context = c;
    if (!open_twin_by_key(fs, key, s->bytes, "texture set")) {
        delete s;
        return nullptr;
    }
    return finish_texture_set(s);
}

ZrTextureSet *zr_texture_set_open_path(ZrContext *c, ZfsSystem *fs, const char *game_path) {
    uint8_t key[16];
    if (!fs || !game_path || !twin_key_of_path(fs, game_path, key))
        return nullptr;
    return zr_texture_set_open(c, fs, key);
}

ZrTextureSet *zr_texture_set_open_memory(ZrContext *c, const void *twin, size_t size) {
    if (!twin)
        return nullptr;
    ZrTextureSet *s = new ZrTextureSet();
    s->context = c;
    s->bytes.copy(twin, size);
    return finish_texture_set(s);
}

void zr_texture_set_close(ZrTextureSet *set) {
    if (!set)
        return;
    for (ZrTextureSet::Image &image : set->images)
        zr_image_destroy(image.image);
    set->bytes.release();
    delete set;
}

void zr_texture_set_key(const ZrTextureSet *set, uint8_t key_out[16]) {
    std::memcpy(key_out, set->key, 16);
}

uint32_t zr_texture_set_image_count(const ZrTextureSet *set) {
    return static_cast<uint32_t>(set->images.size());
}

ZrImage *zr_texture_set_image(ZrTextureSet *set, uint32_t index) {
    if (index >= set->images.size())
        return nullptr;
    ZrTextureSet::Image &image = set->images[index];
    if (!image.image && set->context) {
        image.image = zr_image_create(set->context, static_cast<int>(image.width), static_cast<int>(image.height));
        if (image.image)
            zr_image_update(image.image, set->bytes.data + image.offset);
    }
    return image.image;
}

int zr_model_bind(ZrModel *model, ZrTextureSet *set) {
    if (!model || !set)
        return Z_ERROR_INVALID_ARGUMENT;
    return bound_set(model, set)->missing;
}

/* ---- Scene ---- */

void zr_draw_item_default(ZrDrawItem *item, ZrModel *model, ZrTextureSet *set, uint32_t block) {
    *item = ZrDrawItem{};
    item->model = model;
    item->texture_set = set;
    item->block = static_cast<uint16_t>(block);
    item->identity = block;
    zr_state_default(&item->state);
    item->transparency = 1.0f;
    for (int k = 0; k < 4; k++)
        item->material_color[k] = item->multiply_color[k] = 1.0f;
    item->family = ZR_FAMILY_PLAIN;
    if (model && block < model->blocks.size()) {
        const ZrModelBlockInfo &info = model->blocks[block].info;
        item->family = static_cast<uint16_t>(info.family);
        item->variant = static_cast<uint16_t>(info.variant);
        std::memcpy(item->multiply_color, info.multiply_color, sizeof(item->multiply_color));
        item->uv_scroll[0] = info.uv_scroll[0];
        item->uv_scroll[1] = info.uv_scroll[1];
    }
}

void zr_scene_begin_view(ZrFrame *f, const ZrViewParams *view) {
    Scene *scene = scene_of(f);
    scene->view = *view;
    scene->view_open = true;
    scene->stats.views++;
}

void zr_scene_draw(ZrFrame *f, const ZrDrawItem *items, int count) {
    Scene *scene = scene_of(f);
    if (!scene->view_open) {
        if (first_report(kReportNoView, 0))
            zlog_write(log_channel(), ZLOG_ERROR, "zr_scene_draw outside a view: the items are not drawn");
        return;
    }
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < count; i++)
        draw_item(f, *scene, items[i]);
    scene->stats.cpu_microseconds += static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
}

void zr_scene_end_view(ZrFrame *f) {
    scene_of(f)->view_open = false;
}

void zr_scene_stats(ZrFrame *f, ZrSceneStats *out) {
    *out = scene_of(f)->stats;
}
