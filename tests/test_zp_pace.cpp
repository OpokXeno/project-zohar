/* The pacer's schedule on a simulated clock: exact periods without drift, late events,
 * stalls and period changes. */
#include "zohar/zp.h"
#include "zohar/zp_pace.h"
#include "ztest.h"

#include <cstdint>

int main() {
    /* NTSC fields: 1001/60 ms = 1001000000/60 ns, not a whole number of nanoseconds. */
    const uint64_t num = 1001000000ull, den = 60;
    const uint64_t t0 = 5000000000ull;

    /* ---- Ten minutes of events that are always early: every due time is exact ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, num, den);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, t0, nullptr), t0);
        uint64_t now = t0;
        uint64_t last = t0;
        bool exact = true;
        const uint64_t events = 10 * 60 * 60; /* ten minutes at about 60 per second */
        for (uint64_t k = 1; k <= events; k++) {
            /* The caller is ready some way before the due time, by a varying amount. */
            uint64_t due_exact = t0 + k * num / den;
            now = due_exact - 1000000 - (k * 7919 % 5000000);
            uint64_t late = 99;
            last = zp_pacer_next(&p, now, &late);
            if (last != due_exact || late != 0)
                exact = false;
        }
        ZTEST_CHECK(exact);
        /* 36000 fields of 1001/60 ms are 600.6 seconds exactly: no drift. */
        ZTEST_CHECK_EQ(last - t0, 600600000000ull);
    }

    /* ---- A little late: the event goes at once and the schedule stays ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, num, den);
        zp_pacer_next(&p, t0, nullptr);
        uint64_t due1 = t0 + num / den;
        uint64_t late = 9;
        ZTEST_CHECK_EQ(zp_pacer_next(&p, due1 + 3000000, &late), due1 + 3000000);
        ZTEST_CHECK_EQ(late, 0);
        /* The next is due at the second slot, not a period after the late event. */
        ZTEST_CHECK_EQ(zp_pacer_next(&p, due1 + 4000000, nullptr), t0 + 2 * num / den);
    }

    /* ---- Late by whole periods: the event takes the slot it fell into ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, 1000, 1); /* 1 microsecond, whole numbers to read easily */
        zp_pacer_next(&p, 0, nullptr);
        uint64_t late = 0;
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 3500, &late), 3500); /* due at 1000, late by 2.5 periods */
        ZTEST_CHECK_EQ(late, 2);
        /* Slot 3 (3000 to 4000) is used: the next is due at 4000, with no second event at once. */
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 3600, nullptr), 4000);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 4100, nullptr), 5000);
    }

    /* ---- A long stall: the schedule starts again, the events after it are not a burst ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, num, den);
        zp_pacer_next(&p, t0, nullptr);
        zp_pacer_next(&p, t0 + 1000, nullptr);
        uint64_t stalled = t0 + 60000000000ull; /* a minute without events, a load */
        uint64_t late = 0;
        ZTEST_CHECK_EQ(zp_pacer_next(&p, stalled, &late), stalled);
        ZTEST_CHECK(late >= ZP_PACER_STALL_PERIODS);
        /* Ready again at once and again: each waits for its own period after the stall. */
        uint64_t next = zp_pacer_next(&p, stalled + 10, nullptr);
        ZTEST_CHECK_EQ(next, stalled + num / den);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, stalled + 20, nullptr), stalled + 2 * num / den);
        /* And from there on without drift. */
        uint64_t last = 0;
        for (uint64_t k = 3; k <= 3600; k++)
            last = zp_pacer_next(&p, stalled + 30, nullptr);
        ZTEST_CHECK_EQ(last, stalled + 3600 * num / den);
    }

    /* ---- A change of period continues from the last event ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, 1000, 1);
        zp_pacer_next(&p, 0, nullptr);
        zp_pacer_next(&p, 0, nullptr);              /* due 1000 */
        zp_pacer_set_period(&p, 1000000000ull, 60); /* 1/60 s */
        ZTEST_CHECK_EQ(p.period_num, 50000000ull);  /* reduced: 50000000/3 ns */
        ZTEST_CHECK_EQ(p.period_den, 3ull);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 0, nullptr), 1000 + 16666666);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 0, nullptr), 1000 + 33333333);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 0, nullptr), 1000 + 50000000);
        zp_pacer_restart(&p);
        ZTEST_CHECK_EQ(zp_pacer_next(&p, 777, nullptr), 777);
    }

    /* ---- The wait on the real clock: twenty events of 2 ms take at least 38 ms ---- */
    {
        ZpPacer p;
        zp_pacer_init(&p, 2000000, 1);
        uint64_t start = zp_time_ns();
        for (int i = 0; i < 20; i++)
            zp_pacer_wait(&p);
        uint64_t took = zp_time_ns() - start;
        ZTEST_CHECK(took >= 38000000ull);
        ZTEST_CHECK(took < 2000000000ull);
    }
    ZTEST_END();
}
