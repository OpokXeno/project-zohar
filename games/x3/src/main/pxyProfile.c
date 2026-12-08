#include "common.h"
#include "shared.h"
#include "main/pxyProfile.h"

/* The frame profiler measured named stretches of the frame with a timer of the console and
 * could draw the list with the debug text. The port's own tools measure the frame, so these
 * keep nothing (as Episode II's port). */
void x3_pxyProfileClearEntries(void) {
}

void x3_pxyProfileBegin(const char *name) {
    (void)name;
}

float x3_pxyProfileEnd(const char *name) {
    (void)name;
    return 0.0f;
}

float x3_pxyProfileEndMs(const char *name) {
    (void)name;
    return 0.0f;
}

float x3_pxyProfileGetMs(const char *name) {
    (void)name;
    return 0.0f;
}

float x3_pxyProfileGetMsUnchecked(const char *name) {
    (void)name;
    return 0.0f;
}

void x3_pxyProfileDrawEntries(void) {
}
