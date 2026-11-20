/*
 * Scans the float data of the user's pack for words that the host and the console read
 * differently: an exponent field of all ones, an infinity or a NaN to the host and a number to
 * the console (zgs_console_float.h, rule R1).
 *
 * Every entry of the main pack except the movies and the scene archives (byte copies of other
 * files) is read, expanded when it is an ARX stream as the file layer does, and every aligned
 * word is examined.
 * A word counts as a float hit when its exponent field is all ones and its neighbours look like
 * floats (three of the four words around it are 0, have an exponent between 2^-31 and 2^32, or
 * are themselves an infinity, a default NaN or the console's largest magnitude), so that the
 * small negative integers of tables (0xffffffff is -1) are left out. Pairs of 16-bit integers
 * whose high half is near -1 or 32767 and whose low half is small (packed key and index data,
 * 0xffff0002) are left out as well. The hits are reported by file format (the extension), with the first files and
 * offsets of each.
 *
 * Then the test checks the formats whose readers follow the console for such words: the camera
 * zone normals of MC_UTK05.id are there, as the collision reader expects.
 *
 * Last it walks the model twins of the render pack beside the main pack (x1_model_twin.h) and
 * fails on an infinity or a NaN in any vertex array: positions, second texture coordinates,
 * normals, float colors, face normals, joint weights and morph targets. The converter writes
 * the words the console reads as numbers near 2^128 as finite stand-ins (x1_model_twin.cpp,
 * wide_normals), so none may reach the renderer.
 *
 * Usage: test_x1_float_data_scan [pack] [--all] [--word XXXXXXXX] [--render render.zpk]
 * (--all lists every hit file, --word every offset of one hit word, --render the render pack
 * when it is not beside the main pack).
 * Exit code 77 means that the pack is not there and the test was skipped.
 */
#include "main/xgl_timer0.h"
#include "zohar/zfs.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define MAX_FORMATS 256
#define ARX_MAGIC 0x585241u
#define MAX_EXAMPLES 6
#define MAX_WORDS 64

typedef struct FormatStats {
    char extension[16];
    uint64_t files;
    uint64_t bytes;
    uint64_t hit_files;
    uint64_t hits;
    uint64_t positive;   /* 0x7f800000 to 0x7fffffff */
    uint64_t exact_nan;  /* 0x7fc00000 or 0xffc00000 */
    uint64_t exact_inf;  /* 0x7f800000 or 0xff800000 */
    char examples[MAX_EXAMPLES][96];
    int example_count;
    uint32_t words[MAX_WORDS];
    uint64_t word_counts[MAX_WORDS];
    int word_count;
} FormatStats;

static FormatStats formats[MAX_FORMATS];
static const char *current_key;
static int list_word_set;
static uint32_t list_word;
static int format_count;

static FormatStats *format_of(const char *key) {
    const char *dot = strrchr(key, '.');
    const char *slash = strrchr(key, '\\');
    const char *slash2 = strrchr(key, '/');
    char extension[16];
    int i;

    if (slash2 > slash)
        slash = slash2;
    if (dot == 0 || (slash != 0 && dot < slash))
        dot = "(none)";
    else
        dot++;
    for (i = 0; i < 15 && dot[i]; i++)
        extension[i] = (char)((dot[i] >= 'A' && dot[i] <= 'Z') ? dot[i] - 'A' + 'a' : dot[i]);
    extension[i] = 0;
    for (i = 0; i < format_count; i++)
        if (strcmp(formats[i].extension, extension) == 0)
            return &formats[i];
    if (format_count == MAX_FORMATS)
        return &formats[MAX_FORMATS - 1];
    memcpy(formats[format_count].extension, extension, sizeof(extension));
    return &formats[format_count++];
}

static uint32_t word_at(const unsigned char *bytes, size_t index) {
    uint32_t word;
    memcpy(&word, bytes + index * 4, 4);
    return word;
}

/* 0, or a float between 2^-31 and 2^32 in magnitude. */
static int looks_float(uint32_t word) {
    uint32_t exponent = (word >> 23) & 0xff;
    return (word & 0x7fffffffu) == 0 || (exponent >= 96 && exponent <= 159);
}

static int is_wide(uint32_t word) {
    return (word & 0x7f800000u) == 0x7f800000u;
}

/* An ordinary float, or a word a tool or the console writes for an out-of-range float: the
 * host's infinity and default NaN, and the console's largest magnitude. */
static int float_like(uint32_t word) {
    uint32_t magnitude = word & 0x7fffffffu;
    return looks_float(word) || magnitude == 0x7f800000u || magnitude == 0x7fc00000u || magnitude == 0x7fffffffu;
}

