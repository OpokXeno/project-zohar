/* The scope of the script machine's memory and the guards on its references. */
#include "x1_script_mem.h"

#include "x1_detectors.h"

#include "zohar/zdbg_problems.h"
#include "zohar/zlog.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The first piece of the script heap. The original heap had 256 KiB for records with
 * 4-byte pointers. The allocator adds pieces when this one is full. */
#define SCRIPT_HEAP_FIRST_PIECE ((size_t)1 << 20)

/* Handles for peers outside the range. The table of cells is one allocation of the range. */
#define PEER_HANDLE_COUNT 1024
#define PEER_HANDLE_TAG 0x52454550u /* marks a cell that is in use */

typedef struct PeerCell {
    zref class_word; /* always 0: a handle is an instance of no class */
    uint32_t tag;
} PeerCell;

/* Addresses outside the range that were reported once by x1_script_record_ref. */
#define REPORTED_RECORD_COUNT 64

static ZmemScope *sScope;
static ZmemLinear *sHeap;
static PeerCell *sPeerCells;
static void *sPeerRecords[PEER_HANDLE_COUNT];
static const void *sReportedRecords[REPORTED_RECORD_COUNT];
static int sReportedRecordCount;

static int sTraceEnabled;
static unsigned int sTraceTotal;
static unsigned int sTraceFrame;
static X1ScriptTraceEntry sTrace[X1_SCRIPT_TRACE_SIZE];
static unsigned int sFaultCount;
static char sLastFault[256];

ZmemScope *x1_script_scope(void) {
    if (!sScope)
        sScope = zmem_scope_open(ZMEM_SESSION, "x1 script machine");
    return sScope;
}

void x1_script_mem_close(void) {
    if (sScope) {
        zmem_scope_close(sScope);
        sScope = 0;
        sHeap = 0;
        sPeerCells = 0;
        memset(sPeerRecords, 0, sizeof(sPeerRecords));
        sReportedRecordCount = 0;
    }
}

ZmemLinear *x1_script_heap(void) {
    if (!sHeap)
        sHeap = zmem_linear_create(x1_script_scope(), SCRIPT_HEAP_FIRST_PIECE, "x1 script heap");
    return sHeap;
}

size_t x1_script_heap_used(void) {
    return sHeap ? zmem_linear_mark(sHeap) : 0;
}

void *x1_script_image_alloc(size_t size, const char *tag) {
    return zmem_alloc(x1_script_scope(), size, 16, tag ? tag : "x1 script image");
}

void x1_script_image_free(void *image) {
    if (image)
        zmem_free(image);
}

/* Counts a fault, keeps its text and writes it in the log. A fault is caught by a guard of the
 * port: it is not a defect of the original met (x1_original_defect.h), which is reported apart. */
static void note_fault(const char *format, va_list arguments) {
    vsnprintf(sLastFault, sizeof(sLastFault), format, arguments);
    sFaultCount++;
    zlog_write(zlog_channel("x1.script"), ZLOG_WARN, "script fault: %s", sLastFault);
}

void x1_script_fault(const char *format, ...) {
    va_list arguments;

    va_start(arguments, format);
    note_fault(format, arguments);
    va_end(arguments);
    x1_detect_script_guard(sLastFault);
}

void x1_script_stopped(const char *format, ...) {
    va_list arguments;

    va_start(arguments, format);
    note_fault(format, arguments);
    va_end(arguments);
    zdbg_report_script_stopped("%s", sLastFault);
}

unsigned int x1_script_fault_count(void) {
    return sFaultCount;
}

const char *x1_script_last_fault(void) {
    return sLastFault;
}

int x1_script_in_range(const void *pointer) {
    const unsigned char *base = zmem_range_base();
    const unsigned char *byte = pointer;

    return base != 0 && byte >= base && byte < base + zmem_range_size();
}

/* True when the size bytes at pointer lie in one live allocation. */
static int in_live_block(const void *pointer, size_t size) {
    const unsigned char *block = zmem_block_base(pointer);
    const unsigned char *byte = pointer;
    size_t block_size;

    if (!block)
        return 0;
    block_size = zmem_block_size(pointer);
    return (size_t)(byte - block) <= block_size && size <= block_size - (size_t)(byte - block);
}

int x1_script_ptr_ok(const void *pointer, size_t size) {
    return pointer != 0 && x1_script_in_range(pointer) && in_live_block(pointer, size);
}

int x1_script_ref_check(zref reference, size_t size, void **pointer) {
    size_t range = zmem_range_size();
    void *address;

    *pointer = 0;
    if (reference == 0)
        return X1_SCRIPT_REF_NULL;
    if (reference >= range || size > range - reference)
        return X1_SCRIPT_REF_OUTSIDE;
    address = zref_to_ptr(reference);
    if (!in_live_block(address, size))
        return X1_SCRIPT_REF_DEAD;
    *pointer = address;
    return X1_SCRIPT_REF_OK;
}

const char *x1_script_ref_text(int status) {
    switch (status) {
    case X1_SCRIPT_REF_OK: return "is valid";
    case X1_SCRIPT_REF_NULL: return "is null";
    case X1_SCRIPT_REF_OUTSIDE: return "lies outside the game range";
    default: return "does not lie in live memory";
    }
}

