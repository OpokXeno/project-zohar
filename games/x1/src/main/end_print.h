/*
 * TU-local declarations of main/tu164 (src/main/end_print.c).
 */

#ifndef SRC_MAIN_END_PRINT_H
#define SRC_MAIN_END_PRINT_H

#include "shared.h"
#include "main/end_print.h"

/*
 * PrintFunc: a fixed-capacity queue of deferred print commands appended by
 * endPrintExtFuncPack and drained by PrintFlush. Each entry holds the callback
 * and the record it draws; the queue is terminated by a null func.
 */
typedef struct PrintFuncEntry {
    void (*func)(FontDrawCursor *x1_cursor, void *param);
    void *param;
} PrintFuncEntry;

#endif /* SRC_MAIN_END_PRINT_H */
