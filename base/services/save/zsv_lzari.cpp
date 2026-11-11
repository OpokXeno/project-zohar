/* The decoder of LZARI (zsv_lzari.h).
 *
 * Written from the description of the algorithm in Haruhiko Okumura's LZARI.C of 1989, whose
 * notice reads "Use, distribute, and modify this program freely". The model and its constants
 * follow that program because the bitstream depends on them.
 *
 * The byte model keeps the symbols in ranks 1 to kSymbols, ordered by falling count. Rank r
 * owns the part [cum[r], cum[r - 1]) of the total cum[0], so rank 1 owns the top of it. A coded
 * symbol takes one more count and moves to the lowest rank of its count first. The distance
 * model is fixed: distance d (0 to kRingSize - 1, the match starts d + 1 bytes back) owns
 * [position[d + 1], position[d]), with a share of 10000 / (d + 201), so near matches are cheap.
 * The coder keeps an interval [low, high) of 17 bits and the decoder a window "value" of the
 * code of the same width, and both double the interval while it lies in one half or across the
 * middle half. */
#include "zsv_lzari.h"

#include <cstring>
#include <memory>

namespace zsv_lzari {

namespace {

struct Model {
    uint16_t symbol_at[kSymbols + 1]; /* the symbol of each rank */
    uint16_t rank_of[kSymbols];
    uint32_t count[kSymbols + 1]; /* rank 0 counts nothing, it stops the search in update */
    uint32_t cum[kSymbols + 1];   /* the counts of the ranks above */
    uint32_t position[kRingSize + 1];

    void start() {
        cum[kSymbols] = 0;
        for (int rank = kSymbols; rank >= 1; rank--) {
            symbol_at[rank] = static_cast<uint16_t>(rank - 1);
            rank_of[rank - 1] = static_cast<uint16_t>(rank);
            count[rank] = 1;
            cum[rank - 1] = cum[rank] + 1;
        }
        count[0] = 0;
        symbol_at[0] = 0;
        position[kRingSize] = 0;
        for (int d = kRingSize; d >= 1; d--)
            position[d - 1] = position[d] + 10000u / static_cast<uint32_t>(d + 200);
    }

    void update(int rank) {
        if (cum[0] >= kTotalLimit) {
            uint32_t total = 0;
            for (int r = kSymbols; r >= 1; r--) {
                cum[r] = total;
                count[r] = (count[r] + 1) >> 1;
                total += count[r];
            }
            cum[0] = total;
        }
        int first = rank;
        while (count[first - 1] == count[rank])
            first--;
        if (first < rank) {
            uint16_t moving = symbol_at[rank], displaced = symbol_at[first];
            symbol_at[first] = moving;
            symbol_at[rank] = displaced;
            rank_of[moving] = static_cast<uint16_t>(first);
            rank_of[displaced] = static_cast<uint16_t>(rank);
        }
        count[first]++;
        for (int r = first - 1; r >= 0; r--)
            cum[r]++;
    }
};

struct Bits {
    const uint8_t *data;
    size_t size;
    size_t at = 0; /* bits read */

    uint32_t next() {
        size_t byte = at >> 3;
        uint32_t bit = byte < size ? (data[byte] >> (7 - (at & 7))) & 1u : 0u;
        at++;
        return bit;
    }
    bool overrun() const { return at > size * 8 + kTrailingBits; }
};

struct Decoder {
    Model model;
    Bits bits;
    uint32_t low = 0, high = kWhole, value = 0;

    explicit Decoder(const uint8_t *in, size_t size) : bits{in, size} {
        model.start();
        for (int i = 0; i < kCodeBits + 2; i++)
            value = 2 * value + bits.next();
    }

    /* The part of the total that the window points at, for a model of this total. */
    uint32_t target(uint32_t total) const {
        uint64_t range = high - low;
        return static_cast<uint32_t>(((static_cast<uint64_t>(value - low) + 1) * total - 1) / range);
    }

    /* Narrows the interval to [bottom, top) of total and widens it again. */
    void narrow(uint32_t bottom, uint32_t top, uint32_t total) {
        uint64_t range = high - low;
        high = low + static_cast<uint32_t>(range * top / total);
        low = low + static_cast<uint32_t>(range * bottom / total);
        for (;;) {
            if (low >= kHalf) {
                value -= kHalf;
                low -= kHalf;
                high -= kHalf;
            } else if (low >= kQuarter && high <= kThreeQuarters) {
                value -= kQuarter;
                low -= kQuarter;
                high -= kQuarter;
            } else if (high > kHalf) {
                break;
            }
            low <<= 1;
            high <<= 1;
            value = 2 * value + bits.next();
        }
    }

    bool in_interval() const { return value >= low && value < high; }

    int symbol() {
        uint32_t x = target(model.cum[0]);
        /* The lowest rank whose part starts at or below x. */
        int first = 1, last = kSymbols;
        while (first < last) {
            int middle = (first + last) / 2;
            if (model.cum[middle] > x)
                first = middle + 1;
            else
                last = middle;
        }
        narrow(model.cum[first], model.cum[first - 1], model.cum[0]);
        int symbol = model.symbol_at[first];
        model.update(first);
        return symbol;
    }

    int distance() {
        uint32_t x = target(model.position[0]);
        int first = 1, last = kRingSize;
        while (first < last) {
            int middle = (first + last) / 2;
            if (model.position[middle] > x)
                first = middle + 1;
            else
                last = middle;
        }
        int d = first - 1;
        narrow(model.position[d + 1], model.position[d], model.position[0]);
        return d;
    }
};

} // namespace

int decode(const uint8_t *in, size_t in_size, uint8_t *out, size_t out_size) {
    if ((!in && in_size) || (!out && out_size))
        return -1;
    std::unique_ptr<Decoder> decoder(new Decoder(in, in_size));
    /* The window starts as spaces, with the last kMatchMax bytes zero. */
    uint8_t ring[kRingSize];
    std::memset(ring, ' ', kRingSize - kMatchMax);
    std::memset(ring + kRingSize - kMatchMax, 0, kMatchMax);
    unsigned at = kRingSize - kMatchMax;
    size_t done = 0;
    while (done < out_size) {
        if (!decoder->in_interval() || decoder->bits.overrun())
            return -1;
        int symbol = decoder->symbol();
        if (symbol < 256) {
            out[done++] = static_cast<uint8_t>(symbol);
            ring[at] = static_cast<uint8_t>(symbol);
            at = (at + 1) & (kRingSize - 1);
            continue;
        }
        if (!decoder->in_interval() || decoder->bits.overrun())
            return -1;
        int length = symbol - 256 + kMatchMin;
        unsigned from = (at - static_cast<unsigned>(decoder->distance()) - 1) & (kRingSize - 1);
        for (int k = 0; k < length && done < out_size; k++) {
            uint8_t c = ring[(from + static_cast<unsigned>(k)) & (kRingSize - 1)];
            out[done++] = c;
            ring[at] = c;
            at = (at + 1) & (kRingSize - 1);
        }
    }
    return decoder->bits.overrun() ? -1 : 0;
}

} // namespace zsv_lzari
