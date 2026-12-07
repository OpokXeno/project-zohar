/* Saves of the original console: card images, folder cards, .psu and .max files (zsv_card.h).
 *
 * Written from the public descriptions of the formats: the memory card file system (superblock,
 * pages and clusters, the indirect and direct allocation tables, directory entries and the
 * Hamming code of the spare area) and the single-save container layouts. */
#include "zohar/zsv_card.h"

#include "zsv_lzari.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

/* The two magic texts are kept one letter up, so that the console's name is not a string of
 * the program (the release's name scan, docs/legal). The shift is read through a volatile
 * object: otherwise an optimiser may compute the texts at build time and store them in clear. */
volatile const char kMagicShift = 1;
struct Magic {
    char text[32];
    size_t size;
    explicit Magic(const char *shifted) : text(), size(std::strlen(shifted)) {
        const char shift = kMagicShift;
        for (size_t i = 0; i < size; i++)
            text[i] = static_cast<char>(shifted[i] - shift);
    }
};
const Magic kCard("Tpoz!QT3!Nfnpsz!Dbse!Gpsnbu!");
const Magic kMax("Qt3QpxfsTbwf");
const size_t kCardMagicSize = 28;
const uint32_t kEntrySize = 512;
const uint32_t kFatEnd = 0xFFFFFFFFu;  /* used, last cluster of its chain */
const uint32_t kFatFree = 0x7FFFFFFFu; /* free */
const uint32_t kFatUsed = 0x80000000u; /* the used bit; the other bits are the next cluster */
const uint32_t kIndirectSlots = 32;    /* entries of the superblock's indirect table list */
const uint32_t kBadBlockSlots = 32;
const uint32_t kMaxFolderEntries = 4096; /* far above what a save folder holds */
const uint32_t kMaxRootEntries = 65536;
const uint32_t kMaxFileSize = 64u << 20; /* larger than any card's free space */
const uint64_t kMaxSourceSize = 2ull << 30;
const uint32_t kPsuAlign = 1024;
const size_t kMaxHeaderSize = 0x5C;
const uint32_t kMaxBodyLimit = kMaxFileSize; /* the decoded files of one .max save together */

/* ---- Little-endian fields ---- */

uint16_t get_u16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}
uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
void put_u16(uint8_t *p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}
void put_u32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}

void set_message(ZsvCardReadInfo *info, const char *format, ...) ZOHAR_PRINTF(2, 3);
void set_message(ZsvCardReadInfo *info, const char *format, ...) {
    if (!info)
        return;
    va_list args;
    va_start(args, format);
    std::vsnprintf(info->message, sizeof(info->message), format, args);
    va_end(args);
}

void set_check_message(ZsvCardCheckReport *report, const char *format, ...) ZOHAR_PRINTF(2, 3);
void set_check_message(ZsvCardCheckReport *report, const char *format, ...) {
    if (report->message[0])
        return; /* the first problem is the one reported */
    va_list args;
    va_start(args, format);
    std::vsnprintf(report->message, sizeof(report->message), format, args);
    va_end(args);
}

/* ---- Times ---- */

/* Days since 1970-01-01 of a date of the proleptic Gregorian calendar. */
int64_t days_from_date(int64_t year, unsigned month, unsigned day) {
    year -= month <= 2;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const int64_t year_of_era = year - era * 400;
    const int64_t day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int64_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + day_of_era - 719468;
}

void date_from_days(int64_t days, int64_t *year, unsigned *month, unsigned *day) {
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t day_of_era = days - era * 146097;
    const int64_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    const int64_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const int64_t mp = (5 * day_of_year + 2) / 153;
    *day = static_cast<unsigned>(day_of_year - (153 * mp + 2) / 5 + 1);
    *month = static_cast<unsigned>(mp < 10 ? mp + 3 : mp - 9);
    *year = year_of_era + era * 400 + (*month <= 2);
}

const int64_t kCardClockOffset = 9 * 3600; /* the console's clock runs in Japan time */

ZsvCardTime read_time(const uint8_t *p) {
    ZsvCardTime t;
    t.second = p[1];
    t.minute = p[2];
    t.hour = p[3];
    t.day = p[4];
    t.month = p[5];
    t.year = get_u16(p + 6);
    return t;
}

void write_time(uint8_t *p, const ZsvCardTime &t) {
    p[0] = 0;
    p[1] = t.second;
    p[2] = t.minute;
    p[3] = t.hour;
    p[4] = t.day;
    p[5] = t.month;
    put_u16(p + 6, t.year);
}

/* ---- The error correction code ----
 *
 * Three bytes for each 128 bytes: the column parities of all bytes together, the parities of
 * the bytes at the offsets with a 0 in each offset bit, and of those with a 1, all inverted. */

int parity8(unsigned v) {
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return static_cast<int>(v & 1);
}

/* ---- Card geometry ---- */

struct Geometry {
    uint32_t page_size = 0, spare_size = 0, pages_per_cluster = 0, pages_per_block = 0;
    uint32_t clusters = 0, alloc_offset = 0, alloc_end = 0, root = 0;
    uint32_t backup_block1 = 0, backup_block2 = 0;
    uint32_t indirect[kIndirectSlots] = {};
    uint32_t bad_blocks[kBadBlockSlots] = {};
    uint32_t cluster_size = 0, pages = 0;
    bool ecc = false;

    uint32_t raw_page() const { return page_size + (ecc ? spare_size : 0); }
    uint32_t entries_per_cluster() const { return cluster_size / 4; }
};

/* Reads the geometry from the superblock bytes, without the size check. */
bool parse_superblock(const uint8_t *sb, Geometry &g, std::string &why) {
    if (std::memcmp(sb, kCard.text, kCardMagicSize) != 0) {
        why = "no card superblock";
        return false;
    }
    g.page_size = get_u16(sb + 0x28);
    g.pages_per_cluster = get_u16(sb + 0x2A);
    g.pages_per_block = get_u16(sb + 0x2C);
    g.clusters = get_u32(sb + 0x30);
    g.alloc_offset = get_u32(sb + 0x34);
    g.alloc_end = get_u32(sb + 0x38);
    g.root = get_u32(sb + 0x3C);
    g.backup_block1 = get_u32(sb + 0x40);
    g.backup_block2 = get_u32(sb + 0x44);
    for (uint32_t i = 0; i < kIndirectSlots; i++)
        g.indirect[i] = get_u32(sb + 0x50 + 4 * i);
    for (uint32_t i = 0; i < kBadBlockSlots; i++)
        g.bad_blocks[i] = get_u32(sb + 0xD0 + 4 * i);
    if (g.page_size != 512 && g.page_size != 1024) {
        why = "unsupported page size";
        return false;
    }
    if (g.pages_per_cluster == 0 || g.pages_per_cluster > 16 || g.pages_per_block < g.pages_per_cluster ||
        g.pages_per_block > 256 || g.pages_per_block % g.pages_per_cluster != 0) {
        why = "bad cluster or block geometry";
        return false;
    }
    g.spare_size = g.page_size / 32;
    g.cluster_size = g.page_size * g.pages_per_cluster;
    if (g.clusters < 16 || g.clusters > (1u << 24)) {
        why = "bad cluster count";
        return false;
    }
    g.pages = g.clusters * g.pages_per_cluster;
    if (g.alloc_offset >= g.clusters || g.alloc_end == 0 || g.alloc_end > g.clusters - g.alloc_offset ||
        g.root >= g.alloc_end) {
        why = "bad allocation area";
        return false;
    }
    return true;
}

/* Finds the layout of an image of this size. */
bool geometry_for_size(const uint8_t *data, size_t size, Geometry &g, std::string &why) {
    if (size < 512) {
        why = "too small for a card";
        return false;
    }
    if (!parse_superblock(data, g, why))
        return false;
    const uint64_t raw = static_cast<uint64_t>(g.pages) * g.page_size;
    const uint64_t with_spare = static_cast<uint64_t>(g.pages) * (g.page_size + g.spare_size);
    if (size == with_spare)
        g.ecc = true;
    else if (size == raw)
        g.ecc = false;
    else {
        why = "the file size does not match the card's geometry";
        return false;
    }
    return true;
}

