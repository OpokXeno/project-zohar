/* A test-side LZARI encoder and .max builder, so the tests can make compressed single-save
 * files of their own (the reader is in base/services/save). Plain C, header only, for C and
 * C++ tests.
 *
 * The coder follows the algorithm of Haruhiko Okumura's LZARI.C (1989, "Use, distribute, and
 * modify this program freely"): the same byte model with its ranks and counts, the same fixed
 * distance model and the same 17-bit interval. Matches are found with hash chains over the
 * stream as the decoder sees it, which starts with kMatchMax zeros and then spaces. Speed and
 * ratio do not matter here, only that the decoder of the program reads it back. */
#ifndef ZOHAR_TEST_LZARI_ENCODE_H
#define ZOHAR_TEST_LZARI_ENCODE_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    TLZ_RING = 4096,
    TLZ_MIN = 3,
    TLZ_MAX = 60,
    TLZ_SYMBOLS = 256 + TLZ_MAX - TLZ_MIN + 1,
    TLZ_HASH = 1 << 14,
    TLZ_CHAIN = 128
};
#define TLZ_Q1 (1u << 15)
#define TLZ_Q2 (2u * TLZ_Q1)
#define TLZ_Q3 (3u * TLZ_Q1)
#define TLZ_Q4 (4u * TLZ_Q1)

typedef struct TlzEncoder {
    uint16_t symbol_at[TLZ_SYMBOLS + 1];
    uint16_t rank_of[TLZ_SYMBOLS];
    uint32_t count[TLZ_SYMBOLS + 1], cum[TLZ_SYMBOLS + 1];
    uint32_t position[TLZ_RING + 1];
    uint32_t low, high, pending;
    uint8_t *out;
    size_t out_size, out_cap, bits;
} TlzEncoder;

static void tlz_put_bit(TlzEncoder *e, unsigned bit) {
    size_t byte = e->bits >> 3;
    if (byte >= e->out_cap) {
        e->out_cap = e->out_cap ? e->out_cap * 2 : 4096;
        e->out = (uint8_t *)realloc(e->out, e->out_cap);
    }
    if ((e->bits & 7) == 0)
        e->out[byte] = 0;
    if (bit)
        e->out[byte] |= (uint8_t)(0x80u >> (e->bits & 7));
    e->bits++;
    e->out_size = (e->bits + 7) >> 3;
}

static void tlz_emit(TlzEncoder *e, unsigned bit) {
    tlz_put_bit(e, bit);
    for (; e->pending > 0; e->pending--)
        tlz_put_bit(e, !bit);
}

static void tlz_narrow(TlzEncoder *e, uint32_t bottom, uint32_t top, uint32_t total) {
    uint64_t range = e->high - e->low;
    e->high = e->low + (uint32_t)(range * top / total);
    e->low = e->low + (uint32_t)(range * bottom / total);
    for (;;) {
        if (e->high <= TLZ_Q2) {
            tlz_emit(e, 0);
        } else if (e->low >= TLZ_Q2) {
            tlz_emit(e, 1);
            e->low -= TLZ_Q2;
            e->high -= TLZ_Q2;
        } else if (e->low >= TLZ_Q1 && e->high <= TLZ_Q3) {
            e->pending++;
            e->low -= TLZ_Q1;
            e->high -= TLZ_Q1;
        } else {
            break;
        }
        e->low <<= 1;
        e->high <<= 1;
    }
}

static void tlz_start(TlzEncoder *e) {
    int rank, d;
    memset(e, 0, sizeof(*e));
    e->high = TLZ_Q4;
    for (rank = TLZ_SYMBOLS; rank >= 1; rank--) {
        e->symbol_at[rank] = (uint16_t)(rank - 1);
        e->rank_of[rank - 1] = (uint16_t)rank;
        e->count[rank] = 1;
        e->cum[rank - 1] = e->cum[rank] + 1;
    }
    for (d = TLZ_RING; d >= 1; d--)
        e->position[d - 1] = e->position[d] + 10000u / (uint32_t)(d + 200);
}

static void tlz_update(TlzEncoder *e, int rank) {
    int first = rank, r;
    if (e->cum[0] >= TLZ_Q1 - 1) {
        uint32_t total = 0;
        for (r = TLZ_SYMBOLS; r >= 1; r--) {
            e->cum[r] = total;
            e->count[r] = (e->count[r] + 1) >> 1;
            total += e->count[r];
        }
        e->cum[0] = total;
    }
    while (e->count[first - 1] == e->count[rank])
        first--;
    if (first < rank) {
        uint16_t moving = e->symbol_at[rank], displaced = e->symbol_at[first];
        e->symbol_at[first] = moving;
        e->symbol_at[rank] = displaced;
        e->rank_of[moving] = (uint16_t)first;
        e->rank_of[displaced] = (uint16_t)rank;
    }
    e->count[first]++;
    for (r = first - 1; r >= 0; r--)
        e->cum[r]++;
}

static void tlz_symbol(TlzEncoder *e, int symbol) {
    int rank = e->rank_of[symbol];
    tlz_narrow(e, e->cum[rank], e->cum[rank - 1], e->cum[0]);
    tlz_update(e, rank);
}

static unsigned tlz_hash(const uint8_t *p) {
    return ((unsigned)p[0] * 2654435761u ^ (unsigned)p[1] * 40503u ^ (unsigned)p[2]) & (TLZ_HASH - 1);
}

