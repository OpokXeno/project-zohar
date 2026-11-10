/* zconv: the command-line converter. */
#include "zohar/zd.h"
#include "zohar/zlog.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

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

static int usage() {
    std::fprintf(stderr, "usage:\n"
                         "  zconv info <disc>            identify a disc image or folder\n"
                         "  zconv ls <disc> [directory]  list a directory of the disc\n"
                         "  zconv hash <disc> <file>     print the content hash of a file of the disc\n");
    return 2;
}

int main(int argc, char **argv) {
    zlog_add_console_sink();
    if (argc >= 3 && !std::strcmp(argv[1], "info"))
        return cmd_info(argv[2]);
    if (argc >= 3 && !std::strcmp(argv[1], "ls"))
        return cmd_ls(argv[2], argc >= 4 ? argv[3] : "");
    if (argc >= 4 && !std::strcmp(argv[1], "hash"))
        return cmd_hash(argv[2], argv[3]);
    return usage();
}
