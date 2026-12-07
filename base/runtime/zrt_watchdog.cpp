/* The hang watchdog (zrt_watchdog.h). */
#include "zohar/zrt_watchdog.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#include <csignal>
#include <unistd.h>
#define ZRT_WATCHDOG_SIGNALS 1
#endif
#if defined(__linux__) && defined(__GLIBC__)
#include <dirent.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <execinfo.h>
#include <sys/syscall.h>
#define ZRT_WATCHDOG_STACKS 1
#endif
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

const uint64_t kDefaultHangNs = 10000000000ull;
const uint64_t kDefaultGraceNs = 5000000000ull;
const uint64_t kDefaultPollNs = 250000000ull;
#if defined(ZRT_WATCHDOG_SIGNALS)
const int kInterruptSignal = SIGINT;
#else
const int kInterruptSignal = 2;
#endif

uint64_t now_ns() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

struct Watchdog {
    std::mutex mutex; /* the configuration, the thread's life and the state text */
    std::condition_variable wake;
    std::thread thread;
    bool running = false;
    bool stop = false;
    ZrtWatchdogConfig config = {};
    std::string state;
    /* Written by the main turn and other threads, read by the watchdog. */
    std::atomic<uint64_t> beats{0};
    std::atomic<int> busy{0};
    std::atomic<const char *> busy_why{nullptr};
    std::atomic<bool> reporting{true};
    std::atomic<const char *> end_why{nullptr};
    std::atomic<int> end_signal{0}; /* set by the signal handler */
    /* Kept by the watchdog's thread, read by zrt_watchdog_stats. */
    std::atomic<uint64_t> hangs{0};
    std::atomic<uint64_t> longest_gap_ns{0};
    std::atomic<uint64_t> last_turn_ns{0};
    long main_tid = 0; /* the thread that started the watchdog: the one that takes the main turn */
    /* A process that ends without zrt_watchdog_stop leaves the thread to the end of the process. */
    ~Watchdog() {
        if (thread.joinable())
            thread.detach();
    }
};

Watchdog &dog() {
    static Watchdog w;
    return w;
}

int log_channel() {
    static const int channel = zlog_channel("watchdog");
    return channel;
}

/* ---- Signals ---- */

#if defined(ZRT_WATCHDOG_SIGNALS)
struct sigaction g_previous_term, g_previous_int;
bool g_signals_installed = false;

/* Keeps the request and lets the handler that was there before (the platform library's, which
 * queues a quit event) do its part, so the ordinary way out stays the first one tried. */
void on_end_signal(int sig, siginfo_t *info, void *context) {
    dog().end_signal.store(sig, std::memory_order_relaxed);
    struct sigaction &previous = sig == SIGTERM ? g_previous_term : g_previous_int;
    if (previous.sa_flags & SA_SIGINFO) {
        if (previous.sa_sigaction)
            previous.sa_sigaction(sig, info, context);
    } else if (previous.sa_handler == SIG_DFL) {
        /* Nobody kept the signal before: it ends the process at once, as it did. */
        signal(sig, SIG_DFL);
        raise(sig);
    } else if (previous.sa_handler != SIG_IGN) {
        previous.sa_handler(sig);
    }
}

void install_signals() {
    if (g_signals_installed)
        return;
    struct sigaction action = {};
    action.sa_sigaction = on_end_signal;
    action.sa_flags = SA_SIGINFO | SA_RESTART;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, &g_previous_term);
    sigaction(SIGINT, &action, &g_previous_int);
    g_signals_installed = true;
}

void remove_signals() {
    if (!g_signals_installed)
        return;
    sigaction(SIGTERM, &g_previous_term, nullptr);
    sigaction(SIGINT, &g_previous_int, nullptr);
    g_signals_installed = false;
}
#else
void install_signals() {}
void remove_signals() {}
#endif

/* ---- The stack of another thread ----
 * The stuck thread is sent a signal whose handler writes its own return addresses: the C
 * library's backtrace, prepared once beforehand so that the handler loads nothing. The lines
 * name the module and the offset in it (addr2line -f -C -e MODULE OFFSET gives the source line)
 * and the nearest exported symbol where there is one. */

#if defined(ZRT_WATCHDOG_STACKS)
const int kStackFrames = 48;
void *g_stack[kStackFrames];
std::atomic<int> g_stack_count{-1};
bool g_stack_handler_installed = false;

int stack_signal() {
    return SIGRTMIN + 4;
}

void on_stack_signal(int) {
    int n = backtrace(g_stack, kStackFrames);
    g_stack_count.store(n, std::memory_order_release);
}

