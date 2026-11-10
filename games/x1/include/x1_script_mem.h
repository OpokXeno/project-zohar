/* Memory and guards of the script machine.
 *
 * The machine keeps 32-bit references: a reference is a zref, an offset from the base of the
 * game's memory range, and 0 is null. Everything a script can reference therefore has to
 * live in the range. This module owns the scope that the machine's own memory comes from
 * (the script heap and the images of the script volumes) and the checks that turn a
 * reference into a pointer.
 *
 * A reference that fails its check is reported through zdbg_assert_fail as a defect of the
 * original game that triggered, the check returns null, and the interpreter stops the script
 * thread that used it. The process goes on. */
#ifndef X1_SCRIPT_MEM_H
#define X1_SCRIPT_MEM_H

#include "zohar/zmem.h"

#include <stddef.h>

/* The scope of the machine's memory. Opened on first use. */
ZmemScope *x1_script_scope(void);
/* Closes the scope: the heap and every image are gone. The machine has to be initialised
 * again before its next use. */
void x1_script_mem_close(void);

/* The linear allocator behind the script heap (main/xheap.c). Created on first use. */
ZmemLinear *x1_script_heap(void);

/* Memory for the image of a script volume or of another file whose bytes scripts may
 * reference. Null when the range is full. */
void *x1_script_image_alloc(size_t size, const char *tag);
void x1_script_image_free(void *image);

/* Checks a reference that the machine is about to use for size bytes and gives its pointer.
 * The result says what is wrong with it, without a report. */
enum {
    X1_SCRIPT_REF_OK = 0,
    X1_SCRIPT_REF_NULL = 1,    /* the reference is null */
    X1_SCRIPT_REF_OUTSIDE = 2, /* it lies outside the game range */
    X1_SCRIPT_REF_DEAD = 3     /* its bytes do not lie in one live allocation of the range */
};
int x1_script_ref_check(zref reference, size_t size, void **pointer);
/* A few words for a result of x1_script_ref_check, for reports. */
const char *x1_script_ref_text(int status);
/* The pointer of a reference, or null after a report when the check fails. */
void *x1_script_ref(zref reference, size_t size);
/* The same check for a pointer. True when all size bytes lie in one live allocation. */
int x1_script_ptr_ok(const void *pointer, size_t size);
/* True when the pointer lies in the range, without a report. */
int x1_script_in_range(const void *pointer);

/* Reports a defect that a guard caught. The text names what happened. */
void x1_script_fault(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* Number of reports since the start and the text of the last one. */
unsigned int x1_script_fault_count(void);
const char *x1_script_last_fault(void);

#endif
