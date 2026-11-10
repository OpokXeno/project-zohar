/* The model file of Episode I ("LEX"): a header, a table of matrices and a list of blocks.
 * A block is a 0x190-byte header followed by a prebuilt command stream for the console's
 * vertex interface, which fills the input buffer of a vertex program batch by batch.
 *
 * The parser reads every field of the header and of the block headers, then executes the
 * unpack commands of each stream on a model of the input buffer and reads each finished
 * batch back as plain arrays. A batch is either one triangle strip (a vertex batch) or a
 * change of texture and material in the middle of the block (a material batch).
 *
 * The input buffer of a vertex batch with n vertices, in quadwords:
 *
 *   0             header: n | 0x8000, n / 4 + 1, 0, morph flag
 *   1 .. n        position x, y, z and texture coordinate s
 *   n+1 .. 2n     float layout: normal x, y, z and texture coordinate t
 *                 map layout:   t in lane w, optionally a normal table index in x, y, z
 *   2n+1 .. 3n    color: floats in the float layout, integers in the map layout
 *   3n+1 .. 4n    face normals (optional)
 *   4n+1 .. 6n    joint references and weights (skinned blocks)
 *   6n+1 ..       morph targets, two or four quadwords per vertex
 *
 * The layout is chosen by the block's material flags (0x80 float, 0x10 map), because that is
 * what chooses the vertex program that reads the buffer.
 *
 * The parser fails on a file that is damaged or that uses a stream command it does not
 * know. Everything it can read but cannot explain is recorded as a note, so that a caller
 * can report it. A file without notes is fully accounted for, byte by byte. */
#ifndef ZOHAR_X1_LEX_H
#define ZOHAR_X1_LEX_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace x1 {

const size_t kLexHeaderSize = 0xB0;
const size_t kLexBlockHeaderSize = 0x190;
const size_t kLexMatrixSize = 64;
const uint32_t kLexMaxMatrixIndices = 32;
const uint32_t kLexMaxStripVertices = 60; /* six arrays of n and the header must fit in 0x16E */

/* Block flags (+0x20 of a block). */
const uint32_t kLexBlockSkinned = 0x1, kLexBlockOneJoint = 0x2, kLexBlockTwoJoints = 0x4, kLexBlockHidden = 0x8,
               kLexBlockIndexed = 0x10, kLexBlockFace = 0x80, kLexBlockBack = 0x100, kLexBlockBothSides = 0x200,
               kLexBlockNoExtended = 0x400;
/* Material flags (+0xC0 of a block). */
const uint32_t kLexMaterialTextured = 0x1, kLexMaterialSpecular = 0x8, kLexMaterialMapLayout = 0x10,
               kLexMaterialFloatLayout = 0x80, kLexMaterialOneStripSpecular = 0x800, kLexMaterialReflection = 0x1000,
               kLexMaterialNormalIndices = 0x10000;

enum LexLayout : uint32_t { kLexLayoutMap = 1, kLexLayoutFloat = 2 };

/* The fields of a TEX0 register value. */
struct LexTex0 {
    uint32_t tbp0 = 0, tbw = 0, psm = 0, tw = 0, th = 0, tcc = 0, tfx = 0;
    uint32_t cbp = 0, cpsm = 0, csm = 0, csa = 0, cld = 0;
};
/* The fields of a CLAMP register value. */
struct LexClamp {
    uint32_t wms = 0, wmt = 0, minu = 0, maxu = 0, minv = 0, maxv = 0;
};
LexTex0 lex_decode_tex0(uint64_t value);
LexClamp lex_decode_clamp(uint64_t value);
uint64_t lex_encode_tex0(const LexTex0 &t);
uint64_t lex_encode_clamp(const LexClamp &c);

struct LexHeader {
    uint32_t timestamp = 0;                 /* +0x04, MS-DOS date in the low half, time in the high half */
    float converter_version = 0;            /* +0x08 */
    uint32_t word_0c = 0;                   /* +0x0C */
    char name[33] = {};                     /* +0x10, with its leading separator */
    char artist[16] = {};                   /* +0x30 */
    uint8_t trailer_flag = 0;               /* +0x3F */
    int32_t part_count = 0;                 /* +0x40 */
    int32_t block_count = 0;                /* +0x44 */
    int32_t joint_count = 0;                /* +0x48, the size of the arrays C and D */
    uint32_t triangle_count = 0;            /* +0x4C */
    uint32_t matrix_offset[4] = {};         /* +0x50 the arrays A, B, C, D */
    uint32_t geometry_table_offset = 0;     /* +0x60 */
    uint32_t texture_set_offset = 0;        /* +0x6C */
    float box_max[4] = {}, box_min[4] = {}; /* +0x70, +0x80 */
    float sphere[4] = {};                   /* +0x90, center and radius */
    uint32_t sphere_table_offset = 0;       /* +0xA0 */
};

