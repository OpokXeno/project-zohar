/* The integer float library on the graphics card (render/gpu/shaders/soft_float.wgsl): every
 * operation runs in a compute pass over generated operands, and its results must equal, bit
 * for bit, the processor's own float instruction in the float mode of the vertex stage.
 *
 * The card and the processor generate the same operands (soft_float_cases.h) and each sums two
 * checksums of the results per chunk of 2^24 operands. A single differing result changes both
 * sums, and a chunk whose sums differ is run again with every result read back, which names the
 * operands that differ.
 *
 *   test_zr_soft_float_gpu DIR [quick|full] [backend] [op ...]
 *
 * quick (the ctest run, seconds): 2^20 operands of each set per operation. full (by hand):
 * every one of the 2^32 inputs of each one-operand operation, and for each two-operand
 * operation 2^32 random pairs, 2^32 pairs with nearby exponents, the 2^30 pairs of every
 * exponent pair, sign pair and pair of 64 mantissa patterns, 2^30 exact products and quotients
 * with their neighbours and 2^30 pairs of nearly equal magnitude. Optional operation names
 * restrict the run, --threads=N sets the processor threads of the reference (all by default).
 * Exit code 77 without a device with compute shaders. */
#include "soft_float_cases.h"
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zohar/zrt.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

const uint32_t kChunk = 1u << 24;
const uint32_t kGroups = 4096; /* of 256 invocations: each invocation takes count / 2^20 operands */
unsigned g_threads = 0;        /* processor threads of the reference */

struct Params {
    uint32_t op, set, chunk, count, store, threads, pad0, pad1;
};

struct Device {
    ZrGpuDevice *gpu = nullptr;
    ZrGpuCompute *kernel = nullptr;
    ZrGpuBuffer *params = nullptr, *sums = nullptr, *results = nullptr;
};

struct Sums {
    uint32_t s1 = 0, s2 = 0;
};

/* The processor's checksums of one chunk, on every hardware thread, each in the float mode. */
Sums host_sums(uint32_t op, uint32_t set, uint32_t chunk, uint32_t count) {
    const unsigned threads = g_threads;
    std::vector<Sums> parts(threads);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; t++)
        pool.emplace_back([&, t] {
            zrt_float_mode_enter();
            Sums s;
            const uint32_t begin = static_cast<uint32_t>(static_cast<uint64_t>(count) * t / threads);
            const uint32_t end = static_cast<uint32_t>(static_cast<uint64_t>(count) * (t + 1) / threads);
            for (uint32_t local = begin; local < end; local++) {
                const sfcase::Pair p = sfcase::operands(set, chunk, count, local);
                const uint32_t r = sfcase::reference(op, p.a, p.b);
                s.s1 += sfcase::mix1(local, r);
                s.s2 += sfcase::mix2(local, r);
            }
            parts[t] = s;
        });
    for (std::thread &t : pool)
        t.join();
    Sums total;
    for (const Sums &s : parts) {
        total.s1 += s.s1;
        total.s2 += s.s2;
    }
    return total;
}

bool device_run(Device &d, uint32_t op, uint32_t set, uint32_t chunk, uint32_t count, bool store, Sums &out,
                uint64_t *device_ns) {
    const Params params = {op, set, chunk, count, store ? 1u : 0u, kGroups * 256u, 0, 0};
    const uint32_t zero[2] = {0, 0};
    zr_gpu_buffer_write(d.gpu, d.params, 0, &params, sizeof(params));
    zr_gpu_buffer_write(d.gpu, d.sums, 0, zero, sizeof(zero));
    ZrGpuBuffer *buffers[3] = {d.params, d.sums, d.results};
    if (zr_gpu_compute_run(d.gpu, d.kernel, buffers, 3, kGroups, 1, 1, device_ns) != Z_OK)
        return false;
    uint32_t sums[2];
    if (zr_gpu_buffer_read(d.gpu, d.sums, 0, sizeof(sums), sums) != Z_OK)
        return false;
    out.s1 = sums[0];
    out.s2 = sums[1];
    return true;
}

