/* The model file of Episode II and III ("pxy"), read into plain tables and arrays. Both games'
 * converters read their models with this reader (games/x2/convert/x2_pxy.h names it for Episode II).
 *
 * The file is a header of 0x4b0 bytes with the offsets of its tables: two part ranges (the
 * opaque and the translucent parts), materials, geometry records (the named pieces with their
 * joint lists), three matrix tables, the mesh data, mesh entries and parts. A part is the unit
 * the game draws: one mesh with one layer of the texture file and one geometry record.
 *
 * The data of a mesh is a stream of commands for the console's vector interface, in batches
 * that the vertex program took one at a time. A material batch states a material: its kind,
 * the texture registers, the colours and the texture window. A vertex batch holds up to 30
 * vertices of triangle strips: positions with the texture coordinate u in the fourth lane,
 * normals with v in the fourth (the lowest bit of v's pattern starts a new strip), colours,
 * and for skinned batches weights and joint references. The reader follows the stream and
 * gives each mesh its materials and its vertices in arrays.
 *
 * The stream is read as the console's vector interface writes the program's memory: an unpack of
 * one lane (S-32) writes its value to all four lanes, and the 16-bit and 8-bit forms widen with
 * their sign unless the unsigned bit of the command is set. Episode III adds two vertex forms
 * that follow from this:
 *   - Fixed point. A material whose vertex-format word (the second word of the row of its flags)
 *     has bit 0x8 makes the programs read the positions and normals of its vertex batches as
 *     integers with 12 fraction bits (ITOF12), unpacked from signed 16-bit values. The positions'
 *     x, y and z are then multiplied by the third word of the batch header. The reader stores the
 *     converted floats. The low bit of t, which starts a strip, is that of the converted value.
 *   - Without normals. The second array holds the coordinate t alone, unpacked as one lane: the
 *     programs read it replicated, so the normal of such a vertex is (t, t, t). Map models use it.
 * The vertex-format word is kept in the material (PxyMaterial::vertex_format). */
#ifndef ZOHAR_ZGC_PXY_H
#define ZOHAR_ZGC_PXY_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

/* Bits of the flags of a material batch. kPxyMaterialClip marks materials whose triangles the
 * vector programs clipped to the frustum rather than dropping beyond the original guard band. */
const uint32_t kPxyMaterialUnlit = 0x1, kPxyMaterialTextured = 0x4, kPxyMaterialSecondTexture = 0x8,
               kPxyMaterialFaceVectors = 0x10, kPxyMaterialMipmaps = 0x40, kPxyMaterialMorph = 0x100,
               kPxyMaterialNoFog = 0x400, kPxyMaterialClip = 0x800;
/* Bits of the vertex-format word of a material batch, as the programs of Episode III test them (lane
 * y of the material word at 0x3c4 of the vector unit's memory):
 *   0x1  the Map program adds the third word of the part state (4.0, pxyPacketUploadPartStyle) to the
 *        depth of every vertex: the material is drawn nearer by 4 depth units. The other programs
 *        store the value too and never read it.
 *   0x4  the material routines add one to the count of the GIF tag of the second layer's register
 *        packet (at 0x3b2): it sends one more register. No material of Episode III has it.
 *   0x8  fixed-point vertices (see above), in the Plain, Break-up, Scene and E.S. battle programs.
 * No program tests 0x2. */
const uint32_t kPxyVertexDepthOffset = 0x1, kPxyVertexExtraRegister = 0x4, kPxyVertexFixedPoint = 0x8;
/* A scroll value from outside the model's table of track values. */
const uint8_t kPxyScrollNone = 0xFF;

/* A material as a material batch states it. Register values are the console's. */
struct PxyMaterial {
    uint32_t kind = 0;   /* the shading type that selects the vertex program's routine */
    uint32_t word1 = 0, word2 = 0;
    /* The factors of the scroll of the first layer's u and v (the fourth words of the first two rows). */
    float u_scale = 0, v_scale = 0;
    uint32_t register_rows = 0; /* 7, 8 with a second texture, 9 with mipmaps, 10 with both */
    uint64_t tex0 = 0, tex0_second = 0, clamp = 0, alpha = 0, alpha_second = 0, tex1 = 0, tex1_second = 0;
    uint64_t clamp_second = 0, miptbp1 = 0, miptbp2 = 0;
    uint32_t tex1_upper[2] = {}, tex1_second_upper[2] = {}; /* the numbers in the unused words of the two rows */
    float alpha_second_fix = 0;
    uint32_t flags = 0; /* kPxyMaterial bits */
    uint32_t vertex_format = 0; /* kPxyVertex bits, the word beside the flags */
    float value1 = 0, opacity = 0;
    float highlight[3] = {};
    uint32_t highlight_count = 0;
    float color[4] = {};
    float window[4] = {};         /* u offset, u scale, v offset, v scale */
    /* The scroll of the texture coordinates. The vertex program read four values from the model's
     * table of track values (32 floats, the value of track k at k + 1) and took them times factors:
     * the first layer's u and v (times u_scale and v_scale) and the second layer's (times
     * second_u_scale and second_v_scale). scroll_slot holds the place of each in the table: its
     * quadword times 4 plus its lane, kPxyScrollNone for a quadword past the table. */
    uint8_t scroll_slot[4] = {};
    float second_u_scale = 0, second_v_scale = 0;
    /* The distance fade of the vertex colour program (material flag 0x4000): the vertex alpha
     * times 1 - (distance to the camera - fade_start) / fade_range, held at 0, past fade_start. */
    float fade_start = 0, fade_range = 0;
    /* Material flag 0x2000: the opacity is 1 - the value of the model's track table at this place
     * (the quadword times 4 plus the lane, kPxyScrollNone for a quadword past the table), and the
     * value beside the flags is multiplied by the same. */
    uint8_t opacity_slot = 0;
    std::vector<uint64_t> frames; /* the TEX0 value of each frame of a texture animation */
    uint32_t quadwords = 0;       /* size of the batch */
};

