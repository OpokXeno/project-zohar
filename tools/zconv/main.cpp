/* zconv: the command-line converter. */
#include "x1_archive.h"
#include "x1_convert.h"
#include "zohar/zd.h"
#include "zohar/zlog.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <string>

static const char *const kKinds[] = {"ISO image", "folder", "CHD image", "CSO image", "ZSO image"};

static void print_entry(void *, const char *name, const ZdExtent *extent) {
    if (extent->is_directory)
        std::printf("  %-28s <dir>\n", name);
    else
        std::printf("  %-28s %12" PRIu64 "\n", name, extent->size);
}

static ZdDisc *open_disc(const char *path) {
    int error = 0;
    ZdDisc *disc = zd_open(path, &error);
    if (!disc)
        std::fprintf(stderr, "zconv: cannot open '%s' (%s)\n", path,
                     error == Z_ERROR_NOT_FOUND ? "not found" : "not a disc image this tool reads");
    return disc;
}

static int cmd_info(const char *path) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    ZdDiscInfo info;
    zd_info(disc, &info);
    std::printf("source:     %s\n", kKinds[info.kind]);
    std::printf("volume id:  %s\n", info.volume_id);
    std::printf("boot file:  %s\n", info.boot_file[0] ? info.boot_file : "(none)");
    if (info.kind != ZD_KIND_FOLDER) {
        std::printf("sectors:    %" PRIu64 " (%.2f GiB)\n", info.sector_count,
                    static_cast<double>(info.sector_count) * ZD_SECTOR_SIZE / (1024.0 * 1024.0 * 1024.0));
        std::printf("layers:     %d", info.layer_count);
        if (info.layer_count == 2)
            std::printf(" (second layer starts at sector %" PRIu64 ")", info.layer_break);
        std::printf("\n");
    }
    if (info.boot_file[0]) {
        uint8_t hash[16];
        if (zd_hash_file(disc, info.boot_file, hash) == Z_OK) {
            std::printf("boot hash:  ");
            for (int i = 0; i < 16; i++)
                std::printf("%02x", hash[i]);
            std::printf("\n");
        }
    }
    zd_close(disc);
    return 0;
}

static int cmd_ls(const char *path, const char *dir) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    int result = zd_list(disc, dir, print_entry, nullptr);
    if (result != Z_OK)
        std::fprintf(stderr, "zconv: no directory '%s'\n", dir);
    zd_close(disc);
    return result == Z_OK ? 0 : 1;
}

static int cmd_hash(const char *path, const char *file) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    uint8_t hash[16];
    int result = zd_hash_file(disc, file, hash);
    if (result == Z_OK) {
        for (int i = 0; i < 16; i++)
            std::printf("%02x", hash[i]);
        std::printf("  %s\n", file);
    } else {
        std::fprintf(stderr, "zconv: cannot read '%s'\n", file);
    }
    zd_close(disc);
    return result == Z_OK ? 0 : 1;
}

static int cmd_list(const char *path, bool totals_only) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    int status = 0;
    for (int group = 0; group < 3; group++) {
        x1::ArchiveGroup archive;
        int result = archive.open(disc, group);
        if (result != Z_OK) {
            std::fprintf(stderr, "zconv: archive group %d0 cannot be read (%d)\n", group, result);
            status = 1;
            continue;
        }
        uint64_t stored = 0, unpacked = 0;
        size_t packed = 0;
        for (const x1::ArchiveFile &f : archive.files()) {
            stored += f.stored_size;
            unpacked += f.unpacked_size;
            packed += f.packed;
            if (!totals_only)
                std::printf("%d0 %8u %10u %10u %c %s\n", group, f.sector, f.stored_size, f.unpacked_size,
                            f.packed ? 'P' : '-', f.path.c_str());
        }
        std::printf("group %d0: %zu files, %zu packed, %" PRIu64 " bytes stored, %" PRIu64
                    " bytes unpacked, %u directory sectors\n",
                    group, archive.files().size(), packed, stored, unpacked, archive.directory_sectors());
    }
    zd_close(disc);
    return status;
}

static void print_identity(const x1::DiscIdentity &id) {
    std::printf("boot file:        %s\n", id.boot_file.c_str());
    std::printf("boot hash:        %s\n", x1::hash_text(id.boot_hash).c_str());
    for (int g = 0; g < 3; g++)
        std::printf("directory %d0:     %s (%zu files)\n", g, x1::hash_text(id.directory_hash[g]).c_str(),
                    id.file_count[g]);
    if (id.known)
        std::printf("data set:         %s\n", id.data_set.c_str());
    else
        std::printf("data set:         unknown\n%s", id.difference.c_str());
}

