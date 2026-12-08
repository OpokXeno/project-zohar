/* The model twin: a model with its vertex streams decoded into plain arrays and its materials
 * written out as a table, in the layout the scene renderer reads (zohar/zr_scene.h). Shared by
 * the games' converters: each builds a twin from its own model format and writes it here.
 *
 * Twin layout. All values little-endian, every section starts on a multiple of 4 bytes,
 * offsets count from the start of the twin. Version 2 is Episode I's. Version 3 has a longer
 * material record (0x140 bytes), whose added fields ModelTwinMaterial lists, and is otherwise
 * the same. Version 4 has a material record of 0x150 bytes, with the scroll of the texture
 * coordinates. Version 5 has a material record of 0x160 bytes, with the distance fade and the
 * track of the opacity. Version 6 has the same record with the upper words of the two TEX1 values,
 * which hold the level of detail of a mipmapped texture. Version 7 has a header of 0x110 bytes with a
 * seventeenth section, the emboss vectors.
 *
 *  header, 0x108 bytes (0x110 from version 7)
 *     +0x00 u32     magic "ZMD1"
 *     +0x04 u32     version
 *     +0x08 u8[16]  content key
 *     +0x18 u32     size of the twin in bytes
 *     +0x1C u32     block count      +0x20 u32 run count        +0x24 u32 material count
 *     +0x28 u32     vertex count     +0x2C u32 part count       +0x30 u32 joint count
 *     +0x34 u32     flags
 *     +0x38 f32[4]  bounding box maximum, +0x48 f32[4] minimum, +0x58 f32[4] sphere
 *     +0x68 char[32] model name
 *     +0x88 16 sections, each u32 offset and u32 element count: blocks, runs, materials,
 *           matrices, positions, second coordinates, normals, float colors, byte colors,
 *           normal indices, face normals, joint indices, joint weights, morph targets,
 *           bindings, binding images (see games/x1/convert/x1_model_twin.h for each), and from
 *           version 7 the emboss vectors: three vectors of three floats per vertex of the twin, the
 *           vectors that the embossed routines of Episode II's vertex programs turn the light
 *           direction with, or none (an element count of 0) */
#ifndef ZOHAR_ZGC_MODEL_TWIN_H
#define ZOHAR_ZGC_MODEL_TWIN_H

#include "engine/zgc_texture_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

const uint32_t kModelTwinMagic = 0x31444D5Au; /* "ZMD1" */
const uint32_t kModelTwinVersion = 2;      /* Episode I */
const uint32_t kModelTwinVersionExtended = 3; /* with the longer material record */
const uint32_t kModelTwinVersionScroll = 4;   /* with the scroll in the material record */
const uint32_t kModelTwinVersionFade = 5;     /* with the distance fade and the opacity track */
const uint32_t kModelTwinVersionLevels = 6;   /* with the whole TEX1 values */
const uint32_t kModelTwinVersionEmboss = 7;   /* with the section of the emboss vectors */
const size_t kModelTwinHeaderSize = 0x108;
const size_t kModelTwinHeaderSizeEmboss = 0x110;
const size_t kModelTwinBlockSize = 0x148;
const size_t kModelTwinRunSize = 12;
const size_t kModelTwinMaterialSize = 0x100;
const size_t kModelTwinMaterialSizeExtended = 0x140;
const size_t kModelTwinMaterialSizeScroll = 0x150;
const size_t kModelTwinMaterialSizeFade = 0x160;
const uint32_t kModelTwinSections = 17; /* 16 before version 7 */
const size_t kModelTwinBindingSize = 24;
const uint32_t kModelTwinNone = 0xFFFFFFFFu;
const uint32_t kModelTwinImageUnresolved = 0xFFFFFFFFu;
const uint32_t kModelTwinFlagEmbeddedTextures = 1;
/* The first block of the texture area, which absolute texture bases count from. */
const uint32_t kTextureAreaBlock = 0x3800;

/* The vertex layouts of a block (the low byte of its layout word): Episode I's map layout, with
 * byte colors and normal indices, and the float layout. And the room of a block's matrix list. */
const uint32_t kModelTwinLayoutMap = 1, kModelTwinLayoutFloat = 2;
const uint32_t kModelTwinMaxMatrixIndices = 32;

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
    kPairingCardPicture = 6,  /* a model of the card game drawn with the picture set of the card */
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
    /* Version 3 only, zero in a twin of version 2. */
    uint32_t kind = 0;            /* +0x100 the material kind that selects the vertex program's routine */
    uint32_t blend = 0;           /* +0x104 the blend register of the material */
    uint32_t blend_second = 0;    /* +0x108 the blend register of its second layer */
    float blend_second_fix = 0;   /* +0x10C */
    float window[4] = {};         /* +0x110 u offset, u scale, v offset, v scale of the texture */
    uint32_t frame_first = 0;     /* +0x120 a texture animation: the first of frame_count materials */
    uint32_t frame_count = 0;     /* +0x124 that follow each other and state one frame's window each */
    float value1 = 0;             /* +0x128 */
    uint32_t word1 = 0, word2 = 0; /* +0x12C the two words beside the kind */
    float u_scale = 0, v_scale = 0; /* +0x134 the factors of the first layer's scroll */
    /* Version 4 only. +0x13C the places of the four scroll values in the model's table of track
     * values (32 floats): the first layer's u and v, the second layer's u and v, each the
     * table's quadword times 4 plus the lane, 0xFF for none. */
    uint8_t scroll_slots[4] = {};
    float second_u_scale = 0, second_v_scale = 0; /* +0x140 the factors of the second layer's scroll */
    /* +0x148 version 6, zero before: the upper words of the TEX1 values of texture and reflection,
     * whose bits 0 to 11 are K, the level of detail at Q = 1 in signed fixed point with 4 fraction
     * bits (the lower words are ModelTwinTexture.filter). */
    uint32_t filter_upper[2] = {};
    /* Version 5 only. +0x150 the distance fade: the alpha of a vertex past fade_start from the camera
     * fades over fade_range (0 for none). */
    float fade_start = 0, fade_range = 0;
    /* +0x158 the place of the opacity's track value in the model's table of track values (as the
     * scroll's), 0xFF for none: the opacity is 1 less that value. */
    uint8_t opacity_slot = 0xFF;
    uint8_t padding[3] = {};
    /* +0x15C the vertex-format word of an Episode III material (engine/zgc_pxy.h, kPxyVertex
     * bits), 0 for the other games. */
    uint32_t vertex_format = 0;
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
    std::vector<float> emboss_vectors;  /* 9 per vertex of the twin, or none (version 7) */
    std::vector<ModelTwinBinding> bindings;
    uint32_t vertex_count() const { return static_cast<uint32_t>(tex_t.size()); }
};

/* The array bit of each entry of ModelTwinBlock::first. */
extern const uint32_t kModelTwinFirstBit[8];

/* The bytes of a material record of the given version: equal materials have equal bytes. */
std::string model_twin_material_key(const ModelTwinMaterial &material, uint32_t version);

/* Fills a texture window from the console's register values. rebase is the block the bases
 * count from. False with error when a base lies below it. */
bool model_twin_texture(ModelTwinTexture &texture, uint64_t tex0, uint64_t tex1, uint64_t clamp, uint32_t rebase,
                        std::string &error);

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

} // namespace zgc

#endif
