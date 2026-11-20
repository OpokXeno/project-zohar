#include "common.h"
#include "main/se_volume.h"

extern short x2_seVolumeCurveTable[];

/* Volume curve: one point per 4 levels; levels between points are
 * interpolated, levels from SOUND_LEVEL_MAX up give 0. */

int x2_seVolumeCurve(int level) {
    int fraction = level & 3;
    int value;

    if (level < SOUND_LEVEL_MAX && fraction != 0) {
        int point = x2_seVolumeCurveTable[level >> 2];
        int next = x2_seVolumeCurveTable[(level + 4) >> 2];

        value = point + (((next - point) * fraction) >> 2);
    } else {
        value = x2_seVolumeCurveTable[level >> 2];
        if (level >= SOUND_LEVEL_MAX) {
            value = 0;
        }
    }
    return value;
}

/* Starts a ramp toward level, moving by step per seVolumeRampStep call (in the right
 * direction); step 0 jumps there at once and returns the new level, otherwise -1. The
 * level is read back as the stored (8-bit) target. */
int x2_seVolumeRampSet(VolumeRamp *ramp, int level, int step) {
    ramp->target = level;
    if (step == 0) {
        ramp->current = level;
        ramp->step = 0;
        return ramp->target;
    }
    if (ramp->target == ramp->current) {
        return -1;
    }
    if (ramp->target < ramp->current) {
        ramp->step = -step;
    } else {
        ramp->step = step;
    }
    return -1;
}

/* One ramp step: moves current by step and stops at the target (or at the ends of the level
 * range); returns the new level, or -1 when the ramp is not moving. */
int x2_seVolumeRampStep(VolumeRamp *ramp) {
    int step;
    int next_value;

    step = ramp->step;
    if (step != 0) {
        next_value = ramp->current;
        next_value += step;
        if ((step < 0 && next_value < ramp->target) || (step > 0 && next_value > ramp->target) || next_value < 0 ||
            next_value > SOUND_LEVEL_MAX) {
            next_value = ramp->target;
            ramp->step = 0;
        }
        ramp->current = next_value;
        return next_value;
    }
    return -1;
}

short x2_seVolumeCurveTable[36] = {-999, -692, -553, -472, -414, -370, -333, -302, -276, -252, -231, -212,
                                -195, -179, -164, -150, -137, -125, -114, -103, -92,  -83,  -73,  -64,
                                -56,  -48,  -40,  -32,  -25,  -18,  -11,  -5,   0,    0,    0,    0};
