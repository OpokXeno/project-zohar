#include "common.h"
#include "main/align.h"

extern void x1_overlay99_missing_entry(void);

void x1_YtachiTest(void) {
    x1_overlay99_missing_entry();
}

/*
 * Calls the three axis alignment helpers and x1_overlay99_missing_entry, all with zero
 * arguments.
 */
void x1_dummy_func(void) {
    x1_alignXAxis(0, 0);
    x1_alignYAxis(0, 0);
    x1_alignZAxis(0, 0);
    x1_overlay99_missing_entry();
}