void *x1_script_ref(zref reference, size_t size) {
    void *pointer;
    int status = x1_script_ref_check(reference, size, &pointer);

    if (status != X1_SCRIPT_REF_OK)
        x1_script_fault("script reference 0x%08x %s", (unsigned int)reference, x1_script_ref_text(status));
    return pointer;
}

void *x1_script_record_alloc(size_t size, const char *tag) {
    void *record = zmem_alloc(x1_script_scope(), size, 16, tag ? tag : "x1 script record");

    if (record)
        memset(record, 0, size);
    return record;
}

zref x1_script_record_ref(const void *record, const char *what) {
    if (record == 0)
        return 0;
    if (x1_script_in_range(record))
        return zref_from_ptr(record);
    for (int i = 0; i < sReportedRecordCount; i++) {
        if (sReportedRecords[i] == record)
            return 0;
    }
    if (sReportedRecordCount < REPORTED_RECORD_COUNT)
        sReportedRecords[sReportedRecordCount++] = record;
    x1_script_fault("%s lies outside the game range, so a script cannot refer to it",
                    what ? what : "an engine record");
    return 0;
}

static int peer_index(zref reference) {
    const unsigned char *base = zmem_range_base();
    const unsigned char *cells = (const unsigned char *)sPeerCells;
    size_t offset;

    if (!sPeerCells || !base)
        return -1;
    if (base + reference < cells)
        return -1;
    offset = (size_t)(base + reference - cells);
    if (offset >= PEER_HANDLE_COUNT * sizeof(PeerCell) || offset % sizeof(PeerCell) != 0)
        return -1;
    return (int)(offset / sizeof(PeerCell));
}

zref x1_script_peer_register(void *record) {
    int free_index = -1;

    if (record == 0)
        return 0;
    if (!sPeerCells) {
        sPeerCells = zmem_alloc(x1_script_scope(), PEER_HANDLE_COUNT * sizeof(PeerCell), 16, "x1 script peer handles");
        if (!sPeerCells)
            return 0;
        memset(sPeerCells, 0, PEER_HANDLE_COUNT * sizeof(PeerCell));
    }
    for (int i = 0; i < PEER_HANDLE_COUNT; i++) {
        if (sPeerRecords[i] == record)
            return zref_from_ptr(&sPeerCells[i]);
        if (sPeerRecords[i] == 0 && free_index < 0)
            free_index = i;
    }
    if (free_index < 0) {
        x1_script_fault("the table of %d peer handles is full", PEER_HANDLE_COUNT);
        return 0;
    }
    sPeerRecords[free_index] = record;
    sPeerCells[free_index].class_word = 0;
    sPeerCells[free_index].tag = PEER_HANDLE_TAG;
    return zref_from_ptr(&sPeerCells[free_index]);
}

void x1_script_peer_forget(void *record) {
    if (record == 0 || !sPeerCells)
        return;
    for (int i = 0; i < PEER_HANDLE_COUNT; i++) {
        if (sPeerRecords[i] == record) {
            sPeerRecords[i] = 0;
            sPeerCells[i].tag = 0;
        }
    }
}

void x1_script_peer_clear(void) {
    if (!sPeerCells)
        return;
    memset(sPeerRecords, 0, sizeof(sPeerRecords));
    memset(sPeerCells, 0, PEER_HANDLE_COUNT * sizeof(PeerCell));
}

void *x1_script_peer(zref reference) {
    int index;

    if (reference == 0)
        return 0;
    index = peer_index(reference);
    if (index >= 0) {
        if (sPeerRecords[index] == 0)
            x1_script_fault("peer reference 0x%08x names a handle that was forgotten", (unsigned int)reference);
        return sPeerRecords[index];
    }
    return x1_script_ref(reference, 1);
}

zref x1_script_peer_ref(void *record) {
    if (record == 0)
        return 0;
    if (x1_script_in_range(record))
        return zref_from_ptr(record);
    return x1_script_peer_register(record);
}

void x1_script_trace_enable(int enabled) {
    sTraceEnabled = enabled != 0;
}

int x1_script_trace_enabled(void) {
    return sTraceEnabled;
}

void x1_script_trace_clear(void) {
    sTraceTotal = 0;
    memset(sTrace, 0, sizeof(sTrace));
}

void x1_script_trace_frame(unsigned int frame) {
    sTraceFrame = frame;
}

X1ScriptTraceEntry *x1_script_trace_add(void) {
    X1ScriptTraceEntry *entry = &sTrace[sTraceTotal % X1_SCRIPT_TRACE_SIZE];

    memset(entry, 0, sizeof(*entry));
    entry->serial = sTraceTotal++;
    entry->frame = sTraceFrame;
    return entry;
}

unsigned int x1_script_trace_total(void) {
    return sTraceTotal;
}

const X1ScriptTraceEntry *x1_script_trace_get(unsigned int serial) {
    if (serial >= sTraceTotal || sTraceTotal - serial > X1_SCRIPT_TRACE_SIZE)
        return 0;
    return &sTrace[serial % X1_SCRIPT_TRACE_SIZE];
}

int x1_script_trace_format(const X1ScriptTraceEntry *entry, char *text, size_t size) {
    return snprintf(text, size, "%s.%s(%s)%s", entry->class_name, entry->method_name, entry->text,
                    entry->bound ? "" : " [no function]");
}