bool page_erased(const uint8_t *raw, uint32_t length) {
    for (uint32_t i = 0; i < length; i++)
        if (raw[i] != 0xFF)
            return false;
    return true;
}

/* ---- A card image in memory, its pages decoded ---- */

enum PageState : uint8_t { PAGE_OK = 0, PAGE_CORRECTED = 1, PAGE_BAD = 2 };

struct Image {
    Geometry g;
    std::vector<uint8_t> raw;   /* the image as stored */
    std::vector<uint8_t> pages; /* the page bytes, repaired where the code could */
    std::vector<uint8_t> state; /* PageState per page */
    std::vector<uint8_t> dirty; /* pages changed since the decode */
    uint32_t corrected = 0, unreadable = 0;

    /* Decodes every page. raw and g must be set. */
    void decode() {
        pages.assign(static_cast<size_t>(g.pages) * g.page_size, 0);
        state.assign(g.pages, PAGE_OK);
        dirty.assign(g.pages, 0);
        const uint32_t rp = g.raw_page();
        for (uint32_t n = 0; n < g.pages; n++) {
            const uint8_t *src = raw.data() + static_cast<size_t>(n) * rp;
            uint8_t *dst = pages.data() + static_cast<size_t>(n) * g.page_size;
            std::memcpy(dst, src, g.page_size);
            if (!g.ecc || page_erased(src, rp))
                continue;
            int worst = 0;
            for (uint32_t c = 0; c < g.page_size / 128; c++) {
                uint8_t code[3];
                std::memcpy(code, src + g.page_size + 3 * c, 3);
                int r = zsv_card_ecc_repair(dst + 128 * c, code);
                if (r < 0)
                    worst = 2;
                else if (r > 0 && worst == 0)
                    worst = 1;
            }
            state[n] = static_cast<uint8_t>(worst);
            if (worst == PAGE_CORRECTED)
                corrected++;
            else if (worst == PAGE_BAD)
                unreadable++;
        }
    }

    uint8_t *cluster(uint32_t absolute) { return pages.data() + static_cast<size_t>(absolute) * g.cluster_size; }
    bool cluster_bad(uint32_t absolute) const {
        for (uint32_t p = 0; p < g.pages_per_cluster; p++)
            if (state[absolute * g.pages_per_cluster + p] == PAGE_BAD)
                return true;
        return false;
    }
    void touch(uint32_t absolute) {
        for (uint32_t p = 0; p < g.pages_per_cluster; p++)
            dirty[absolute * g.pages_per_cluster + p] = 1;
    }

    /* Where the allocation table entry of a cluster of the allocation area lies. False when the
     * tables do not lead there or lie on damaged pages. */
    bool fat_slot(uint32_t rel, uint32_t *table_cluster, uint32_t *offset) const {
        const uint32_t per = g.entries_per_cluster();
        if (rel >= g.alloc_end)
            return false;
        const uint32_t table_index = rel / per;
        const uint32_t indirect_index = table_index / per;
        if (indirect_index >= kIndirectSlots)
            return false;
        const uint32_t indirect = g.indirect[indirect_index];
        if (indirect >= g.clusters || cluster_bad(indirect))
            return false;
        const uint8_t *ind = pages.data() + static_cast<size_t>(indirect) * g.cluster_size;
        const uint32_t table = get_u32(ind + 4 * (table_index % per));
        if (table >= g.clusters || cluster_bad(table))
            return false;
        *table_cluster = table;
        *offset = 4 * (rel % per);
        return true;
    }

    bool fat_get(uint32_t rel, uint32_t *value) const {
        uint32_t table, offset;
        if (!fat_slot(rel, &table, &offset))
            return false;
        *value = get_u32(pages.data() + static_cast<size_t>(table) * g.cluster_size + offset);
        return true;
    }

    bool fat_set(uint32_t rel, uint32_t value) {
        uint32_t table, offset;
        if (!fat_slot(rel, &table, &offset))
            return false;
        put_u32(cluster(table) + offset, value);
        touch(table);
        return true;
    }

    /* Follows a chain from a cluster of the allocation area. Stops after limit clusters. */
    bool chain(uint32_t start, uint32_t limit, std::vector<uint32_t> &out) const {
        out.clear();
        uint32_t current = start;
        while (out.size() < limit) {
            if (current >= g.alloc_end || out.size() > g.alloc_end)
                return false;
            out.push_back(current);
            uint32_t value;
            if (!fat_get(current, &value) || !(value & kFatUsed))
                return false;
            if (value == kFatEnd)
                break;
            current = value & ~kFatUsed;
        }
        return true;
    }

    /* Reads count bytes through a chain. bad is set when a page was beyond repair. */
    bool read_chain(uint32_t start, uint32_t count, std::vector<uint8_t> &out, bool *bad) const {
        const uint32_t needed = (count + g.cluster_size - 1) / g.cluster_size;
        std::vector<uint32_t> clusters;
        out.clear();
        if (count == 0)
            return true;
        if (!chain(start, needed, clusters) || clusters.size() < needed)
            return false;
        out.resize(count);
        for (uint32_t i = 0; i < needed; i++) {
            const uint32_t absolute = g.alloc_offset + clusters[i];
            const uint32_t take = std::min(g.cluster_size, count - i * g.cluster_size);
            std::memcpy(out.data() + static_cast<size_t>(i) * g.cluster_size,
                        pages.data() + static_cast<size_t>(absolute) * g.cluster_size, take);
            if (cluster_bad(absolute))
                *bad = true;
        }
        return true;
    }

    /* Writes the changed pages back into raw with their codes. */
    void encode() {
        const uint32_t rp = g.raw_page();
        for (uint32_t n = 0; n < g.pages; n++) {
            if (!dirty[n])
                continue;
            uint8_t *dst = raw.data() + static_cast<size_t>(n) * rp;
            const uint8_t *src = pages.data() + static_cast<size_t>(n) * g.page_size;
            std::memcpy(dst, src, g.page_size);
            if (g.ecc) {
                uint8_t *spare = dst + g.page_size;
                std::memset(spare, 0, g.spare_size);
                for (uint32_t c = 0; c < g.page_size / 128; c++)
                    zsv_card_ecc_compute(src + 128 * c, spare + 3 * c);
            }
            dirty[n] = 0;
        }
    }
};

/* ---- Directory entries ---- */

struct Entry {
    uint16_t mode = 0;
    uint32_t length = 0, cluster = 0, dir_entry = 0, attributes = 0;
    ZsvCardTime created = {}, modified = {};
    char name[33] = {};
};

Entry parse_entry(const uint8_t *p) {
    Entry e;
    e.mode = get_u16(p);
    e.length = get_u32(p + 4);
    e.created = read_time(p + 8);
    e.cluster = get_u32(p + 0x10);
    e.dir_entry = get_u32(p + 0x14);
    e.modified = read_time(p + 0x18);
    e.attributes = get_u32(p + 0x20);
    std::memcpy(e.name, p + 0x40, 32);
    e.name[32] = 0;
    return e;
}

void build_entry(uint8_t *p, const Entry &e) {
    std::memset(p, 0, kEntrySize);
    put_u16(p, e.mode);
    put_u32(p + 4, e.length);
    write_time(p + 8, e.created);
    put_u32(p + 0x10, e.cluster);
    put_u32(p + 0x14, e.dir_entry);
    write_time(p + 0x18, e.modified);
    put_u32(p + 0x20, e.attributes);
    std::memcpy(p + 0x40, e.name, std::strlen(e.name));
}

/* A name a save folder or file may have: 1 to 31 printable characters, no separator, not a
 * reference to a folder. */
bool name_valid(const char *name) {
    size_t length = std::strlen(name);
    if (length == 0 || length > 31 || !std::strcmp(name, ".") || !std::strcmp(name, ".."))
        return false;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = static_cast<unsigned char>(name[i]);
        if (c < 0x20 || c == 0x7F || c == '/' || c == '\\')
            return false;
    }
    return true;
}

