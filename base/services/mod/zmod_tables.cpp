/* Data tables of mods: the CSV form of the records of the games' data files (zmod.h,
 * docs/base/table-forms.md). */
#include "zohar/zmod.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

void copy_text(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

bool lower_ends_with(const std::string &text, const char *suffix) {
    const size_t n = std::strlen(suffix);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++) {
        char c = text[text.size() - n + i];
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c != suffix[i])
            return false;
    }
    return true;
}

/* The length of the UTF-8 sequence at p (of at most left bytes), 0 when it is not one. */
size_t utf8_length(const unsigned char *p, size_t left) {
    if (p[0] < 0x80)
        return 1;
    size_t n = p[0] >= 0xF0 && p[0] <= 0xF4 ? 4 : p[0] >= 0xE0 ? 3 : p[0] >= 0xC2 && p[0] < 0xE0 ? 2 : 0;
    if (n == 0 || n > left)
        return 0;
    for (size_t i = 1; i < n; i++)
        if ((p[i] & 0xC0) != 0x80)
            return 0;
    return n;
}

std::string line_text(int line) {
    return "line " + std::to_string(line) + ": ";
}

} // namespace

bool zmod_is_data_table(const char *key) {
    if (!key)
        return false;
    const std::string text = key;
    return text.rfind(ZMOD_TABLES_PREFIX, 0) == 0 && text.size() > std::strlen(ZMOD_TABLES_PREFIX) + 4 &&
           lower_ends_with(text, ".csv");
}

bool zmod_table_column_is_info(const char *column) {
    if (!column)
        return false;
    const size_t n = std::strlen(column);
    return n >= 2 && column[0] == '[' && column[n - 1] == ']';
}

namespace {

/* The value of a reference cell "<value> (<name>)": a value of no space, a space, a name in
 * parentheses. False for a cell of another form. */
bool reference_value(const std::string &cell, std::string &value) {
    const size_t open = cell.find(" (");
    if (open == std::string::npos || open == 0 || cell.back() != ')' || cell.find(' ') != open)
        return false;
    value = cell.substr(0, open);
    return true;
}

} // namespace

void zmod_table_cell_value(const char *cell, char *value, size_t size) {
    const std::string text = cell ? cell : "";
    std::string found;
    if (!reference_value(text, found))
        found = text;
    copy_text(value, size, found);
}

bool zmod_table_cells_equal(const char *mod, const char *game) {
    const std::string a = mod ? mod : "", b = game ? game : "";
    if (a == b)
        return true;
    std::string value, other;
    if (!reference_value(b, value))
        return false;
    return a == value || (reference_value(a, other) && other == value);
}

