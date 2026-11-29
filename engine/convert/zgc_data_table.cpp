/* The data tables of the games as records with fields: see zgc_data_table.h. */
#include "engine/zgc_data_table.h"

#include "zohar/zmod.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace zgc {

namespace {

const char kHex[] = "0123456789abcdef";

std::string hex_number(uint32_t value, int digits) {
    std::string text = "0x";
    for (int d = digits - 1; d >= 0; d--)
        text += kHex[(value >> (d * 4)) & 15];
    return text;
}

bool is_signed(FieldType type) {
    return type == FieldType::S8 || type == FieldType::S16 || type == FieldType::S32;
}

/* The values a type holds. */
void type_range(FieldType type, int64_t &low, int64_t &high) {
    switch (type) {
    case FieldType::U8: low = 0, high = 0xFF; break;
    case FieldType::S8: low = -0x80, high = 0x7F; break;
    case FieldType::U16: low = 0, high = 0xFFFF; break;
    case FieldType::S16: low = -0x8000, high = 0x7FFF; break;
    case FieldType::U32: low = 0, high = 0xFFFFFFFFll; break;
    default: low = -0x80000000ll, high = 0x7FFFFFFF; break;
    }
}

int64_t read_integer(const DataField &field, const uint8_t *p) {
    const int bytes = static_cast<int>(field_size(field));
    const uint32_t raw = read_le(p, bytes);
    if (!is_signed(field.type))
        return raw;
    const int shift = 32 - bytes * 8;
    return static_cast<int32_t>(raw << shift) >> shift;
}

/* A decimal or 0x hexadecimal integer, the whole text. */
bool parse_integer(const std::string &text, int64_t &value) {
    if (text.empty())
        return false;
    const char *start = text.c_str();
    char *end = nullptr;
    errno = 0;
    const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    value = hex ? static_cast<int64_t>(std::strtoull(start + 2, &end, 16)) : std::strtoll(start, &end, 10);
    return errno == 0 && end && *end == 0 && !(hex && text.size() == 2) && text.find(' ') == std::string::npos;
}

std::string trimmed(const std::string &text) {
    const size_t a = text.find_first_not_of(" \t");
    if (a == std::string::npos)
        return "";
    const size_t b = text.find_last_not_of(" \t");
    return text.substr(a, b - a + 1);
}

/* The bits of a field the column holds, and how far a number of them is shifted. */
uint32_t mask_of(const DataField &field) {
    const uint32_t size = field_size(field);
    const uint32_t all = size >= 4 ? 0xFFFFFFFFu : (1u << (8 * size)) - 1;
    return field.mask ? field.mask & all : all;
}

int shift_of(const DataField &field) {
    const uint32_t mask = mask_of(field);
    int shift = 0;
    while (shift < 31 && !(mask >> shift & 1))
        shift++;
    return shift;
}

/* Writes bits (in their places) into the field's masked bits, the others kept. */
void put_masked(const DataField &field, uint8_t *p, uint32_t bits) {
    const int size = static_cast<int>(field_size(field));
    const uint32_t mask = mask_of(field);
    write_le(p, size, (read_le(p, size) & ~mask) | (bits & mask));
}

} // namespace

uint32_t read_le(const uint8_t *p, int bytes) {
    uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; i--)
        value = value << 8 | p[i];
    return value;
}

void write_le(uint8_t *p, int bytes, uint32_t value) {
    for (int i = 0; i < bytes; i++)
        p[i] = static_cast<uint8_t>(value >> (i * 8));
}

uint32_t field_size(const DataField &field) {
    switch (field.type) {
    case FieldType::U8:
    case FieldType::S8: return 1;
    case FieldType::U16:
    case FieldType::S16: return 2;
    case FieldType::U32:
    case FieldType::S32:
    case FieldType::F32: return 4;
    default: return field.size;
    }
}

