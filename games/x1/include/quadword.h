#ifndef QUADWORD_H
#define QUADWORD_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The 128-bit moves and shuffles of the console's main processor that the game code used
 * through inline assembly, as plain functions on a pair of 64-bit halves, and the helpers
 * that take an address operand. */

/* A 128-bit value in little-endian order: lo holds bits 0 to 63. */
typedef struct x1_quadword {
    uint64_t lo;
    uint64_t hi;
} x1_quadword;

/*
 * An operand of a helper is an address. Most call sites pass a pointer of some type and a few
 * pass an integer that holds an address, as the original code did. Both are accepted here.
 * An address does not fit a 32-bit integer on the host, so each site of the integer form
 * needs a change in the game code. Compiling with X1_QUADWORD_STRICT_ADDRESSES defined turns
 * every such site into an error, which is the way to list them.
 */
static inline void *x1_address_from_pointer(const void *pointer) {
    return (void *)(uintptr_t)pointer;
}

static inline void *x1_address_from_integer(uintptr_t address) {
    return (void *)address;
}

#ifdef X1_QUADWORD_STRICT_ADDRESSES
#define X1_ADDRESS(value) (value)
#else
/* The operand is named once in the expansion, so that the compiler reports a fault in it once. */
#define X1_ADDRESS(value)                                                                                              \
    __extension__({                                                                                                    \
        __auto_type x1_address_value = (value);                                                                        \
        _Generic(x1_address_value,                                                                                     \
            char: x1_address_from_integer,                                                                             \
            signed char: x1_address_from_integer,                                                                      \
            unsigned char: x1_address_from_integer,                                                                    \
            short: x1_address_from_integer,                                                                            \
            unsigned short: x1_address_from_integer,                                                                   \
            int: x1_address_from_integer,                                                                              \
            unsigned int: x1_address_from_integer,                                                                     \
            long: x1_address_from_integer,                                                                             \
            unsigned long: x1_address_from_integer,                                                                    \
            long long: x1_address_from_integer,                                                                        \
            unsigned long long: x1_address_from_integer,                                                               \
            default: x1_address_from_pointer)(x1_address_value);                                                       \
    })
#endif

/* The bits of a float and back. */
static inline uint32_t x1_float_bits(float value) {
    uint32_t bits;
    __builtin_memcpy(&bits, &value, 4);
    return bits;
}

static inline float x1_bits_float(uint32_t bits) {
    float value;
    __builtin_memcpy(&value, &bits, 4);
    return value;
}

/* ---- The 128-bit moves of the main processor ---- */

/* lq: reads a quadword. */
static inline x1_quadword x1_quadword_load(const void *address) {
    x1_quadword value;
    __builtin_memcpy(&value, address, 16);
    return value;
}

/* sq: writes a quadword. */
static inline void x1_quadword_store(void *address, x1_quadword value) {
    __builtin_memcpy(address, &value, 16);
}

/*
 * The word shuffles of the main processor. A quadword is four 32-bit words, word 0 the
 * lowest. The operands are named as in the instruction: rd = op(rs, rt).
 *
 *   pextlw  rd = (rt.word0, rs.word0, rt.word1, rs.word1)
 *   pextuw  rd = (rt.word2, rs.word2, rt.word3, rs.word3)
 *   pcpyld  rd = (the low half of rt, the low half of rs)
 *   pcpyud  rd = (the high half of rs, the high half of rt)
 */
static inline x1_quadword x1_quadword_pextlw(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.lo & 0xFFFFFFFFu) | (rs.lo << 32);
    value.hi = (rt.lo >> 32) | (rs.lo & 0xFFFFFFFF00000000u);
    return value;
}

static inline x1_quadword x1_quadword_pextuw(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.hi & 0xFFFFFFFFu) | (rs.hi << 32);
    value.hi = (rt.hi >> 32) | (rs.hi & 0xFFFFFFFF00000000u);
    return value;
}

static inline x1_quadword x1_quadword_pcpyld(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = rt.lo;
    value.hi = rs.lo;
    return value;
}

static inline x1_quadword x1_quadword_pcpyud(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = rs.hi;
    value.hi = rt.hi;
    return value;
}

/* ldl and ldr of one address: reads the 64 bits of a general register from memory that
 * need not be aligned. */
static inline uint64_t x1_doubleword_load(const void *address) {
    uint64_t value;
    __builtin_memcpy(&value, address, 8);
    return value;
}

/*
 * The halfword operations of the main processor. A quadword is eight 16-bit lanes, lane 0
 * the lowest. The operands are named as in the instruction: rd = op(rs, rt).
 *
 *   pcgth   each lane of rd is all ones where the lane of rs is greater than the lane of
 *           rt as signed numbers, and zero elsewhere
 *   pextlh  rd = (rt.lane0, rs.lane0, rt.lane1, rs.lane1, rt.lane2, rs.lane2, rt.lane3,
 *           rs.lane3): the low halves of rt and rs, lane by lane
 *
 * pcgth with rs zero gives the sign of each lane of rt, and pextlh of that sign and rt
 * widens the four low lanes of rt to four signed 32-bit words.
 */
static inline x1_quadword x1_quadword_pcgth(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = 0;
    value.hi = 0;
    for (int lane = 0; lane < 4; lane++) {
        int16_t left_low = (int16_t)(rs.lo >> (lane * 16));
        int16_t right_low = (int16_t)(rt.lo >> (lane * 16));
        int16_t left_high = (int16_t)(rs.hi >> (lane * 16));
        int16_t right_high = (int16_t)(rt.hi >> (lane * 16));
        if (left_low > right_low)
            value.lo |= (uint64_t)0xFFFFu << (lane * 16);
        if (left_high > right_high)
            value.hi |= (uint64_t)0xFFFFu << (lane * 16);
    }
    return value;
}
static inline x1_quadword x1_quadword_pextlh(x1_quadword rs, x1_quadword rt) {
    x1_quadword value;
    value.lo = (rt.lo & 0xFFFFu) | ((rs.lo & 0xFFFFu) << 16) | (((rt.lo >> 16) & 0xFFFFu) << 32) |
               (((rs.lo >> 16) & 0xFFFFu) << 48);
    value.hi = ((rt.lo >> 32) & 0xFFFFu) | (((rs.lo >> 32) & 0xFFFFu) << 16) | (((rt.lo >> 48) & 0xFFFFu) << 32) |
               (((rs.lo >> 48) & 0xFFFFu) << 48);
    return value;
}

/* The address a number of bytes after another. */
static inline const void *x1_offset_const(const void *address, size_t bytes) {
    return (const unsigned char *)address + bytes;
}

static inline void *x1_offset(void *address, size_t bytes) {
    return (unsigned char *)address + bytes;
}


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