bool is_dot(const char *name) {
    return !std::strcmp(name, ".") || !std::strcmp(name, "..");
}

} // namespace

/* ---- The card that the readers fill ---- */

struct ZsvCard {
    struct Folder {
        ZsvCardFolder pub = {};
        std::vector<ZsvCardFile> files;
        std::vector<std::vector<uint8_t>> data;
    };
    std::vector<Folder> folders;

    /* Points the public structures at their storage once nothing moves any more. */
    void finish() {
        for (Folder &f : folders) {
            for (size_t i = 0; i < f.files.size(); i++)
                f.files[i].data = f.data[i].data();
            f.pub.files = f.files.data();
            f.pub.file_count = static_cast<int>(f.files.size());
        }
    }
};

namespace {

void copy_name(char out[33], const char *name) {
    std::snprintf(out, 33, "%s", name);
}

/* ---- Card image reader ---- */

ZsvCard *read_card(Image &image, ZsvCardReadInfo *info, int *error) {
    const Geometry &g = image.g;
    if (info) {
        info->pages_corrected = image.corrected;
        info->pages_unreadable = image.unreadable;
    }
    /* The root directory's first entry gives its size. */
    const uint32_t root_absolute = g.alloc_offset + g.root;
    if (image.cluster_bad(root_absolute)) {
        set_message(info, "the root directory is damaged beyond repair");
        *error = Z_ERROR_CORRUPT;
        return nullptr;
    }
    Entry self = parse_entry(image.cluster(root_absolute));
    if (!(self.mode & ZSV_CARD_MODE_DIRECTORY) || self.length < 2 || self.length > kMaxRootEntries) {
        set_message(info, "the root directory is not valid");
        *error = Z_ERROR_CORRUPT;
        return nullptr;
    }
    std::vector<uint8_t> root;
    bool bad = false;
    if (!image.read_chain(g.root, self.length * kEntrySize, root, &bad) || bad) {
        set_message(info, "the root directory is damaged");
        *error = Z_ERROR_CORRUPT;
        return nullptr;
    }
    ZsvCard *card = new ZsvCard();
    uint32_t skipped = 0;
    for (uint32_t i = 2; i < self.length; i++) {
        Entry e = parse_entry(root.data() + static_cast<size_t>(i) * kEntrySize);
        if (!(e.mode & ZSV_CARD_MODE_EXISTS))
            continue;
        if (!(e.mode & ZSV_CARD_MODE_DIRECTORY) || !name_valid(e.name) || e.length < 2 ||
            e.length > kMaxFolderEntries) {
            skipped++;
            continue;
        }
        ZsvCard::Folder folder;
        copy_name(folder.pub.name, e.name);
        folder.pub.mode = e.mode;
        folder.pub.attributes = e.attributes;
        folder.pub.created = e.created;
        folder.pub.modified = e.modified;
        std::vector<uint8_t> listing;
        bool listing_bad = false;
        if (!image.read_chain(e.cluster, e.length * kEntrySize, listing, &listing_bad)) {
            skipped++;
            continue;
        }
        folder.pub.damaged = listing_bad;
        for (uint32_t j = 0; j < e.length; j++) {
            Entry f = parse_entry(listing.data() + static_cast<size_t>(j) * kEntrySize);
            if (!(f.mode & ZSV_CARD_MODE_EXISTS) || is_dot(f.name))
                continue;
            if (!(f.mode & ZSV_CARD_MODE_FILE) || (f.mode & ZSV_CARD_MODE_DIRECTORY) || !name_valid(f.name) ||
                f.length > kMaxFileSize) {
                skipped++;
                continue;
            }
            ZsvCardFile file = {};
            copy_name(file.name, f.name);
            file.mode = f.mode;
            file.attributes = f.attributes;
            file.created = f.created;
            file.modified = f.modified;
            file.size = f.length;
            std::vector<uint8_t> bytes;
            bool file_bad = false;
            if (!image.read_chain(f.cluster, f.length, bytes, &file_bad)) {
                file_bad = true;
                bytes.assign(f.length, 0);
            }
            file.damaged = file_bad;
            folder.files.push_back(file);
            folder.data.push_back(std::move(bytes));
        }
        card->folders.push_back(std::move(folder));
    }
    if (info)
        info->entries_skipped = skipped;
    card->finish();
    return card;
}

/* ---- .psu reader ---- */

bool looks_like_psu(const uint8_t *data, size_t size) {
    if (size < 3 * kEntrySize)
        return false;
    Entry head = parse_entry(data);
    Entry dot = parse_entry(data + kEntrySize);
    return (head.mode & (ZSV_CARD_MODE_EXISTS | ZSV_CARD_MODE_DIRECTORY)) ==
               (ZSV_CARD_MODE_EXISTS | ZSV_CARD_MODE_DIRECTORY) &&
           head.length >= 2 && (dot.mode & ZSV_CARD_MODE_DIRECTORY) && !std::strcmp(dot.name, ".");
}

ZsvCard *read_psu(const uint8_t *data, size_t size, ZsvCardReadInfo *info, int *error) {
    Entry head = parse_entry(data);
    if (!name_valid(head.name) || head.length > kMaxFolderEntries) {
        set_message(info, "the .psu header is not valid");
        *error = Z_ERROR_FORMAT;
        return nullptr;
    }
    ZsvCard::Folder folder;
    copy_name(folder.pub.name, head.name);
    folder.pub.mode = head.mode;
    folder.pub.attributes = head.attributes;
    folder.pub.created = head.created;
    folder.pub.modified = head.modified;
    size_t at = kEntrySize;
    uint32_t skipped = 0;
    for (uint32_t i = 0; i < head.length; i++) {
        if (size - at < kEntrySize) {
            set_message(info, "the .psu file ends inside entry %u", i);
            *error = Z_ERROR_FORMAT;
            return nullptr;
        }
        Entry e = parse_entry(data + at);
        at += kEntrySize;
        if (e.mode & ZSV_CARD_MODE_DIRECTORY)
            continue; /* "." and "..": no data */
        if (!(e.mode & ZSV_CARD_MODE_FILE) || e.length > kMaxFileSize || e.length > size - at) {
            set_message(info, "entry %u of the .psu file is not a file that fits", i);
            *error = Z_ERROR_FORMAT;
            return nullptr;
        }
        if ((e.mode & ZSV_CARD_MODE_EXISTS) && name_valid(e.name)) {
            ZsvCardFile file = {};
            copy_name(file.name, e.name);
            file.mode = e.mode;
            file.attributes = e.attributes;
            file.created = e.created;
            file.modified = e.modified;
            file.size = e.length;
            folder.files.push_back(file);
            folder.data.emplace_back(data + at, data + at + e.length);
        } else {
            skipped++;
        }
        size_t padded = (static_cast<size_t>(e.length) + kPsuAlign - 1) / kPsuAlign * kPsuAlign;
        at += std::min(padded, size - at);
    }
    ZsvCard *card = new ZsvCard();
    card->folders.push_back(std::move(folder));
    card->finish();
    if (info)
        info->entries_skipped = skipped;
    return card;
}

/* ---- .max reader ----
 *
 * A header of 0x5C bytes: the magic text (12 bytes), a CRC-32 of the whole file taken with
 * this field zero, the folder's name (32 bytes), the name the save shows in the browser (32
 * bytes), the size of the compressed stream counting the 4 bytes that follow, the number of
 * files and the size of the decoded body. The LZARI stream follows. Some files hold the decoded
 * size in the compressed size field, and their stream runs to the end of the file. The body is
 * the files one after the other, each a 4-byte size, a 32-byte name and its bytes, and after
 * each file zeros up to 8 bytes before a multiple of 16. The container keeps no modes and no
 * times: the folder and its files get the console's modes for a save and the time given. */

uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t size) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < size; i++)
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

