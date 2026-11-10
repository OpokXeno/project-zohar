/*
 * Effect files as they are on the disc, and the calls between the data side of the effect
 * library (srs.c, sc_get.c, sc_wait_parse_script.c) and its engine (sef.c).
 *
 * An effect file (.esd) or pack (.esp) is a list of chunks. Each chunk starts with a
 * 64-byte header, its data follows, and a chunk of kind 0 ends the list. The file is read
 * into the effect pool and stays as it was read: nothing writes an address into it. Code
 * that needs a place inside a file computes it from the start of the file or of a table
 * each time, with the functions below and those of main/sc_get.h.
 */
#ifndef X1_EFFECT_H
#define X1_EFFECT_H

#include <stddef.h>
#include <stdint.h>

/* Chunk kinds. */
enum {
    X1_EFFECT_CHUNK_END = 0,
    X1_EFFECT_CHUNK_FILE = 1,    /* the file header: byteSize is the size of the file */
    X1_EFFECT_CHUNK_SKIPPED = 2, /* stepped over like the file header, in no shipped file */
    X1_EFFECT_CHUNK_CLUT = 3,
    X1_EFFECT_CHUNK_IMAGE = 4,
    X1_EFFECT_CHUNK_SCRIPT = 5, /* the data is an effect script table */
    X1_EFFECT_CHUNK_MODEL = 6,
    X1_EFFECT_CHUNK_PACK_IMAGE = 7,
    X1_EFFECT_CHUNK_TEXTURES = 9,
    X1_EFFECT_CHUNK_EMBEDDED = 10 /* the data is a whole .esd file */
};

#define X1_EFFECT_CHUNK_NAME_BYTES 44

/* The header of a chunk. Disc layout, little-endian. */
typedef struct X1EffectChunk {
    uint32_t byteSize;    /* size of the chunk with this header, a multiple of 64 */
    uint32_t storageSize; /* size of the data, or texture memory to reserve for an image */
    int16_t kind;
    uint16_t typeFlags; /* low byte: the id of the chunk inside the file */
    int16_t width;
    uint16_t height;
    int16_t bitsPerPixel;
    uint16_t packClass;
    char name[X1_EFFECT_CHUNK_NAME_BYTES];
} X1EffectChunk;

_Static_assert(sizeof(X1EffectChunk) == 0x40, "disc layout of an effect chunk header");
_Static_assert(offsetof(X1EffectChunk, name) == 0x14, "disc layout of an effect chunk header");

/*
 * The chunk behind chunk, the way the original walked a file: the file header and kind 2
 * are stepped over by their 64 bytes, every other chunk by its byteSize. Returns null
 * behind the end chunk, behind a chunk of an unknown kind, and when the step would leave
 * the limit bytes that start at file. A limit of 0 stands for no limit, as in the
 * original, which trusted the file.
 */
const X1EffectChunk *x1_effect_chunk_next(const void *file, size_t limit, const X1EffectChunk *chunk);
/* The first chunk of a file, or null when limit is set and holds no header. */
const X1EffectChunk *x1_effect_chunk_first(const void *file, size_t limit);
/* The data of a chunk, 64 bytes behind its header. */
void *x1_effect_chunk_data(const X1EffectChunk *chunk);
/*
 * The effect script table of a script chunk: the data of a chunk of kind 5, and for an
 * embedded file the data of the script chunk that follows the embedded file's header.
 * Null for other kinds.
 */
short *x1_effect_chunk_script(const X1EffectChunk *chunk);
/* The number of 16-bit words of that table, 0 for other kinds. */
int x1_effect_chunk_script_words(const X1EffectChunk *chunk);

/* ---- Calls from the data side into the engine (sef.c, sv_get_image_item.c) ---- */

struct ScriptTaskParameters;

/*
 * Starts a scheduler from the scheduler record at record, a place inside the script table
 * that starts at table. The original passed both as integers. delay is in frames. index
 * names a scheduler slot, -1 takes a free one. Returns the scheduler's index or a negative
 * value.
 */
int x1_sefCreateScheduler2(unsigned short *record, void *parameters, void *position, short *table, int delay,
                           int index);
int x1_sefCreateScheduler(unsigned short *record, void *parameters, void *position, short *table, int index);

/* ---- The engine's memory and counts (sef.c) ---- */

/*
 * The memory of the effect pool, into which the effect files are read: one allocation of
 * bytes bytes from the game's range, aligned to 64 bytes, made on the first call and
 * returned again on later ones. The original was a static buffer.
 */
void *x1_effect_pool_memory(size_t bytes);

/* How many records of the engine's fixed tables are taken. freeParticles counts the
 * handles in the particle pool's ring, which is full at X1_EFFECT_PARTICLE_HANDLES. */
#define X1_EFFECT_PARTICLE_HANDLES 1023
typedef struct X1EffectCounts {
    int schedulers;
    int lines;
    int particles;     /* particle handles held by lines */
    int freeParticles; /* handles in the ring of free ones */
} X1EffectCounts;
void x1_sefGetCounts(X1EffectCounts *counts);

#endif
