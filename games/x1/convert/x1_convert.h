/* Episode I converter: disc identification and the main pack. */
#ifndef ZOHAR_X1_CONVERT_H
#define ZOHAR_X1_CONVERT_H

#include "zohar/zd.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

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

} // namespace x1

#endif