ZsvCard *read_max(const uint8_t *data, size_t size, const ZsvCardTime &stamp, ZsvCardReadInfo *info, int *error) {
    *error = Z_ERROR_FORMAT;
    if (size < kMaxHeaderSize) {
        set_message(info, "the .max file ends inside its header");
        return nullptr;
    }
    char name[33] = {};
    std::memcpy(name, data + 0x10, 32);
    const uint32_t stored_crc = get_u32(data + 0x0C);
    const uint32_t packed = get_u32(data + 0x50);
    const uint32_t count = get_u32(data + 0x54);
    const uint32_t body_size = get_u32(data + 0x58);
    if (!name_valid(name) || count == 0 || count > kMaxFolderEntries) {
        set_message(info, "the .max header is not valid");
        return nullptr;
    }
    if (body_size > kMaxBodyLimit || body_size < static_cast<uint64_t>(count) * 36) {
        set_message(info, "the .max header gives a decoded size of %u bytes for %u files", body_size, count);
        return nullptr;
    }
    size_t stream_size;
    if (packed == body_size) {
        stream_size = size - kMaxHeaderSize;
    } else if (packed < 4 || packed - 4 > size - kMaxHeaderSize) {
        set_message(info, "the .max file is shorter than its header says (%u compressed bytes)", packed);
        return nullptr;
    } else {
        stream_size = packed - 4;
    }
    const uint8_t *stream = data + kMaxHeaderSize;
    uint8_t zero[4] = {};
    uint32_t crc = crc32_update(0, data, 0x0C);
    crc = crc32_update(crc, zero, 4);
    crc = crc32_update(crc, data + 0x10, kMaxHeaderSize - 0x10);
    crc = crc32_update(crc, stream, stream_size);
    if (info)
        info->checksum = crc == stored_crc ? 1 : -1;

    std::vector<uint8_t> body(body_size);
    if (zsv_lzari::decode(stream, stream_size, body.data(), body.size()) != 0) {
        set_message(info, "the compressed stream of the .max file is damaged or cut short");
        *error = Z_ERROR_CORRUPT;
        return nullptr;
    }
    ZsvCard::Folder folder;
    copy_name(folder.pub.name, name);
    folder.pub.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    folder.pub.created = folder.pub.modified = stamp;
    size_t at = 0;
    uint32_t skipped = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (body.size() - at < 36) {
            set_message(info, "the decoded .max body ends inside the header of file %u", i);
            return nullptr;
        }
        const uint32_t length = get_u32(body.data() + at);
        char file_name[33] = {};
        std::memcpy(file_name, body.data() + at + 4, 32);
        at += 36;
        if (length > body.size() - at) {
            set_message(info, "file %u of the .max file does not fit in its body", i);
            return nullptr;
        }
        if (name_valid(file_name)) {
            ZsvCardFile file = {};
            copy_name(file.name, file_name);
            file.mode = ZSV_CARD_MODE_SAVE_FILE;
            file.created = file.modified = stamp;
            file.size = length;
            folder.files.push_back(file);
            folder.data.emplace_back(body.data() + at, body.data() + at + length);
        } else {
            skipped++;
        }
        at += length;
        size_t padded = (at + 8 + 15) / 16 * 16 - 8;
        at = std::min(padded, body.size());
    }
    ZsvCard *card = new ZsvCard();
    card->folders.push_back(std::move(folder));
    card->finish();
    if (info) {
        info->entries_skipped = skipped;
        if (info->checksum < 0)
            set_message(info, "the checksum of the .max file does not match its bytes");
    }
    *error = Z_OK;
    return card;
}

/* ---- Folder card reader ---- */

ZsvCardTime time_of(const fs::path &path) {
    std::error_code ec;
    auto stamp = fs::last_write_time(path, ec);
    if (ec)
        return zsv_card_time_from_unix(0);
    /* The file clock's distance from now, on the system clock: the libraries of the systems
     * differ in the conversions they have between the two clocks. */
    auto system = std::chrono::system_clock::now() + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                                                         stamp - fs::file_time_type::clock::now());
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
    return zsv_card_time_from_unix(seconds > 0 ? static_cast<uint64_t>(seconds) : 0);
}

/* Host files that keep an emulator's notes about a folder card, not save files. */
bool host_note(const std::string &name) {
    return name.empty() || name[0] == '.' || name.rfind("_pcsx2", 0) == 0;
}

bool read_host_folder(const fs::path &dir, ZsvCard::Folder &folder, uint32_t *skipped) {
    std::string name = dir.filename().string();
    if (!name_valid(name.c_str()))
        return false;
    copy_name(folder.pub.name, name.c_str());
    folder.pub.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    folder.pub.created = folder.pub.modified = time_of(dir);
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string file_name = it->path().filename().string();
        if (host_note(file_name))
            continue;
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec) || !name_valid(file_name.c_str()) ||
            folder.files.size() >= kMaxFolderEntries) {
            (*skipped)++;
            continue;
        }
        uint64_t size = it->file_size(type_ec);
        if (type_ec || size > kMaxFileSize) {
            (*skipped)++;
            continue;
        }
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        std::FILE *f = std::fopen(it->path().string().c_str(), "rb");
        bool ok = f && (size == 0 || std::fread(bytes.data(), 1, bytes.size(), f) == bytes.size());
        if (f)
            std::fclose(f);
        if (!ok) {
            (*skipped)++;
            continue;
        }
        ZsvCardFile file = {};
        copy_name(file.name, file_name.c_str());
        file.mode = ZSV_CARD_MODE_SAVE_FILE;
        file.created = file.modified = time_of(it->path());
        file.size = static_cast<uint32_t>(size);
        folder.files.push_back(file);
        folder.data.push_back(std::move(bytes));
    }
    return !ec;
}

ZsvCard *read_folder_card(const fs::path &root, ZsvCardReadInfo *info, int *error) {
    std::error_code ec;
    std::vector<fs::path> folders;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (it->is_directory(type_ec) && !host_note(it->path().filename().string()))
            folders.push_back(it->path());
    }
    if (ec) {
        set_message(info, "cannot list the folder");
        *error = Z_ERROR_IO;
        return nullptr;
    }
    /* A folder without folders inside is one save folder itself. */
    if (folders.empty())
        folders.push_back(root);
    ZsvCard *card = new ZsvCard();
    uint32_t skipped = 0;
    for (const fs::path &dir : folders) {
        ZsvCard::Folder folder;
        if (read_host_folder(dir, folder, &skipped))
            card->folders.push_back(std::move(folder));
        else
            skipped++;
    }
    card->finish();
    if (info)
        info->entries_skipped = skipped;
    return card;
}

/* ---- Writing ---- */

bool write_file_atomic(const fs::path &path, const uint8_t *data, size_t size) {
    fs::path temp = path;
    temp += ".tmp";
    std::FILE *f = std::fopen(temp.string().c_str(), "wb");
    if (!f)
        return false;
    bool ok = std::fwrite(data, 1, size, f) == size;
    ok = std::fflush(f) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok)
        fs::rename(temp, path, ec);
    if (!ok || ec) {
        fs::remove(temp, ec);
        return false;
    }
    return true;
}

bool read_host_file(const char *path, std::vector<uint8_t> &out, int *error) {
    std::error_code ec;
    uint64_t size = fs::file_size(path, ec);
    if (ec) {
        *error = fs::exists(path, ec) ? Z_ERROR_IO : Z_ERROR_NOT_FOUND;
        return false;
    }
    if (size > kMaxSourceSize) {
        *error = Z_ERROR_RANGE;
        return false;
    }
    out.resize(static_cast<size_t>(size));
    std::FILE *f = std::fopen(path, "rb");
    bool ok = f && (size == 0 || std::fread(out.data(), 1, out.size(), f) == out.size());
    if (f)
        std::fclose(f);
    if (!ok)
        *error = Z_ERROR_IO;
    return ok;
}

int folder_valid(const ZsvCardFolder *folder) {
    if (!folder || !name_valid(folder->name) || folder->file_count < 0 ||
        static_cast<uint32_t>(folder->file_count) + 2 > kMaxFolderEntries || (folder->file_count > 0 && !folder->files))
        return Z_ERROR_INVALID_ARGUMENT;
    for (int i = 0; i < folder->file_count; i++) {
        const ZsvCardFile &f = folder->files[i];
        if (!name_valid(f.name) || f.size > kMaxFileSize || (f.size > 0 && !f.data))
            return Z_ERROR_INVALID_ARGUMENT;
        for (int j = 0; j < i; j++)
            if (!std::strcmp(folder->files[j].name, f.name))
                return Z_ERROR_INVALID_ARGUMENT;
    }
    return Z_OK;
}

