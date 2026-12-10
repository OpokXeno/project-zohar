/* Memory and guards of the script machine.
 *
 * The machine keeps 32-bit references: a reference is a zref, an offset from the base of the
 * game's memory range, and 0 is null. Everything a script can reference therefore has to
 * live in the range. This module owns the scope that the machine's own memory comes from
 * (the script heap and the images of the script volumes) and the checks that turn a
 * reference into a pointer.
 *
 * A reference that fails its check is a fault: it is counted, written in the log and reported
 * as a problem of the port's guards (zdbg_problems.h), the check returns null, and the
 * interpreter stops the script thread that used it. The process goes on.
 *
 * The module also holds two things of the host side of the machine that need no knowledge
 * of the machine's records: the memory and the handles of engine records that scripts
 * reference, and the trace of native calls. */
#ifndef X1_SCRIPT_MEM_H
#define X1_SCRIPT_MEM_H

#include "zohar/zmem.h"

#include <stddef.h>
#include <stdint.h>

/* The scope of the machine's memory. Opened on first use. */
ZmemScope *x1_script_scope(void);
/* Closes the scope: the heap and every image are gone. The machine has to be initialised
 * again before its next use. */
void x1_script_mem_close(void);

/* The linear allocator behind the script heap (main/xheap.c). Created on first use. */
ZmemLinear *x1_script_heap(void);
/* The bytes of the script heap in use, 0 before the heap exists. Does not create it. */
size_t x1_script_heap_used(void);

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

/* Reports a fault that a guard of the port caught where the script goes on (a native that gets
 * no object, a reference that names nothing): the problem "x1.script.guard". The text names what
 * happened. */
void x1_script_fault(const char *format, ...) __attribute__((format(__printf__, 1, 2)));
/* Reports a fault that stopped a script thread: counted as a fault and reported once, as the
 * problem of a script that stopped (zdbg_report_script_stopped). */
void x1_script_stopped(const char *format, ...) __attribute__((format(__printf__, 1, 2)));
/* Number of faults of both kinds since the start and the text of the last one. */
unsigned int x1_script_fault_count(void);
const char *x1_script_last_fault(void);

/*
 * Engine records that scripts reference.
 *
 * A script holds two kinds of references to records of the engine. A native-backed object
 * is an engine record whose first word is the class word of a script class (a window, a
 * menu, an event camera, the play controller, the layout manager, the shared vector):
 * bytecode holds its reference and may read its fields, so the record itself has to lie in
 * the game range. A peer is an engine record that only natives follow (an actor, a map
 * unit, a light record, the stage record): its reference sits in the "peer" field of a
 * script object.
 *
 * x1_script_record_alloc gives zeroed memory in the range for a record or a pool of either
 * kind. It lives until x1_script_mem_close. This is how a module that kept such records as
 * static data makes them referenceable.
 */
void *x1_script_record_alloc(size_t size, const char *tag);
/* The reference of a record for a slot or a field. A record outside the game range has no
 * reference: the call reports it once per address with the given name and gives 0. */
zref x1_script_record_ref(const void *record, const char *what);

/*
 * Handles for peers that stay outside the range. A handle is a small cell in the range that
 * stands for one host record, so that the record has a stable reference without moving.
 * Registering a record twice gives the same handle. Only natives may follow a handle:
 * bytecode that reads through it sees the cell, not the record. 0 when the table is full.
 */
zref x1_script_peer_register(void *record);
void x1_script_peer_forget(void *record);
/* Forgets every handle. Their references become dead. */
void x1_script_peer_clear(void);
/* The record behind a peer reference: the host record of a handle, or the pointer of a
 * reference into live memory of the range. Null for a null reference, and null after a
 * report for a reference that is neither. */
void *x1_script_peer(zref reference);
/* The reference of a peer for the "peer" field of a script object or for a slot: the
 * record's own reference when it lies in the range, else its handle. x1_script_peer gives the
 * record back for both. 0 for null and when the handle table is full. */
zref x1_script_peer_ref(void *record);

/*
 * The trace of native calls: a ring of the last calls with their names and decoded
 * arguments, for tests and for a debug panel. The machine's side (main/script.c) fills an
 * entry per call while the trace is enabled.
 */
#define X1_SCRIPT_TRACE_SIZE 256
#define X1_SCRIPT_TRACE_ARGUMENTS 8

typedef struct X1ScriptTraceEntry {
    unsigned int serial;    /* the number of the call since the trace was cleared, from 0 */
    unsigned int frame;     /* the value of x1_script_trace_frame at the call */
    zref thread;            /* the script thread that called */
    int bound;              /* 0 when no registered table names the native */
    char binding[128];      /* the name that binds the native, "Java_xeno_..." */
    char class_name[48];    /* "xeno/util/Runtime" */
    char method_name[40];   /* "jumpEvent" */
    char descriptor[40];    /* "(I)V" */
    int argument_count;     /* slots, with the receiver of an instance method */
    int32_t arguments[X1_SCRIPT_TRACE_ARGUMENTS]; /* the raw slots */
    char text[160];         /* the arguments decoded by type, strings resolved */
} X1ScriptTraceEntry;

void x1_script_trace_enable(int enabled);
int x1_script_trace_enabled(void);
/* Empties the ring and starts the serial numbers at 0 again. */
void x1_script_trace_clear(void);
/* The frame number that new entries carry. The per-frame update of the machine sets it. */
void x1_script_trace_frame(unsigned int frame);
/* The next entry of the ring, cleared, with its serial and frame set. */
X1ScriptTraceEntry *x1_script_trace_add(void);
/* Calls since the last clear. The ring holds the last X1_SCRIPT_TRACE_SIZE of them. */
unsigned int x1_script_trace_total(void);
/* The entry with this serial, or null when the ring does not hold it any more. */
const X1ScriptTraceEntry *x1_script_trace_get(unsigned int serial);
/* One line for an entry: "xeno/util/Runtime.jumpEvent(1010)", with " [no function]" for a
 * native that is not bound. Returns the length. */
int x1_script_trace_format(const X1ScriptTraceEntry *entry, char *text, size_t size);

#endif
