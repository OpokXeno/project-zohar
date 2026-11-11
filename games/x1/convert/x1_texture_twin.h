/* The texture set twin of Episode I: the pictures of a texture set, decoded for the renderer.
 *
 * A texture set is a list of uploads into the console's texture memory. It comes in two
 * forms: the texture set file ("XTX", see x1_xtx.h), whose uploads are all 32-bit rectangles,
 * and the set embedded in a model file, whose images are uploaded in their own pixel format.
 * What a picture looks like is decided by the code that draws from the memory: the base of
 * the window it samples, the buffer width, the pixel format, the rectangle inside the
 * texture that the wrap modes can reach and, for the indexed formats, the palette. A twin is
 * therefore built from a list of windows. The builder performs the uploads into the model of
 * the texture memory (x1_gsmem.h) and reads each window back in its format.
 *
 * Where the windows of a set come from (the render pack builder in x1_convert.cpp applies
 * these rules in this order):
 *
 *   1. A set listed in the table of x1_texture_twin.cpp gets exactly the windows of the
 *      table, in the table's order. These are sets drawn by ported 2D code, and each entry
 *      names the place in the game's code where its values come from.
 *      The sheets of the monitor units get the windows of monitor_sheet_windows the same
 *      way, by their path.
 *   2. A set that models are drawn with gets the distinct windows of the materials of those
 *      models (the main and the reflection window of every material), as far as the set's
 *      uploads cover them. They are stored sorted by base block, pixel format, buffer width,
 *      top edge, left edge, width, height and palette block, so the index of an image
 *      depends only on the set of windows and not on the order the models were read in.
 *   3. Any other set gets default windows (TextureSetSource::default_windows): the whole
 *      rectangle of every upload as 32-bit pixels, in upload order. When the set has
 *      palette uploads (16 x 16 for 256 colors, 8 x 2 for 16 colors), every other upload
 *      follows once per palette as the indexed sheet it would be: 8-bit indices with twice
 *      the width, height and buffer width for a 16 x 16 palette, 4-bit indices with twice
 *      the width and buffer width and four times the height for an 8 x 2 palette. Which of
 *      these readings is the right one is known only to the code that draws the set, so a
 *      later task picks by window values.
 *
 * Twin layout, version 1. All values little-endian.
 *
 *   +0   u32     magic "ZTX1"
 *   +4   u32     version
 *   +8   u8[16]  content key: XXH3-128, canonical form, of the whole texture set file, or of
 *                the bytes of an embedded set from its header to the end of its last image
 *                (embedded_set_span)
 *   +24  u32     size of the twin in bytes
 *   +28  u32     image count
 *   +32  image records, 48 bytes each:
 *          +0   u16  width in pixels
 *          +2   u16  height in pixels
 *          +4   u32  format of the stored pixels: always 3, RGBA with 4 bytes per pixel
 *          +8   u32  palette entries stored with the image: always 0
 *          +12  u32  flags: where the window comes from (kTextureImage values). Twins
 *                    written before the rules 2 and 3 existed have zero here
 *          +16  u64  offset of the pixels from the start of the twin
 *          +24  u64  offset of a palette: zero
 *        the window of the original texture memory that the image was read from, which is
 *        what identifies the image to the code that draws it:
 *          +32  u32  base of the window in blocks of 64 words, counted from the address the
 *                    set's first word is loaded to (the drawing code's base less the load
 *                    base of the set)
 *          +36  u16  buffer width in units of 64 pixels
 *          +38  u16  pixel format of the window, by the console's code: 0 for 32-bit pixels,
 *                    0x13 for 8-bit indices, 0x14 for 4-bit indices
 *          +40  u16  x of the window's left edge inside the texture
 *          +42  u16  y of its top edge
 *          +44  u32  base of the palette in blocks, counted like the window base, or
 *                    0xFFFFFFFF for a window without a palette
 *   pixels: per image width * height * 4 bytes, row by row from the top, in the order red,
 *           green, blue, alpha. Alpha is on the original scale, where 128 is opaque. Indexed
 *           windows are stored resolved through their palette.
 *
 * The run time finds an image by its window values, or by the index a model twin states
 * (x1_model_twin.h), and never looks at the original file's pixels.
 *
 * Effect files (.esd and .esp of data\simajiri, see the effect section below) get a twin of
 * the same layout. An effect file is a list of chunks, and its image and palette chunks are
 * indexed pictures and color tables that the game's image mapper sent to the texture memory
 * of the type list the file was registered in: every chunk at the block the list's running
 * address had reached. The builder repeats that bookkeeping from an address of zero,
 * performs the uploads in chunk order and reads one window per pair of an image and a
 * palette:
 *
 *   1. the pairs that the effect scripts name. A script refers to an image and to its
 *      palette by chunk id, each with bits that select the list: the list of the file the
 *      script is in, the common pack esp\default.esp, the field pack esp\cf_def.esp or the
 *      battle image, which is the script's own file. The pairs for the two packs come from
 *      the scripts of every effect file, so their twins need all files (the render pack
 *      builder collects them)
 *   2. an image and a palette of the same name ("name.bmp", "name.clt"), which is how the
 *      game's lookup by name pairs them
 *   3. an image that neither rule gave a palette is read once through every palette of its
 *      depth in the file, flagged as a guess
 *
 * The window base and the palette base of an image record are the blocks of the two chunks
 * counted from the start of the list's area, which is what the image mapper of the port
 * computes when it registers the file. The images are stored sorted like those of a model
 * set. */
