/* Text tables of mods: the CSV form of rows (zmod.h, docs/base/text-forms.md). */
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

} // namespace

bool zmod_is_text_table(const char *key) {
    if (!key)
        return false;
    const std::string text = key;
    return text.rfind(ZMOD_TEXT_PREFIX, 0) == 0 && text.size() > std::strlen(ZMOD_TEXT_PREFIX) + 4 &&
           lower_ends_with(text, ".csv");
}

bool zmod_is_glyph_patch(const char *key) {
    if (!key)
        return false;
    const std::string text = key;
    return text.rfind(ZMOD_GLYPHS_PREFIX, 0) == 0 &&
           text.find('\\', std::strlen(ZMOD_GLYPHS_PREFIX)) == std::string::npos &&
           text.size() > std::strlen(ZMOD_GLYPHS_PREFIX) + 4 && lower_ends_with(text, ".txt");
}

int zmod_text_parse(const void *data, size_t size, void (*row)(void *user, const ZmodTextRow *row), void *user,
                    char *error, size_t error_size) {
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
            copy_text(error, error_size, "line " + std::to_string(line) + ": the file is not UTF-8");
            return Z_ERROR_FORMAT;
        }
        if (p[i] == '\n')
            line++;
        i += n;
    }
    line = 1;
    bool header = true;
    int rows = 0;
    std::set<std::string> ids;
    std::vector<std::string> fields;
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
                    copy_text(error, error_size, "line " + std::to_string(start) + ": a quote is not closed");
                    return Z_ERROR_FORMAT;
                }
                if (at < size && p[at] != ',' && p[at] != '\r' && p[at] != '\n') {
                    copy_text(error, error_size,
                              "line " + std::to_string(line) + ": a quoted field goes on after its closing quote");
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
        if (header) {
            std::string text;
            for (size_t f = 0; f < fields.size(); f++)
                text += (f ? "," : "") + fields[f];
            if (fields.size() < 4 || fields[0] != "id" || fields[1] != "context" || fields[2] != "original" ||
                fields[3] != "text") {
                copy_text(error, error_size,
                          "line " + std::to_string(start) + ": the first line must be " ZMOD_TEXT_HEADER ", not " +
                              text);
                return Z_ERROR_FORMAT;
            }
            header = false;
            continue;
        }
        if (fields.size() < 4) {
            copy_text(error, error_size,
                      "line " + std::to_string(start) + ": a row has four fields: " ZMOD_TEXT_HEADER);
            return Z_ERROR_FORMAT;
        }
        if (fields[0].empty()) {
            copy_text(error, error_size, "line " + std::to_string(start) + ": the id is empty");
            return Z_ERROR_FORMAT;
        }
        if (!ids.insert(fields[0]).second) {
            copy_text(error, error_size, "line " + std::to_string(start) + ": the id " + fields[0] + " is there twice");
            return Z_ERROR_FORMAT;
        }
        ZmodTextRow r = {fields[0].c_str(), fields[1].c_str(), fields[2].c_str(), fields[3].c_str(), start};
        if (row)
            row(user, &r);
        rows++;
    }
    if (header) {
        copy_text(error, error_size, "the file is empty: its first line must be " ZMOD_TEXT_HEADER);
        return Z_ERROR_FORMAT;
    }
    return rows;
}

void zmod_text_format(const ZmodTextRow *row, void (*out)(void *user, const char *data, size_t size), void *user) {
    if (!out)
        return;
    if (!row) {
        /* The byte order mark first: spreadsheet programs read a CSV file without one in the
         * system's code page, which shows every letter beyond ASCII wrongly. */
        static const char kHeader[] = "\xEF\xBB\xBF" ZMOD_TEXT_HEADER "\r\n";
        out(user, kHeader, sizeof(kHeader) - 1);
        return;
    }
    const char *fields[4] = {row->id, row->context, row->original, row->text};
    std::string record;
    for (int f = 0; f < 4; f++) {
        const std::string text = fields[f] ? fields[f] : "";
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
