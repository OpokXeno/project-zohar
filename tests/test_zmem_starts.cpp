/* The game's address range is reserved at the start of 100 processes in a row, and a
 * reference into it round-trips in each. The children are this program started again. */
#include "zohar/zmem.h"
#include "zohar/zp.h"
#include "ztest.h"

#include <cstring>
#include <string>

static int child() {
    /* What a session does first: reserve the full range before anything else runs. */
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK)
        return 10;
    ZmemScope *scope = zmem_scope_open(ZMEM_SESSION, "child");
    char *block = static_cast<char *>(zmem_alloc(scope, 1 << 20, 0, "block"));
    if (!block)
        return 11;
    std::memset(block, 0x33, 1 << 20);
    zref reference = zref_from_ptr(block + 12345);
    if (reference == 0 || zref_to_ptr(reference) != block + 12345)
        return 12;
    /* Every address of the range fits a 32-bit reference. */
    if (zmem_range_size() > 0xFFFFFFFFull)
        return 13;
    zmem_scope_close(scope);
    return 42;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--child")
        return child();
    ZTEST_CHECK_EQ(zp_init("zohar-test"), Z_OK);
    const char *args[] = {"--child", nullptr};
    int good = 0;
    for (int i = 0; i < 100; i++) {
        int code = 0;
        if (zp_spawn_self(args, &code) == Z_OK && code == 42)
            good++;
    }
    ZTEST_CHECK_EQ(good, 100);
    zp_shutdown();
    ZTEST_END();
}