/* A vertex batch: a run of vertices of one material. */
struct PxyBatch {
    uint32_t material = 0;     /* index into the mesh's materials */
    uint32_t first_vertex = 0; /* in the mesh's arrays */
    uint32_t vertex_count = 0;
    uint32_t vertex_type = 0;  /* bit 0: a colour per vertex. The rest: 0 rigid, 1 one joint, 2 or 4 weights */
    uint32_t end_mark = 0;     /* 3 in the last batch of a mesh */
    bool face_vectors = false;
    bool emboss_vectors = false;
    bool fixed_point = false; /* positions and normals were integers with 12 fraction bits */
    bool no_normals = false;  /* the second array was t alone (one lane) */
};

struct PxyMesh {
    uint32_t offset = 0, quadwords = 0;
    uint32_t material_index = 0, number = 0;
    float sphere[4] = {};
    std::vector<PxyMaterial> materials;
    std::vector<PxyBatch> batches;
    uint32_t vertex_count = 0, triangle_count = 0;
    /* Per vertex of the mesh, batch after batch. */
    std::vector<float> positions;   /* x, y, z, u */
    std::vector<float> normals;     /* x, y, z, v */
    std::vector<uint8_t> restart;   /* 1 on the first vertex of a strip */
    std::vector<uint8_t> colors;    /* r, g, b, a: a batch with one colour repeats it */
    std::vector<float> face_vectors; /* x, y, z, w: zero for batches without them */
    /* Three vectors of x, y, z per vertex, which the embossed routines (material kinds 4, 9 and 12)
     * turn the light direction with: zero for batches without them. */
    std::vector<float> emboss_vectors;
    std::vector<float> weights;     /* four per vertex: 1, 0, 0, 0 for one joint, zero for rigid batches */
    std::vector<uint8_t> joints;    /* four per vertex: the reference bytes, 0xff unused */
    bool skinned = false, has_face_vectors = false, has_emboss_vectors = false;
    uint32_t fixed_point_batches = 0, no_normal_batches = 0;
};

struct PxyGeometry {
    std::string name;
    uint32_t flags = 0;
    std::vector<uint8_t> joints; /* joint numbers (the file's bytes less one) */
};

struct PxyPart {
    uint32_t mesh = 0, layer = 0, geometry = 0, flag_index = 0, flags = 0, style_level = 0;
    float bounds_min[4] = {}, bounds_max[4] = {}, sphere[4] = {};
};

struct PxyTableMaterial {
    std::string name;
    uint32_t flags = 0, type = 0, texture_word = 0, mode = 0;
    float opacity = 0, window[4] = {};
};

class PxyFile {
  public:
    /* Reads one model from the start of data. False with error() when it is not sound. */
    bool parse(const uint8_t *data, size_t size);
    const std::string &error() const { return error_; }

    float version = 0;
    uint32_t flags = 0, file_size = 0, layer_count = 0, joint_count = 0;
    uint32_t stated_triangles = 0, second_model_offset = 0;
    std::string name;
    float sphere[4] = {}, box_min[4] = {}, box_max[4] = {};
    uint32_t opaque_first = 0, opaque_count = 0, translucent_first = 0, translucent_count = 0;
    std::vector<PxyTableMaterial> table_materials;
    std::vector<PxyGeometry> geometry;
    std::vector<float> joint_base, joint_default, part_default; /* 16 floats per matrix */
    std::vector<PxyMesh> meshes;
    std::vector<PxyPart> parts;

  private:
    bool fail(const std::string &text);
    bool read_mesh(const uint8_t *data, size_t size, PxyMesh &mesh, const std::string &name);
    std::string error_;
};

/* True when the bytes start like a model file that says it is size bytes or fewer long.
 * length receives the size the file states. */
bool is_pxy(const uint8_t *data, size_t size, size_t &length);

} // namespace zgc

#endif