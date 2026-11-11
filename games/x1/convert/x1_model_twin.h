/* The model twin of Episode I: a model file (x1_lex.h) with its vertex streams decoded into
 * plain arrays and its materials written out as a table.
 *
 * The running game keeps the original model file in memory, because its code reads and
 * changes the header fields, but nothing at run time reads the vertex streams. The renderer
 * draws from the twin instead. Block i of the twin is block i of the original file, and each
 * twin block repeats the header fields that select how the block is drawn, so the two can be
 * matched and checked by index.
 *
 * A block of the original is a list of triangle strips. Between two strips the original can
 * switch the texture window and the material colors. The twin calls each strip a run and
 * gives every run a material index, so a block with material changes is a block whose runs
 * name different materials. Materials are stored once per model: equal ones are merged.
 *
 * A material does not name pixels. It names a window of the texture set that is bound when
 * the model is drawn: base, buffer width, pixel format, palette base, size and the clamp
 * window, all as the original states them, with the bases counted in blocks of 64 words
 * from the start of the texture area. build_model_twin leaves the image index of a window at
 * kModelTwinImageUnresolved. model_twin_bind then resolves the windows against the image
 * list of a texture set twin (x1_texture_twin.h): the image index of a window is the place
 * of the image with the same base, buffer width, pixel format, palette base and rectangle.
 *
 * Texture set bindings. The game draws a model with the texture set that was loaded with
 * it, and the same model bytes can be stored under several paths with different sets. The
 * twin therefore lists every set the converter resolved it against, each with its content
 * key, the pairing rule that found it and one pair of image indices (main window, reflection
 * window) per material. The image fields inside the materials repeat the indices of
 * binding 0. At run time the content key of the bound set selects the binding. A set that
 * is in no binding was not foreseen by the converter: the images must then be found by
 * window values in that set's twin.
 *
 * A window that the uploads of the paired set do not cover has no image. It keeps
 * kModelTwinImageUnresolved, its status says kModelTextureNotInSet, and the material is
 * drawn untextured. The retail data has three: the 4-bit block of carddata\name, whose
 * texels and palette are not in name.xtx, the block gun01_r of enemy\utma\utma_001, a
 * 32-bit window outside the set's uploads, and the block soko03 of map\MC_UMN02, whose clamp
 * region has its lower bound above its upper bound and so holds no texel.
 *
 * A block that has the textured flag and all its texture registers at zero states a 32-bit
 * texture of 1 x 1 at the base of the set with a buffer width of zero. It resolves to an
 * image of that one texel like any other window.
 *
 * Content key. XXH3-128 (canonical form) over these bytes of the original file, in order:
 *   the header from +0x40 to the end of the block offset table (+0xB0 + 4 * block count),
 *   then for each block in table order:
 *     the flags (+0x20) with the hidden bit 0x8 cleared, as 4 little-endian bytes
 *     +0x2C..+0x70   part id and matrix indices
 *     +0xB0..+0xC4   GIF tag and material flags
 *     +0x120..+0x150 texture parameters
 *     +0x16C..+0x170 shape bytes
 *     the vertex stream (data size bytes at the data offset)
 * These are the parts that the game never changes in place.
 *
 * Twin layout, version 2. Version 1 had 14 sections, a header of 0xF8 bytes and no status
 * in the texture windows. All values little-endian, every section starts on a multiple of 4
 * bytes, offsets count from the start of the twin.
 *
 *   header, 0x108 bytes
 *     +0x00 u32     magic "ZMD1"
 *     +0x04 u32     version
 *     +0x08 u8[16]  content key
 *     +0x18 u32     size of the twin in bytes
 *     +0x1C u32     block count
 *     +0x20 u32     run count
 *     +0x24 u32     material count
 *     +0x28 u32     vertex count (the sum of all runs)
 *     +0x2C u32     part count
 *     +0x30 u32     joint count
 *     +0x34 u32     flags: 1 the original carries an embedded texture set, which is then the
 *                   set its materials refer to
 *     +0x38 f32[4]  bounding box maximum, +0x48 f32[4] minimum, +0x58 f32[4] sphere
 *     +0x68 char[32] model name with its leading separator
 *     +0x88 16 sections, each u32 offset and u32 element count, in the order below
 *
 *   sections
 *     0  blocks          0x148 bytes each, see ModelTwinBlock for the fields in order
 *     1  runs            u32 material index, u32 first vertex, u32 vertex count
 *     2  materials       0x100 bytes each, see ModelTwinMaterial
 *     3  matrices        f32[16] each: the arrays A and B (part count each), then C and D
 *                        (joint count each), as the file has them. Rows first, translation in
 *                        the last row
 *     4  positions       f32[4] per vertex: x, y, z and the texture coordinate s
 *     5  second coordinates   f32 per vertex: the texture coordinate t
 *     6  normals         f32[3] per vertex of the blocks that have them
 *     7  float colors    f32[4] per vertex, 128.0 is full intensity
 *     8  byte colors     u8[4] per vertex, 128 is full intensity
 *     9  normal indices  u8 per vertex: an index into the table of 114 unit vectors, 255 for
 *                        none
 *     10 face normals    f32[3] per vertex: element i of a run belongs to the triangle that
 *                        vertex i closes
 *     11 joint indices   u8[4] per vertex: indices into the block's matrix index list, 0xFF
 *                        for an unused entry
 *     12 joint weights   f32[4] per vertex
 *     13 morph targets   f32[4] each: per run, vertex count * morph quadwords, in the
 *                        original's order
 *     14 bindings        24 bytes each: u8[16] content key of a texture set, u32 pairing
 *                        rule (ModelTwinPairing), u32 first element of the binding in
 *                        section 15
 *     15 binding images  u32[2] each: per binding one element per material, the image index
 *                        of the main window and of the reflection window, or
 *                        kModelTwinImageUnresolved
 *
 * Sections 4 and 5 hold every vertex of the model, run after run. Each of the sections 6 to
 * 13 holds only the vertices of the blocks that have that array. A block states where its
 * vertices start in each of them. Inside a block the vertices follow each other in the same
 * order in every array.
 *
 * All values are the original's, moved without conversion, with two exceptions: joint
 * references, which the original writes as addresses in the vertex program's memory, are
 * indices into the block's matrix index list (entry 0 is the block's part), and the bases of
 * texture windows that a stream states as absolute addresses are counted from the texture
 * area like the others. */
