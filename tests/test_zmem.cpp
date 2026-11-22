#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "ztest.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ZTEST_ASAN 1
#include <sanitizer/asan_interface.h>
#endif
#endif

#include <cstdint>
#include <cstring>
#include <vector>

static int freed_calls = 0;
static size_t freed_bytes = 0;
static void on_free(void *, size_t size) {
    freed_calls++;
    freed_bytes += size;
}
static int limit_reports = 0;
static bool on_assert(void *, int kind, const char *, int, const char *) {
    if (kind == ZDBG_KIND_LIMIT)
        limit_reports++;
    return true;
}

static bool all_zero(const void *p, size_t n) {
    const uint8_t *b = static_cast<const uint8_t *>(p);
    for (size_t i = 0; i < n; i++)
        if (b[i] != 0)
            return false;
    return true;
}

int main() {
    zdbg_set_assert_handler(on_assert, nullptr);
    ZTEST_CHECK_EQ(zmem_reserve(64u << 20), Z_OK);
    ZTEST_CHECK_EQ(zmem_reserve(64u << 20), Z_ERROR_BUSY);
    ZTEST_CHECK(zmem_range_base() != nullptr);

    /* Scopes: everything in a scope goes when it closes, other scopes stay. */
    ZmemScope *session = zmem_scope_open(ZMEM_SESSION, "session");
    ZmemScope *scene = zmem_scope_open(ZMEM_SCENE, "scene");
    void *keep = zmem_alloc(session, 1000, 0, "keep");
    ZTEST_CHECK(keep && all_zero(keep, 1000));
    std::memset(keep, 0x5A, 1000);
    std::vector<void *> scene_blocks;
    for (int i = 0; i < 100; i++) {
        void *p = zmem_alloc(scene, 100 + static_cast<size_t>(i) * 37, 0, "scene data");
        ZTEST_CHECK(p != nullptr);
        std::memset(p, 0xEE, 100 + static_cast<size_t>(i) * 37);
        scene_blocks.push_back(p);
    }
    ZmemInfo info;
    zmem_info(&info);
    ZTEST_CHECK_EQ(info.live_blocks, 101);
    ZTEST_CHECK_EQ(info.scope_count, 2);

    /* Interior pointers find their allocation. */
    uint8_t *inside = static_cast<uint8_t *>(scene_blocks[10]) + 50;
    ZTEST_CHECK(zmem_block_base(inside) == scene_blocks[10]);
    ZTEST_CHECK_EQ(zmem_block_size(inside), 100 + 10 * 37);
    int local = 0;
    ZTEST_CHECK(zmem_block_base(&local) == nullptr);

    /* Alignment. */
    for (size_t align : {16u, 64u, 256u, 4096u}) {
        void *p = zmem_alloc(scene, 33, align, "aligned");
        ZTEST_CHECK(p && (reinterpret_cast<uintptr_t>(p) & (align - 1)) == 0);
    }
    ZTEST_CHECK(zmem_alloc(scene, 16, 24, "bad align") == nullptr);

    /* Early free in any order, with the hook, and reuse of the freed space as zeroed memory. */
    zmem_set_free_hook(on_free);
    zmem_free(scene_blocks[5]);
    zmem_free(scene_blocks[7]);
    zmem_free(scene_blocks[6]); /* merges with both neighbours */
    ZTEST_CHECK_EQ(freed_calls, 3);
    ZTEST_CHECK_EQ(freed_bytes, (100 + 5 * 37) + (100 + 6 * 37) + (100 + 7 * 37));
    void *reused = zmem_alloc(scene, 600, 0, "reused");
    ZTEST_CHECK(reused && all_zero(reused, 600));
#ifndef ZTEST_ASAN
    ZTEST_CHECK(reused == scene_blocks[5]); /* the merged hole is the best fit and starts where block 5 was */
#else
    /* Under the sanitizer freed blocks wait in a quarantine and are not reused at once. */
    ZTEST_CHECK(reused != scene_blocks[5]);
#endif

    /* Freed memory is poisoned for the address sanitizer, live memory is not. */
#ifdef ZTEST_ASAN
    {
        void *victim = zmem_alloc(scene, 256, 0, "victim");
        ZTEST_CHECK(!__asan_address_is_poisoned(victim));
        zmem_free(victim);
        ZTEST_CHECK(__asan_address_is_poisoned(victim));
        freed_calls--;
        freed_bytes -= 256;
        /* Only the bytes asked for are addressable: the rounding slack and the guard are not. */
        uint8_t *odd = static_cast<uint8_t *>(zmem_alloc(scene, 21, 0, "odd"));
        ZTEST_CHECK(!__asan_address_is_poisoned(odd + 20));
        ZTEST_CHECK(__asan_address_is_poisoned(odd + 21));
        ZTEST_CHECK(__asan_address_is_poisoned(odd + 47));
        zmem_free(odd);
        freed_calls--;
        freed_bytes -= 21;
    }
#endif

    /* References. */
    zref r = zref_from_ptr(keep);
    ZTEST_CHECK(r != 0 && zref_to_ptr(r) == keep);
    ZTEST_CHECK_EQ(zref_from_ptr(nullptr), 0);
    ZTEST_CHECK(zref_to_ptr(0) == nullptr);

    /* Closing the scene frees its blocks and nothing else. */
    freed_calls = 0;
    zmem_scope_close(scene);
    ZTEST_CHECK_EQ(freed_calls, 100 - 3 + 4 + 1);
    zmem_info(&info);
    ZTEST_CHECK_EQ(info.live_blocks, 1);
    ZTEST_CHECK_EQ(info.scope_count, 1);
    ZTEST_CHECK(static_cast<uint8_t *>(keep)[999] == 0x5A);
    zmem_set_free_hook(nullptr);

    /* Limits are reported once and not enforced. */
    ZmemScope *screen = zmem_scope_open(ZMEM_SCREEN, "screen");
    zmem_scope_set_limit(screen, 1000);
    ZTEST_CHECK(zmem_alloc(screen, 800, 0, "a") != nullptr);
    ZTEST_CHECK_EQ(limit_reports, 0);
    ZTEST_CHECK(zmem_alloc(screen, 800, 0, "b") != nullptr);
    ZTEST_CHECK(zmem_alloc(screen, 800, 0, "c") != nullptr);
    ZTEST_CHECK_EQ(limit_reports, 1);
    ZmemScopeInfo scopes[8];
    ZTEST_CHECK_EQ(zmem_scope_list(scopes, 8), 2);
    ZTEST_CHECK_STR(scopes[1].name, "screen");
    ZTEST_CHECK_EQ(scopes[1].live_blocks, 3);
    ZTEST_CHECK(scopes[1].high_water_bytes >= 2400);
    zmem_scope_close(screen);

    /* Linear allocators: marks, growth with stable pointers, reset. */
    ZmemScope *frame = zmem_scope_open(ZMEM_FRAME, "frame");
    ZmemLinear *linear = zmem_linear_create(frame, 8192, "frame data");
    ZTEST_CHECK_EQ(zmem_linear_mark(linear), 0);
    uint8_t *a = static_cast<uint8_t *>(zmem_linear_alloc(linear, 1000, 0));
    size_t mark = zmem_linear_mark(linear);
    uint8_t *b = static_cast<uint8_t *>(zmem_linear_alloc(linear, 3000, 64));
    ZTEST_CHECK(a && b && b >= a + 1000 && (reinterpret_cast<uintptr_t>(b) & 63) == 0);
    std::memset(a, 1, 1000);
    std::memset(b, 2, 3000);
    uint8_t *big = static_cast<uint8_t *>(zmem_linear_alloc(linear, 100000, 0)); /* needs a new chunk */
    ZTEST_CHECK(big != nullptr && all_zero(big, 100000));
    ZTEST_CHECK(a[999] == 1 && b[2999] == 2); /* earlier data did not move */
    std::memset(big, 3, 100000);
    zmem_linear_reset(linear, mark);
    ZTEST_CHECK_EQ(zmem_linear_mark(linear), mark);
    ZTEST_CHECK(a[999] == 1);
#ifdef ZTEST_ASAN
    /* The unused part of a chunk and the gaps between allocations are poisoned. */
    ZTEST_CHECK(!__asan_address_is_poisoned(a + 999));
    ZTEST_CHECK(__asan_address_is_poisoned(a + 1000));
    ZTEST_CHECK(__asan_address_is_poisoned(b));
#endif
    uint8_t *again = static_cast<uint8_t *>(zmem_linear_alloc(linear, 3000, 64));
    ZTEST_CHECK(again == b && all_zero(again, 3000));
    zmem_linear_reset(linear, 0);
    ZTEST_CHECK_EQ(zmem_linear_mark(linear), 0);
    /* Filled past its first chunk and reset to the start, it takes one chunk of the whole size: the
     * same allocations then lie side by side, zeroed. */
    uint8_t *first = static_cast<uint8_t *>(zmem_linear_alloc(linear, 6000, 0));
    uint8_t *second = static_cast<uint8_t *>(zmem_linear_alloc(linear, 6000, 0));
    ZTEST_CHECK(first && second && (second < first || second > first + 6100));
    std::memset(first, 4, 6000);
    std::memset(second, 5, 6000);
    zmem_linear_reset(linear, 0);
    first = static_cast<uint8_t *>(zmem_linear_alloc(linear, 6000, 0));
    second = static_cast<uint8_t *>(zmem_linear_alloc(linear, 6000, 0));
    ZTEST_CHECK(first && second && second >= first + 6000 && second <= first + 6100);
    ZTEST_CHECK(all_zero(first, 6000) && all_zero(second, 6000));
    zmem_linear_reset(linear, 0);
    zmem_scope_close(frame);

    /* Many allocations of mixed sizes, freed in a scrambled order: the range comes back whole. */
    ZmemScope *stress = zmem_scope_open(ZMEM_SCENE, "stress");
    std::vector<void *> blocks;
    uint32_t x = 99;
    for (int i = 0; i < 3000; i++) {
        x = x * 1664525u + 1013904223u;
        size_t size = 16 + (x >> 20) % 5000;
        void *p = zmem_alloc(stress, size, (x & 1) ? 0 : 64, "stress");
        ZTEST_CHECK(p != nullptr);
        if (p) {
            std::memset(p, 0xAB, size);
            blocks.push_back(p);
        }
    }
    for (size_t i = 0; i < blocks.size(); i += 2)
        zmem_free(blocks[i]);
    for (size_t i = 1; i < blocks.size(); i += 2)
        zmem_free(blocks[i]);
    zmem_info(&info);
    ZTEST_CHECK_EQ(info.live_blocks, 1); /* only "keep" */
    void *whole = zmem_alloc(stress, (64u << 20) - (1u << 20), 0, "almost everything");
    ZTEST_CHECK(whole != nullptr);
    ZTEST_CHECK(zmem_alloc(stress, 2u << 20, 0, "too much") == nullptr);
    zmem_scope_close(stress);

    zmem_scope_close(session);
    zmem_info(&info);
    ZTEST_CHECK_EQ(info.live_blocks, 0);
    ZTEST_CHECK_EQ(info.live_bytes, 0);
    zmem_release();
    ZTEST_CHECK(zmem_range_base() == nullptr);
    ZTEST_END();
}