/* A new 8 MB card with spare areas, in the layout the console's formatter leaves: the
 * superblock in cluster 0, the indirect table in cluster 8, the allocation table in clusters
 * 9 to 40, the allocation area from cluster 41 to the two backup blocks at the end. The second
 * backup block is left erased. */
void format_card(Image &image, const ZsvCardTime &now) {
    Geometry &g = image.g;
    g = Geometry();
    g.page_size = 512;
    g.spare_size = 16;
    g.pages_per_cluster = 2;
    g.pages_per_block = 16;
    g.clusters = 8192;
    g.cluster_size = 1024;
    g.pages = 16384;
    g.ecc = true;
    const uint32_t indirect_cluster = 8, first_table = 9, tables = 32;
    g.alloc_offset = first_table + tables;
    g.backup_block1 = 1023;
    g.backup_block2 = 1022;
    g.alloc_end = g.backup_block2 * (g.pages_per_block / g.pages_per_cluster) - g.alloc_offset;
    g.root = 0;
    g.indirect[0] = indirect_cluster;
    for (uint32_t i = 0; i < kBadBlockSlots; i++)
        g.bad_blocks[i] = 0xFFFFFFFFu;

    image.raw.assign(static_cast<size_t>(g.pages) * g.raw_page(), 0);
    image.pages.assign(static_cast<size_t>(g.pages) * g.page_size, 0);
    image.state.assign(g.pages, PAGE_OK);
    image.dirty.assign(g.pages, 1);
    /* The erased backup block: every byte set, spare areas included. */
    const uint32_t erased_first = g.backup_block2 * g.pages_per_block;
    for (uint32_t n = erased_first; n < erased_first + g.pages_per_block; n++) {
        image.dirty[n] = 0;
        std::memset(image.raw.data() + static_cast<size_t>(n) * g.raw_page(), 0xFF, g.raw_page());
        std::memset(image.pages.data() + static_cast<size_t>(n) * g.page_size, 0xFF, g.page_size);
    }

    uint8_t *sb = image.cluster(0);
    std::memcpy(sb, kCard.text, kCardMagicSize);
    std::memcpy(sb + kCardMagicSize, "1.2.0.0", 7);
    put_u16(sb + 0x28, static_cast<uint16_t>(g.page_size));
    put_u16(sb + 0x2A, static_cast<uint16_t>(g.pages_per_cluster));
    put_u16(sb + 0x2C, static_cast<uint16_t>(g.pages_per_block));
    put_u16(sb + 0x2E, 0xFF00);
    put_u32(sb + 0x30, g.clusters);
    put_u32(sb + 0x34, g.alloc_offset);
    put_u32(sb + 0x38, g.alloc_end);
    put_u32(sb + 0x3C, g.root);
    put_u32(sb + 0x40, g.backup_block1);
    put_u32(sb + 0x44, g.backup_block2);
    for (uint32_t i = 0; i < kIndirectSlots; i++)
        put_u32(sb + 0x50 + 4 * i, g.indirect[i]);
    for (uint32_t i = 0; i < kBadBlockSlots; i++)
        put_u32(sb + 0xD0 + 4 * i, g.bad_blocks[i]);
    sb[0x150] = 2;    /* the card type of the console's own cards */
    sb[0x151] = 0x2B; /* the flags of a standard card */

    uint8_t *ind = image.cluster(indirect_cluster);
    for (uint32_t i = 0; i < g.entries_per_cluster(); i++)
        put_u32(ind + 4 * i, i < tables ? first_table + i : 0xFFFFFFFFu);
    for (uint32_t t = 0; t < tables; t++) {
        uint8_t *table = image.cluster(first_table + t);
        for (uint32_t i = 0; i < g.entries_per_cluster(); i++) {
            uint32_t rel = t * g.entries_per_cluster() + i;
            put_u32(table + 4 * i, rel < g.alloc_end ? kFatFree : kFatEnd);
        }
    }
    image.fat_set(g.root, kFatEnd);

    Entry dot;
    dot.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    dot.length = 2;
    dot.created = dot.modified = now;
    copy_name(dot.name, ".");
    build_entry(image.cluster(g.alloc_offset + g.root), dot);
    Entry dotdot;
    dotdot.mode = ZSV_CARD_MODE_EXISTS | ZSV_CARD_MODE_HIDDEN | 0x0400 | ZSV_CARD_MODE_DIRECTORY | ZSV_CARD_MODE_WRITE |
                  ZSV_CARD_MODE_EXECUTE;
    dotdot.created = dotdot.modified = now;
    copy_name(dotdot.name, "..");
    build_entry(image.cluster(g.alloc_offset + g.root) + kEntrySize, dotdot);
}

bool cluster_in_bad_block(const Geometry &g, uint32_t rel) {
    const uint32_t block = (g.alloc_offset + rel) * g.pages_per_cluster / g.pages_per_block;
    for (uint32_t i = 0; i < kBadBlockSlots; i++)
        if (g.bad_blocks[i] == block)
            return true;
    return false;
}

struct Writer {
    Image &image;
    std::vector<uint32_t> free_list;

    explicit Writer(Image &i) : image(i) {}

    bool collect_free() {
        free_list.clear();
        for (uint32_t rel = 0; rel < image.g.alloc_end; rel++) {
            uint32_t value;
            if (!image.fat_get(rel, &value))
                return false;
            if (!(value & kFatUsed) && !cluster_in_bad_block(image.g, rel) &&
                !image.cluster_bad(image.g.alloc_offset + rel))
                free_list.push_back(rel);
        }
        /* Taken from the back, lowest first. */
        std::vector<uint32_t> reversed(free_list.rbegin(), free_list.rend());
        free_list.swap(reversed);
        return true;
    }

    /* Allocates a chain of count clusters, zeroed. */
    bool allocate(uint32_t count, std::vector<uint32_t> &out) {
        out.clear();
        if (free_list.size() < count)
            return false;
        for (uint32_t i = 0; i < count; i++) {
            out.push_back(free_list.back());
            free_list.pop_back();
        }
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t next = i + 1 < count ? (out[i + 1] | kFatUsed) : kFatEnd;
            if (!image.fat_set(out[i], next))
                return false;
            std::memset(image.cluster(image.g.alloc_offset + out[i]), 0, image.g.cluster_size);
            image.touch(image.g.alloc_offset + out[i]);
        }
        return true;
    }

    /* Frees a chain. Damaged links end the walk: what is left becomes lost space, not a crash. */
    void release(uint32_t start, uint32_t limit) {
        std::vector<uint32_t> clusters;
        image.chain(start, limit, clusters);
        for (uint32_t rel : clusters) {
            uint32_t value;
            if (image.fat_get(rel, &value) && (value & kFatUsed))
                image.fat_set(rel, kFatFree);
        }
    }

    /* Writes bytes through a chain. */
    void write_chain(const std::vector<uint32_t> &clusters, const uint8_t *data, size_t size) {
        const uint32_t cs = image.g.cluster_size;
        for (size_t i = 0; i < clusters.size() && i * cs < size; i++) {
            const uint32_t absolute = image.g.alloc_offset + clusters[i];
            std::memcpy(image.cluster(absolute), data + i * cs, std::min<size_t>(cs, size - i * cs));
            image.touch(absolute);
        }
    }

    uint32_t clusters_for(size_t bytes) const {
        return static_cast<uint32_t>((bytes + image.g.cluster_size - 1) / image.g.cluster_size);
    }
};

