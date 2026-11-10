/*
 * OV12 original TU 18: 0x00a13200..0x00a13260 (1 functions)
 */
#include "common.h"
#include "ov12/assert_prog.h"
#include "ov12/xrg_exit.h"
#include "ov12/xrg_v_log.h"

const char x1_assertProgSeparatorText[56] = "------------------------------------------------\n";
const char x1_assertProgMessageFormat[32] = "NIS ASSERT (in %s at %d) : %s\n";

/* Prints the assertion failure report (source file, line and expression) and exits with status 1. */
void x1_assert_prog(const char *expression, const char *source_file, int line) {
    x1_XrgOut(x1_assertProgSeparatorText);
    x1_XrgOut(x1_assertProgMessageFormat, source_file, line, expression);
    x1_XrgExit(1);
}
