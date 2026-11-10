#ifndef DEBUG_BREAK_H
#define DEBUG_BREAK_H

#include "zohar/zlog.h"

/*
 * The original assert macros end in a debugger trap that falls through when the
 * debugger resumes. Here the trap is reported through the base, which counts it and
 * lets a debug handler stop on it, and execution falls through as before.
 */
#define DEBUG_BREAK() zdbg_assert_fail(ZDBG_KIND_ORIGINAL_BUG, __FILE__, __LINE__, "debug trap of the original")

#endif
