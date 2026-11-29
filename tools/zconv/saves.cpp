/* zconv saves: the console's memory card saves and the port's save slots. */
#include "saves.h"

#include "x1_save_card.h"
#include "zohar/zp.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

namespace {

const char *const kFormats[] = {
    "unknown",  "card image with spare areas", "card image without spare areas", "folder card", ".psu file",
    ".max file"};

const char *format_name(int format) {
    return format >= 0 && format <= ZSV_CARD_MAX ? kFormats[format] : kFormats[0];
}

const char *result_text(int result) {
    switch (result) {
    case Z_OK: return "imported";
    case Z_ERROR_BUSY: return "not imported: the slot holds a save (use --overwrite)";
    case Z_ERROR_FORMAT: return "not imported: no save block of this game's size and version";
    case Z_ERROR_CORRUPT: return "not imported: the save block is damaged (checksum or card error)";
    case Z_ERROR_IO: return "not imported: the slot could not be written";
    default: return "not imported";
    }
}

/* A time of the clock in UTC, false when the system cannot express it. */
bool utc_time(std::time_t t, std::tm *out) {
#ifdef _WIN32
    return gmtime_s(out, &t) == 0;
#else
    return gmtime_r(&t, out) != nullptr;
#endif
}

std::string time_text(const ZsvCardTime &t) {
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.month, t.day, t.hour, t.minute,
                  t.second);
    return text;
}

struct Options {
    std::string game, data_dir, pack;
    bool overwrite = false;
    std::vector<const char *> positional;
};

bool parse(int argc, char **argv, int first, Options &o) {
    for (int i = first; i < argc; i++) {
        auto value = [&](std::string &out) {
            if (i + 1 >= argc)
                return false;
            out = argv[++i];
            return true;
        };
        if (!std::strcmp(argv[i], "--game")) {
            if (!value(o.game))
                return false;
        } else if (!std::strcmp(argv[i], "--data-dir")) {
            if (!value(o.data_dir))
                return false;
        } else if (!std::strcmp(argv[i], "--pack")) {
            if (!value(o.pack))
                return false;
        } else if (!std::strcmp(argv[i], "--overwrite")) {
            o.overwrite = true;
        } else if (argv[i][0] == '-' && argv[i][1] == '-') {
            std::fprintf(stderr, "zconv: unknown option '%s'\n", argv[i]);
            return false;
        } else {
            o.positional.push_back(argv[i]);
        }
    }
    return true;
}

/* The store of the game: only x1 has one. */
ZsvStore *open_store(const Options &o) {
    if (o.game != "x1") {
        std::fprintf(stderr, "zconv: --game x1 is required (the only game with saves)\n");
        return nullptr;
    }
    if (!o.data_dir.empty())
        zp_set_data_root(o.data_dir.c_str());
    ZsvStore *store = x1_save_card_store_open();
    if (!store)
        std::fprintf(stderr, "zconv: cannot open the save folder of the user's data\n");
    return store;
}

int cmd_list(const char *source) {
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read(source, &info, &error);
    if (!card) {
        std::fprintf(stderr, "zconv: cannot read '%s': %s\n", source, info.message);
        return 1;
    }
    std::printf("%s: %s, %d save folder(s)\n", source, format_name(info.format), zsv_card_folder_count(card));
    if (info.pages_corrected || info.pages_unreadable)
        std::printf("pages repaired by the error correction: %u, beyond repair: %u\n", info.pages_corrected,
                    info.pages_unreadable);
    if (info.entries_skipped)
        std::printf("entries skipped: %u\n", info.entries_skipped);
    if (info.checksum < 0)
        std::printf("note: %s\n", info.message);
    for (int i = 0; i < zsv_card_folder_count(card); i++) {
        const ZsvCardFolder *folder = zsv_card_folder(card, i);
        int slot = x1_save_card_slot_of(folder->name);
        std::printf("  %-32s %s%s", folder->name, time_text(folder->modified).c_str(),
                    folder->damaged ? " damaged" : "");
        if (slot >= 0)
            std::printf("  (game x1, slot %d)", slot);
        std::printf("\n");
        for (int j = 0; j < folder->file_count; j++) {
            const ZsvCardFile &f = folder->files[j];
            std::printf("    %-30s %9u  %s%s\n", f.name, f.size, time_text(f.modified).c_str(),
                        f.damaged ? " damaged" : "");
        }
    }
    zsv_card_free(card);
    return 0;
}