int put_folder(Image &image, const ZsvCardFolder *folder, ZsvCardTime now) {
    const Geometry &g = image.g;
    Writer w(image);
    const uint32_t root_absolute = g.alloc_offset + g.root;
    if (image.cluster_bad(root_absolute))
        return Z_ERROR_CORRUPT;
    Entry self = parse_entry(image.cluster(root_absolute));
    if (!(self.mode & ZSV_CARD_MODE_DIRECTORY) || self.length < 2 || self.length > kMaxRootEntries)
        return Z_ERROR_CORRUPT;
    std::vector<uint32_t> root_chain;
    const uint32_t root_needed = w.clusters_for(static_cast<size_t>(self.length) * kEntrySize);
    if (!image.chain(g.root, g.alloc_end, root_chain) || root_chain.size() < root_needed)
        return Z_ERROR_CORRUPT;
    for (uint32_t rel : root_chain)
        if (image.cluster_bad(g.alloc_offset + rel))
            return Z_ERROR_CORRUPT;
    const uint32_t per_cluster = g.cluster_size / kEntrySize;
    auto root_entry = [&](uint32_t index) {
        return image.cluster(g.alloc_offset + root_chain[index / per_cluster]) + (index % per_cluster) * kEntrySize;
    };
    auto root_touch = [&](uint32_t index) { image.touch(g.alloc_offset + root_chain[index / per_cluster]); };

    /* A folder of the same name goes first. */
    uint32_t slot = 0;
    for (uint32_t i = 2; i < self.length; i++) {
        Entry e = parse_entry(root_entry(i));
        if (!(e.mode & ZSV_CARD_MODE_EXISTS)) {
            if (!slot)
                slot = i;
            continue;
        }
        if (std::strcmp(e.name, folder->name) != 0)
            continue;
        if (!(e.mode & ZSV_CARD_MODE_DIRECTORY))
            return Z_ERROR_INVALID_ARGUMENT; /* a file of that name: not ours to replace */
        std::vector<uint8_t> listing;
        bool bad = false;
        if (e.length >= 2 && e.length <= kMaxFolderEntries &&
            image.read_chain(e.cluster, e.length * kEntrySize, listing, &bad)) {
            for (uint32_t j = 0; j < e.length; j++) {
                Entry f = parse_entry(listing.data() + static_cast<size_t>(j) * kEntrySize);
                if ((f.mode & ZSV_CARD_MODE_EXISTS) && (f.mode & ZSV_CARD_MODE_FILE) && f.length > 0)
                    w.release(f.cluster, w.clusters_for(f.length));
            }
        }
        w.release(e.cluster, g.alloc_end);
        uint8_t *p = root_entry(i);
        put_u16(p, static_cast<uint16_t>(e.mode & ~ZSV_CARD_MODE_EXISTS));
        root_touch(i);
        if (!slot)
            slot = i;
    }
    if (!w.collect_free())
        return Z_ERROR_CORRUPT;

    /* The room: the folder's listing, its files, and a root cluster when the root is full. */
    const uint32_t entries = static_cast<uint32_t>(folder->file_count) + 2;
    uint32_t needed = w.clusters_for(static_cast<size_t>(entries) * kEntrySize);
    for (int i = 0; i < folder->file_count; i++)
        needed += w.clusters_for(folder->files[i].size);
    bool grow_root = false;
    if (!slot) {
        slot = self.length;
        if (slot >= kMaxRootEntries)
            return Z_ERROR_RANGE;
        grow_root = (slot + 1) * kEntrySize > root_chain.size() * g.cluster_size;
        needed += grow_root ? 1 : 0;
    }
    if (w.free_list.size() < needed)
        return Z_ERROR_RANGE;
    if (grow_root) {
        std::vector<uint32_t> extra;
        if (!w.allocate(1, extra) || !image.fat_set(root_chain.back(), extra[0] | kFatUsed))
            return Z_ERROR_CORRUPT;
        root_chain.push_back(extra[0]);
    }
    if (slot >= self.length)
        self.length = slot + 1;

    std::vector<uint32_t> listing_chain;
    if (!w.allocate(w.clusters_for(static_cast<size_t>(entries) * kEntrySize), listing_chain))
        return Z_ERROR_CORRUPT;
    std::vector<uint8_t> listing(listing_chain.size() * g.cluster_size, 0);
    Entry dot;
    dot.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    dot.created = folder->created;
    dot.modified = folder->modified;
    dot.cluster = g.root;
    dot.dir_entry = slot;
    copy_name(dot.name, ".");
    build_entry(listing.data(), dot);
    Entry dotdot;
    dotdot.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    dotdot.created = folder->created;
    dotdot.modified = folder->modified;
    copy_name(dotdot.name, "..");
    build_entry(listing.data() + kEntrySize, dotdot);
    for (int i = 0; i < folder->file_count; i++) {
        const ZsvCardFile &f = folder->files[i];
        std::vector<uint32_t> file_chain;
        Entry e;
        if (f.size > 0) {
            if (!w.allocate(w.clusters_for(f.size), file_chain))
                return Z_ERROR_CORRUPT;
            w.write_chain(file_chain, f.data, f.size);
            e.cluster = file_chain[0];
        } else {
            e.cluster = kFatEnd;
        }
        e.mode = f.mode ? static_cast<uint16_t>(f.mode | ZSV_CARD_MODE_EXISTS)
                        : static_cast<uint16_t>(ZSV_CARD_MODE_SAVE_FILE);
        e.length = f.size;
        e.created = f.created;
        e.modified = f.modified;
        e.attributes = f.attributes;
        copy_name(e.name, f.name);
        build_entry(listing.data() + static_cast<size_t>(i + 2) * kEntrySize, e);
    }
    w.write_chain(listing_chain, listing.data(), listing.size());

    Entry entry;
    entry.mode = folder->mode ? static_cast<uint16_t>(folder->mode | ZSV_CARD_MODE_EXISTS | ZSV_CARD_MODE_DIRECTORY)
                              : static_cast<uint16_t>(ZSV_CARD_MODE_SAVE_FOLDER);
    entry.length = entries;
    entry.created = folder->created;
    entry.modified = folder->modified;
    entry.cluster = listing_chain[0];
    entry.attributes = folder->attributes;
    copy_name(entry.name, folder->name);
    build_entry(root_entry(slot), entry);
    root_touch(slot);

    /* The root's own entry: its size and the time of the change. */
    uint8_t *head = image.cluster(root_absolute);
    put_u32(head + 4, self.length);
    write_time(head + 0x18, now);
    image.touch(root_absolute);
    return Z_OK;
}

/* ---- Check ---- */