std::string format_field(const DataField &field, const uint8_t *record, const GameTextFont *font) {
    const uint8_t *p = record + field.offset;
    if (field.type == FieldType::Text) {
        size_t n = 0;
        while (n < field.size && p[n])
            n++;
        const std::string bytes(reinterpret_cast<const char *>(p), n);
        return font ? decode_game_text(*font, bytes) : bytes;
    }
    if (field.type == FieldType::Bytes) {
        std::string text;
        for (uint32_t i = 0; i < field.size; i++) {
            if (i)
                text += ' ';
            text += kHex[p[i] >> 4];
            text += kHex[p[i] & 15];
        }
        return text;
    }
    if (field.type == FieldType::F32) {
        float value;
        const uint32_t raw = read_le(p, 4);
        std::memcpy(&value, &raw, 4);
        char text[64];
        for (int digits = 1; digits <= 9; digits++) {
            std::snprintf(text, sizeof(text), "%.*g", digits, static_cast<double>(value));
            float back = std::strtof(text, nullptr);
            uint32_t raw_back;
            std::memcpy(&raw_back, &back, 4);
            if (raw_back == raw)
                return text;
        }
        return hex_number(raw, 8); /* a NaN of its own bits */
    }
    const int64_t value = field.mask ? static_cast<int64_t>((read_le(p, static_cast<int>(field_size(field))) &
                                                            mask_of(field)) >>
                                                           shift_of(field))
                                     : read_integer(field, p);
    if (field.bits) {
        std::string text;
        uint32_t rest = static_cast<uint32_t>(read_le(p, static_cast<int>(field_size(field)))) & mask_of(field);
        for (int b = 0; b < field.bit_count; b++) {
            const uint32_t mask = field.bits[b].mask;
            if ((rest & mask) != mask)
                continue;
            text += (text.empty() ? "" : "|") + std::string(field.bits[b].name);
            rest &= ~mask;
        }
        for (int bit = 0; bit < 32 && rest; bit++) {
            if (!(rest >> bit & 1))
                continue;
            text += (text.empty() ? "" : "|") + hex_number(1u << bit, static_cast<int>(field_size(field)) * 2);
            rest &= ~(1u << bit);
        }
        return text;
    }
    for (int n = 0; n < field.name_count; n++)
        if (field.names[n].value == value)
            return field.names[n].name;
    return std::to_string(value);
}

std::string reference_value(const std::string &cell) {
    char value[256];
    zmod_table_cell_value(cell.c_str(), value, sizeof(value));
    return cell.size() < sizeof(value) ? std::string(value) : cell;
}

bool parse_field(const DataField &field, const std::string &cell, uint8_t *record, const GameTextFont *font,
                 std::string &error) {
    uint8_t *p = record + field.offset;
    /* A number or a named value may come with the name of the record it refers to. */
    const std::string value =
        field.type == FieldType::Text || field.type == FieldType::Bytes || field.bits ? cell : reference_value(cell);
    const uint32_t size = field_size(field);
    if (field.type == FieldType::Text) {
        std::string bytes = value;
        if (font && !encode_game_text(*font, value, bytes, error))
            return false;
        if (bytes.find('\0') != std::string::npos) {
            error = "a text cannot hold a zero byte";
            return false;
        }
        if (bytes.size() + 1 > field.size) {
            error = "the text takes " + std::to_string(bytes.size()) + " bytes, the field holds " +
                    std::to_string(field.size - 1);
            return false;
        }
        /* The bytes after the zero byte stay as they are: the game reads up to the zero. */
        std::memcpy(p, bytes.data(), bytes.size());
        p[bytes.size()] = 0;
        return true;
    }
    if (field.type == FieldType::Bytes) {
        std::vector<uint8_t> bytes;
        int digit = -1;
        for (char c : value) {
            if (c == ' ')
                continue;
            const char *at = std::strchr(kHex, c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c);
            if (!at || !c) {
                error = "bytes are written as pairs of hexadecimal digits";
                return false;
            }
            const int d = static_cast<int>(at - kHex);
            if (digit < 0) {
                digit = d;
            } else {
                bytes.push_back(static_cast<uint8_t>(digit * 16 + d));
                digit = -1;
            }
        }
        if (digit >= 0 || bytes.size() != field.size) {
            error = "the field holds " + std::to_string(field.size) + " bytes, as pairs of hexadecimal digits";
            return false;
        }
        std::memcpy(p, bytes.data(), bytes.size());
        return true;
    }
    if (field.type == FieldType::F32) {
        const std::string text = trimmed(value);
        int64_t raw = 0;
        float f;
        if (text.size() == 10 && text.rfind("0x", 0) == 0 && parse_integer(text, raw)) {
            write_le(p, 4, static_cast<uint32_t>(raw));
            return true;
        }
        char *end = nullptr;
        errno = 0;
        f = std::strtof(text.c_str(), &end);
        if (text.empty() || errno != 0 || !end || *end != 0 || !std::isfinite(f)) {
            error = "'" + value + "' is no number";
            return false;
        }
        if (field.min <= field.max && (f < static_cast<float>(field.min) || f > static_cast<float>(field.max))) {
            error =
                "the value " + text + " is outside " + std::to_string(field.min) + " to " + std::to_string(field.max);
            return false;
        }
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        write_le(p, 4, bits);
        return true;
    }
    int64_t low, high;
    type_range(field.type, low, high);
    int64_t number = 0;
    if (field.bits) {
        uint32_t bits = 0;
        std::string rest = value;
        while (!trimmed(rest).empty()) {
            const size_t bar = rest.find('|');
            const std::string part = trimmed(rest.substr(0, bar));
            rest = bar == std::string::npos ? std::string() : rest.substr(bar + 1);
            int64_t mask = 0;
            bool known = false;
            for (int b = 0; b < field.bit_count && !known; b++)
                if (part == field.bits[b].name) {
                    mask = field.bits[b].mask;
                    known = true;
                }
            if (!known && !parse_integer(part, mask)) {
                std::string names;
                for (int b = 0; b < field.bit_count; b++)
                    names += (b ? ", " : "") + std::string(field.bits[b].name);
                error = "'" + part + "' is no flag of the field" + (names.empty() ? "" : " (" + names + ")");
                return false;
            }
            if (mask < 0 || mask > high || (static_cast<uint32_t>(mask) & ~mask_of(field))) {
                error = "the flag " + part + " is outside the field";
                return false;
            }
            bits |= static_cast<uint32_t>(mask);
        }
        put_masked(field, p, bits);
        return true;
    }
    const std::string text = trimmed(value);
    bool named = false;
    for (int n = 0; n < field.name_count && !named; n++)
        if (text == field.names[n].name) {
            number = field.names[n].value;
            named = true;
        }
    if (!named && !parse_integer(text, number)) {
        error = "'" + value + "' is no whole number" + (field.name_count ? " and no name of the field" : "");
        return false;
    }
    if (field.mask) {
        low = 0;
        high = mask_of(field) >> shift_of(field);
    }
    if (field.min <= field.max) {
        low = std::max(low, field.min);
        high = std::min(high, field.max);
    }
    if (number < low || number > high) {
        error = "the value " + text + " is outside " + std::to_string(low) + " to " + std::to_string(high);
        return false;
    }
    if (field.mask)
        put_masked(field, p, static_cast<uint32_t>(number) << shift_of(field));
    else
        write_le(p, static_cast<int>(size), static_cast<uint32_t>(number));
    return true;
}

