/* Episode III's data tables for mods: the records of the battle data file and the shop tables as rows
 * of tables (zgame.h, ZGameModding.table_export and table_import, docs/x3/tables.md).
 *
 *   tables/units/<table>.csv     the characters, the enemies with their rewards and think flags, the
 *                                starting equipment, the command lists, growth, experience, learning
 *   tables/battle/<table>.csv    the commands, ethers, tech attacks, special attacks, skills, the two
 *                                status tables, the formations and the battle's messages
 *   tables/items/<table>.csv     the consumable items, weapons, armour, accessories, the four kinds of
 *                                E.S. parts and the key items
 *   tables/shops/shops.csv       what each of the 25 shops of mnu\shop sells
 *
 * Every field is named from what the game's code does with it. A field the code reads but whose
 * meaning is not established is a column named unknown_<offset>, never a guess. */
#ifndef ZOHAR_X3_TABLES_H
#define ZOHAR_X3_TABLES_H

#include "zohar/zgame.h"

#include <cstddef>

namespace x3 {

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size);
int table_import(ZfsSystem *files, const ZGameTableCell *cells, int count,
                 void (*file)(void *user, const char *key, const void *data, size_t size),
                 void (*problem)(void *user, int cell, const char *text), void *user, char *error, size_t error_size);

} // namespace x3

#endif
