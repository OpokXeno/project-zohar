/* The text tables of the program (games/<game>/text/<unit>.en.txt, the keys text\<unit>.en.txt): read
 * and written for the games' text hooks (zgame.h, ZGameModding.text_export, text_import), in the
 * form engine/support/zgs_text.c reads (docs/x1/text.md). */
#ifndef ZOHAR_ZGC_TEXT_TABLE_H
#define ZOHAR_ZGC_TEXT_TABLE_H

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace zgc {

struct TableEntry {
    std::string key;
    std::string bytes;  /* the joined literals */
    std::string source; /* the last "# src/..." comment above it, without "# " */
};

/* The entries of a table file in their order, a later line of a key in place of an earlier one.
 * Lines that are no entry are skipped. */
std::vector<TableEntry> parse_text_table(const std::string &text);
/* One line of a table: the key and its bytes as one C string literal, octal escapes for every byte
 * below 0x20 or above 0x7e, '"' and '\\'. */
std::string format_table_entry(const std::string &key, const std::string &bytes);
/* The printf conversions of a text, as the program compares them: the letters of every conversion
 * except %%. */
std::string text_conversions(const std::string &bytes);

} // namespace zgc

#endif