void prepare_stacks() {
    void *frames[4];
    backtrace(frames, 4); /* loads the unwinder now, never inside the handler */
    if (g_stack_handler_installed)
        return;
    struct sigaction action = {};
    action.sa_handler = on_stack_signal;
    action.sa_flags = SA_RESTART;
    sigemptyset(&action.sa_mask);
    g_stack_handler_installed = sigaction(stack_signal(), &action, nullptr) == 0;
}

/* The system thread id of a game thread, found by its name "game-N", or 0. */
long game_thread_tid(int index) {
    char wanted[32];
    std::snprintf(wanted, sizeof(wanted), "game-%d", index);
    DIR *dir = opendir("/proc/self/task");
    if (!dir)
        return 0;
    long found = 0;
    while (struct dirent *e = readdir(dir)) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9')
            continue;
        char path[96];
        std::snprintf(path, sizeof(path), "/proc/self/task/%s/comm", e->d_name);
        FILE *f = std::fopen(path, "r");
        if (!f)
            continue;
        char name[32] = "";
        if (std::fgets(name, sizeof(name), f)) {
            name[std::strcspn(name, "\n")] = 0;
            if (!std::strcmp(name, wanted))
                found = std::strtol(e->d_name, nullptr, 10);
        }
        std::fclose(f);
        if (found)
            break;
    }
    closedir(dir);
    return found;
}

void capture_stack(long tid, char *out, size_t size) {
    out[0] = 0;
    if (!g_stack_handler_installed || tid <= 0)
        return;
    g_stack_count.store(-1, std::memory_order_relaxed);
    if (syscall(SYS_tgkill, static_cast<long>(getpid()), tid, stack_signal()) != 0)
        return;
    int n = -1;
    for (int i = 0; i < 100 && (n = g_stack_count.load(std::memory_order_acquire)) < 0; i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (n <= 0)
        return;
    size_t used = 0;
    /* The first frames are the handler and the signal's return path. */
    for (int i = 0; i < n && used + 1 < size; i++) {
        Dl_info where = {};
        char line[256];
        uintptr_t address = reinterpret_cast<uintptr_t>(g_stack[i]);
        if (dladdr(g_stack[i], &where) && where.dli_fname) {
            const char *module = std::strrchr(where.dli_fname, '/');
            module = module ? module + 1 : where.dli_fname;
            /* addr2line takes the address the module was linked for: the offset from the load
             * address for a position-independent module, the address itself for one that is
             * loaded where it was linked. */
            uintptr_t base = reinterpret_cast<uintptr_t>(where.dli_fbase);
            if (base && reinterpret_cast<const ElfW(Ehdr) *>(where.dli_fbase)->e_type == ET_EXEC)
                base = 0;
            if (where.dli_sname)
                std::snprintf(line, sizeof(line), "#%d %s+0x%llx (%s+0x%llx)\n", i, module,
                              static_cast<unsigned long long>(address - base), where.dli_sname,
                              static_cast<unsigned long long>(address - reinterpret_cast<uintptr_t>(where.dli_saddr)));
            else
                std::snprintf(line, sizeof(line), "#%d %s+0x%llx\n", i, module,
                              static_cast<unsigned long long>(address - base));
        } else {
            std::snprintf(line, sizeof(line), "#%d 0x%llx\n", i, static_cast<unsigned long long>(address));
        }
        size_t len = std::strlen(line);
        if (used + len >= size)
            break;
        std::memcpy(out + used, line, len + 1);
        used += len;
    }
}
#endif

/* ---- What the watchdog knows ---- */

void gather(Watchdog &w, double seconds, ZrtWatchdogInfo *info) {
    std::memset(info, 0, sizeof(*info));
    info->seconds = seconds;
    info->holder = zrt_coop_holder();
    if (info->holder >= 0)
        std::snprintf(info->thread, sizeof(info->thread), "game thread %d", info->holder);
    else if (info->holder == ZRT_COOP_MAIN_TURN)
        std::snprintf(info->thread, sizeof(info->thread), "the main turn");
    else
        std::snprintf(info->thread, sizeof(info->thread), "no game thread (starting or ending)");
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        std::snprintf(info->state, sizeof(info->state), "%s", w.state.c_str());
    }
    const char *busy = w.busy_why.load(std::memory_order_relaxed);
    if (w.busy.load(std::memory_order_relaxed) > 0 && busy)
        std::snprintf(info->busy, sizeof(info->busy), "%s", busy);
#if defined(ZRT_WATCHDOG_STACKS)
    long tid = info->holder >= 0 ? game_thread_tid(info->holder) : info->holder == ZRT_COOP_MAIN_TURN ? w.main_tid : 0;
    capture_stack(tid, info->stack, sizeof(info->stack));
#endif
}