/* A material batch: the registers and values a block switches to between two strips. */
struct LexMaterialBatch {
    bool long_form = false; /* the 9-quadword form, which carries whole quadwords */
    uint64_t gif_tag[2] = {};
    uint64_t clamp = 0;     /* CLAMP_1 */
    uint64_t tex0 = 0;      /* TEX0_1 with absolute bases */
    uint64_t tex0_flip = 0; /* the copy for textures in the flip buffer */
    /* The material color, the quadword between (long form only), the second color and the
     * material tag, whose lane 0 is the specular exponent. The long form gives whole
     * quadwords. The short form patches some lanes of the values in the program's memory and
     * leaves the others as the block header set them: the lane masks say which (bit 0 is
     * lane x). In the retail files they are x, y, z for the two colors and x for the tag. */
    float color[4] = {}, between[4] = {}, second_color[4] = {};
    uint32_t tag[4] = {};
    uint8_t color_lanes = 0, second_color_lanes = 0, tag_lanes = 0;
};

/* A vertex batch: one triangle strip. Arrays that the batch does not carry are empty. */
struct LexVertexBatch {
    uint32_t vertex_count = 0;
    uint32_t header[4] = {};
    std::vector<float> positions;        /* 4 per vertex: x, y, z, s */
    std::vector<float> tex_t;            /* 1 per vertex */
    std::vector<float> normals;          /* 3 per vertex: float layout, and early map files */
    std::vector<float> colors_float;     /* 4 per vertex: float layout, and early map files */
    std::vector<uint8_t> colors_byte;    /* 4 per vertex, map layout */
    bool colors_signed = false;          /* the bytes were unpacked with sign extension */
    std::vector<uint8_t> normal_indices; /* 1 per vertex, map layout with material flag 0x10000 */
    std::vector<float> face_normals;     /* 3 per vertex */
    /* Skin: per vertex up to four references, as the stream has them (addresses in the vertex
     * program's memory) and as indices into the block's matrix index list (0xFF for none). */
    uint32_t joints_per_vertex = 0;        /* 0, 1, 2 or 4 */
    std::vector<uint32_t> joint_addresses; /* 4 per vertex */
    std::vector<uint8_t> joint_indices;    /* 4 per vertex */
    std::vector<float> weights;            /* 4 per vertex */
    /* Morph targets: 2 or 4 quadwords per vertex in the order of the stream. */
    uint32_t morph_quadwords = 0; /* per vertex */
    bool morph_enabled = false;   /* header word 3 */
    std::vector<float> morph;     /* 4 * morph_quadwords per vertex */
    bool merged_upload = false;   /* early files: one unpack for several arrays */
};

struct LexBatch {
    bool is_material = false;
    uint32_t stream_offset = 0; /* of the batch's first command from the start of the stream */
    LexVertexBatch vertex;
    LexMaterialBatch material;
};

/* Counts of the stream commands of a block. Unpacks are counted by the low five bits of the
 * command, which are the element format and the mask bit. */
struct LexStreamCounts {
    uint64_t nop = 0, stcycl = 0, stmask = 0, mscnt = 0, unpack = 0;
    uint64_t unpack_format[32] = {};
    void add(const LexStreamCounts &other);
};
/* The name of an unpack format, for example "V4-32" or "S-8 masked". */
std::string lex_unpack_name(uint32_t format);