#ifndef ZOHAR_X1_MODEL_TWIN_H
#define ZOHAR_X1_MODEL_TWIN_H

#include "x1_lex.h"
#include "x1_texture_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

const uint32_t kModelTwinMagic = 0x31444D5Au; /* "ZMD1" */
const uint32_t kModelTwinVersion = 2;
const size_t kModelTwinHeaderSize = 0x108;
const size_t kModelTwinBlockSize = 0x148;
const size_t kModelTwinRunSize = 12;
const size_t kModelTwinMaterialSize = 0x100;
const uint32_t kModelTwinSections = 16;
const size_t kModelTwinBindingSize = 24;
const uint32_t kModelTwinNone = 0xFFFFFFFFu;
const uint32_t kModelTwinImageUnresolved = 0xFFFFFFFFu;
const uint32_t kModelTwinFlagEmbeddedTextures = 1;
/* The first block of the texture area, which absolute texture bases count from. */
const uint32_t kTextureAreaBlock = 0x3800;

/* Vertex layout word of a block: the layout in the low byte and flags. */
const uint32_t kModelTwinLayoutMask = 0xFF, kModelTwinLayoutSkin = 0x100, kModelTwinLayoutMorph = 0x200,
               kModelTwinLayoutMorphEnabled = 0x400;
/* Arrays of a block. */
const uint32_t kModelTwinNormals = 0x1, kModelTwinFloatColors = 0x2, kModelTwinByteColors = 0x4,
               kModelTwinByteColorsSigned = 0x8, /* the original widens the bytes with their sign */
    kModelTwinNormalIndices = 0x10, kModelTwinFaceNormals = 0x20, kModelTwinSkin = 0x40, kModelTwinMorph = 0x80,
               kModelTwinEarlyUpload = 0x100; /* from an early file's merged upload */

/* The vertex program families of the model library, by its own numbers. */
enum ModelTwinFamily : uint32_t { kFamilyEnv = 1, kFamilyPlain = 2, kFamilyAddEnv = 4, kFamilyAdd = 5 };
/* The lighting variant of a block's program. */
enum ModelTwinVariant : uint32_t {
    kVariantVertexColor = 0, /* map layout: the color is the vertex color */
    kVariantLight = 1,
    kVariantSpecular = 2,          /* highlight in the same strip */
    kVariantSpecularTwoStrips = 3, /* highlight drawn as a second strip */
    kVariantReflection = 4,
};
/* Which sides of a block are drawn, from the block flags. */
enum ModelTwinSides : uint32_t { kSidesDefault = 0, kSidesFront = 1, kSidesBack = 2, kSidesBackThenFront = 3 };

