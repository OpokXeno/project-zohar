/* What the debug panels of Episode III look up in the game's own data to show names instead of numbers: the
 * members of the party and the enemies (the unit records of the battle data), the items of the nine inventory
 * categories, the ethers, the tech attacks, the special attacks and the skills. Each name is read through the call
 * the menus and the battle make for the same text (ov02/battle_text.c, main/itemNameLookup.c), so that no game text
 * is in the program. How many records a table has is read from the table too: its records are followed by the
 * strings they name, in the order they name them, so the offset of the first record's name is the size of the
 * records (docs of the decompilation, formats/game-tables.md). Only reads. */
#ifndef X3_DEBUG_DATA_H
#define X3_DEBUG_DATA_H

#include <stddef.h>

/* The nine inventory categories (itemCountGet and itemCountSet): 0 consumables, 1 weapons, 2 armour, 3 accessories,
 * 4 E.S. frames, 5 E.S. generators, 6 E.S. CPUs, 7 E.S. disks, 8 key items. Category 10 is the money. */
#define X3_DEBUG_ITEM_CATEGORIES 9
/* The highest id of a unit of the party (1 to 17) and of an enemy (18 up to the battle code's limit, 186). */
#define X3_DEBUG_MEMBER_LAST 17
#define X3_DEBUG_ENEMY_FIRST 18
#define X3_DEBUG_ENEMY_LAST 186

/* Whether the battle data (bat\batdat.bin) is loaded. Every call below gives an empty text or 0 until it is. */
int x3_debug_data_ready(void);

/* The kinds of a name table. */
typedef enum X3DebugNames {
    X3_DEBUG_NAMES_ETHER,   /* ethers, 1 up */
    X3_DEBUG_NAMES_ART,     /* tech attacks, 1 up */
    X3_DEBUG_NAMES_SPECIAL, /* special attacks, 1 up */
    X3_DEBUG_NAMES_SKILL,   /* passive skills, 1 up */
    X3_DEBUG_NAMES_KINDS
} X3DebugNames;

/* The name of a unit of the party (1 to 17) or an enemy (18 to 186), written into out with the game's control
 * characters and markup left out. Each name call returns out, which is empty when the game has no name for it. */
const char *x3_debug_member_name(int id, char *out, size_t size);
const char *x3_debug_enemy_name(int key, char *out, size_t size);
/* An item of an inventory category. */
const char *x3_debug_item_name(int category, int id, char *out, size_t size);
/* The highest id of a category's table, 0 for a category that does not exist or before the data is loaded. */
int x3_debug_item_last(int category);
/* A name of one of the other tables, and the highest number of that table. */
const char *x3_debug_name(X3DebugNames kind, int number, char *out, size_t size);
int x3_debug_name_last(X3DebugNames kind);

#endif
