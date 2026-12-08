#include "common.h"
#include "main/padTests.h"

/* Nonzero when every bit of mask is set in the released halfword of a pad record. */
s32 x3_padReleasedAll(const PadRecord *pad, s32 mask) {
    return (~pad->released & mask) == 0;
}

/* Nonzero when every bit of mask is set in the repeated halfword of a pad record. */
s32 x3_padRepeatedAll(const PadRecord *pad, s32 mask) {
    return (~pad->repeated & mask) == 0;
}

/* Nonzero when every bit of mask is set in the directionPressed halfword of a pad record. */
s32 x3_padDirectionPressedAll(const PadRecord *pad, s32 mask) {
    return (~pad->directionPressed & mask) == 0;
}

/* Nonzero when every bit of mask is set in the directionHeld halfword of a pad record. */
s32 x3_padDirectionHeldAll(const PadRecord *pad, s32 mask) {
    return (~pad->directionHeld & mask) == 0;
}
