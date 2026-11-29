/* Minimal test support: each test file is one executable. */
#ifndef ZOHAR_ZTEST_H
#define ZOHAR_ZTEST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int ztest_failures = 0;
static int ztest_checks = 0;

#define ZTEST_CHECK(condition)                                                                                         \
    do {                                                                                                               \
        ztest_checks++;                                                                                                \
        if (!(condition)) {                                                                                            \
            ztest_failures++;                                                                                          \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

#define ZTEST_CHECK_EQ(a, b)                                                                                           \
    do {                                                                                                               \
        ztest_checks++;                                                                                                \
        long long ztest_a = (long long)(a), ztest_b = (long long)(b);                                                  \
        if (ztest_a != ztest_b) {                                                                                      \
            ztest_failures++;                                                                                          \
            fprintf(stderr, "%s:%d: %s == %s failed: %lld != %lld\n", __FILE__, __LINE__, #a, #b, ztest_a, ztest_b);   \
        }                                                                                                              \
    } while (0)

#define ZTEST_CHECK_STR(a, b)                                                                                          \
    do {                                                                                                               \
        ztest_checks++;                                                                                                \
        if (strcmp((a), (b)) != 0) {                                                                                   \
            ztest_failures++;                                                                                          \
            fprintf(stderr, "%s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b));                                \
        }                                                                                                              \
    } while (0)

/* Sets and removes a variable of the environment, on every system. */
static inline int ztest_setenv(const char *name, const char *value) {
#ifdef _WIN32
    return _putenv_s(name, value);
#else
    return setenv(name, value, 1);
#endif
}
static inline int ztest_unsetenv(const char *name) {
#ifdef _WIN32
    return _putenv_s(name, "");
#else
    return unsetenv(name);
#endif
}

#define ZTEST_END()                                                                                                    \
    do {                                                                                                               \
        printf("%d checks, %d failures\n", ztest_checks, ztest_failures);                                              \
        return ztest_failures == 0 ? 0 : 1;                                                                            \
    } while (0)

#endif
