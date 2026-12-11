#include "zohar/zstr.h"
#include "zohar/zcfg.h"

#include "zohar/zlog.h"

#include <tomlc17.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct ZcfgOption {
    std::string key;
    int type = ZCFG_BOOL;
    ZcfgMeta meta = {nullptr, ZCFG_APPLY_NOW};
    std::string description_key;
    /* Numbers are stored as one atomic so getters need no lock. */
    std::atomic<int> int_value{0};
    std::atomic<float> float_value{0.0f};
    int int_default = 0, int_min = 0, int_max = 0;
    float float_default = 0, float_min = 0, float_max = 0;
    std::string string_value, string_default;
    const char *const *enum_names = nullptr;
    /* zcfg_hold_for_run: the value that the file gets while the present one is for this run only. */
    bool held = false;
    int held_int = 0;
    float held_float = 0;
    std::string held_string;
    /* The value the option had here when the file was last read or written (zcfg_save_shared). */
    int seen_int = 0;
    float seen_float = 0;
    std::string seen_string;
    struct Callback {
        void (*function)(void *);
        void *user;
    };
    std::vector<Callback> callbacks;

    void notify() {
        held = false; /* a change of value ends a hold */
        for (const Callback &c : callbacks)
            c.function(c.user);
    }
};

struct ZcfgRegistry {
    std::vector<std::unique_ptr<ZcfgOption>> options;
    std::vector<std::string> retired;   /* zcfg_retire */
    std::vector<std::string> elsewhere; /* zcfg_owned_elsewhere: prefixes */
};

namespace {

int log_channel() {
    static const int channel = zlog_channel("cfg");
    return channel;
}

ZcfgOption *add_option(ZcfgRegistry *r, const char *key, int type, const ZcfgMeta *meta) {
    if (ZcfgOption *existing = zcfg_find(r, key)) {
        ZDBG_ASSERT(existing->type == type);
        return nullptr;
    }
    auto option = std::make_unique<ZcfgOption>();
    option->key = key;
    option->type = type;
    if (meta) {
        option->meta.apply = meta->apply;
        if (meta->description_key)
            option->description_key = meta->description_key;
    }
    r->options.push_back(std::move(option));
    return r->options.back().get();
}

/* Writes a TOML basic string. */
void write_string(FILE *f, const std::string &s) {
    std::fputc('"', f);
    for (unsigned char c : s) {
        switch (c) {
        case '"': std::fputs("\\\"", f); break;
        case '\\': std::fputs("\\\\", f); break;
        case '\n': std::fputs("\\n", f); break;
        case '\r': std::fputs("\\r", f); break;
        case '\t': std::fputs("\\t", f); break;
        default:
            if (c < 0x20 || c == 0x7f)
                std::fprintf(f, "\\u%04X", c);
            else
                std::fputc(c, f);
        }
    }
    std::fputc('"', f);
}

/* The value that a saved file gets: the held one while a hold lasts. */
int saved_int(const ZcfgOption *o) {
    return o->held ? o->held_int : o->int_value.load();
}
float saved_float(const ZcfgOption *o) {
    return o->held ? o->held_float : o->float_value.load();
}
const std::string &saved_string(const ZcfgOption *o) {
    return o->held ? o->held_string : o->string_value;
}
bool saved_is_default(const ZcfgOption *o) {
    switch (o->type) {
    case ZCFG_STRING: return saved_string(o) == o->string_default;
    case ZCFG_FLOAT: return saved_float(o) == o->float_default;
    default: return saved_int(o) == o->int_default;
    }
}

/* Whether the option was changed here since the file was last read or written. */
bool changed_here(const ZcfgOption *o) {
    switch (o->type) {
    case ZCFG_STRING: return saved_string(o) != o->seen_string;
    case ZCFG_FLOAT: return saved_float(o) != o->seen_float;
    default: return saved_int(o) != o->seen_int;
    }
}
void mark_seen(ZcfgOption *o) {
    o->seen_int = saved_int(o);
    o->seen_float = saved_float(o);
    o->seen_string = saved_string(o);
}

/* Writes the option's saved value, or its default, in TOML. */
void write_value(FILE *f, const ZcfgOption *o, bool use_default) {
    switch (o->type) {
    case ZCFG_BOOL: std::fputs((use_default ? o->int_default : saved_int(o)) ? "true" : "false", f); break;
    case ZCFG_INT: std::fprintf(f, "%d", use_default ? o->int_default : saved_int(o)); break;
    case ZCFG_ENUM: write_string(f, o->enum_names[use_default ? o->int_default : saved_int(o)]); break;
    case ZCFG_STRING: write_string(f, use_default ? o->string_default : saved_string(o)); break;
    case ZCFG_FLOAT: {
        char text[64];
        std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(use_default ? o->float_default : saved_float(o)));
        if (!std::strpbrk(text, ".en")) /* TOML floats need a fraction or an exponent */
            std::strcat(text, ".0");
        std::fputs(text, f);
        break;
    }
    }
}

