/* The scene renderer: readers of the model and texture set twins, and the vertex stage of
 * the model library's program families, see zr_scene.h.
 *
 * The twin layouts read here are the ones the converter documents: a model twin "ZMD1" of
 * version 2 and a texture set twin "ZTX1" of version 1. All values are little-endian.
 *
 * What the vertex stage computes follows the description of the original's vertex programs:
 * one multiplication by the block's clip matrix, a clip test of x, y and z against w, the
 * divide, scale and offset, the conversion to fixed point by truncation, texture coordinates
 * with the UV scroll, the fog value from Q, and the color of the lighting variant with its
 * clamps. A triangle is dropped whole when one of its three vertices fails the clip test.
 *
 * Where the description of the programs leaves a detail open, the comment of the step says
 * what was assumed. */
#include "zohar/zr_scene.h"

#include "zohar/zlog.h"

#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include <imgui.h>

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
    uint32_t layout = 0;    /* the vertex layout word: kLayoutShapeBlend says the strips ask for the blend */
    uint32_t morph_quadwords = 0;
    uint8_t shape_bytes[4] = {}; /* parameter, mode, weight and target kind */
};

const uint32_t kLayoutShapeBlend = 0x400;
/* The target kind that blends colors. Every other kind blends positions and normals. */
const uint8_t kShapeColors = 2;
/* Material flag of the map vertex layout. */
const uint32_t kMaterialMapLayout = 0x10;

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
        b.layout = get_u32(p + 0x48);
        o.joint_mode = get_u32(p + 0x4C);
        b.first_vertex = get_u32(p + 0x50);
        o.vertex_count = get_u32(p + 0x54);
        o.arrays = get_u32(p + 0x58);
        for (int k = 0; k < 8; k++)
            b.first[k] = get_u32(p + 0x5C + k * 4);
        uint32_t morph_quadwords = get_u32(p + 0x7C);
        b.morph_quadwords = morph_quadwords;
        std::memcpy(b.shape_bytes, p + 0x144, 4);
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
    std::vector<ZrSceneItemRecord> records;
    /* Work arrays of the vertex stage, kept between runs. */
    std::vector<float> blend;     /* blended shape values, 4 per value */
    std::vector<float> positions; /* x, y, z, s after the shape blend and the joints */
    std::vector<float> normals;   /* 3 per vertex after the same */
    std::vector<float> tex_t;
    std::vector<float> colors; /* blended vertex colors, 4 per vertex */
    std::vector<Zr2dVertex> strip, second;
    std::vector<uint32_t> highlight; /* the color of the highlight strip per vertex */
    std::vector<uint8_t> clip, skip;
    std::vector<uint32_t> triangles; /* corners of the triangles of a strip, 3 per triangle */
};

/* The items of the last frame that was freed, for the inspector, and the scenes of freed
 * frames, kept with their work arrays for the next frames. */
struct LastFrame {
    std::mutex mutex;
    std::vector<ZrSceneItemRecord> records;
    ZrSceneStats stats = {};
    std::vector<Scene *> spare;
};
LastFrame last_frame;
const size_t kSpareScenes = 2; /* a frame being drawn and one waiting */

void destroy_scene(void *data) {
    Scene *scene = static_cast<Scene *>(data);
    {
        std::lock_guard<std::mutex> lock(last_frame.mutex);
        last_frame.records.swap(scene->records);
        last_frame.stats = scene->stats;
        if (last_frame.spare.size() < kSpareScenes) {
            last_frame.spare.push_back(scene);
            scene = nullptr;
        }
    }
    delete scene;
}

Scene *scene_of(ZrFrame *f) {
    Scene *scene = static_cast<Scene *>(zr_frame_scene_slot(f));
    if (!scene) {
        {
            std::lock_guard<std::mutex> lock(last_frame.mutex);
            if (!last_frame.spare.empty()) {
                scene = last_frame.spare.back();
                last_frame.spare.pop_back();
            }
        }
        if (scene) {
            /* What a frame starts with. The work arrays keep their contents, which every run
             * sizes and writes before it reads them. */
            scene->view_open = false;
            scene->view = ZrViewParams{};
            scene->stats = ZrSceneStats{};
            scene->records.clear();
        } else {
            scene = new Scene();
        }
        zr_frame_set_scene_slot(f, scene, destroy_scene);
    }
    return scene;
}

