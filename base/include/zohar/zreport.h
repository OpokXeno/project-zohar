/* The run report: what an automated run met, written at exit as one JSON object (--report).
 *
 * The program starts the report before the game runs and writes it when the game's run returns.
 * The report holds what every game has:
 *   exit_reason, frames (rounds of the game's threads, zreport_frame), logic_frames, gpu_errors,
 *   asserts (the three assertion counts of zlog.h), draw and vertex_stage (what the renderer drew
 *   in the last frame), the missing parts and stand-ins of zdbg_stand_in.h, messages and
 *   messages_dropped (the warnings and errors of the log, deduplicated by text), problems (the
 *   problems hub, zdbg_problems.h) and debug_actions (what the debug actions did, zdbg_content.h).
 * A game adds its own members to the same object through section writers (zreport_add_section),
 * and may name a phase of its play that the messages and the stand-ins count apart
 * (zreport_set_phase).
 *
 * Nothing is collected while no report runs, except what the stand-in service always counts.
 * The functions of the running report are for the main thread unless they say otherwise. */
#ifndef ZOHAR_ZREPORT_H
#define ZOHAR_ZREPORT_H

#include "zohar/zbase.h"
#include "zohar/zr.h"

#include <stdio.h>

ZOHAR_EXTERN_C_BEGIN

/* ---- The JSON writer ----
 *
 * Members are written in the order of the calls. A key is given for a member of an object and is
 * null for an element of an array. A container opened with lines true puts each of its members on
 * a line of its own, otherwise they follow each other on one line. Strings are written byte by
 * byte: quote and backslash are escaped, and control bytes and bytes from 0x80 up become \u00XX,
 * so that the game's own text encodings reach the file unchanged in meaning. */
typedef struct ZreportWriter ZreportWriter;

/* A writer that writes one object into file (opened by the caller), its top level with one member
 * per line. zreport_writer_finish closes the object, frees the writer and returns Z_OK, or
 * Z_ERROR_IO when a write failed. The file stays open. */
ZreportWriter *zreport_writer_create(FILE *file);
int zreport_writer_finish(ZreportWriter *writer);

void zreport_begin_object(ZreportWriter *writer, const char *key, int lines);
void zreport_end_object(ZreportWriter *writer);
void zreport_begin_array(ZreportWriter *writer, const char *key, int lines);
void zreport_end_array(ZreportWriter *writer);
void zreport_int(ZreportWriter *writer, const char *key, long long value);
void zreport_uint(ZreportWriter *writer, const char *key, unsigned long long value);
void zreport_string(ZreportWriter *writer, const char *key, const char *text); /* null writes "" */
void zreport_null(ZreportWriter *writer, const char *key);
/* A string made with a format. */
void zreport_stringf(ZreportWriter *writer, const char *key, const char *format, ...) ZOHAR_PRINTF(3, 4);

/* ---- The running report ---- */

/* Starts collecting for a report written to path, with the renderer of the session (null for a
 * session without one). Installs the log sink that collects the messages. A second start while a
 * report runs does nothing. Returns true when a report runs after the call. */
bool zreport_start(const char *path, ZrContext *render);
bool zreport_running(void);
const char *zreport_path(void);

/* Once per round of the game's threads (the program's service turn calls it). */
void zreport_frame(void);
unsigned long zreport_frames(void);

/* Writes the members of a game's section into the report's object. Called on the thread that
 * writes the report, in the order the sections were added, after the program's first members
 * and before the lists. */
typedef void (*ZreportSectionWriter)(ZreportWriter *writer, void *user);
/* Adds a section; a second section with the same name replaces the first. Up to 16. */
void zreport_add_section(const char *name, ZreportSectionWriter writer, void *user);

/* A phase of the play that the report counts apart, for example a battle: while active returns
 * true, each message also counts in "<name>_count" and each stand-in call in "<name>_calls".
 * Without a phase those members are not written. Any thread may call active. */
void zreport_set_phase(const char *name, bool (*active)(void *user), void *user);
bool zreport_phase_active(void);

/* Log lines below the warning level whose text holds this piece are kept with the messages too
 * (for example "not ported"). Up to 4. */
void zreport_keep_info_containing(const char *piece);

/* Writes the report: the program's members, the game's sections, then the lists. exit_reason is
 * what the game's run returned. The file is written beside its name and renamed into place, so
 * that a reader never sees half a report. Does nothing without a start. Returns Z_OK or an error. */
int zreport_write(int exit_reason);

/* Stops collecting and forgets every count, section and message: for tests. */
void zreport_reset(void);

ZOHAR_EXTERN_C_END

#endif
