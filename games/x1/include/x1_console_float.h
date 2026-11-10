/*
 * Scalar float operations with the results of the console's floating-point unit, for the
 * game sites where an IEEE result differs in a way the game depends on (decision 014,
 * point 5). The console's unit has no infinity and no NaN: a division by zero gives the
 * largest finite magnitude with the sign of the quotient, also for 0 / 0.
 */
#ifndef X1_CONSOLE_FLOAT_H
#define X1_CONSOLE_FLOAT_H

#include <float.h>
#include <math.h>

/* a / b. A zero divisor gives FLT_MAX with the exclusive-or of the two signs, and a quotient
 * beyond the float range is clamped to it. */
static inline float x1_console_div(float a, float b) {
    float quotient;

    if (b == 0.0f) {
        return (signbit(a) != signbit(b)) ? -FLT_MAX : FLT_MAX;
    }
    quotient = a / b;
    if (quotient > FLT_MAX) {
        return FLT_MAX;
    }
    if (quotient < -FLT_MAX) {
        return -FLT_MAX;
    }
    return quotient;
}

#endif /* X1_CONSOLE_FLOAT_H */
