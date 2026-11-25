/* The float trap: a division by zero and an invalid operation of a cooperative thread are
 * reported with their kind, and give the results they give without the trap. */
#include "zohar/zrt.h"
#include "ztest.h"

#include <cmath>
#include <cstring>

static volatile float zero = 0.0f, one = 1.0f, two = 2.0f;
static volatile float quotient, nothing, sum;

static void entry() {
    for (int i = 0; i < 3; i++)
        quotient = one / zero;
    nothing = zero / zero;
    sum = one + two;
    zrt_coop_request_exit(7);
}

int main() {
    if (!zrt_float_trap_start())
        return 77;
    ZTEST_CHECK(zrt_float_trap_running());
    ZTEST_CHECK(zrt_float_trap_sites(nullptr, 0) == 0);
    void (*const entries[])(void) = {entry};
    ZTEST_CHECK(zrt_coop_run(zrt_coop_create(1, entries, nullptr)) == 7);
    ZTEST_CHECK(std::isinf(quotient) && std::isnan(nothing) && sum == 3.0f);

    ZrtFloatSite sites[16];
    const int n = zrt_float_trap_sites(sites, 16);
    uint64_t divisions = 0, invalid = 0;
    for (int i = 0; i < n && i < 16; i++) {
        ZTEST_CHECK(sites[i].address != 0 && sites[i].caller_count > 0);
        ZTEST_CHECK(!std::strcmp(sites[i].operation, "divide") && !sites[i].packed);
        (sites[i].division_by_zero ? divisions : invalid) += sites[i].count;
    }
    ZTEST_CHECK(divisions == 3);
    ZTEST_CHECK(invalid == 1);
    ZTEST_END();
}
