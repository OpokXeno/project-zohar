#ifndef QUADWORD_H
#define QUADWORD_H

#include "x1_vecmath.h"

/*
 * The original's quadword transfer macros: a 16-byte vector or a 64-byte four-row matrix
 * moved through the 128-bit load and store of the main processor, and a vector cleared by
 * storing the zero register. Each helper here performs the same loads and stores in the same
 * order, so overlapping operands give what they gave on the console. The memory may have any
 * alignment on the host.
 */

/*
 * Through one scratch register (rows interleaved: load, store, load, store), and
 * clears from the zero register.
 *
 *   QuadwordCopy(d, v)        *d = *v
 *   QuadwordZero(d)           *d = 0
 *   QuadwordCopyMatrix(d, v)  d[0..3] = v[0..3]
 *   QuadwordZeroMatrix(d)     d[0..3] = 0
 */

static inline void x1_quadword_copy(void *destination, const void *source) {
    x1_quadword scratch = x1_quadword_load(source);
    x1_quadword_store(destination, scratch);
}

static inline void x1_quadword_zero(void *destination) {
    x1_quadword zero = {0, 0};
    x1_quadword_store(destination, zero);
}

static inline void x1_quadword_copy_matrix(void *destination, const void *source) {
    for (size_t row = 0; row < 4; row++)
        x1_quadword_copy(x1_offset(destination, row * 16), x1_offset_const(source, row * 16));
}

static inline void x1_quadword_zero_matrix(void *destination) {
    for (size_t row = 0; row < 4; row++)
        x1_quadword_zero(x1_offset(destination, row * 16));
}

#define QuadwordCopy(destination, source) x1_quadword_copy(X1_ADDRESS(destination), X1_ADDRESS(source))

#define QuadwordZero(destination) x1_quadword_zero(X1_ADDRESS(destination))

#define QuadwordCopyMatrix(destination, source) x1_quadword_copy_matrix(X1_ADDRESS(destination), X1_ADDRESS(source))

#define QuadwordZeroMatrix(destination) x1_quadword_zero_matrix(X1_ADDRESS(destination))

/*
 * Through four scratch registers: all loads first, then all stores.
 *
 *   QuadwordCopyT0(d, v)                  *d = *v
 *   QuadwordCopyMatrixT0(d, v)            d[0..3] = v[0..3]
 *   QuadwordMergeMatrixPosition(d, m, p)  d[0..2] = m[0..2], d[3] = *p
 */

static inline void x1_quadword_merge_matrix_position(void *destination, const void *matrix, const void *position) {
    x1_quadword row0 = x1_quadword_load(matrix);
    x1_quadword row1 = x1_quadword_load(x1_offset_const(matrix, 16));
    x1_quadword row2 = x1_quadword_load(x1_offset_const(matrix, 32));
    x1_quadword row3 = x1_quadword_load(position);
    x1_quadword_store(destination, row0);
    x1_quadword_store(x1_offset(destination, 16), row1);
    x1_quadword_store(x1_offset(destination, 32), row2);
    x1_quadword_store(x1_offset(destination, 48), row3);
}

static inline void x1_quadword_copy_matrix_t0(void *destination, const void *source) {
    x1_quadword_merge_matrix_position(destination, source, x1_offset_const(source, 48));
}

#define QuadwordCopyT0(destination, source) x1_quadword_copy(X1_ADDRESS(destination), X1_ADDRESS(source))

#define QuadwordCopyMatrixT0(destination, source)                                                                      \
    x1_quadword_copy_matrix_t0(X1_ADDRESS(destination), X1_ADDRESS(source))

#define QuadwordMergeMatrixPosition(destination, matrix, position)                                                     \
    x1_quadword_merge_matrix_position(X1_ADDRESS(destination), X1_ADDRESS(matrix), X1_ADDRESS(position))

/*
 * The x, y and z of a vector: a doubleword and a word, loads
 * first. w of the destination is left alone.
 *
 *   QuadwordCopyXyzT0(d, v)  d->xyz = v->xyz
 */

static inline void x1_quadword_copy_xyz(void *destination, const void *source) {
    uint64_t doubleword;
    uint32_t word;
    __builtin_memcpy(&doubleword, source, 8);
    __builtin_memcpy(&word, x1_offset_const(source, 8), 4);
    __builtin_memcpy(destination, &doubleword, 8);
    __builtin_memcpy(x1_offset(destination, 8), &word, 4);
}

#define QuadwordCopyXyzT0(destination, source) x1_quadword_copy_xyz(X1_ADDRESS(destination), X1_ADDRESS(source))

/*
 * A signed 32-bit word read from an address with no alignment guarantee.
 *
 *   LoadWordUnaligned(r, a)  r = *(int *)a
 */

static inline int32_t x1_load_word_unaligned(const void *address) {
    int32_t word;
    __builtin_memcpy(&word, address, 4);
    return word;
}

#define LoadWordUnaligned(result, address) ((void)((result) = x1_load_word_unaligned(X1_ADDRESS(address))))

/*
 * Copy loops (xglMemCopy16 / xglMemCopy64): n > 0 quadwords or 64-byte
 * blocks. d, v and n are advanced by the loop, so they must be lvalues. The loop tests the
 * count after each pass, as the original did, so a count of zero is not a valid argument.
 *
 *   QuadwordCopyArray(d, v, n)        d[0..n-1] = v[0..n-1], quadwords
 *   QuadwordCopyMatrixArray(d, v, n)  d[0..n-1] = v[0..n-1], 64-byte blocks
 */

#define QuadwordCopyArray(destination, source, count)                                                                  \
    do {                                                                                                               \
        x1_quadword_copy(X1_ADDRESS(destination), X1_ADDRESS(source));                                                 \
        (count) -= 1;                                                                                                  \
        (destination) = (__typeof__(destination))((uintptr_t)(destination) + 16);                                      \
        (source) = (__typeof__(source))((uintptr_t)(source) + 16);                                                     \
    } while ((count) != 0)

#define QuadwordCopyMatrixArray(destination, source, count)                                                            \
    do {                                                                                                               \
        x1_quadword_copy_matrix(X1_ADDRESS(destination), X1_ADDRESS(source));                                          \
        (count) -= 1;                                                                                                  \
        (destination) = (__typeof__(destination))((uintptr_t)(destination) + 64);                                      \
        (source) = (__typeof__(source))((uintptr_t)(source) + 64);                                                     \
    } while ((count) != 0)

#endif
