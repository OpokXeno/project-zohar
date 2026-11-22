/* The names and lists of the debug panels, see x2_debug_data.h. */
#include "x2_debug_data.h"

#include "main/menu_selection.h"
#include "ov01/data_file_load.h"
#include "ov01/data_record_get.h"

#include "zohar/zfs.h"
#include "zohar/zp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The records the name getters read are tables inside the bat.dat buffer. */
#define BAT_DAT_TABLES 17
#define PARTY_LAST 15
/* The ids that have a name in each box: the records of the four tables. */
#define ITEM_LAST_1 40
#define ITEM_LAST_2 40
#define ITEM_LAST_3 107
#define ITEM_LAST_4 31
#define SKILL_LAST 59
#define ETHER_LAST 104
#define PAIR_LAST 16
#define TREE_LAST 111

int x2_debug_data_ready(void) {
    return batDat.header.tableOffset[BAT_DAT_TABLES - 1] != 0;
}

/* Copies a game text for the panels: the characters of the font only, a line break as a space. A text that does
 * not lie inside the bat.dat buffer (a damaged table) gives an empty one. */
static const char *copy_text(const char *source, char *out, size_t size) {
    const unsigned char *at = (const unsigned char *)source;
    size_t used = 0;

    if (size == 0)
        return out;
    out[0] = 0;
    if (source == 0 || (const unsigned char *)source < batDat.bytes ||
        (const unsigned char *)source >= batDat.bytes + BAT_DAT_BUF_SIZE)
        return out;
    for (; *at != 0 && at < batDat.bytes + BAT_DAT_BUF_SIZE && used + 1 < size; at++) {
        if (*at == '\n')
            out[used++] = ' ';
        else if (*at >= 0x20 && *at < 0x7f)
            out[used++] = (char)*at;
    }
    out[used] = 0;
    return out;
}

const char *x2_debug_member_name(int id, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || id < 1 || id > PARTY_LAST)
        return out;
    return copy_text(x2_batUnitNameGet(id), out, size);
}

int x2_debug_item_last(int category) {
    switch (category) {
    case 1: return ITEM_LAST_1;
    case 2: return ITEM_LAST_2;
    case 3: return ITEM_LAST_3;
    case 4: return ITEM_LAST_4;
    }
    return 0;
}

const char *x2_debug_item_name(int category, int id, char *out, size_t size) {
    const char *text = 0;

    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || id < 1 || id > x2_debug_item_last(category))
        return out;
    /* The calls the result screen and the menus make for the four boxes. */
    switch (category) {
    case 1: text = x2_hitActionTextGet(id, RECORD_TEXT_NAME); break;
    case 2: text = x2_itemTextGet(id, RECORD_TEXT_NAME); break;
    case 3: text = x2_dataBoxCategory3TextGet(id, RECORD_TEXT_NAME); break;
    case 4: text = x2_dataBoxCategory4TextGet(id, RECORD_TEXT_NAME); break;
    }
    return copy_text(text, out, size);
}

const char *x2_debug_skill_name(int code, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || code < 1 || code > SKILL_LAST)
        return out;
    return copy_text(x2_statusTextGet(code, RECORD_TEXT_NAME), out, size);
}

const char *x2_debug_ether_name(int flag, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || flag < 1 || flag > ETHER_LAST)
        return out;
    return copy_text(x2_battleLookupTextGet(flag, RECORD_TEXT_NAME), out, size);
}

const char *x2_debug_pair_name(int pair, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || pair < 1 || pair > PAIR_LAST)
        return out;
    return copy_text(x2_pairLinkTextGet(pair, RECORD_TEXT_NAME), out, size);
}

const char *x2_debug_tree_name(int record, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || record < 0 || record > TREE_LAST || (record >> 5 == 3 && ((record >> 2) & 7) >= 4))
        return out;
    return copy_text(x2_selectionSubTextGet(record >> 5, (record >> 2) & 7, record & 3, RECORD_TEXT_NAME), out, size);
}

