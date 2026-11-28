/* The translation sample (tests/data/x1_translation_sample) mounted over the user's converted
 * data as a session mounts a mod: the mod folder and the same mod packed (zmod pack), each with
 * the generated layer that its text tables and its glyph patch give.
 *
 * What is checked, for the folder and for the pack:
 *   - the layer: two rows change two texts (a table of the program and a script volume), the
 *     glyph patch is drawn, and nothing is left out
 *   - the menu text: the row of text/battle.csv changes the name of the first battle command,
 *     x1_text and a table cell give the new text, and every other text of every table is the
 *     same as without the mod
 *   - the dialogue line: the script volume ST0210 read through the game's file layer holds the
 *     new literal, its other literals and its other class files are those of the main pack
 *   - the glyph: the font twin that the font glue selects for data\font1.tex has the sample's
 *     glyph in cell 3952 (#b0), every other pixel of the four sheets is the original's, and the
 *     font file's width table differs in the glyph's slot only
 *   - the main pack is not touched: its size and time are those before the run, and its own
 *     entries are the original ones
 *
 *   test_x1_translation <x1.project.zpk> <mod folder> <mod pack> <layer cache folder>
 *
 * Exit code 77 when the user's data or the mod pack is not there. */
#include "x1_files.h"
#include "x1_font.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zmod_games.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define VOLUME "data\\scene\\ST0210.evt"
#define FONT "data\\font1.tex"
#define LITERAL_CLASS "ST0210"
#define LITERAL 49
#define NEW_LINE "TRANSLATION SAMPLE: a mod replaced this line. Test glyph: #b0 #b0 #b0"
#define NEW_MENU "Test Punch"
#define GLYPH_CELL 3952
#define GLYPH_SLOT 80
#define CELL_W 20
#define CELL_H 24
#define WIDTH_TABLE 0x78040

static int checks, failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

/* A cell as the game fills it from the tables: the first battle command's name. */
static const char *menu_cell = X1_TEXT_CELL(X1_TEXT_OV01_ETH_NAME_KNUCKLE_TEXT);
static const X1TextCell test_cells[] = {X1_TEXT_POINTER_CELL(menu_cell, X1_TEXT_OV01_ETH_NAME_KNUCKLE_TEXT)};
X1_TEXT_CELLS(test_cells)

typedef struct Bytes {
    unsigned char *data;
    size_t size;
} Bytes;

static Bytes read_path(ZfsSystem *fs, const char *path) {
    Bytes b = {0, 0};
    ZfsFile *f = zfs_open(fs, path);
    if (!f)
        return b;
    b.size = (size_t)zfs_size(f);
    b.data = malloc(b.size ? b.size : 1);
    if (zfs_read(f, 0, b.data, (int64_t)b.size) != Z_OK) {
        free(b.data);
        b.data = 0;
        b.size = 0;
    }
    zfs_close(f);
    return b;
}

static unsigned le16(const unsigned char *p) {
    return p[0] | (unsigned)p[1] << 8;
}
static unsigned le32(const unsigned char *p) {
    return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}
static unsigned be16(const unsigned char *p) {
    return (unsigned)p[0] << 8 | p[1];
}

/* ---- The script volume: an FL00 container of class files ---- */

typedef struct Entry {
    char name[64];
    const unsigned char *data;
    size_t size;
} Entry;

static int volume_entries(const Bytes *v, Entry *out, int max) {
    if (v->size < 12 || memcmp(v->data, "FL00", 4) != 0)
        return -1;
    int count = 0;
    size_t at = 12;
    for (unsigned g = 0, groups = le16(v->data + 6); g < groups; g++) {
        unsigned entries = le16(v->data + at + 6);
        at += 8;
        for (unsigned e = 0; e < entries && count < max; e++, at += 16, count++) {
            unsigned name = le32(v->data + at), length = le16(v->data + at + 4);
            snprintf(out[count].name, sizeof(out[count].name), "%.*s", (int)length, (const char *)v->data + name);
            out[count].data = v->data + le32(v->data + at + 8);
            out[count].size = le32(v->data + at + 12);
        }
    }
    return count;
}

