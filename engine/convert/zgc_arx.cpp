#include "engine/zgc_arx.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <utility>

namespace zgc {

namespace {

const uint32_t kMagic = 0x00585241; /* the letters A R X and a zero byte */
const size_t kTableWord = 4, kTableCount = 30, kDataWord = 34;

uint32_t word_at(const uint8_t *data, size_t index) {
    const uint8_t *p = data + index * 4;
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void put_word(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}

/* The stream serves two readers at once: bits are taken from it a word at a time, most
 * significant bit first, and a literal takes the next whole word. */
struct Reader {
    const uint8_t *data;
    size_t word_count;
    size_t zero_words_allowed = 0; /* words past the end read as zero */
    size_t next = kDataWord;
    uint32_t value = 0;
    uint32_t bits = 0;
    bool overrun = false;

    uint32_t take_word() {
        if (next >= word_count) {
            if (next - word_count < zero_words_allowed) {
                next++;
                return 0;
            }
            overrun = true;
            return 0;
        }
        return word_at(data, next++);
    }
    uint32_t bit() {
        if (bits == 0) {
            value = take_word();
            bits = 32;
        }
        uint32_t b = value >> 31;
        value <<= 1;
        bits--;
        return b;
    }
    uint32_t take_bits(uint32_t count) {
        uint32_t result = 0;
        for (uint32_t i = 0; i < count; i++)
            result = (result << 1) | bit();
        return result;
    }
};

} // namespace

bool arx_is_packed(const uint8_t *data, size_t size) {
    return size >= kDataWord * 4 && word_at(data, 0) == kMagic && word_at(data, 3) == 0;
}

uint32_t arx_expanded_size(const uint8_t *data) {
    return word_at(data, 1);
}

bool arx_expand(const uint8_t *data, size_t size, std::vector<uint8_t> &out, size_t *past_end) {
    if (!arx_is_packed(data, size))
        return false;
    uint32_t expanded = word_at(data, 1);
    if (expanded > (64u << 20))
        return false;
    uint32_t table[kTableCount];
    for (size_t i = 0; i < kTableCount; i++)
        table[i] = word_at(data, kTableWord + i);
    /* The stream codes whole words. A size that is not a multiple of four is rounded up
     * while decoding, as the original does, and the surplus bytes are dropped. */
    const uint32_t padded = (expanded + 3) & ~3u;
    out.resize(padded);
    Reader reader{data, size / 4};
    if (past_end)
        reader.zero_words_allowed = 512;
    for (uint32_t at = 0; at < padded; at += 4) {
        uint32_t value;
        if (reader.bit() == 0) {
            value = reader.take_word();
        } else {
            /* A run of one bits selects a group of table entries: 2, 4, 8 and 16 entries. */
            uint32_t length = 1, index = 0;
            while (reader.bit() != 0) {
                index += 1u << length;
                length++;
                if (length > 4)
                    return false;
            }
            index += reader.take_bits(length);
            if (index >= kTableCount)
                return false;
            value = table[index];
        }
        if (reader.overrun)
            return false;
        put_word(&out[at], value);
    }
    out.resize(expanded);
    if (past_end)
        *past_end = reader.next > reader.word_count ? reader.next - reader.word_count : 0;
    return true;
}

std::vector<uint8_t> arx_pack(const uint8_t *input, size_t size) {
    /* The last word is padded with zero bytes. The header keeps the true size. */
    std::vector<uint8_t> padded_input(input, input + size);
    padded_input.resize((size + 3) & ~static_cast<size_t>(3), 0);
    const uint8_t *data = padded_input.data();
    size_t words = padded_input.size() / 4;
    /* The 30 most frequent words, the most frequent first, ties in order of first appearance. */
    std::map<uint32_t, std::pair<size_t, size_t>> counts; /* word -> (count, first index) */
    for (size_t i = 0; i < words; i++) {
        auto it = counts.find(word_at(data, i));
        if (it == counts.end())
            counts[word_at(data, i)] = {1, i};
        else
            it->second.first++;
    }
    std::vector<std::pair<uint32_t, std::pair<size_t, size_t>>> ranked(counts.begin(), counts.end());
    std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) {
        if (a.second.first != b.second.first)
            return a.second.first > b.second.first;
        return a.second.second < b.second.second;
    });
    uint32_t table[kTableCount] = {};
    std::map<uint32_t, uint32_t> index_of;
    for (size_t i = 0; i < kTableCount && i < ranked.size(); i++) {
        table[i] = ranked[i].first;
        index_of[ranked[i].first] = static_cast<uint32_t>(i);
    }

    std::vector<uint32_t> stream;
    size_t bit_word = SIZE_MAX; /* index in the stream of the word that collects bits */
    uint32_t bits_used = 32;
    auto put_bit = [&](uint32_t bit) {
        if (bits_used == 32) {
            bit_word = stream.size();
            stream.push_back(0);
            bits_used = 0;
        }
        stream[bit_word] |= (bit & 1u) << (31 - bits_used);
        bits_used++;
    };
    for (size_t i = 0; i < words; i++) {
        uint32_t value = word_at(data, i);
        auto it = index_of.find(value);
        if (it == index_of.end()) {
            put_bit(0);
            stream.push_back(value);
            continue;
        }
        uint32_t index = it->second;
        uint32_t group = index < 2 ? 1 : index < 6 ? 2 : index < 14 ? 3 : 4;
        uint32_t base = (1u << group) - 2;
        put_bit(1);
        for (uint32_t g = 1; g < group; g++)
            put_bit(1);
        put_bit(0);
        for (uint32_t b = group; b > 0; b--)
            put_bit(((index - base) >> (b - 1)) & 1u);
    }
    std::vector<uint8_t> out((kDataWord + stream.size()) * 4);
    put_word(&out[0], kMagic);
    put_word(&out[4], static_cast<uint32_t>(size));
    put_word(&out[8], static_cast<uint32_t>(out.size()));
    put_word(&out[12], 0);
    for (size_t i = 0; i < kTableCount; i++)
        put_word(&out[(kTableWord + i) * 4], table[i]);
    for (size_t i = 0; i < stream.size(); i++)
        put_word(&out[(kDataWord + i) * 4], stream[i]);
    return out;
}

} // namespace zgc
