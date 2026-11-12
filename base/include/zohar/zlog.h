/* Logging and assertions.
 *
 * Channels are created by name. Each channel has a level, and a message below
 * the channel's level costs one comparison. Sinks receive formatted text.
 * All functions may be called from any thread. */
#ifndef ZOHAR_ZLOG_H
#define ZOHAR_ZLOG_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef enum ZlogLevel {
    ZLOG_TRACE = 0,
    ZLOG_DEBUG = 1,
    ZLOG_INFO = 2,
    ZLOG_WARN = 3,
    ZLOG_ERROR = 4,
    ZLOG_OFF = 5
} ZlogLevel;

typedef void (*ZlogSink)(void *user, int channel, int level, const char *text);

/* Returns the id of the channel with this name, creating it at ZLOG_INFO. */
int zlog_channel(const char *name);
const char *zlog_channel_name(int channel);
void zlog_set_level(int channel, int level);
int zlog_get_level(int channel);
bool zlog_enabled(int channel, int level);

/* Formats and delivers a message to every sink if the channel admits the level. */
void zlog_write(int channel, int level, const char *format, ...) ZOHAR_PRINTF(3, 4);

/* Adds a sink. Returns a handle for zlog_remove_sink. */
int zlog_add_sink(ZlogSink sink, void *user);
void zlog_remove_sink(int handle);
/* Built-in sinks. */
int zlog_add_console_sink(void);
int zlog_add_file_sink(const char *path); /* negative ZError when the file cannot be opened */
/* The log file of a run: folder/name.log, written anew. The files of earlier runs move one step
 * back first (name.log to name.1.log, name.1.log to name.2.log ...), and keep_older of them stay.
 * Each line has the time since the process started and the logic frame (zlog_set_frame_source).
 * The full path goes to path_out (may be null). Returns a handle for zlog_remove_sink, or a
 * negative ZError when the file cannot be opened. */
int zlog_open_run_file(const char *folder, const char *name, int keep_older, char *path_out, size_t size);
/* Writes what the log files hold in memory to the disk. Lines of WARN and above are written at
 * once anyway. */
void zlog_flush(void);
/* The logic frame shown in the lines of the run file, null for none. */
void zlog_set_frame_source(uint64_t (*frame)(void));

/* The channels created so far: zlog_channel_name of 0 to the count less one. */
int zlog_channel_count(void);
/* "trace", "debug", "info", "warn", "error", "off"; and back, -1 for a word that is none. */
const char *zlog_level_name(int level);
int zlog_level_from_name(const char *name);
/* Sets levels from a text "CHANNEL=LEVEL[,CHANNEL=LEVEL...]" (the command line's --log); a
 * channel "*" sets every channel that exists. Returns Z_OK, or Z_ERROR_INVALID_ARGUMENT when a
 * part is not of that form (the parts before it are applied). */
int zlog_apply_levels(const char *text);

/* Assertions. A failed assertion logs file, line and text on channel "assert",
 * calls the handler and then aborts unless the handler returns true. */
typedef enum ZdbgAssertKind {
    ZDBG_KIND_INVARIANT = 0,   /* an invariant of the base */
    ZDBG_KIND_LIMIT = 1,       /* a limit of the original game was exceeded */
    ZDBG_KIND_ORIGINAL_BUG = 2 /* a known defect of the original game triggered */
} ZdbgAssertKind;

typedef bool (*ZdbgAssertHandler)(void *user, int kind, const char *file, int line, const char *text);
void zdbg_set_assert_handler(ZdbgAssertHandler handler, void *user);
void zdbg_assert_fail(int kind, const char *file, int line, const char *text);
/* Counts how many times each kind was reported since start. */
uint64_t zdbg_assert_count(int kind);

#define ZDBG_ASSERT(condition)                                                                                         \
    ((condition) ? (void)0 : zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, #condition))
/* Reports that value exceeds an original limit. Does not abort by default. */
#define ZDBG_LIMIT(value, limit)                                                                                       \
    (((value) <= (limit)) ? true : (zdbg_assert_fail(ZDBG_KIND_LIMIT, __FILE__, __LINE__, #value " <= " #limit), false))
#define ZDBG_ORIGINAL_BUG(id) zdbg_assert_fail(ZDBG_KIND_ORIGINAL_BUG, __FILE__, __LINE__, id)

ZOHAR_EXTERN_C_END

#endif