/* The text of each string literal of a class file, by constant number (null elsewhere). Returns
 * the number of constants, or -1. */
static int class_literals(const Entry *cls, const char **texts, size_t *lengths, int max) {
    const unsigned char *p = cls->data;
    if (cls->size < 10 || be16(p) != 0xCAFE)
        return -1;
    int count = (int)be16(p + 8);
    if (count > max)
        return -1;
    const unsigned char *utf8[4096] = {0};
    unsigned utf8_length[4096] = {0}, string_of[4096] = {0};
    size_t at = 10;
    for (int i = 1; i < count; i++) {
        unsigned tag = p[at];
        switch (tag) {
        case 1:
            utf8[i] = p + at + 3;
            utf8_length[i] = be16(p + at + 1);
            at += 3 + utf8_length[i];
            break;
        case 3:
        case 4: at += 5; break;
        case 5:
        case 6:
            at += 9;
            i++;
            break;
        case 7: at += 3; break;
        case 8:
            string_of[i] = be16(p + at + 1);
            at += 3;
            break;
        case 9:
        case 10:
        case 11:
        case 12: at += 5; break;
        default: return -1;
        }
    }
    for (int i = 0; i < count; i++) {
        texts[i] = 0;
        lengths[i] = 0;
        if (string_of[i] && string_of[i] < 4096 && utf8[string_of[i]]) {
            texts[i] = (const char *)utf8[string_of[i]];
            lengths[i] = utf8_length[string_of[i]] ? utf8_length[string_of[i]] - 1 : 0;
        }
    }
    return count;
}

static void check_volume(ZfsSystem *original, ZfsSystem *overridden) {
    Bytes before = read_path(original, VOLUME), after = read_path(overridden, VOLUME);
    CHECK(before.data && after.data);
    if (!before.data || !after.data)
        return;
    CHECK(after.size != before.size);
    Entry a[16], b[16];
    int na = volume_entries(&before, a, 16), nb = volume_entries(&after, b, 16);
    CHECK(na > 0 && na == nb);
    int replaced = 0;
    for (int i = 0; i < na && i < nb; i++) {
        CHECK(strcmp(a[i].name, b[i].name) == 0);
        int is_main = strcmp(a[i].name, LITERAL_CLASS ".class") == 0;
        if (!is_main) {
            /* The other classes of the volume are the original bytes. */
            CHECK(a[i].size == b[i].size && memcmp(a[i].data, b[i].data, a[i].size) == 0);
            continue;
        }
        static const char *ta[4096], *tb[4096];
        static size_t la[4096], lb[4096];
        int ca = class_literals(&a[i], ta, la, 4096), cb = class_literals(&b[i], tb, lb, 4096);
        CHECK(ca > LITERAL && cb == ca + 1); /* the new text is one more constant */
        for (int k = 0; k < ca && cb > 0; k++) {
            if (k == LITERAL) {
                CHECK(tb[k] && lb[k] == strlen(NEW_LINE) && memcmp(tb[k], NEW_LINE, lb[k]) == 0);
                CHECK(tb[k] && tb[k][lb[k]] == 0); /* the terminator the game's loader relies on */
                replaced += tb[k] && memcmp(tb[k], NEW_LINE, strlen(NEW_LINE)) == 0;
                continue;
            }
            CHECK((ta[k] == 0) == (tb[k] == 0));
            if (ta[k] && tb[k])
                CHECK(la[k] == lb[k] && memcmp(ta[k], tb[k], la[k]) == 0);
        }
    }
    CHECK(replaced == 1);
    free(before.data);
    free(after.data);
}

/* ---- The font ---- */

/* The rows of the sample's glyph patch, as coverage (0, 85, 170, 255). */
static int read_glyph(const char *mod, unsigned char *coverage) {
    char path[1200], line[256];
    snprintf(path, sizeof(path), "%s/text/glyphs/font1.txt", mod);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    int rows = 0;
    while (fgets(line, sizeof(line), f) && rows < CELL_H) {
        if (line[0] != '|')
            continue;
        for (int x = 0; x < CELL_W; x++) {
            const char *level = strchr(" .+#", line[1 + x]);
            coverage[rows * CELL_W + x] = (unsigned char)(level ? (level - " .+#") * 85 : 0);
        }
        rows++;
    }
    fclose(f);
    return rows == CELL_H;
}

