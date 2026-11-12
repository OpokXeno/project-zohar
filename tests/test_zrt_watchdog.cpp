/* The hang watchdog with short times: quiet while the main turn comes, one report when it stops
 * coming (with the thread that holds the baton and, where the system gives one, its stack), the
 * report of the turn coming back, quiet during declared work, without reporting and under a
 * debugger, the end of the process on a request when no turn comes after it, and none when the
 * turns go on. A cooperative thread that never hands over plays the stuck game, and the idle
 * hook of the cooperative runner is called meanwhile. */
#include "zohar/zrt.h"
#include "zohar/zrt_watchdog.h"
#include "ztest.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace {

std::atomic<int> g_hangs{0}, g_resumes{0}, g_ends{0}, g_exit_status{-1};
std::atomic<bool> g_debugger{false}, g_may_report{true};
std::string g_hang_thread, g_hang_state, g_hang_stack;
std::atomic<bool> g_hang_seen{false};

void on_hang(void *, const ZrtWatchdogInfo *info) {
    g_hang_thread = info->thread;
    g_hang_state = info->state;
    g_hang_stack = info->stack;
    g_hang_seen = true;
    g_hangs++;
}
void on_resume(void *, double) {
    g_resumes++;
}
void on_end(void *, const ZrtWatchdogInfo *) {
    g_ends++;
}
void fake_exit(int status) {
    g_exit_status = status;
}
bool fake_debugger() {
    return g_debugger;
}
bool may_report(void *) {
    return g_may_report;
}

void sleep_ms(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

/* Beats the main turn every 10 ms for the given time. */
void beat_for(int ms) {
    for (int t = 0; t < ms; t += 10) {
        zrt_watchdog_beat();
        sleep_ms(10);
    }
}

void start(bool report) {
    g_hangs = g_resumes = g_ends = 0;
    g_hang_seen = false;
    g_exit_status = -1;
    ZrtWatchdogConfig c = {};
    c.hang_ns = 300000000ull;      /* 0.3 s */
    c.end_grace_ns = 300000000ull; /* 0.3 s */
    c.poll_ns = 20000000ull;       /* 20 ms */
    c.report_hangs = report;
    c.on_hang = on_hang;
    c.on_resume = on_resume;
    c.on_end = on_end;
    c.may_report = may_report;
    c.exit_process = fake_exit;
    c.debugger_attached = fake_debugger;
    zrt_watchdog_start(&c);
}

/* The stuck game: a cooperative thread that loops until it is let go. */
std::atomic<bool> g_let_go{false};
std::atomic<int> g_idle_calls{0};
void stuck_entry() {
    volatile unsigned long spins = 0;
    while (!g_let_go.load())
        spins = spins + 1;
    zrt_coop_request_exit(7);
}
void main_turn(void *) {
    zrt_watchdog_beat();
}
void idle(void *) {
    g_idle_calls++;
}

} // namespace

int main() {
    /* ---- Quiet while the turn comes ---- */
    start(true);
    zrt_watchdog_set_state("field cf0210");
    beat_for(1000);
    ZTEST_CHECK_EQ(g_hangs.load(), 0);

    /* ---- One report when it stops, the resume when it comes back ---- */
    sleep_ms(800);
    ZTEST_CHECK_EQ(g_hangs.load(), 1);
    ZTEST_CHECK_STR(g_hang_state.c_str(), "field cf0210");
    ZTEST_CHECK_STR(g_hang_thread.c_str(), "no game thread (starting or ending)");
    beat_for(200);
    ZTEST_CHECK_EQ(g_resumes.load(), 1);
    ZrtWatchdogStats stats = {};
    zrt_watchdog_stats(&stats);
    ZTEST_CHECK(stats.running);
    ZTEST_CHECK_EQ(stats.hangs, 1);
    ZTEST_CHECK(stats.longest_gap_s >= 0.7);

    /* ---- Declared work, a debugger, the switch: quiet ---- */
    zrt_watchdog_busy_begin("a long load");
    sleep_ms(800);
    zrt_watchdog_busy_end();
    beat_for(100);
    g_debugger = true;
    sleep_ms(800);
    g_debugger = false;
    beat_for(100);
    g_may_report = false;
    sleep_ms(800);
    g_may_report = true;
    beat_for(100);
    ZTEST_CHECK_EQ(g_hangs.load(), 1);
    zrt_watchdog_stop();

    /* ---- Before the first turn, and without reporting: quiet ---- */
    start(true);
    sleep_ms(800);
    ZTEST_CHECK_EQ(g_hangs.load(), 0);
    zrt_watchdog_stop();
    start(false);
    beat_for(100);
    sleep_ms(800);
    ZTEST_CHECK_EQ(g_hangs.load(), 0);

    /* ---- A request to end while the turns go on: nothing; once they stop: the end ---- */
    zrt_watchdog_request_end("a test");
    beat_for(800);
    ZTEST_CHECK_EQ(g_exit_status.load(), -1);
    sleep_ms(800);
    ZTEST_CHECK_EQ(g_exit_status.load(), ZRT_WATCHDOG_EXIT_STATUS);
    ZTEST_CHECK_EQ(g_ends.load(), 1);
    zrt_watchdog_stop();

    /* ---- A game thread that never hands over ---- */
    start(true);
    zrt_coop_set_idle(100000000ull, idle, nullptr);
    void (*const entries[])(void) = {stuck_entry};
    const size_t stacks[] = {0};
    ZrtCoop *coop = zrt_coop_create(1, entries, stacks);
    zrt_coop_set_main_turn(coop, main_turn, nullptr);
    zrt_watchdog_beat(); /* the first turn of the session */
    std::atomic<int> reason{-1};
    std::thread runner([&] { reason = zrt_coop_run(coop); });
    for (int i = 0; i < 300 && !(g_hang_seen && g_idle_calls >= 3); i++)
        sleep_ms(10);
    ZTEST_CHECK_EQ(g_hangs.load(), 1);
    ZTEST_CHECK_STR(g_hang_thread.c_str(), "game thread 0");
    ZTEST_CHECK_EQ(zrt_coop_holder(), 0);
#if defined(__linux__) && defined(__GLIBC__)
    /* The stack names the stuck function's module. */
    ZTEST_CHECK(g_hang_stack.find("test_zrt_watchdog") != std::string::npos);
    std::printf("stack of the stuck thread:\n%s", g_hang_stack.c_str());
#endif
    ZTEST_CHECK(g_idle_calls.load() >= 3);
    g_let_go = true;
    runner.join();
    ZTEST_CHECK_EQ(reason.load(), 7);
    ZTEST_CHECK_EQ(zrt_coop_holder(), -1);
    zrt_coop_set_idle(0, nullptr, nullptr);
    zrt_watchdog_stop();

    ZTEST_END();
}
