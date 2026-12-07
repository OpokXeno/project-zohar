#include "common.h"
#include "main/cyclicValue.h"

/* Adds increment to *cyclicValue within [minimum, maximum]. Past maximum it stops at maximum, or
   wraps to minimum when it already sat on maximum; below minimum the mirror rule applies. */
void x3_cyclicValueStepUp(int *cyclicValue, int increment, int minimum, int maximum) {
    int valueBeforeStep;
    int valueAfterStep;
    int steppedValue;

    valueBeforeStep = *cyclicValue;
    valueAfterStep = valueBeforeStep + increment;
    if (maximum < valueAfterStep) {
        steppedValue = (valueBeforeStep == maximum) ? minimum : maximum;
    } else if (valueAfterStep < minimum) {
        steppedValue = (valueBeforeStep == minimum) ? maximum : minimum;
    } else {
        steppedValue = valueAfterStep;
    }
    *cyclicValue = steppedValue;
}

/* Subtracts decrement from *cyclicValue, with the same wrap rule as cyclicValueStepUp. */
void x3_cyclicValueStepDown(int *cyclicValue, int decrement, int minimum, int maximum) {
    int valueBeforeStep;
    int valueAfterStep;
    int steppedValue;

    valueBeforeStep = *cyclicValue;
    valueAfterStep = valueBeforeStep - decrement;
    if (maximum < valueAfterStep) {
        steppedValue = (valueBeforeStep == maximum) ? minimum : maximum;
    } else if (valueAfterStep < minimum) {
        steppedValue = (valueBeforeStep == minimum) ? maximum : minimum;
    } else {
        steppedValue = valueAfterStep;
    }
    *cyclicValue = steppedValue;
}

typedef float f32;

/* Float form of cyclicValueStepUp with the same wrap rule (no caller): a step past maximum stops at maximum (or wraps
   to minimum when it already sat on maximum), and below minimum the mirror rule applies. */
void x3_cyclicValueStepUpFloat(f32 *cyclicValue, f32 increment, f32 minimum, f32 maximum) {
    f32 valueBeforeStep;
    f32 valueAfterStep;
    f32 boundary;
    f32 steppedValue;

    boundary = maximum;
    valueBeforeStep = *cyclicValue;
    valueAfterStep = valueBeforeStep + increment;
    steppedValue = minimum;
    if (boundary < valueAfterStep) {
        if (valueBeforeStep != boundary) {
            steppedValue = boundary;
        }
        *cyclicValue = steppedValue;
        return;
    }
    if (valueAfterStep < minimum) {
        if (valueBeforeStep != minimum) {
            boundary = minimum;
        }
        *cyclicValue = boundary;
        return;
    }
    *cyclicValue = valueAfterStep;
}