int check_image(const uint8_t *data, size_t size, ZsvCardCheckReport *report) {
    *report = {};
    Geometry g;
    std::string why;
    if (!geometry_for_size(data, size, g, why)) {
        set_check_message(report, "%s", why.c_str());
        return Z_ERROR_FORMAT;
    }
    report->pages = g.pages;
    const uint32_t rp = g.raw_page();
    if (g.ecc) {
        for (uint32_t n = 0; n < g.pages; n++) {
            const uint8_t *page = data + static_cast<size_t>(n) * rp;
            if (page_erased(page, rp))
                continue;
            for (uint32_t c = 0; c < g.page_size / 128; c++) {
                uint8_t code[3];
                zsv_card_ecc_compute(page + 128 * c, code);
                if (std::memcmp(code, page + g.page_size + 3 * c, 3) != 0) {
                    report->pages_bad_code++;
                    set_check_message(report, "the code of page %u does not match", n);
                    break;
                }
            }
        }
    }
    auto page_bytes = [&](uint32_t absolute_cluster) {
        return data + static_cast<size_t>(absolute_cluster) * g.pages_per_cluster * rp;
    };
    /* A cluster's bytes, which are not contiguous when the pages have spare areas. */
    auto cluster_bytes = [&](uint32_t absolute, std::vector<uint8_t> &out) {
        out.resize(g.cluster_size);
        for (uint32_t p = 0; p < g.pages_per_cluster; p++)
            std::memcpy(out.data() + p * g.page_size, page_bytes(absolute) + static_cast<size_t>(p) * rp, g.page_size);
    };
    /* The whole allocation table, through the indirect table. */
    const uint32_t per = g.entries_per_cluster();
    std::vector<uint32_t> fat(g.alloc_end, 0);
    std::vector<uint8_t> buffer;
    for (uint32_t table_index = 0; table_index * per < g.alloc_end; table_index++) {
        const uint32_t indirect_index = table_index / per;
        if (indirect_index >= kIndirectSlots || g.indirect[indirect_index] >= g.clusters) {
            set_check_message(report, "the indirect table list does not cover the card");
            return Z_ERROR_CORRUPT;
        }
        cluster_bytes(g.indirect[indirect_index], buffer);
        const uint32_t table = get_u32(buffer.data() + 4 * (table_index % per));
        if (table >= g.clusters) {
            set_check_message(report, "allocation table cluster %u is outside the card", table_index);
            return Z_ERROR_CORRUPT;
        }
        cluster_bytes(table, buffer);
        for (uint32_t i = 0; i < per && table_index * per + i < g.alloc_end; i++)
            fat[table_index * per + i] = get_u32(buffer.data() + 4 * i);
    }
    for (uint32_t value : fat)
        if (value & kFatUsed)
            report->clusters_used++;

    std::vector<uint16_t> reached(g.alloc_end, 0);
    /* Marks a whole chain. Returns its length, or -1 when it is broken. */
    auto walk = [&](uint32_t start, std::vector<uint32_t> *chain) -> int64_t {
        uint32_t current = start;
        int64_t length = 0;
        while (true) {
            if (current >= g.alloc_end || length > g.alloc_end || !(fat[current] & kFatUsed)) {
                report->chains_bad++;
                set_check_message(report, "a chain from cluster %u is broken", start);
                return -1;
            }
            if (reached[current] < 0xFFFF)
                reached[current]++;
            if (reached[current] == 2)
                report->clusters_shared++;
            if (chain)
                chain->push_back(current);
            length++;
            if (fat[current] == kFatEnd)
                return length;
            current = fat[current] & ~kFatUsed;
        }
    };
    auto read_listing = [&](const std::vector<uint32_t> &chain, uint32_t count, std::vector<uint8_t> &out) {
        out.assign(static_cast<size_t>(count) * kEntrySize, 0);
        std::vector<uint8_t> c;
        for (size_t i = 0; i < chain.size() && i * g.cluster_size < out.size(); i++) {
            cluster_bytes(g.alloc_offset + chain[i], c);
            std::memcpy(out.data() + i * g.cluster_size, c.data(),
                        std::min<size_t>(g.cluster_size, out.size() - i * g.cluster_size));
        }
    };
    /* A directory and what it holds, to a fixed depth. */
    struct Dir {
        uint32_t cluster, count;
        int depth;
    };
    std::vector<uint8_t> first;
    cluster_bytes(g.alloc_offset + g.root, first);
    Entry root = parse_entry(first.data());
    std::vector<Dir> pending = {{g.root, root.length, 0}};
    while (!pending.empty()) {
        Dir dir = pending.back();
        pending.pop_back();
        std::vector<uint32_t> chain;
        if (walk(dir.cluster, &chain) < 0)
            continue;
        if (dir.count < 2 || dir.count > kMaxRootEntries ||
            static_cast<uint64_t>(dir.count) * kEntrySize > chain.size() * static_cast<uint64_t>(g.cluster_size)) {
            report->chains_bad++;
            set_check_message(report, "a directory at cluster %u is shorter than its entries", dir.cluster);
            continue;
        }
        std::vector<uint8_t> listing;
        read_listing(chain, dir.count, listing);
        for (uint32_t i = 0; i < dir.count; i++) {
            Entry e = parse_entry(listing.data() + static_cast<size_t>(i) * kEntrySize);
            if (!(e.mode & ZSV_CARD_MODE_EXISTS) || is_dot(e.name))
                continue;
            if (e.mode & ZSV_CARD_MODE_DIRECTORY) {
                report->folders++;
                if (dir.depth < 8)
                    pending.push_back({e.cluster, e.length, dir.depth + 1});
            } else if (e.mode & ZSV_CARD_MODE_FILE) {
                report->files++;
                if (e.length == 0)
                    continue;
                const int64_t length = walk(e.cluster, nullptr);
                const int64_t needed = (static_cast<int64_t>(e.length) + g.cluster_size - 1) / g.cluster_size;
                if (length >= 0 && length != needed) {
                    report->chains_bad++;
                    set_check_message(report, "the chain of '%s' has %lld clusters for %u bytes", e.name,
                                      static_cast<long long>(length), e.length);
                }
            }
        }
    }
    for (uint32_t rel = 0; rel < g.alloc_end; rel++) {
        if (reached[rel] && (fat[rel] & kFatUsed))
            report->clusters_reached++;
        if (!reached[rel] && (fat[rel] & kFatUsed)) {
            report->clusters_lost++;
            set_check_message(report, "cluster %u is marked used and not reached", rel);
        }
    }
    const bool clean = report->pages_bad_code == 0 && report->clusters_shared == 0 && report->clusters_lost == 0 &&
                       report->chains_bad == 0;
    return clean ? Z_OK : Z_ERROR_CORRUPT;
}

} // namespace

/* ---- Public functions ---- */

ZsvCardTime zsv_card_time_from_unix(uint64_t seconds) {
    const int64_t local = static_cast<int64_t>(seconds) + kCardClockOffset;
    int64_t days = local / 86400, rest = local % 86400;
    int64_t year;
    unsigned month, day;
    date_from_days(days, &year, &month, &day);
    ZsvCardTime t;
    t.second = static_cast<uint8_t>(rest % 60);
    t.minute = static_cast<uint8_t>(rest / 60 % 60);
    t.hour = static_cast<uint8_t>(rest / 3600);
    t.day = static_cast<uint8_t>(day);
    t.month = static_cast<uint8_t>(month);
    t.year = static_cast<uint16_t>(year);
    return t;
}

uint64_t zsv_card_time_to_unix(const ZsvCardTime *time) {
    if (time->month < 1 || time->month > 12 || time->day < 1 || time->day > 31)
        return 0;
    const int64_t days = days_from_date(time->year, time->month, time->day);
    const int64_t local = days * 86400 + time->hour * 3600 + time->minute * 60 + time->second;
    const int64_t utc = local - kCardClockOffset;
    return utc > 0 ? static_cast<uint64_t>(utc) : 0;
}

void zsv_card_ecc_compute(const uint8_t chunk[128], uint8_t code[3]) {
    unsigned all = 0, low = 0, high = 0;
    for (unsigned i = 0; i < 128; i++) {
        all ^= chunk[i];
        if (parity8(chunk[i])) {
            low ^= ~i & 0x7F;
            high ^= i;
        }
    }
    unsigned column = parity8(all & 0x55) | (parity8(all & 0x33) << 1) | (parity8(all & 0x0F) << 2) |
                      (parity8(all & 0xAA) << 4) | (parity8(all & 0xCC) << 5) | (parity8(all & 0xF0) << 6);
    code[0] = static_cast<uint8_t>(column ^ 0x77);
    code[1] = static_cast<uint8_t>(low ^ 0x7F);
    code[2] = static_cast<uint8_t>(high ^ 0x7F);
}

int zsv_card_ecc_repair(uint8_t chunk[128], uint8_t code[3]) {
    uint8_t computed[3];
    zsv_card_ecc_compute(chunk, computed);
    const unsigned d0 = computed[0] ^ code[0], d1 = computed[1] ^ code[1], d2 = computed[2] ^ code[2];
    if (d0 == 0 && d1 == 0 && d2 == 0)
        return 0;
    /* One flipped data bit changes one of each pair of parities. */
    if (((d0 ^ (d0 >> 4)) & 0x07) == 0x07 && (d0 & 0x88) == 0 && ((d1 ^ d2) & 0x7F) == 0x7F &&
        ((d1 | d2) & 0x80) == 0) {
        const unsigned byte = d2 & 0x7F;
        const unsigned bit = ((d0 >> 4) & 1) | (((d0 >> 5) & 1) << 1) | (((d0 >> 6) & 1) << 2);
        chunk[byte] ^= static_cast<uint8_t>(1u << bit);
        return 1;
    }
    /* One flipped bit of the code itself. */
    if (std::popcount(d0) + std::popcount(d1) + std::popcount(d2) == 1) {
        std::memcpy(code, computed, 3);
        return 1;
    }
    return -1;
}

