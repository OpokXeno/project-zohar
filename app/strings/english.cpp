#include "strings/english.h"

#include "zohar/zlog.h"
#include "zohar/zstr.h"

#include <cstring>
#include <mutex>

extern const char zohar_lang_english_text[];

namespace {

void log_problem(void *, int, const char *key, int line, const char *message) {
    zlog_write(zlog_channel("ui"), ZLOG_ERROR, "built-in English texts, line %d, %s: %s", line, key, message);
}

} // namespace

void lang_english_register(void) {
    static std::once_flag once;
    std::call_once(once, [] {
        if (zstr_add_text(zohar_lang_english_text, std::strlen(zohar_lang_english_text), log_problem, nullptr) < 0)
            zlog_write(zlog_channel("ui"), ZLOG_ERROR, "the built-in English texts cannot be read");
    });
}
