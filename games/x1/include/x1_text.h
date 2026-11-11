/* The game text of the tables in games/x1/text (decision 017).
 *
 * The visible strings that the original programs held are not in the program. They live in
 * one text table per unit, which the build puts into the project data pack beside the
 * program. The code names a string by its identifier (x1_text_ids.h, made with the tables by
 * tools/port/x1_text_pass.py) and reads it with x1_text.
 *
 * A static table cannot call a function in its initializer. Its cell holds X1_TEXT_CELL(id)
 * (a null pointer) or, for a character array, X1_TEXT_ARRAY(id) (zeros), and the file lists
 * the cell with X1_TEXT_POINTER_CELL or X1_TEXT_ARRAY_CELL in a list that X1_TEXT_CELLS
 * registers. x1_text_mount fills every listed cell, and an overlay load fills the cells of
 * the overlay's data again after it resets that data. */
#ifndef X1_TEXT_H
#define X1_TEXT_H

#include <stddef.h>
#include <stdint.h>

/* What the program knows of an identifier: its unit, the hash of "<unit>.<key>" and the
 * conversions of the string when it is a format ("ds" for "%d %s"). */
typedef struct X1TextKey {
    uint8_t unit;
    uint64_t hash;
    const char *conversions;
} X1TextKey;

#include "x1_text_ids.h"

/* The string of an identifier. Never null: an identifier without a string in the mounted
 * tables gives the empty string, and the first such read of each identifier logs a fault.
 * The string stays valid until the next x1_text_mount. Safe to call from any thread once the
 * tables are mounted: it only reads. */
const char *x1_text(X1TextId id);

/* A cell of a static table that x1_text_mount fills: pointer receives the string, or array
 * (of size bytes) receives a copy of it. */
typedef struct X1TextCell {
    const char **pointer;
    char *array;
    size_t size;
    X1TextId id;
} X1TextCell;

typedef struct X1TextCellList {
    const X1TextCell *cells;
    size_t count;
} X1TextCellList;

#define X1_TEXT_CELL(id) ((void *)0)
#define X1_TEXT_ARRAY(id) {0}
#define X1_TEXT_POINTER_CELL(cell, id) {(const char **)&(cell), 0, 0, (id)}
#define X1_TEXT_ARRAY_CELL(cell, id) {0, (char *)(cell), sizeof(cell), (id)}

/* Registers the cells of a file. The list must stay valid for the whole run. Pointer cells
 * hold the empty string until the tables are mounted. */
void x1_text_register_cells(const X1TextCellList *list);

#define X1_TEXT_CELLS(list)                                                                                            \
    static const X1TextCellList list##_list = {list, sizeof(list) / sizeof((list)[0])};                                \
    __attribute__((constructor)) static void list##_register(void) {                                                   \
        x1_text_register_cells(&list##_list);                                                                          \
    }

/* ---- For the port's session and tests ---- */

typedef struct ZfsSystem ZfsSystem;

#define X1_TEXT_LANGUAGE "en"

/* Reads the table of every unit (text\<unit>.<language>.txt) through the file system and
 * fills every registered cell. For the main thread before the game's threads run. Returns
 * the number of identifiers that have no string. A later call replaces the strings of an
 * earlier one. */
int x1_text_mount(ZfsSystem *fs, const char *language);

/* Fills again the registered cells that lie in [start, stop): after an overlay load reset the
 * overlay's data to its initial values. */
void x1_text_fill_range(const void *start, const void *stop);

/* The number of faults since the start: lines a table could not read, strings with other
 * conversions than the program expects, reads of identifiers without a string, strings cut
 * to the size of their array. */
int x1_text_fault_count(void);

#endif