/* A .max file has no file system to walk: the check reads it whole and compares its checksum. */
int check_max(const char *path) {
    ZsvCardReadInfo info;
    int error = 0;
    ZsvCard *card = zsv_card_read(path, &info, &error);
    if (info.format != ZSV_CARD_MAX)
        return -1;
    if (!card) {
        std::printf("problem: %s\n", info.message);
        return 1;
    }
    const ZsvCardFolder *folder = zsv_card_folder(card, 0);
    uint64_t bytes = 0;
    for (int i = 0; i < folder->file_count; i++)
        bytes += folder->files[i].size;
    std::printf("folder %s, files %d, %llu bytes decoded\n", folder->name, folder->file_count,
                static_cast<unsigned long long>(bytes));
    if (info.entries_skipped)
        std::printf("files with names a card cannot hold, skipped: %u\n", info.entries_skipped);
    zsv_card_free(card);
    if (info.checksum < 0) {
        std::printf("problem: %s\n", info.message);
        return 1;
    }
    std::printf("the checksum matches and the compressed body decodes whole\n");
    return 0;
}

int cmd_check(const char *path) {
    ZsvCardCheckReport report;
    int result = zsv_card_check_image(path, &report);
    if (result == Z_ERROR_FORMAT) {
        int max = check_max(path);
        if (max >= 0)
            return max;
    }
    if (result != Z_OK && result != Z_ERROR_CORRUPT) {
        std::fprintf(stderr, "zconv: '%s' is not a card image this tool reads (%s)\n", path, report.message);
        return 1;
    }
    std::printf("pages %u, pages whose code does not match %u\n", report.pages, report.pages_bad_code);
    std::printf("clusters used %u, reached %u, reached twice %u, lost %u, broken chains %u\n", report.clusters_used,
                report.clusters_reached, report.clusters_shared, report.clusters_lost, report.chains_bad);
    std::printf("folders %u, files %u\n", report.folders, report.files);
    if (result != Z_OK) {
        std::printf("problem: %s\n", report.message);
        return 1;
    }
    std::printf("the card is consistent\n");
    return 0;
}

int cmd_slots(const Options &o) {
    ZsvStore *store = open_store(o);
    if (!store)
        return 1;
    int shown = 0;
    for (int slot = 0; slot < zsv_slot_count(store); slot++) {
        ZsvSlotInfo info;
        if (zsv_slot_info(store, slot, &info) != Z_OK || info.state == ZSV_SLOT_ABSENT)
            continue;
        shown++;
        if (info.state == ZSV_SLOT_CORRUPT) {
            std::printf("  slot %2d  damaged\n", slot);
            continue;
        }
        if (info.state == ZSV_SLOT_OTHER_DATA_SET) {
            std::printf("  slot %2d  a save of another data set, not read\n", slot);
            continue;
        }
        std::time_t t = static_cast<std::time_t>(info.write_time);
        char when[32] = "";
        std::tm tm_utc;
        if (utc_time(t, &tm_utc))
            std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S UTC", &tm_utc);
        std::printf("  slot %2d  %s  %u bytes%s\n", slot, when, info.size,
                    info.from_backup ? "  (from the backup)" : "");
    }
    /* The automatic save's slot, beside the numbered ones (zsv.h). */
    ZsvSlotInfo autosave;
    if (zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &autosave) == Z_OK && autosave.state != ZSV_SLOT_ABSENT) {
        shown++;
        if (autosave.state != ZSV_SLOT_VALID) {
            std::printf("  autosave damaged\n");
        } else {
            std::time_t t = static_cast<std::time_t>(autosave.write_time);
            char when[32] = "";
            std::tm tm_utc;
            if (utc_time(t, &tm_utc))
                std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S UTC", &tm_utc);
            std::printf("  autosave %s  %u bytes%s\n", when, autosave.size,
                        autosave.from_backup ? "  (from the backup)" : "");
        }
    }
    if (!shown)
        std::printf("no saves\n");
    zsv_store_close(store);
    return 0;
}

int cmd_import(const Options &o) {
    if (o.positional.size() != 1) {
        std::fprintf(stderr, "zconv: saves import takes one source\n");
        return 2;
    }
    ZsvStore *store = open_store(o);
    if (!store)
        return 1;
    std::unique_ptr<X1SaveImportReport> report(new X1SaveImportReport());
    int result = x1_save_card_import(store, o.positional[0], o.overwrite ? 1 : 0, report.get());
    zsv_store_close(store);
    if (result != Z_OK) {
        std::fprintf(stderr, "zconv: cannot read '%s': %s\n", o.positional[0], report->message);
        return 1;
    }
    std::printf("%s: %s\n", o.positional[0], format_name(report->format));
    if (report->checksum < 0)
        std::printf("note: %s (each save block is checked by itself before it is imported)\n", report->message);
    if (report->pages_corrected || report->pages_unreadable)
        std::printf("pages repaired by the error correction: %u, beyond repair: %u\n", report->pages_corrected,
                    report->pages_unreadable);
    for (int i = 0; i < report->entry_count; i++) {
        const X1SaveImportEntry &e = report->entries[i];
        std::printf("  %-20s slot %2d  %s\n", e.folder, e.slot, result_text(e.result));
    }
    if (report->folders_other)
        std::printf("folders of other games left alone: %d\n", report->folders_other);
    std::printf("%d save(s) imported\n", report->imported);
    return report->entry_count > 0 && report->imported == 0 ? 1 : 0;
}

