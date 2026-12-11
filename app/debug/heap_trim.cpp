/* The return of the allocator's free memory to the system, see heap_trim.h. */
#include "heap_trim.h"

#include "zohar/zlog.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <thread>

/* Only the GNU C library keeps freed memory that a call can give back. Elsewhere nothing runs. */
#if defined(__GLIBC__)
#define ZOHAR_HEAP_TRIM 1
#include <malloc.h>
#endif

struct HeapTrim {
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false;
    int log = -1;
    std::thread thread;
};

#if defined(ZOHAR_HEAP_TRIM)
namespace {

/* How often the thread looks, and the free memory past which it trims. */
const std::chrono::seconds kPeriod{5};
const size_t kThreshold = 8u << 20;

void run(HeapTrim *t) {
    std::unique_lock<std::mutex> lock(t->mutex);
    while (!t->wake.wait_for(lock, kPeriod, [t] { return t->stop; })) {
        const struct mallinfo2 before = mallinfo2();
        if (before.fordblks < kThreshold)
            continue;
        malloc_trim(0);
        const struct mallinfo2 after = mallinfo2();
        const size_t returned = before.fordblks > after.fordblks ? before.fordblks - after.fordblks : 0;
        zlog_write(t->log, ZLOG_DEBUG, "the allocator held %.1f MiB free and gave back %.1f MiB",
                   static_cast<double>(before.fordblks) / 1048576.0,
                   static_cast<double>(returned) / 1048576.0);
    }
}

} // namespace
#endif

HeapTrim *heap_trim_start(int log) {
    HeapTrim *t = new HeapTrim();
    t->log = log;
#if defined(ZOHAR_HEAP_TRIM)
    t->thread = std::thread(run, t);
#endif
    return t;
}

void heap_trim_stop(HeapTrim *trim) {
    if (!trim)
        return;
    {
        std::lock_guard<std::mutex> lock(trim->mutex);
        trim->stop = true;
    }
    trim->wake.notify_all();
    if (trim->thread.joinable())
        trim->thread.join();
    delete trim;
}
