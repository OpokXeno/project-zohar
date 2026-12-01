/* The few POSIX calls the tests make, with the same behavior on Windows.
 *
 * The Microsoft runtime has no mkdir(path, mode) in <sys/stat.h>; its _mkdir is in <direct.h> and
 * takes no mode. A test that makes a folder calls ztest_mkdir. Environment variables are in
 * ztest.h (ztest_setenv, ztest_unsetenv). */
#ifndef ZOHAR_ZTEST_POSIX_H
#define ZOHAR_ZTEST_POSIX_H

#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
#include <direct.h>
#endif

/* Makes one folder; returns 0 on success, like mkdir. An existing folder is an error, as with mkdir. */
static inline int ztest_mkdir(const char *path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

#endif
