/* Replacements for what the console's runtime library gave the game code. */
#include "engine/zgs_compat.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

#undef printf
#undef puts
#undef rand
#undef srand
#undef strcasecmp

static int game_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("game");
    return channel;
}

/* The game prints whole lines and pieces of lines. A piece is held until its line ends. */
static char line_buffer[1024];
static size_t line_length;

static void emit(const char *text) {
    for (const char *p = text; *p; p++) {
        if (*p == '\n' || line_length == sizeof(line_buffer) - 1) {
            line_buffer[line_length] = '\0';
            zlog_write(game_channel(), ZLOG_INFO, "%s", line_buffer);
            line_length = 0;
            if (*p == '\n')
                continue;
        }
        line_buffer[line_length++] = *p;
    }
}

int zgs_printf(const char *format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    emit(text);
    return length;
}

int zgs_puts(const char *text) {
    emit(text);
    emit("\n");
    return 0;
}

/* The generator of the runtime library the game was linked with: a 64-bit linear
 * congruential generator that returns the upper bits. The game calls it at four places.
 * The exact generator has not been checked against the original program yet. */
static uint64_t rand_state = 1;

int zgs_rand(void) {
    rand_state = rand_state * 6364136223846793005ull + 1;
    return (int)((rand_state >> 32) & 0x7fffffff);
}

void zgs_srand(unsigned int seed) {
    rand_state = seed;
}

int zgs_strcasecmp(const char *left, const char *right) {
    for (;; left++, right++) {
        int a = (unsigned char)*left, b = (unsigned char)*right;
        if (a >= 'A' && a <= 'Z')
            a += 'a' - 'A';
        if (b >= 'A' && b <= 'Z')
            b += 'a' - 'A';
        if (a != b || a == 0)
            return a - b;
    }
}

/* Double arithmetic. The values are made volatile so that the compiler cannot fold the
 * operation across the change of rounding mode. */
#define ZGS_DOUBLE_OP(expression)                                                                                       \
    do {                                                                                                               \
        uint32_t mode = zrt_float_mode_suspend();                                                                      \
        volatile double result = (expression);                                                                         \
        zrt_float_mode_resume(mode);                                                                                   \
        return result;                                                                                                 \
    } while (0)

double zgs_dpadd(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a + b);
}

double zgs_dpsub(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a - b);
}

double zgs_dpmul(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a * b);
}

double zgs_dpdiv(double left, double right) {
    volatile double a = left, b = right;
    ZGS_DOUBLE_OP(a / b);
}

/* Less than zero, zero or greater than zero. A comparison with a not-a-number gives one. */
int zgs_dpcmp(double left, double right) {
    if (left < right)
        return -1;
    if (left == right)
        return 0;
    return 1;
}

float zgs_dptofp(double value) {
    uint32_t mode = zrt_float_mode_suspend();
    volatile float result = (float)value;
    zrt_float_mode_resume(mode);
    return result;
}

double zgs_fptodp(float value) {
    return (double)value;
}

double zgs_litodp(int value) {
    return (double)value;
}

/* Toward zero, saturating at the ends of the integer range. */
int zgs_dptoli(double value) {
    if (value != value)
        return 0;
    if (value >= 2147483647.0)
        return INT32_MAX;
    if (value <= -2147483648.0)
        return INT32_MIN;
    return (int)value;
}
