/* What the game code of every game sees in place of the console's runtime library: the
 * host's C library, the helpers the scripted source passes rely on, and replacements for the
 * functions whose results the games depend on. A game's forced header includes this file. */
#ifndef ZGS_COMPAT_H
#define ZGS_COMPAT_H

#include "engine/zgs_console_float.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Shifts with the console processor's rule: a 32-bit shift uses the low five bits of the
 * count, so a shift by 32 is a shift by 0. The language leaves such a shift undefined, and
 * some of the game code depends on what the processor did. */
static inline uint32_t zgs_shl32(uint32_t value, unsigned int count) {
    return value << (count & 31);
}
static inline uint32_t zgs_shr32(uint32_t value, unsigned int count) {
    return value >> (count & 31);
}

/* Console output of the game goes to the log. */
int zgs_printf(const char *format, ...) __attribute__((format(__printf__, 1, 2)));
int zgs_puts(const char *text);
#define printf zgs_printf
#define puts zgs_puts

/* The runtime library's random generator, so that sequences match the original. */
int zgs_rand(void);
void zgs_srand(unsigned int seed);
#define rand zgs_rand
#define srand zgs_srand

/* Comparison without case, which not every host library has under this name. */
int zgs_strcasecmp(const char *left, const char *right);
#define strcasecmp zgs_strcasecmp

/* Legacy BSD copy (src, dst, len) with overlap safety; Windows UCRT does not provide it. */
static inline void zgs_bcopy(const void *src, void *dst, size_t n) {
    if (n != 0)
        memmove(dst, src, n);
}
#undef bcopy
#define bcopy zgs_bcopy

/* The reentrant tokenizer: Windows has it as strtok_s, with the same arguments. */
#ifdef _WIN32
#define strtok_r strtok_s
#endif

/* The console had no double precision hardware. Its compiler turned double arithmetic into
 * calls of library helpers, and the game code shows those calls. They compute in software
 * with ordinary rounding, independent of the float mode of the processor. */
double zgs_dpadd(double left, double right);
double zgs_dpsub(double left, double right);
double zgs_dpmul(double left, double right);
double zgs_dpdiv(double left, double right);
int zgs_dpcmp(double left, double right);
float zgs_dptofp(double value);
double zgs_fptodp(float value);
double zgs_litodp(int value);
int zgs_dptoli(double value);
/* The same for a whole expression, with the operators of the language: the value of an
 * expression in double precision, computed as that library did, and that value as a float. Every
 * operation inside is one of the library's, so arithmetic on floats, which the float unit did,
 * stands before the expression. Only for expressions whose calls are functions of the C library.
 *
 *     total = ZGS_DOUBLE(total + price / 10.0 * damage);
 *     step = ZGS_DOUBLE_TO_FLOAT(speed * 0.1);
 */
#define ZGS_DOUBLE(expression)                                                                                         \
    __extension__({                                                                                                    \
        _Pragma("STDC FENV_ACCESS ON") uint32_t zgs_mode_ = zrt_float_mode_suspend();                                  \
        double zgs_value_ = (expression);                                                                              \
        zrt_float_mode_resume(zgs_mode_);                                                                              \
        zgs_value_;                                                                                                    \
    })
#define ZGS_DOUBLE_TO_FLOAT(expression)                                                                                \
    __extension__({                                                                                                    \
        _Pragma("STDC FENV_ACCESS ON") uint32_t zgs_mode_ = zrt_float_mode_suspend();                                  \
        float zgs_value_ = (float)(expression);                                                                        \
        zrt_float_mode_resume(zgs_mode_);                                                                              \
        zgs_console_number(zgs_value_);                                                                                \
    })
#define dpadd(left, right) zgs_dpadd(left, right)
#define dpsub(left, right) zgs_dpsub(left, right)
#define dpmul(left, right) zgs_dpmul(left, right)
#define dpdiv(left, right) zgs_dpdiv(left, right)
#define dpcmp(left, right) zgs_dpcmp(left, right)
#define dptofp(value) zgs_dptofp(value)
#define fptodp(value) zgs_fptodp(value)
#define litodp(value) zgs_litodp(value)
#define dptoli(value) zgs_dptoli(value)

#endif
