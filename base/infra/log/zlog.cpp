#include "zohar/zlog.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

constexpr int kMaxChannels = 64;

struct Channel {
    std::string name;
    std::atomic<int> level{ZLOG_INFO};
};

struct SinkEntry {
    int handle;
    ZlogSink sink;
    void *user;
    FILE *owned_file;
};

struct State {
    std::mutex mutex;
    Channel channels[kMaxChannels];
    std::atomic<int> channel_count{0};
    std::vector<SinkEntry> sinks;
    int next_handle = 1;
    ZdbgAssertHandler assert_handler = nullptr;
    void *assert_user = nullptr;
    std::atomic<uint64_t> assert_counts[3] = {};
};

State &state() {
    static State s;
    return s;
}

const char *level_name(int level) {
    switch (level) {
    case ZLOG_TRACE: return "trace";
    case ZLOG_DEBUG: return "debug";
    case ZLOG_INFO: return "info";
    case ZLOG_WARN: return "warn";
    case ZLOG_ERROR: return "error";
    default: return "?";
    }
}

void console_sink(void *, int channel, int level, const char *text) {
    std::fprintf(level >= ZLOG_WARN ? stderr : stdout, "[%s] %s: %s\n", level_name(level), zlog_channel_name(channel),
                 text);
}

void file_sink(void *user, int channel, int level, const char *text) {
    FILE *f = static_cast<FILE *>(user);
    std::fprintf(f, "[%s] %s: %s\n", level_name(level), zlog_channel_name(channel), text);
    if (level >= ZLOG_WARN)
        std::fflush(f);
}

} // namespace

int zlog_channel(const char *name) {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    int count = s.channel_count.load();
    for (int i = 0; i < count; i++) {
        if (s.channels[i].name == name)
            return i;
    }
    if (count >= kMaxChannels)
        return 0;
    s.channels[count].name = name;
    s.channels[count].level.store(ZLOG_INFO);
    s.channel_count.store(count + 1);
    return count;
}

const char *zlog_channel_name(int channel) {
    State &s = state();
    if (channel < 0 || channel >= s.channel_count.load())
        return "?";
    return s.channels[channel].name.c_str();
}

void zlog_set_level(int channel, int level) {
    State &s = state();
    if (channel >= 0 && channel < s.channel_count.load())
        s.channels[channel].level.store(level);
}

int zlog_get_level(int channel) {
    State &s = state();
    if (channel < 0 || channel >= s.channel_count.load())
        return ZLOG_OFF;
    return s.channels[channel].level.load();
}

bool zlog_enabled(int channel, int level) {
    return level >= zlog_get_level(channel) && level < ZLOG_OFF;
}

void zlog_write(int channel, int level, const char *format, ...) {
    if (!zlog_enabled(channel, level))
        return;
    char stack_buffer[512];
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    int needed = std::vsnprintf(stack_buffer, sizeof(stack_buffer), format, args);
    va_end(args);
    std::string heap_buffer;
    const char *text = stack_buffer;
    if (needed >= static_cast<int>(sizeof(stack_buffer))) {
        heap_buffer.resize(static_cast<size_t>(needed) + 1);
        std::vsnprintf(heap_buffer.data(), heap_buffer.size(), format, copy);
        text = heap_buffer.c_str();
    }
    va_end(copy);

    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    for (const SinkEntry &entry : s.sinks)
        entry.sink(entry.user, channel, level, text);
}

int zlog_add_sink(ZlogSink sink, void *user) {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    int handle = s.next_handle++;
    s.sinks.push_back({handle, sink, user, nullptr});
    return handle;
}

void zlog_remove_sink(int handle) {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    for (size_t i = 0; i < s.sinks.size(); i++) {
        if (s.sinks[i].handle == handle) {
            if (s.sinks[i].owned_file)
                std::fclose(s.sinks[i].owned_file);
            s.sinks.erase(s.sinks.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

int zlog_add_console_sink(void) {
    return zlog_add_sink(console_sink, nullptr);
}

int zlog_add_file_sink(const char *path) {
    FILE *f = std::fopen(path, "w");
    if (!f)
        return Z_ERROR_IO;
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    int handle = s.next_handle++;
    s.sinks.push_back({handle, file_sink, f, f});
    return handle;
}

void zdbg_set_assert_handler(ZdbgAssertHandler handler, void *user) {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.assert_handler = handler;
    s.assert_user = user;
}

uint64_t zdbg_assert_count(int kind) {
    if (kind < 0 || kind > 2)
        return 0;
    return state().assert_counts[kind].load();
}

void zdbg_assert_fail(int kind, const char *file, int line, const char *text) {
    State &s = state();
    if (kind >= 0 && kind <= 2)
        s.assert_counts[kind].fetch_add(1);
    static const int channel = zlog_channel("assert");
    static const char *const kind_names[] = {"invariant", "limit", "original bug"};
    const char *kind_name = (kind >= 0 && kind <= 2) ? kind_names[kind] : "?";
    zlog_write(channel, kind == ZDBG_KIND_INVARIANT ? ZLOG_ERROR : ZLOG_WARN, "%s: %s (%s:%d)", kind_name, text, file,
               line);
    ZdbgAssertHandler handler;
    void *user;
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        handler = s.assert_handler;
        user = s.assert_user;
    }
    bool handled = handler ? handler(user, kind, file, line, text) : false;
    /* Only a broken invariant stops the program. Limits and original bugs are reports. */
    if (kind == ZDBG_KIND_INVARIANT && !handled)
        std::abort();
}
