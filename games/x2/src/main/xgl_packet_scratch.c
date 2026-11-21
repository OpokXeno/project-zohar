#include "common.h"
#include "shared.h"
#include "main/xgl_packet_scratch.h"

/*
 * Two integer helpers. The original file also built a batch of drawing registers in scratch memory and added it to
 * the frame's packet: nothing called that part, and it is not carried over.
 */

/* Caps value at upper, then raises it to lower. */
int x2_xglClampInt(int value, int lower, int upper) {
    int clamped = value;

    if (upper < value) {
        clamped = upper;
    }
    return (clamped < lower) ? lower : clamped;
}

/* Wraps value once into lower..upper: one period (upper - lower + 1) down when above upper, one up when below lower. */
int x2_xglWrapIntRange(int value, int lower, int upper) {
    int period = upper - lower + 1;

    if (upper < value) {
        value -= period;
    }
    if (value < lower) {
        value += period;
    }
    return value;
}
