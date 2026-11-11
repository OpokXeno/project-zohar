/* The upload guard.
 *
 * Why it exists. The graphics library (wgpu on Vulkan) gives its upload memory, the staging
 * buffers behind every queue write of vertices, indices, parameters and texture pixels, the
 * memory type that is both device local and host visible when one exists, in blocks of 64 MiB,
 * and falls back to plain host memory only when that type's heap is full. On a discrete GPU
 * without a resizable window into video memory that heap is the small window of the PCI
 * aperture (246 MiB on the NVIDIA adapter where this was measured), shared by every process of
 * the machine. On that adapter and driver, the processor writes an allocation of that heap at
 * about 6 GiB/s when it is smaller than about 52 MiB and at 14 MiB/s when it is larger, so a
 * process whose upload block landed there copied its uploads about a thousand times slower
 * than one that got host memory, for its whole life. The library has no option to choose the
 * memory type or the block size of its upload memory.
 *
 * What it does. Before the library's device is created, it opens the system's Vulkan loader at
 * run time, finds the same adapter, and allocates all the free memory of that small heap on a
 * device of its own, so that the library's upload blocks cannot be placed there and land in
 * host memory. The memory is never mapped or touched. It is freed when the library's device
 * is destroyed. Nothing runs per frame.
 *
 * What it does not cover unless asked. The library also allocates upload blocks later (when a
 * burst of uploads needs more than it has, and again after it freed an empty one), and other
 * processes free their part of the heap when they exit. A run was measured that fell into the
 * slow mode this way, after another process released its part. In the keep mode
 * (ZR_GPU_UPLOAD_GUARD_KEEP, ZOHAR_GPU_UPLOAD_GUARD=2) a thread of the guard takes what becomes
 * free: it checks every 10 ms with one allocation attempt, which costs about a tenth of a
 * microsecond when the heap is full.
 *
 * Why it is off unless asked for. With the guard on, the library's device creation failed with
 * "parent device is lost" in 5 of 24 starts when six processes started together, and in none
 * of 24 without it. The cause is not known. Until it is, the guard is a tool for a single
 * game on a machine where the slow mode shows, not a default.
 *
 * The rule for the heaps it touches: a heap is held when a memory type on it is both device
 * local and host visible, the heap itself is device local, it is at most 1 GiB, and the adapter
 * has a larger device-local heap. That is the aperture window of a discrete GPU. It excludes
 * adapters with a resizable window (the mappable heap is then the whole of video memory, which
 * is the largest heap) and integrated GPUs (one heap that is all memory).
 *
 * The cost to other applications. While the game runs, other programs that create upload or
 * mapped buffers find that window full and get host memory instead, as they would with any
 * other program that filled it, and in the keep mode what they free there is taken by the
 * guard. Programs that rely on it (for example for mapped buffers that the GPU reads often) can
 * be slower until the game exits. This is why the guard is scoped to the device's life and can
 * be switched off (ZOHAR_GPU_UPLOAD_GUARD=0 or ZrGpuDeviceDesc.upload_guard). */
#include "zr_gpu_upload_guard.h"

#include "zr_gpu_vulkan.h"

#include "zohar/zlog.h"

#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

const uint64_t kMiB = 1024 * 1024;
const uint64_t kLargestHeldHeap = 1024 * kMiB;
const uint64_t kFirstBlock = 16 * kMiB;
const uint64_t kSmallestBlock = 1 * kMiB;
const std::chrono::milliseconds kTopUpInterval(10);

void *open_loader() {
#if defined(_WIN32)
    return reinterpret_cast<void *>(LoadLibraryA("vulkan-1.dll"));
#else
    void *library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!library)
        library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    return library;
#endif
}

zrvk::PFN_GetInstanceProcAddr loader_entry(void *library) {
#if defined(_WIN32)
    FARPROC entry = GetProcAddress(static_cast<HMODULE>(library), "vkGetInstanceProcAddr");
#else
    void *entry = dlsym(library, "vkGetInstanceProcAddr");
#endif
    return reinterpret_cast<zrvk::PFN_GetInstanceProcAddr>(entry);
}

void close_loader(void *library) {
#if defined(_WIN32)
    FreeLibrary(static_cast<HMODULE>(library));
#else
    dlclose(library);
#endif
}

int log_channel() {
    static const int channel = zlog_channel("gpu");
    return channel;
}

} // namespace

struct ZrGpuUploadGuard {
    void *library = nullptr;
    zrvk::Instance instance = nullptr;
    zrvk::Device device = nullptr;
    zrvk::PFN_DestroyInstance destroy_instance = nullptr;
    zrvk::PFN_DestroyDevice destroy_device = nullptr;
    zrvk::PFN_FreeMemory free_memory = nullptr;
    zrvk::PFN_AllocateMemory allocate = nullptr;
    uint32_t type = 0;
    uint64_t heap_size = 0;
    char adapter_name[256] = {};
    std::vector<zrvk::DeviceMemory> blocks; /* the thread's once it runs */
    std::atomic<uint64_t> bytes{0};
    bool reported = false;

