#include "zohar/zp_pace.h"

#include "zohar/zp.h"

#include <thread>

namespace {

uint64_t gcd(uint64_t a, uint64_t b) {
    while (b != 0) {
        uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/* index * num / den without overflow while num * den fits in 64 bits. */
uint64_t scale(uint64_t index, uint64_t num, uint64_t den) {
    return (index / den) * num + ((index % den) * num) / den;
}

void set_fraction(ZpPacer *p, uint64_t num, uint64_t den) {
    if (den == 0)
        den = 1;
    if (num == 0)
        num = 1;
    uint64_t g = gcd(num, den);
    p->period_num = num / g;
    p->period_den = den / g;
}

} // namespace

void zp_pacer_init(ZpPacer *p, uint64_t period_num, uint64_t period_den) {
    *p = ZpPacer{};
    set_fraction(p, period_num, period_den);
    p->stall_periods = ZP_PACER_STALL_PERIODS;
}

void zp_pacer_set_period(ZpPacer *p, uint64_t period_num, uint64_t period_den) {
    if (p->started) {
        /* The last event released becomes event 0 of a schedule at the new period. */
        p->anchor_ns = zp_pacer_due_ns(p, p->count);
        p->count = 0;
    }
    set_fraction(p, period_num, period_den);
}

void zp_pacer_restart(ZpPacer *p) {
    p->started = false;
}

uint64_t zp_pacer_due_ns(const ZpPacer *p, uint64_t index) {
    return p->anchor_ns + scale(index, p->period_num, p->period_den);
}

uint64_t zp_pacer_next(ZpPacer *p, uint64_t now_ns, uint64_t *late_periods) {
    if (late_periods)
        *late_periods = 0;
    if (!p->started) {
        p->started = true;
        p->anchor_ns = now_ns;
        p->count = 0;
        return now_ns;
    }
    uint64_t index = p->count + 1;
    uint64_t due = zp_pacer_due_ns(p, index);
    if (now_ns <= due) {
        p->count = index;
        return due;
    }
    /* Late: the number of whole periods between the due time and now. */
    uint64_t late = now_ns - due;
    uint64_t periods = late / p->period_num * p->period_den + (late % p->period_num) * p->period_den / p->period_num;
    if (late_periods)
        *late_periods = periods;
    if (periods >= p->stall_periods) {
        p->anchor_ns = now_ns;
        p->count = 0;
    } else {
        /* The event takes the slot it fell into, so that the next one waits for the slot after. */
        p->count = index + periods;
    }
    return now_ns;
}

void zp_pacer_wait(ZpPacer *p) {
    uint64_t now = zp_time_ns();
    uint64_t due = zp_pacer_next(p, now, nullptr);
    if (due <= now)
        return;
    /* The wait blocks to its end: nothing in the program spins. The schedule
     * is kept against the clock, so a wake-up that comes late shortens the next wait and the
     * presents do not drift. */
    zp_sleep_until_ns(due);
}