struct Tally {
    uint64_t tested = 0, differ = 0, nan_pairs = 0, device_ns = 0;
    double host_seconds = 0;
};

/* Reads every result of a chunk whose checksums differ and counts the operands that differ. */
uint64_t locate(Device &d, uint32_t op, uint32_t set, uint32_t chunk, uint32_t count, uint64_t &nan_pairs) {
    Sums ignored;
    if (!device_run(d, op, set, chunk, count, true, ignored, nullptr))
        return count;
    std::vector<uint32_t> results(count);
    if (zr_gpu_buffer_read(d.gpu, d.results, 0, static_cast<uint64_t>(count) * 4, results.data()) != Z_OK)
        return count;
    uint64_t differ = 0;
    for (uint32_t local = 0; local < count; local++) {
        const sfcase::Pair p = sfcase::operands(set, chunk, count, local);
        const uint32_t want = sfcase::reference(op, p.a, p.b);
        if (results[local] == want)
            continue;
        if (sfcase::agrees(op, p.a, p.b, results[local], want)) {
            nan_pairs++;
            continue;
        }
        if (differ < 8)
            std::fprintf(stderr, "  %s(%08x, %08x): card %08x, processor %08x, twin %08x\n", sfcase::op_name(op), p.a,
                         p.b, results[local], want, sfcase::twin(op, p.a, p.b));
        differ++;
    }
    return differ;
}