/* Writes text as comment lines of at most about 96 columns, broken between words. */
void write_comment(FILE *f, const std::string &text) {
    const size_t width = 94;
    size_t at = 0;
    while (at < text.size()) {
        /* A line break of the text ends a comment line; a long line wraps at a space. */
        const size_t line_end = std::min(text.find('\n', at), text.size());
        size_t end = at + width;
        if (end >= line_end) {
            end = line_end;
        } else {
            size_t space = text.rfind(' ', end);
            if (space != std::string::npos && space > at)
                end = space;
        }
        std::fprintf(f, "# %s\n", text.substr(at, end - at).c_str());
        at = end;
        if (at < text.size() && text[at] == '\n')
            at++;
        while (at < text.size() && text[at] == ' ')
            at++;
    }
}

void apply_datum(ZcfgOption *o, const toml_datum_t &d) {
    int result = Z_ERROR_FORMAT;
    switch (o->type) {
    case ZCFG_BOOL:
        if (d.type == TOML_BOOLEAN)
            result = zcfg_set_bool(o, d.u.boolean);
        break;
    case ZCFG_INT:
        if (d.type == TOML_INT64)
            result = (d.u.int64 < INT32_MIN || d.u.int64 > INT32_MAX) ? Z_ERROR_RANGE
                                                                      : zcfg_set_int(o, static_cast<int>(d.u.int64));
        break;
    case ZCFG_ENUM:
        if (d.type == TOML_STRING)
            result = zcfg_set_from_text(o, d.u.s);
        break;
    case ZCFG_STRING:
        if (d.type == TOML_STRING)
            result = zcfg_set_string(o, d.u.s);
        break;
    case ZCFG_FLOAT:
        if (d.type == TOML_FP64)
            result = zcfg_set_float(o, static_cast<float>(d.u.fp64));
        else if (d.type == TOML_INT64)
            result = zcfg_set_float(o, static_cast<float>(d.u.int64));
        break;
    }
    if (result != Z_OK)
        zlog_write(log_channel(), ZLOG_WARN, "line %d: value of '%s' rejected (%s), default kept", d.lineno,
                   o->key.c_str(), result == Z_ERROR_RANGE ? "out of range" : "wrong type");
}

bool is_retired(const ZcfgRegistry *r, const std::string &key) {
    return std::find(r->retired.begin(), r->retired.end(), key) != r->retired.end();
}

bool is_owned_elsewhere(const ZcfgRegistry *r, const std::string &key) {
    for (const std::string &prefix : r->elsewhere) {
        if (key.compare(0, prefix.size(), prefix) == 0)
            return true;
    }
    return false;
}

void walk_table(ZcfgRegistry *r, const toml_datum_t &table, const std::string &prefix) {
    for (int i = 0; i < table.u.tab.size; i++) {
        std::string key = prefix.empty() ? table.u.tab.key[i] : prefix + "." + table.u.tab.key[i];
        const toml_datum_t &value = table.u.tab.value[i];
        if (ZcfgOption *o = zcfg_find(r, key.c_str())) {
            apply_datum(o, value);
            mark_seen(o);
        } else if (is_retired(r, key))
            zlog_write(log_channel(), ZLOG_INFO, "line %d: '%s' is no longer an option, the next save drops it",
                       value.lineno, key.c_str());
        else if (value.type == TOML_TABLE)
            walk_table(r, value, key);
        else if (!is_owned_elsewhere(r, key))
            zlog_write(log_channel(), ZLOG_WARN, "line %d: unknown option '%s' skipped", value.lineno, key.c_str());
    }
}

} // namespace

ZcfgRegistry *zcfg_registry_create(void) {
    return new ZcfgRegistry();
}

void zcfg_registry_destroy(ZcfgRegistry *r) {
    delete r;
}

