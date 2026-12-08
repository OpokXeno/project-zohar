/* The game memory of Episode III, see x3_memory.h. */
#include "x3_memory.h"

#include "zohar/zlog.h"
#include "zohar/zmem.h"

/* The scope of the two areas: the whole session. */
static ZmemScope *sScope;
static uint8_t *sWindow;
static uint8_t *sUpper;
/* The scratchpad block, aligned as the console's (the users load quadwords from it). */
static _Alignas(64) uint8_t sScratchpad[X3_MEM_SCRATCHPAD_SIZE];

void x3_memInit(void) {
    if (sScope != 0)
        return;
    sScope = zmem_scope_open(ZMEM_SESSION, "x3 fixed memory");
    sWindow = zmem_alloc(sScope, X3_MEM_WINDOW_SIZE, 4096, "fixed window");
    sUpper = zmem_alloc(sScope, X3_MEM_UPPER_SIZE, 4096, "upper memory");
    if (sWindow == 0 || sUpper == 0)
        zlog_write(zlog_channel("x3"), ZLOG_ERROR, "no game memory for the fixed window and upper memory");
}

uint8_t *x3_memWindow(void) {
    x3_memInit();
    return sWindow;
}

void *x3_memWindowAt(uint32_t originalAddress) {
    if (originalAddress < X3_MEM_WINDOW_ADDRESS || originalAddress >= X3_MEM_WINDOW_END) {
        zlog_write(zlog_channel("x3"), ZLOG_ERROR, "0x%08x is not an address of the fixed window", originalAddress);
        return 0;
    }
    return x3_memWindow() + (originalAddress - X3_MEM_WINDOW_ADDRESS);
}

void *x3_memWindowOffset(uint32_t offset) {
    return x3_memWindowAt(X3_MEM_WINDOW_ADDRESS + offset);
}

uint8_t *x3_memUpper(void) {
    x3_memInit();
    return sUpper;
}

void *x3_memUpperAt(uint32_t originalAddress) {
    if (originalAddress < X3_MEM_UPPER_ADDRESS || originalAddress >= X3_MEM_UPPER_END) {
        zlog_write(zlog_channel("x3"), ZLOG_ERROR, "0x%08x is not an address of upper memory", originalAddress);
        return 0;
    }
    return x3_memUpper() + (originalAddress - X3_MEM_UPPER_ADDRESS);
}

static int inArea(const void *place, const uint8_t *area, uint32_t size) {
    const uintptr_t p = (uintptr_t)place, a = (uintptr_t)area;

    return area != 0 && p >= a && p < a + size;
}

int x3_memInWindow(const void *place) {
    return inArea(place, sWindow, X3_MEM_WINDOW_SIZE);
}

int x3_memInUpper(const void *place) {
    return inArea(place, sUpper, X3_MEM_UPPER_SIZE);
}

size_t x3_memRoomFrom(const void *place) {
    if (x3_memInWindow(place))
        return (size_t)(sWindow + X3_MEM_WINDOW_SIZE - (const uint8_t *)place);
    if (x3_memInUpper(place))
        return (size_t)(sUpper + X3_MEM_UPPER_SIZE - (const uint8_t *)place);
    return 0;
}

uint32_t x3_memOriginalAddress(const void *place) {
    if (x3_memInWindow(place))
        return X3_MEM_WINDOW_ADDRESS + (uint32_t)((const uint8_t *)place - sWindow);
    if (x3_memInUpper(place))
        return X3_MEM_UPPER_ADDRESS + (uint32_t)((const uint8_t *)place - sUpper);
    return 0;
}

uint8_t *x3_memScratchpad(void) {
    return sScratchpad;
}

void *x3_memScratchpadAt(uint32_t offset) {
    if (offset >= X3_MEM_SCRATCHPAD_SIZE) {
        zlog_write(zlog_channel("x3"), ZLOG_ERROR, "0x%x is past the end of the scratchpad", offset);
        return 0;
    }
    return sScratchpad + offset;
}
