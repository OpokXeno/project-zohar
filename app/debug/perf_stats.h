/* The program's statistics of a session: the periodic statistics line (--stats-every) and the
 * Performance panel of the debug overlay. All calls are for the main thread. */
#ifndef ZOHAR_APP_PERF_STATS_H
#define ZOHAR_APP_PERF_STATS_H

#include "zohar/zgame.h"

struct PerfStats;

PerfStats *perf_stats_create(ZrContext *render, const ZGameModule *game, int log, uint64_t session_start_ns);
/* The overlay whose panels, while shown, keep the figures of the Performance panel coming. */
void perf_stats_set_overlay(PerfStats *s, ZdbgOverlay *overlay);
/* The period of the statistics line in seconds, 0 for no line. */
void perf_stats_set_period(PerfStats *s, int seconds);
/* Adds this main turn to the statistics, and writes the line or the panel's rows at the end of a period. */
void perf_stats_turn(PerfStats *s);
/* The lines written once at the end of the session (the vertex stage comparison's totals). */
void perf_stats_end(PerfStats *s);
/* The Performance panel's draw function, with the PerfStats as its user pointer. */
void perf_stats_draw_panel(void *user);
/* The resident memory of the process in KiB, 0 where the system does not say. */
uint64_t perf_resident_kib(void);

#endif