const char *x2_debug_entry_name(int entry, char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    if (!x2_debug_data_ready() || entry < 0 || entry > 127)
        return out;
    return copy_text(x2_selectionRecordTextGet(entry, RECORD_TEXT_NAME), out, size);
}

/* ---- The lists of the packs ---- */

typedef struct List {
    char **names;
    int count;
} List;

static List sLists[X2_DEBUG_LIST_KINDS];
static int sListsRead;

/* The folder and the extension that make a file one of a kind. */
static const struct {
    const char *folder;
    const char *extension;
} kKinds[X2_DEBUG_LIST_KINDS] = {
    {"movie\\", ".sfd"},
    {"sound\\vsf\\", ".vsf"},
    {"sound\\smf\\", ".mid"},
    {"sound\\adx\\", ".adx"},
};

static int compare_names(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static void add_name(List *list, const char *name, size_t length) {
    char **grown = realloc(list->names, sizeof(char *) * (size_t)(list->count + 1));
    char *copy;
    size_t i;

    if (grown == 0)
        return;
    list->names = grown;
    copy = malloc(length + 1);
    if (copy == 0)
        return;
    for (i = 0; i < length; i++)
        copy[i] = name[i] == '\\' ? '/' : name[i];
    copy[length] = 0;
    list->names[list->count++] = copy;
}

/* The keys of one pack that fit a kind. */
static void read_pack(const char *path) {
    int error;
    ZpkPack *pack = zpk_open(path, &error);
    uint64_t count, i;
    int kind;

    if (pack == 0)
        return;
    count = zpk_entry_count(pack);
    for (i = 0; i < count; i++) {
        ZpkEntryInfo info;
        size_t length;

        if (zpk_entry_info(pack, i, &info) != 0)
            continue;
        length = strlen(info.key);
        for (kind = 0; kind < X2_DEBUG_LIST_KINDS; kind++) {
            size_t folder = strlen(kKinds[kind].folder), extension = strlen(kKinds[kind].extension);

            if (length > folder + extension && strncmp(info.key, kKinds[kind].folder, folder) == 0 &&
                strcmp(info.key + length - extension, kKinds[kind].extension) == 0)
                add_name(&sLists[kind], info.key + folder, length - folder - extension);
        }
    }
    zpk_close(pack);
}

/* Reads the lists once, from the packs of the game's folder: the main pack and the packs of the discs. */
static void read_lists(void) {
    static const char *const kPacks[] = {"main.zpk", "disc1.zpk", "disc2.zpk"};
    char folder[1024], path[1100];
    int i, kind;

    sListsRead = 1;
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK)
        return;
    for (i = 0; i < (int)(sizeof(kPacks) / sizeof(kPacks[0])); i++) {
        snprintf(path, sizeof(path), "%sx2/%s", folder, kPacks[i]);
        read_pack(path);
    }
    for (kind = 0; kind < X2_DEBUG_LIST_KINDS; kind++) {
        if (sLists[kind].count > 1)
            qsort(sLists[kind].names, (size_t)sLists[kind].count, sizeof(char *), compare_names);
    }
}

int x2_debug_list(int kind, ZdbgChoice *out, int max) {
    int i, count;

    if (kind < 0 || kind >= X2_DEBUG_LIST_KINDS)
        return 0;
    if (!sListsRead)
        read_lists();
    count = sLists[kind].count < max ? sLists[kind].count : max;
    for (i = 0; i < count; i++) {
        out[i].value = i;
        out[i].name = sLists[kind].names[i];
        out[i].label = sLists[kind].names[i];
    }
    return count;
}

const char *x2_debug_list_name(int kind, int index) {
    if (kind < 0 || kind >= X2_DEBUG_LIST_KINDS || !sListsRead || index < 0 || index >= sLists[kind].count)
        return 0;
    return sLists[kind].names[index];
}
