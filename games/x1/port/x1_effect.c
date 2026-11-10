/* Effect files as they are on the disc: the chunk list. See x1_effect.h. */
#include "x1_effect.h"

#include "zohar/zmem.h"

#define CHUNK_HEADER_BYTES sizeof(X1EffectChunk)

static int chunk_inside(const void *file, size_t limit, const unsigned char *place) {
    size_t offset;

    if (limit == 0)
        return 1;
    offset = (size_t)(place - (const unsigned char *)file);
    return offset <= limit && limit - offset >= CHUNK_HEADER_BYTES;
}

const X1EffectChunk *x1_effect_chunk_first(const void *file, size_t limit) {
    if (file == 0 || !chunk_inside(file, limit, file))
        return 0;
    return file;
}

const X1EffectChunk *x1_effect_chunk_next(const void *file, size_t limit, const X1EffectChunk *chunk) {
    const unsigned char *next;

    switch (chunk->kind) {
    case X1_EFFECT_CHUNK_FILE:
    case X1_EFFECT_CHUNK_SKIPPED: next = (const unsigned char *)chunk + CHUNK_HEADER_BYTES; break;
    case X1_EFFECT_CHUNK_CLUT:
    case X1_EFFECT_CHUNK_IMAGE:
    case X1_EFFECT_CHUNK_SCRIPT:
    case X1_EFFECT_CHUNK_MODEL:
    case X1_EFFECT_CHUNK_PACK_IMAGE:
    case X1_EFFECT_CHUNK_TEXTURES:
    case X1_EFFECT_CHUNK_EMBEDDED:
        /* A size that does not move on would repeat the chunk without end. */
        if (chunk->byteSize < CHUNK_HEADER_BYTES)
            return 0;
        if (limit != 0 &&
            chunk->byteSize > limit - (size_t)((const unsigned char *)chunk - (const unsigned char *)file))
            return 0;
        next = (const unsigned char *)chunk + chunk->byteSize;
        break;
    default: return 0;
    }
    if (!chunk_inside(file, limit, next))
        return 0;
    return (const X1EffectChunk *)next;
}

void *x1_effect_chunk_data(const X1EffectChunk *chunk) {
    return (unsigned char *)chunk + CHUNK_HEADER_BYTES;
}

/* The script chunk of a chunk that holds a script table, or null. */
static const X1EffectChunk *script_chunk(const X1EffectChunk *chunk) {
    const X1EffectChunk *inner;

    if (chunk->kind == X1_EFFECT_CHUNK_SCRIPT)
        return chunk;
    if (chunk->kind != X1_EFFECT_CHUNK_EMBEDDED)
        return 0;
    /* The embedded file's header, then its script chunk. The original took the table at
     * a fixed 0xC0 bytes behind the outer header without looking at either. */
    inner = (const X1EffectChunk *)((const unsigned char *)chunk + 2 * CHUNK_HEADER_BYTES);
    return inner;
}

short *x1_effect_chunk_script(const X1EffectChunk *chunk) {
    const X1EffectChunk *script = script_chunk(chunk);

    return script != 0 ? x1_effect_chunk_data(script) : 0;
}

int x1_effect_chunk_script_words(const X1EffectChunk *chunk) {
    const X1EffectChunk *script = script_chunk(chunk);

    if (script == 0 || script->byteSize < CHUNK_HEADER_BYTES)
        return 0;
    return (int)((script->byteSize - CHUNK_HEADER_BYTES) / sizeof(short));
}

/* The effect pool lives as long as the process: the engine is set up once per session and
 * every session uses the same buffer, as the original's static one. */
void *x1_effect_pool_memory(size_t bytes) {
    static ZmemScope *scope;
    static void *memory;
    static size_t size;

    if (memory != 0 && size >= bytes)
        return memory;
    if (scope == 0)
        scope = zmem_scope_open(ZMEM_PROCESS, "x1 effect pool");
    if (scope == 0)
        return 0;
    memory = zmem_alloc(scope, bytes, 64, "effect pool");
    size = memory != 0 ? bytes : 0;
    return memory;
}