/* A pair of 16-bit integers, the high one near -1 or 32767 and the low one small: the most
 * common shape of packed key and index data. */
static int short_pair(uint32_t word) {
    uint32_t high = word >> 16;
    uint32_t low = word & 0xffffu;
    return (high >= 0xfff0u || (high >= 0x7ff0u && high <= 0x7fffu)) && (low < 0x1000u || low >= 0xf000u);
}

/* The float hits of one entry. */
static uint64_t scan(const unsigned char *bytes, size_t size, FormatStats *stats, uint64_t *first_offset,
                     uint32_t *first_word) {
    size_t count = size / 4;
    uint64_t hits = 0;
    size_t i;

    for (i = 0; i < count; i++) {
        uint32_t word = word_at(bytes, i);
        int neighbours = 0;
        int k;

        if (!is_wide(word) || word == 0xffffffffu || short_pair(word))
            continue;
        for (k = -2; k <= 2; k++) {
            if (k == 0 || (k < 0 && i < (size_t)-k) || i + (size_t)k >= count)
                continue;
            neighbours += float_like(word_at(bytes, i + (size_t)k));
        }
        if (neighbours < 3)
            continue;
        if (list_word_set && word == list_word)
            printf("word %08x in %s at 0x%llx\n", word, current_key, (unsigned long long)i * 4);
        if (hits == 0) {
            *first_offset = (uint64_t)i * 4;
            *first_word = word;
        }
        hits++;
        {
            int k2;

            for (k2 = 0; k2 < stats->word_count && stats->words[k2] != word; k2++)
                ;
            if (k2 < stats->word_count)
                stats->word_counts[k2]++;
            else if (stats->word_count < MAX_WORDS) {
                stats->words[stats->word_count] = word;
                stats->word_counts[stats->word_count++] = 1;
            }
        }
        if ((word & 0x80000000u) == 0)
            stats->positive++;
        if ((word & 0x7fffffffu) == 0x7fc00000u)
            stats->exact_nan++;
        if ((word & 0x7fffffffu) == 0x7f800000u)
            stats->exact_inf++;
    }
    return hits;
}

/* The vertex arrays of a model twin of version 2 that hold floats: the section index and the
 * floats per element (positions, second coordinates, normals, float colors, face normals,
 * joint weights, morph targets). */
static const struct {
    int section;
    int floats;
    const char *name;
} kTwinFloatArrays[] = {{4, 4, "positions"},    {5, 1, "second coordinates"}, {6, 3, "normals"},
                        {7, 4, "float colors"}, {10, 3, "face normals"},     {12, 4, "joint weights"},
                        {13, 4, "morph targets"}};
#define TWIN_ARRAYS ((int)(sizeof(kTwinFloatArrays) / sizeof(kTwinFloatArrays[0])))
#define TWIN_HEADER 0x108
#define TWIN_SECTIONS_AT 0x88
#define TWIN_SECTIONS 16

/* The words of a model twin's vertex arrays that are an infinity or a NaN, by array. Returns
 * -1 when the twin's sections lie outside its bytes. */
static int64_t twin_nonfinite(const unsigned char *bytes, size_t size, uint64_t counts[TWIN_ARRAYS],
                              uint64_t *words) {
    int64_t total = 0;
    int a;

    if (size < TWIN_HEADER)
        return -1;
    for (a = 0; a < TWIN_ARRAYS; a++) {
        uint32_t offset = word_at(bytes, (TWIN_SECTIONS_AT + 8 * (size_t)kTwinFloatArrays[a].section) / 4);
        uint32_t count = word_at(bytes, (TWIN_SECTIONS_AT + 8 * (size_t)kTwinFloatArrays[a].section + 4) / 4);
        uint64_t n = (uint64_t)count * (uint64_t)kTwinFloatArrays[a].floats;
        uint64_t k;

        if (count == 0)
            continue;
        if ((offset & 3) != 0 || offset > size || n > (size - offset) / 4)
            return -1;
        *words += n;
        for (k = 0; k < n; k++) {
            float value;

            memcpy(&value, bytes + offset + k * 4, 4);
            if (!isfinite(value)) {
                counts[a]++;
                total++;
            }
        }
    }
    return total;
}

/* Walks the model twins of a render pack. Returns the number of twins with a non-finite
 * vertex value, or -1 when the pack cannot be opened. */
