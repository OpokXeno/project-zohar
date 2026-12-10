/* The names of the debug panels, see x3_debug_data.h. */
#include "x3_debug_data.h"

#include "main/battle_shared.h"
#include "main/itemNameLookup.h"
#include "ov02/battle_data_records.h"
#include "ov02/battle_text.h"

#include <string.h>

/* Where a table's first record names its text, from the start of the record. The unit records keep the offset of
 * their name at +0x16 (battle_text.c, UNIT_NAME_OFFSET), every other table at the start of its record. */
#define UNIT_NAME_AT 0x16
#define UNIT_RECORD_SIZE 0x38

/* A table of the battle data: its section (the offset of its word in the file's header) and its record size, as
 * the getters of ov02/battle_text.c read them. */
typedef struct Table {
    int section;
    int record_size;
    int name_at; /* where a record keeps the offset of its name */
} Table;

/* The inventory categories in the order of itemNameByCategory. */
static const Table kItemTables[X3_DEBUG_ITEM_CATEGORIES] = {
    {SECTION_BATTLE_ITEM, 0x28, 0}, {SECTION_WEAPON, 0x1C, 0},       {SECTION_ARMOR, 0x18, 0},
    {SECTION_ACCESSORY, 0x14, 0},   {SECTION_ES_FRAME, 0x14, 0},     {SECTION_ES_GENERATOR, 0x14, 0},
    {SECTION_ES_CPU, 0x14, 0},      {SECTION_ES_DISK, 0x18, 0},      {SECTION_SMALL_BLOCK, 0x08, 0},
};

static const Table kNameTables[X3_DEBUG_NAMES_KINDS] = {
    {SECTION_ETHER, 0x20, 0},
    {SECTION_ARTS, 0x28, 0},
    {SECTION_SPECIAL, 0x28, 0},
    {SECTION_POOL, 0x14, 0},
};

/* The inventory keeps INVENTORY_CATEGORY_CAPACITY counts per category, ids 1 to 0xBF. */
#define ITEM_ID_LIMIT 0xBF

static int header_word(int offset) {
    int word;

    memcpy(&word, x3_battleDataSectionTable + offset, sizeof(word));
    return word;
}

int x3_debug_data_ready(void) {
    /* The loader fills the header of the file, whose last section word is that of the key items. */
    const int last = header_word(SECTION_SMALL_BLOCK);

    return last > 0 && last < BATTLE_DATA_BYTES;
}

/* The records of a table: the offset of the first record's name is where the strings start, right after the last
 * record. */
static int table_count(const Table *table) {
    const int start = header_word(table->section);
    short first;

    if (!x3_debug_data_ready() || start <= 0 || start + table->name_at + 2 > BATTLE_DATA_BYTES)
        return 0;
    memcpy(&first, x3_battleDataSectionTable + start + table->name_at, sizeof(first));
    return first > 0 ? first / table->record_size : 0;
}

/* Copies a game text for the panels: the printable characters only, a line break as a space, and the font's
 * markup ($col...; and the like) left out. A text that does not lie inside the battle data gives an empty one. */
static const char *copy_text(const char *source, char *out, size_t size) {
    const unsigned char *at = (const unsigned char *)source;
    const unsigned char *end = x3_battleDataSectionTable + BATTLE_DATA_BYTES;
    size_t used = 0;

    if (size == 0)
        return out;
    out[0] = 0;
    if (source == 0 || at < x3_battleDataSectionTable || at >= end)
        return out;
    for (; at < end && *at != 0 && used + 1 < size; at++) {
        if (*at == '$') {
            const unsigned char *close = at;

            while (close < end && *close != 0 && *close != ';')
                close++;
            if (close < end && *close == ';') {
                at = close;
                continue;
            }
        }
        if (*at == '\n')
            out[used++] = ' ';
        else if (*at >= 0x20 && *at < 0x7f)
            out[used++] = (char)*at;
    }
    out[used] = 0;
    return out;
}

static const char *empty(char *out, size_t size) {
    if (size > 0)
        out[0] = 0;
    return out;
}

const char *x3_debug_member_name(int id, char *out, size_t size) {
    const Table units = {SECTION_UNIT_STATS_LOW, UNIT_RECORD_SIZE, UNIT_NAME_AT};

    if (!x3_debug_data_ready() || id < 1 || id > X3_DEBUG_MEMBER_LAST || id > table_count(&units))
        return empty(out, size);
    return copy_text(x3_batUnitNameGet(id), out, size);
}

const char *x3_debug_enemy_name(int key, char *out, size_t size) {
    if (!x3_debug_data_ready() || key < X3_DEBUG_ENEMY_FIRST || key > X3_DEBUG_ENEMY_LAST)
        return empty(out, size);
    return copy_text(x3_batUnitNameGet(key), out, size);
}

int x3_debug_item_last(int category) {
    int count;

    if (category < 0 || category >= X3_DEBUG_ITEM_CATEGORIES)
        return 0;
    count = table_count(&kItemTables[category]);
    return count > ITEM_ID_LIMIT ? ITEM_ID_LIMIT : count;
}

const char *x3_debug_item_name(int category, int id, char *out, size_t size) {
    if (id < 1 || id > x3_debug_item_last(category))
        return empty(out, size);
    /* The call of the menus, the shop and the rewards: an item is named by its category and its number. */
    return copy_text(x3_itemNameByCategory(category, id), out, size);
}

int x3_debug_name_last(X3DebugNames kind) {
    if ((int)kind < 0 || kind >= X3_DEBUG_NAMES_KINDS)
        return 0;
    return table_count(&kNameTables[kind]);
}

const char *x3_debug_name(X3DebugNames kind, int number, char *out, size_t size) {
    const char *text = 0;

    if (number < 1 || number > x3_debug_name_last(kind))
        return empty(out, size);
    switch (kind) {
    case X3_DEBUG_NAMES_ETHER: text = x3_battleEtherEntryTextGet(number, 0); break;
    case X3_DEBUG_NAMES_ART: text = x3_battleArtsEntryTextGet(number, 0); break;
    case X3_DEBUG_NAMES_SPECIAL: text = x3_battleSpecialEntryTextGet(number, 0); break;
    case X3_DEBUG_NAMES_SKILL: text = x3_battlePoolEntryTextGet(number, 0); break;
    default: break;
    }
    return copy_text(text, out, size);
}
