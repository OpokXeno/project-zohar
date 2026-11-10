#include "zohar/zlog.h"
#include "ztest.h"

#include <string>
#include <vector>

namespace {
struct Captured {
    int channel, level;
    std::string text;
};
std::vector<Captured> captured;
void capture_sink(void *, int channel, int level, const char *text) {
    captured.push_back({channel, level, text});
}
int handler_calls = 0;
bool assert_handler(void *, int, const char *, int, const char *) {
    handler_calls++;
    return true;
}
} // namespace

int main() {
    int a = zlog_channel("alpha");
    int b = zlog_channel("beta");
    ZTEST_CHECK(a != b);
    ZTEST_CHECK_EQ(zlog_channel("alpha"), a);
    ZTEST_CHECK_STR(zlog_channel_name(b), "beta");

    int sink = zlog_add_sink(capture_sink, nullptr);
    zlog_write(a, ZLOG_DEBUG, "hidden %d", 1); /* below the default level */
    ZTEST_CHECK_EQ(captured.size(), 0);
    zlog_write(a, ZLOG_INFO, "shown %d %s", 2, "x");
    ZTEST_CHECK_EQ(captured.size(), 1);
    ZTEST_CHECK_STR(captured[0].text.c_str(), "shown 2 x");
    ZTEST_CHECK_EQ(captured[0].channel, a);

    zlog_set_level(a, ZLOG_TRACE);
    zlog_write(a, ZLOG_TRACE, "now");
    ZTEST_CHECK_EQ(captured.size(), 2);
    zlog_set_level(b, ZLOG_OFF);
    zlog_write(b, ZLOG_ERROR, "never");
    ZTEST_CHECK_EQ(captured.size(), 2);

    /* A long message goes through the heap path intact. */
    std::string big(2000, 'q');
    zlog_write(a, ZLOG_INFO, "%s", big.c_str());
    ZTEST_CHECK_EQ(captured.back().text.size(), 2000);

    zlog_remove_sink(sink);
    zlog_write(a, ZLOG_ERROR, "after removal");
    ZTEST_CHECK_EQ(captured.size(), 3);

    /* Assertions: limits and original bugs are counted and do not abort. */
    zdbg_set_assert_handler(assert_handler, nullptr);
    ZTEST_CHECK(ZDBG_LIMIT(3, 5));
    ZTEST_CHECK(!ZDBG_LIMIT(7, 5));
    ZDBG_ORIGINAL_BUG("test-bug");
    ZDBG_ASSERT(1 == 2); /* handled by the handler, so it returns */
    ZTEST_CHECK_EQ(handler_calls, 3);
    ZTEST_CHECK_EQ(zdbg_assert_count(ZDBG_KIND_LIMIT), 1);
    ZTEST_CHECK_EQ(zdbg_assert_count(ZDBG_KIND_ORIGINAL_BUG), 1);
    ZTEST_CHECK_EQ(zdbg_assert_count(ZDBG_KIND_INVARIANT), 1);
    ZTEST_END();
}
