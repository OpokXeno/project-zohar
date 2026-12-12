/* The game speed of the frame clock: slower and faster fields in the timer mode, the pause with
 * its single steps, and the modes that keep their pace. */
#include "zohar/zp.h"
#include "zohar/zrt.h"
#include "ztest.h"

#include <cmath>
#include <cstdio>

namespace {

/* The time in milliseconds that frames of fields each take in the timer mode, after a first
 * frame that starts the clock. */
double frames_ms(int frames, int fields) {
    int late = 0;
    zrt_clock_wait_frame(fields, &late);
    const uint64_t start = zp_time_ns();
    for (int i = 0; i < frames; i++)
        zrt_clock_wait_frame(fields, &late);
    return static_cast<double>(zp_time_ns() - start) / 1e6;
}

} // namespace

int main() {
    zp_init("zohar-test");
    /* A field of 4 ms keeps the test short: 10 frames of 2 fields last 80 ms at the normal speed. */
    zrt_clock_set_field_period_ns(4000000);
    zrt_clock_set_mode(ZRT_CLOCK_TIMER);
    ZTEST_CHECK_EQ(zrt_clock_speed(), ZRT_SPEED_NORMAL);
    const double normal = frames_ms(10, 2);
    zrt_clock_set_speed(50);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 50);
    const double half = frames_ms(10, 2);
    zrt_clock_set_speed(400);
    const double quadruple = frames_ms(10, 2);
    zrt_clock_set_speed(ZRT_SPEED_NORMAL);
    std::printf("speed: 10 frames in %.1f ms at the normal speed, %.1f ms at half, %.1f ms at four times\n", normal,
                half, quadruple);
    ZTEST_CHECK(std::fabs(normal - 80.0) < 8.0);
    ZTEST_CHECK(std::fabs(half - 160.0) < 12.0);
    ZTEST_CHECK(std::fabs(quadruple - 20.0) < 6.0);
    /* The field period itself does not change: the speed is the clock's own. */
    ZTEST_CHECK_EQ(zrt_clock_field_period_ns(), 4000000u);
    ZTEST_CHECK_EQ(zrt_clock_frame_fields(), 2);
    /* Out of range speeds are clamped. */
    zrt_clock_set_speed(1);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 10);
    zrt_clock_set_speed(100000);
    ZTEST_CHECK_EQ(zrt_clock_speed(), 1000);
    zrt_clock_set_speed(ZRT_SPEED_NORMAL);

    /* A slower speed is not lateness: the frames report no late field. */
    int late = 0;
    zrt_clock_set_speed(25);
    zrt_clock_wait_frame(2, &late);
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK_EQ(late, 0);
    zrt_clock_set_speed(ZRT_SPEED_NORMAL);

    /* Pause and steps: the hold starts at once and each step lets exactly its frames run. */
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_set_paused(true);
    ZTEST_CHECK(zrt_clock_paused());
    ZTEST_CHECK(zrt_clock_holding());
    const uint64_t at = zrt_clock_frame_count();
    zrt_clock_step(1);
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK_EQ(zrt_clock_frame_count(), at + 1);
    ZTEST_CHECK(zrt_clock_holding());
    /* A field that lengthens a frame is not a logic frame and does not end a step. */
    zrt_clock_step(2);
    zrt_clock_wait_field(&late);
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK(zrt_clock_holding());
    ZTEST_CHECK_EQ(zrt_clock_frame_count(), at + 3);
    /* Steps asked for one after the other add up. */
    zrt_clock_step(1);
    zrt_clock_step(1);
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK(zrt_clock_holding());
    /* Going on ends the hold; a pause after that holds again at once, without an old step. */
    zrt_clock_set_paused(false);
    ZTEST_CHECK(!zrt_clock_paused());
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    zrt_clock_set_paused(true);
    ZTEST_CHECK(zrt_clock_holding());
    zrt_clock_set_paused(false);
    /* A step while the game runs pauses it after that many frames. */
    zrt_clock_step(1);
    ZTEST_CHECK(zrt_clock_paused());
    ZTEST_CHECK(!zrt_clock_holding());
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK(zrt_clock_holding());
    zrt_clock_set_paused(false);

    /* Unscaled logic time accumulates raw field_ns regardless of speed, and ignores non-tick waits. */
    {
        zrt_clock_set_mode(ZRT_CLOCK_TIMER);
        zrt_clock_set_speed(400);
        const uint64_t logic_before = zrt_clock_logic_ns();
        for (int i = 0; i < 5; i++)
            zrt_clock_wait_frame(2, &late);
        ZTEST_CHECK_EQ(zrt_clock_logic_ns() - logic_before, 5u * 2u * 4000000u);
        zrt_clock_wait_field(&late);
        ZTEST_CHECK_EQ(zrt_clock_logic_ns() - logic_before, 5u * 2u * 4000000u);
        zrt_clock_mark_span(2, false);
        ZTEST_CHECK_EQ(zrt_clock_logic_ns() - logic_before, 5u * 2u * 4000000u);
        zrt_clock_mark_span(2, true);
        ZTEST_CHECK_EQ(zrt_clock_logic_ns() - logic_before, 6u * 2u * 4000000u);
        zrt_clock_set_speed(ZRT_SPEED_NORMAL);
    }

    /* The step mode keeps its pace: the time of its frames does not follow the speed. */
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    zrt_clock_set_speed(400);
    const uint64_t step_before = zrt_clock_step_ns();
    zrt_clock_wait_frame(2, &late);
    ZTEST_CHECK_EQ(zrt_clock_step_ns() - step_before, 8000000u);
    zrt_clock_set_speed(ZRT_SPEED_NORMAL);
    zp_shutdown();
    ZTEST_END();
}