#ifndef ZOHAR_X1_TEXTURE_TWIN_H
#define ZOHAR_X1_TEXTURE_TWIN_H

#include "x1_gsmem.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x1 {

const uint32_t kTextureTwinMagic = 0x3158545Au; /* "ZTX1" */
const uint32_t kTextureTwinVersion = 1;
const size_t kTextureTwinHeaderSize = 32;
const size_t kTextureTwinRecordSize = 48;
const uint32_t kTextureTwinFormatRgba = 3;
const uint32_t kTextureTwinNoPalette = 0xFFFFFFFFu;

/* The console's codes of the pixel formats a window can have. */
const uint32_t kPixelFormatCt32 = 0x00, kPixelFormatT8 = 0x13, kPixelFormatT4 = 0x14;

/* Where the window of an image comes from: the flags of an image record. */
const uint32_t kTextureImageFromTable = 1, /* the table of x1_texture_twin.cpp */
    kTextureImageFromModel = 2,            /* a material of a model drawn with the set */
    kTextureImageWholeUpload = 4,          /* a whole upload read as 32-bit pixels */
    kTextureImageIndexedGuess = 8,         /* an upload read as an indexed sheet through a palette upload */
    kTextureImageEffectScript = 16,        /* an effect image with the palette an effect script pairs it with */
    kTextureImageEffectName = 32;          /* an effect image with the palette of the same name */

/* One picture of a set, as the drawing code selects it. */
struct TextureWindow {
    uint32_t base_block;    /* from the set's load address, in blocks */
    uint32_t buffer_width;  /* in units of 64 pixels */
    uint32_t pixel_format;  /* kPixelFormat */
    uint32_t palette_block; /* kTextureTwinNoPalette for 32-bit windows */
    uint32_t x, y, width, height;
};
/* The order of the images of a twin built from model materials. */
bool texture_window_less(const TextureWindow &a, const TextureWindow &b);
bool texture_window_equal(const TextureWindow &a, const TextureWindow &b);
/* Sorts a list into that order and drops the repeats. */
void sort_texture_windows(std::vector<TextureWindow> &windows);
/* The place of a window in a sorted list, or -1. */
int64_t find_texture_window(const std::vector<TextureWindow> &sorted, const TextureWindow &window);

/* A file that gets a texture set twin, and its windows. */
struct TextureSetSpec {
    const char *path; /* game path */
    const TextureWindow *windows;
    size_t window_count;
};

