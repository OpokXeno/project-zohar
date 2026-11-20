#ifndef INCLUDE_MAIN_RUNTIME_MATH_H
#define INCLUDE_MAIN_RUNTIME_MATH_H

#include "ov01/sb_vm.h"

/* Functions of src/main/runtime_math.c that other files call: the natives of the "math" script module, listed in
 * mathNativeTable. */

int x2_mathAtan(SbThread *thread);
int x2_mathSin(SbThread *thread);
int x2_mathCos(SbThread *thread);
int x2_mathRandom(SbThread *thread);

void x2_mathRegisterNatives(void);

#endif /* INCLUDE_MAIN_RUNTIME_MATH_H */