ZcfgOption *zcfg_register_bool(ZcfgRegistry *r, const char *key, bool default_value, const ZcfgMeta *meta) {
    ZcfgOption *o = add_option(r, key, ZCFG_BOOL, meta);
    if (!o)
        return zcfg_find(r, key);
    o->int_default = default_value;
    o->int_min = 0;
    o->int_max = 1;
    o->int_value.store(default_value);
    mark_seen(o);
    return o;
}

ZcfgOption *zcfg_register_int(ZcfgRegistry *r, const char *key, int default_value, int min, int max,
                              const ZcfgMeta *meta) {
    ZDBG_ASSERT(min <= default_value && default_value <= max);
    ZcfgOption *o = add_option(r, key, ZCFG_INT, meta);
    if (!o)
        return zcfg_find(r, key);
    o->int_default = default_value;
    o->int_min = min;
    o->int_max = max;
    o->int_value.store(default_value);
    mark_seen(o);
    return o;
}

ZcfgOption *zcfg_register_enum(ZcfgRegistry *r, const char *key, int default_value, const char *const *names, int count,
                               const ZcfgMeta *meta) {
    ZDBG_ASSERT(count > 0 && default_value >= 0 && default_value < count);
    ZcfgOption *o = add_option(r, key, ZCFG_ENUM, meta);
    if (!o)
        return zcfg_find(r, key);
    o->int_default = default_value;
    o->int_min = 0;
    o->int_max = count - 1;
    o->enum_names = names;
    o->int_value.store(default_value);
    mark_seen(o);
    return o;
}

ZcfgOption *zcfg_register_string(ZcfgRegistry *r, const char *key, const char *default_value, const ZcfgMeta *meta) {
    ZcfgOption *o = add_option(r, key, ZCFG_STRING, meta);
    if (!o)
        return zcfg_find(r, key);
    o->string_default = default_value ? default_value : "";
    o->string_value = o->string_default;
    mark_seen(o);
    return o;
}

ZcfgOption *zcfg_register_float(ZcfgRegistry *r, const char *key, float default_value, float min, float max,
                                const ZcfgMeta *meta) {
    ZDBG_ASSERT(min <= default_value && default_value <= max);
    ZcfgOption *o = add_option(r, key, ZCFG_FLOAT, meta);
    if (!o)
        return zcfg_find(r, key);
    o->float_default = default_value;
    o->float_min = min;
    o->float_max = max;
    o->float_value.store(default_value);
    mark_seen(o);
    return o;
}

void zcfg_retire(ZcfgRegistry *r, const char *key) {
    if (!is_retired(r, key))
        r->retired.push_back(key);
}

void zcfg_owned_elsewhere(ZcfgRegistry *r, const char *prefix) {
    if (std::find(r->elsewhere.begin(), r->elsewhere.end(), prefix) == r->elsewhere.end())
        r->elsewhere.push_back(prefix);
}

ZcfgOption *zcfg_find(ZcfgRegistry *r, const char *key) {
    for (auto &o : r->options) {
        if (o->key == key)
            return o.get();
    }
    return nullptr;
}

int zcfg_count(const ZcfgRegistry *r) {
    return static_cast<int>(r->options.size());
}

ZcfgOption *zcfg_at(ZcfgRegistry *r, int index) {
    if (index < 0 || index >= zcfg_count(r))
        return nullptr;
    return r->options[static_cast<size_t>(index)].get();
}

const char *zcfg_key(const ZcfgOption *o) {
    return o->key.c_str();
}
int zcfg_type(const ZcfgOption *o) {
    return o->type;
}
int zcfg_apply(const ZcfgOption *o) {
    return o->meta.apply;
}
const char *zcfg_description_key(const ZcfgOption *o) {
    return o->description_key.empty() ? nullptr : o->description_key.c_str();
}
const char *zcfg_description(const ZcfgOption *o) {
    const std::string key = o->description_key.empty() ? "settings." + o->key : o->description_key;
    return zstr_english(key.c_str());
}

bool zcfg_is_default(const ZcfgOption *o) {
    switch (o->type) {
    case ZCFG_STRING: return o->string_value == o->string_default;
    case ZCFG_FLOAT: return o->float_value.load() == o->float_default;
    default: return o->int_value.load() == o->int_default;
    }
}

void zcfg_reset(ZcfgOption *o) {
    switch (o->type) {
    case ZCFG_STRING: zcfg_set_string(o, o->string_default.c_str()); break;
    case ZCFG_FLOAT: zcfg_set_float(o, o->float_default); break;
    default: zcfg_set_int(o, o->int_default); break;
    }
}