/* Things that are reported once per family. */
enum {
    kReportFamily,
    kReportProjection,
    kReportNoBones,
    kReportBadJoint,
    kReportShapeLayout,
    kReportNoNormals,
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

/* A normal lane at least this large is the stand-in of a word the console reads as a number
 * near 2^128: the converter writes such normals scaled by 2^-32, near 2^96 (x1_model_twin.cpp,
 * wide_normals). Real normals have length 1. */
constexpr float kWideNormalLane = 0x1p64f;

/* A result as the console's vector unit keeps it: beyond the largest magnitude it is that
 * magnitude with its sign (the host's FLT_MAX stands for it). */
inline double console_clamp(double value) {
    const double limit = 3.4028234663852886e38;
    return value > limit ? limit : value < -limit ? -limit : value;
}

inline float dot3(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* The table of 114 unit vectors that the normal indices of map blocks select: the pole that
 * points down, seven rings of 16 at -60, -45, -30, 0, 30, 45 and 60 degrees of elevation, and
 * the pole that points up. The original's table holds these values with three decimals. */
const float *normal_table() {
    static float table[114][3];
    static std::once_flag once;
    std::call_once(once, [] {
        static const double kElevation[7] = {-60, -45, -30, 0, 30, 45, 60};
        const double kDegree = 3.14159265358979323846 / 180.0;
        auto rounded = [](double v) { return static_cast<float>(std::round(v * 1000.0) / 1000.0); };
        table[0][1] = -1.0f;
        table[113][1] = 1.0f;
        for (int ring = 0; ring < 7; ring++)
            for (int k = 0; k < 16; k++) {
                float *v = table[1 + ring * 16 + k];
                double around = std::cos(kElevation[ring] * kDegree);
                v[0] = rounded(std::sin(k * 22.5 * kDegree) * around);
                v[1] = rounded(std::sin(kElevation[ring] * kDegree));
                v[2] = rounded(std::cos(k * 22.5 * kDegree) * around);
            }
    });
    return &table[0][0];
}
const uint32_t kNormalTableSize = 114;

/* What a run needs besides its vertices. */
struct StageInput {
    const ZrViewParams *view;
    float clip_matrix[16];         /* the block's space to clip space */
    const float *positions;        /* x, y, z, s per vertex */
    const float *tex_t;            /* t per vertex */
    const float *normals;          /* 3 per vertex, or null */
    const uint8_t *normal_indices; /* 1 per vertex into the normal table, or null */
    const float *face_normals;     /* 3 per vertex, or null */
    const float *float_colors;     /* 4 per vertex, or null */
    const uint8_t *byte_colors;    /* 4 per vertex, or null */
    bool byte_colors_signed;
    float uv_scroll[2];
    float u_scale, u_offset, v_scale, v_offset; /* s and t to the coordinates of the material's image */
    float fog_params[4];
    bool fog_constant; /* the skinned families use one value per model */
    float fog_value;
    bool fog_off;
    bool no_clip_test; /* the silhouette programs draw every triangle */
    float multiply_color[4];
    float material_color[4]; /* times the multiply color, lane w is the alpha */
    const ZrLightParams *lights;
    /* The color program. */
    uint32_t variant;
    bool point_lights;
    float alpha_limit; /* 128 in the lit programs, 110 in the silhouette */
    bool flat;         /* one color for every vertex */
    uint32_t flat_color;
    bool skinned; /* the face test takes its normals from the strip's own positions */
    uint32_t sides;
    /* Highlight and reflection. */
    float specular[3]; /* the specular color times the highlight scale */
    int squarings;     /* the highlight is squared this many times */
    bool normalize;
    float reflection_window[4];
    const float *reflection_rotation;
    float reflection_u_scale, reflection_u_offset, reflection_v_scale, reflection_v_offset;
    uint32_t reflection_color;
    /* The projected texture of the PROREAL family: the block's space to the projector's,
     * and the window. Null for the other families. */
    const float *projector;
    float projection_window[4];
    bool hard_step; /* the step instead of the light, see ZrProjectionParams */
};

/* The shape blend: every value mixes the two quadwords of its pair by the weight. The form
 * first + (second - first) * weight is assumed. With both targets equal, as in most of the
 * data, every form gives the same value. */
void stage_shape_blend(const float *targets, uint32_t values, float weight, float *out) {
    for (uint32_t j = 0; j < values; j++) {
        const float *a = targets + j * 8ull, *b = a + 4;
        for (int k = 0; k < 4; k++)
            out[j * 4ull + k] = a[k] + (b[k] - a[k]) * weight;
    }
}

/* The joints of the skinned programs. A vertex and its normal go through the matrix of each
 * of the vertex's joints, and the results are summed by the weights. The programs for up to
 * four joints stop at the first unused entry, the programs for one joint take the first
 * matrix with a weight of 1, the programs for two read both entries. Returns the number of
 * references to a matrix that the item did not give. */
uint32_t stage_skin(const float *positions, const float *normals, const uint8_t *indices, const float *weights,
                    uint32_t count, uint32_t joint_mode, const float *bones, uint32_t bone_count, float *positions_out,
                    float *normals_out) {
    uint32_t bad = 0;
    const uint32_t limit = joint_mode == 1 ? 1 : joint_mode == 2 ? 2 : 4;
    for (uint32_t i = 0; i < count; i++) {
        const float *p = positions + i * 4ull;
        const float *n = normals ? normals + i * 3ull : nullptr;
        float sum[3] = {0, 0, 0}, normal[3] = {0, 0, 0};
        for (uint32_t k = 0; k < limit; k++) {
            uint32_t index = indices[i * 4ull + k];
            if (index == 0xFF) {
                if (joint_mode == 4)
                    break;
                continue;
            }
            if (index >= bone_count) {
                bad++;
                continue;
            }
            const float *m = bones + index * 16ull;
            float w = joint_mode == 1 ? 1.0f : weights[i * 4ull + k];
            for (int c = 0; c < 3; c++) {
                sum[c] += w * (((m[c] * p[0] + m[4 + c] * p[1]) + m[8 + c] * p[2]) + m[12 + c]);
                if (n)
                    normal[c] += w * ((m[c] * n[0] + m[4 + c] * n[1]) + m[8 + c] * n[2]);
            }
        }
        float *out = positions_out + i * 4ull;
        out[0] = sum[0];
        out[1] = sum[1];
        out[2] = sum[2];
        out[3] = p[3];
        if (n)
            std::memcpy(normals_out + i * 3ull, normal, sizeof(normal));
    }
    return bad;
}

void stage_normalize(float *normals, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        float *n = normals + i * 3ull;
        float square = dot3(n, n);
        if (square > 0.0f) {
            float scale = 1.0f / std::sqrt(square);
            n[0] *= scale;
            n[1] *= scale;
            n[2] *= scale;
        }
    }
}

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
        const float *p = in.positions + i * 4ull;
        float x = ((m[0] * p[0] + m[4] * p[1]) + m[8] * p[2]) + m[12];
        float y = ((m[1] * p[0] + m[5] * p[1]) + m[9] * p[2]) + m[13];
        float z = ((m[2] * p[0] + m[6] * p[1]) + m[10] * p[2]) + m[14];
        float w = ((m[3] * p[0] + m[7] * p[1]) + m[11] * p[2]) + m[15];
        float limit = std::fabs(w);
        /* A vertex is inside while x, y and z stay within w. The comparisons are written so
         * that a value that is not a number counts as outside. Without the clip test only a
         * vertex that cannot be divided is left out. */
        bool inside = in.no_clip_test
                          ? limit > 0.0f
                          : std::fabs(x) <= limit && std::fabs(y) <= limit && std::fabs(z) <= limit && limit > 0.0f;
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
        /* Fixed point with 4 fraction bits by cutting the rest off, then the drawing offset.
         * The limits only matter without the clip test. */
        if (!(sx > -1.0e6f))
            sx = -1.0e6f;
        if (sx > 1.0e6f)
            sx = 1.0e6f;
        if (!(sy > -1.0e6f))
            sy = -1.0e6f;
        if (sy > 1.0e6f)
            sy = 1.0e6f;
        v.x = static_cast<int32_t>(sx * 16.0f) - origin_x;
        v.y = static_cast<int32_t>(sy * 16.0f) - origin_y;
        v.z = !(sz > 0.0f) ? 0u : sz >= 16777215.0f ? 0xFFFFFFu : static_cast<uint32_t>(sz);
        /* The original writes s * Q, t * Q and Q. The frame takes s and t with Q beside them,
         * which is the same interpolation. */
        if (const float *pm = in.projector) {
            /* The projected texture: x and y in the projector's space fitted into the window. */
            float px = ((pm[0] * p[0] + pm[4] * p[1]) + pm[8] * p[2]) + pm[12];
            float py = ((pm[1] * p[0] + pm[5] * p[1]) + pm[9] * p[2]) + pm[13];
            v.s = px * in.projection_window[1] + in.projection_window[0];
            v.t = py * in.projection_window[3] + in.projection_window[2];
        } else {
            float s = p[3] + in.uv_scroll[0];
            float t = in.tex_t[i] + in.uv_scroll[1];
            v.s = s * in.u_scale + in.u_offset;
            v.t = t * in.v_scale + in.v_offset;
        }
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
    if (in.float_colors) {
        std::memcpy(c, in.float_colors + i * 4ull, 16);
    } else if (in.byte_colors) {
        const uint8_t *b = in.byte_colors + i * 4ull;
        for (int k = 0; k < 4; k++)
            c[k] = in.byte_colors_signed ? static_cast<float>(static_cast<int8_t>(b[k])) : static_cast<float>(b[k]);
    } else {
        c[0] = c[1] = c[2] = c[3] = 128.0f;
    }
}