void give_table(const DataTable &t, void (*table)(void *user, const ZGameTable *table), void *user) {
    std::vector<const char *> columns, cells;
    for (const std::string &c : t.columns)
        columns.push_back(c.c_str());
    for (const auto &row : t.rows)
        for (size_t c = 0; c < t.columns.size(); c++)
            cells.push_back(c < row.size() ? row[c].c_str() : "");
    ZGameTable out = {t.name.c_str(), t.source.c_str(),
                      columns.data(), static_cast<int>(columns.size()),
                      cells.data(),   static_cast<int>(t.rows.size())};
    table(user, &out);
}

std::vector<std::string> layout_columns(const std::vector<DataField> &layout) {
    std::vector<std::string> columns = {"id"};
    for (const DataField &f : layout)
        columns.push_back(f.name);
    return columns;
}

void layout_rows(DataTable &table, const std::vector<DataField> &layout, int count,
                 const std::function<std::string(int row)> &id,
                 const std::function<const uint8_t *(int row, const DataField &field)> &place,
                 const GameTextFont *font) {
    if (table.columns.empty())
        table.columns = layout_columns(layout);
    for (int i = 0; i < count; i++) {
        std::vector<std::string> row = {id(i)};
        for (const DataField &f : layout)
            row.push_back(format_field(f, place(i, f), font));
        table.rows.push_back(std::move(row));
    }
}

std::map<std::string, std::vector<CellEdit>> cells_by_table(const ZGameTableCell *cells, int count) {
    std::map<std::string, std::vector<CellEdit>> tables;
    for (int i = 0; i < count; i++)
        tables[cells[i].table ? cells[i].table : ""].push_back({i, cells[i].id ? cells[i].id : "",
                                                                cells[i].column ? cells[i].column : "",
                                                                cells[i].value ? cells[i].value : ""});
    return tables;
}

int apply_layout_cells(const std::vector<DataField> &layout, const std::vector<CellEdit> &cells,
                       const std::function<int(const std::string &id)> &row,
                       const std::function<uint8_t *(int row, const DataField &field)> &place, const GameTextFont *font,
                       const std::function<void(int index, const std::string &text)> &problem) {
    int changed = 0;
    for (const CellEdit &cell : cells) {
        if (zmod_table_column_is_info(cell.column.c_str()))
            continue; /* information, which no cell changes */
        const int r = row(cell.id);
        if (r < 0) {
            problem(cell.index, "the table has no row " + cell.id);
            continue;
        }
        const DataField *field = nullptr;
        for (const DataField &f : layout)
            if (cell.column == f.name)
                field = &f;
        if (!field) {
            problem(cell.index, "the table has no column " + cell.column);
            continue;
        }
        uint8_t *record = place(r, *field);
        if (zmod_table_cells_equal(cell.value.c_str(), format_field(*field, record, font).c_str()) ||
            (field->type != FieldType::Text && !field->bits &&
             format_field(*field, record, font) == reference_value(cell.value)))
            continue;
        std::string error;
        if (!parse_field(*field, cell.value, record, font, error)) {
            problem(cell.index, error);
            continue;
        }
        changed++;
    }
    return changed;
}

} // namespace zgc
