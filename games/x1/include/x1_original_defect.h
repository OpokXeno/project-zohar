/*
 * Reports of the original game's defects and limits that the port meets at run time.
 *
 * Every report names its entry in games/x1/ORIGINAL_DEFECTS.txt by the entry's id (A1, B5,
 * D1...). The id is a bare word in the call, X1_ORIGINAL_DEFECT(B5, "script: integer division
 * by zero"), so that tools/ci/check_defect_register.py finds every id the code uses and checks
 * it against the register. The text says what was met, in English, for developers.
 *
 * A report is counted by the base as before (zdbg_assert_count) and becomes the problem
 * "original.ID" or "limit.ID" (zdbg_problems.h): a note that a known defect of the original
 * happened and that the port bounds it, which is not a fault of the port.
 */
#ifndef X1_ORIGINAL_DEFECT_H
#define X1_ORIGINAL_DEFECT_H

#include "zohar/zlog.h"

#include <stdio.h>

/* A defect of the original game met (ZDBG_KIND_ORIGINAL_BUG). */
#define X1_ORIGINAL_DEFECT(id, text) x1_original_report(ZDBG_KIND_ORIGINAL_BUG, #id, (text), __FILE__, __LINE__)
/* A limit of the original game passed (ZDBG_KIND_LIMIT). */
#define X1_ORIGINAL_LIMIT(id, text) x1_original_report(ZDBG_KIND_LIMIT, #id, (text), __FILE__, __LINE__)

/* The text of the report starts with the id: "B5: script: integer division by zero". text may
 * be built at run time. */
static inline void x1_original_report(int kind, const char *id, const char *text, const char *file, int line) {
    char message[512];

    snprintf(message, sizeof(message), "%s: %s", id, text ? text : "");
    zdbg_assert_fail(kind, file, line, message);
}

#endif
