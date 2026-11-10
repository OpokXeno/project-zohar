/* zmodel: looks at the model files of a converted pack and builds their twins.
 *
 *   zmodel find <main.zpk> <suffix>           lists the entries whose key ends in the suffix
 *   zmodel info <main.zpk> <key>              header, blocks, batches, vertex counts, materials
 *   zmodel twin <main.zpk> <key> <out-file>   writes the model twin
 *   zmodel obj <main.zpk> <key> <out.obj>     writes the rest pose as a Wavefront OBJ
 *   zmodel census <main.zpk>                  parses every model of the pack and prints totals
 *                                             beside the figures of the format documentation
 *
 * Keys are game paths with backslashes, for example data\char\pc\kosmos.lex. */
#include "x1_lex.h"
#include "x1_model_twin.h"
#include "zohar/zfs.h"

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

using x1::LexBatch;
using x1::LexBlock;
using x1::LexFile;
using x1::LexVertexBatch;
using x1::ModelTwin;

bool ends_with_nocase(const char *text, const char *suffix) {
    size_t n = std::strlen(text), m = std::strlen(suffix);
    if (m > n)
        return false;
    for (size_t i = 0; i < m; i++)
        if (std::tolower(static_cast<unsigned char>(text[n - m + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i])))
            return false;
    return true;
}

ZpkPack *open_pack(const char *path) {
    int error = 0;
    ZpkPack *pack = zpk_open(path, &error);
    if (!pack)
        std::fprintf(stderr, "zmodel: cannot open the pack %s (error %d)\n", path, error);
    return pack;
}

bool read_entry(const ZpkPack *pack, uint64_t index, std::vector<uint8_t> &data) {
    ZpkEntryInfo info;
    if (zpk_entry_info(pack, index, &info) != Z_OK)
        return false;
    data.resize(static_cast<size_t>(info.size));
    return zpk_read(pack, index, 0, data.data(), data.size()) == Z_OK;
}

bool load_model(const char *pack_path, const char *key, std::vector<uint8_t> &data, LexFile &file) {
    ZpkPack *pack = open_pack(pack_path);
    if (!pack)
        return false;
    int64_t index = zpk_find(pack, key, 0);
    bool ok = index >= 0 && read_entry(pack, static_cast<uint64_t>(index), data);
    zpk_close(pack);
    if (!ok) {
        std::fprintf(stderr, "zmodel: the pack has no entry %s\n", key);
        return false;
    }
    if (!file.parse(data.data(), data.size())) {
        std::fprintf(stderr, "zmodel: %s: %s\n", key, file.error().c_str());
        return false;
    }
    return true;
}

void print_notes(const LexFile &file) {
    if (file.note_counts().empty()) {
        std::printf("notes: none, every byte of the file is accounted for\n");
        return;
    }
    std::printf("notes (what the parser read but cannot explain):\n");
    for (const auto &[kind, count] : file.note_counts())
        std::printf("  %-26s %" PRIu64 "\n", kind.c_str(), count);
    for (const x1::LexNote &n : file.notes())
        std::printf("  [%s] block %d: %s\n", n.kind.c_str(), n.block, n.text.c_str());
}

const char *family_name(uint32_t family) {
    switch (family) {
    case x1::kFamilyEnv: return "ENV";
    case x1::kFamilyPlain: return "PLAIN";
    case x1::kFamilyAddEnv: return "ADD_ENV";
    case x1::kFamilyAdd: return "ADD";
    }
    return "?";
}

const char *variant_name(uint32_t variant) {
    static const char *const kNames[] = {"VertcolTex", "LightTex", "LightTexSpec", "LightTexMultiSpec",
                                         "LightTexReflSpec"};
    return variant < 5 ? kNames[variant] : "?";
}

const char *format_name(uint32_t psm) {
    switch (psm) {
    case 0x00: return "CT32";
    case 0x13: return "T8";
    case 0x14: return "T4";
    }
    return "other";
}

std::string texture_text(const x1::ModelTwinTexture &t) {
    if (t.mode == 0)
        return "no texture";
    char text[200];
    std::snprintf(text, sizeof(text), "base %u bw %u %s %ux%u palette %s wrap %u,%u window x %u y %u %ux%u filter 0x%X",
                  t.base_block, t.buffer_width, format_name(t.pixel_format), 1u << t.log2_width, 1u << t.log2_height,
                  t.palette_block == x1::kModelTwinNone ? "-" : std::to_string(t.palette_block).c_str(), t.wrap_s,
                  t.wrap_t, t.x, t.y, t.width, t.height, t.filter);
    return text;
}

