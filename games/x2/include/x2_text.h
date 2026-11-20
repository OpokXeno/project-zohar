/* The game text of the tables in games/x2/text.
 *
 * The visible strings that the original programs held are not in the program. They live in
 * one text table per unit, which the build puts into the project data pack beside the
 * program. The code names a string by its identifier (x2_text_ids.h, made with the tables by
 * tools/port/text_pass.py) and reads it with x2_text.
 *
 * A static table cannot call a function in its initializer. Its cell holds X2_TEXT_CELL(id)
 * (a null pointer) or, for a character array, X2_TEXT_ARRAY(id) (zeros), and the file lists
 * the cell with X2_TEXT_POINTER_CELL or X2_TEXT_ARRAY_CELL in a list that X2_TEXT_CELLS
 * registers. x2_text_mount fills every listed cell, and an overlay load fills the cells of
 * the overlay's data again after it resets that data. */
#ifndef X2_TEXT_H
#define X2_TEXT_H

#include "engine/zgs_text.h"

#include <stddef.h>
#include <stdint.h>

/* The reader is the engine's (engine/zgs_text.h), and so are these types. */
typedef ZgsTextKey X2TextKey;
typedef ZgsTextCell X2TextCell;
typedef ZgsTextCellList X2TextCellList;

#include "x2_text_ids.h"

/* The string of an identifier. Never null: an identifier without a string in the mounted
 * tables gives the empty string, and the first such read of each identifier logs a fault.
 * The string stays valid until the next x2_text_mount. Safe to call from any thread once the
 * tables are mounted: it only reads. */
const char *x2_text(X2TextId id);

/* A cell of a static table that x2_text_mount fills: pointer receives the string, or array
 * (of size bytes) receives a copy of it (X2TextCell). */
#define X2_TEXT_CELL(id) ((void *)0)
#define X2_TEXT_ARRAY(id) {0}
#define X2_TEXT_POINTER_CELL(cell, id) {(const char **)&(cell), 0, 0, (id)}
#define X2_TEXT_ARRAY_CELL(cell, id) {0, (char *)(cell), sizeof(cell), (id)}

/* Registers the cells of a file. The list must stay valid for the whole run. Pointer cells
 * hold the empty string until the tables are mounted. */
void x2_text_register_cells(const X2TextCellList *list);

#define X2_TEXT_CELLS(list)                                                                                            \
    static const X2TextCellList list##_list = {list, sizeof(list) / sizeof((list)[0])};                                \
    __attribute__((constructor)) static void list##_register(void) {                                                   \
        x2_text_register_cells(&list##_list);                                                                          \
    }

/* ---- For the port's session and tests ---- */

#define X2_TEXT_LANGUAGE "en"

/* Reads the table of every unit (text\<unit>.<language>.txt) through the file system and
 * fills every registered cell. For the main thread before the game's threads run. Returns
 * the number of identifiers that have no string. A later call replaces the strings of an
 * earlier one. */
int x2_text_mount(ZfsSystem *fs, const char *language);

/* Fills again the registered cells that lie in [start, stop): after an overlay load reset the
 * overlay's data to its initial values. */
void x2_text_fill_range(const void *start, const void *stop);

/* The number of faults since the start: lines a table could not read, strings with other
 * conversions than the program expects, reads of identifiers without a string, strings cut
 * to the size of their array. */
int x2_text_fault_count(void);

#endif
