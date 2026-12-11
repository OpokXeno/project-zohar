/* Problems: one place where the program, the game and the detectors report what went wrong, for a
 * person testing by hand and for automated runs alike.
 *
 * A problem has a stable id ("gpu.error", "x1.script.fault", "original.defect"), a severity, a
 * sentence for a person (a zstr key, translated) and an optional piece of advice. Each report of
 * it is one occurrence: the hub counts them, keeps up to 32 distinct details of each id (the
 * English text given with the report: the first one and those that came last), and notes the
 * logic frame, the time and where in the game it happened (the game module's where_text, read at
 * the next main turn).
 *
 * A person sees problems in three ways: the Problems panel of the debug overlay (F1), a small mark
 * in a corner of the window while the tester tools are on (debug.tester_tools), and a short notice
 * at the top of the window that always appears for the problems flagged ZDBG_PROBLEM_NOTICE: a save
 * that failed and a script that stopped (zdbg_report_save_failed, zdbg_report_script_stopped).
 * Reporting never changes the game.
 *
 * Every function may be called from any thread unless it says otherwise. */
#ifndef ZOHAR_ZDBG_PROBLEMS_H
#define ZOHAR_ZDBG_PROBLEMS_H

#include "zohar/zbase.h"

#include <stdarg.h>

ZOHAR_EXTERN_C_BEGIN

typedef enum ZdbgSeverity {
    ZDBG_NOTE = 0,    /* worth knowing, nothing is wrong for the player: a known defect of the original */
    ZDBG_WARNING = 1, /* something may be wrong: a part that is missing, a limit of the original passed */
    ZDBG_ERROR = 2    /* something is wrong: a graphics error, a script that stopped, a save that failed */
} ZdbgSeverity;

enum {
    /* The short notice at the top of the window appears for it, whatever the settings: for a
     * failure that ends the player's progress. */
    ZDBG_PROBLEM_NOTICE = 1u << 0,
    /* For developers: listed in the Problems panel only when its "program notes" box is ticked,
     * and never counted by the on-screen mark. The bridges from the log are of this kind. */
    ZDBG_PROBLEM_DEVELOPER = 1u << 1
};

typedef struct ZdbgProblem {
    const char *id;         /* stable, words with dots */
    ZdbgSeverity severity;
    const char *title_key;  /* zstr key of one sentence: "A script stopped because of an error" */
    const char *advice_key; /* zstr key or null: what the person can do */
    unsigned flags;         /* ZDBG_PROBLEM_* */
} ZdbgProblem;

/* Reports one occurrence. detail_format (may be null) gives the English details for developers:
 * the class and method, the values, the file. The descriptor is copied at the first report of
 * its id; later reports of the id count against that first one. */
void zdbg_problem(const ZdbgProblem *problem, const char *detail_format, ...) ZOHAR_PRINTF(2, 3);
void zdbg_problem_v(const ZdbgProblem *problem, const char *detail_format, va_list args);

/* The two failures that always show the notice. Game code calls them where it sees the failure:
 * the details say which save or which script, in English. */
void zdbg_report_save_failed(const char *detail_format, ...) ZOHAR_PRINTF(1, 2);
void zdbg_report_script_stopped(const char *detail_format, ...) ZOHAR_PRINTF(1, 2);

/* Occurrences reported so far, by severity (counts[ZDBG_NOTE] and so on, may be null). Returns
 * the number of distinct ids. Developer problems are counted too. */
int zdbg_problem_counts(int counts_by_severity[3]);

/* One problem id as the hub keeps it, for the run report and the panels. */
typedef struct ZdbgProblemInfo {
    char id[64];
    ZdbgSeverity severity;
    unsigned flags;
    const char *title_key;  /* valid for the life of the process */
    const char *advice_key; /* null for none */
    int count;              /* occurrences */
    int detail_count;       /* distinct details kept, at most ZDBG_PROBLEM_DETAILS_KEPT */
    uint64_t first_frame, last_frame; /* logic frames of the first and the last occurrence */
    uint64_t first_ns, last_ns;       /* wall time since the hub started */
    char first_clock[16], last_clock[16]; /* local time "14:05:31" */
    char where[160];        /* where the last occurrence happened, empty when the game cannot say */
    uint64_t order;         /* larger for a problem whose last occurrence is newer */
} ZdbgProblemInfo;

enum { ZDBG_PROBLEM_DETAILS_KEPT = 32 };

/* The number of ids, and id number index (in the order they first came). */
int zdbg_problem_id_count(void);
bool zdbg_problem_info(int index, ZdbgProblemInfo *out);
/* Detail number detail of id number index, with how many times it came while kept. False past
 * the end. Number 0 is the first occurrence's detail and always stays; the others follow newest
 * first. With ZDBG_PROBLEM_DETAILS_KEPT kept, a new detail takes the place of the one seen longest
 * ago, and a detail that gave way and comes back is counted anew. */
bool zdbg_problem_detail(int index, int detail, char *out, size_t size, int *count);

/* One kept detail of an id, as zdbg_problem_snapshot gives it. */
typedef struct ZdbgProblemDetail {
    char text[512]; /* cut to fit */
    int count;      /* how many times it came while kept */
} ZdbgProblemDetail;

/* Id number index and its first max details (in the order of zdbg_problem_detail), taken at one
 * moment. Details read one call at a time can move between the calls when the id comes again, since
 * its detail then moves up to number 1: such a reader may get one detail twice and miss another.
 * The run report takes its problems here. Returns the number of details written to details, at most
 * max, or -1 past the end. info may be null, and details too when max is 0. */
int zdbg_problem_snapshot(int index, ZdbgProblemInfo *info, ZdbgProblemDetail *details, int max);

/* Writes every problem as plain English text, newest first: what the Problems panel's "Copy" and
 * a problem report hold. Returns the length of the whole text; out holds as much as fits. */
size_t zdbg_problems_text(char *out, size_t size);

/* ---- For the program ---- */

/* Where the play is, in one sentence ("field place cf2130, the player in control"), asked on the
 * main thread at the turn after a report. Null for none. */
void zdbg_problems_set_where(void (*where)(void *user, char *out, size_t size), void *user);
/* Once per main turn, while the game's threads are parked: fills the "where" of what was reported
 * since the last turn. Main thread. */
void zdbg_problems_turn(void);
/* Whether the person has seen the problems: the Problems panel marks them seen when it is drawn. */
void zdbg_problems_mark_seen(void);
/* Turns the bridges on: WARN and ERROR lines of the log become developer problems "log.CHANNEL",
 * and the assertion reports (zlog.h) become problems "limit", "original.defect" and "invariant". On
 * by default for assertions; the log bridge is off until this is called with true. */
void zdbg_problems_bridge_log(bool on);
/* Starts keeping the last 5000 lines of the log for the Log panel of the debug overlay, as early
 * as the program wants them. The overlay starts it too. */
void zdbg_log_ring_start(void);
/* Forgets every problem and when the hub started: for tests. */
void zdbg_problems_clear(void);
/* For tests: the clock, in nanoseconds, from which the hub takes the time of each occurrence
 * instead of zp_time_ns; null for zp_time_ns again. It should start from zp_time_ns() and only go
 * forward, and the hub should be cleared before zp_time_ns, which is then behind it, comes back. */
void zdbg_problems_set_clock(uint64_t (*now_ns)(void));

/* Called by zdbg_assert_fail (zlog.cpp) for each assertion report. */
void zdbg_problem_from_assert(int kind, const char *file, int line, const char *text);

ZOHAR_EXTERN_C_END

#endif
