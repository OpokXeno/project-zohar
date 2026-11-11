/* The integer float library of the card on the processor (its host twin, render/gpu/zr_soft_float.h):
 * every operation against the processor's own float instruction in the float mode of the vertex
 * stage, bit for bit, over every set of operands of the card test (soft_float_cases.h) in a
 * sample of a few million operands, and over two whole binades for the root. No graphics card. */
#include "soft_float_cases.h"
#include "zohar/zrt.h"
#include "ztest.h"

#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

namespace {

struct Count {
    std::atomic<uint64_t> tested{0}, differ{0};
};

/* The chunks of count operands that a set spans in the card test. */
uint32_t chunks_of(uint32_t set) {
    switch (set) {
    case sfcase::kSetAll: return 256;
    case sfcase::kSetStructured: return 64;
    case sfcase::kSetUnaryPatterns: return 1;
    default: return 1u << 16;
    }
}

void report(uint32_t op, uint32_t a, uint32_t b, uint32_t got, uint32_t want) {
    std::fprintf(stderr, "%s(%08x, %08x): twin %08x, processor %08x\n", sfcase::op_name(op), a, b, got, want);
}

/* n operands of a set, spread over its whole index space, on several threads. */
void check_set(uint32_t op, uint32_t set, uint32_t n, Count &count) {
    const uint32_t kCount = 1u << 24;
    const unsigned threads = 8;
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; t++)
        pool.emplace_back([&, t] {
            zrt_float_mode_enter();
            uint64_t tested = 0, differ = 0;
            for (uint32_t i = t; i < n; i += threads) {
                uint32_t chunk = sfcase::hash(i ^ 0xc0ffee00u) % chunks_of(set);
                uint32_t local = sfcase::hash(i * 3u + 1u) & (kCount - 1u);
                if (set == sfcase::kSetUnaryPatterns)
                    local = i & 0x7fffu;
                const sfcase::Pair p = sfcase::operands(set, chunk, kCount, local);
                const uint32_t got = sfcase::twin(op, p.a, p.b);
                const uint32_t want = sfcase::reference(op, p.a, p.b);
                tested++;
                if (!sfcase::agrees(op, p.a, p.b, got, want)) {
                    if (differ < 4)
                        report(op, p.a, p.b, got, want);
                    differ++;
                }
            }
            count.tested += tested;
            count.differ += differ;
        });
    for (std::thread &t : pool)
        t.join();
}

/* Every input of the binades [1, 4): both parities of the exponent of the root. */
void check_root_binades(Count &count) {
    const unsigned threads = 8;
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; t++)
        pool.emplace_back([&, t] {
            zrt_float_mode_enter();
            uint64_t tested = 0, differ = 0;
            for (uint32_t x = 0x3f800000u + t; x < 0x40800000u; x += threads) {
                for (uint32_t op : {sfcase::kSqrt, sfcase::kRsqrt}) {
                    const uint32_t got = sfcase::twin(op, x, 0), want = sfcase::reference(op, x, 0);
                    tested++;
                    if (got != want) {
                        if (differ < 4)
                            report(op, x, 0, got, want);
                        differ++;
                    }
                }
            }
            count.tested += tested;
            count.differ += differ;
        });
    for (std::thread &t : pool)
        t.join();
}

} // namespace

int main(int, char **) {
    zrt_float_mode_enter();
    ZTEST_CHECK(zrt_float_mode_active());
    /* The float mode rounds toward zero: 1 minus a tiny value is the float just below 1. */
    volatile float one = 1.0f, tiny = 1.0e-10f;
    ZTEST_CHECK_EQ(sfcase::as_bits(one - tiny), 0x3f7fffffu);
    ZTEST_CHECK_EQ(zr_soft_float::sub(0x3f800000u, sfcase::as_bits(1.0e-10f)), 0x3f7fffffu);

    uint64_t total = 0, total_differ = 0;
    for (uint32_t op = 0; op < sfcase::kUnaryCount; op++) {
        Count count;
        check_set(op, sfcase::kSetUnaryPatterns, 1u << 15, count);
        check_set(op, sfcase::kSetUniform, 1u << 20, count);
        std::printf("%-17s %10llu operands, %llu differ\n", sfcase::op_name(op),
                    static_cast<unsigned long long>(count.tested.load()),
                    static_cast<unsigned long long>(count.differ.load()));
        ZTEST_CHECK_EQ(count.differ.load(), 0);
        total += count.tested;
        total_differ += count.differ;
    }
    for (uint32_t op = sfcase::kAdd; op < sfcase::kBinaryEnd; op++) {
        Count count;
        for (uint32_t set : {sfcase::kSetUniform, sfcase::kSetNearExponent, sfcase::kSetStructured, sfcase::kSetExact,
                             sfcase::kSetCancel})
            check_set(op, set, 1u << 21, count);
        std::printf("%-17s %10llu operand pairs, %llu differ\n", sfcase::op_name(op),
                    static_cast<unsigned long long>(count.tested.load()),
                    static_cast<unsigned long long>(count.differ.load()));
        ZTEST_CHECK_EQ(count.differ.load(), 0);
        total += count.tested;
        total_differ += count.differ;
    }
    Count roots;
    check_root_binades(roots);
    std::printf("sqrt and rsqrt over [1, 4): %llu operands, %llu differ\n",
                static_cast<unsigned long long>(roots.tested.load()),
                static_cast<unsigned long long>(roots.differ.load()));
    ZTEST_CHECK_EQ(roots.differ.load(), 0);
    total += roots.tested;
    total_differ += roots.differ;
    std::printf("total %llu, %llu differ\n", static_cast<unsigned long long>(total),
                static_cast<unsigned long long>(total_differ));
    ZTEST_END();
}
