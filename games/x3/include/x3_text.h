/* The game text of the tables in games/x3/text.
 *
 * The visible strings that the original programs held are not in the program. They live in
 * one text table per unit, which the build puts into the project data pack beside the
 * program. The code names a string by its identifier (x3_text_ids.h, made with the tables by
 * tools/port/text_pass.py) and reads it with x3_text.
 *
 * A static table cannot call a function in its initializer. Its cell holds X3_TEXT_CELL(id)
 * (a null pointer) or, for a character array, X3_TEXT_ARRAY(id) (zeros), and the file lists
 * the cell with X3_TEXT_POINTER_CELL or X3_TEXT_ARRAY_CELL in a list that X3_TEXT_CELLS
 * registers. x3_text_mount fills every listed cell, and an overlay load fills the cells of
 * the overlay's data again after it resets that data. */
#ifndef X3_TEXT_H
#define X3_TEXT_H

#include "engine/zgs_text.h"

#include <stddef.h>
#include <stdint.h>

/* The reader is the engine's (engine/zgs_text.h), and so are these types. */
typedef ZgsTextKey X3TextKey;
typedef ZgsTextCell X3TextCell;
typedef ZgsTextCellList X3TextCellList;

#include "x3_text_ids.h"

/* The string of an identifier. Never null: an identifier without a string in the mounted
 * tables gives the empty string, and the first such read of each identifier logs a fault.
 * The string stays valid until the next x3_text_mount. Safe to call from any thread once the
 * tables are mounted: it only reads. */
const char *x3_text(X3TextId id);

/* A cell of a static table that x3_text_mount fills: pointer receives the string, or array
 * (of size bytes) receives a copy of it (X3TextCell). */
#define X3_TEXT_CELL(id) ((void *)0)
#define X3_TEXT_ARRAY(id) {0}
#define X3_TEXT_POINTER_CELL(cell, id) {(const char **)&(cell), 0, 0, (id)}
#define X3_TEXT_ARRAY_CELL(cell, id) {0, (char *)(cell), sizeof(cell), (id)}

/* Registers the cells of a file. The list must stay valid for the whole run. Pointer cells
 * hold the empty string until the tables are mounted. */
void x3_text_register_cells(const X3TextCellList *list);

#define X3_TEXT_CELLS(list)                                                                                            \
    static const X3TextCellList list##_list = {list, sizeof(list) / sizeof((list)[0])};                                \
    __attribute__((constructor)) static void list##_register(void) {                                                   \
        x3_text_register_cells(&list##_list);                                                                          \
    }

/* ---- For the port's session and tests ---- */

#define X3_TEXT_LANGUAGE "en"

/* Reads the table of every unit (text\<unit>.<language>.txt) through the file system and
 * fills every registered cell. For the main thread before the game's threads run. Returns
 * the number of identifiers that have no string. A later call replaces the strings of an
 * earlier one. */
int x3_text_mount(ZfsSystem *fs, const char *language);

/* Fills again the registered cells that lie in [start, stop): after an overlay load reset the
 * overlay's data to its initial values. */
void x3_text_fill_range(const void *start, const void *stop);

/* The number of faults since the start: lines a table could not read, strings with other
 * conversions than the program expects, reads of identifiers without a string, strings cut
 * to the size of their array. */
int x3_text_fault_count(void);

#endif