int command_find(const char *pack_path, const char *suffix) {
    ZpkPack *pack = open_pack(pack_path);
    if (!pack)
        return 1;
    uint64_t count = zpk_entry_count(pack);
    for (uint64_t i = 0; i < count; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, i, &info) == Z_OK && ends_with_nocase(info.key, suffix))
            std::printf("%s\t%" PRIu64 "\n", info.key, info.size);
    }
    zpk_close(pack);
    return 0;
}

int command_info(const char *pack_path, const char *key) {
    std::vector<uint8_t> data;
    LexFile file;
    if (!load_model(pack_path, key, data, file))
        return 1;
    const x1::LexHeader &h = file.header();
    uint32_t date = h.timestamp & 0xFFFF, time = h.timestamp >> 16;
    std::printf("%s: %zu bytes\n", key, data.size());
    std::printf("name \"%s\" artist \"%s\" written %04u-%02u-%02u %02u:%02u:%02u converter %.2f\n", h.name, h.artist,
                1980 + (date >> 9), (date >> 5) & 15, date & 31, time >> 11, (time >> 5) & 63, (time & 31) * 2,
                static_cast<double>(h.converter_version));
    std::printf("parts %d blocks %d joints %d triangle word %u\n", h.part_count, h.block_count, h.joint_count,
                h.triangle_count);
    std::printf("matrix arrays A 0x%X B 0x%X C 0x%X D 0x%X\n", h.matrix_offset[0], h.matrix_offset[1],
                h.matrix_offset[2], h.matrix_offset[3]);
    std::printf("box max (%.3f, %.3f, %.3f) min (%.3f, %.3f, %.3f) sphere (%.3f, %.3f, %.3f) r %.3f\n",
                static_cast<double>(h.box_max[0]), static_cast<double>(h.box_max[1]), static_cast<double>(h.box_max[2]),
                static_cast<double>(h.box_min[0]), static_cast<double>(h.box_min[1]), static_cast<double>(h.box_min[2]),
                static_cast<double>(h.sphere[0]), static_cast<double>(h.sphere[1]), static_cast<double>(h.sphere[2]),
                static_cast<double>(h.sphere[3]));
    std::printf("trailer %s, block sphere table %s, embedded texture set %s", file.has_trailer() ? "yes" : "no",
                h.sphere_table_offset ? "yes" : "no", file.has_embedded_textures() ? "yes" : "no");
    if (file.has_embedded_textures())
        std::printf(" (\"%s\", %zu images)", file.embedded_set_name().c_str(), file.embedded_images().size());
    std::printf("\n");

    ModelTwin twin;
    std::string error;
    bool have_twin = x1::build_model_twin(file, data.data(), twin, error);
    if (!have_twin)
        std::printf("twin: %s\n", error.c_str());

    uint64_t vertex_batches = 0, material_batches = 0, vertices = 0, triangles = 0;
    std::printf("\nblocks:\n");
    for (size_t i = 0; i < file.blocks().size(); i++) {
        const LexBlock &b = file.blocks()[i];
        vertex_batches += b.vertex_batch_count;
        material_batches += b.material_batch_count;
        vertices += b.vertex_count;
        triangles += b.triangle_count;
        std::printf("%4zu at 0x%06X \"%s\" group \"%s\" material \"%s\"\n", i, b.file_offset, b.name, b.group_name,
                    b.material_name);
        std::printf("     flags 0x%X part %d material flags 0x%X prim 0x%X stream 0x%X bytes, matrices", b.flags,
                    b.part_id, b.material_flags, b.prim, static_cast<unsigned>(b.data_size));
        for (uint32_t k = 0; k < b.matrix_index_count; k++)
            std::printf(" %u", b.matrix_indices[k]);
        std::printf("\n     %s layout, %u strips, %u material batches, %u vertices, %u triangles\n",
                    b.layout == x1::kLexLayoutMap ? "map" : "float", b.vertex_batch_count, b.material_batch_count,
                    b.vertex_count, b.triangle_count);
        std::printf("     color (%.2f, %.2f, %.2f) alpha %.2f exponent %u shape bytes %02X %02X %02X %02X scroll "
                    "(%.4f, %.4f, %.4f, %.4f)\n",
                    static_cast<double>(b.color[0]), static_cast<double>(b.color[1]), static_cast<double>(b.color[2]),
                    static_cast<double>(b.alpha_scale), b.specular_exponent, b.shape_bytes[0], b.shape_bytes[1],
                    b.shape_bytes[2], b.shape_bytes[3], static_cast<double>(b.uv_scroll[0]),
                    static_cast<double>(b.uv_scroll[1]), static_cast<double>(b.uv_scroll[2]),
                    static_cast<double>(b.uv_scroll[3]));
        std::printf("     TEX0 0x%016" PRIX64 " TEX1 0x%" PRIX64 " CLAMP 0x%" PRIX64 "\n", b.tex0, b.tex1, b.clamp);
        if (have_twin) {
            const x1::ModelTwinBlock &t = twin.blocks[i];
            std::printf("     program %s %s slot %u, point lights %s, joints %u, arrays 0x%X, runs %u..%u\n",
                        family_name(t.family), variant_name(t.variant), t.slot, family_name(t.point_light_family),
                        t.joint_mode, t.arrays, t.first_run, t.first_run + t.run_count);
        }
        std::printf("     unpacks:");
        for (uint32_t f = 0; f < 32; f++)
            if (b.counts.unpack_format[f])
                std::printf(" %s x%" PRIu64, x1::lex_unpack_name(f).c_str(), b.counts.unpack_format[f]);
        std::printf("\n");
    }
    std::printf("\ntotals: %" PRIu64 " strips, %" PRIu64 " material batches, %" PRIu64 " vertices, %" PRIu64
                " triangles\n",
                vertex_batches, material_batches, vertices, triangles);
    if (have_twin) {
        std::printf("\nmaterials of the twin (%zu):\n", twin.materials.size());
        for (size_t i = 0; i < twin.materials.size(); i++) {
            const x1::ModelTwinMaterial &m = twin.materials[i];
            std::printf(
                "%4zu source %u flags 0x%X color (%.2f, %.2f, %.2f) second (%.2f, %.2f, %.2f) exponent %.0f\n     %s\n",
                i, m.source, m.flags, static_cast<double>(m.color[0]), static_cast<double>(m.color[1]),
                static_cast<double>(m.color[2]), static_cast<double>(m.specular[0]), static_cast<double>(m.specular[1]),
                static_cast<double>(m.specular[2]), static_cast<double>(m.specular_exponent),
                texture_text(m.texture).c_str());
            if (m.reflection.mode)
                std::printf("     reflection: %s\n", texture_text(m.reflection).c_str());
        }
        std::printf("content key ");
        for (uint8_t byte : twin.content_key)
            std::printf("%02x", byte);
        std::printf("\n");
    }
    std::printf("\n");
    print_notes(file);
    return 0;
}

