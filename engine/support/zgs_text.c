/* The game text tables: reader, accessor and table cells.
 *
 * Table format. A table is the file text\<unit>.<language>.txt of the file system, one per
 * unit of the game (main, ov01 and so on: the game's list). It is a text file of lines:
 *
 *   # a comment                       a line that starts with # is a comment
 *                                     an empty line is skipped
 *   <key> "text" ["more text" ...]    an entry
 *
 * The key is made of lower case letters, digits and underscores. It is followed by one space
 * and one or more C string literals, which are joined as in C. A literal knows the escapes of
 * C: \n \t \r \a \b \f \v \e \\ \" \' \? , octal \ooo with one to three digits and hexadecimal
 * \xhh. The text is a sequence of bytes in the game's own encoding, with its control codes,
 * so a byte above 0x7f or below 0x20 is written as an escape. A zero byte may be part of a
 * text: a font control code takes the next byte as its value. The program knows each entry
 * by the FNV-1a hash of "<unit>.<key>" (the game's identifier header). An entry the program does not know is
 * skipped, an entry it knows but does not find gives the empty string. An entry whose
 * conversions (%d, %s and the others) differ from the ones the program passes is refused,
 * so that a replaced table cannot make a format read arguments that are not there.
 *
 * The tables come from the project data pack, which the session mounts below the user's
 * packs. A file of the same path in a pack or folder mounted above it (an override, such as a
 * translation) is read over the table below it: each entry it has replaces the entry of the
 * same key, and every entry it lacks keeps the string of the table below. A table may thus
 * hold only the entries it changes. Up to MAX_LAYERS files of one path are read, the lowest
 * first. */
#include "engine/zgs_text.h"

#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ZgsTextHashIndex {
    uint64_t hash;
    int id;
};
typedef struct ZgsTextHashIndex HashIndex;

/* The home of the strings of the mounted tables. The game keeps the addresses of its strings
 * in its own memory (window titles, message and tag records), as the original kept the
 * addresses of the strings of its program, and records of a later screen reuse that memory
 * without clearing it, so parts of those addresses stay behind in it. A static home gives each
 * string the same address in every run, as the program's own literals have, and a replay then
 * leaves the same bytes in the game's memory. Tables that do not fit are read into the heap.
 * One game runs in a process, so the games share the home. */
#define ARENA_BYTES ((size_t)2 << 20)
static char arena[ARENA_BYTES];
static size_t arena_used;

static char *text_alloc(size_t size) {
    if (size <= ARENA_BYTES - arena_used) {
        char *p = arena + arena_used;
        arena_used += (size + 15) & ~(size_t)15;
        if (arena_used > ARENA_BYTES)
            arena_used = ARENA_BYTES;
        return p;
    }
    return malloc(size);
}

static void text_free(char *p) {
    if (p && (p < arena || p >= arena + ARENA_BYTES))
        free(p);
}

static int channel(const ZgsTextGame *game) {
    ZgsTextState *s = game->state;
    if (!s->channel_ready) {
        s->channel = zlog_channel(game->channel);
        s->channel_ready = 1;
    }
    return s->channel;
}

static void fault(const ZgsTextGame *game) {
    __atomic_add_fetch(&game->state->faults, 1, __ATOMIC_RELAXED);
}

int zgs_text_fault_count(const ZgsTextGame *game) {
    return __atomic_load_n(&game->state->faults, __ATOMIC_RELAXED);
}

const char *zgs_text(const ZgsTextGame *game, int id) {
    ZgsTextState *s = game->state;
    unsigned int index = (unsigned int)id;
    if (!s->slots) {
        /* Before the first mount there is no string and nothing to note the read in. */
        if (!__atomic_exchange_n(&s->early_read, 1, __ATOMIC_RELAXED)) {
            fault(game);
            zlog_write(channel(game), ZLOG_ERROR, "text %d was read before the tables were mounted", id);
        }
        return "";
    }
    if (index < (unsigned int)game->count) {
        const char *text = s->slots[index];
        if (text)
            return text;
    } else {
        index = game->count;
    }
    if (!__atomic_exchange_n(&s->reported[index], 1, __ATOMIC_RELAXED)) {
        fault(game);
        if (index < game->count)
            zlog_write(channel(game), ZLOG_ERROR, "text %d of unit %s (key hash %016llx) has no string", (int)id,
                       game->units[game->keys[index].unit], (unsigned long long)game->keys[index].hash);
        else
            zlog_write(channel(game), ZLOG_ERROR, "text %d is not an identifier", (int)id);
    }
    return "";
}

