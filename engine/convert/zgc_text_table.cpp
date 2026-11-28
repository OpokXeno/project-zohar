/* The program's text tables: see zgc_text_table.h. */
#include "engine/zgc_text_table.h"

#include <cstring>

namespace zgc {

namespace {

int hex_digit(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* The literals of [p, end) joined, as zgs_text.c reads them. False for a malformed value. */
bool decode_literals(const char *p, const char *end, std::string &out) {
    out.clear();
    int pieces = 0;
    for (;;) {
        while (p < end && (*p == ' ' || *p == '\t'))
            p++;
        if (p >= end)
            return pieces > 0;
        if (*p != '"')
            return false;
        p++;
        pieces++;
        for (;;) {
            if (p >= end)
                return false;
            int c = static_cast<unsigned char>(*p++);
            if (c == '"')
                break;
            if (c != '\\') {
                out += static_cast<char>(c);
                continue;
            }
            if (p >= end)
                return false;
            c = static_cast<unsigned char>(*p++);
            switch (c) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'a': out += '\a'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'v': out += '\v'; break;
            case 'e': out += static_cast<char>(27); break;
            case '\\':
            case '"':
            case '\'':
            case '?': out += static_cast<char>(c); break;
            case 'x': {
                int value = 0, digits = 0, d;
                while (p < end && (d = hex_digit(static_cast<unsigned char>(*p))) >= 0) {
                    value = (value * 16 + d) & 0xFF;
                    p++;
                    digits++;
                }
                if (!digits)
                    return false;
                out += static_cast<char>(value);
                break;
            }
            default:
                if (c >= '0' && c <= '7') {
                    int value = c - '0';
                    for (int k = 0; k < 2 && p < end && *p >= '0' && *p <= '7'; k++)
                        value = value * 8 + (*p++ - '0');
                    out += static_cast<char>(value & 0xFF);
                    break;
                }
                return false;
            }
        }
    }
}

} // namespace

std::vector<TableEntry> parse_text_table(const std::string &text) {
    std::vector<TableEntry> entries;
    std::map<std::string, size_t> at;
    std::string source;
    for (size_t p = 0; p < text.size();) {
        size_t eol = text.find('\n', p);
        if (eol == std::string::npos)
            eol = text.size();
        size_t stop = eol > p && text[eol - 1] == '\r' ? eol - 1 : eol;
        const std::string line = text.substr(p, stop - p);
        p = eol + 1;
        if (line.empty())
            continue;
        if (line[0] == '#') {
            if (line.rfind("# src/", 0) == 0)
                source = line.substr(2);
            continue;
        }
        size_t key_end = 0;
        while (key_end < line.size() && line[key_end] != ' ' && line[key_end] != '\t')
            key_end++;
        TableEntry e;
        e.key = line.substr(0, key_end);
        e.source = source;
        if (key_end >= line.size() || !decode_literals(line.data() + key_end, line.data() + line.size(), e.bytes))
            continue;
        auto known = at.find(e.key);
        if (known != at.end()) {
            entries[known->second] = e;
            continue;
        }
        at[e.key] = entries.size();
        entries.push_back(e);
    }
    return entries;
}

std::string format_table_entry(const std::string &key, const std::string &bytes) {
    std::string line = key + " \"";
    for (unsigned char c : bytes) {
        if (c < 0x20 || c > 0x7E || c == '"' || c == '\\') {
            char escape[5] = {'\\', static_cast<char>('0' + (c >> 6)), static_cast<char>('0' + ((c >> 3) & 7)),
                              static_cast<char>('0' + (c & 7)), 0};
            line += escape;
        } else {
            line += static_cast<char>(c);
        }
    }
    return line + "\"";
}

std::string text_conversions(const std::string &bytes) {
    std::string out;
    const char *text = bytes.c_str();
    const char *end = text + bytes.size();
    for (const char *p = text; p < end; p++) {
        if (*p != '%')
            continue;
        const char *q = p + 1;
        while (q < end && *q && std::strchr("-+ #0", *q))
            q++;
        if (q < end && *q == '*')
            q++;
        else
            while (q < end && *q >= '0' && *q <= '9')
                q++;
        if (q < end && *q == '.') {
            q++;
            if (q < end && *q == '*')
                q++;
            else
                while (q < end && *q >= '0' && *q <= '9')
                    q++;
        }
        if (q + 1 < end && ((q[0] == 'h' && q[1] == 'h') || (q[0] == 'l' && q[1] == 'l')))
            q += 2;
        else if (q < end && *q && std::strchr("hljztL", *q))
            q++;
        if (q < end && *q && std::strchr("diouxXeEfFgGaAcspn%", *q)) {
            if (*q != '%')
                out += *q;
            p = q;
        }
    }
    return out;
}

} // namespace zgc
