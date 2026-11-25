/* The float trap: see zrt.h.
 *
 * The processor is told to stop at an invalid float operation and at a division by zero. The
 * signal handler records the place, masks the two exceptions for one instruction (the trap flag
 * brings the thread back after it) and lets the operation give its ordinary result, so a run with
 * the trap computes what a run without it computes. */
#include "zohar/zrt.h"

#include "zohar/zlog.h"

#include <atomic>

#if defined(__linux__) && defined(__x86_64__)
#define ZRT_FLOAT_TRAP 1
#include <csignal>
#include <cstring>
#include <execinfo.h>
#include <immintrin.h>
#include <link.h>
#include <ucontext.h>
#endif

#if ZRT_FLOAT_TRAP
namespace {

const unsigned kTrapped = 0x0080u | 0x0200u; /* the masks of invalid operation and division by zero */
const unsigned kAllMasks = 0x1f80u;
const unsigned kStickyFlags = 0x003fu;
const long kTrapFlag = 0x100;
const int kSites = 1024;
const int kCallersKept = 8;

struct Site {
    std::atomic<uintptr_t> address{0}; /* 0 for a free slot */
    std::atomic<int> kind{0};
    std::atomic<uint64_t> count{0};
    std::atomic<int> ready{0}; /* the members below are written */
    int operation = 0;
    bool packed = false;
    int caller_count = 0;
    uintptr_t callers[kCallersKept] = {};
};
Site g_sites[kSites];
std::atomic<int> g_site_count{0};
std::atomic<bool> g_running{false};
/* Set for the threads that asked for the trap. A thread they start inherits their control
 * register, and is let go at its first exception. */
thread_local bool t_trapped = false;
uintptr_t g_program_base = 0;

struct Operation {
    unsigned char opcode;
    const char *name;
};
/* The opcodes behind 0F of the instructions the compiler makes for float operations. */
const Operation kOperations[] = {{0x00, "other"},   {0x2c, "convert"}, {0x2d, "convert"},  {0x2e, "compare"},
                                 {0x2f, "compare"}, {0x51, "root"},    {0x58, "add"},      {0x59, "multiply"},
                                 {0x5a, "convert"}, {0x5b, "convert"}, {0x5c, "subtract"}, {0x5d, "minimum"},
                                 {0x5e, "divide"},  {0x5f, "maximum"}, {0xc2, "compare"},  {0xe6, "convert"}};

/* Reads the instruction at code: its operation, and whether it works on several lanes at once,
 * where a lane that nobody reads can trap. */
void decode(const unsigned char *code, int *operation, bool *packed) {
    bool scalar = false;
    *operation = 0;
    *packed = false;
    for (int i = 0; i < 4; i++, code++) {
        if (*code == 0xf2 || *code == 0xf3)
            scalar = true;
        else if (*code != 0x66 && (*code & 0xf0) != 0x40)
            break;
    }
    if (code[0] != 0x0f)
        return;
    for (int i = 1; i < static_cast<int>(sizeof(kOperations) / sizeof(kOperations[0])); i++)
        if (kOperations[i].opcode == code[1])
            *operation = i;
    *packed = !scalar && code[1] != 0x2e && code[1] != 0x2f;
}

void on_float_exception(int, siginfo_t *info, void *context) {
    ucontext_t *uc = static_cast<ucontext_t *>(context);
    const uintptr_t address = static_cast<uintptr_t>(uc->uc_mcontext.gregs[REG_RIP]);
    const int kind = info->si_code;
    if (kind == FPE_INTDIV || kind == FPE_INTOVF) {
        /* An integer division has no mask: the process ends as it would without the trap. */
        signal(SIGFPE, SIG_DFL);
        return;
    }
    if (!t_trapped) {
        uc->uc_mcontext.fpregs->mxcsr = (uc->uc_mcontext.fpregs->mxcsr | kAllMasks) & ~kStickyFlags;
        return;
    }
    const unsigned hash = static_cast<unsigned>((address * 2654435761u) >> 8);
    for (int i = 0; i < kSites; i++) {
        Site &site = g_sites[(hash + static_cast<unsigned>(i)) % kSites];
        uintptr_t free_slot = 0;
        if (site.address.load(std::memory_order_relaxed) == address) {
            site.count.fetch_add(1, std::memory_order_relaxed);
            break;
        }
        if (site.address.load(std::memory_order_relaxed) == 0 &&
            site.address.compare_exchange_strong(free_slot, address)) {
            void *frames[kCallersKept + 4];
            const int n = backtrace(frames, kCallersKept + 4);
            site.kind.store(kind, std::memory_order_relaxed);
            decode(reinterpret_cast<const unsigned char *>(address), &site.operation, &site.packed);
            /* The first frames are this function, the signal's return and the place itself. */
            for (int f = 3; f < n && site.caller_count < kCallersKept; f++)
                site.callers[site.caller_count++] = reinterpret_cast<uintptr_t>(frames[f]) - g_program_base;
            site.count.fetch_add(1, std::memory_order_relaxed);
            site.ready.store(1, std::memory_order_release);
            g_site_count.fetch_add(1, std::memory_order_relaxed);
            break;
        }
    }
    uc->uc_mcontext.fpregs->mxcsr = (uc->uc_mcontext.fpregs->mxcsr | kAllMasks) & ~kStickyFlags;
    uc->uc_mcontext.gregs[REG_EFL] |= kTrapFlag;
}

void on_step(int, siginfo_t *, void *context) {
    ucontext_t *uc = static_cast<ucontext_t *>(context);
    uc->uc_mcontext.fpregs->mxcsr &= ~(kTrapped | kStickyFlags);
    uc->uc_mcontext.gregs[REG_EFL] &= ~kTrapFlag;
}

int find_program(struct dl_phdr_info *info, size_t, void *base) {
    *static_cast<uintptr_t *>(base) = info->dlpi_addr; /* the first one is the program */
    return 1;
}

} // namespace
#endif

