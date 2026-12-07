/* The developer's checks of the step layer, see x3_step_audit.h. */
#include "x3_step_audit.h"

#include <stdio.h>
#include <stdlib.h>

#include "zohar/zp.h"

int x3_step_freeze(void) {
    static int freeze = -1;

    if (freeze < 0)
        freeze = getenv("X3_STEP_FREEZE") != 0;
    return freeze;
}

int x3_step_pose(void) {
    static int pose = -1;

    if (pose < 0)
        pose = getenv("X3_STEP_POSE") != 0;
    return pose;
}

static const char *const pose_systems[] = {"camera", "actor",       "player",    "map object",
                                           "effect", "event scene", "interface", "menu",
                                           "effect object"};

void x3_step_pose_mismatch(int system, int index, unsigned long long logic, float reached, float place, float turn) {
    if (!x3_step_pose())
        return;
    fprintf(stderr,
            "step pose: %s %d after logic frame %llu: the form shown at %g of the logic frame is %g in place and %g "
            "in turn from the logic frame's\n",
            pose_systems[system], index, logic, (double)reached, (double)place, (double)turn);
}

void x3_step_pose_count(int system, unsigned int checks) {
    if (x3_step_pose() && checks != 0 && checks % 4096 == 0)
        fprintf(stderr, "step pose: %u checks of the %s\n", checks, pose_systems[system]);
}

void x3_step_test_delay(void) {
    static int ms = -1;

    if (ms < 0) {
        const char *value = getenv("X3_STEP_DELAY_MS");

        ms = value ? atoi(value) : 0;
    }
    if (ms > 0)
        zp_sleep_until_ns(zp_time_ns() + (uint64_t)ms * 1000000ull);
}