struct LexBlock {
    uint32_t file_offset = 0;
    char name[33] = {};                                                      /* +0x00 mesh node */
    uint32_t flags = 0;                                                      /* +0x20 */
    int32_t data_offset = 0;                                                 /* +0x24 */
    int32_t data_size = 0;                                                   /* +0x28 */
    int32_t part_id = 0;                                                     /* +0x2C */
    uint16_t matrix_indices[kLexMaxMatrixIndices] = {};                      /* +0x30 as stored */
    uint32_t matrix_index_count = 0;                                         /* entries before the terminator */
    float box_max[4] = {}, box_min[4] = {};                                  /* +0x70, +0x80 */
    float sphere[4] = {};                                                    /* +0x90 */
    uint32_t geometry_index = 0;                                             /* +0xA0 */
    uint32_t vertex_index_offset = 0, vertex_index_count = 0;                /* +0xA4, +0xA8 */
    uint16_t vertex_index_base = 0;                                          /* +0xAC */
    uint64_t gif_tag[2] = {};                                                /* +0xB0 */
    uint32_t prim = 0;                                                       /* the PRIM field of the tag */
    uint32_t material_flags = 0;                                             /* +0xC0 */
    float alpha_scale = 0;                                                   /* +0xC4 */
    uint32_t word_c8 = 0;                                                    /* +0xC8 */
    uint32_t specular_exponent = 0;                                          /* +0xCC, "alphaTag" */
    float color[4] = {};                                                     /* +0xD0 material color */
    float reflection_window[4] = {};                                         /* +0xE0 */
    float second_color[4] = {};                                              /* +0xF0, lane 3 is the reflection alpha */
    float multiply_color[4] = {};                                            /* +0x100 */
    float uv_scroll[4] = {};                                                 /* +0x110 translation x, y and step x, y */
    uint64_t tex0 = 0, tex1 = 0, clamp = 0;                                  /* +0x120 */
    uint64_t reflection_tex0 = 0, reflection_tex1 = 0, reflection_clamp = 0; /* +0x138 */
    char group_name[29] = {};                                                /* +0x150 */
    uint8_t shape_bytes[4] = {}; /* +0x16C math parameter, mode, weight, flags */
    char material_name[33] = {}; /* +0x170 */

    LexLayout layout = kLexLayoutFloat;
    std::vector<LexBatch> batches;
    LexStreamCounts counts;
    uint32_t vertex_batch_count = 0, material_batch_count = 0;
    uint32_t vertex_count = 0, triangle_count = 0;
};

/* An image of an embedded texture set. */
struct LexEmbeddedImage {
    uint32_t offset = 0; /* of the image header in the file */
    uint32_t width = 0, height = 0, psm = 0, buffer_width = 0, vram_block = 0, packet_bytes = 0;
    char name[33] = {};
};

struct LexNote {
    std::string kind; /* a short stable key, counted by the census */
    int block = -1;
    std::string text;
};

class LexFile {
  public:
    /* Reads a whole file. Returns false and sets error() when the file is damaged or holds
     * a stream command the parser does not know. */
    bool parse(const uint8_t *data, size_t size);

    const LexHeader &header() const { return header_; }
    const std::vector<uint32_t> &block_offsets() const { return block_offsets_; }
    /* The four matrix arrays back to back: A and B with part_count matrices each, then C and
     * D with joint_count each. 16 floats per matrix, rows first. */
    const std::vector<float> &matrices() const { return matrices_; }
    const std::vector<LexBlock> &blocks() const { return blocks_; }
    /* The block sphere table, 4 floats per block, when the file has one. */
    const std::vector<float> &sphere_table() const { return sphere_table_; }
    bool has_embedded_textures() const { return header_.texture_set_offset != 0; }
    const std::string &embedded_set_name() const { return embedded_name_; }
    const std::vector<LexEmbeddedImage> &embedded_images() const { return embedded_images_; }
    bool has_trailer() const { return has_trailer_; }

    const std::string &error() const { return error_; }
    /* What the parser read without being able to explain it. At most kMaxStoredNotes are
     * kept in full. note_counts() counts all of them by kind. */
    static const size_t kMaxStoredNotes = 64;
    const std::vector<LexNote> &notes() const { return notes_; }
    const std::map<std::string, uint64_t> &note_counts() const { return note_counts_; }

  private:
    bool fail(const std::string &text);
    void note(const char *kind, int block, const std::string &text);
    bool parse_block(const uint8_t *data, size_t size, uint32_t index);
    bool parse_stream(const uint8_t *stream, size_t size, uint32_t index);
    bool parse_embedded_set(const uint8_t *data, size_t size, uint64_t &end);

    LexHeader header_;
    std::vector<uint32_t> block_offsets_;
    std::vector<float> matrices_;
    std::vector<LexBlock> blocks_;
    std::vector<float> sphere_table_;
    std::string embedded_name_;
    std::vector<LexEmbeddedImage> embedded_images_;
    bool has_trailer_ = false;
    std::string error_;
    std::vector<LexNote> notes_;
    std::map<std::string, uint64_t> note_counts_;
};

} // namespace x1

#endif
