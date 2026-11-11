/* The decoder of LZARI, the compression of the single-save .max container (zsv_card.cpp).
 *
 * LZARI is LZSS with adaptive arithmetic coding, published by Haruhiko Okumura in 1989. Every
 * decoded symbol is either a byte or a match, a copy of 3 to 60 bytes from the last 4096 bytes
 * of output. A second model, fixed, codes the match's distance. The constants below are part
 * of the bitstream: a different value gives a different code. */
#ifndef ZOHAR_ZSV_LZARI_H
#define ZOHAR_ZSV_LZARI_H

#include <cstddef>
#include <cstdint>

namespace zsv_lzari {

constexpr int kRingSize = 4096; /* bytes a match may reach back */
constexpr int kMatchMin = 3;    /* shorter repeats are coded as bytes */
constexpr int kMatchMax = 60;
constexpr int kSymbols = 256 + kMatchMax - kMatchMin + 1; /* the bytes and the match lengths */
constexpr int kCodeBits = 15;                             /* the interval's precision is 17 bits */
constexpr uint32_t kQuarter = 1u << kCodeBits;
constexpr uint32_t kHalf = 2 * kQuarter;
constexpr uint32_t kThreeQuarters = 3 * kQuarter;
constexpr uint32_t kWhole = 4 * kQuarter;
constexpr uint32_t kTotalLimit = kQuarter - 1; /* the byte model halves its counts at this total */

/* The decoder reads at most this many bits past the end of the stream, as zeros. An encoder
 * that ends its code properly needs fewer than the interval's precision. */
constexpr size_t kTrailingBits = 32;

/* Decodes the stream in[0..in_size) (the bits that follow the 4-byte size LZARI writes first)
 * into out[0..out_size). Returns 0, or -1 when the stream ends too early or its code leaves the
 * coder's interval, which a stream made by an encoder never does. */
int decode(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size);

} // namespace zsv_lzari

#endif