/* ---- Cells */

static void fill_cell(const ZgsTextGame *game, const ZgsTextCell *cell) {
    ZgsTextState *s = game->state;
    unsigned int index = (unsigned int)cell->id;
    const char *text = s->slots && index < (unsigned int)game->count ? s->slots[index] : 0;
    if (cell->pointer) {
        *cell->pointer = text ? text : "";
        return;
    }
    if (!cell->array || cell->size == 0)
        return;
    if (!text) {
        cell->array[0] = 0;
        return;
    }
    /* A text may fill its array to the last byte, without a terminator: the original has such
     * arrays (char list[20] with a string of 20 characters) and reads them by their size. */
    size_t length = s->lengths[index];
    if (length > cell->size) {
        /* Too long: cut, and terminated, since nothing says the reader goes by the size. */
        fault(game);
        zlog_write(channel(game), ZLOG_ERROR,
                   "text %d of unit %s (key hash %016llx) is %zu bytes long and its array holds %zu: it is cut",
                   (int)cell->id, game->units[game->keys[index].unit],
                   (unsigned long long)game->keys[index].hash, length, cell->size);
        length = cell->size - 1;
    }
    memcpy(cell->array, text, length);
    memset(cell->array + length, 0, cell->size - length);
}

void zgs_text_register_cells(const ZgsTextGame *game, const ZgsTextCellList *list) {
    ZgsTextState *s = game->state;
    if (s->cell_list_count >= ZGS_TEXT_MAX_CELL_LISTS) {
        fault(game);
        zlog_write(channel(game), ZLOG_ERROR, "more than %d files register text cells", ZGS_TEXT_MAX_CELL_LISTS);
        return;
    }
    s->cell_lists[s->cell_list_count++] = list;
    for (size_t i = 0; i < list->count; i++)
        fill_cell(game, &list->cells[i]);
}

static void fill_all(const ZgsTextGame *game, const char *start, const char *stop) {
    ZgsTextState *s = game->state;
    for (int l = 0; l < s->cell_list_count; l++) {
        const ZgsTextCellList *list = s->cell_lists[l];
        for (size_t i = 0; i < list->count; i++) {
            const ZgsTextCell *cell = &list->cells[i];
            const char *at = cell->pointer ? (const char *)cell->pointer : cell->array;
            if (start && (at < start || at >= stop))
                continue;
            fill_cell(game, cell);
        }
    }
}

void zgs_text_fill_range(const ZgsTextGame *game, const void *start, const void *stop) {
    if (start && stop && stop > start)
        fill_all(game, (const char *)start, (const char *)stop);
}

/* ---- Reading a table */

static uint64_t fnv1a64(const char *a, const char *b, size_t b_length) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (; *a; a++)
        h = (h ^ (unsigned char)*a) * 0x100000001B3ull;
    h = (h ^ (unsigned char)'.') * 0x100000001B3ull;
    for (size_t i = 0; i < b_length; i++)
        h = (h ^ (unsigned char)b[i]) * 0x100000001B3ull;
    return h;
}

static int compare_hash(const void *left, const void *right) {
    const HashIndex *a = left, *b = right;
    return a->hash < b->hash ? -1 : a->hash > b->hash ? 1 : 0;
}

static int find_id(const ZgsTextGame *game, uint64_t hash) {
    const HashIndex *hash_index = game->state->hash_index;
    size_t count = (size_t)game->count;
    size_t low = 0, high = count;
    while (low < high) {
        size_t mid = (low + high) / 2;
        if (hash_index[mid].hash < hash)
            low = mid + 1;
        else
            high = mid;
    }
    return low < count && hash_index[low].hash == hash ? hash_index[low].id : -1;
}