const ZrLightParams kNoLights = {{}, {}, {1.0f, 1.0f, 1.0f, 1.0f}, {}, 0, {}, {}};

/* The color programs.
 *
 * Vertex color: the vertex color times the multiply color in all four lanes, each clamped
 * to 255.
 *
 * Light: the dot product of the normal with each of the three light directions, negative
 * results taken as 0, weights the light colors. The sum times the material color plus the
 * ambient color, times the vertex color, is the color. The alpha is the material alpha
 * times the vertex alpha. Red, green and blue are clamped to 255 and the alpha to the
 * limit of the program.
 *
 * Highlight: the direction from the vertex to the camera is mirrored about the normal. Its
 * dot product with each light direction, negative results taken as 0, is squared k + 1
 * times and weights the light colors. The sum times the specular color and the highlight
 * scale, times the vertex color, is the highlight. The one-strip program adds it to the
 * color, the two-strip program writes it to highlight_out as the color of a second strip.
 * Assumed: the direction to the camera is brought to length 1 first, and the highlight strip
 * carries an alpha of 128.
 *
 * Reflection: the mirrored direction, turned by the reflection rotation, gives the texture
 * coordinates of the second strip in reflection_out. Assumed: x and y of the turned vector
 * are moved from -1..1 to 0..1 and mapped onto the window, whose lanes are read as the start
 * and the extent of u, then of v. The windows of the files fit that reading: (0.125, 0.125,
 * 0.75, 0.25) and (0.875, 0.0625, 0, 0.125) are areas of 128 x 64 and 64 x 32 texels.
 *
 * Point lights: each light adds its color times max(0, normal . offset) / |offset|^2, with
 * the offset from the vertex to the light. Assumed: the sum joins the vertex color before
 * the program multiplies it. Map blocks take the normal from the table by their index. */
