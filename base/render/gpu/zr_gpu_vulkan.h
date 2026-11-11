/* The few Vulkan types, constants and entry points that the upload guard calls, declared here so
 * that the project needs no Vulkan headers or libraries at build time. The layouts follow the
 * Vulkan 1.0 specification. The loader is opened at run time. Private to base/render/gpu. */
#ifndef ZOHAR_ZR_GPU_VULKAN_H
#define ZOHAR_ZR_GPU_VULKAN_H

#include <cstdint>

namespace zrvk {

#if defined(_WIN32)
#define ZRVK_CALL __stdcall
#else
#define ZRVK_CALL
#endif

typedef struct InstanceT *Instance;
typedef struct PhysicalDeviceT *PhysicalDevice;
typedef struct DeviceT *Device;
typedef uint64_t DeviceMemory; /* a non-dispatchable handle */
typedef int32_t Result;
typedef uint32_t Flags;
typedef uint64_t DeviceSize;

const Result kSuccess = 0;
const uint32_t kApiVersion10 = 1u << 22;
const uint32_t kMaxMemoryTypes = 32;
const uint32_t kMaxMemoryHeaps = 16;

const Flags kMemoryPropertyDeviceLocal = 0x1;
const Flags kMemoryPropertyHostVisible = 0x2;
const Flags kMemoryHeapDeviceLocal = 0x1;

enum StructureType : int32_t {
    kStructureApplicationInfo = 0,
    kStructureInstanceCreateInfo = 1,
    kStructureDeviceQueueCreateInfo = 2,
    kStructureDeviceCreateInfo = 3,
    kStructureMemoryAllocateInfo = 5
};

struct ApplicationInfo {
    StructureType sType;
    const void *pNext;
    const char *pApplicationName;
    uint32_t applicationVersion;
    const char *pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
};

struct InstanceCreateInfo {
    StructureType sType;
    const void *pNext;
    Flags flags;
    const ApplicationInfo *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
};

/* Only the leading members are named. The rest (the limits and sparse properties, 800 bytes in
 * Vulkan 1.0) is room that the driver fills. */
struct PhysicalDeviceProperties {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    int32_t deviceType;
    char deviceName[256];
    uint8_t pipelineCacheUUID[16];
    alignas(8) uint8_t rest[1024];
};

struct MemoryType {
    Flags propertyFlags;
    uint32_t heapIndex;
};

struct MemoryHeap {
    DeviceSize size;
    Flags flags;
};

struct PhysicalDeviceMemoryProperties {
    uint32_t memoryTypeCount;
    MemoryType memoryTypes[kMaxMemoryTypes];
    uint32_t memoryHeapCount;
    MemoryHeap memoryHeaps[kMaxMemoryHeaps];
};

struct DeviceQueueCreateInfo {
    StructureType sType;
    const void *pNext;
    Flags flags;
    uint32_t queueFamilyIndex;
    uint32_t queueCount;
    const float *pQueuePriorities;
};

struct DeviceCreateInfo {
    StructureType sType;
    const void *pNext;
    Flags flags;
    uint32_t queueCreateInfoCount;
    const DeviceQueueCreateInfo *pQueueCreateInfos;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
    const void *pEnabledFeatures;
};

struct MemoryAllocateInfo {
    StructureType sType;
    const void *pNext;
    DeviceSize allocationSize;
    uint32_t memoryTypeIndex;
};

typedef void(ZRVK_CALL *VoidFunction)(void);
typedef VoidFunction(ZRVK_CALL *PFN_GetInstanceProcAddr)(Instance, const char *);
typedef Result(ZRVK_CALL *PFN_CreateInstance)(const InstanceCreateInfo *, const void *, Instance *);
typedef void(ZRVK_CALL *PFN_DestroyInstance)(Instance, const void *);
typedef Result(ZRVK_CALL *PFN_EnumeratePhysicalDevices)(Instance, uint32_t *, PhysicalDevice *);
typedef void(ZRVK_CALL *PFN_GetPhysicalDeviceProperties)(PhysicalDevice, PhysicalDeviceProperties *);
typedef void(ZRVK_CALL *PFN_GetPhysicalDeviceMemoryProperties)(PhysicalDevice, PhysicalDeviceMemoryProperties *);
typedef Result(ZRVK_CALL *PFN_CreateDevice)(PhysicalDevice, const DeviceCreateInfo *, const void *, Device *);
typedef void(ZRVK_CALL *PFN_DestroyDevice)(Device, const void *);
typedef Result(ZRVK_CALL *PFN_AllocateMemory)(Device, const MemoryAllocateInfo *, const void *, DeviceMemory *);
typedef void(ZRVK_CALL *PFN_FreeMemory)(Device, DeviceMemory, const void *);

} // namespace zrvk

#endif