/* How a model was paired with a texture set. */
enum ModelTwinPairing : uint32_t {
    kPairingNone = 0,
    kPairingSameName = 1, /* the set file with the model's name */
    kPairingBody = 2,     /* a face model: the set of its body */
    kPairingEmbedded = 3, /* the set inside the model file */
    kPairingPrefix = 4,   /* the set whose name is the longest prefix of the model's name */
    kPairingEffectRecord = 5, /* a model chunk of an effect file: a set chunk that an image
                               * animation record or a missile block of a script pairs it with */
};
/* What became of a texture window when the twin was bound to its texture set. */
enum ModelTextureStatus : uint32_t {
    kModelTextureUnbound = 0,  /* no set was known for the model: find the image by its window */
    kModelTextureResolved = 1, /* image is an index into the images of binding 0 */
    kModelTextureNotInSet = 2, /* the paired set does not cover the window: draw untextured */
};

/* A texture window as the original states it. 26 values of 4 bytes. */
struct ModelTwinTexture {
    uint32_t mode = 0; /* 0 none, 1 image N of the bound set, 2 explicit image */
    uint32_t image = kModelTwinImageUnresolved;
    uint32_t base_block = 0;                 /* from the start of the texture area */
    uint32_t buffer_width = 0;               /* in units of 64 pixels */
    uint32_t pixel_format = 0;               /* the console's code: 0 32-bit, 0x13 8-bit, 0x14 4-bit indices */
    uint32_t palette_block = kModelTwinNone; /* from the start of the texture area */
    uint32_t log2_width = 0, log2_height = 0;
    uint32_t wrap_s = 0, wrap_t = 0;                     /* 0 repeat, 1 clamp, 2 clamp to a region, 3 repeat a region */
    uint32_t min_u = 0, max_u = 0, min_v = 0, max_v = 0; /* the clamp register's fields */
    /* The texels the wrap modes can reach: the region for the modes 2 and 3, else the whole. */
    uint32_t x = 0, y = 0, width = 0, height = 0;
    uint32_t filter = 0;                                                                    /* the TEX1 value */
    uint32_t alpha_from_texture = 0, function = 0;                                          /* TCC and TFX */
    uint32_t palette_format = 0, palette_storage = 0, palette_offset = 0, palette_load = 0; /* CPSM CSM CSA CLD */
    uint32_t status = kModelTextureUnbound;                                                 /* ModelTextureStatus */
};

/* 0x100 bytes: the fields in this order. */
struct ModelTwinMaterial {
    ModelTwinTexture texture;    /* +0x00 */
    ModelTwinTexture reflection; /* +0x68, the second register set, used with flag 0x1000 */
    uint32_t flags = 0;          /* +0xD0 the block's material flags */
    uint32_t source = 0;         /* +0xD4 0 block header, 1 long and 2 short material batch */
    float color[4] = {};         /* +0xD8 lane 3 is replaced by the alpha at run time */
    float specular[4] = {};      /* +0xE8 second color, lane 3 is the reflection alpha */
    float specular_exponent = 0; /* +0xF8 the highlight is raised to 2^(this + 1) */
    float alpha_scale = 0;       /* +0xFC */
};

struct ModelTwinRun {
    uint32_t material = 0, first_vertex = 0, vertex_count = 0;
};

/* 0x148 bytes: the fields in this order. */
struct ModelTwinBlock {
    char name[32] = {};                          /* +0x00 */
    char material_name[32] = {};                 /* +0x20 */
    uint32_t first_run = 0, run_count = 0;       /* +0x40 */
    uint32_t vertex_layout = 0;                  /* +0x48 kLexLayout and kModelTwinLayout flags */
    uint32_t joint_mode = 0;                     /* +0x4C 0 none, 1, 2 or 4 joints per vertex */
    uint32_t first_vertex = 0, vertex_count = 0; /* +0x50 in the sections 4 and 5 */
    uint32_t arrays = 0;                         /* +0x58 kModelTwin array bits */
    /* +0x5C where the block's data starts in the sections 6 to 13 (normals, float colors,
     * byte colors, normal indices, face normals, joint indices, joint weights, morph targets),
     * counted in elements of the section, or kModelTwinNone. */
    uint32_t first[8] = {kModelTwinNone, kModelTwinNone, kModelTwinNone, kModelTwinNone,
                         kModelTwinNone, kModelTwinNone, kModelTwinNone, kModelTwinNone};
    uint32_t morph_quadwords = 0; /* +0x7C per vertex: 0, 2 or 4 */
    /* The program selectors the model library derives from the header. */
    uint32_t family = 0;             /* +0x80 kFamilyEnv or kFamilyPlain */
    uint32_t point_light_family = 0; /* +0x84 the family under point lights */
    uint32_t variant = 0;            /* +0x88 ModelTwinVariant */
    uint32_t slot = 0;               /* +0x8C the slot in the family's program table */
    uint32_t sides = 0;              /* +0x90 ModelTwinSides */
    /* Header fields of the original block. */
    uint32_t flags = 0;                                     /* +0x94 without the hidden bit */
    int32_t part_id = 0;                                    /* +0x98 */
    uint32_t material_flags = 0;                            /* +0x9C */
    uint32_t matrix_index_count = 0;                        /* +0xA0 */
    uint16_t matrix_indices[32] = {};                       /* +0xA4 1-based indices into the matrix section */
    uint64_t gif_tag[2] = {};                               /* +0xE4 */
    float box_max[4] = {}, box_min[4] = {}, sphere[4] = {}; /* +0xF4 */
    float uv_scroll[4] = {};                                /* +0x124 as the file has it: the game changes it */
    float multiply_color[4] = {};                           /* +0x134 the same */
    uint8_t shape_bytes[4] = {};                            /* +0x144 */
};

