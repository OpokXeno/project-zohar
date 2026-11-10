/* Definitions that every file of the game code sees: the types and helpers the scripted
 * passes rely on, the host's C library, and replacements for what the console's runtime
 * library provided. */
#ifndef X1_PORT_H
#define X1_PORT_H

#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The type long had 64 bits on the console. */
typedef int64_t x1_s64;
typedef uint64_t x1_u64;

/* Shifts with the console processor's rule: a 32-bit shift uses the low five bits of the
 * count, so a shift by 32 is a shift by 0. The language leaves such a shift undefined, and
 * some of the game's code depends on what the processor did. */
static inline uint32_t x1_shl32(uint32_t value, unsigned int count) {
    return value << (count & 31);
}
static inline uint32_t x1_shr32(uint32_t value, unsigned int count) {
    return value >> (count & 31);
}

/* A call from the main unit into an overlay. The original called a fixed address and relied
 * on the right overlay being loaded there. The port calls the function by name and checks. */
void x1_overlay_expect(int overlay);
#define X1_OVERLAY_CALL(overlay, function) (x1_overlay_expect(overlay), function)

/* Console output of the game goes to the log. */
int x1_printf(const char *format, ...) __attribute__((format(printf, 1, 2)));
int x1_puts(const char *text);
#define printf x1_printf
#define puts x1_puts

/* The runtime library's random generator, so that sequences match the original. */
int x1_rand(void);
void x1_srand(unsigned int seed);
#define rand x1_rand
#define srand x1_srand

/* Comparison without case, which not every host library has under this name. */
int x1_strcasecmp(const char *left, const char *right);
#define strcasecmp x1_strcasecmp

/* The console had no double precision hardware. Its compiler turned double arithmetic into
 * calls of library helpers, and the recovered code shows those calls. They compute in software
 * with ordinary rounding, independent of the float mode of the processor. */
double x1_dpadd(double left, double right);
double x1_dpsub(double left, double right);
double x1_dpmul(double left, double right);
double x1_dpdiv(double left, double right);
int x1_dpcmp(double left, double right);
float x1_dptofp(double value);
double x1_fptodp(float value);
double x1_litodp(int value);
int x1_dptoli(double value);
#define dpadd(left, right) x1_dpadd(left, right)
#define dpsub(left, right) x1_dpsub(left, right)
#define dpmul(left, right) x1_dpmul(left, right)
#define dpdiv(left, right) x1_dpdiv(left, right)
#define dpcmp(left, right) x1_dpcmp(left, right)
#define dptofp(value) x1_dptofp(value)
#define fptodp(value) x1_fptodp(value)
#define litodp(value) x1_litodp(value)
#define dptoli(value) x1_dptoli(value)

#endif
