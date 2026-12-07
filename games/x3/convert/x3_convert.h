/* Episode III converter: disc identification and the data packs.
 *
 * The game came on two discs. Both hold the same program under the product code of each disc and
 * the same common archive group (number 0, the pieces with extensions 00 to 02). Disc 1 adds group
 * 1, the first half of the story (pieces 10 to 13), and disc 2 adds group 2, the second half
 * (pieces 20 to 23). The archive form is that of Episode II (zgc_archive.h, names as changes of the
 * name before). The converter writes one pack per group, so that each disc converts alone and in
 * any order:
 *
 *   main.zpk    group 0, from whichever disc is converted first. Its entries have tag 0.
 *   disc1.zpk   group 1, from disc 1. Its entries have tag 1.
 *   disc2.zpk   group 2, from disc 2. Its entries have tag 2.
 *
 * The bytes of every file are kept as the disc has them. The game unpacks its packed data itself
 * (the Xc container, x3_xc.h), so no file is expanded on the way into the packs. */
#ifndef ZOHAR_X3_CONVERT_H
#define ZOHAR_X3_CONVERT_H

#include "engine/zgc_archive.h"
#include "engine/zgc_release.h"
#include "zohar/zd.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace x3 {

/* Bumped when the converter's output changes for the same disc. */
const int kConverterVersion = 1;

/* The label of the program the module's code follows, which both discs of its release carry. */
extern const char kProgram[];

/* What a disc is (zgame.h describes the rules). */
struct DiscIdentity {
    std::string boot_file; /* the product code as the disc spells it */
    uint8_t boot_hash[16] = {};
    int story_group = 0;                /* 1 or 2: the story group this disc holds, which is its disc number */
    uint8_t directory_hash[2][16] = {}; /* of group 0 and of the story group */
    size_t file_count[2] = {};
    const zgc::Release *release = nullptr; /* the game's release the boot program names, null for none */
    bool supported = false;                /* the release runs the program the module's code follows */
    bool complete = false;  /* a release of the game whose archives open and parse, with the files the game needs */
    std::string missing;    /* when not complete: what is missing, one line each */
    std::string variant;    /* the catalog's name of the data, empty for untested data */
    std::string difference; /* for data without a variant: which hashes differ from the catalog's */
};

struct ConvertProgress {
    const char *stage;   /* "convert", "verify" or "twins" */
    const char *current; /* path being worked on */
    uint64_t files_done, files_total;
    uint64_t bytes_done, bytes_total;
};

struct ConvertOptions {
    std::string output_dir;
    int compression_level = 3;
    std::function<void(const ConvertProgress &)> progress; /* may be empty */
    std::function<bool()> stop_requested;                  /* may be empty: asked between files */
    uint64_t stop_after_files = 0;                         /* for tests: stop as if interrupted */
    bool skip_checks = false; /* convert a disc that is not complete, as far as its archives can be read */
};

struct ConvertReport {
    uint64_t files_written = 0; /* in this run */
    uint64_t files_resumed = 0; /* kept from an interrupted run */
    uint64_t bytes_in = 0, bytes_out = 0;
    std::vector<std::string> notes; /* what the conversion met that a disc of the catalog does not have */
    bool common_kept = false;       /* main.zpk was there already and was left as it is */
    std::string common_pack_path, story_pack_path;
    std::string error;
};

/* An entry of the catalog of known variants: the hashes of the boot program and of the archive
 * directories of the data a disc holds. The catalog names data and decides nothing else. */
struct Variant {
    const char *name;
    const char *boot_file;
    const char *boot_hash;
    int story_group;
    const char *directory_hash[2];
    size_t file_count[2];
};

std::string hash_text(const uint8_t hash[16]);
/* Opens archive group 0, 1 or 2 of a disc. Z_ERROR_NOT_FOUND when the disc does not hold it. */
int open_group(ZdDisc *disc, int group, zgc::ArchiveGroup &out);
/* Reads the boot program and the archive groups of a disc and fills out. Z_OK whenever the disc's
 * boot program could be read: a disc that is not complete says so in out. */
int identify(ZdDisc *disc, DiscIdentity &out);
/* The same against another catalog than the converter's own, for tests. */
int identify(ZdDisc *disc, DiscIdentity &out, const Variant *catalog, size_t count);
/* The file name of the pack of a group inside the game's data folder. */
const char *pack_name(int group);
/* Writes the packs of one disc into the output folder: the common pack unless a complete one
 * is there, and the pack of the disc's story group. Returns Z_ERROR_BUSY when cancelled or
 * stopped: the next call continues where this one stopped. */
int convert_disc(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report);

/* ---- The render pack ----
 *
 * render.zpk holds the twins, built from the common pack alone (every file that gets a twin is in
 * group 0). Its entries:
 *
 *   <32 hexadecimal digits>   a twin, named by its content key in lowercase (XXH3-128 of the
 *                             file's bytes as the pack stores them):
 *                             - the font files mnu\us\font0.bin and font1.bin: a font twin
 *                               (x3_font_twin.h)
 *                             - every picture sheet (.xtx): a texture set twin with the default
 *                               windows (engine/zgc_texture_twin.h)
 *                             - every set of a texture set (txy, the reader of Episode II,
 *                               x2_txy.h): a texture set twin with a window per texture, under the
 *                               key of the set (x2::txy_set_key over the bytes of the texture set).
 *                               The texture sets are the loose .txy files, the txy sections of the
 *                               Xc containers (.chr, .wpn, .map, .bin, the field maps unpacked
 *                               first) and those of the containers inside mdl\pac\items.chp
 *   twin:<game path>          the 16 bytes of the content key of the twin of that file. A set of
 *                             a texture file is <game path>#<set>, a set of the txy section of a
 *                             container <game path>|txy#<set>
 *   .manifest                 what the pack was built from
 */

struct RenderPackReport {
    uint64_t twins_written = 0;
    uint64_t fonts = 0;                                           /* font twins */
    uint64_t sheet_files = 0, sheet_twins = 0;                    /* .xtx files read, twins written */
    uint64_t texture_files = 0, texture_containers = 0;           /* loose .txy files, containers with a txy */
    uint64_t texture_embedded = 0;                                /* containers inside other files */
    uint64_t texture_sets_read = 0;                               /* sets read, the same set in several files each time */
    uint64_t texture_sets = 0, texture_images = 0;                /* sets with a twin, their windows */
    uint64_t texture_mipmapped = 0, texture_levels = 0;           /* windows with smaller levels, the levels */
    uint64_t failed = 0;                                          /* files or sets without a twin */
    uint64_t paths_written = 0;
    uint64_t sources_missing = 0;
    std::vector<std::string> notes; /* files that got no twin, with the reason */
    std::string pack_path;
    std::string error;
};

/* The identity of the render pack built from a common pack of this identity by this converter. */
void render_pack_identity(const uint8_t main_identity[16], uint8_t out[16]);
/* Writes render.zpk into the output folder from the common pack. */
int build_render_pack(const std::string &main_pack_path, const ConvertOptions &options, RenderPackReport &report);

} // namespace x3

/* The game's converter for the program (zgame.h): identification, conversion and the render pack
 * through the functions above. */
struct ZGameConverter;
extern "C" const ZGameConverter x3_game_converter;

#endif