/* chunks chunks of count operands, the chunk numbers stride apart. */
bool run_set(Device &d, uint32_t op, uint32_t set, uint32_t chunks, uint32_t count, Tally &tally,
             uint32_t stride = 1) {
    for (uint32_t n = 0; n < chunks; n++) {
        const uint32_t chunk = n * stride;
        Sums device;
        uint64_t ns = 0;
        if (!device_run(d, op, set, chunk, count, false, device, &ns)) {
            std::fprintf(stderr, "%s: the compute run failed\n", sfcase::op_name(op));
            return false;
        }
        const auto start = std::chrono::steady_clock::now();
        const Sums host = host_sums(op, set, chunk, count);
        tally.host_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        tally.device_ns += ns;
        tally.tested += count;
        if (device.s1 != host.s1 || device.s2 != host.s2) {
            uint64_t nan_pairs = 0;
            const uint64_t differ = locate(d, op, set, chunk, count, nan_pairs);
            tally.differ += differ;
            tally.nan_pairs += nan_pairs;
        }
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    zrt_float_mode_enter();
    const std::string mode = argc > 2 ? argv[2] : "quick";
    const std::string backend = argc > 3 ? argv[3] : "default";
    const bool full = mode == "full";
    std::vector<std::string> only;
    g_threads = std::max(1u, std::thread::hardware_concurrency());
    for (int i = 4; i < argc; i++) {
        if (std::strncmp(argv[i], "--threads=", 10) == 0)
            g_threads = static_cast<unsigned>(std::max(1, std::atoi(argv[i] + 10)));
        else
            only.push_back(argv[i]);
    }

    Device d;
    d.gpu = zr_gpu_create(nullptr, 0, 0,
                          backend == "gl"       ? ZR_GPU_BACKEND_GL
                          : backend == "vulkan" ? ZR_GPU_BACKEND_VULKAN
                                                : ZR_GPU_BACKEND_DEFAULT);
    if (!d.gpu) {
        std::printf("no device for backend '%s', skipped\n", backend.c_str());
        return 77;
    }
    ZrGpuComputeCaps caps;
    zr_gpu_compute_caps(d.gpu, &caps);
    ZrGpuInfo info;
    zr_gpu_get_info(d.gpu, &info);
    std::printf("adapter: %s (%s), compute %s, timestamps %s\n", info.adapter, info.backend,
                caps.compute ? "yes" : "no", caps.timestamps ? "yes" : "no");
    if (!caps.compute) {
        zr_gpu_destroy(d.gpu);
        std::printf("no compute shaders, skipped\n");
        return 77;
    }
    const std::string source = std::string(zr_gpu_shader_soft_float) + kSoftFloatKernel;
    d.kernel = zr_gpu_compute_create(d.gpu, source.c_str(), "check");
    d.params = zr_gpu_buffer_create(d.gpu, sizeof(Params));
    d.sums = zr_gpu_buffer_create(d.gpu, 8);
    d.results = zr_gpu_buffer_create(d.gpu, static_cast<uint64_t>(kChunk) * 4);
    int failures = 0;
    if (!d.kernel || !d.params || !d.sums || !d.results) {
        std::printf("the test kernel could not be created\n");
        failures++;
    }

    const auto start = std::chrono::steady_clock::now();
    uint64_t all_tested = 0, all_differ = 0;
    std::vector<uint32_t> ops;
    for (uint32_t op = 0; op < sfcase::kUnaryCount; op++)
        ops.push_back(op);
    for (uint32_t op = sfcase::kAdd; op < sfcase::kBinaryEnd; op++)
        ops.push_back(op);
    for (uint32_t op : ops) {
        if (failures)
            break;
        if (!only.empty() && std::find(only.begin(), only.end(), sfcase::op_name(op)) == only.end())
            continue;
        const auto op_start = std::chrono::steady_clock::now();
        Tally tally;
        bool ok = true;
        if (!sfcase::is_binary(op)) {
            ok = run_set(d, op, sfcase::kSetUnaryPatterns, 1, 1u << 15, tally);
            if (ok && full)
                ok = run_set(d, op, sfcase::kSetAll, 256, kChunk, tally);
            else if (ok)
                ok = run_set(d, op, sfcase::kSetUniform, 1, 1u << 20, tally);
        } else {
            const uint32_t sets[5] = {sfcase::kSetUniform, sfcase::kSetNearExponent, sfcase::kSetStructured,
                                      sfcase::kSetExact, sfcase::kSetCancel};
            const uint32_t full_chunks[5] = {256, 256, 64, 64, 64};
            for (int s = 0; s < 5 && ok; s++) {
                if (full)
                    ok = run_set(d, op, sets[s], full_chunks[s], kChunk, tally);
                else /* 16 chunks of 2^16 spread over the set's index space */
                    ok = run_set(d, op, sets[s], 16, 1u << 16, tally, sets[s] == sfcase::kSetStructured ? 1021 : 1);
            }
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - op_start).count();
        std::printf("%-17s %12llu operands, %llu differ, %llu NaN pairs of either payload, card %.3f s, processor "
                    "%.2f s, %.1f s in all\n",
                    sfcase::op_name(op), static_cast<unsigned long long>(tally.tested),
                    static_cast<unsigned long long>(tally.differ), static_cast<unsigned long long>(tally.nan_pairs),
                    static_cast<double>(tally.device_ns) * 1e-9, tally.host_seconds, seconds);
        std::fflush(stdout);
        if (!ok || tally.differ)
            failures++;
        all_tested += tally.tested;
        all_differ += tally.differ;
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("total %llu operands, %llu differ, %.1f s, device errors %llu\n",
                static_cast<unsigned long long>(all_tested), static_cast<unsigned long long>(all_differ), seconds,
                static_cast<unsigned long long>(zr_gpu_error_count(d.gpu)));
    if (zr_gpu_error_count(d.gpu))
        failures++;
    zr_gpu_buffer_destroy(d.gpu, d.results);
    zr_gpu_buffer_destroy(d.gpu, d.sums);
    zr_gpu_buffer_destroy(d.gpu, d.params);
    zr_gpu_compute_destroy(d.gpu, d.kernel);
    zr_gpu_destroy(d.gpu);
    std::printf("%s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