    std::thread thread;
    std::mutex mutex;
    std::condition_variable wake;
    bool stopping = false;
    bool keep_taking = false;
};

namespace {

bool allocate_block(ZrGpuUploadGuard *g, uint64_t size) {
    zrvk::MemoryAllocateInfo info = {zrvk::kStructureMemoryAllocateInfo, nullptr, size, g->type};
    zrvk::DeviceMemory held = 0;
    if (g->allocate(g->device, &info, nullptr, &held) != zrvk::kSuccess)
        return false;
    g->blocks.push_back(held);
    g->bytes.fetch_add(size);
    return true;
}

/* Takes everything that is free, in blocks that halve when the rest is smaller, down to 1 MiB.
 * The library places its upload memory in blocks of tens of megabytes, so what is left cannot
 * hold one. One failed attempt at the smallest size ends it when nothing is free. */
void fill(ZrGpuUploadGuard *g) {
    const uint64_t before = g->bytes.load();
    if (g->bytes.load() + kSmallestBlock > g->heap_size || !allocate_block(g, kSmallestBlock))
        return;
    uint64_t block = kFirstBlock;
    while (block >= kSmallestBlock && g->bytes.load() + block <= g->heap_size) {
        if (!allocate_block(g, block))
            block /= 2;
    }
    const unsigned long long held = g->bytes.load() / kMiB;
    if (!g->reported) {
        g->reported = true;
        zlog_write(log_channel(), ZLOG_INFO,
                   "upload guard: holding %llu MiB of the %llu MiB mappable video memory heap of %s%s, so that "
                   "upload memory is placed in host memory (copies into that heap are far slower; "
                   "ZOHAR_GPU_UPLOAD_GUARD=0 turns this off)",
                   held, static_cast<unsigned long long>(g->heap_size / kMiB), g->adapter_name,
                   g->keep_taking ? ", and what becomes free there later" : "");
    } else {
        zlog_write(log_channel(), ZLOG_DEBUG, "upload guard: took %llu MiB that became free, holding %llu MiB",
                   static_cast<unsigned long long>((g->bytes.load() - before) / kMiB), held);
    }
}

void top_up(ZrGpuUploadGuard *g) {
    std::unique_lock<std::mutex> lock(g->mutex);
    while (!g->wake.wait_for(lock, kTopUpInterval, [g] { return g->stopping; }))
        fill(g);
}

void stop_thread(ZrGpuUploadGuard *g) {
    if (!g->thread.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(g->mutex);
        g->stopping = true;
    }
    g->wake.notify_all();
    g->thread.join();
}

/* The guards whose thread runs. A program may exit with its device still alive: the threads
 * are then stopped before the driver's own exit handlers run (they were registered when the
 * driver was loaded, earlier, and exit handlers run in reverse order), since an allocation
 * during the driver's teardown crashes. The memory itself goes with the process. */
std::mutex live_mutex;
std::vector<ZrGpuUploadGuard *> live;

void stop_all_at_exit() {
    std::lock_guard<std::mutex> lock(live_mutex);
    for (ZrGpuUploadGuard *g : live)
        stop_thread(g);
}

void start_thread(ZrGpuUploadGuard *g) {
    static bool registered = false;
    std::lock_guard<std::mutex> lock(live_mutex);
    if (!registered)
        registered = std::atexit(stop_all_at_exit) == 0;
    live.push_back(g);
    g->thread = std::thread(top_up, g);
}

} // namespace