bool zrt_float_trap_start(void) {
#if ZRT_FLOAT_TRAP
    if (g_running.load())
        return true;
    void *frames[4];
    backtrace(frames, 4); /* loads what it needs now, not inside the handler */
    dl_iterate_phdr(find_program, &g_program_base);
    struct sigaction action;
    std::memset(&action, 0, sizeof(action));
    action.sa_flags = SA_SIGINFO | SA_NODEFER;
    action.sa_sigaction = on_float_exception;
    if (sigaction(SIGFPE, &action, nullptr) != 0)
        return false;
    action.sa_sigaction = on_step;
    if (sigaction(SIGTRAP, &action, nullptr) != 0)
        return false;
    g_running.store(true);
    return true;
#else
    return false;
#endif
}

bool zrt_float_trap_running(void) {
#if ZRT_FLOAT_TRAP
    return g_running.load();
#else
    return false;
#endif
}

void zrt_float_trap_enter(void) {
#if ZRT_FLOAT_TRAP
    if (!g_running.load())
        return;
    t_trapped = true;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGFPE);
    sigaddset(&set, SIGTRAP);
    pthread_sigmask(SIG_UNBLOCK, &set, nullptr);
    _mm_setcsr(_mm_getcsr() & ~(kTrapped | kStickyFlags));
#endif
}

int zrt_float_trap_sites(ZrtFloatSite *out, int max) {
#if ZRT_FLOAT_TRAP
    int n = 0;
    for (int i = 0; i < kSites; i++) {
        const Site &site = g_sites[i];
        if (!site.ready.load(std::memory_order_acquire))
            continue;
        if (n < max) {
            ZrtFloatSite &to = out[n];
            to.address = site.address.load(std::memory_order_relaxed) - g_program_base;
            to.division_by_zero = site.kind.load(std::memory_order_relaxed) == FPE_FLTDIV;
            to.operation = kOperations[site.operation].name;
            to.packed = site.packed;
            to.count = site.count.load(std::memory_order_relaxed);
            to.caller_count = site.caller_count;
            for (int c = 0; c < site.caller_count; c++)
                to.callers[c] = site.callers[c];
        }
        n++;
    }
    return n;
#else
    (void)out;
    (void)max;
    return 0;
#endif
}
