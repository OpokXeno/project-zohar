/* zconv: the command-line converter. */
#include "x1_archive.h"
#include "x1_convert.h"
#include "x1_gsmem.h"
#include "x1_xtx.h"
#include "zohar/zd.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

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

/* Reads a texture set from a pack. */
static bool load_xtx(const char *pack_path, const char *key, x1::XtxFile &xtx) {
    int error = 0;
    ZpkPack *pack = zpk_open(pack_path, &error);
    if (!pack) {
        std::fprintf(stderr, "zconv: cannot open the pack '%s' (%d)\n", pack_path, error);
        return false;
    }
    bool ok = false;
    int64_t index = zpk_find(pack, key, 0);
    ZpkEntryInfo info;
    if (index < 0 || zpk_entry_info(pack, static_cast<uint64_t>(index), &info) != Z_OK) {
        std::fprintf(stderr, "zconv: the pack has no entry '%s'\n", key);
    } else if (info.size > (64u << 20)) {
        std::fprintf(stderr, "zconv: '%s' is too large for a texture set\n", key);
    } else {
        std::vector<uint8_t> data(static_cast<size_t>(info.size));
        if (zpk_read(pack, static_cast<uint64_t>(index), 0, data.data(), data.size()) != Z_OK)
            std::fprintf(stderr, "zconv: cannot read '%s'\n", key);
        else if (!xtx.parse(data.data(), data.size()))
            std::fprintf(stderr, "zconv: '%s': %s\n", key, xtx.error().c_str());
        else
            ok = true;
    }
    zpk_close(pack);
    return ok;
}

static int cmd_xtxinfo(const char *pack_path, const char *key) {
    x1::XtxFile xtx;
    if (!load_xtx(pack_path, key, xtx))
        return 1;
    std::printf("%zu rectangles\n", xtx.rects().size());
    std::printf("  #  width height  bw   vram words  block   quadwords   data at\n");
    for (size_t i = 0; i < xtx.rects().size(); i++) {
        const x1::XtxRect &r = xtx.rects()[i];
        std::printf("%3zu  %5u %6u %3u%s %12u %6u %11u  0x%07x\n", i, r.width, r.height, r.buffer_width,
                    r.stored_buffer_width ? " " : "*", r.vram_offset, r.vram_offset / 64, r.data_quadwords,
                    r.data_offset);
    }
    return 0;
}

static int cmd_texture(int argc, char **argv) {
    const char *pack_path = argv[2], *key = argv[3], *out_path = argv[4];
    long psm = 8, tbp = 0, tbw = -1, w = 0, h = 0, x = 0, y = 0, cbp = -1;
    for (int i = 5; i < argc; i++) {
        struct {
            const char *name;
            long *value;
        } const options[] = {{"--psm", &psm}, {"--tbp", &tbp}, {"--tbw", &tbw}, {"--w", &w},
                             {"--h", &h},     {"--x", &x},     {"--y", &y},     {"--cbp", &cbp}};
        bool known = false;
        for (const auto &o : options) {
            if (!std::strcmp(argv[i], o.name) && i + 1 < argc) {
                *o.value = std::strtol(argv[++i], nullptr, 0);
                known = true;
                break;
            }
        }
        if (!known) {
            std::fprintf(stderr, "zconv: unknown or incomplete option '%s'\n", argv[i]);
            return 2;
        }
    }
    if ((psm != 8 && psm != 4 && psm != 32) || tbp < 0 || tbw < 1 || tbw > 64 || w < 1 || h < 1 || w > 4096 ||
        h > 4096 || x < 0 || y < 0 || x > 4096 || y > 4096) {
        std::fprintf(stderr, "zconv: texture needs --psm 8, 4 or 32, --tbw, --w and --h within range\n");
        return 2;
    }
    if (psm != 32 && cbp < 0)
        std::fprintf(stderr, "zconv: no --cbp given, the indices are written as grey levels\n");
    x1::XtxFile xtx;
    if (!load_xtx(pack_path, key, xtx))
        return 1;
    x1::TextureMemory memory;
    if (!xtx.load_into(memory))
        std::fprintf(stderr, "zconv: a rectangle reaches outside the texture area\n");

    size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<uint8_t> rgba(count * 4);
    uint32_t ux = static_cast<uint32_t>(x), uy = static_cast<uint32_t>(y);
    uint32_t uw = static_cast<uint32_t>(w), uh = static_cast<uint32_t>(h);
    uint32_t base = static_cast<uint32_t>(tbp), width = static_cast<uint32_t>(tbw);
    bool inside = true;
    if (psm == 32) {
        std::vector<uint32_t> pixels(count);
        inside = memory.read_ct32(base, width, ux, uy, uw, uh, pixels.data());
        x1::decode_ct32(pixels.data(), count, rgba.data());
    } else {
        std::vector<uint8_t> indices(count);
        inside = psm == 8 ? memory.read_t8(base, width, ux, uy, uw, uh, indices.data())
                          : memory.read_t4(base, width, ux, uy, uw, uh, indices.data());
        uint32_t palette[256];
        if (cbp >= 0) {
            inside &= memory.read_palette(static_cast<uint32_t>(cbp), psm == 4, palette);
        } else {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t level = psm == 4 ? (i & 15) * 17 : i;
                palette[i] = 0x80000000u | level * 0x010101u;
            }
        }
        x1::decode_indexed(indices.data(), count, palette, rgba.data());
    }
    if (!inside)
        std::fprintf(stderr, "zconv: part of the window is outside the texture area and reads as zero\n");
    x1::alpha_to_full_scale(rgba.data(), count);
    if (!stbi_write_png(out_path, static_cast<int>(w), static_cast<int>(h), 4, rgba.data(), static_cast<int>(w) * 4)) {
        std::fprintf(stderr, "zconv: cannot write '%s'\n", out_path);
        return 1;
    }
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
                         "  zconv hash <disc> <file>     print the content hash of a file of the disc\n"
                         "  zconv xtxinfo <pack> <key>   print the upload rectangles of a texture set\n"
                         "  zconv texture <pack> <key> <out.png> --psm 8|4|32 --tbp <block> --tbw <units>\n"
                         "        --w <pixels> --h <pixels> [--x <px> --y <px>] [--cbp <block>]\n"
                         "                               read a window of a texture set into a picture\n");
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
    if (argc >= 4 && !std::strcmp(argv[1], "xtxinfo"))
        return cmd_xtxinfo(argv[2], argv[3]);
    if (argc >= 5 && !std::strcmp(argv[1], "texture"))
        return cmd_texture(argc, argv);
    return usage();
}
