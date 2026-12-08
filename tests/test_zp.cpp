#include "zohar/zp.h"
#include "ztest.h"

#include <cstdio>
#include <cstdlib>
#include <string>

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

    ZpEvent event;
    while (zp_poll_event(&event)) {
    }
    zp_shutdown();
    ZTEST_END();
}