static int64_t scan_twins(const char *path) {
    int error = 0;
    ZpkPack *pack = zpk_open(path, &error);
    uint64_t entries;
    uint64_t index;
    unsigned char *buffer = 0;
    size_t capacity = 0;
    uint64_t twins = 0;
    uint64_t words = 0;
    int64_t bad_twins = 0;
    uint64_t counts[TWIN_ARRAYS] = {0};
    int a;

    if (pack == 0)
        return -1;
    entries = zpk_entry_count(pack);
    for (index = 0; index < entries; index++) {
        ZpkEntryInfo info;
        int64_t found;

        if (zpk_entry_info(pack, index, &info) != 0 || info.size < TWIN_HEADER)
            continue;
        if (info.size > capacity) {
            free(buffer);
            capacity = (size_t)info.size;
            buffer = (unsigned char *)malloc(capacity);
            if (buffer == 0) {
                zpk_close(pack);
                return -1;
            }
        }
        if (zpk_read(pack, index, 0, buffer, 4) != 0 || memcmp(buffer, "ZMD1", 4) != 0 ||
            zpk_read(pack, index, 0, buffer, (size_t)info.size) != 0)
            continue;
        twins++;
        found = twin_nonfinite(buffer, (size_t)info.size, counts, &words);
        if (found < 0) {
            printf("twin %s: the sections lie outside its bytes\n", info.key);
            bad_twins++;
        } else if (found > 0) {
            printf("twin %s: %lld non-finite words in its vertex arrays\n", info.key, (long long)found);
            bad_twins++;
        }
    }
    free(buffer);
    zpk_close(pack);
    printf("render pack %s: %llu model twins, %llu vertex array words\n", path, (unsigned long long)twins,
           (unsigned long long)words);
    for (a = 0; a < TWIN_ARRAYS; a++)
        if (counts[a])
            printf("  %s: %llu non-finite words\n", kTwinFloatArrays[a].name, (unsigned long long)counts[a]);
    if (twins == 0) {
        printf("render pack %s holds no model twin\n", path);
        return 1;
    }
    return bad_twins;
}

/* Scans one file or chunk and records its hits under stats. */
static uint64_t scan_entry(const char *key, FormatStats *stats, const unsigned char *bytes, size_t size, int list_all) {
    uint64_t first_offset = 0;
    uint32_t first_word = 0;
    uint64_t hits = scan(bytes, size, stats, &first_offset, &first_word);

    if (hits == 0)
        return 0;
    stats->hit_files++;
    stats->hits += hits;
    if (list_all)
        printf("hit %s (%s): %llu words, first at 0x%llx = %08x\n", key, stats->extension, (unsigned long long)hits,
               (unsigned long long)first_offset, first_word);
    if (stats->example_count < MAX_EXAMPLES)
        snprintf(stats->examples[stats->example_count++], sizeof(stats->examples[0]), "%s (%llu at 0x%llx: %08x)", key,
                 (unsigned long long)hits, (unsigned long long)first_offset, first_word);
    return hits;
}

/* An effect file is a chain of chunks (formats/effects.md): its hits are recorded by chunk kind,
 * as "esd-lex", "esd-image" and so on, because images and models sit beside the script tables. */
static uint64_t scan_effect(const char *key, FormatStats *stats, const unsigned char *bytes, size_t size,
                            int list_all) {
    static const char *const kinds[11] = {"end", "header", "?", "clut", "image", "script", "lex", "image", "?", "xtx",
                                          "esd"};
    size_t offset = 0;
    uint64_t hits = 0;

    while (offset + 0x40 <= size) {
        uint32_t chunk_size = word_at(bytes, offset / 4);
        int16_t kind;
        char name[32];

        memcpy(&kind, bytes + offset + 8, 2);
        if (kind == 0)
            break;
        if (kind == 1 || kind == 2) {
            offset += 0x40;
            continue;
        }
        if (chunk_size < 0x40 || offset + chunk_size > size)
            break;
        snprintf(name, sizeof(name), "x.%s-%s", stats->extension, kind > 0 && kind <= 10 ? kinds[kind] : "?");
        hits += scan_entry(key, format_of(name), bytes + offset + 0x40, chunk_size - 0x40, list_all);
        offset += chunk_size;
    }
    return hits;
}

