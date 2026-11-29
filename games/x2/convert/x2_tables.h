/* Episode II's data tables for mods: the records of the battle data file, the map object tables
 * and the field enemies' behaviour as rows of tables (zgame.h, ZGameModding.table_export and
 * table_import; docs/x2/tables.md).
 *
 *   tables/battle/<table>.csv   the tables of yamamoto\batdat.us: characters, enemies, techniques,
 *                               ethers, skills, double techs, special attacks, experience, growth...
 *   tables/items/<table>.csv    the items, accessories, key items and secret keys of batdat.us
 *   tables/field/<table>.csv    matumoto\treasurebox.dat (what the treasure boxes hold) and the
 *                               field enemies' behaviour of cf\*.ene
 *
 * Every field is named from what the game's code does with it; bytes the code does not read are
 * columns named unknown_<offset>. */
#ifndef ZOHAR_X2_TABLES_H
#define ZOHAR_X2_TABLES_H

#include "zohar/zgame.h"

#include <cstddef>

namespace x2 {

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size);
int table_import(ZfsSystem *files, const ZGameTableCell *cells, int count,
                 void (*file)(void *user, const char *key, const void *data, size_t size),
                 void (*problem)(void *user, int cell, const char *text), void *user, char *error, size_t error_size);

} // namespace x2

#endif