int command_twin(const char *pack_path, const char *key, const char *out_path) {
    std::vector<uint8_t> data, bytes;
    LexFile file;
    if (!load_model(pack_path, key, data, file))
        return 1;
    ModelTwin twin;
    std::string error;
    if (!x1::build_model_twin(file, data.data(), twin, error) || !x1::write_model_twin(twin, bytes, error)) {
        std::fprintf(stderr, "zmodel: %s: %s\n", key, error.c_str());
        return 1;
    }
    FILE *out = std::fopen(out_path, "wb");
    if (!out || std::fwrite(bytes.data(), 1, bytes.size(), out) != bytes.size()) {
        std::fprintf(stderr, "zmodel: cannot write %s\n", out_path);
        if (out)
            std::fclose(out);
        return 1;
    }
    std::fclose(out);
    std::printf("%s: %zu bytes, %zu blocks, %zu runs, %zu materials, %u vertices\n", out_path, bytes.size(),
                twin.blocks.size(), twin.runs.size(), twin.materials.size(), twin.vertex_count());
    print_notes(file);
    return 0;
}

/* The rest pose: a rigid block is placed by the matrix of its part as the file has it, a
 * skinned block is taken as stored, because the file's skin matrices are the identity. */
int command_obj(const char *pack_path, const char *key, const char *out_path) {
    std::vector<uint8_t> data;
    LexFile file;
    if (!load_model(pack_path, key, data, file))
        return 1;
    FILE *out = std::fopen(out_path, "w");
    if (!out) {
        std::fprintf(stderr, "zmodel: cannot write %s\n", out_path);
        return 1;
    }
    std::fprintf(out, "# %s\n", key);
    uint64_t next_vertex = 1, faces = 0;
    for (size_t bi = 0; bi < file.blocks().size(); bi++) {
        const LexBlock &b = file.blocks()[bi];
        std::string group = b.name;
        for (char &c : group)
            if (c == ' ' || c == '\t')
                c = '_';
        std::fprintf(out, "g %03zu_%s\n", bi, group.c_str());
        const float *matrix = nullptr;
        if (!(b.flags & x1::kLexBlockSkinned) && b.part_id >= 0 && b.part_id < file.header().part_count)
            matrix = file.matrices().data() + static_cast<size_t>(b.part_id) * 16;
        for (const LexBatch &batch : b.batches) {
            if (batch.is_material)
                continue;
            const LexVertexBatch &v = batch.vertex;
            for (uint32_t i = 0; i < v.vertex_count; i++) {
                const float *p = &v.positions[4 * i];
                double x = static_cast<double>(p[0]), y = static_cast<double>(p[1]), z = static_cast<double>(p[2]);
                if (matrix) {
                    /* A row vector times the matrix, translation in the last row. */
                    double m[16];
                    for (int k = 0; k < 16; k++)
                        m[k] = static_cast<double>(matrix[k]);
                    double tx = x * m[0] + y * m[4] + z * m[8] + m[12];
                    double ty = x * m[1] + y * m[5] + z * m[9] + m[13];
                    double tz = x * m[2] + y * m[6] + z * m[10] + m[14];
                    x = tx;
                    y = ty;
                    z = tz;
                }
                std::fprintf(out, "v %.6f %.6f %.6f\n", x, y, z);
                std::fprintf(out, "vt %.6f %.6f\n", static_cast<double>(p[3]), 1.0 - static_cast<double>(v.tex_t[i]));
            }
            for (uint32_t i = 2; i < v.vertex_count; i++) {
                uint64_t a = next_vertex + i - 2, c = next_vertex + i - 1, d = next_vertex + i;
                if (i & 1)
                    std::swap(a, c); /* the winding of a strip alternates */
                std::fprintf(out, "f %" PRIu64 "/%" PRIu64 " %" PRIu64 "/%" PRIu64 " %" PRIu64 "/%" PRIu64 "\n", a, a,
                             c, c, d, d);
                faces++;
            }
            next_vertex += v.vertex_count;
        }
    }
    std::fclose(out);
    std::printf("%s: %" PRIu64 " vertices, %" PRIu64 " triangles, %zu groups\n", out_path, next_vertex - 1, faces,
                file.blocks().size());
    print_notes(file);
    return 0;
}