static unsigned char *copy_sheets(int *count, int *width, int *height) {
    *count = x1_font_twin_sheets(width, height);
    size_t sheet = (size_t)*width * (size_t)*height;
    unsigned char *copy = malloc(sheet * (size_t)(*count ? *count : 1));
    for (int s = 0; s < *count; s++)
        memcpy(copy + sheet * (size_t)s, x1_font_twin_coverage(s), sheet);
    return copy;
}

static void check_font(ZfsSystem *original, ZfsSystem *overridden, const char *sample) {
    unsigned char glyph[CELL_W * CELL_H];
    CHECK(read_glyph(sample, glyph));
    int count = 0, w = 0, h = 0, count2 = 0, w2 = 0, h2 = 0;
    x1_files_set_system(original);
    CHECK(x1_font_twin_select(FONT) == Z_OK);
    unsigned char *before = copy_sheets(&count, &w, &h);
    x1_files_set_system(overridden);
    CHECK(x1_font_twin_select(FONT) == Z_OK);
    unsigned char *after = copy_sheets(&count2, &w2, &h2);
    CHECK(count == 4 && count2 == count && w2 == w && h2 == h);
    if (count == 4 && count2 == count && w2 == w && h2 == h) {
        int sheet = GLYPH_CELL / 1024, x0 = GLYPH_CELL % 32 * CELL_W, y0 = GLYPH_CELL / 32 % 32 * CELL_H;
        long other = 0, cell = 0, ink = 0;
        for (int s = 0; s < count; s++)
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    size_t at = ((size_t)s * (size_t)h + (size_t)y) * (size_t)w + (size_t)x;
                    int inside = s == sheet && x >= x0 && x < x0 + CELL_W && y >= y0 && y < y0 + CELL_H;
                    if (!inside) {
                        other += before[at] != after[at];
                        continue;
                    }
                    cell += after[at] != glyph[(y - y0) * CELL_W + x - x0];
                    ink += after[at] != 0;
                }
        CHECK(other == 0);
        CHECK(cell == 0);
        CHECK(ink > 50);
    }
    x1_font_twin_drop();
    x1_files_set_system(0);
    free(before);
    free(after);

    /* The width table of the font file: the glyph's slot holds its inked columns, 3 to 16. */
    Bytes a = read_path(original, FONT), b = read_path(overridden, FONT);
    CHECK(a.size == b.size && a.size >= WIDTH_TABLE + 512);
    if (a.size == b.size && a.size >= WIDTH_TABLE + 512) {
        int differ = 0;
        for (int slot = 0; slot < 256; slot++)
            differ += memcmp(a.data + WIDTH_TABLE + slot * 2, b.data + WIDTH_TABLE + slot * 2, 2) != 0;
        CHECK(differ == 1);
        CHECK(b.data[WIDTH_TABLE + GLYPH_SLOT * 2] == 3 && b.data[WIDTH_TABLE + GLYPH_SLOT * 2 + 1] == 16);
    }
    free(a.data);
    free(b.data);
}

/* ---- The text tables ---- */

static void check_text(ZfsSystem *original, ZfsSystem *overridden) {
    static char *saved[X1_TEXT_COUNT];
    CHECK(x1_text_mount(original, X1_TEXT_LANGUAGE) == 0);
    CHECK(strcmp(menu_cell, NEW_MENU) != 0);
    for (int i = 0; i < X1_TEXT_COUNT; i++) {
        const char *text = x1_text((X1TextId)i);
        saved[i] = malloc(strlen(text) + 1);
        strcpy(saved[i], text);
    }
    CHECK(x1_text_mount(overridden, X1_TEXT_LANGUAGE) == 0);
    int changed = 0;
    for (int i = 0; i < X1_TEXT_COUNT; i++) {
        const char *text = x1_text((X1TextId)i);
        if (i == X1_TEXT_OV01_ETH_NAME_KNUCKLE_TEXT)
            CHECK(strcmp(text, NEW_MENU) == 0);
        changed += strcmp(text, saved[i]) != 0;
        free(saved[i]);
    }
    CHECK(changed == 1);
    CHECK(strcmp(menu_cell, NEW_MENU) == 0);
}