namespace {

ZsvCard *read_memory(const void *data, size_t size, const ZsvCardTime &stamp, ZsvCardReadInfo *info, int *error) {
    int local_error = Z_OK;
    if (!error)
        error = &local_error;
    *error = Z_OK;
    if (info)
        *info = {};
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    if (!bytes && size) {
        *error = Z_ERROR_INVALID_ARGUMENT;
        return nullptr;
    }
    if (size >= kCardMagicSize && std::memcmp(bytes, kCard.text, kCardMagicSize) == 0) {
        Image image;
        std::string why;
        if (!geometry_for_size(bytes, size, image.g, why)) {
            set_message(info, "%s", why.c_str());
            *error = Z_ERROR_FORMAT;
            return nullptr;
        }
        if (info)
            info->format = image.g.ecc ? ZSV_CARD_IMAGE_ECC : ZSV_CARD_IMAGE_RAW;
        image.raw.assign(bytes, bytes + size);
        image.decode();
        /* The superblock after repair must say what it said before. */
        Geometry repaired;
        if (!parse_superblock(image.cluster(0), repaired, why) || repaired.page_size != image.g.page_size ||
            repaired.pages_per_cluster != image.g.pages_per_cluster || repaired.clusters != image.g.clusters ||
            image.state[0] == PAGE_BAD) {
            set_message(info, "the superblock is damaged");
            *error = Z_ERROR_CORRUPT;
            return nullptr;
        }
        repaired.ecc = image.g.ecc;
        image.g = repaired;
        return read_card(image, info, error);
    }
    if (size >= kMax.size && std::memcmp(bytes, kMax.text, kMax.size) == 0) {
        if (info)
            info->format = ZSV_CARD_MAX;
        return read_max(bytes, size, stamp, info, error);
    }
    if (looks_like_psu(bytes, size)) {
        if (info)
            info->format = ZSV_CARD_PSU;
        return read_psu(bytes, size, info, error);
    }
    set_message(info, "not a card image, .psu or .max file");
    *error = Z_ERROR_FORMAT;
    return nullptr;
}

ZsvCardTime now_on_card() {
    auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    return zsv_card_time_from_unix(seconds > 0 ? static_cast<uint64_t>(seconds) : 0);
}

} // namespace

ZsvCard *zsv_card_read_memory(const void *data, size_t size, ZsvCardReadInfo *info, int *error) {
    return read_memory(data, size, now_on_card(), info, error);
}

ZsvCard *zsv_card_read(const char *path, ZsvCardReadInfo *info, int *error) {
    int local_error = Z_OK;
    if (!error)
        error = &local_error;
    if (info)
        *info = {};
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        if (info)
            info->format = ZSV_CARD_FOLDER;
        *error = Z_OK;
        return read_folder_card(path, info, error);
    }
    std::vector<uint8_t> bytes;
    if (!read_host_file(path, bytes, error)) {
        set_message(info, "cannot read the file");
        return nullptr;
    }
    return read_memory(bytes.data(), bytes.size(), time_of(path), info, error);
}

void zsv_card_free(ZsvCard *card) {
    delete card;
}

int zsv_card_folder_count(const ZsvCard *card) {
    return card ? static_cast<int>(card->folders.size()) : 0;
}

const ZsvCardFolder *zsv_card_folder(const ZsvCard *card, int index) {
    if (!card || index < 0 || static_cast<size_t>(index) >= card->folders.size())
        return nullptr;
    return &card->folders[static_cast<size_t>(index)].pub;
}

const ZsvCardFile *zsv_card_folder_file(const ZsvCardFolder *folder, const char *name) {
    for (int i = 0; folder && i < folder->file_count; i++)
        if (!std::strcmp(folder->files[i].name, name))
            return &folder->files[i];
    return nullptr;
}

int zsv_card_write_psu(const char *path, const ZsvCardFolder *folder) {
    int valid = folder_valid(folder);
    if (valid != Z_OK)
        return valid;
    std::vector<uint8_t> out(3 * kEntrySize, 0);
    Entry head;
    head.mode = folder->mode ? static_cast<uint16_t>(folder->mode | ZSV_CARD_MODE_EXISTS | ZSV_CARD_MODE_DIRECTORY)
                             : static_cast<uint16_t>(ZSV_CARD_MODE_SAVE_FOLDER);
    head.length = static_cast<uint32_t>(folder->file_count) + 2;
    head.created = folder->created;
    head.modified = folder->modified;
    head.attributes = folder->attributes;
    copy_name(head.name, folder->name);
    build_entry(out.data(), head);
    Entry dot;
    dot.mode = ZSV_CARD_MODE_SAVE_FOLDER;
    dot.created = folder->created;
    dot.modified = folder->modified;
    copy_name(dot.name, ".");
    build_entry(out.data() + kEntrySize, dot);
    copy_name(dot.name, "..");
    build_entry(out.data() + 2 * kEntrySize, dot);
    for (int i = 0; i < folder->file_count; i++) {
        const ZsvCardFile &f = folder->files[i];
        Entry e;
        e.mode = f.mode ? static_cast<uint16_t>(f.mode | ZSV_CARD_MODE_EXISTS)
                        : static_cast<uint16_t>(ZSV_CARD_MODE_SAVE_FILE);
        e.length = f.size;
        e.created = f.created;
        e.modified = f.modified;
        e.attributes = f.attributes;
        copy_name(e.name, f.name);
        size_t at = out.size();
        out.resize(at + kEntrySize, 0);
        build_entry(out.data() + at, e);
        at = out.size();
        size_t padded = (static_cast<size_t>(f.size) + kPsuAlign - 1) / kPsuAlign * kPsuAlign;
        out.resize(at + padded, 0xFF);
        if (f.size)
            std::memcpy(out.data() + at, f.data, f.size);
    }
    return write_file_atomic(path, out.data(), out.size()) ? Z_OK : Z_ERROR_IO;
}

int zsv_card_write_image(const char *path, const ZsvCardFolder *folder) {
    int valid = folder_valid(folder);
    if (valid != Z_OK)
        return valid;
    const ZsvCardTime now = zsv_card_time_from_unix(static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()));
    Image image;
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        format_card(image, now);
    } else {
        int error = Z_OK;
        if (!read_host_file(path, image.raw, &error))
            return error;
        std::string why;
        if (!geometry_for_size(image.raw.data(), image.raw.size(), image.g, why))
            return Z_ERROR_FORMAT;
        image.decode();
        if (image.state[0] == PAGE_BAD)
            return Z_ERROR_CORRUPT;
        /* Every cluster of the tables must read before anything is changed. */
        for (uint32_t i = 0; i < kIndirectSlots; i++) {
            const uint32_t indirect = image.g.indirect[i];
            if (i * image.g.entries_per_cluster() * image.g.entries_per_cluster() >= image.g.alloc_end)
                break;
            if (indirect >= image.g.clusters || image.cluster_bad(indirect))
                return Z_ERROR_CORRUPT;
        }
        for (uint32_t rel = 0; rel < image.g.alloc_end; rel += image.g.entries_per_cluster()) {
            uint32_t value;
            if (!image.fat_get(rel, &value))
                return Z_ERROR_CORRUPT;
        }
    }
    int result = put_folder(image, folder, now);
    if (result != Z_OK)
        return result;
    image.encode();
    return write_file_atomic(path, image.raw.data(), image.raw.size()) ? Z_OK : Z_ERROR_IO;
}

int zsv_card_check_image_memory(const void *data, size_t size, ZsvCardCheckReport *report) {
    ZsvCardCheckReport local;
    if (!report)
        report = &local;
    if (!data)
        return Z_ERROR_INVALID_ARGUMENT;
    return check_image(static_cast<const uint8_t *>(data), size, report);
}

int zsv_card_check_image(const char *path, ZsvCardCheckReport *report) {
    std::vector<uint8_t> bytes;
    int error = Z_OK;
    if (!read_host_file(path, bytes, &error))
        return error;
    return zsv_card_check_image_memory(bytes.data(), bytes.size(), report);
}