/* ---- Census ---- */

struct Census {
    uint64_t files = 0, parsed = 0, twins = 0, twin_bytes = 0, twin_materials = 0;
    std::vector<std::string> failures;
    uint64_t blocks = 0, vertex_batches = 0, material_long = 0, material_short = 0, vertices = 0, triangles = 0;
    uint64_t layout_blocks[3] = {}, layout_vertices[3] = {}, layout_strips[3] = {};
    std::map<uint32_t, uint64_t> flag_values, prims, textured_formats, strip_lengths;
    std::map<std::string, uint64_t> programs;
    std::vector<std::string> skinned_map_blocks, box_examples;
    uint64_t box_matches = 0, box_differs = 0;
    uint64_t family_blocks[8] = {}, point_family_blocks[8] = {};
    uint64_t material_bits[32] = {};
    x1::LexStreamCounts stream;
    uint64_t joint_mode_blocks[5] = {}, skinned_vertices = 0;
    uint64_t face_normal_blocks = 0, normal_index_blocks = 0, normal_index_vertices = 0;
    uint64_t morph_flag_batches = 0, morph_batches = 0, morph_files = 0;
    uint64_t signed_color_blocks = 0, merged_files = 0, merged_batches = 0;
    uint64_t trailers = 0, sphere_tables = 0, embedded_sets = 0, joint_files = 0;
    uint64_t reflection_register_blocks = 0, flag_without_registers = 0, blocks_with_material_batches = 0;
    std::map<std::string, uint64_t> note_counts, note_files;
    std::map<std::string, std::string> note_first;
    int mismatches = 0;
};

void compare(Census &c, const char *what, uint64_t measured, uint64_t documented, const char *quote) {
    bool same = measured == documented;
    if (!same)
        c.mismatches++;
    std::printf("  %-44s %10" PRIu64 "  documented %10" PRIu64 "  %s\n      \"%s\"\n", what, measured, documented,
                same ? "agrees" : "DIFFERS", quote);
}

