#include "common.h"

#include "shared.h"

/* Axis tolerance: a position within this distance of its limit counts as arrived. */
#define AXIS_LIMIT_EPSILON 0.001f

/* Clamps an RGB triple to 0..255 and stores it as the three floats of a tint vector (the body of njPlaneSetTint). */
void x3_njPlaneTintVectorSet(f32 *tint, s32 red, s32 green, s32 blue) {
    if (red > 255) {
        red = 255;
    } else if (red < 0) {
        red = 0;
    }
    if (green > 255) {
        green = 255;
    } else if (green < 0) {
        green = 0;
    }
    if (blue > 255) {
        blue = 255;
    } else if (blue < 0) {
        blue = 0;
    }
    tint[0] = (f32)red;
    tint[1] = (f32)green;
    tint[2] = (f32)blue;
}

/* Same as njPlaneTintVectorSet with a fourth float: the alpha is clamped to 0..128 instead of 0..255. */
void x3_njPlaneTintVectorSetRgba(f32 *tint, s32 red, s32 green, s32 blue, s32 alpha) {
    if (red > 255) {
        red = 255;
    } else if (red < 0) {
        red = 0;
    }
    if (green > 255) {
        green = 255;
    } else if (green < 0) {
        green = 0;
    }
    if (blue > 255) {
        blue = 255;
    } else if (blue < 0) {
        blue = 0;
    }
    if (alpha > 128) {
        alpha = 128;
    } else if (alpha < 0) {
        alpha = 0;
    }
    tint[0] = (f32)red;
    tint[1] = (f32)green;
    tint[2] = (f32)blue;
    tint[3] = (f32)alpha;
}

typedef struct QueueRecord {
    u64 registerValue;
    u64 registerAddress;
} QueueRecord;

/* Copies three 64-bit values into gifPairsOut[0..2] through a staging array; kept: the staging order decides the
 * emitted stores. */
void x3_gifPairsWriteStaged(QueueRecord *gifPairsOut, u64 firstRegisterWord, u64 secondRegisterWord,
                         u64 lastRegisterWord) {
    QueueRecord stagedGifPairs[3];

    stagedGifPairs[0].registerValue = firstRegisterWord;
    stagedGifPairs[1].registerValue = secondRegisterWord;
    stagedGifPairs[2].registerValue = lastRegisterWord;
    gifPairsOut[0].registerValue = stagedGifPairs[0].registerValue;
    gifPairsOut[1].registerValue = stagedGifPairs[1].registerValue;
    gifPairsOut[2].registerValue = stagedGifPairs[2].registerValue;
}

typedef struct Axis {
    f32 position;
    u8 unmodeled_04[0xC];
    f32 velocity;
    u8 unmodeled_14[0xC];
    f32 limit;
} Axis;

/* Advances an axis by its velocity and stops it on its limit; returns 1 once it has arrived there (or stopped). */
s32 x3_axisStepToLimit(Axis *axis) {
    s32 arrived = 0;
    f32 velocity = axis->velocity;
    f32 position = axis->position + velocity;
    f32 limit;

    axis->position = position;
    if (0.0f < velocity) {
        limit = axis->limit;
        if (limit - AXIS_LIMIT_EPSILON < position) {
            axis->position = limit;
            axis->velocity = 0.0f;
            arrived = 1;
        }
    } else if (velocity < 0.0f) {
        limit = axis->limit;
        if (position < limit + AXIS_LIMIT_EPSILON) {
            axis->position = limit;
            axis->velocity = 0.0f;
            arrived = 1;
        }
    } else {
        axis->velocity = 0.0f;
        arrived = 1;
    }
    return arrived;
}