void stage_colors(const StageInput &in, uint32_t count, const uint8_t *clip, Zr2dVertex *out, uint32_t *highlight_out,
                  Zr2dVertex *reflection_out) {
    const ZrLightParams &l = in.lights ? *in.lights : kNoLights;
    const bool lit = in.variant != ZR_VARIANT_VERTEX_COLOR;
    const bool highlight = in.variant >= ZR_VARIANT_SPECULAR && in.normals;
    const float *table =
        (in.point_lights || in.hard_step) && !in.normals && in.normal_indices ? normal_table() : nullptr;
    for (uint32_t i = 0; i < count; i++) {
        if (clip[i])
            continue;
        if (in.flat) {
            out[i].rgba = in.flat_color;
            continue;
        }
        float c[4];
        vertex_color(in, i, c);
        const float *n = in.normals ? in.normals + i * 3ull : nullptr;
        const float *p = in.positions + i * 4ull;
        if (in.point_lights) {
            const float *pn = n;
            if (table && in.normal_indices[i] < kNormalTableSize)
                pn = table + in.normal_indices[i] * 3ull;
            if (pn) {
                for (int k = 0; k < l.point_count && k < 3; k++) {
                    float offset[3] = {l.point_position[k][0] - p[0], l.point_position[k][1] - p[1],
                                       l.point_position[k][2] - p[2]};
                    float square = dot3(offset, offset);
                    float d = dot3(pn, offset);
                    if (!(d > 0.0f) || !(square > 0.0f))
                        continue;
                    d /= square;
                    c[0] += d * l.point_color[k][0];
                    c[1] += d * l.point_color[k][1];
                    c[2] += d * l.point_color[k][2];
                }
            }
        }
        if (in.hard_step) {
            /* The step of the projected texture: no color where the normal turns away from
             * the first light direction. A vertex without a normal keeps its color. */
            const float *hn = n;
            if (table && in.normal_indices[i] < kNormalTableSize)
                hn = table + in.normal_indices[i] * 3ull;
            if (hn && !(dot3(hn, l.direction[0]) > 0.0f))
                c[0] = c[1] = c[2] = 0.0f;
        }
        if (!lit) {
            out[i].rgba = color_byte(c[0] * in.multiply_color[0], 255.0f) |
                          color_byte(c[1] * in.multiply_color[1], 255.0f) << 8 |
                          color_byte(c[2] * in.multiply_color[2], 255.0f) << 16 |
                          color_byte(c[3] * in.multiply_color[3], 255.0f) << 24;
            continue;
        }
        float weight[3] = {0.0f, 0.0f, 0.0f};
        if (n) {
            for (int k = 0; k < 3; k++) {
                float d = dot3(n, l.direction[k]);
                weight[k] = d > 0.0f ? d : 0.0f;
            }
        }
        float shine[3] = {0.0f, 0.0f, 0.0f};
        if (highlight) {
            float to_camera[3] = {l.camera[0] - p[0], l.camera[1] - p[1], l.camera[2] - p[2]};
            float square = dot3(to_camera, to_camera);
            float scale = square > 0.0f ? 1.0f / std::sqrt(square) : 0.0f;
            to_camera[0] *= scale;
            to_camera[1] *= scale;
            to_camera[2] *= scale;
            const bool wide = std::fabs(n[0]) >= kWideNormalLane || std::fabs(n[1]) >= kWideNormalLane ||
                              std::fabs(n[2]) >= kWideNormalLane;
            float mirrored[3];
            float power[3];
            if (!wide) {
                float twice = 2.0f * dot3(n, to_camera);
                mirrored[0] = twice * n[0] - to_camera[0];
                mirrored[1] = twice * n[1] - to_camera[1];
                mirrored[2] = twice * n[2] - to_camera[2];
                for (int k = 0; k < 3; k++) {
                    float d = dot3(mirrored, l.direction[k]);
                    d = d > 0.0f ? d : 0.0f;
                    for (int step = 0; step < in.squarings; step++)
                        d *= d;
                    power[k] = d;
                }
                for (int k = 0; k < 3; k++)
                    shine[k] = (power[0] * l.color[0][k] + power[1] * l.color[1][k] + power[2] * l.color[2][k]) *
                               in.specular[k] * c[k];
            } else {
                /* A wide normal: the console's unit clamps every result at its largest
                 * magnitude, so the mirrored direction is that magnitude with the sign of the
                 * normal's lanes, each power is 0 or the largest value, and the highlight
                 * saturates where its factors are not zero. The steps are taken in double
                 * and clamped like the unit's, so no infinity or NaN reaches the colour. */
                double twice = console_clamp(
                    2.0 * (static_cast<double>(n[0]) * to_camera[0] + static_cast<double>(n[1]) * to_camera[1] +
                           static_cast<double>(n[2]) * to_camera[2]));
                for (int k = 0; k < 3; k++)
                    mirrored[k] = static_cast<float>(console_clamp(twice * n[k] - to_camera[k]));
                for (int k = 0; k < 3; k++) {
                    double d = console_clamp(static_cast<double>(mirrored[0]) * l.direction[k][0] +
                                             static_cast<double>(mirrored[1]) * l.direction[k][1] +
                                             static_cast<double>(mirrored[2]) * l.direction[k][2]);
                    d = d > 0.0 ? d : 0.0;
                    for (int step = 0; step < in.squarings; step++)
                        d = console_clamp(d * d);
                    power[k] = static_cast<float>(d);
                }
                for (int k = 0; k < 3; k++) {
                    double sum = console_clamp(static_cast<double>(power[0]) * l.color[0][k] +
                                               static_cast<double>(power[1]) * l.color[1][k] +
                                               static_cast<double>(power[2]) * l.color[2][k]);
                    shine[k] = static_cast<float>(console_clamp(console_clamp(sum * in.specular[k]) * c[k]));
                }
            }
            if (reflection_out) {
                float turned[2] = {mirrored[0], mirrored[1]};
                if (const float *r = in.reflection_rotation) {
                    if (!wide) {
                        turned[0] = (mirrored[0] * r[0] + mirrored[1] * r[4]) + mirrored[2] * r[8];
                        turned[1] = (mirrored[0] * r[1] + mirrored[1] * r[5]) + mirrored[2] * r[9];
                    } else {
                        turned[0] = static_cast<float>(console_clamp(
                            (static_cast<double>(mirrored[0]) * r[0] + static_cast<double>(mirrored[1]) * r[4]) +
                            static_cast<double>(mirrored[2]) * r[8]));
                        turned[1] = static_cast<float>(console_clamp(
                            (static_cast<double>(mirrored[0]) * r[1] + static_cast<double>(mirrored[1]) * r[5]) +
                            static_cast<double>(mirrored[2]) * r[9]));
                    }
                }
                float u = in.reflection_window[0] + (turned[0] * 0.5f + 0.5f) * in.reflection_window[1];
                float v = in.reflection_window[2] + (turned[1] * 0.5f + 0.5f) * in.reflection_window[3];
                Zr2dVertex &second = reflection_out[i];
                second = out[i];
                second.s = u * in.reflection_u_scale + in.reflection_u_offset;
                second.t = v * in.reflection_v_scale + in.reflection_v_offset;
                second.rgba = in.reflection_color;
            }
        }
        const bool separate = in.variant == ZR_VARIANT_SPECULAR_TWO_STRIPS && highlight_out;
        uint32_t rgba = 0;
        for (int k = 0; k < 3; k++) {
            float sum = weight[0] * l.color[0][k] + weight[1] * l.color[1][k] + weight[2] * l.color[2][k];
            float value = (sum * in.material_color[k] + l.ambient[k]) * c[k];
            if (!separate)
                value += shine[k];
            rgba |= color_byte(value, 255.0f) << (k * 8);
        }
        rgba |= color_byte(in.material_color[3] * c[3], in.alpha_limit) << 24;
        out[i].rgba = rgba;
        if (separate)
            highlight_out[i] = color_byte(shine[0], 255.0f) | color_byte(shine[1], 255.0f) << 8 |
                               color_byte(shine[2], 255.0f) << 16 | 0x80000000u;
    }
}

/* The face test of the passes that draw one side. skip[i] is set for a triangle that the
 * pass does not draw, by the sign of the dot product of the triangle's normal with the
 * direction from its last vertex to the camera.
 *
 * The rigid families read the face normals of the block, which point into the surface: a
 * triangle faces the camera when the product is negative. The skinned families build the
 * normal from the last three positions after the joints, as the cross product of two edges
 * with the edge order swapped on every vertex. The swap is chosen so that the result points
 * the way the stored face normals of rigid blocks do: against (p1 - p0) x (p2 - p0) for an
 * even vertex of the strip and along it for an odd one. Measured over the blocks of a field
 * scene, this rule gives the sign of the stored normal for every triangle.
 *
 * A rigid block without face normals takes the same rule. The original's program read the
 * normal array at 3n + 1 of the batch buffer, which such a block does not upload, so its test
 * used values that an earlier batch left there and had no rule of its own. The rule of the
 * stored normals is what the block's face flag asks for. A triangle whose product is exactly
 * 0 counts as a back face (assumed). */