static int hex_digit(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* Decodes the literals of [p, end) into out. Returns the number of bytes written, or -1 for a
 * malformed value. */
static long decode_literals(const char *p, const char *end, char *out) {
    long n = 0;
    int pieces = 0;
    for (;;) {
        while (p < end && (*p == ' ' || *p == '\t'))
            p++;
        if (p >= end)
            return pieces ? n : -1;
        if (*p != '"')
            return -1;
        p++;
        pieces++;
        for (;;) {
            if (p >= end)
                return -1;
            int c = (unsigned char)*p++;
            if (c == '"')
                break;
            if (c != '\\') {
                out[n++] = (char)c;
                continue;
            }
            if (p >= end)
                return -1;
            c = (unsigned char)*p++;
            switch (c) {
            case 'n': out[n++] = '\n'; break;
            case 't': out[n++] = '\t'; break;
            case 'r': out[n++] = '\r'; break;
            case 'a': out[n++] = '\a'; break;
            case 'b': out[n++] = '\b'; break;
            case 'f': out[n++] = '\f'; break;
            case 'v': out[n++] = '\v'; break;
            case 'e': out[n++] = 27; break;
            case '\\': case '"': case '\'': case '?': out[n++] = (char)c; break;
            case 'x': {
                int value = 0, digits = 0, d;
                while (p < end && (d = hex_digit((unsigned char)*p)) >= 0) {
                    value = (value * 16 + d) & 0xFF;
                    p++;
                    digits++;
                }
                if (!digits)
                    return -1;
                out[n++] = (char)value;
                break;
            }
            default:
                if (c >= '0' && c <= '7') {
                    int value = c - '0';
                    for (int k = 0; k < 2 && p < end && *p >= '0' && *p <= '7'; k++)
                        value = value * 8 + (*p++ - '0');
                    out[n++] = (char)(value & 0xFF);
                    break;
                }
                return -1;
            }
        }
    }
}

/* The conversions of a format, as tools/port/text_pass.py writes them: the letters of
 * every conversion except %%. */
static void conversions_of(const char *text, size_t length, char *out, size_t size) {
    size_t n = 0;
    for (const char *p = text; p < text + length; p++) {
        if (*p != '%')
            continue;
        const char *q = p + 1;
        while (*q && strchr("-+ #0", *q))
            q++;
        if (*q == '*')
            q++;
        else
            while (*q >= '0' && *q <= '9')
                q++;
        if (*q == '.') {
            q++;
            if (*q == '*')
                q++;
            else
                while (*q >= '0' && *q <= '9')
                    q++;
        }
        if ((q[0] == 'h' && q[1] == 'h') || (q[0] == 'l' && q[1] == 'l'))
            q += 2;
        else if (*q && strchr("hljztL", *q))
            q++;
        if (*q && strchr("diouxXeEfFgGaAcspn%", *q)) {
            if (*q != '%' && n + 1 < size)
                out[n++] = *q;
            p = q;
        }
    }
    out[n] = 0;
}

/* Reads one file of a table over what the files below it gave. Returns the number of entries
 * it gave, or -1 when it cannot be read. */
static int read_table_file(const ZgsTextGame *game, ZfsFile *file, const char *path, int unit, char **storage_slot) {
    ZgsTextState *s = game->state;
    int64_t size = zfs_size(file);
    char *source = malloc((size_t)size + 1);
    char *text = text_alloc((size_t)size + 1);
    if (!source || !text || zfs_read(file, 0, source, size) != Z_OK) {
        zlog_write(channel(game), ZLOG_ERROR, "the text table %s cannot be read", path);
        fault(game);
        free(source);
        text_free(text);
        return -1;
    }
    text_free(*storage_slot);
    *storage_slot = text;
    s->file_stamp++;
    size_t used = 0;
    int line = 0, given = 0;
    for (const char *p = source, *end = source + size; p < end; line++) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        if (!eol)
            eol = end;
        const char *stop = eol > p && eol[-1] == '\r' ? eol - 1 : eol;
        const char *key = p;
        p = eol + 1;
        if (stop == key || key[0] == '#')
            continue;
        const char *key_end = key;
        while (key_end < stop && *key_end != ' ' && *key_end != '\t')
            key_end++;
        long length = key_end < stop ? decode_literals(key_end, stop, text + used) : -1;
        if (length < 0) {
            fault(game);
            zlog_write(channel(game), ZLOG_ERROR, "%s line %d is not an entry", path, line + 1);
            continue;
        }
        int id = find_id(game, fnv1a64(game->units[unit], key, (size_t)(key_end - key)));
        if (id < 0 || game->keys[id].unit != unit)
            continue; /* an entry this program does not use */
        char *string = text + used;
        string[length] = 0;
        char found[64];
        conversions_of(string, (size_t)length, found, sizeof(found));
        if (strcmp(found, game->keys[id].conversions) != 0) {
            fault(game);
            zlog_write(channel(game), ZLOG_ERROR, "%s line %d has the conversions \"%s\" where the program passes \"%s\"",
                       path, line + 1, found, game->keys[id].conversions);
            continue;
        }
        if (s->seen[id] == s->file_stamp) {
            fault(game);
            zlog_write(channel(game), ZLOG_ERROR, "%s line %d repeats a key", path, line + 1);
        }
        s->seen[id] = s->file_stamp;
        s->slots[id] = string;
        s->lengths[id] = (size_t)length;
        used += (size_t)length + 1;
        given++;
    }
    free(source);
    return given;
}

