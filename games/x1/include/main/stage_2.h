#ifndef INCLUDE_MAIN_STAGE_2_H
#define INCLUDE_MAIN_STAGE_2_H

#include "shared.h"
#include "main/find_native_method.h"
#include "main/jni.h"

/*
 * The float array that Stage.setCFBG hands to the background entries, as they declare it:
 * the header of a script array. The word at +0x08 refers to the elements.
 */
typedef struct StageBackground {
    u8 unmodeled_00[8];
    zref draw_parameter; /* +0x08 */
} StageBackground;

_Static_assert(sizeof(StageBackground) == sizeof(VMArrayHeader), "the header of a script array");

#endif /* INCLUDE_MAIN_STAGE_2_H */
