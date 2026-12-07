#ifndef QUADWORD_H
#define QUADWORD_H

/*
 * Copies and clears of 16-byte vectors and 64-byte matrices. The original moved them through
 * the console processor's 128-bit registers, in inline assembly with a fixed scratch register,
 * and had one macro per scratch register. All of those are the same copy here. The areas of a
 * copy do not overlap in the original's uses, except that both may be the same object.
 *
 *   QuadwordCopy(d, v)                    *d = *v
 *   QuadwordZero(d)                       *d = 0
 *   QuadwordCopyMatrix(d, v)              d[0..3] = v[0..3]
 *   QuadwordZeroMatrix(d)                 d[0..3] = 0
 *   QuadwordMergeMatrixPosition(d, m, p)  d[0..2] = m[0..2], d[3] = *p
 *   QuadwordCopyArray(d, v, n)            d[0..n-1] = v[0..n-1], quadwords, advancing d, v and n
 *   QuadwordCopyMatrixArray(d, v, n)      the same for 64-byte blocks
 */

#include <string.h>

#define QUADWORD_BYTES 16
#define QUADWORD_MATRIX_BYTES 64

static inline void QuadwordCopy(void *destination, const void *source) {
    memmove(destination, source, QUADWORD_BYTES);
}

static inline void QuadwordZero(void *destination) {
    memset(destination, 0, QUADWORD_BYTES);
}

static inline void QuadwordCopyMatrix(void *destination, const void *source) {
    memmove(destination, source, QUADWORD_MATRIX_BYTES);
}

static inline void QuadwordZeroMatrix(void *destination) {
    memset(destination, 0, QUADWORD_MATRIX_BYTES);
}

/* The original read the three rows and the position before it stored anything. */
static inline void QuadwordMergeMatrixPosition(void *destination, const void *matrix, const void *position) {
    unsigned char rows[QUADWORD_MATRIX_BYTES];

    memcpy(rows, matrix, 3 * QUADWORD_BYTES);
    memcpy(rows + 3 * QUADWORD_BYTES, position, QUADWORD_BYTES);
    memcpy(destination, rows, QUADWORD_MATRIX_BYTES);
}

/* The copy loops advance their arguments, as the original's loops did: after the copy the two
 * pointers stand behind the last element and the count is zero. The count must be above zero. */
#define QuadwordCopyArray(destination, source, count)                                                                  \
    do {                                                                                                               \
        memmove((destination), (source), (size_t)(count) * QUADWORD_BYTES);                                            \
        (destination) = (void *)((unsigned char *)(destination) + (size_t)(count) * QUADWORD_BYTES);                  \
        (source) = (void *)((unsigned char *)(source) + (size_t)(count) * QUADWORD_BYTES);                            \
        (count) = 0;                                                                                                   \
    } while (0)

#define QuadwordCopyMatrixArray(destination, source, count)                                                            \
    do {                                                                                                               \
        memmove((destination), (source), (size_t)(count) * QUADWORD_MATRIX_BYTES);                                     \
        (destination) = (void *)((unsigned char *)(destination) + (size_t)(count) * QUADWORD_MATRIX_BYTES);           \
        (source) = (void *)((unsigned char *)(source) + (size_t)(count) * QUADWORD_MATRIX_BYTES);                     \
        (count) = 0;                                                                                                   \
    } while (0)

/* The forms that differed only in the scratch register. */
#define QuadwordCopyT0(destination, source) QuadwordCopy(destination, source)
#define QuadwordCopyA0(destination, source) QuadwordCopy(destination, source)
#define QuadwordCopyT0NoClobber(destination, source) QuadwordCopy(destination, source)
#define QuadwordCopyMatrixT0(destination, source) QuadwordCopyMatrix(destination, source)

#endif
