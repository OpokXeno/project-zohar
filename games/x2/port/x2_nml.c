/* Frame memory of the model library, see x2_nml.h. */
#include "x2_nml.h"

#include "zohar/zmem.h"

#include <string.h>

#define FRAME_FIRST_PIECE ((size_t)1 << 20)

static ZmemScope *scope;
static ZmemLinear *frames[2];
static size_t used[2];
static int current;
static unsigned int serial;

static ZmemLinear *frame_memory(void) {
    if (!scope) {
        scope = zmem_scope_open(ZMEM_PROCESS, "x2 model library");
        if (!scope)
            return 0;
    }
    if (!frames[current])
        frames[current] = zmem_linear_create(scope, FRAME_FIRST_PIECE, "x2 model frame records");
    return frames[current];
}

void *x2_nml_frame_alloc(size_t size) {
    ZmemLinear *memory = frame_memory();
    void *block;

    if (!memory)
        return 0;
    if (size == 0)
        size = 16;
    block = zmem_linear_alloc(memory, size, 16);
    if (block)
        used[current] += size;
    return block;
}

void *x2_nml_frame_copy(const void *data, size_t size) {
    void *block = x2_nml_frame_alloc(size);

    if (block)
        memcpy(block, data, size);
    return block;
}

void x2_nml_frame_flip(void) {
    serial++;
    current ^= 1;
    if (frames[current])
        zmem_linear_reset(frames[current], 0);
    used[current] = 0;
}

size_t x2_nml_frame_used(void) {
    return used[current];
}

unsigned int x2_nml_frame_serial(void) {
    return serial;
}