int main(int argc, char **argv) {
    const char *path = PACK_PATH;
    const char *render_path = 0;
    char render_beside[1024];
    int64_t bad_twins;
    int list_all = 0;
    int error = 0;
    ZpkPack *pack;
    uint64_t entries;
    uint64_t index;
    unsigned char *buffer = 0;
    size_t capacity = 0;
    int utk05_found = 0;
    uint64_t utk05_hits = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--all") == 0)
            list_all = 1;
        else if (strcmp(argv[i], "--word") == 0 && i + 1 < argc) {
            list_word = (uint32_t)strtoul(argv[++i], 0, 16);
            list_word_set = 1;
        } else if (strcmp(argv[i], "--render") == 0 && i + 1 < argc)
            render_path = argv[++i];
        else
            path = argv[i];
    }
    pack = zpk_open(path, &error);
    if (pack == 0) {
        printf("pack %s not found, skipped\n", path);
        return 77;
    }
    entries = zpk_entry_count(pack);
    for (index = 0; index < entries; index++) {
        ZpkEntryInfo info;
        FormatStats *stats;
        uint64_t hits;

        if (zpk_entry_info(pack, index, &info) != 0 || (info.flags & ZPK_ENTRY_RAW) != 0 || info.size == 0)
            continue;
        stats = format_of(info.key);
        current_key = info.key;
        if (strcmp(stats->extension, "a") == 0)
            continue;
        if (info.size > capacity) {
            free(buffer);
            capacity = (size_t)info.size;
            buffer = (unsigned char *)malloc(capacity);
            if (buffer == 0)
                return 1;
        }
        if (zpk_read(pack, index, 0, buffer, (size_t)info.size) != 0)
            continue;
        stats->files++;
        stats->bytes += info.size;
        if (info.size >= 16 && word_at(buffer, 0) == ARX_MAGIC) {
            size_t expanded_size = (size_t)word_at(buffer, 1) + 4;
            unsigned char *expanded = (unsigned char *)malloc(expanded_size);
            int got;

            if (expanded == 0)
                return 1;
            got = x1_xglArxExtractBounded((u32 *)expanded, expanded_size, (const u32 *)buffer, (size_t)info.size);
            if (got < 0) {
                printf("bad ARX stream %s\n", info.key);
                free(expanded);
                continue;
            }
            hits = scan_entry(info.key, stats, expanded, (size_t)got, list_all);
            free(expanded);
        } else if (strcmp(stats->extension, "esd") == 0 || strcmp(stats->extension, "esp") == 0) {
            hits = scan_effect(info.key, stats, buffer, (size_t)info.size, list_all);
        } else {
            hits = scan_entry(info.key, stats, buffer, (size_t)info.size, list_all);
        }
        if (strstr(info.key, "MC_UTK05.id") != 0) {
            utk05_found = 1;
            utk05_hits = hits;
        }
    }
    free(buffer);
    zpk_close(pack);

    printf("%-8s %7s %12s %9s %9s %9s %9s %9s\n", "format", "files", "bytes", "hitfiles", "hits", "positive",
           "nanword", "infword");
    for (i = 0; i < format_count; i++) {
        FormatStats *stats = &formats[i];
        int k;

        printf("%-8s %7llu %12llu %9llu %9llu %9llu %9llu %9llu\n", stats->extension,
               (unsigned long long)stats->files, (unsigned long long)stats->bytes,
               (unsigned long long)stats->hit_files, (unsigned long long)stats->hits,
               (unsigned long long)stats->positive, (unsigned long long)stats->exact_nan,
               (unsigned long long)stats->exact_inf);
        for (k = 0; k < stats->example_count; k++)
            printf("           %s\n", stats->examples[k]);
        if (stats->word_count > 0) {
            printf("           words:");
            for (k = 0; k < stats->word_count; k++)
                if (stats->word_counts[k] >= 4)
                    printf(" %08x x%llu", stats->words[k], (unsigned long long)stats->word_counts[k]);
            printf("\n");
        }
    }

    /* The premise of the collision reader: the camera zone layer of MC_UTK05.id. */
    printf("MC_UTK05.id: %s, %llu hits\n", utk05_found ? "found" : "missing", (unsigned long long)utk05_hits);
    if (!utk05_found || utk05_hits == 0) {
        printf("FAILED: the collision normals of MC_UTK05.id were not found\n");
        return 1;
    }

    /* The model twins of the render pack beside the main pack. */
    if (render_path == 0) {
        const char *slash = strrchr(path, '/');
        size_t folder = slash ? (size_t)(slash - path) + 1 : 0;

        if (folder + sizeof("render.zpk") > sizeof(render_beside)) {
            printf("FAILED: the path of the main pack is too long\n");
            return 1;
        }
        memcpy(render_beside, path, folder);
        memcpy(render_beside + folder, "render.zpk", sizeof("render.zpk"));
        render_path = render_beside;
    }
    bad_twins = scan_twins(render_path);
    if (bad_twins < 0) {
        printf("FAILED: the render pack %s cannot be read\n", render_path);
        return 1;
    }
    if (bad_twins > 0) {
        printf("FAILED: %lld model twins carry an infinity or a NaN in a vertex array\n", (long long)bad_twins);
        return 1;
    }
    return 0;
}
