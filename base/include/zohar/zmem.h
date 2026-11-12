/* Game memory: one address range reserved at process start, a general allocator with
 * lifetime scopes, linear allocators and 32-bit references into the range.
 *
 * Memory is zero when handed out. Freed memory is poisoned in debug and sanitizer
 * builds. The allocator keeps its bookkeeping outside the range, so an allocation
 * has exactly the size asked for and game code that overruns a buffer cannot damage
 * the allocator. All functions may be called from any thread. */
#ifndef ZOHAR_ZMEM_H
#define ZOHAR_ZMEM_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZmemScope ZmemScope;
typedef struct ZmemLinear ZmemLinear;

typedef enum ZmemScopeKind {
    ZMEM_PROCESS = 0,
    ZMEM_SESSION = 1,
    ZMEM_SCENE = 2,
    ZMEM_SCREEN = 3,
    ZMEM_OVERLAY = 4,
    ZMEM_FRAME = 5
} ZmemScopeKind;

#define ZMEM_DEFAULT_RANGE ((size_t)512 << 20)

/* Reserves the range. Called once, at process start, before any other use. The range is asked
 * for at one fixed address, so that it lies at the same place in every run while that address
 * is free, and anywhere the system chooses otherwise. */
int zmem_reserve(size_t range_size);
/* Gives the range back. Every pointer into it becomes invalid. For tests. */
void zmem_release(void);
void *zmem_range_base(void);
size_t zmem_range_size(void);

ZmemScope *zmem_scope_open(ZmemScopeKind kind, const char *name);
void zmem_scope_close(ZmemScope *scope); /* frees everything in it */
/* A logical limit in bytes, 0 for none. Exceeding it is reported as a limit, not refused. */
void zmem_scope_set_limit(ZmemScope *scope, size_t bytes);

/* align is a power of two up to 4096, or 0 for 16. Returns null when the range is full. */
void *zmem_alloc(ZmemScope *scope, size_t size, size_t align, const char *tag);
void zmem_free(void *p); /* optional early free. p is the pointer zmem_alloc returned */

ZmemLinear *zmem_linear_create(ZmemScope *scope, size_t initial, const char *tag);
void *zmem_linear_alloc(ZmemLinear *l, size_t size, size_t align);
size_t zmem_linear_mark(const ZmemLinear *l);
void zmem_linear_reset(ZmemLinear *l, size_t mark); /* everything allocated after the mark is gone */

/* The allocation that p lies in, for any pointer into it. 0 or null when p is in none. */
size_t zmem_block_size(const void *p);
void *zmem_block_base(const void *p);
/* Called for every allocation that is freed, before its memory is reused. */
void zmem_set_free_hook(void (*hook)(void *base, size_t size));

/* Figures for the inspector. */
typedef struct ZmemScopeInfo {
    const char *name;
    int kind;
    size_t live_bytes, high_water_bytes, limit_bytes;
    uint32_t live_blocks;
} ZmemScopeInfo;
typedef struct ZmemInfo {
    size_t range_bytes, committed_bytes, live_bytes, high_water_bytes;
    uint32_t live_blocks, scope_count;
} ZmemInfo;
void zmem_info(ZmemInfo *out);
/* Fills up to max entries and returns the number of open scopes. */
int zmem_scope_list(ZmemScopeInfo *out, int max);

/* 32-bit references into the range. 0 is null. */
typedef uint32_t zref;
zref zref_from_ptr(const void *p); /* asserts that p is null or inside the range */
void *zref_to_ptr(zref r);

ZOHAR_EXTERN_C_END

#endif
