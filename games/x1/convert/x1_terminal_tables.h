/* Episode I's terminal (U.M.N.) as data tables, part of the game's data tables (x1_table_forms.h;
 * docs/x1/data-tables.md): its pages (data\umn\*.uml), the mail list (data\umn\header.lst), the
 * database keywords (data\umn\dbheader.lst), the plug-in texts and the mail tree
 * (data\endou\umn\umntxt.bin, histree.bin) and the guide's dialogues (data\umn\eventNN.txt). */
#ifndef ZOHAR_X1_TERMINAL_TABLES_H
#define ZOHAR_X1_TERMINAL_TABLES_H

#include "engine/zgc_data_table.h"

#include "zohar/zfs.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace x1 {

/* Adds the terminal's tables. */
void terminal_tables(ZfsSystem *files, std::vector<zgc::DataTable> &tables);
/* Applies the cells of the terminal's tables, which it takes out of cells; file receives each file
 * the cells rewrite, refuse each cell left out with the reason. */
void terminal_import(ZfsSystem *files, std::map<std::string, std::vector<zgc::CellEdit>> &cells,
                     const std::function<void(const std::string &key, const std::vector<uint8_t> &data)> &file,
                     const std::function<void(int index, const std::string &text)> &refuse);

} // namespace x1

#endif
