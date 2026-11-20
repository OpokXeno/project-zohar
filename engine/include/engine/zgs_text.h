/* The game text tables, shared by the games.
 *
 * The visible strings that the original programs held are not in the program. They live in
 * one text table per unit of a game, which the build puts into the game's project data pack
 * beside the program. The code names a string by its identifier (the game's identifier
 * header, made with the tables by tools/port/text_pass.py) and reads it through the game's
 * own accessor, which calls this reader with the game's description. The table format is
 * described in engine/support/zgs_text.c. */
#ifndef ZOHAR_ZGS_TEXT_H
#define ZOHAR_ZGS_TEXT_H

#include <stddef.h>
#include <stdint.h>

typedef struct ZfsSystem ZfsSystem;

/* What the program knows of an identifier: its unit, the hash of "<unit>.<key>" and the
 * conversions of the string when it is a format ("ds" for "%d %s"). */
typedef struct ZgsTextKey {
    uint8_t unit;
    uint64_t hash;
    const char *conversions;
} ZgsTextKey;

/* A cell of a static table that a mount fills: pointer receives the string, or array (of
 * size bytes) receives a copy of it. */
typedef struct ZgsTextCell {
    const char **pointer;
    char *array;
    size_t size;
    int id;
} ZgsTextCell;

typedef struct ZgsTextCellList {
    const ZgsTextCell *cells;
    size_t count;
} ZgsTextCellList;

#define ZGS_TEXT_MAX_UNITS 8
#define ZGS_TEXT_MAX_LAYERS 8
#define ZGS_TEXT_MAX_CELL_LISTS 256

/* What the reader keeps for one game. A game has one, zero at the start. */
typedef struct ZgsTextState {
    const char **slots;      /* the string of each identifier, null before the first mount */
    size_t *lengths;         /* without the final zero: a string may hold zero bytes */
    unsigned char *reported; /* the read of an identifier without a string was logged */
    unsigned int *seen;      /* the stamp of the file that last gave the entry */
    unsigned int file_stamp;
    char *storage[ZGS_TEXT_MAX_UNITS][ZGS_TEXT_MAX_LAYERS];
    const ZgsTextCellList *cell_lists[ZGS_TEXT_MAX_CELL_LISTS];
    int cell_list_count;
    int faults;
    int channel, channel_ready;
    unsigned char early_read;
    struct ZgsTextHashIndex *hash_index;
} ZgsTextState;

/* A game's text: the name of its log channel, its units in the order the keys count them,
 * its keys by identifier and its state. */
typedef struct ZgsTextGame {
    const char *channel;
    const char *const *units;
    int unit_count;
    const ZgsTextKey *keys;
    int count;
    ZgsTextState *state;
} ZgsTextGame;

/* The string of an identifier. Never null: an identifier without a string in the mounted
 * tables gives the empty string, and the first such read of each identifier logs a fault.
 * The string stays valid until the next mount. Safe to call from any thread once the tables
 * are mounted: it only reads. */
const char *zgs_text(const ZgsTextGame *game, int id);

/* Registers the cells of a file. The list must stay valid for the whole run. Pointer cells
 * hold the empty string until the tables are mounted. */
void zgs_text_register_cells(const ZgsTextGame *game, const ZgsTextCellList *list);

/* Reads the table of every unit (text\<unit>.<language>.txt) through the file system and
 * fills every registered cell. For the main thread before the game's threads run. Returns
 * the number of identifiers that have no string. A later call replaces the strings of an
 * earlier one. */
int zgs_text_mount(const ZgsTextGame *game, ZfsSystem *fs, const char *language);

/* Fills again the registered cells that lie in [start, stop): after an overlay load reset the
 * overlay's data to its initial values. */
void zgs_text_fill_range(const ZgsTextGame *game, const void *start, const void *stop);

/* The number of faults since the start: lines a table could not read, strings with other
 * conversions than the program expects, reads of identifiers without a string, strings cut
 * to the size of their array. */
int zgs_text_fault_count(const ZgsTextGame *game);

#endif