void log_info(const ZrtWatchdogInfo &info) {
    zlog_write(log_channel(), ZLOG_INFO, "  the thread that holds the game: %s", info.thread);
    zlog_write(log_channel(), ZLOG_INFO, "  the game's last state: %s", info.state[0] ? info.state : "(none given)");
    if (!info.stack[0]) {
        zlog_write(log_channel(), ZLOG_INFO, "  its stack: not available on this system");
        return;
    }
    zlog_write(log_channel(), ZLOG_INFO, "  its stack (module+address, for addr2line -f -C -e MODULE ADDRESS):");
    const char *line = info.stack;
    while (*line) {
        const char *end = std::strchr(line, '\n');
        int len = end ? static_cast<int>(end - line) : static_cast<int>(std::strlen(line));
        zlog_write(log_channel(), ZLOG_INFO, "    %.*s", len, line);
        line += len + (end ? 1 : 0);
    }
}

void watch(Watchdog &w) {
    zp_thread_set_name("watchdog");
    ZrtWatchdogConfig config;
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        config = w.config;
    }
    const uint64_t hang_ns = config.hang_ns ? config.hang_ns : kDefaultHangNs;
    const uint64_t grace_ns = config.end_grace_ns ? config.end_grace_ns : kDefaultGraceNs;
    const uint64_t poll_ns = config.poll_ns ? config.poll_ns : kDefaultPollNs;
    uint64_t seen = w.beats.load(std::memory_order_relaxed);
    bool armed = seen != 0; /* the first turn arms it: the start of a session may take long */
    uint64_t last_change = now_ns();
    uint64_t hang_since = 0; /* the time of the last turn before a reported hang, 0 for none */
    uint64_t end_seen = 0;   /* when the watchdog first saw the request to end */
    std::unique_lock<std::mutex> lock(w.mutex);
    while (!w.stop) {
        w.wake.wait_for(lock, std::chrono::nanoseconds(poll_ns));
        if (w.stop)
            break;
        lock.unlock();
        const uint64_t now = now_ns();
        const uint64_t beats = w.beats.load(std::memory_order_relaxed);
        if (beats != seen) {
            if (armed && now - last_change > w.longest_gap_ns.load(std::memory_order_relaxed))
                w.longest_gap_ns.store(now - last_change, std::memory_order_relaxed);
            seen = beats;
            armed = true;
            last_change = now;
            if (hang_since) {
                double seconds = static_cast<double>(now - hang_since) / 1e9;
                zlog_write(log_channel(), ZLOG_INFO, "the main turn came again after %.1f s", seconds);
                if (config.on_resume)
                    config.on_resume(config.user, seconds);
                hang_since = 0;
            }
        }
        if (w.busy.load(std::memory_order_relaxed) > 0)
            last_change = now; /* declared work: the time it takes is no hang */
        w.last_turn_ns.store(last_change, std::memory_order_relaxed);
        const uint64_t gap = now - last_change;
        if (armed && !hang_since && gap >= hang_ns && config.report_hangs &&
            w.reporting.load(std::memory_order_relaxed) && (!config.may_report || config.may_report(config.user))) {
            bool debugger = config.debugger_attached ? config.debugger_attached() : zrt_debugger_attached();
            if (!debugger) {
                hang_since = last_change;
                w.hangs.fetch_add(1, std::memory_order_relaxed);
                ZrtWatchdogInfo info;
                gather(w, static_cast<double>(gap) / 1e9, &info);
                zlog_write(log_channel(), ZLOG_INFO, "the main turn has not come for %.1f s: the game may be stuck",
                           info.seconds);
                log_info(info);
                if (config.on_hang)
                    config.on_hang(config.user, &info);
                zlog_flush();
            }
        }
        /* A request to end, by a signal or by the window, while no turn comes to carry it out. */
        const int sig = w.end_signal.load(std::memory_order_relaxed);
        const char *why = w.end_why.load(std::memory_order_relaxed);
        if ((sig || why) && !end_seen) {
            end_seen = now;
            zlog_write(log_channel(), ZLOG_INFO, "asked to end (%s)",
                       why ? why : sig == kInterruptSignal ? "an interrupt signal" : "a terminate signal");
        }
        if (end_seen && now - (end_seen > last_change ? end_seen : last_change) >= grace_ns) {
            ZrtWatchdogInfo info;
            gather(w, static_cast<double>(gap) / 1e9, &info);
            zlog_write(log_channel(), ZLOG_INFO,
                       "the program was asked to end and the main turn has not come for %.1f s: ending the "
                       "process here (exit status %d)",
                       info.seconds, ZRT_WATCHDOG_EXIT_STATUS);
            log_info(info);
            if (config.on_end)
                config.on_end(config.user, &info);
            zlog_flush();
            std::fflush(stdout);
            std::fflush(stderr);
            if (config.exit_process) {
                config.exit_process(ZRT_WATCHDOG_EXIT_STATUS);
                end_seen = 0;
                w.end_signal.store(0, std::memory_order_relaxed);
                w.end_why.store(nullptr, std::memory_order_relaxed);
            } else {
                std::_Exit(ZRT_WATCHDOG_EXIT_STATUS);
            }
        }
        lock.lock();
    }
}

} // namespace