int command_census(const char *pack_path) {
    ZpkPack *pack = open_pack(pack_path);
    if (!pack)
        return 1;
    Census c;
    uint64_t count = zpk_entry_count(pack);
    std::vector<uint8_t> data, bytes, again;
    for (uint64_t index = 0; index < count; index++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, index, &info) != Z_OK || !ends_with_nocase(info.key, ".lex"))
            continue;
        c.files++;
        const std::string key = info.key;
        if (!read_entry(pack, index, data)) {
            c.failures.push_back(key + ": cannot read the entry");
            continue;
        }
        LexFile file;
        if (!file.parse(data.data(), data.size())) {
            c.failures.push_back(key + ": " + file.error());
            continue;
        }
        c.parsed++;
        const x1::LexHeader &h = file.header();
        c.trailers += file.has_trailer();
        c.sphere_tables += h.sphere_table_offset != 0;
        c.embedded_sets += file.has_embedded_textures();
        c.joint_files += h.joint_count > 0;
        for (const auto &[kind, n] : file.note_counts()) {
            c.note_counts[kind] += n;
            c.note_files[kind]++;
        }
        for (const x1::LexNote &n : file.notes())
            if (!c.note_first.count(n.kind))
                c.note_first[n.kind] = key + " block " + std::to_string(n.block) + ": " + n.text;

        bool file_morph = false, file_merged = false;
        for (const LexBlock &b : file.blocks()) {
            c.blocks++;
            c.flag_values[b.flags]++;
            c.prims[b.prim]++;
            for (int bit = 0; bit < 32; bit++)
                c.material_bits[bit] += (b.material_flags >> bit) & 1;
            if (b.prim == 0x1C)
                c.textured_formats[x1::lex_decode_tex0(b.tex0).psm]++;
            if ((b.material_flags & x1::kLexMaterialTextured) && b.tex0 == 0 && b.prim == 0x0C)
                c.flag_without_registers++;
            c.reflection_register_blocks += (b.reflection_tex0 | b.reflection_tex1 | b.reflection_clamp) != 0;
            c.stream.add(b.counts);
            c.layout_blocks[b.layout]++;
            c.layout_vertices[b.layout] += b.vertex_count;
            c.layout_strips[b.layout] += b.vertex_batch_count;
            c.vertex_batches += b.vertex_batch_count;
            c.vertices += b.vertex_count;
            c.triangles += b.triangle_count;
            c.blocks_with_material_batches += b.material_batch_count != 0;
            x1::ModelTwinBlock selectors;
            x1::model_twin_selectors(b.flags, b.material_flags, selectors);
            c.family_blocks[selectors.family]++;
            c.point_family_blocks[selectors.point_light_family]++;
            c.joint_mode_blocks[selectors.joint_mode]++;
            char program[64];
            std::snprintf(program, sizeof(program), "%-5s slot %2u %s%s", family_name(selectors.family), selectors.slot,
                          variant_name(selectors.variant),
                          selectors.joint_mode == 1   ? " 1 joint"
                          : selectors.joint_mode == 2 ? " 2 joints"
                          : selectors.joint_mode == 4 ? " 4 joints"
                                                      : "");
            c.programs[program]++;
            if (selectors.family == x1::kFamilyEnv && b.layout == x1::kLexLayoutMap)
                c.skinned_map_blocks.push_back(key + " block \"" + b.name + "\"");
            bool faces = false, indices = false, signed_colors = false;
            float low[3] = {1e30f, 1e30f, 1e30f}, high[3] = {-1e30f, -1e30f, -1e30f};
            for (const LexBatch &batch : b.batches) {
                if (batch.is_material) {
                    (batch.material.long_form ? c.material_long : c.material_short)++;
                    continue;
                }
                const LexVertexBatch &v = batch.vertex;
                c.strip_lengths[v.vertex_count]++;
                for (uint32_t i = 0; i < v.vertex_count; i++) {
                    for (int axis = 0; axis < 3; axis++) {
                        low[axis] = std::min(low[axis], v.positions[4 * i + axis]);
                        high[axis] = std::max(high[axis], v.positions[4 * i + axis]);
                    }
                }
                faces |= !v.face_normals.empty();
                indices |= !v.normal_indices.empty();
                signed_colors |= v.colors_signed;
                c.normal_index_vertices += v.normal_indices.size();
                c.skinned_vertices += v.joints_per_vertex ? v.vertex_count : 0;
                c.morph_flag_batches += v.morph_enabled;
                c.morph_batches += v.morph_quadwords != 0;
                c.merged_batches += v.merged_upload;
                file_morph |= v.morph_quadwords != 0;
                file_merged |= v.merged_upload;
            }
            /* The decoded positions against the bounding box of the block header. */
            if (b.vertex_count) {
                float worst = 0, extent = 0;
                for (int axis = 0; axis < 3; axis++) {
                    worst = std::max(worst, std::fabs(low[axis] - b.box_min[axis]));
                    worst = std::max(worst, std::fabs(high[axis] - b.box_max[axis]));
                    extent = std::max(extent, high[axis] - low[axis]);
                }
                if (worst <= 1e-3f * std::max(extent, 1.0f)) {
                    c.box_matches++;
                } else {
                    if (c.box_differs++ < 5)
                        c.box_examples.push_back(key + " block \"" + b.name + "\" off by " + std::to_string(worst));
                }
            }
            c.face_normal_blocks += faces;
            c.normal_index_blocks += indices;
            c.signed_color_blocks += signed_colors;
        }
        c.morph_files += file_morph;
        c.merged_files += file_merged;

        /* The twin of every model, written, read back and written again. */
        ModelTwin twin, back;
        std::string error;
        if (!x1::build_model_twin(file, data.data(), twin, error) || !x1::write_model_twin(twin, bytes, error) ||
            !x1::parse_model_twin(bytes.data(), bytes.size(), back, error) ||
            !x1::write_model_twin(back, again, error)) {
            c.failures.push_back(key + ": twin: " + error);
            continue;
        }
        if (bytes != again) {
            c.failures.push_back(key + ": twin: the twin does not survive being read and written again");
            continue;
        }
        c.twins++;
        c.twin_bytes += bytes.size();
        c.twin_materials += twin.materials.size();
    }
    zpk_close(pack);

    std::printf("model files in the pack: %" PRIu64 ", parsed: %" PRIu64 ", twins built and read back: %" PRIu64 "\n",
                c.files, c.parsed, c.twins);
    std::printf("failures: %zu\n", c.failures.size());
    for (const std::string &f : c.failures)
        std::printf("  %s\n", f.c_str());
    std::printf("twins: %" PRIu64 " bytes in all, %" PRIu64 " materials\n", c.twin_bytes, c.twin_materials);

    std::printf("\nvertex layouts:\n");
    std::printf("  map layout    %8" PRIu64 " blocks %9" PRIu64 " strips %9" PRIu64 " vertices\n", c.layout_blocks[1],
                c.layout_strips[1], c.layout_vertices[1]);
    std::printf("  float layout  %8" PRIu64 " blocks %9" PRIu64 " strips %9" PRIu64 " vertices\n", c.layout_blocks[2],
                c.layout_strips[2], c.layout_vertices[2]);
    std::printf("  blocks with face normals %" PRIu64 ", with normal indices %" PRIu64 " (%" PRIu64
                " vertices), with sign-extended byte colors %" PRIu64 "\n",
                c.face_normal_blocks, c.normal_index_blocks, c.normal_index_vertices, c.signed_color_blocks);
    std::printf("  skinned blocks: 1 joint %" PRIu64 ", 2 joints %" PRIu64 ", 4 joints %" PRIu64
                ", skinned vertices %" PRIu64 "\n",
                c.joint_mode_blocks[1], c.joint_mode_blocks[2], c.joint_mode_blocks[4], c.skinned_vertices);
    std::printf("  strips with morph targets %" PRIu64 " in %" PRIu64 " files, early merged uploads %" PRIu64
                " strips in %" PRIu64 " files\n",
                c.morph_batches, c.morph_files, c.merged_batches, c.merged_files);

    std::printf("  blocks whose decoded positions fill the bounding box of their header: %" PRIu64 ", others: %" PRIu64
                "\n",
                c.box_matches, c.box_differs);
    for (const std::string &text : c.box_examples)
        std::printf("    %s\n", text.c_str());

    std::printf("\nprogram families (blocks): ENV %" PRIu64 ", PLAIN %" PRIu64 "\n", c.family_blocks[x1::kFamilyEnv],
                c.family_blocks[x1::kFamilyPlain]);
    std::printf("under point lights: ADD_ENV %" PRIu64 ", ADD %" PRIu64 ", staying PLAIN %" PRIu64 "\n",
                c.point_family_blocks[x1::kFamilyAddEnv], c.point_family_blocks[x1::kFamilyAdd],
                c.point_family_blocks[x1::kFamilyPlain]);
    for (const auto &[name, n] : c.programs)
        std::printf("  %-48s %8" PRIu64 "\n", name.c_str(), n);

    for (const std::string &text : c.skinned_map_blocks)
        std::printf("  skinned block with the map layout: %s\n", text.c_str());

    std::printf("\nunpack formats (commands):\n");
    for (uint32_t f = 0; f < 32; f++)
        if (c.stream.unpack_format[f])
            std::printf("  %-14s %9" PRIu64 "\n", x1::lex_unpack_name(f).c_str(), c.stream.unpack_format[f]);

    std::printf("\nstrip lengths: %u to %u vertices\n", c.strip_lengths.empty() ? 0 : c.strip_lengths.begin()->first,
                c.strip_lengths.empty() ? 0 : c.strip_lengths.rbegin()->first);
    std::printf("\nblock flag values:\n");
    for (const auto &[value, n] : c.flag_values)
        std::printf("  0x%03X %8" PRIu64 "\n", value, n);
    std::printf("material flag bits:\n");
    for (int bit = 0; bit < 32; bit++)
        if (c.material_bits[bit])
            std::printf("  0x%-6X %8" PRIu64 "\n", 1u << bit, c.material_bits[bit]);

    std::printf("\nagainst the format documentation (models-and-textures.md, \"LEX models\"):\n");
    compare(c, "files", c.parsed, 1317, "Files | 1317 (all valid)");
    compare(c, "blocks", c.blocks, 48789, "Blocks | 48 789 (0x190 bytes each)");
    compare(c, "vertex batches", c.vertex_batches, 1593399, "Vertex batches, material batches | 1 593 399, 41 428");
    compare(c, "material batches", c.material_long + c.material_short, 41428,
            "Vertex batches, material batches | 1 593 399, 41 428");
    compare(c, "material batches, 9-quadword form", c.material_long, 36143,
            "Only in the 9-quadword form (36 143 batches)");
    compare(c, "material batches, 5-quadword form", c.material_short, 5285,
            "The 5-quadword form (5 285 batches, header word 2 = 0)");
    compare(c, "strip vertices", c.vertices, 8177052, "Strip vertices, triangles | 8 177 052, 4 990 254");
    compare(c, "triangles", c.triangles, 4990254, "Strip vertices, triangles | 8 177 052, 4 990 254");
    compare(c, "shortest strip", c.strip_lengths.empty() ? 0 : c.strip_lengths.begin()->first, 3,
            "Vertices per strip | 3 to 36");
    compare(c, "longest strip", c.strip_lengths.empty() ? 0 : c.strip_lengths.rbegin()->first, 36,
            "Vertices per strip | 3 to 36");
    compare(c, "strips of 4 vertices", c.strip_lengths[4], 726127,
            "4 vertices in 726 127 batches, 3 in 420 360, 6 in 154 829");
    compare(c, "strips of 3 vertices", c.strip_lengths[3], 420360,
            "4 vertices in 726 127 batches, 3 in 420 360, 6 in 154 829");
    compare(c, "strips of 6 vertices", c.strip_lengths[6], 154829,
            "4 vertices in 726 127 batches, 3 in 420 360, 6 in 154 829");
    compare(c, "UNPACK commands", c.stream.unpack, 5373372, "UNPACK (5 373 372 times)");
    compare(c, "STCYCL commands", c.stream.stcycl, 1634827, "STCYCL and MSCNT (1 634 827 times each)");
    compare(c, "MSCNT commands", c.stream.mscnt, 1634827, "STCYCL and MSCNT (1 634 827 times each)");
    compare(c, "STMASK commands", c.stream.stmask, 551018, "STMASK (551 018)");
    compare(c, "NOP commands", c.stream.nop, 122680, "NOP (122 680)");
    compare(c, "map layout blocks (flag 0x10)", c.layout_blocks[1], 38058,
            "0x10 (38 058 blocks) always comes with the compact map layout");
    compare(c, "float layout blocks (flag 0x80)", c.layout_blocks[2], 10731,
            "0x80 (10 731 blocks) with the float layout that carries normals");
    compare(c, "blocks with normal indices (flag 0x10000)", c.normal_index_blocks, 16781,
            "0x10000 | 16781 | ... Map block with per-vertex normal indices");
    compare(c, "block flags 0x000", c.flag_values[0], 40071, "0x000 | 40071 | Rigid block");
    compare(c, "block flags 0x003", c.flag_values[3], 4160, "0x003 | 4160 | Skinned, one joint reference per vertex");
    compare(c, "block flags 0x005", c.flag_values[5], 2357,
            "0x005 | 2357 | Skinned, two joint references and two weights per vertex");
    compare(c, "block flags 0x001", c.flag_values[1], 1799,
            "0x001 | 1799 | Skinned, up to four joint references and four weights per vertex");
    compare(c, "block flags 0x400", c.flag_values[0x400], 383,
            "0x400 | 383 | Rigid map block that may not use the extended two-pass programs");
    compare(c, "block flags 0x203", c.flag_values[0x203], 4, "0x203, 0x205, 0x201 | 4, 14, 1");
    compare(c, "block flags 0x205", c.flag_values[0x205], 14, "0x203, 0x205, 0x201 | 4, 14, 1");
    compare(c, "block flags 0x201", c.flag_values[0x201], 1, "0x203, 0x205, 0x201 | 4, 14, 1");
    compare(c, "material flag 0x1 (textured)", c.material_bits[0], 46675, "0x1 | 46675 | ... Textured");
    compare(c, "material flag 0x8 (specular)", c.material_bits[3], 25160,
            "0x8 | 25160 | add_exec_prog | Specular highlight");
    compare(c, "material flag 0x800", c.material_bits[11], 3599, "0x800 | 3599 | add_exec_prog");
    compare(c, "material flag 0x1000 (reflection)", c.material_bits[12], 907, "0x1000 | 907 | ... Reflection mapping");
    compare(c, "blocks with a second register set", c.reflection_register_blocks, 907,
            "A second TEX0, TEX1, CLAMP set for reflection mapping | nonzero in 907 blocks");
    compare(c, "PRIM 0x1C (textured strip)", c.prims[0x1C], 46577,
            "46 577 blocks use PRIM 0x1C (textured Gouraud triangle strip)");
    compare(c, "PRIM 0x0C (untextured strip)", c.prims[0x0C], 2114 + 98,
            "2114 blocks have no texture: PRIM 0x0C ... The remaining 98 are the blocks with bit 0x1 but no registers");
    compare(c, "flag 0x1 without registers", c.flag_without_registers, 98,
            "98 blocks have bit 0x1 set but carry no texture registers and an untextured PRIM");
    compare(c, "textured blocks, 8-bit indices", c.textured_formats[0x13], 42805,
            "Textured blocks | 46 577 (T8 42 805, CT32 3690, T4 82)");
    compare(c, "textured blocks, 32-bit", c.textured_formats[0x00], 3690,
            "Textured blocks | 46 577 (T8 42 805, CT32 3690, T4 82)");
    compare(c, "textured blocks, 4-bit indices", c.textured_formats[0x14], 82,
            "Textured blocks | 46 577 (T8 42 805, CT32 3690, T4 82)");
    compare(c, "batches with the morph flag", c.morph_flag_batches, 3106,
            "3 | 1 when the batch carries morph targets, else 0 | 3106 batches");
    compare(c, "batches with morph targets", c.morph_batches, 3106 + 1003,
            "3106 batches ... vec_w1 has 1003 batches with the 2n-quadword array but header word 3 left at 0");
    compare(c, "files with morph targets", c.morph_files, 19, "19 files have such batches");
    compare(c, "files with merged uploads", c.merged_files, 13,
            "The oldest files (MC_UMN01, MC_UMN02, the four matumoto markers, weapon\\pc\\kos_hw01 to kos_hw03, "
            "stn_sw01, simajiri\\sen and hama, and obj\\dummy)");
    compare(c, "files with the trailer", c.trailers, 1152, "In 1152 files, the 16-byte trailer MagicCarpetCome");
    compare(c, "files with a block sphere table", c.sphere_tables, 13,
            "In 13 map files, a table of 16 bytes per block");
    compare(c, "files with an embedded texture set", c.embedded_sets, 7, "In 7 files, an embedded texture set");
    compare(c, "files with skin joints", c.joint_files, 548, "548 files have skin joints");
    std::printf("  disagreements: %d\n", c.mismatches);

    std::printf("\nnotes (what the parser read but cannot explain): %s\n", c.note_counts.empty() ? "none" : "");
    for (const auto &[kind, n] : c.note_counts)
        std::printf("  %-26s %8" PRIu64 " in %" PRIu64 " files, first: %s\n", kind.c_str(), n, c.note_files[kind],
                    c.note_first[kind].c_str());
    return c.failures.empty() && c.parsed == c.files ? 0 : 1;
}

int usage() {
    std::fprintf(stderr, "usage: zmodel find <main.zpk> <suffix>\n"
                         "       zmodel info <main.zpk> <key>\n"
                         "       zmodel twin <main.zpk> <key> <out-file>\n"
                         "       zmodel obj <main.zpk> <key> <out.obj>\n"
                         "       zmodel census <main.zpk>\n");
    return 2;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3)
        return usage();
    const std::string command = argv[1];
    if (command == "find" && argc == 4)
        return command_find(argv[2], argv[3]);
    if (command == "info" && argc == 4)
        return command_info(argv[2], argv[3]);
    if (command == "twin" && argc == 5)
        return command_twin(argv[2], argv[3], argv[4]);
    if (command == "obj" && argc == 5)
        return command_obj(argv[2], argv[3], argv[4]);
    if (command == "census" && argc == 3)
        return command_census(argv[2]);
    return usage();
}
