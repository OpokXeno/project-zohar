/* Frame memory, pointer check and twin table of the model library. See x1_nml.h. */
#include "x1_nml.h"

#include "zohar/zmem.h"

#include <stdint.h>
#include <string.h>

/* ---- Frame memory ---- */

#define FRAME_FIRST_PIECE ((size_t)1 << 20)

static ZmemScope *sScope;
static ZmemLinear *sFrame[2];
static size_t sUsed[2];
static int sCurrent;

static ZmemLinear *frame_memory(void) {
    if (!sScope) {
        sScope = zmem_scope_open(ZMEM_PROCESS, "x1 model library");
        if (!sScope)
            return NULL;
    }
    if (!sFrame[sCurrent])
        sFrame[sCurrent] = zmem_linear_create(sScope, FRAME_FIRST_PIECE, "x1 model frame records");
    return sFrame[sCurrent];
}

void *x1_nml_frame_alloc(size_t size) {
    ZmemLinear *memory = frame_memory();
    void *block;

    if (!memory)
        return NULL;
    if (size == 0)
        size = 16;
    block = zmem_linear_alloc(memory, size, 16);
    if (block)
        sUsed[sCurrent] += size;
    return block;
}

void *x1_nml_frame_copy(const void *data, size_t size) {
    void *block = x1_nml_frame_alloc(size);

    if (block)
        memcpy(block, data, size);
    return block;
}

void x1_nml_frame_flip(void) {
    sCurrent ^= 1;
    if (sFrame[sCurrent])
        zmem_linear_reset(sFrame[sCurrent], 0);
    sUsed[sCurrent] = 0;
}

size_t x1_nml_frame_used(void) {
    return sUsed[sCurrent];
}

/* ---- Pointer check ---- */

int x1_nml_data_pointer_ok(const void *data) {
    const unsigned char *base = zmem_range_base();
    const unsigned char *bytes = data;
    uintptr_t address = (uintptr_t)data;

    if (!data || !base)
        return 0;
    if ((uintptr_t)bytes < (uintptr_t)base || (uintptr_t)bytes - (uintptr_t)base >= zmem_range_size())
        return 0;
    return (address & 0xf) == 0;
}

/* ---- Twin table ---- */

/* Open addressing with linear probing. A removed entry leaves a marker so that the
 * entries behind it stay reachable. */
#define TWIN_SLOTS 4096

typedef struct TwinEntry {
    const void *game_data; /* null: never used */
    void *twin;            /* null: removed */
} TwinEntry;

static TwinEntry sTwins[TWIN_SLOTS];

static unsigned twin_hash(const void *game_data) {
    uintptr_t address = (uintptr_t)game_data >> 4;

    return (unsigned)((address * (uintptr_t)0x9E3779B97F4A7C15ull) >> 20) & (TWIN_SLOTS - 1);
}

int x1_nml_twin_set(const void *game_data, void *twin) {
    unsigned slot;
    unsigned probe;
    int free_slot = -1;

    if (!game_data)
        return -1;
    if (!twin) {
        x1_nml_twin_remove(game_data);
        return 0;
    }
    slot = twin_hash(game_data);
    for (probe = 0; probe < TWIN_SLOTS; probe++) {
        TwinEntry *entry = &sTwins[(slot + probe) & (TWIN_SLOTS - 1)];

        if (entry->game_data == game_data) {
            entry->twin = twin;
            return 0;
        }
        if (!entry->twin && free_slot < 0)
            free_slot = (int)((slot + probe) & (TWIN_SLOTS - 1));
        if (!entry->game_data)
            break;
    }
    if (free_slot < 0)
        return -1;
    sTwins[free_slot].game_data = game_data;
    sTwins[free_slot].twin = twin;
    return 0;
}

void x1_nml_twin_remove(const void *game_data) {
    unsigned slot = twin_hash(game_data);
    unsigned probe;

    for (probe = 0; probe < TWIN_SLOTS; probe++) {
        TwinEntry *entry = &sTwins[(slot + probe) & (TWIN_SLOTS - 1)];

        if (!entry->game_data)
            return;
        if (entry->game_data == game_data) {
            entry->twin = NULL;
            return;
        }
    }
}

void *x1_nml_twin_get(const void *game_data) {
    unsigned slot;
    unsigned probe;

    if (!game_data)
        return NULL;
    slot = twin_hash(game_data);
    for (probe = 0; probe < TWIN_SLOTS; probe++) {
        const TwinEntry *entry = &sTwins[(slot + probe) & (TWIN_SLOTS - 1)];

        if (!entry->game_data)
            return NULL;
        if (entry->game_data == game_data)
            return entry->twin;
    }
    return NULL;
}