/* The table of the sets with a twin. */
const TextureSetSpec *texture_set_specs(size_t &count);
/* The entry of a game path, or null. */
const TextureSetSpec *find_texture_set_spec(const char *path);
/* The windows of a page of a design sketch of the Network Casino's data viewer
 * (data\tanaka\NN_Y1.xtx to NN_W4.xtx, NN from 01 to 30), or null for another path. The 92
 * pages share one entry, which is not part of the table. */
const TextureSetSpec *casino_sketch_spec(const char *path);


/* A twin read back. The pointers reach into the twin's bytes. */
struct TextureTwinImage {
    uint32_t width = 0, height = 0;
    uint32_t flags = 0; /* kTextureImage */
    TextureWindow window = {};
    const uint8_t *rgba = nullptr;
};
struct TextureTwinView {
    uint32_t version = 0;
    uint8_t content_key[16] = {};
    std::vector<TextureTwinImage> images;
};

/* ---- Effect files ----
 *
 * The chunk header, 64 bytes, little-endian: +0 u32 size of the chunk with the header, +4
 * u32 texture memory the chunk reserves, +8 s16 kind, +10 u16 id in the low byte, +12 s16
 * width, +14 u16 height, +16 s16 bits per pixel, +20 name. The data follows the header.
 * Kinds: 0 ends the file, 1 is the file header (stepped over by 64 bytes), 3 a palette, 4
 * and 7 an image, 5 an effect script table, 6 and 9 a model and its texture set, 10 a whole
 * effect file with one script. */
const uint32_t kEffectChunkEnd = 0, kEffectChunkFile = 1, kEffectChunkPalette = 3, kEffectChunkImage = 4,
               kEffectChunkScript = 5, kEffectChunkModel = 6, kEffectChunkPackImage = 7, kEffectChunkTextures = 9,
               kEffectChunkEmbedded = 10;
const size_t kEffectChunkHeader = 0x40;
/* The entries one type list of the image mapper holds. Chunks past them are not registered. */
const size_t kEffectListEntries = 256;

/* An image or a palette chunk of an effect file as the image mapper registers it. */
struct EffectEntry {
    uint32_t kind = 0;         /* kEffectChunkImage (also for kind 7) or kEffectChunkPalette */
    uint32_t id = 0;           /* the low byte of the chunk's id field */
    uint32_t chunk_offset = 0; /* of the chunk header in the file */
    uint32_t block = 0;        /* where the chunk is uploaded, in blocks from the start of the list's area */
    uint32_t buffer_width = 0; /* of the upload and of the window, in units of 64 pixels */
    uint32_t width = 0, height = 0, bits = 0;
    std::string name;
    std::string problem; /* why the chunk was not uploaded, empty when it was */
};

/* The list a reference of an effect script selects, by the bits above its id. */
enum EffectList {
    kEffectListOwn,    /* the list of the file the script is in */
    kEffectListCommon, /* list 0, esp\default.esp */
    kEffectListField,  /* list 15, esp\cf_def.esp */
    kEffectListBattle  /* list 14, the battle image: the effect's own file */
};
EffectList effect_reference_list(uint32_t reference);

/* A pair of an image reference and a palette reference as an effect script holds them. */
struct EffectReference {
    uint16_t image = 0, palette = 0;
};
/* A pair of chunk ids of one file. */
struct EffectPair {
    uint8_t image = 0, palette = 0;
};

/* True when the bytes start with a file header chunk and the chunk walk ends on an end
 * chunk inside them. */
bool is_effect_file(const uint8_t *data, size_t size);
/* The image references of every script table of the file, with the palette reference each
 * is paired with: the image animation records of the emitters that the schedulers of the
 * script program reach, the image pairs of its alter events and of its missile blocks.
 * Empty references are left out, and so are references to models (bit 0x2000) unless
 * with_models is set. For a model the second reference is the texture set the particle
 * binds (sef.c sefAnalyzeAnim, sv_get_image_item.c x1_svDrawModel). */