int zrt_watchdog_start(const ZrtWatchdogConfig *config) {
    zrt_watchdog_stop();
    Watchdog &w = dog();
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        w.config = config ? *config : ZrtWatchdogConfig{};
        w.stop = false;
        w.running = true;
    }
    w.beats.store(0, std::memory_order_relaxed);
    w.busy.store(0, std::memory_order_relaxed);
    w.end_signal.store(0, std::memory_order_relaxed);
    w.end_why.store(nullptr, std::memory_order_relaxed);
    w.hangs.store(0, std::memory_order_relaxed);
    w.longest_gap_ns.store(0, std::memory_order_relaxed);
    w.last_turn_ns.store(now_ns(), std::memory_order_relaxed);
#if defined(ZRT_WATCHDOG_STACKS)
    w.main_tid = static_cast<long>(syscall(SYS_gettid));
    prepare_stacks();
#endif
    if (w.config.catch_signals)
        install_signals();
    w.thread = std::thread(watch, std::ref(w));
    return Z_OK;
}

void zrt_watchdog_stop(void) {
    Watchdog &w = dog();
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        if (!w.running)
            return;
        w.stop = true;
    }
    w.wake.notify_all();
    if (w.thread.joinable())
        w.thread.join();
    remove_signals();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.running = false;
}

void zrt_watchdog_beat(void) {
    Watchdog &w = dog();
    w.beats.store(w.beats.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
}

void zrt_watchdog_set_state(const char *text) {
    Watchdog &w = dog();
    std::lock_guard<std::mutex> lock(w.mutex);
    w.state = text ? text : "";
}

void zrt_watchdog_busy_begin(const char *why) {
    Watchdog &w = dog();
    w.busy_why.store(why, std::memory_order_relaxed);
    w.busy.fetch_add(1, std::memory_order_relaxed);
}

void zrt_watchdog_busy_end(void) {
    Watchdog &w = dog();
    int cur = w.busy.load(std::memory_order_relaxed);
    for (;;) {
        if (cur <= 0) {
            zrt_watchdog_beat();
            return;
        }
        if (w.busy.compare_exchange_weak(cur, cur - 1, std::memory_order_relaxed, std::memory_order_relaxed)) {
            if (cur == 1) {
                /* The work ended: the time until the next turn counts from now. */
                zrt_watchdog_beat();
            }
            return;
        }
    }
}

void zrt_watchdog_set_reporting(bool on) {
    dog().reporting.store(on, std::memory_order_relaxed);
}

void zrt_watchdog_request_end(const char *why) {
    dog().end_why.store(why ? why : "a request", std::memory_order_relaxed);
}

void zrt_watchdog_stats(ZrtWatchdogStats *out) {
    if (!out)
        return;
    Watchdog &w = dog();
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        out->running = w.running;
    }
    out->hangs = w.hangs.load(std::memory_order_relaxed);
    out->longest_gap_s = static_cast<double>(w.longest_gap_ns.load(std::memory_order_relaxed)) / 1e9;
    const uint64_t last = w.last_turn_ns.load(std::memory_order_relaxed);
    const uint64_t now = now_ns();
    out->current_gap_s = out->running && now > last ? static_cast<double>(now - last) / 1e9 : 0.0;
}

bool zrt_debugger_attached(void) {
#if defined(__linux__)
    FILE *status = std::fopen("/proc/self/status", "r");
    if (!status)
        return false;
    char line[256];
    long tracer = 0;
    while (std::fgets(line, sizeof(line), status)) {
        if (std::sscanf(line, "TracerPid: %ld", &tracer) == 1)
            break;
    }
    std::fclose(status);
    return tracer != 0;
#elif defined(_WIN32)
    return IsDebuggerPresent() != 0;
#else
    return false;
#endif
}