static void read_table(const ZgsTextGame *game, ZfsSystem *fs, int unit, const char *language) {
    ZgsTextState *s = game->state;
    int used_by_program = 0;
    for (int i = 0; i < game->count && !used_by_program; i++)
        used_by_program = game->keys[i].unit == unit;
    if (!used_by_program)
        return; /* the program reads no text of this unit */
    char path[64];
    snprintf(path, sizeof(path), "text\\%s.%s.txt", game->units[unit], language);
    /* The files of the path, the one zfs_open gives first. They are read the lowest first, so
     * that a file mounted higher wins entry by entry. */
    ZfsFile *files[ZGS_TEXT_MAX_LAYERS];
    int count = 0;
    while (count < ZGS_TEXT_MAX_LAYERS && (files[count] = zfs_open_layer(fs, path, count)) != 0)
        count++;
    if (count == ZGS_TEXT_MAX_LAYERS) {
        ZfsFile *extra = zfs_open_layer(fs, path, ZGS_TEXT_MAX_LAYERS);
        if (extra) {
            zlog_write(channel(game), ZLOG_WARN, "more than %d files of %s are mounted: the lowest are not read",
                       ZGS_TEXT_MAX_LAYERS, path);
            zfs_close(extra);
        }
    }
    if (count == 0)
        zlog_write(channel(game), ZLOG_WARN, "no text table %s", path);
    for (int layer = count - 1; layer >= 0; layer--) {
        int given = read_table_file(game, files[layer], path, unit, &s->storage[unit][layer]);
        zfs_close(files[layer]);
        if (layer < count - 1 && given >= 0)
            zlog_write(channel(game), ZLOG_INFO, "%s: %d entries from an override (layer %d of %d)", path, given,
                       count - layer, count);
    }
    /* Strings of files that are no longer mounted are not referenced any more. */
    for (int layer = count; layer < ZGS_TEXT_MAX_LAYERS; layer++) {
        text_free(s->storage[unit][layer]);
        s->storage[unit][layer] = 0;
    }
}

int zgs_text_mount(const ZgsTextGame *game, ZfsSystem *fs, const char *language) {
    ZgsTextState *s = game->state;
    size_t entries = (size_t)game->count + 1;

    if (game->unit_count > ZGS_TEXT_MAX_UNITS) {
        fault(game);
        zlog_write(channel(game), ZLOG_ERROR, "the game has %d units of text and the reader holds %d",
                   game->unit_count, ZGS_TEXT_MAX_UNITS);
        return game->count;
    }
    if (!s->slots) {
        const char **slots = calloc(entries, sizeof(*slots));
        s->lengths = calloc(entries, sizeof(*s->lengths));
        s->reported = calloc(entries, sizeof(*s->reported));
        s->seen = calloc(entries, sizeof(*s->seen));
        s->hash_index = malloc(sizeof(HashIndex) * entries);
        if (!slots || !s->lengths || !s->reported || !s->seen || !s->hash_index) {
            free(slots);
            return game->count;
        }
        for (int i = 0; i < game->count; i++) {
            s->hash_index[i].hash = game->keys[i].hash;
            s->hash_index[i].id = i;
        }
        qsort(s->hash_index, (size_t)game->count, sizeof(HashIndex), compare_hash);
        s->slots = slots;
    }
    for (int i = 0; i < game->count; i++) {
        s->slots[i] = 0;
        s->reported[i] = 0;
        s->seen[i] = 0;
    }
    /* The strings of the previous mount are not referenced any more: their home is reused. */
    for (int unit = 0; unit < game->unit_count; unit++) {
        for (int layer = 0; layer < ZGS_TEXT_MAX_LAYERS; layer++) {
            text_free(s->storage[unit][layer]);
            s->storage[unit][layer] = 0;
        }
    }
    arena_used = 0;
    for (int unit = 0; unit < game->unit_count; unit++)
        read_table(game, fs, unit, language);
    int missing = 0;
    for (int i = 0; i < game->count; i++)
        missing += s->slots[i] == 0;
    if (missing)
        zlog_write(channel(game), ZLOG_WARN, "%d texts have no string in the mounted tables", missing);
    fill_all(game, 0, 0);
    return missing;
}
