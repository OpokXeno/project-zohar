/* Keeps the graphics library's upload memory out of a small mappable window of video memory.
 * Private to base/render/gpu. */
#ifndef ZOHAR_ZR_GPU_UPLOAD_GUARD_H
#define ZOHAR_ZR_GPU_UPLOAD_GUARD_H

#include <cstdint>

struct ZrGpuUploadGuard;

/* Looks for the adapter with these identifiers through the system's Vulkan loader and, when it
 * has a small heap of video memory that the processor can map (see the rule in the source),
 * holds all the free memory of that heap until zr_gpu_upload_guard_release. With keep_taking
 * it also takes what becomes free there later. Returns null when there is nothing to guard: no loader, no such
 * adapter or heap. Logs one line when it first holds memory. Call it before the library's
 * device is created. */
ZrGpuUploadGuard *zr_gpu_upload_guard_acquire(uint32_t vendor_id, uint32_t device_id, bool keep_taking);
/* Bytes held. */
uint64_t zr_gpu_upload_guard_bytes(const ZrGpuUploadGuard *g);
/* Frees what the guard holds. Accepts null. */
void zr_gpu_upload_guard_release(ZrGpuUploadGuard *g);

#endif
