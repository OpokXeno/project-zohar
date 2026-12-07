#ifndef INCLUDE_MAIN_PADTESTS_H
#define INCLUDE_MAIN_PADTESTS_H

#include "main/xgl_pad.h"

/* Each test is nonzero when every bit of mask is set in one halfword of the pad record: released, repeated,
 * directionPressed or directionHeld. */
s32 x3_padReleasedAll(const PadRecord *pad, s32 mask);
s32 x3_padRepeatedAll(const PadRecord *pad, s32 mask);
s32 x3_padDirectionPressedAll(const PadRecord *pad, s32 mask);
s32 x3_padDirectionHeldAll(const PadRecord *pad, s32 mask);

#endif /* INCLUDE_MAIN_PADTESTS_H */
