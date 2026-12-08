/* The effect file twin of Episode II and III: the pictures of an effect file (.esd, .esp), decoded for the
 * renderer. It has the layout and the names of Episode I's effect twins (x1_texture_twin.h,
 * engine/zgc_texture_twin.h), and the game code finds a picture by the blocks of its texture word
 * (games/x2/port/x2_effect.c).
 *
 * An effect file is a list of chunks, each with a header of 64 bytes, little-endian: +0 u32 size of
 * the chunk with the header, +4 u32 bytes of pixel data, +8 s16 kind, +10 u16 id (the low byte is
 * what the scripts name), +12 u16 width, +14 u16 height, +16 s16 bits per pixel, +20 name. The
 * data follows the header. Kinds: 0 ends the file, 1 and 2 are headers stepped over by 64 bytes,
 * 3 a palette, 4 and 7 an image, 5 a script table, 6 and 9 a model and its texture file, 10 a
 * whole effect file with one script.
 *
 * The game's image mapper (sv_get_image_item.c, x2_svAnalyzeChunk) registers the chunks of a file
 * in a type list, one entry for every chunk up to 256, and gives every image and palette a block
 * of the list's texture area at the list's running size, which starts at 0. The converter repeats
 * that arithmetic from 0 and performs the uploads in chunk order:
 *
 *   - A palette takes 256 words (8 bits) or 128 words (4 bits) and is a rectangle of 32-bit
 *     colours, 16 x 16 or 8 x 2.
 *   - An image takes its data size, which is multiplied by half the ratio of its longer side to its
 *     shorter one (integer divisions) when it is not square, and by nothing when it is. A square
 *     4-bit image of at most 16 pixels takes 0x100. The running size grows by a fourth of that, so
 *     the block is the running size divided by 64.
 *   - The buffer width of an image, which its texture word carries in units of 64 pixels, is half
 *     its width in pixels for 4 bits, its height for 8 bits when it is taller than wide, and its
 *     width otherwise. The upload used that buffer width plus one.
 *
 * Which pairs of an image and a palette become pictures:
 *
 *   1. the pairs that the file's scripts name: two consecutive 16-bit words of a script chunk
 *      whose low bytes are the ids of an image and of a palette of the file with the same depth.
 *      A reference whose words are 0x100 plus an id selects the list of the common package
 *      (default.esp, or cfdef.esp in the field); the pairs of all files that do are added to
 *      the twins of both packages (x2_svGetImageListItem sends a lookup with the bit 0x100 to
 *      list 0)
 *   2. an image and a palette of the same name ("name.bmp", "name.clt"), which is how the game's
 *      lookup by name pairs them
 *   3. an image that neither rule gave a palette is read once through every palette of its depth
 *      in the file, flagged as a guess
 *
 * The twin's image records carry the image block at +32 and the palette block at +44, counted from
 * the list's area start. The run time finds the twin by the lookup key of the file's bytes, the
 * entry "twin:effect:<16 hexadecimal digits>" of the render pack.
 *
 * Episode III's effect files have the same form and its image mapper does the same arithmetic, so
 * both games' converters build their twins with this builder (games/x2/convert/x2_effect_twin.h
 * names it for Episode II, games/x3/convert/x3_effect_twin.h uses it for Episode III). */
#ifndef ZOHAR_ZGC_EFFECT_TWIN_H
#define ZOHAR_ZGC_EFFECT_TWIN_H

#include "engine/zgc_texture_twin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

/* The flags of an image record that this converter gives (as Episode I's). */
const uint32_t kTextureImageEffectScript = 16, /* a pair that a script names */
    kTextureImageEffectName = 32;              /* the palette of the same name */

/* The first block of the texture area of the common package's list (list 0) and of the other
 * lists, as the game's mapper starts them (0xE0000 and 0xF0000 bytes, in blocks of 256). A picture
 * whose block lies past the 14 bits of a texture word cannot be named by one. */
const uint32_t kEffectCommonAreaBlock = 0x3800, kEffectListAreaBlock = 0x3C00;

/* A pair of chunk ids of one file. */
struct EffectPair {
    uint8_t image = 0, palette = 0;
    bool operator<(const EffectPair &o) const { return image != o.image ? image < o.image : palette < o.palette; }
    bool operator==(const EffectPair &o) const { return image == o.image && palette == o.palette; }
};

/* True when the bytes start with a chunk the game registers and the chunk walk ends on an end
 * chunk inside them. */
bool is_effect_file(const uint8_t *data, size_t size);

/* The key the run time finds the twin of an effect file by when it has the file's bytes and not
 * its path: FNV-1a of 64 bits over the bytes from the start of the file to the end of the last
 * chunk header that the chunk walk reads, without the data of the models and their texture
 * blocks, which the model library writes into (x2_effect_file_key). */
uint64_t effect_lookup_key(const uint8_t *data, size_t size);
/* "effect:<16 hexadecimal digits>". */
std::string effect_lookup_name(uint64_t lookup_key);

/* The pairs the scripts of a file name (rule 1). own are pairs of ids of this file's list, kept
 * when the file has an image and a palette of that depth with those ids. common are the pairs of
 * references with the bit 0x100, ids as they are: they select the common package. */
void effect_script_pairs(const uint8_t *data, size_t size, std::vector<EffectPair> &own,
                         std::vector<EffectPair> &common);

/* What became of the images of one effect file. */
struct EffectTwinReport {
    uint64_t chunks = 0; /* registered, up to 256 */
    uint64_t images = 0, palettes = 0;
    uint64_t pictures = 0;            /* windows of the twin */
    uint64_t images_from_scripts = 0; /* image chunks with a window of rule 1 */
    uint64_t images_from_names = 0;   /* of the others, those with a window of rule 2 */
    uint64_t images_guessed = 0;      /* of the others, those with windows of rule 3 */
    uint64_t pairs_refused = 0;       /* common pairs that name no image and palette of this file */
    uint64_t unreachable = 0;         /* windows past what a texture word can name */
    std::vector<std::string> failed;  /* image chunks without any window, each with its reason */
};

/* Builds the twin of an effect file. common holds the pairs that scripts of other files name for
 * the common package (empty for every other file). area_block is where the file's list starts.
 * A file without images gives no twin: the result is true and twin is empty. */
bool build_effect_twin(const uint8_t *data, size_t size, const std::vector<EffectPair> &common, uint32_t area_block,
                       std::vector<uint8_t> &twin, EffectTwinReport &report, std::string &error);

} // namespace zgc

#endif
