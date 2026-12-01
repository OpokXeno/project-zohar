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
 * drawn untextured. The retail data has one: the block soko03 of map\MC_UMN02, whose clamp
 * region has its lower bound above its upper bound and so holds no texel. Two others that
 * the paired set does not cover as stated get their image by other rules of x1_convert.h:
 * the 4-bit block of carddata\name is drawn with the card pictures of CARDGRAP.BIN and not
 * with name.xtx, and the 32-bit block gun01_r of enemy\utma\utma_001 is read with the
 * buffer width of its set's upload.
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

#include "engine/zgc_model_twin.h"
#include "x1_lex.h"
#include "x1_texture_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

/* The content key of a parsed model file. data must be the bytes the file was parsed from. */
void model_content_key(const LexFile &file, const uint8_t *data, uint8_t key[16]);

/* Fills in the selectors of a block from its header fields, as the model library does. */
void model_twin_selectors(uint32_t flags, uint32_t material_flags, ModelTwinBlock &block);

/* Builds the twin of a parsed model file. Fails when a block mixes strips with and without an
 * array, or states a texture base below the texture area. */
bool build_model_twin(const LexFile &file, const uint8_t *data, ModelTwin &twin, std::string &error);

} // namespace x1

#endif