/* Compresses src into a new buffer (free it) of *out_size bytes: the bits only, without the
 * 4-byte size that LZARI.C writes first. */
static uint8_t *tlz_encode(const uint8_t *src, size_t size, size_t *out_size) {
    TlzEncoder *e = (TlzEncoder *)malloc(sizeof(TlzEncoder));
    const size_t prefix = TLZ_RING;
    const size_t total = prefix + size;
    uint8_t *v = (uint8_t *)malloc(total + 1);
    int32_t *head = (int32_t *)malloc(sizeof(int32_t) * TLZ_HASH);
    int32_t *prev = (int32_t *)malloc(sizeof(int32_t) * (total + 1));
    size_t p, i;
    uint8_t *result;

    tlz_start(e);
    /* The decoder's window at the start, then the data. */
    memset(v, 0, TLZ_MAX);
    memset(v + TLZ_MAX, ' ', prefix - TLZ_MAX);
    if (size)
        memcpy(v + prefix, src, size);
    for (i = 0; i < TLZ_HASH; i++)
        head[i] = -1;
    for (p = 0; p + TLZ_MIN <= prefix; p++) {
        unsigned h = tlz_hash(v + p);
        prev[p] = head[h];
        head[h] = (int32_t)p;
    }
    p = prefix;
    while (p < total) {
        size_t limit = total - p < TLZ_MAX ? total - p : TLZ_MAX;
        size_t best = 0, best_distance = 0, step;
        if (limit >= TLZ_MIN) {
            int32_t q = head[tlz_hash(v + p)];
            int chain = 0;
            while (q >= 0 && chain++ < TLZ_CHAIN && p - (size_t)q <= TLZ_RING) {
                size_t k = 0;
                while (k < limit && v[(size_t)q + k] == v[p + k])
                    k++;
                if (k > best) {
                    best = k;
                    best_distance = p - (size_t)q;
                }
                q = prev[q];
            }
        }
        if (best >= TLZ_MIN) {
            tlz_symbol(e, (int)(256 + best - TLZ_MIN));
            {
                size_t d = best_distance - 1;
                tlz_narrow(e, e->position[d + 1], e->position[d], e->position[0]);
            }
            step = best;
        } else {
            tlz_symbol(e, v[p]);
            step = 1;
        }
        for (i = 0; i < step; i++, p++) {
            if (p + TLZ_MIN <= total) {
                unsigned h = tlz_hash(v + p);
                prev[p] = head[h];
                head[h] = (int32_t)p;
            }
        }
    }
    /* The end of the code: two bits that put the value inside the last interval. */
    e->pending++;
    tlz_emit(e, e->low < TLZ_Q1 ? 0 : 1);
    result = e->out ? e->out : (uint8_t *)malloc(1);
    *out_size = e->out_size;
    free(e);
    free(v);
    free(head);
    free(prev);
    return result;
}

static uint32_t tlz_crc32(uint32_t crc, const uint8_t *data, size_t size) {
    size_t i;
    int k;
    crc = ~crc;
    for (i = 0; i < size; i++) {
        crc ^= data[i];
        for (k = 0; k < 8; k++)
            crc = crc & 1 ? 0xEDB88320u ^ (crc >> 1) : crc >> 1;
    }
    return ~crc;
}

static void tlz_put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Builds a .max file of one save folder: the header, the CRC-32 and the compressed body of the
 * files, each a size, a 32-byte name, its bytes and zeros up to 8 before a multiple of 16.
 * Returns a new buffer (free it) of *out_size bytes. */
static uint8_t *tlz_build_max(const char *folder, const char *title, int count, const char *const *names,
                              const uint8_t *const *data, const uint32_t *sizes, size_t *out_size) {
    size_t body_size = 0, at = 0, packed_size = 0;
    uint8_t *body, *packed, *file;
    uint32_t crc;
    int i;
    for (i = 0; i < count; i++) {
        body_size += 36 + sizes[i];
        body_size = (body_size + 8 + 15) / 16 * 16 - 8;
    }
    body = (uint8_t *)calloc(body_size + 1, 1);
    for (i = 0; i < count; i++) {
        tlz_put32(body + at, sizes[i]);
        strncpy((char *)body + at + 4, names[i], 32);
        at += 36;
        if (sizes[i])
            memcpy(body + at, data[i], sizes[i]);
        at += sizes[i];
        at = (at + 8 + 15) / 16 * 16 - 8;
    }
    packed = tlz_encode(body, body_size, &packed_size);
    file = (uint8_t *)calloc(0x5C + packed_size, 1);
    /* The magic text, kept one letter up like the reader keeps it. */
    {
        const char *shifted = "Qt3QpxfsTbwf";
        for (i = 0; i < 12; i++)
            file[i] = (uint8_t)(shifted[i] - 1);
    }
    strncpy((char *)file + 0x10, folder, 32);
    strncpy((char *)file + 0x30, title, 32);
    tlz_put32(file + 0x50, (uint32_t)packed_size + 4);
    tlz_put32(file + 0x54, (uint32_t)count);
    tlz_put32(file + 0x58, (uint32_t)body_size);
    memcpy(file + 0x5C, packed, packed_size);
    crc = tlz_crc32(0, file, 0x5C + packed_size);
    tlz_put32(file + 0x0C, crc);
    free(body);
    free(packed);
    *out_size = 0x5C + packed_size;
    return file;
}

#endif