void stage_face_test(const StageInput &in, uint32_t count, uint8_t *skip) {
    static const float kOrigin[4] = {0, 0, 0, 0};
    const float *camera = in.lights ? in.lights->camera : kOrigin;
    skip[0] = 0;
    if (count > 1)
        skip[1] = 0;
    for (uint32_t i = 2; i < count; i++) {
        const float *p2 = in.positions + i * 4ull;
        float normal[3];
        if (in.skinned || !in.face_normals) {
            const float *p0 = p2 - 8, *p1 = p2 - 4;
            float a[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
            float b[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
            float sign = (i & 1) ? 1.0f : -1.0f;
            normal[0] = sign * (a[1] * b[2] - a[2] * b[1]);
            normal[1] = sign * (a[2] * b[0] - a[0] * b[2]);
            normal[2] = sign * (a[0] * b[1] - a[1] * b[0]);
        } else {
            std::memcpy(normal, in.face_normals + i * 3ull, sizeof(normal));
        }
        float to_camera[3] = {camera[0] - p2[0], camera[1] - p2[1], camera[2] - p2[2]};
        bool front = dot3(normal, to_camera) < 0.0f;
        skip[i] = in.sides == ZR_SIDES_FRONT ? !front : front;
    }
}

/* Walks a strip and appends the corners of the triangles that survive, as indices into the
 * strip: a triangle is dropped when one of its three vertices is outside the clip volume, or
 * when the face test marked it. */
void stage_assemble(const uint8_t *clip, const uint8_t *skip, uint32_t count, std::vector<uint32_t> &triangles,
                    uint32_t &rejected, uint32_t &culled) {
    for (uint32_t i = 2; i < count; i++) {
        if (clip[i] | clip[i - 1] | clip[i - 2]) {
            rejected++;
            continue;
        }
        if (skip && skip[i]) {
            culled++;
            continue;
        }
        triangles.push_back(i - 2);
        triangles.push_back(i - 1);
        triangles.push_back(i);
    }
}

/* Puts the image of a texture window into a state and gives the mapping of s and t, which
 * count in whole textures, to the image: scale and offset for u, then for v. The image is
 * the part of the texture that the wrap modes reach. A repeated region wraps every
 * coordinate into itself, the other modes address texels from the texture's corner. */
void window_state(const Window &w, ZrImage *image, ZrState &state, float map[4]) {
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.slot = 0;
    state.texture.image = image;
    state.filter_linear = (w.filter >> 5) & 1;
    state.clamp_u = w.wrap_s == kWrapClamp || w.wrap_s == kWrapRegionClamp;
    state.clamp_v = w.wrap_t == kWrapClamp || w.wrap_t == kWrapRegionClamp;
    state.texture_function = static_cast<uint8_t>(w.function & 3);
    state.texture_alpha = w.alpha_from_texture != 0;
    float texture_width = static_cast<float>(1u << (w.log2_width & 15));
    float texture_height = static_cast<float>(1u << (w.log2_height & 15));
    map[0] = texture_width / static_cast<float>(w.width);
    map[2] = texture_height / static_cast<float>(w.height);
    map[1] = w.wrap_s != kWrapRegionRepeat ? -static_cast<float>(w.x) / static_cast<float>(w.width) : 0.0f;
    map[3] = w.wrap_t != kWrapRegionRepeat ? -static_cast<float>(w.y) / static_cast<float>(w.height) : 0.0f;
}

void fill_record(ZrSceneItemRecord &record, const ZrDrawItem &item) {
    record = ZrSceneItemRecord{};
    record.identity = item.identity;
    record.block = item.block;
    record.family = item.family;
    record.variant = item.variant;
    record.pass = item.pass;
    record.sides = item.sides;
    record.flags = item.flags;
    record.blend = item.state.blend;
    record.image = ZR_IMAGE_NONE;
}

/* Draws one item: every run of its block through the vertex stage. */
void draw_item(ZrFrame *f, Scene &scene, const ZrDrawItem &item) {
    ZrSceneStats &stats = scene.stats;
    stats.items++;
    ZrModel *model = item.model;
    const uint32_t family = item.family;
    if (family < ZR_FAMILY_COUNT)
        stats.items_by_family[family]++;
    ZrSceneItemRecord local_record;
    ZrSceneItemRecord *record = &local_record;
    if (scene.records.size() < ZR_SCENE_RECORD_LIMIT) {
        scene.records.emplace_back();
        record = &scene.records.back();
    }
    fill_record(*record, item);
    if (!model || item.block >= model->blocks.size()) {
        stats.items_skipped++;
        return;
    }
    const Block &block = model->blocks[item.block];
    std::memcpy(record->model_name, model->info.name, sizeof(record->model_name));
    std::memcpy(record->block_name, block.info.name, sizeof(record->block_name));
    record->joint_mode = static_cast<uint8_t>(block.info.joint_mode);

    const bool silhouette = family == ZR_FAMILY_TEX_ENV, drop = family == ZR_FAMILY_DROP;
    const bool proreal = family == ZR_FAMILY_PROREAL;
    if (family != ZR_FAMILY_PLAIN && family != ZR_FAMILY_ENV && family != ZR_FAMILY_ADD &&
        family != ZR_FAMILY_ADD_ENV && !silhouette && !drop && !proreal) {
        if (first_report(kReportFamily, family))
            zlog_write(log_channel(), ZLOG_WARN, "the %s family is unknown, its items are not drawn",
                       family_name(family));
        stats.items_skipped++;
        return;
    }
    if (proreal && !item.projection) {
        if (first_report(kReportFamily, family))
            zlog_write(log_channel(), ZLOG_WARN, "an item of the %s family came without its projection: not drawn",
                       family_name(family));
        stats.items_skipped++;
        return;
    }
    /* The silhouette and drop shadow families have no program for the map vertex layout. */
    if ((silhouette || drop) && (block.info.material_flags & kMaterialMapLayout)) {
        stats.items_skipped++;
        return;
    }
    if (item.projection && !proreal && first_report(kReportProjection, family))
        zlog_write(log_channel(), ZLOG_WARN, "a projection on an item of the %s family is not used",
                   family_name(family));
    const uint32_t arrays = block.info.arrays;
    const bool skin_family = family == ZR_FAMILY_ENV || family == ZR_FAMILY_ADD_ENV || silhouette || drop || proreal;
    bool skinned = skin_family && (arrays & ZR_ARRAY_SKIN) && block.info.joint_mode != 0;
    if (skinned && (!item.bone_matrices || item.bone_count <= 0)) {
        if (first_report(kReportNoBones, family))
            zlog_write(log_channel(), ZLOG_WARN,
                       "a skinned block of the %s family ('%s' of '%s') came without bone matrices: such blocks "
                       "are drawn with the part matrix alone",
                       family_name(family), block.info.name, model->info.name);
        skinned = false;
    }
    const bool point_family = family == ZR_FAMILY_ADD || family == ZR_FAMILY_ADD_ENV;
    uint32_t variant = item.variant;
    if (silhouette)
        variant = ZR_VARIANT_LIGHT;
    /* The projected texture programs have no highlight. */
    if (proreal && variant != ZR_VARIANT_VERTEX_COLOR)
        variant = ZR_VARIANT_LIGHT;
    if (variant > ZR_VARIANT_REFLECTION)
        variant = ZR_VARIANT_LIGHT;
    if (variant >= ZR_VARIANT_SPECULAR && !(arrays & ZR_ARRAY_NORMALS)) {
        if (first_report(kReportNoNormals, family))
            zlog_write(log_channel(), ZLOG_WARN,
                       "a highlight program of the %s family on a block without normals ('%s' of '%s'): it is "
                       "drawn lit without",
                       family_name(family), block.info.name, model->info.name);
        variant = ZR_VARIANT_LIGHT;
    }
    /* The face test exists in the four families that draw the picture. */
    uint32_t sides = (silhouette || drop || proreal) ? static_cast<uint32_t>(ZR_SIDES_BOTH) : item.sides;
    if (sides > ZR_SIDES_BACK)
        sides = ZR_SIDES_BOTH;
    const bool face_skinned = family == ZR_FAMILY_ENV || family == ZR_FAMILY_ADD_ENV;
    /* The shape blend runs when the strips ask for it. The target kind selects colors, with
     * one pair per vertex, or positions and normals, with two. */
    bool blend_colors = false, blend_shape = false;
    if ((arrays & ZR_ARRAY_MORPH) && (block.layout & kLayoutShapeBlend)) {
        blend_colors = block.shape_bytes[3] == kShapeColors;
        blend_shape = !blend_colors;
        if (block.morph_quadwords != (blend_colors ? 2u : 4u)) {
            if (first_report(kReportShapeLayout, family))
                zlog_write(log_channel(), ZLOG_WARN,
                           "the shape targets of '%s' of '%s' do not have the size of their kind: the block is "
                           "drawn without the blend",
                           block.info.name, model->info.name);
            blend_colors = blend_shape = false;
        }
    }
    const float shape_weight = item.shape_weight > 1.0f ? 1.0f : item.shape_weight;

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
    in.byte_colors_signed = (arrays & ZR_ARRAY_BYTE_COLORS_SIGNED) != 0;
    in.no_clip_test = silhouette;
    in.variant = variant;
    in.point_lights = point_family && item.lights && item.lights->point_count > 0;
    in.alpha_limit = silhouette ? 110.0f : 128.0f;
    in.skinned = face_skinned;
    in.sides = sides;
    in.normalize = (item.flags & ZR_ITEM_NORMALIZE) && (skinned || variant >= ZR_VARIANT_SPECULAR);
    if (drop) {
        /* One flat color: lane w of the ambient color in all four lanes. */
        uint32_t lane = color_byte(item.lights ? item.lights->ambient[3] : 128.0f, 255.0f);
        in.flat = true;
        in.flat_color = lane | lane << 8 | lane << 16 | lane << 24;
    } else if (silhouette && block.info.joint_mode == 4) {
        /* The silhouette program for up to four joints writes the alpha alone. Assumed: red,
         * green and blue are 0. */
        in.flat = true;
        in.flat_color = 110u << 24;
    }
    const bool mirror = (item.flags & ZR_ITEM_MIRROR_Y) && skinned && face_skinned && sides != ZR_SIDES_BOTH;

    ZrState state = item.state;
    const float *fog_color = item.fog ? item.fog->color : scene.view.fog_color;
    const float *fog_params = item.fog ? item.fog->params : scene.view.fog_params;
    std::memcpy(in.fog_params, fog_params, sizeof(in.fog_params));
    /* The projector's matrix takes the place of the fog parameters in the PROREAL family. */
    in.fog_off = !state.fog || (item.flags & ZR_ITEM_NO_FOG_VALUE) || proreal;
    in.fog_constant = family == ZR_FAMILY_ENV || family == ZR_FAMILY_ADD_ENV;
    in.fog_value = fog_color[3];
    if (state.fog)
        for (int k = 0; k < 3; k++)
            state.fog_color[k] = clamp_byte(fog_color[k]);
    if (!state.scissor_enable && scene.view.scissor[2] > 0) {
        state.scissor_enable = 1;
        std::memcpy(state.scissor, scene.view.scissor, sizeof(state.scissor));
    }
    /* The silhouette and the drop shadow are drawn without a texture. For the drop shadow
     * this is assumed from its one flat color. */
    const bool untextured = silhouette || drop;
    if (untextured && !(item.flags & ZR_ITEM_STATE_TEXTURE))
        state.texture = ZrTextureRef{};

    const ZrHighlightParams *extra = item.highlight;
    const float highlight_scale = extra ? extra->scale : 1.0f;
    static const float kWholeWindow[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    std::memcpy(in.reflection_window, extra ? extra->reflection_window : kWholeWindow, sizeof(in.reflection_window));
    in.reflection_rotation = extra ? extra->reflection_rotation : nullptr;

    /* The images of the set are looked up only when a strip of the block samples them: the
     * texture of a textured pass, or the reflection. The drop shadow and the silhouette draw
     * without a texture (their GIF tags turn it off) and the projected texture pass samples
     * its own image, so the set they carry, whichever was current, is never read. */
    const bool samples_texture = !(item.flags & ZR_ITEM_STATE_TEXTURE) && !untextured && !proreal;
    const BoundSet *bound = item.texture_set && (samples_texture || variant == ZR_VARIANT_REFLECTION)
                                ? bound_set(model, item.texture_set)
                                : nullptr;
    uint32_t bad_joints = 0;

    /* The projected texture: the block's space to the projector's through the part. */
    float projector[16];
    if (proreal) {
        if (item.part_matrix)
            matrix_multiply(projector, item.part_matrix, item.projection->matrix);
        else
            std::memcpy(projector, item.projection->matrix, sizeof(projector));
        in.projector = projector;
        std::memcpy(in.projection_window, item.projection->uv_window, sizeof(in.projection_window));
        in.hard_step = item.projection->kind == ZR_PROJECTION_HARD_STEP;
    }

    for (uint32_t r = 0; r < block.info.run_count; r++) {
        const Run &run = model->runs[block.info.first_run + r];
        const Material &material = model->materials[run.material];
        uint32_t n = run.vertex_count;
        stats.runs++;
        stats.vertices_in += n;
        record->strips++;
        record->vertices += n;
        if (n < 3)
            continue;
        stats.triangles_in += n - 2;
        record->triangles_in += n - 2;

        /* The texture of the run. */
        in.u_scale = in.v_scale = 1.0f;
        in.u_offset = in.v_offset = 0.0f;
        if (samples_texture) {
            const Window &w = material.texture;
            ZrImage *image = nullptr;
            uint32_t index = kNone;
            if (w.mode != 0 && bound) {
                index = bound->images[run.material * 2ull];
                if (index != kNone)
                    image = zr_texture_set_image(item.texture_set, index);
            }
            if (image) {
                float map[4];
                window_state(w, image, state, map);
                in.u_scale = map[0];
                in.u_offset = map[1];
                in.v_scale = map[2];
                in.v_offset = map[3];
                if (r == 0) {
                    record->image = index;
                    record->textured = 1;
                }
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
        for (int k = 0; k < 3; k++)
            in.specular[k] = material.specular[k] * highlight_scale;
        /* The highlight is squared k + 1 times, with k the exponent of the material. */
        float exponent = material.specular_exponent;
        in.squarings = !(exponent > 0.0f) ? 1 : exponent > 15.0f ? 16 : static_cast<int>(exponent) + 1;

        uint32_t local = run.first_vertex - block.first_vertex;
        in.positions = reinterpret_cast<const float *>(model->section[kSecPositions]) + run.first_vertex * 4ull;
        in.tex_t = reinterpret_cast<const float *>(model->section[kSecTexT]) + run.first_vertex;
        in.normals = (arrays & ZR_ARRAY_NORMALS) ? reinterpret_cast<const float *>(model->section[kSecNormals]) +
                                                       (block.first[0] + local) * 3ull
                                                 : nullptr;
        in.float_colors =
            (arrays & ZR_ARRAY_FLOAT_COLORS)
                ? reinterpret_cast<const float *>(model->section[kSecFloatColors]) + (block.first[1] + local) * 4ull
                : nullptr;
        in.byte_colors = (arrays & ZR_ARRAY_BYTE_COLORS)
                             ? model->section[kSecByteColors] + (block.first[2] + local) * 4ull
                             : nullptr;
        in.normal_indices =
            (arrays & ZR_ARRAY_NORMAL_INDICES) ? model->section[kSecNormalIndices] + (block.first[3] + local) : nullptr;
        in.face_normals =
            (arrays & ZR_ARRAY_FACE_NORMALS)
                ? reinterpret_cast<const float *>(model->section[kSecFaceNormals]) + (block.first[4] + local) * 3ull
                : nullptr;

        /* The shape blend replaces the colors, or the positions with s and then the normals
         * with t, by the blended targets. */
        if (blend_colors || blend_shape) {
            const float *targets = reinterpret_cast<const float *>(model->section[kSecMorph]) +
                                   (block.first[7] + static_cast<uint64_t>(local) * block.morph_quadwords) * 4ull;
            stats.vertices_blended += n;
            if (blend_colors) {
                scene.colors.resize(n * 4ull);
                stage_shape_blend(targets, n, shape_weight, scene.colors.data());
                in.float_colors = scene.colors.data();
            } else {
                scene.blend.resize(n * 8ull);
                stage_shape_blend(targets, n * 2, shape_weight, scene.blend.data());
                in.positions = scene.blend.data();
                const float *blended = scene.blend.data() + n * 4ull;
                scene.tex_t.resize(n);
                for (uint32_t i = 0; i < n; i++)
                    scene.tex_t[i] = blended[i * 4ull + 3];
                in.tex_t = scene.tex_t.data();
                if (in.normals) {
                    scene.normals.resize(n * 3ull);
                    for (uint32_t i = 0; i < n; i++)
                        std::memcpy(&scene.normals[i * 3ull], blended + i * 4ull, 3 * sizeof(float));
                    in.normals = scene.normals.data();
                }
            }
        }
        if (skinned) {
            const uint8_t *indices = model->section[kSecJointIndices] + (block.first[5] + local) * 4ull;
            const float *weights =
                reinterpret_cast<const float *>(model->section[kSecJointWeights]) + (block.first[6] + local) * 4ull;
            scene.positions.resize(n * 4ull);
            /* Blended normals already live in scene.normals, which then has this size. The
             * sum can be written in place: each vertex is read before it is written. */
            scene.normals.resize(n * 3ull);
            bad_joints +=
                stage_skin(in.positions, in.normals, indices, weights, n, block.info.joint_mode, item.bone_matrices,
                           static_cast<uint32_t>(item.bone_count), scene.positions.data(), scene.normals.data());
            if (mirror)
                for (uint32_t i = 0; i < n; i++)
                    scene.positions[i * 4ull + 1] = 0.0f - scene.positions[i * 4ull + 1];
            in.positions = scene.positions.data();
            if (in.normals)
                in.normals = scene.normals.data();
            stats.vertices_skinned += n;
        }
        if (in.normalize && in.normals) {
            if (in.normals != scene.normals.data()) {
                scene.normals.assign(in.normals, in.normals + n * 3ull);
                in.normals = scene.normals.data();
            }
            stage_normalize(scene.normals.data(), n);
        }

        /* The reflection strip of the run, when its window has an image. */
        ZrState reflection_state = {};
        bool reflect = false;
        if (variant == ZR_VARIANT_REFLECTION && bound && material.reflection.mode != 0) {
            uint32_t index = bound->images[run.material * 2ull + 1];
            ZrImage *image = index != kNone ? zr_texture_set_image(item.texture_set, index) : nullptr;
            if (image) {
                if (extra && extra->reflection_state) {
                    reflection_state = *extra->reflection_state;
                } else {
                    reflection_state = state;
                    reflection_state.blend = ZR_BLEND_NORMAL;
                    reflection_state.depth_write = 0;
                }
                float map[4];
                window_state(material.reflection, image, reflection_state, map);
                in.reflection_u_scale = map[0];
                in.reflection_u_offset = map[1];
                in.reflection_v_scale = map[2];
                in.reflection_v_offset = map[3];
                float alpha = extra ? extra->reflection_alpha : material.specular[3];
                uint32_t lane = color_byte(alpha * 128.0f, 255.0f);
                in.reflection_color = lane | lane << 8 | lane << 16 | lane << 24;
                reflect = true;
            } else {
                stats.untextured_runs++;
            }
        }
        const bool two_strips = variant == ZR_VARIANT_SPECULAR_TWO_STRIPS;

        scene.strip.resize(n);
        scene.clip.resize(n);
        if (two_strips)
            scene.highlight.resize(n);
        if (two_strips || reflect)
            scene.second.resize(n);
        stage_positions(in, n, scene.strip.data(), scene.clip.data());
        stage_colors(in, n, scene.clip.data(), scene.strip.data(), two_strips ? scene.highlight.data() : nullptr,
                     reflect ? scene.second.data() : nullptr);
        const uint8_t *skip = nullptr;
        if (sides != ZR_SIDES_BOTH) {
            scene.skip.resize(n);
            stage_face_test(in, n, scene.skip.data());
            skip = scene.skip.data();
        }
        scene.triangles.clear();
        uint32_t rejected = 0, culled = 0;
        stage_assemble(scene.clip.data(), skip, n, scene.triangles, rejected, culled);
        stats.triangles_rejected += rejected;
        stats.triangles_culled += culled;
        stats.triangles_out += n - 2 - rejected - culled;
        record->triangles_out += n - 2 - rejected - culled;
        if (scene.triangles.empty())
            continue;
        record->drawn = 1;
        zr_2d_set_state(f, &state);
        zr_2d_indexed(f, scene.strip.data(), static_cast<int>(n), scene.triangles.data(),
                      static_cast<int>(scene.triangles.size()));
        stats.draws++;

        /* The second strip goes over the first: the same vertices with the color of the
         * highlight, or with the reflection's coordinates and color. */
        if (two_strips || reflect) {
            ZrState second_state;
            if (reflect) {
                second_state = reflection_state;
            } else {
                for (uint32_t i = 0; i < n; i++) {
                    scene.second[i] = scene.strip[i];
                    scene.second[i].rgba = scene.highlight[i];
                }
                if (extra && extra->highlight_state) {
                    second_state = *extra->highlight_state;
                } else {
                    second_state = state;
                    second_state.blend = ZR_BLEND_FIXED_ADD;
                    second_state.fixed_alpha = 0x80;
                    second_state.depth_write = 0;
                }
                second_state.texture = ZrTextureRef{};
            }
            /* The clip and face tests are the same, so are the triangles. */
            zr_2d_set_state(f, &second_state);
            zr_2d_indexed(f, scene.second.data(), static_cast<int>(n), scene.triangles.data(),
                          static_cast<int>(scene.triangles.size()));
            stats.draws++;
            if (reflect)
                stats.reflection_strips++;
            else
                stats.highlight_strips++;
        }
    }
    if (bad_joints && first_report(kReportBadJoint, family))
        zlog_write(log_channel(), ZLOG_WARN,
                   "'%s' of '%s' has %u joint references beyond the %d bone matrices of its item: they were left "
                   "out of the sums",
                   block.info.name, model->info.name, bad_joints, item.bone_count);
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

int zr_model_block_skin(const ZrModel *model, uint32_t block, const uint8_t **indices_out, const float **weights_out) {
    if (block >= model->blocks.size())
        return Z_ERROR_RANGE;
    const Block &b = model->blocks[block];
    if (!(b.info.arrays & ZR_ARRAY_SKIN))
        return Z_ERROR_NOT_FOUND;
    if (indices_out)
        *indices_out = model->section[kSecJointIndices] + b.first[5] * 4ull;
    if (weights_out)
        *weights_out = reinterpret_cast<const float *>(model->section[kSecJointWeights]) + b.first[6] * 4ull;
    return Z_OK;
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

/* ---- Inspector ---- */

int zr_scene_last_items(ZrSceneItemRecord *out, int capacity) {
    std::lock_guard<std::mutex> lock(last_frame.mutex);
    int count = static_cast<int>(last_frame.records.size());
    for (int i = 0; out && i < count && i < capacity; i++)
        out[i] = last_frame.records[static_cast<size_t>(i)];
    return count;
}

void zr_scene_last_stats(ZrSceneStats *out) {
    std::lock_guard<std::mutex> lock(last_frame.mutex);
    *out = last_frame.stats;
}

void zr_scene_inspector_panel(void *) {
    static std::vector<ZrSceneItemRecord> records;
    ZrSceneStats stats;
    {
        std::lock_guard<std::mutex> lock(last_frame.mutex);
        records = last_frame.records;
        stats = last_frame.stats;
    }
    static const char *const kVariants[] = {"vertex color", "light", "specular", "specular, 2 strips", "reflection"};
    static const char *const kSides[] = {"both", "front", "back"};
    static const char *const kBlends[ZR_BLEND_COUNT] = {
        "none",         "normal",           "add",        "subtract", "fixed", "fixed add", "fixed subtract", "darken",
        "darken fixed", "darken fixed add", "difference", "keep",     "zero",  "dest alpha"};
    ImGui::Text("%u views, %u items (%u skipped), %u strips, %u vertices (%u skinned, %u blended)", stats.views,
                stats.items, stats.items_skipped, stats.runs, stats.vertices_in, stats.vertices_skinned,
                stats.vertices_blended);
    ImGui::Text("triangles: %u in, %u drawn, %u outside the clip volume, %u by the face test", stats.triangles_in,
                stats.triangles_out, stats.triangles_rejected, stats.triangles_culled);
    ImGui::Text("%u draws, %u highlight strips, %u reflection strips, %u strips without their image, stage %.3f ms",
                stats.draws, stats.highlight_strips, stats.reflection_strips, stats.untextured_runs,
                static_cast<double>(stats.cpu_microseconds) / 1000.0);
    ZrGpuStats gpu;
    zr_gpu_last_stats(&gpu);
    ImGui::Text("device: %u draws of %u given, %u passes, %u pipeline, %u bind group and %u scissor changes, "
                "%u parameter blocks",
                gpu.draws, gpu.draws_recorded, gpu.passes, gpu.pipeline_sets, gpu.bind_group_sets, gpu.scissor_sets,
                gpu.uniform_blocks);
    ImGui::Text("uploaded: %.1f KiB of vertices, %.1f KiB of indices, %.1f KiB of parameters; %u textures of "
                "%.1f MiB, buffers of %.1f MiB",
                static_cast<double>(gpu.vertex_bytes) / 1024.0, static_cast<double>(gpu.index_bytes) / 1024.0,
                static_cast<double>(gpu.uniform_bytes) / 1024.0, gpu.textures,
                static_cast<double>(gpu.texture_bytes) / (1024.0 * 1024.0),
                static_cast<double>(gpu.buffer_bytes) / (1024.0 * 1024.0));
    ImGui::Text("upload rate at start: %u MiB/s%s", gpu.upload_rate_mib_s,
                gpu.upload_rate_mib_s < ZR_GPU_SLOW_UPLOAD_MIB_S ? " (slow: upload memory in mapped video memory)" : "");
    if (!ImGui::BeginTable("items", 11,
                           ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                               ImGuiTableFlags_SizingFixedFit))
        return;
    static const char *const kColumns[11] = {"#",      "pass",  "model",    "block",   "family", "variant",
                                             "joints", "sides", "vertices", "texture", "blend"};
    ImGui::TableSetupScrollFreeze(0, 1);
    for (const char *column : kColumns)
        ImGui::TableSetupColumn(column);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(records.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
            const ZrSceneItemRecord &r = records[static_cast<size_t>(i)];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%d", i);
            ImGui::TableNextColumn();
            ImGui::Text("%u", r.pass);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.model_name);
            ImGui::TableNextColumn();
            ImGui::Text("%u %s", r.block, r.block_name);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.drawn ? family_name(r.family) : "(nothing drawn)");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.variant < 5 ? kVariants[r.variant] : "?");
            ImGui::TableNextColumn();
            ImGui::Text("%u", r.joint_mode);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.sides < 3 ? kSides[r.sides] : "?");
            ImGui::TableNextColumn();
            ImGui::Text("%u in %u, %u of %u tris", r.vertices, r.strips, r.triangles_out, r.triangles_in);
            ImGui::TableNextColumn();
            if (r.image != ZR_IMAGE_NONE)
                ImGui::Text("image %u", r.image);
            else
                ImGui::TextUnformatted("-");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.blend < ZR_BLEND_COUNT ? kBlends[r.blend] : "?");
        }
    }
    ImGui::EndTable();
}