bool ends_with(const std::string &text, const char *tail) {
    size_t n = std::strlen(tail);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (std::tolower(static_cast<unsigned char>(text[text.size() - n + i])) != tail[i])
            return false;
    return true;
}

int cmd_export(const Options &o) {
    if (o.positional.size() != 2) {
        std::fprintf(stderr, "zconv: saves export takes a slot and a target\n");
        return 2;
    }
    char *end = nullptr;
    long slot = std::strtol(o.positional[0], &end, 10);
    if (!end || *end || slot < 0 || slot >= X1_SAVE_CARD_SLOTS) {
        std::fprintf(stderr, "zconv: '%s' is not a slot number (0 to %d)\n", o.positional[0], X1_SAVE_CARD_SLOTS - 1);
        return 2;
    }
    ZsvStore *store = open_store(o);
    if (!store)
        return 1;
    std::string pack = o.pack;
    if (pack.empty()) {
        char folder[1024];
        if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) == Z_OK)
            pack = std::string(folder) + "x1/main.zpk";
    }
    std::unique_ptr<X1SaveIcons> icons(new X1SaveIcons());
    int result = x1_save_icons_load(pack.c_str(), icons.get());
    if (result != Z_OK) {
        std::fprintf(stderr,
                     "zconv: the icon files come from the converted disc data, and '%s' has no usable "
                     "data\\carddata.new (%d). Give the main pack with --pack.\n",
                     pack.c_str(), result);
        zsv_store_close(store);
        return 1;
    }
    std::string target = o.positional[1];
    int format = ends_with(target, ".psu") ? X1_SAVE_CARD_PSU : X1_SAVE_CARD_IMAGE;
    result = x1_save_card_export(store, static_cast<int>(slot), target.c_str(), format, icons.get());
    zsv_store_close(store);
    if (result != Z_OK) {
        std::fprintf(stderr, "zconv: cannot export slot %ld (%s)\n", slot,
                     result == Z_ERROR_NOT_FOUND ? "the slot is empty"
                     : result == Z_ERROR_CORRUPT ? "the slot, its block or the card image is damaged"
                     : result == Z_ERROR_RANGE   ? "the card has no room"
                     : result == Z_ERROR_FORMAT  ? "the target is not a card image"
                                                 : "write error");
        return 1;
    }
    std::printf("slot %ld written to %s (%s)\n", slot, target.c_str(),
                format == X1_SAVE_CARD_PSU ? ".psu file" : "card image");
    return 0;
}

} // namespace

const char zconv_saves_usage[] =
    "  zconv saves list <source>    list the save folders of a card image, a folder card, a .psu or a .max file\n"
    "  zconv saves check <card image or .max file>\n"
    "                               walk a card image: error correction codes, chains, clusters. A .max\n"
    "                               file is decoded whole and its checksum compared\n"
    "  zconv saves slots --game x1 --data-dir <dir>  list the port's save slots\n"
    "  zconv saves import <source> --game x1 --data-dir <dir> [--overwrite]\n"
    "                               copy the game's saves of a card image, folder card, .psu or .max file\n"
    "                               into the slots of the same numbers\n"
    "  zconv saves export <slot> <target> --game x1 --data-dir <dir> [--pack <main.zpk>]\n"
    "                               write a slot (0 to 98, the folder's number) as a .psu file, or into a\n"
    "                               card image (created when it does not exist). The icon files come from\n"
    "                               the main pack, by default the one in the data folder. A .max file is\n"
    "                               read only, never written\n"
    "        <dir> is the root of the user folders, as the program's --data-dir\n";

int zconv_saves(int argc, char **argv) {
    if (argc < 3)
        return -1;
    const char *command = argv[2];
    if (!std::strcmp(command, "list") && argc == 4)
        return cmd_list(argv[3]);
    if (!std::strcmp(command, "check") && argc == 4)
        return cmd_check(argv[3]);
    Options o;
    if (!parse(argc, argv, 3, o))
        return 2;
    if (!std::strcmp(command, "slots") && o.positional.empty())
        return cmd_slots(o);
    if (!std::strcmp(command, "import"))
        return cmd_import(o);
    if (!std::strcmp(command, "export"))
        return cmd_export(o);
    return -1;
}