int zmod_table_parse(const void *data, size_t size, void (*header)(void *user, const char *const *names, int count),
                     void (*row)(void *user, const char *const *cells, int count, int line), void *user, char *error,
                     size_t error_size) {
    const unsigned char *p = static_cast<const unsigned char *>(data);
    if (!p && size)
        return Z_ERROR_INVALID_ARGUMENT;
    size_t at = 0;
    if (size >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF)
        at = 3;
    int line = 1;
    for (size_t i = at; i < size;) {
        const size_t n = utf8_length(p + i, size - i);
        if (n == 0) {
            copy_text(error, error_size, line_text(line) + "the file is not UTF-8");
            return Z_ERROR_FORMAT;
        }
        if (p[i] == '\n')
            line++;
        i += n;
    }
    line = 1;
    size_t columns = 0;
    int rows = 0;
    std::set<std::string> ids;
    std::vector<std::string> fields;
    std::vector<const char *> pointers;
    while (at < size) {
        /* One record: fields until a line break outside quotes. */
        const int start = line;
        fields.assign(1, std::string());
        bool ended = false;
        while (at < size && !ended) {
            const char c = static_cast<char>(p[at]);
            if (c == '"' && fields.back().empty()) {
                at++;
                bool closed = false;
                while (at < size) {
                    const char q = static_cast<char>(p[at]);
                    if (q == '"') {
                        if (at + 1 < size && p[at + 1] == '"') {
                            fields.back() += '"';
                            at += 2;
                            continue;
                        }
                        at++;
                        closed = true;
                        break;
                    }
                    if (q == '\r' && at + 1 < size && p[at + 1] == '\n') {
                        at++;
                        continue;
                    }
                    if (q == '\n')
                        line++;
                    fields.back() += q;
                    at++;
                }
                if (!closed) {
                    copy_text(error, error_size, line_text(start) + "a quote is not closed");
                    return Z_ERROR_FORMAT;
                }
                if (at < size && p[at] != ',' && p[at] != '\r' && p[at] != '\n') {
                    copy_text(error, error_size, line_text(line) + "a quoted field goes on after its closing quote");
                    return Z_ERROR_FORMAT;
                }
                continue;
            }
            if (c == ',') {
                fields.emplace_back();
                at++;
            } else if (c == '\r' && at + 1 < size && p[at + 1] == '\n') {
                at += 2;
                ended = true;
            } else if (c == '\n' || c == '\r') {
                at++;
                ended = true;
            } else {
                fields.back() += c;
                at++;
            }
        }
        if (ended)
            line++;
        if (fields.size() == 1 && fields[0].empty())
            continue; /* an empty line */
        pointers.clear();
        for (const std::string &f : fields)
            pointers.push_back(f.c_str());
        if (columns == 0) {
            if (fields[0] != "id") {
                copy_text(error, error_size, line_text(start) + "the first column must be id, not " + fields[0]);
                return Z_ERROR_FORMAT;
            }
            std::set<std::string> names;
            for (const std::string &f : fields) {
                if (f.empty()) {
                    copy_text(error, error_size, line_text(start) + "a column has no name");
                    return Z_ERROR_FORMAT;
                }
                if (!names.insert(f).second) {
                    copy_text(error, error_size, line_text(start) + "the column " + f + " is there twice");
                    return Z_ERROR_FORMAT;
                }
            }
            columns = fields.size();
            if (header)
                header(user, pointers.data(), static_cast<int>(pointers.size()));
            continue;
        }
        if (fields.size() != columns) {
            copy_text(error, error_size,
                      line_text(start) + "a row has " + std::to_string(fields.size()) + " cells, the header " +
                          std::to_string(columns));
            return Z_ERROR_FORMAT;
        }
        if (fields[0].empty()) {
            copy_text(error, error_size, line_text(start) + "the id is empty");
            return Z_ERROR_FORMAT;
        }
        if (!ids.insert(fields[0]).second) {
            copy_text(error, error_size, line_text(start) + "the id " + fields[0] + " is there twice");
            return Z_ERROR_FORMAT;
        }
        if (row)
            row(user, pointers.data(), static_cast<int>(pointers.size()), start);
        rows++;
    }
    if (columns == 0) {
        copy_text(error, error_size, "the file is empty: its first line must name the columns, the first id");
        return Z_ERROR_FORMAT;
    }
    return rows;
}

void zmod_table_format(const char *const *cells, int count, bool header,
                       void (*out)(void *user, const char *data, size_t size), void *user) {
    if (!out)
        return;
    std::string record;
    if (header) {
        /* The byte order mark first: spreadsheet programs read a CSV file without one in the
         * system's code page, which shows every letter beyond ASCII wrongly. */
        record = "\xEF\xBB\xBF";
    }
    for (int f = 0; f < count; f++) {
        const std::string text = cells && cells[f] ? cells[f] : "";
        const bool quote = text.find_first_of(",\"\r\n") != std::string::npos ||
                           (!text.empty() &&
                            (text.front() == ' ' || text.back() == ' ' || text.front() == '\t' || text.back() == '\t'));
        if (f)
            record += ',';
        if (!quote) {
            record += text;
            continue;
        }
        record += '"';
        for (char c : text) {
            if (c == '"')
                record += '"';
            record += c;
        }
        record += '"';
    }
    record += "\r\n";
    out(user, record.data(), record.size());
}
