/* What an automated run of the game met, written at exit as one JSON object (--report).
 *
 * The report counts, from the start of the session: the warnings and errors of the log by
 * channel and text (fault reports, assertions, renderer notices), the stand-ins of
 * x1_pending.c that were called with their call counts and the script natives they were
 * reached from, the script natives that have no function, and once per frame the game mode,
 * the scene and the script threads that can run. At exit it adds what the last frame drew.
 * The counters of the stand-ins and of the natives run in every session. The rest starts
 * with x1_run_report_start. */
#ifndef X1_RUN_REPORT_H
#define X1_RUN_REPORT_H

/* One stand-in of x1_pending.c. The record is a static of the stand-in. */
typedef struct X1PendingCall {
    const char *name;
    unsigned long count;
    struct X1PendingCall *next;
    /* The script natives the stand-in was called from, by name, and how often. */
    char natives[4][96];
    unsigned long native_counts[4];
    const void *last_native; /* the method of the last call, so that a name is built once per change */
    int last_slot;
} X1PendingCall;

/* Counts a call of the stand-in that owns the record. */
void x1_pending_called(X1PendingCall *call);

/* The first line of every function stand-in of x1_pending.c. */
#define X1_PENDING_CALLED()                                                                                            \
    do {                                                                                                               \
        static X1PendingCall pending_call_ = {__func__};                                                               \
        x1_pending_called(&pending_call_);                                                                             \
    } while (0)

/* Starts the counters that need a log sink and a native hook. path is where
 * x1_run_report_write writes. Null does nothing. */
void x1_run_report_start(const char *path);
/* Once per round of the game's threads. */
void x1_run_report_frame(void);
/* Writes the report. exit_reason is what the game's run returns. Nothing without a start. */
void x1_run_report_write(int exit_reason);

#endif
