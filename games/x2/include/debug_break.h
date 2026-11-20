#ifndef DEBUG_BREAK_H
#define DEBUG_BREAK_H

#include "x2_original_defect.h"

/*
 * The original assert macros end in a debugger trap that falls through when the
 * debugger resumes. Here the trap is reported through the base, which counts it and
 * lets a debug handler stop on it, and execution falls through as before.
 */
#define DEBUG_BREAK() X2_ORIGINAL_DEFECT(B1, "debug trap of the original")

#endif