void zcfg_range(const ZcfgOption *o, double *min, double *max) {
    if (o->type == ZCFG_FLOAT) {
        *min = o->float_min;
        *max = o->float_max;
    } else {
        *min = o->int_min;
        *max = o->int_max;
    }
}

const char *zcfg_enum_name(const ZcfgOption *o, int value) {
    if (o->type != ZCFG_ENUM || value < 0 || value > o->int_max)
        return nullptr;
    return o->enum_names[value];
}

bool zcfg_get_bool(const ZcfgOption *o) {
    return o->int_value.load(std::memory_order_relaxed) != 0;
}
int zcfg_get_int(const ZcfgOption *o) {
    return o->int_value.load(std::memory_order_relaxed);
}
float zcfg_get_float(const ZcfgOption *o) {
    return o->float_value.load(std::memory_order_relaxed);
}
const char *zcfg_get_string(const ZcfgOption *o) {
    return o->string_value.c_str();
}

int zcfg_set_bool(ZcfgOption *o, bool value) {
    if (o->type != ZCFG_BOOL)
        return Z_ERROR_INVALID_ARGUMENT;
    return zcfg_set_int(o, value ? 1 : 0);
}

int zcfg_set_int(ZcfgOption *o, int value) {
    if (o->type != ZCFG_INT && o->type != ZCFG_ENUM && o->type != ZCFG_BOOL)
        return Z_ERROR_INVALID_ARGUMENT;
    if (value < o->int_min || value > o->int_max)
        return Z_ERROR_RANGE;
    if (o->int_value.exchange(value) != value)
        o->notify();
    return Z_OK;
}

int zcfg_set_float(ZcfgOption *o, float value) {
    if (o->type != ZCFG_FLOAT)
        return Z_ERROR_INVALID_ARGUMENT;
    if (!(value >= o->float_min && value <= o->float_max))
        return Z_ERROR_RANGE;
    if (o->float_value.exchange(value) != value)
        o->notify();
    return Z_OK;
}

int zcfg_set_string(ZcfgOption *o, const char *value) {
    if (o->type != ZCFG_STRING || !value)
        return Z_ERROR_INVALID_ARGUMENT;
    if (o->string_value != value) {
        o->string_value = value;
        o->notify();
    }
    return Z_OK;
}

int zcfg_set_from_text(ZcfgOption *o, const char *text) {
    switch (o->type) {
    case ZCFG_BOOL:
        if (!std::strcmp(text, "true") || !std::strcmp(text, "1") || !std::strcmp(text, "on"))
            return zcfg_set_bool(o, true);
        if (!std::strcmp(text, "false") || !std::strcmp(text, "0") || !std::strcmp(text, "off"))
            return zcfg_set_bool(o, false);
        return Z_ERROR_FORMAT;
    case ZCFG_ENUM:
        for (int i = 0; i <= o->int_max; i++) {
            if (!std::strcmp(o->enum_names[i], text))
                return zcfg_set_int(o, i);
        }
        [[fallthrough]];
    case ZCFG_INT: {
        char *end = nullptr;
        errno = 0;
        long value = std::strtol(text, &end, 0);
        if (end == text || *end != '\0' || errno != 0)
            return Z_ERROR_FORMAT;
        if (value < INT32_MIN || value > INT32_MAX)
            return Z_ERROR_RANGE;
        return zcfg_set_int(o, static_cast<int>(value));
    }
    case ZCFG_FLOAT: {
        char *end = nullptr;
        float value = std::strtof(text, &end);
        if (end == text || *end != '\0')
            return Z_ERROR_FORMAT;
        return zcfg_set_float(o, value);
    }
    case ZCFG_STRING: return zcfg_set_string(o, text);
    }
    return Z_ERROR_INVALID_ARGUMENT;
}

int zcfg_hold_for_run(ZcfgOption *o, const char *saved_text) {
    /* The text is parsed by an option of the same kind that nobody follows. */
    ZcfgOption scratch;
    scratch.type = o->type;
    scratch.int_min = o->int_min;
    scratch.int_max = o->int_max;
    scratch.float_min = o->float_min;
    scratch.float_max = o->float_max;
    scratch.enum_names = o->enum_names;
    scratch.int_value.store(o->int_value.load());
    scratch.float_value.store(o->float_value.load());
    scratch.string_value = o->string_value;
    int result = zcfg_set_from_text(&scratch, saved_text ? saved_text : "");
    if (result != Z_OK)
        return result;
    o->held = true;
    o->held_int = scratch.int_value.load();
    o->held_float = scratch.float_value.load();
    o->held_string = scratch.string_value;
    return Z_OK;
}

