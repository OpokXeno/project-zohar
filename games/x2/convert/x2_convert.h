/* Episode II converter: disc identification and the data packs.
 *
 * The game came on two discs. Both hold the same programs and the same common archive group
 * (number 0). Disc 1 adds group 1, the first half of the story, and disc 2 adds group 2, the
 * second half. The converter writes one pack per group, so that each disc is converted on its
 * own and in any order:
 *
 *   main.zpk    group 0, from whichever disc is converted first. Its entries have tag 0.
 *   disc1.zpk   group 1, from disc 1. Its entries have tag 1.
 *   disc2.zpk   group 2, from disc 2. Its entries have tag 2.
 *
 * The tag is the disc number the file system selects (zfs_set_disc), so the files of the
 * other half of the story are not found until the game changes the disc, as on the console. */
#ifndef ZOHAR_X2_CONVERT_H
#define ZOHAR_X2_CONVERT_H

#include "engine/zgc_archive.h"
#include "zohar/zd.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace x2 {

/* Bumped when the converter's output changes for the same disc. */
const int kConverterVersion = 1;

struct DiscIdentity {
    std::string boot_file; /* the product code as the disc spells it */
    uint8_t boot_hash[16] = {};
    int story_group = 0;                 /* 1 or 2: the story group this disc holds, which is its disc number */
    uint8_t directory_hash[2][16] = {}; /* of group 0 and of the story group */
    size_t file_count[2] = {};
    bool known = false;     /* matches a data set the project knows */
    std::string data_set;   /* its label, for example "SLUS-20892" */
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
    bool common_kept = false;    /* main.zpk was there already and was left as it is */
    std::string common_pack_path, story_pack_path;
    std::string error;
};

std::string hash_text(const uint8_t hash[16]);
/* Opens archive group 0, 1 or 2 of a disc. Z_ERROR_NOT_FOUND when the disc does not hold it. */
int open_group(ZdDisc *disc, int group, zgc::ArchiveGroup &out);
int identify(ZdDisc *disc, DiscIdentity &out);
/* The file name of the pack of a group inside the game's data folder. */
const char *pack_name(int group);
/* Writes the packs of one disc into the output folder: the common pack unless a complete one
 * is there, and the pack of the disc's story group. Returns Z_ERROR_BUSY when cancelled or
 * stopped: the next call continues where this one stopped. */
int convert_disc(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report);

} // namespace x2

#endif
