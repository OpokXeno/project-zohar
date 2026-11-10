/* Episode I converter: disc identification, the main pack and the render pack. */
#ifndef ZOHAR_X1_CONVERT_H
#define ZOHAR_X1_CONVERT_H

#include "zohar/zd.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace x1 {

/* Bumped when the converter's output changes for the same disc. */
const int kConverterVersion = 1;

struct DiscIdentity {
    std::string boot_file; /* the product code as the disc spells it */
    uint8_t boot_hash[16] = {};
    uint8_t directory_hash[3][16] = {};
    size_t file_count[3] = {};
    bool known = false;     /* matches a data set the project knows */
    std::string data_set;   /* its label, for example "SLUS-20469" */
    std::string difference; /* for an unknown disc: which hashes differ */
};

struct ConvertProgress {
    const char *stage;   /* "convert" or "verify" */
    const char *current; /* path being worked on */
    uint64_t files_done, files_total;
    uint64_t bytes_done, bytes_total;
};

struct ConvertOptions {
    std::string output_dir;
    int compression_level = 3;
    std::function<void(const ConvertProgress &)> progress; /* may be empty */
    const std::atomic<bool> *cancel = nullptr;             /* checked between files */
    uint64_t stop_after_files = 0;                         /* for tests: stop as if interrupted */
    bool allow_unknown_disc = false;
};

struct ConvertReport {
    uint64_t files_written = 0;  /* in this run */
    uint64_t files_resumed = 0;  /* kept from an interrupted run */
    uint64_t files_expanded = 0; /* packed files that were expanded */
    uint64_t bytes_in = 0, bytes_out = 0;
    std::string pack_path;
    std::string error;
};

std::string hash_text(const uint8_t hash[16]);
int identify(ZdDisc *disc, DiscIdentity &out);
/* Writes main.zpk into the output folder. Returns Z_ERROR_BUSY when cancelled or stopped:
 * the next call continues where this one stopped. */
int convert_main_pack(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report);
/* Re-reads every entry of a pack and checks its content hash and the manifest's entry count. */
int verify_pack(const std::string &pack_path, const ConvertOptions &options, std::string &error);

/* ---- The render pack ----
 *
 * render.zpk holds the twins: what the converter decodes offline from the files whose pixels
 * or geometry are arranged for the console's hardware. It is built from the main pack alone,
 * so a change of a twin format rebuilds it without reading the disc again. Its entries:
 *
 *   <32 hexadecimal digits>   a twin, named by its content key in lowercase: XXH3-128 of the
 *                             original file's bytes as the main pack stores them (expanded).
 *                             Font files get a font twin (x1_font_twin.h), the standalone
 *                             texture sets listed in x1_texture_twin.cpp a texture set twin
 *   twin:<game path>          the 16 bytes of the content key of the twin of that file, for
 *                             code that knows a path before it has the file's bytes
 *   .manifest                 text: what built the pack and from which main pack
 *
 * Every entry has tag 0, because the file system reads the tag as the disc an entry belongs
 * to. Two files with the same bytes share one twin. */
const char *const kTwinPathPrefix = "twin:";

struct RenderPackReport {
    uint64_t twins_written = 0;        /* twin entries */
    uint64_t paths_written = 0;        /* twin:<path> entries */
    uint64_t sources_missing = 0;      /* font files the main pack does not have */
    uint64_t texture_sets_missing = 0; /* texture sets with a twin that the main pack does not have */
    std::vector<std::string> notes;    /* files that were skipped, each with its reason */
    std::string pack_path;
    std::string error;
};

/* The lowercase hexadecimal name of a twin. */
std::string twin_entry_name(const uint8_t key[16]);
/* Writes render.zpk into the output folder from the entries of a main pack ("rebuild twins").
 * A file that should have a twin and cannot be decoded is noted and skipped. */
int build_render_pack(const std::string &main_pack_path, const ConvertOptions &options, RenderPackReport &report);

} // namespace x1

#endif