bool zcfg_held_for_run(const ZcfgOption *o) {
    return o->held;
}

void zcfg_release_hold(ZcfgOption *o) {
    o->held = false;
}

void zcfg_on_change(ZcfgOption *o, void (*callback)(void *user), void *user) {
    o->callbacks.push_back({callback, user});
}

int zcfg_load(ZcfgRegistry *r, const char *path) {
    FILE *f = std::fopen(path, "rb");
    if (!f)
        return Z_ERROR_NOT_FOUND;
    toml_result_t result = toml_parse_file(f);
    std::fclose(f);
    if (!result.ok) {
        zlog_write(log_channel(), ZLOG_ERROR, "%s: %s", path, result.errmsg);
        toml_free(result);
        return Z_ERROR_FORMAT;
    }
    walk_table(r, result.toptab, "");
    toml_free(result);
    return Z_OK;
}

namespace {

void walk_keys(const toml_datum_t &table, const std::string &prefix, const char *wanted,
               void (*key)(void *user, const char *key), void *user) {
    for (int i = 0; i < table.u.tab.size; i++) {
        std::string name = prefix.empty() ? table.u.tab.key[i] : prefix + "." + table.u.tab.key[i];
        const toml_datum_t &value = table.u.tab.value[i];
        if (value.type == TOML_TABLE)
            walk_keys(value, name, wanted, key, user);
        else if (name.compare(0, std::strlen(wanted), wanted) == 0)
            key(user, name.c_str());
    }
}

} // namespace

int zcfg_file_keys(const char *path, const char *prefix, void (*key)(void *user, const char *key), void *user) {
    FILE *f = std::fopen(path, "rb");
    if (!f)
        return Z_ERROR_NOT_FOUND;
    toml_result_t result = toml_parse_file(f);
    std::fclose(f);
    if (!result.ok) {
        toml_free(result);
        return Z_ERROR_FORMAT;
    }
    walk_keys(result.toptab, "", prefix ? prefix : "", key, user);
    toml_free(result);
    return Z_OK;
}

int zcfg_save(ZcfgRegistry *r, const char *path) {
    /* Written to a neighbour file first so a failed write keeps the old settings. */
    std::string temp_path = std::string(path) + ".tmp";
    FILE *f = std::fopen(temp_path.c_str(), "wb");
    if (!f)
        return Z_ERROR_IO;
    bool blank = false; /* a described option was written last and wants a blank line after it */
    for (auto &o : r->options) {
        const bool is_default = saved_is_default(o.get());
        const char *description = zcfg_description(o.get());
        if (!description) {
            if (is_default)
                continue;
            if (blank)
                std::fputc('\n', f);
            blank = false;
        } else {
            std::fputc('\n', f);
            std::string text = description;
            if (o->type == ZCFG_ENUM) {
                text += " One of:";
                for (int i = 0; i <= o->int_max; i++)
                    text += std::string(i ? ", " : " ") + o->enum_names[i];
                text += ".";
            } else if (o->type == ZCFG_INT) {
                text += " From " + std::to_string(o->int_min) + " to " + std::to_string(o->int_max) + ".";
            }
            write_comment(f, text);
            blank = true;
            if (is_default)
                std::fputs("# ", f); /* listed with its default, which a later version may change */
        }
        /* Dotted keys of bare segments are valid TOML as they are. */
        std::fprintf(f, "%s = ", o->key.c_str());
        write_value(f, o.get(), is_default);
        std::fputc('\n', f);
    }
    bool ok = std::ferror(f) == 0;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) {
        std::remove(temp_path.c_str());
        return Z_ERROR_IO;
    }
#ifdef _WIN32
    std::remove(path);
#endif
    if (std::rename(temp_path.c_str(), path) != 0)
        return Z_ERROR_IO;
    return Z_OK;
}

