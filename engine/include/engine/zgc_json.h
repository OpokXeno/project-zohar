/* A small JSON reader and writer for the converters' editable forms, such as a model as glTF
 * (zgc_model_gltf.h). The reader takes RFC 8259 text: objects keep their members in the order of
 * the text, numbers are read as doubles, strings are UTF-8 with their escapes resolved. */
#ifndef ZOHAR_ZGC_JSON_H
#define ZOHAR_ZGC_JSON_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zgc {

class JsonValue {
  public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<JsonValue> items;   /* an array */
    std::vector<std::string> names; /* an object: the names of its members */
    std::vector<JsonValue> values;  /* and their values, in the same order */

    bool is_null() const { return kind == Kind::Null; }
    bool is_number() const { return kind == Kind::Number; }
    bool is_string() const { return kind == Kind::String; }
    bool is_array() const { return kind == Kind::Array; }
    bool is_object() const { return kind == Kind::Object; }
    /* The member of an object, or null when there is none (or this is no object). */
    const JsonValue *get(const char *name) const;
    /* An element of an array, or null. */
    const JsonValue *at(size_t index) const;
    size_t size() const { return kind == Kind::Array ? items.size() : kind == Kind::Object ? values.size() : 0; }
    /* The value as a number, or fallback when it is none. */
    double number_or(double fallback) const { return kind == Kind::Number ? number : fallback; }
    /* A member's number, string or array, or the fallback when the member is absent or of
     * another kind. */
    double number_of(const char *name, double fallback) const;
    std::string string_of(const char *name, const std::string &fallback = std::string()) const;
};

/* Reads a whole text. False, with the place and the reason in error, when it is no JSON. */
bool json_parse(const char *text, size_t size, JsonValue &out, std::string &error);

/* A value as JSON text without spaces; numbers as the shortest text that reads back as the same double. */
std::string json_write(const JsonValue &value);

/* A string as a JSON string literal, quotes included. */
std::string json_quote(const std::string &text);
/* A float as the shortest decimal text that reads back as the same float ("%.9g"), and a
 * number that is not finite as 0, which JSON cannot hold. */
std::string json_float(float value);

} // namespace zgc

#endif
