/* The data tables of the games as records with fields: the layouts the games' table hooks describe
 * (zgame.h, ZGameModding.table_export, table_import) and the reading and writing of their cells,
 * shared by every game; docs/base/table-forms.md describes the form.
 *
 * A layout says, for a record of a fixed size, where each field lies, its type, the range of values
 * the game's code relies on, and how its value is written in a cell:
 *
 *   an integer              in decimal (-12, 250)
 *   a flags field           the names of its set bits joined by '|' (counter|knockback), a bit
 *                           without a name as 0x hexadecimal (0x0040); no bit set is empty
 *   an enumeration          the name of the value (fire), a value without a name in decimal
 *   a float                 the shortest decimal form that reads back to the same float
 *   a text                  as zgc_game_text.h writes the game's bytes, up to the first zero byte
 *   bytes                   each byte in two hexadecimal digits, a space between bytes
 *
 * Little-endian, as both games' data are. A cell whose value equals the record's changes nothing,
 * so writing back every cell of an unedited table gives the same bytes. */
#ifndef ZOHAR_ZGC_DATA_TABLE_H
#define ZOHAR_ZGC_DATA_TABLE_H

#include "engine/zgc_game_text.h"

#include "zohar/zgame.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace zgc {

enum class FieldType { U8, S8, U16, S16, U32, S32, F32, Text, Bytes };

/* A named bit (or group of bits) of a flags field. */
struct FieldBit {
    uint32_t mask;
    const char *name;
};

/* A named value of an enumeration. */
struct FieldName {
    int64_t value;
    const char *name;
};

struct DataField {
    const char *name; /* the column */
    uint32_t offset;  /* from the start of the record */
    FieldType type;
    /* Text and Bytes: the bytes of the field. A text keeps room for its zero byte. */
    uint32_t size = 0;
    /* The values the game's code takes; min > max for every value of the type. */
    int64_t min = 1, max = 0;
    const FieldBit *bits = nullptr; /* a flags field */
    int bit_count = 0;
    const FieldName *names = nullptr; /* an enumeration */
    int name_count = 0;
    /* An unsigned integer, an enumeration or a flags field: the bits of the field's bytes the column
     * holds, 0 for all. A number is the bits shifted down to the lowest bit of the mask; flags keep
     * their places. Columns of the same bytes with masks that do not overlap share them, as a
     * halfword whose low bits are an amount and whose high bits are flags. */
    uint32_t mask = 0;
};

/* The value of a cell without the name written beside a reference ("12 (Med Kit)" is "12"), as
 * zmod_table_cell_value gives it. */
std::string reference_value(const std::string &cell);
/* The size in bytes of a field. */
uint32_t field_size(const DataField &field);
/* The cell of a field of a record. font is the game's for a text field. */
std::string format_field(const DataField &field, const uint8_t *record, const GameTextFont *font);
/* Writes a cell into a field of a record. False with the reason in error, the record unchanged: a
 * value that is no value of the type, outside the field's range, a flag or a name the field does
 * not have, a text the font cannot write or longer than the field. */
bool parse_field(const DataField &field, const std::string &value, uint8_t *record, const GameTextFont *font,
                 std::string &error);

/* A table as the hooks give it: its columns and rows of cells, the first column "id". */
struct DataTable {
    std::string name;   /* below tables/, "battle/items.csv" */
    std::string source; /* the game paths, ';' between them */
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
};

/* Calls table with the ZGameTable of a DataTable. */
void give_table(const DataTable &t, void (*table)(void *user, const ZGameTable *table), void *user);

/* The rows of records of one layout: for each of count rows, its id and, for each field, the cell
 * of the field in the bytes place gives (the record the field's offset counts from: the start of
 * the row's record for records one after another, the start of the field's own array for a table
 * kept as arrays of fields). */
void layout_rows(DataTable &table, const std::vector<DataField> &layout, int count,
                 const std::function<std::string(int row)> &id,
                 const std::function<const uint8_t *(int row, const DataField &field)> &place,
                 const GameTextFont *font);
/* The columns of a layout: id, then the field names. */
std::vector<std::string> layout_columns(const std::vector<DataField> &layout);

/* A cell to apply, with its index in the hook's list for the problems. */
struct CellEdit {
    int index;
    std::string id, column, value;
};
/* The cells of a hook's list by table. */
std::map<std::string, std::vector<CellEdit>> cells_by_table(const ZGameTableCell *cells, int count);

/* Applies cells to records of one layout: row(id) gives the row of an id, -1 for an id the table
 * does not have, and place(row, field) the bytes the field's offset counts from, as for
 * layout_rows. A cell equal to the record's writes nothing. problem is called with the cell's index
 * and the reason for each cell left out. Returns the number of cells that changed a value. */
int apply_layout_cells(const std::vector<DataField> &layout, const std::vector<CellEdit> &cells,
                       const std::function<int(const std::string &id)> &row,
                       const std::function<uint8_t *(int row, const DataField &field)> &place, const GameTextFont *font,
                       const std::function<void(int index, const std::string &text)> &problem);

/* Reads and writes little-endian values. */
uint32_t read_le(const uint8_t *p, int bytes);
void write_le(uint8_t *p, int bytes, uint32_t value);

} // namespace zgc

#endif