namespace {

/* A value of the file that no option here has, as an option that is always written. */
void keep_datum(ZcfgRegistry *r, const std::string &key, const toml_datum_t &d) {
    auto o = std::make_unique<ZcfgOption>();
    o->key = key;
    if (d.type == TOML_BOOLEAN) {
        o->type = ZCFG_BOOL;
        o->int_value.store(d.u.boolean);
        o->int_default = -1;
    } else if (d.type == TOML_INT64 && d.u.int64 > INT32_MIN && d.u.int64 <= INT32_MAX) {
        o->type = ZCFG_INT;
        o->int_value.store(static_cast<int>(d.u.int64));
        o->int_default = INT32_MIN;
    } else if (d.type == TOML_FP64) {
        o->type = ZCFG_FLOAT;
        o->float_value.store(static_cast<float>(d.u.fp64));
        o->float_default = NAN;
    } else if (d.type == TOML_STRING) {
        o->type = ZCFG_STRING;
        o->string_value = d.u.s;
        o->string_default = o->string_value + "-";
    } else {
        return;
    }
    r->options.push_back(std::move(o));
}

void read_shared(ZcfgRegistry *r, const toml_datum_t &table, const std::string &prefix, const char *const *kept) {
    for (int i = 0; i < table.u.tab.size; i++) {
        const std::string key = prefix.empty() ? table.u.tab.key[i] : prefix + "." + table.u.tab.key[i];
        const toml_datum_t &value = table.u.tab.value[i];
        if (ZcfgOption *o = zcfg_find(r, key.c_str())) {
            apply_datum(o, value);
        } else if (is_retired(r, key)) {
            continue; /* left out of the file, with all that a table under the key holds */
        } else if (value.type == TOML_TABLE) {
            read_shared(r, value, key, kept);
        } else {
            for (const char *const *k = kept; k && *k; k++) {
                if (key.compare(0, std::strlen(*k), *k) == 0) {
                    keep_datum(r, key, value);
                    break;
                }
            }
        }
    }
}

/* The options of r, in their order, with the values that the file has now, followed by the values of keys that
 * begin with one of kept, have no option and are not retired. Null when the file cannot be read. */
std::unique_ptr<ZcfgRegistry> file_values(const ZcfgRegistry *r, const char *path, const char *const *kept) {
    FILE *f = std::fopen(path, "rb");
    if (!f)
        return nullptr;
    toml_result_t parsed = toml_parse_file(f);
    std::fclose(f);
    if (!parsed.ok) {
        toml_free(parsed);
        return nullptr;
    }
    auto file = std::make_unique<ZcfgRegistry>();
    for (const auto &o : r->options) {
        auto copy = std::make_unique<ZcfgOption>();
        copy->key = o->key;
        copy->type = o->type;
        copy->description_key = o->description_key;
        copy->int_default = o->int_default;
        copy->int_min = o->int_min;
        copy->int_max = o->int_max;
        copy->float_default = o->float_default;
        copy->float_min = o->float_min;
        copy->float_max = o->float_max;
        copy->string_default = copy->string_value = o->string_default;
        copy->enum_names = o->enum_names;
        copy->int_value.store(o->int_default);
        copy->float_value.store(o->float_default);
        file->options.push_back(std::move(copy));
    }
    file->retired = r->retired;
    read_shared(file.get(), parsed.toptab, "", kept);
    toml_free(parsed);
    return file;
}

} // namespace

int zcfg_save_shared(ZcfgRegistry *r, const char *path, const char *const *kept) {
    const std::unique_ptr<ZcfgRegistry> file = file_values(r, path, kept);
    for (size_t i = 0; file && i < r->options.size(); i++) {
        const ZcfgOption *o = r->options[i].get();
        if (!changed_here(o))
            continue;
        file->options[i]->int_value.store(saved_int(o));
        file->options[i]->float_value.store(saved_float(o));
        file->options[i]->string_value = saved_string(o);
    }
    const int result = zcfg_save(file ? file.get() : r, path);
    if (result == Z_OK) {
        for (auto &o : r->options)
            mark_seen(o.get());
    }
    return result;
}

int zcfg_refresh(ZcfgRegistry *r, const char *path) {
    const std::unique_ptr<ZcfgRegistry> file = file_values(r, path, nullptr);
    if (!file)
        return Z_ERROR_NOT_FOUND;
    /* A callback may register options, which follow after these. */
    for (size_t i = 0; i < file->options.size(); i++) {
        ZcfgOption *o = r->options[i].get();
        const ZcfgOption *now = file->options[i].get();
        if (o->held || changed_here(o))
            continue;
        if (o->type == ZCFG_STRING)
            zcfg_set_string(o, now->string_value.c_str());
        else if (o->type == ZCFG_FLOAT)
            zcfg_set_float(o, now->float_value.load());
        else
            zcfg_set_int(o, now->int_value.load());
        mark_seen(o);
    }
    return Z_OK;
}
