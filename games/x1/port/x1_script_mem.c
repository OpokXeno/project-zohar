/* The scope of the script machine's memory and the guards on its references. */
#include "x1_script_mem.h"

#include "zohar/zlog.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

/* The first piece of the script heap. The original heap had 256 KiB for records with
 * 4-byte pointers. The allocator adds pieces when this one is full. */
#define SCRIPT_HEAP_FIRST_PIECE ((size_t)1 << 20)

static ZmemScope *sScope;
static ZmemLinear *sHeap;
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
    }
}

ZmemLinear *x1_script_heap(void) {
    if (!sHeap)
        sHeap = zmem_linear_create(x1_script_scope(), SCRIPT_HEAP_FIRST_PIECE, "x1 script heap");
    return sHeap;
}

void *x1_script_image_alloc(size_t size, const char *tag) {
    return zmem_alloc(x1_script_scope(), size, 16, tag ? tag : "x1 script image");
}

void x1_script_image_free(void *image) {
    if (image)
        zmem_free(image);
}

void x1_script_fault(const char *format, ...) {
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(sLastFault, sizeof(sLastFault), format, arguments);
    va_end(arguments);
    sFaultCount++;
    zdbg_assert_fail(ZDBG_KIND_ORIGINAL_BUG, __FILE__, __LINE__, sLastFault);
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
