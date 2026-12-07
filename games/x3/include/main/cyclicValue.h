/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_CYCLICVALUE_H
#define INCLUDE_MAIN_CYCLICVALUE_H

/* Step *cyclicValue by a signed amount within [minimum, maximum], wrapping at the ends (defined in
 * src/main/cyclicValue.c). */
void x3_cyclicValueStepUp(int *cyclicValue, int increment, int minimum, int maximum);
void x3_cyclicValueStepDown(int *cyclicValue, int decrement, int minimum, int maximum);

#endif /* INCLUDE_MAIN_CYCLICVALUE_H */
