#include "common.h"
#include "main/align.h"

extern void func_00A0A5F0(void);

void x1_YtachiTest(void) {
    func_00A0A5F0();
}

/*
 * Calls the three axis alignment helpers and func_00A0A5F0, all with zero
 * arguments.
 */
void x1_dummy_func(void) {
    x1_alignXAxis(0, 0);
    x1_alignYAxis(0, 0);
    x1_alignZAxis(0, 0);
    func_00A0A5F0();
}