void effect_script_references(const uint8_t *data, size_t size, std::vector<EffectReference> &references,
                              bool with_models = false);

/* A chunk of an effect file as the image mapper registers it: every chunk of the walk takes
 * one entry of the type list, up to kEffectListEntries, and a reference finds the first
 * entry whose chunk id equals its low byte (svGetImageListItemSub). */
struct EffectChunkEntry {
    uint32_t kind = 0, id = 0, offset = 0;
};
void effect_registered_chunks(const uint8_t *data, size_t size, std::vector<EffectChunkEntry> &entries);
/* The entry a reference's low byte finds in a list, or null. */
const EffectChunkEntry *effect_find_entry(const std::vector<EffectChunkEntry> &entries, uint32_t reference);

/* The key the run time finds the twin of an effect file by when it has the file's bytes
 * and not its path: FNV-1a of 64 bits over the bytes from the start of the file to the end
 * of the last chunk header that the chunk walk reads. The render pack has an entry
 * "twin:effect:<16 hexadecimal digits>" with the content key of the twin. */
uint64_t effect_lookup_key(const uint8_t *data, size_t size);
std::string effect_lookup_name(uint64_t lookup_key);

/* A model chunk (a .lex) or a texture set chunk (a .xtx) of an effect file. The game draws
 * the model of a model particle from the chunk's data in place and gives it the set of
 * another chunk as its texture set (sv_get_image_item.c, svAddModel and svDrawModel). */
struct EffectModelChunk {
    uint32_t kind = 0;        /* kEffectChunkModel or kEffectChunkTextures */
    uint32_t offset = 0;      /* of the chunk header in the file */
    uint32_t data_bytes = 0;  /* of the data behind the header */
    std::string name;         /* the chunk's name, such as "de_wak01.lex" */
};
/* The model and texture set chunks of an effect file, in the order of the chunk walk. */
void effect_model_chunks(const uint8_t *data, size_t size, std::vector<EffectModelChunk> &chunks);
/* The pack path the run time knows a chunk of an effect file by:
 * "effect:<16 hexadecimal digits of the file's lookup key>#<offset of the chunk header>". */
std::string effect_chunk_path(uint64_t lookup_key, uint32_t offset);

/* What became of the images of one effect file. */
struct EffectTwinReport {
    uint64_t images = 0, palettes = 0;
    uint64_t images_from_scripts = 0; /* image chunks with a window of rule 1 */
    uint64_t images_from_names = 0;   /* of the others, those with a window of rule 2 */
    uint64_t images_guessed = 0;      /* of the others, those with windows of rule 3 */
    uint64_t pairs_refused = 0;       /* pairs that name a chunk the file does not have as that kind or depth */
    std::vector<std::string> failed;  /* image chunks without any window, each with its reason */
};

/* A texture set with its uploads performed: the state of the texture memory after the set
 * was sent, and which blocks of the memory the set wrote. */
class TextureSetSource {
  public:
    struct Upload {
        uint32_t block;        /* destination, in blocks from the set's load address */
        uint32_t buffer_width; /* in units of 64 pixels */
        uint32_t width, height;
        uint32_t pixel_format; /* the format the upload was sent in */
    };
    /* A texture set file. */
    bool load_xtx(const uint8_t *data, size_t size, std::string &error);
    /* An embedded set: the bytes embedded_set_span gives. Its images are written in their
     * own format, 8-bit indices or 32-bit pixels, at their block. */
    bool load_embedded(const uint8_t *set, size_t size, std::string &error);
    /* An effect file: its image chunks are written as indices of their depth and its
     * palette chunks as 32-bit rectangles, each at the block the image mapper gave it. An
     * image or a palette that cannot be written is listed with its reason and left out. */
    bool load_effect(const uint8_t *data, size_t size, std::string &error);
    const std::vector<EffectEntry> &effect_entries() const { return effect_entries_; }
    const uint8_t *content_key() const { return key_; }
    const std::vector<Upload> &uploads() const { return uploads_; }
    /* True when every block that the window and its palette read was written by the set. */
    bool covers(const TextureWindow &window) const;
    /* Reads a window into width * height * 4 bytes R, G, B, A with alpha on the original
     * scale. False when the window has values out of range or reaches outside the memory. */
    bool decode(const TextureWindow &window, uint8_t *rgba) const;
    /* The windows of a set that no drawing code is known for (rule 3 above), with the flags
     * of each. */
    void default_windows(std::vector<TextureWindow> &windows, std::vector<uint32_t> &flags) const;

