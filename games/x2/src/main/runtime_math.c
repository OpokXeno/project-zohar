#include "common.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "main/get.h"
#include "main/runtime_math.h"
#include "shared.h"

/* Script native "atan": two centi-unit arguments, atan2f of them scaled by 10000. */

int x2_mathAtan(SbThread *context) {
    float centiScale;
    float y;
    int x;

    if (x2_VM_PLUGIN_CNT_GET(context) != 2) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    centiScale = 100.0f;
    y = (float)x2_vmArgGet(context, 1) / centiScale;
    x = x2_vmArgGet(context, 2);
    return (int)(atan2f(y, (float)x / centiScale) * 10000.0f);
}

/* Script native "math.sin": one argument in centi-degrees; returns sin(angle) * 10000 (float literal). */
int x2_mathSin(SbThread *context) {
    int angle_centideg;

    if (x2_VM_PLUGIN_CNT_GET(context) != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    angle_centideg = x2_vmArgGet(context, 1);
    return (int)(sinf((((float)angle_centideg / 100.0f) / 180.0f) * 3.14159274f) * 10000.0f);
}

/* Script native "math.cos": one argument in centi-degrees; returns cos(angle) * 10000 (float literal). */
int x2_mathCos(SbThread *context) {
    int angle_centideg;

    if (x2_VM_PLUGIN_CNT_GET(context) != 1) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    angle_centideg = x2_vmArgGet(context, 1);
    return (int)(cosf((((float)angle_centideg / 100.0f) / 180.0f) * 3.14159274f) * 10000.0f);
}

/* Script native "math.random": two arguments, min and max, passed to Get_Rnd. */
int x2_mathRandom(SbThread *context) {
    int min;
    int max;

    if (x2_VM_PLUGIN_CNT_GET(context) != 2) {
        x2_sbSlotJumpRequest(context, 2);
        return 0;
    }
    min = x2_vmArgGet(context, 1);
    max = x2_vmArgGet(context, 2);
    return x2_Get_Rnd(min, max);
}

/* Native table: (name, function) pairs, then a null entry. Passed to sbNativeOwnerAdd by mathRegisterNatives; its names
 * come before "math" in .sdata. */
SbNativeMethod x2_mathNativeTable[5] = {
    {"atan", x2_mathAtan}, {"sin", x2_mathSin}, {"cos", x2_mathCos}, {"random", x2_mathRandom}, {0, 0},
};

/* Registers the math native table mathNativeTable (atan, sin, cos, random) under the module name "math". */
void x2_mathRegisterNatives(void) {
    x2_sbNativeOwnerAdd("math", x2_mathNativeTable);
}
