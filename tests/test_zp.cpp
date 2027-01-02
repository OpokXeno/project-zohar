#include "zohar/zp.h"
#include "ztest.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static void stack_probe_entry(void *user) {
    /* Touch > 700 KiB of stack: exceeds macOS's 512 KiB default pthread stack so this verifies
     * zp_thread_create applies its 8 MiB stack floor. */
    volatile unsigned char buf[768 * 1024];
    for (size_t i = 0; i < sizeof(buf); i += 4096)
        buf[i] = static_cast<unsigned char>((i >> 12) & 0xFF);
    auto *sum = static_cast<std::atomic<unsigned> *>(user);
    unsigned acc = 0;
    for (size_t i = 0; i < sizeof(buf); i += 4096)
        acc += buf[i];
    sum->store(acc, std::memory_order_release);
}

int main(int argc, char **argv) {
    /* A child started by the spawn test below. */
    if (argc > 2 && std::string(argv[1]) == "--child")
        return std::atoi(argv[2]);

    ZTEST_CHECK_EQ(zp_init("zohar-test"), Z_OK);
    std::string root = std::string(argc > 1 ? argv[1] : ".") + "/test_zp_root";
    zp_set_data_root(root.c_str());
    char path[1024];
    ZTEST_CHECK_EQ(zp_path(ZP_PATH_CONFIG, path, sizeof(path)), Z_OK);
    ZTEST_CHECK_STR(path, (root + "/config/").c_str());
    ZTEST_CHECK_EQ(zp_path(ZP_PATH_EXECUTABLE, path, sizeof(path)), Z_OK);
    ZTEST_CHECK(path[0] != 0);
    ZTEST_CHECK_EQ(zp_path(ZP_PATH_CACHE, path, 4), Z_ERROR_RANGE);

    uint64_t start = zp_time_ns();
    zp_sleep_until_ns(start + 20000000);
    uint64_t elapsed = zp_time_ns() - start;
    ZTEST_CHECK(elapsed >= 20000000);
    ZTEST_CHECK(elapsed < 60000000);

    ZpDateTime now;
    zp_wall_clock(&now);
    ZTEST_CHECK(now.year >= 2025 && now.month >= 1 && now.month <= 12);

    const char *child_args[] = {"--child", "37", nullptr};
    int code = 0;
    ZTEST_CHECK_EQ(zp_spawn_self(child_args, &code), Z_OK);
    ZTEST_CHECK_EQ(code, 37);

    ZTEST_CHECK(!zp_open_url(nullptr));
    ZTEST_CHECK(!zp_open_url(""));
    ZTEST_CHECK(!zp_open_url("https://"));
    ZTEST_CHECK(!zp_open_url("file:///etc/passwd"));
    ZTEST_CHECK(!zp_open_url("https://example.com/has space"));

    std::atomic<unsigned> stack_sum{0};
    ZpThread *t = zp_thread_create(stack_probe_entry, &stack_sum, 0);
    ZTEST_CHECK(t != nullptr);
    zp_thread_join(t);
    ZTEST_CHECK(stack_sum.load(std::memory_order_acquire) == 192u * 191u / 2u);

    zp_shutdown();
    ZTEST_END();
}
