/*
 * OV12 original TU 3: 0x00a024f8..0x00a02510 (1 functions)
 */
#include "common.h"
#include "ov12/rg_get_frame_time.h"

#define RG_SHOWN_PI 3.14159265358979f
#define RG_SHOWN_TWO_PI 6.28318530717959f

float x1_RgShownReached = 1.0f;
int x1_RgShownTick = 1;
unsigned int x1_RgShownSerial = 0;
int x1_RgShownTrack = 0;
int x1_RgShownReplay = 0;

float x1_RgGetFrameTime(void) {
    return RG_FRAME_TIME;
}

float x1_RgShownBetween(float from, float to) {
    if (x1_RgShownReached >= 1.0f) {
        return to;
    }
    return from + (to - from) * x1_RgShownReached;
}

float x1_RgShownBetweenAngle(float from, float to) {
    float difference;

    if (x1_RgShownReached >= 1.0f) {
        return to;
    }
    difference = to - from;
    while (difference > RG_SHOWN_PI) {
        difference -= RG_SHOWN_TWO_PI;
    }
    while (difference < -RG_SHOWN_PI) {
        difference += RG_SHOWN_TWO_PI;
    }
    return from + difference * x1_RgShownReached;
}
