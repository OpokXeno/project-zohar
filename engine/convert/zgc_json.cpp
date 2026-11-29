#include "engine/zgc_json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace zgc {

const JsonValue *JsonValue::get(const char *name) const {
    if (kind != Kind::Object)
        return nullptr;
    for (size_t i = 0; i < names.size(); i++)
        if (names[i] == name)
            return &values[i];
    return nullptr;
}

const JsonValue *JsonValue::at(size_t index) const {
    return kind == Kind::Array && index < items.size() ? &items[index] : nullptr;
}

double JsonValue::number_of(const char *name, double fallback) const {
    const JsonValue *v = get(name);
    return v ? v->number_or(fallback) : fallback;
}

std::string JsonValue::string_of(const char *name, const std::string &fallback) const {
    const JsonValue *v = get(name);
    return v && v->is_string() ? v->text : fallback;
}

namespace {

/* Nesting deeper than this is refused, so that a damaged file cannot exhaust the stack. */
const int kMaxDepth = 256;

class Reader {
  public:
    Reader(const char *text, size_t size) : p_(text), begin_(text), end_(text + size) {}

    bool document(JsonValue &out, std::string &error) {
        space();
        if (!value(out, 0) || (space(), p_ != end_)) {
            if (error_.empty())
                error_ = "text after the value";
            error = "JSON at byte " + std::to_string(p_ - begin_) + ": " + error_;
            return false;
        }
        return true;
    }

  private:
    bool fail(const char *why) {
        if (error_.empty())
            error_ = why;
        return false;
    }
    void space() {
        while (p_ != end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r'))
            p_++;
    }
    bool word(const char *w) {
        size_t n = std::strlen(w);
        if (static_cast<size_t>(end_ - p_) < n || std::memcmp(p_, w, n) != 0)
            return fail("an unknown word");
        p_ += n;
        return true;
    }
    static void put_utf8(std::string &out, uint32_t c) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    bool hex4(uint32_t &out) {
        if (end_ - p_ < 4)
            return fail("a short escape");
        out = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p_++;
            out <<= 4;
            if (c >= '0' && c <= '9')
                out |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f')
                out |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                out |= static_cast<uint32_t>(c - 'A' + 10);
            else
                return fail("a bad escape");
        }
        return true;
    }
    bool string(std::string &out) {
        p_++; /* the opening quote */
        out.clear();
        while (p_ != end_ && *p_ != '"') {
            char c = *p_++;
            if (static_cast<unsigned char>(c) < 0x20)
                return fail("a control character in a string");
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p_ == end_)
                return fail("an unfinished string");
            c = *p_++;
            switch (c) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t code = 0;
                if (!hex4(code))
                    return false;
                if (code >= 0xD800 && code < 0xDC00 && end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                    p_ += 2;
                    uint32_t low = 0;
                    if (!hex4(low))
                        return false;
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                }
                put_utf8(out, code);
                break;
            }
            default: return fail("a bad escape");
            }
        }
        if (p_ == end_)
            return fail("an unfinished string");
        p_++;
        return true;
    }
    bool number(double &out) {
        const char *start = p_;
        if (p_ != end_ && *p_ == '-')
            p_++;
        while (p_ != end_ &&
               ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || *p_ == '+' || *p_ == '-'))
            p_++;
        std::string text(start, p_);
        char *stop = nullptr;
        out = std::strtod(text.c_str(), &stop);
        if (text.empty() || !stop || *stop != 0)
            return fail("a bad number");
        return true;
    }
    bool value(JsonValue &out, int depth) {
        if (depth > kMaxDepth)
            return fail("nesting too deep");
        if (p_ == end_)
            return fail("a missing value");
        out = JsonValue();
        char c = *p_;
        if (c == '{') {
            out.kind = JsonValue::Kind::Object;
            p_++;
            space();
            if (p_ != end_ && *p_ == '}') {
                p_++;
                return true;
            }
            for (;;) {
                space();
                if (p_ == end_ || *p_ != '"')
                    return fail("a member without a name");
                std::string name;
                if (!string(name))
                    return false;
                space();
                if (p_ == end_ || *p_ != ':')
                    return fail("a missing ':'");
                p_++;
                space();
                out.names.push_back(std::move(name));
                out.values.emplace_back();
                if (!value(out.values.back(), depth + 1))
                    return false;
                space();
                if (p_ != end_ && *p_ == ',') {
                    p_++;
                    continue;
                }
                if (p_ != end_ && *p_ == '}') {
                    p_++;
                    return true;
                }
                return fail("a missing ',' or '}'");
            }
        }
        if (c == '[') {
            out.kind = JsonValue::Kind::Array;
            p_++;
            space();
            if (p_ != end_ && *p_ == ']') {
                p_++;
                return true;
            }
            for (;;) {
                space();
                out.items.emplace_back();
                if (!value(out.items.back(), depth + 1))
                    return false;
                space();
                if (p_ != end_ && *p_ == ',') {
                    p_++;
                    continue;
                }
                if (p_ != end_ && *p_ == ']') {
                    p_++;
                    return true;
                }
                return fail("a missing ',' or ']'");
            }
        }
        if (c == '"') {
            out.kind = JsonValue::Kind::String;
            return string(out.text);
        }
        if (c == 't' || c == 'f') {
            out.kind = JsonValue::Kind::Bool;
            out.boolean = c == 't';
            return word(c == 't' ? "true" : "false");
        }
        if (c == 'n')
            return word("null");
        out.kind = JsonValue::Kind::Number;
        return number(out.number);
    }

    const char *p_, *begin_, *end_;
    std::string error_;
};

} // namespace

bool json_parse(const char *text, size_t size, JsonValue &out, std::string &error) {
    /* A byte order mark is no part of the value. */
    if (size >= 3 && std::memcmp(text, "\xEF\xBB\xBF", 3) == 0) {
        text += 3;
        size -= 3;
    }
    Reader reader(text, size);
    return reader.document(out, error);
}

std::string json_quote(const std::string &text) {
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            char escape[8];
            std::snprintf(escape, sizeof(escape), "\\u%04x", c);
            out += escape;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out + "\"";
}

std::string json_write(const JsonValue &value) {
    switch (value.kind) {
    case JsonValue::Kind::Null: return "null";
    case JsonValue::Kind::Bool: return value.boolean ? "true" : "false";
    case JsonValue::Kind::Number: {
        if (!std::isfinite(value.number))
            return "0";
        char text[40];
        std::snprintf(text, sizeof(text), "%.17g", value.number);
        return text;
    }
    case JsonValue::Kind::String: return json_quote(value.text);
    case JsonValue::Kind::Array: {
        std::string out = "[";
        for (size_t i = 0; i < value.items.size(); i++)
            out += (i ? "," : "") + json_write(value.items[i]);
        return out + "]";
    }
    case JsonValue::Kind::Object: {
        std::string out = "{";
        for (size_t i = 0; i < value.values.size(); i++)
            out += (i ? "," : "") + json_quote(value.names[i]) + ":" + json_write(value.values[i]);
        return out + "}";
    }
    }
    return "null";
}

std::string json_float(float value) {
    if (!std::isfinite(value))
        return "0";
    char text[32];
    std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(value));
    return text;
}

} // namespace zgc
