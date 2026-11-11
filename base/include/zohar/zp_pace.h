/* Pacing: events spaced by an exact period, scheduled against the monotonic clock.
 *
 * The period is a fraction of nanoseconds (num / den), so that rates such as 60000/1001 per
 * second are kept exactly. Each event k is due at anchor + k * period, computed from the
 * anchor and the count, never by adding periods or fixed sleeps one after another: rounding
 * and wake-up delays do not build up, and the schedule does not drift over any length of
 * time. An event that comes a little late keeps the schedule. One that comes a period or more
 * late takes the slot it fell into, and after a stall of many periods the schedule starts
 * again from the late event, so that the events after a stall are not released in a burst.
 *
 * A pacer belongs to one thread. zp_pacer_next is pure arithmetic over the time given, for
 * tests with a simulated clock. */
#ifndef ZOHAR_ZP_PACE_H
#define ZOHAR_ZP_PACE_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZpPacer {
    uint64_t period_num, period_den; /* the period is period_num / period_den nanoseconds */
    uint64_t anchor_ns;              /* when event 0 was due */
    uint64_t count;                  /* the index of the last event released */
    uint64_t stall_periods;          /* lateness, in periods, after which the schedule restarts */
    bool started;
} ZpPacer;

/* Default lateness after which the schedule starts again: half a second at 60 per second. */
#define ZP_PACER_STALL_PERIODS 30
/* Default precise part of a wait: the operating system's sleep is trusted up to here. */

/* Sets up a pacer with the period num / den nanoseconds (den 0 is taken as 1). The fraction is
 * reduced. The first event is released at once. */
void zp_pacer_init(ZpPacer *p, uint64_t period_num, uint64_t period_den);
/* Changes the period. The schedule continues from the last event released, at the new period. */
void zp_pacer_set_period(ZpPacer *p, uint64_t period_num, uint64_t period_den);
/* Forgets the schedule: the next event is released at once and starts a new one. */
void zp_pacer_restart(ZpPacer *p);
/* The time event index of the current schedule is due. */
uint64_t zp_pacer_due_ns(const ZpPacer *p, uint64_t index);
/* Books the next event for a caller that is ready at now_ns and returns when it may happen:
 * its due time when that is still ahead, now_ns when it is late. late_periods, when not null,
 * gets the number of whole periods the event was late by (0 when on time). */
uint64_t zp_pacer_next(ZpPacer *p, uint64_t now_ns, uint64_t *late_periods);
/* Books the next event on the monotonic clock and waits for it with one sleep of the
 * operating system that ends at the due time. */
void zp_pacer_wait(ZpPacer *p);

ZOHAR_EXTERN_C_END

#endif