static void layer_note(void *user, const char *text) {
    (void)user;
    fprintf(stderr, "layer: %s\n", text);
    failures++;
}

/* The game's packs, and the mod as a session mounts it: the mod (a folder by the keys of its files'
 * places, zmod.h) and its generated layer above it. */
static ZfsSystem *mount_game(const char *project_pack, const char *mod, const char *cache) {
    ZfsSystem *fs = zfs_create(1);
    if (zfs_mount_pack(fs, MAIN_PACK, 0, 0) != Z_OK || zfs_mount_pack(fs, RENDER_PACK, 0, 0) != Z_OK ||
        zfs_mount_pack(fs, project_pack, -1, 0) != Z_OK) {
        zfs_destroy(fs);
        return 0;
    }
    if (!mod)
        return fs;
    const ZGameModule *const *games = 0;
    zmod_project_games(&games);
    ZmodList *mods = zmod_list_create();
    zmod_list_add(mods, mod, "x1");
    const int mounted = zmod_mount(fs, mods, zlog_channel("test"));
    ZmodLayerJob job;
    memset(&job, 0, sizeof(job));
    job.game = games[0];
    job.mods = mods;
    job.main_pack = MAIN_PACK;
    job.project_pack = project_pack;
    job.cache_folder = cache;
    job.note = layer_note;
    const int prepared = mounted == 1 ? zmod_layer_prepare(&job) : Z_ERROR_NOT_FOUND;
    CHECK(prepared == Z_OK && job.needed);
    /* A layer found in the cache was counted when it was built. */
    CHECK(!job.built || (job.texts == 2 && job.text_files == 2 && job.glyph_patches == 1));
    if (prepared != Z_OK || !job.needed || zfs_mount_pack(fs, job.path, ZMOD_LAYER_PRIORITY, 0) != Z_OK) {
        fprintf(stderr, "cannot mount the mod %s with its layer: %s\n", mod, job.error);
        zmod_list_destroy(mods);
        zfs_destroy(fs);
        return 0;
    }
    zmod_list_destroy(mods);
    return fs;
}

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: test_x1_translation <x1.project.zpk> <mod folder> <mod pack> <layer cache folder>\n");
        return 2;
    }
    struct stat main_before, main_after, folder;
    if (stat(MAIN_PACK, &main_before) != 0 || stat(argv[2], &folder) != 0 || stat(argv[3], &folder) != 0) {
        printf("skipped: the user's data or the sample mod is not there\n");
        return 77;
    }
    ZfsSystem *original = mount_game(argv[1], 0, 0);
    CHECK(original != 0);
    for (int form = 0; form < 2 && original; form++) {
        ZfsSystem *overridden = mount_game(argv[1], argv[2 + form], argv[4]);
        CHECK(overridden != 0);
        if (!overridden)
            continue;
        check_text(original, overridden);
        check_volume(original, overridden);
        check_font(original, overridden, argv[2]);
        zfs_destroy(overridden);
    }

    /* The main pack keeps its own entries and is not written. */
    int error = 0;
    ZpkPack *pack = zpk_open(MAIN_PACK, &error);
    CHECK(pack != 0);
    if (pack && original) {
        Bytes mounted = read_path(original, VOLUME);
        int64_t index = zpk_find(pack, VOLUME, 0);
        ZpkEntryInfo info;
        CHECK(index >= 0 && zpk_entry_info(pack, (uint64_t)index, &info) == Z_OK && info.size == mounted.size);
        free(mounted.data);
        zpk_close(pack);
    }
    if (original)
        zfs_destroy(original);
    CHECK(stat(MAIN_PACK, &main_after) == 0 && main_after.st_size == main_before.st_size &&
          main_after.st_mtime == main_before.st_mtime);

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