  private:
    void mark(uint32_t word);
    TextureMemory memory_;
    std::vector<uint8_t> written_; /* one per block */
    std::vector<Upload> uploads_;
    std::vector<EffectEntry> effect_entries_;
    uint8_t key_[16] = {};
};

/* The sheets of the monitor units, data\texture\fmNNNN.xtx (src/main/unit6003.c).
 *
 * Such a set is one upload of 256 by 256 32-bit pixels that the monitor reads as a sheet of
 * 512 by 448 8-bit texels from the set's first block with a buffer width of 8, through one
 * of 32 palettes that lie behind the sheet in the same upload: frame n of the monitor uses
 * the palette at block 0x380 plus entry n of the unit's table clut_1 and the cell n of the
 * sheet, whose size the scene script gives. The windows are one per palette that holds a
 * color: the cell of the default size (128 by 112, four across) when the set has 12 or more
 * such palettes, which is the default grid's count of frames, and the whole sheet otherwise
 * (the scripts give those sheets one or a few large frames). False, with no windows, when
 * path is not such a sheet or none of its palettes holds a color. */
bool monitor_sheet_windows(const TextureSetSource &source, const char *path, std::vector<TextureWindow> &windows);

/* Finds the embedded texture set of a model file: where it starts and how many bytes its
 * header, image table and images take, without the padding behind them. False when the
 * model has none or it does not fit the file. */
bool embedded_set_span(const uint8_t *model, size_t size, size_t &offset, size_t &length);

/* Builds a twin from a loaded set and its windows. flags may be null (all zero). Fails when
 * a window has values out of range or reaches outside the texture memory. */
bool build_texture_twin(const TextureSetSource &source, const TextureWindow *windows, const uint32_t *flags,
                        size_t window_count, std::vector<uint8_t> &twin, std::string &error);

/* Builds the twin of a texture set file from its windows. The content key is computed from
 * the bytes given. Fails when the file is not a texture set or a window reaches outside the
 * texture memory. */
bool build_texture_twin(const uint8_t *data, size_t size, const TextureWindow *windows, size_t window_count,
                        std::vector<uint8_t> &twin, std::string &error);

/* The windows of a loaded effect file by the three rules of the top of this file, sorted,
 * with the flags of each. pairs are the id pairs of rule 1. */
void effect_windows(const TextureSetSource &source, const std::vector<EffectPair> &pairs,
                    std::vector<TextureWindow> &windows, std::vector<uint32_t> &flags, EffectTwinReport &report);
/* Builds the twin of an effect file. pairs holds the pairs that scripts of other files name
 * (for the two shared packs): the pairs of the file's own scripts are added to them. A file
 * without images gives no twin: the result is true and twin is empty. */
bool build_effect_twin(const uint8_t *data, size_t size, const std::vector<EffectPair> &pairs,
                       std::vector<uint8_t> &twin, EffectTwinReport &report, std::string &error);
/* The id pairs of rule 1 that the scripts of a file give to its own list (the references
 * that select the script's file or the battle image). */
void effect_own_pairs(const uint8_t *data, size_t size, std::vector<EffectPair> &pairs);

/* Checks a twin and gives access to its images. */
bool parse_texture_twin(const uint8_t *twin, size_t size, TextureTwinView &view, std::string &error);

} // namespace x1

#endif
