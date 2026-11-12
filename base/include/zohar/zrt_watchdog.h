/* The hang watchdog: a thread of its own that notices when the program's main turn has not come
 * round for a long time, and makes sure that a program stuck in that state can still be ended.
 *
 * The main turn calls zrt_watchdog_beat once per round of the game's threads: one relaxed store.
 * The watchdog looks a few times a second. When no turn has come for the hang time, it gathers
 * what it can tell from outside (which thread holds the baton, for how long, the last game state
 * text the program gave it, the stack of that thread where the platform gives one) and hands it
 * to on_hang, once per hang. It does not report while the program declares long blocking work
 * (zrt_watchdog_busy_begin), before the first turn, while reporting is off (deterministic runs),
 * or while a debugger is attached to the process.
 *
 * A game stuck in its own code never comes back to the turn that handles the window's events, so
 * a terminate signal (which the platform library turns into a quit event) or the window's close
 * button would never be seen. The watchdog keeps a request to end (a terminate or interrupt
 * signal, or zrt_watchdog_request_end) and, when no turn has come for the grace time after it,
 * logs what it knows and ends the process with ZRT_WATCHDOG_EXIT_STATUS. This works in every
 * kind of run, deterministic ones too.
 *
 * Every function may be called from any thread unless it says otherwise. */
#ifndef ZOHAR_ZRT_WATCHDOG_H
#define ZOHAR_ZRT_WATCHDOG_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

/* The exit status of a process that the watchdog ended. */
#define ZRT_WATCHDOG_EXIT_STATUS 3

/* What the watchdog knows of a turn that does not come. */
typedef struct ZrtWatchdogInfo {
    double seconds;     /* since the last turn */
    int holder;         /* zrt_coop_holder() at that moment */
    char thread[48];    /* "game thread 2", "the main turn" */
    char state[256];    /* the last state text given (zrt_watchdog_set_state), empty for none */
    char busy[64];      /* the long work declared when the turn stopped, empty for none */
    char stack[3072];   /* one line per frame of that thread's stack, empty where the platform gives none */
} ZrtWatchdogInfo;

typedef struct ZrtWatchdogConfig {
    uint64_t hang_ns;      /* a turn this late is a hang: 10 s when 0 */
    uint64_t end_grace_ns; /* a request to end is carried out when no turn came this long after it: 5 s when 0 */
    uint64_t poll_ns;      /* how often the watchdog looks: 250 ms when 0 */
    bool report_hangs;     /* false: only the end on request works (deterministic runs, replays) */
    bool catch_signals;    /* keep the terminate and interrupt signals as requests to end (the program) */
    /* On the watchdog's thread, once per hang, after the watchdog wrote its log lines. */
    void (*on_hang)(void *user, const ZrtWatchdogInfo *info);
    /* On the watchdog's thread, when a turn came again after a hang that lasted seconds. */
    void (*on_resume)(void *user, double seconds);
    /* On the watchdog's thread, just before it ends the process on a request. */
    void (*on_end)(void *user, const ZrtWatchdogInfo *info);
    /* Null, or asked on the watchdog's thread before a hang is reported: false keeps it quiet
     * (the detector's switch). */
    bool (*may_report)(void *user);
    void *user;
    /* For tests: how the process ends (null: at once, without unwinding) and whether a debugger
     * is attached (null: the platform's answer). */
    void (*exit_process)(int status);
    bool (*debugger_attached)(void);
} ZrtWatchdogConfig;

/* Starts the watchdog's thread (one per process; a second start replaces the configuration).
 * Returns Z_OK. */
int zrt_watchdog_start(const ZrtWatchdogConfig *config);
/* Stops the thread and puts the signal handlers back. Main thread. */
void zrt_watchdog_stop(void);

/* The main turn has come. One relaxed store: call it once per main turn. */
void zrt_watchdog_beat(void);
/* The game's state in one short line ("field cf0210"), kept for a hang's report. Main thread,
 * not more often than a few times a second. */
void zrt_watchdog_set_state(const char *text);
/* Long blocking work that holds the main turn on purpose: a synchronous load, a pause while the
 * window has lost the focus. why must be a text that stays valid. Calls nest. */
void zrt_watchdog_busy_begin(const char *why);
void zrt_watchdog_busy_end(void);
/* Turns the hang reports on or off (the Detectors panel). The end on request stays. */
void zrt_watchdog_set_reporting(bool on);
/* A request to end the program, as a terminate signal is: for the window's close button seen
 * while a game thread does not hand over. why must be a text that stays valid. */
void zrt_watchdog_request_end(const char *why);

typedef struct ZrtWatchdogStats {
    bool running;
    uint64_t hangs;          /* hang reports so far */
    double longest_gap_s;    /* the longest time between two turns seen, to the poll period */
    double current_gap_s;    /* since the last turn */
} ZrtWatchdogStats;
void zrt_watchdog_stats(ZrtWatchdogStats *out);

/* Whether a debugger is attached to the process now (not cheap: for rare checks). */
bool zrt_debugger_attached(void);

ZOHAR_EXTERN_C_END

#endif