ZrGpuUploadGuard *zr_gpu_upload_guard_acquire(uint32_t vendor_id, uint32_t device_id, bool keep_taking) {
    ZrGpuUploadGuard *g = new ZrGpuUploadGuard();
    g->library = open_loader();
    zrvk::PFN_GetInstanceProcAddr get = g->library ? loader_entry(g->library) : nullptr;
    auto create_instance = get ? reinterpret_cast<zrvk::PFN_CreateInstance>(get(nullptr, "vkCreateInstance")) : nullptr;
    if (!create_instance) {
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }
    zrvk::ApplicationInfo app = {
        zrvk::kStructureApplicationInfo, nullptr, "zohar upload guard", 1, "zohar", 1, zrvk::kApiVersion10};
    zrvk::InstanceCreateInfo instance_info = {
        zrvk::kStructureInstanceCreateInfo, nullptr, 0, &app, 0, nullptr, 0, nullptr};
    if (create_instance(&instance_info, nullptr, &g->instance) != zrvk::kSuccess) {
        g->instance = nullptr;
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }
    auto instance_fn = [&](const char *name) { return get(g->instance, name); };
    g->destroy_instance = reinterpret_cast<zrvk::PFN_DestroyInstance>(instance_fn("vkDestroyInstance"));
    auto enumerate = reinterpret_cast<zrvk::PFN_EnumeratePhysicalDevices>(instance_fn("vkEnumeratePhysicalDevices"));
    auto properties_of =
        reinterpret_cast<zrvk::PFN_GetPhysicalDeviceProperties>(instance_fn("vkGetPhysicalDeviceProperties"));
    auto memory_of = reinterpret_cast<zrvk::PFN_GetPhysicalDeviceMemoryProperties>(
        instance_fn("vkGetPhysicalDeviceMemoryProperties"));
    auto create_device = reinterpret_cast<zrvk::PFN_CreateDevice>(instance_fn("vkCreateDevice"));
    g->allocate = reinterpret_cast<zrvk::PFN_AllocateMemory>(instance_fn("vkAllocateMemory"));
    g->destroy_device = reinterpret_cast<zrvk::PFN_DestroyDevice>(instance_fn("vkDestroyDevice"));
    g->free_memory = reinterpret_cast<zrvk::PFN_FreeMemory>(instance_fn("vkFreeMemory"));
    if (!g->destroy_instance || !enumerate || !properties_of || !memory_of || !create_device || !g->allocate ||
        !g->destroy_device || !g->free_memory) {
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }

    /* The adapter the library chose, by its identifiers. With two identical adapters the
     * first is taken. */
    uint32_t count = 0;
    enumerate(g->instance, &count, nullptr);
    std::vector<zrvk::PhysicalDevice> adapters(count);
    if (count > 0 && enumerate(g->instance, &count, adapters.data()) != zrvk::kSuccess)
        count = 0;
    zrvk::PhysicalDevice adapter = nullptr;
    zrvk::PhysicalDeviceProperties properties = {};
    for (uint32_t i = 0; i < count && !adapter; i++) {
        properties_of(adapters[i], &properties);
        if (properties.vendorID == vendor_id && properties.deviceID == device_id)
            adapter = adapters[i];
    }
    if (!adapter) {
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }

    zrvk::PhysicalDeviceMemoryProperties memory = {};
    memory_of(adapter, &memory);
    uint64_t largest_device_heap = 0;
    for (uint32_t h = 0; h < memory.memoryHeapCount && h < zrvk::kMaxMemoryHeaps; h++) {
        if (memory.memoryHeaps[h].flags & zrvk::kMemoryHeapDeviceLocal)
            largest_device_heap = std::max(largest_device_heap, memory.memoryHeaps[h].size);
    }
    const zrvk::Flags mappable = zrvk::kMemoryPropertyDeviceLocal | zrvk::kMemoryPropertyHostVisible;
    int type = -1;
    for (uint32_t t = 0; t < memory.memoryTypeCount && t < zrvk::kMaxMemoryTypes && type < 0; t++) {
        const zrvk::MemoryType &mt = memory.memoryTypes[t];
        if ((mt.propertyFlags & mappable) != mappable || mt.heapIndex >= memory.memoryHeapCount)
            continue;
        const zrvk::MemoryHeap &heap = memory.memoryHeaps[mt.heapIndex];
        if ((heap.flags & zrvk::kMemoryHeapDeviceLocal) && heap.size <= kLargestHeldHeap &&
            heap.size < largest_device_heap)
            type = static_cast<int>(t);
    }
    if (type < 0) {
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }
    g->type = static_cast<uint32_t>(type);
    g->heap_size = memory.memoryHeaps[memory.memoryTypes[type].heapIndex].size;
    std::snprintf(g->adapter_name, sizeof(g->adapter_name), "%s", properties.deviceName);

    /* A device of its own, with one queue of the first family (every adapter has one). */
    const float priority = 1.0f;
    zrvk::DeviceQueueCreateInfo queue_info = {zrvk::kStructureDeviceQueueCreateInfo, nullptr, 0, 0, 1, &priority};
    zrvk::DeviceCreateInfo device_info = {
        zrvk::kStructureDeviceCreateInfo, nullptr, 0, 1, &queue_info, 0, nullptr, 0, nullptr, nullptr};
    if (create_device(adapter, &device_info, nullptr, &g->device) != zrvk::kSuccess) {
        g->device = nullptr;
        zr_gpu_upload_guard_release(g);
        return nullptr;
    }

    g->keep_taking = keep_taking;
    fill(g);
    if (keep_taking)
        start_thread(g);
    return g;
}

uint64_t zr_gpu_upload_guard_bytes(const ZrGpuUploadGuard *g) {
    return g ? g->bytes.load() : 0;
}

void zr_gpu_upload_guard_release(ZrGpuUploadGuard *g) {
    if (!g)
        return;
    {
        std::lock_guard<std::mutex> lock(live_mutex);
        live.erase(std::remove(live.begin(), live.end(), g), live.end());
    }
    stop_thread(g);
    for (zrvk::DeviceMemory held : g->blocks)
        g->free_memory(g->device, held, nullptr);
    if (g->device && g->destroy_device)
        g->destroy_device(g->device, nullptr);
    if (g->instance && g->destroy_instance)
        g->destroy_instance(g->instance, nullptr);
    if (g->library)
        close_loader(g->library);
    delete g;
}
