/* Episode I's data tables for mods: the records of the data files the game reads for its rules and
 * content as tables (zgame.h, ZGameModding.table_export and table_import; docs/x1/data-tables.md):
 * the battle data (data\yamamoto\batdat.bin), the shops, the skill, technique, parameter and ether
 * tables of the menus (data\endou\...), the texts of the segment addresses and the save points, the
 * boxes and the event items of the field (data\karakama\...) and the terminal (x1_terminal_tables.h). */
#ifndef ZOHAR_X1_TABLE_FORMS_H
#define ZOHAR_X1_TABLE_FORMS_H

#include "zohar/zgame.h"

#include <cstddef>

namespace x1 {

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size);
int table_import(ZfsSystem *files, const ZGameTableCell *cells, int count,
                 void (*file)(void *user, const char *key, const void *data, size_t size),
                 void (*problem)(void *user, int cell, const char *text), void *user, char *error, size_t error_size);

} // namespace x1

#endif