static void print_progress(const x1::ConvertProgress &p) {
    static uint64_t last_percent = 101;
    uint64_t percent = p.bytes_total ? p.bytes_done * 100 / p.bytes_total : 0;
    if (percent != last_percent) {
        last_percent = percent;
        std::fprintf(stderr, "\r%s %3llu%% (%llu of %llu files)", p.stage, static_cast<unsigned long long>(percent),
                     static_cast<unsigned long long>(p.files_done), static_cast<unsigned long long>(p.files_total));
        if (percent == 100)
            std::fprintf(stderr, "\n");
    }
}

static int cmd_identify(const char *path) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    x1::DiscIdentity id;
    int result = x1::identify(disc, id);
    if (result == Z_OK)
        print_identity(id);
    else
        std::fprintf(stderr, "zconv: this is not a disc of a game the converter knows\n");
    zd_close(disc);
    return result == Z_OK && id.known ? 0 : 1;
}

static int cmd_convert(const char *path, const char *output, bool allow_unknown) {
    ZdDisc *disc = open_disc(path);
    if (!disc)
        return 1;
    x1::ConvertOptions options;
    options.output_dir = output;
    options.progress = print_progress;
    options.allow_unknown_disc = allow_unknown;
    x1::ConvertReport report;
    int result = x1::convert_main_pack(disc, options, report);
    zd_close(disc);
    if (result != Z_OK) {
        std::fprintf(stderr, "\nzconv: %s\n", report.error.c_str());
        return 1;
    }
    std::printf("written: %llu files (%llu kept from an earlier run), %llu expanded\n",
                static_cast<unsigned long long>(report.files_written),
                static_cast<unsigned long long>(report.files_resumed),
                static_cast<unsigned long long>(report.files_expanded));
    std::string error;
    result = x1::verify_pack(report.pack_path, options, error);
    if (result != Z_OK) {
        std::fprintf(stderr, "\nzconv: verification failed: %s\n", error.c_str());
        return 1;
    }
    std::printf("verified: %s\n", report.pack_path.c_str());
    return 0;
}

static int cmd_verify(const char *pack_path) {
    x1::ConvertOptions options;
    options.progress = print_progress;
    std::string error;
    int result = x1::verify_pack(pack_path, options, error);
    if (result != Z_OK) {
        std::fprintf(stderr, "\nzconv: verification failed: %s\n", error.c_str());
        return 1;
    }
    std::printf("verified: %s\n", pack_path);
    return 0;
}

static int usage() {
    std::fprintf(stderr, "usage:\n"
                         "  zconv info <disc>            identify a disc image or folder\n"
                         "  zconv ls <disc> [directory]  list a directory of the disc\n"
                         "  zconv list <disc> [--totals] list the files of the three archive groups\n"
                         "  zconv identify <disc>        say which data set a disc is\n"
                         "  zconv convert <disc> <folder> [--unknown-disc]  write and verify the main pack\n"
                         "  zconv verify <pack>          re-read every entry of a pack\n"
                         "  zconv hash <disc> <file>     print the content hash of a file of the disc\n");
    return 2;
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    if (argc >= 3 && !std::strcmp(argv[1], "info"))
        return cmd_info(argv[2]);
    if (argc >= 3 && !std::strcmp(argv[1], "ls"))
        return cmd_ls(argv[2], argc >= 4 ? argv[3] : "");
    if (argc >= 3 && !std::strcmp(argv[1], "list"))
        return cmd_list(argv[2], argc >= 4 && !std::strcmp(argv[3], "--totals"));
    if (argc >= 3 && !std::strcmp(argv[1], "identify"))
        return cmd_identify(argv[2]);
    if (argc >= 4 && !std::strcmp(argv[1], "convert"))
        return cmd_convert(argv[2], argv[3], argc >= 5 && !std::strcmp(argv[4], "--unknown-disc"));
    if (argc >= 3 && !std::strcmp(argv[1], "verify"))
        return cmd_verify(argv[2]);
    if (argc >= 4 && !std::strcmp(argv[1], "hash"))
        return cmd_hash(argv[2], argv[3]);
    return usage();
}