/* One texture set the twin was resolved against. */
struct ModelTwinBinding {
    uint8_t set_key[16] = {};
    uint32_t pairing = kPairingNone;
    std::vector<uint32_t> images; /* 2 per material: main and reflection window */
};

struct ModelTwin {
    uint32_t version = kModelTwinVersion;
    uint8_t content_key[16] = {};
    uint32_t part_count = 0, joint_count = 0, flags = 0;
    float box_max[4] = {}, box_min[4] = {}, sphere[4] = {};
    char name[32] = {};
    std::vector<ModelTwinBlock> blocks;
    std::vector<ModelTwinRun> runs;
    std::vector<ModelTwinMaterial> materials;
    std::vector<float> matrices;      /* 16 per matrix */
    std::vector<float> positions;     /* 4 per vertex */
    std::vector<float> tex_t;         /* 1 per vertex */
    std::vector<float> normals;       /* 3 per vertex */
    std::vector<float> colors_float;  /* 4 per vertex */
    std::vector<uint8_t> colors_byte; /* 4 per vertex */
    std::vector<uint8_t> normal_indices;
    std::vector<float> face_normals;    /* 3 per vertex */
    std::vector<uint8_t> joint_indices; /* 4 per vertex */
    std::vector<float> joint_weights;   /* 4 per vertex */
    std::vector<float> morph;           /* 4 per quadword */
    std::vector<ModelTwinBinding> bindings;
    uint32_t vertex_count() const { return static_cast<uint32_t>(tex_t.size()); }
};

/* The content key of a parsed model file. data must be the bytes the file was parsed from. */
void model_content_key(const LexFile &file, const uint8_t *data, uint8_t key[16]);

/* Fills in the selectors of a block from its header fields, as the model library does. */
void model_twin_selectors(uint32_t flags, uint32_t material_flags, ModelTwinBlock &block);

/* Builds the twin of a parsed model file. Fails when a block mixes strips with and without an
 * array, or states a texture base below the texture area. */
bool build_model_twin(const LexFile &file, const uint8_t *data, ModelTwin &twin, std::string &error);

/* The window of a material's texture as a texture set twin identifies it. False when the
 * material has no texture there. */
bool model_texture_window(const ModelTwinTexture &texture, TextureWindow &window);
/* Appends the windows of all materials, main and reflection. */
void model_twin_windows(const ModelTwin &twin, std::vector<TextureWindow> &windows);

/* Resolves the windows of all materials against the images of a texture set twin, given as
 * the list of their windows in image order, and adds the result as a binding. The first
 * binding also writes the image indices and the status into the materials. Returns the
 * number of windows without an image. When missing is given, the indices of the materials
 * that have one are appended to it. */
uint32_t model_twin_bind(ModelTwin &twin, const uint8_t set_key[16], uint32_t pairing, const TextureWindow *images,
                         size_t image_count, std::vector<uint32_t> *missing = nullptr);

/* Writes a twin. Fails when the twin is not consistent (see parse_model_twin). */
bool write_model_twin(const ModelTwin &twin, std::vector<uint8_t> &bytes, std::string &error);

/* Reads a twin and checks it: sizes, section bounds, the vertex ranges of blocks and runs and
 * the material indices. */
bool parse_model_twin(const uint8_t *bytes, size_t size, ModelTwin &twin, std::string &error);

} // namespace x1

#endif
