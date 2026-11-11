/* Timer 0 on the host clock, and the expander of packed (ARX) data. */
#include "common.h"
#include "shared.h"
#include "xgl_timer0.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"

/*
 * Timer 0 of the console was a 16-bit counter. xglTimer0Reset cleared it and wrote its
 * mode word, with the count-enable bit (bit 7) added. The low two bits of the mode select
 * the clock that the counter follows:
 *
 *   0  the bus clock of 147.456 MHz
 *   1  the bus clock divided by 16: 9.216 MHz
 *   2  the bus clock divided by 256: 576 kHz
 *   3  the horizontal blanking signal of the display, about 15.734 kHz for the 59.94 Hz
 *      picture of 262.5 lines per field
 *
 * The port derives the count from the host's monotonic clock at the rate the mode selects,
 * and in a step run from the time the step frames have lasted, so that a run gives the same
 * counts every time (the count then moves once per frame).
 * The other mode bits (gate, clear on compare, interrupts) are not modelled, so the count
 * runs freely and wraps at 16 bits. No recovered code calls these two functions, so the
 * mode the game used and the readings it expected could not be confirmed. The rate of the
 * blanking signal is the nominal one, not a measured one.
 */
#define T0_MODE_CLOCK_MASK 3
#define T0_COUNT_MASK 0xffff
#define T0_BUS_CLOCK_HZ 147456000u
#define T0_HBLANK_HZ 15734u
#define NS_PER_SECOND 1000000000u

/*
 * ARX stream layout, in words: magic "ARX\0", decoded size in bytes, size of the whole
 * packed stream in bytes, flags (must be zero), 30 table entries, then the coded data.
 */
#define ARX_MAGIC 0x585241

#define ARX_MAGIC_WORD 0
#define ARX_SIZE_WORD 1
#define ARX_PAYLOAD_SIZE_WORD 2
#define ARX_FLAGS_WORD 3
#define ARX_TABLE_WORD 4
#define ARX_TABLE_COUNT 30
#define ARX_DATA_WORD 34

/* The coded data serves two readers at once: bits are taken from it a word at a time,
 * most significant bit first, and a literal takes the next whole word. */
typedef struct ArxBitReader {
    u32 value;
    u32 bit_count;
    const u32 *data;
    const u32 *end;
    int overrun;
} ArxBitReader;

static uint64_t timer_start_ns;
static u32 timer_rate_hz;

/* The time the counter follows: the step clock in a step run, the host clock otherwise. */
static uint64_t timer_now_ns(void) {
    if (zrt_clock_mode() == ZRT_CLOCK_STEP)
        return zrt_clock_step_ns();
    return zp_time_ns();
}

/* Clears the counter and starts it with `mode`. */
void x1_xglTimer0Reset(int mode) {
    switch (mode & T0_MODE_CLOCK_MASK) {
    case 0: timer_rate_hz = T0_BUS_CLOCK_HZ; break;
    case 1: timer_rate_hz = T0_BUS_CLOCK_HZ / 16; break;
    case 2: timer_rate_hz = T0_BUS_CLOCK_HZ / 256; break;
    default: timer_rate_hz = T0_HBLANK_HZ; break;
    }
    timer_start_ns = timer_now_ns();
}

/* Returns the 16-bit timer count. It is 0 until the timer is started. */
int x1_xglTimer0Get(void) {
    uint64_t elapsed;
    uint64_t ticks;

    if (timer_rate_hz == 0)
        return 0;
    elapsed = timer_now_ns() - timer_start_ns;
    ticks = elapsed / NS_PER_SECOND * timer_rate_hz + elapsed % NS_PER_SECOND * timer_rate_hz / NS_PER_SECOND;
    return (int)(ticks & T0_COUNT_MASK);
}

/* Takes the next whole word of the stream. Past the end it gives 0 and notes the overrun. */
static u32 getword(ArxBitReader *reader) {
    if (reader->data >= reader->end) {
        reader->overrun = 1;
        return 0;
    }
    return *reader->data++;
}

/* Returns the next stream bit, most significant bit first, loading a new word when the current one is used up. */
static u32 getbit1(ArxBitReader *reader) {
    u32 bit;

    if (reader->bit_count == 0) {
        reader->value = getword(reader);
        reader->bit_count = 32;
    }
    reader->bit_count--;
    bit = reader->value >> 31;
    reader->value <<= 1;
    return bit;
}

/* Returns the next `count` stream bits. */
static u32 getbits(ArxBitReader *reader, u32 count) {
    u32 result = 0;

    while (count > 0) {
        result = result << 1 | getbit1(reader);
        count--;
    }
    return result;
}

/*
 * Decodes one output word: a clear flag bit takes the next stream word as is. A set flag
 * bit is followed by a run of set bits that selects a group of table entries (2, 4, 8 and
 * 16 entries) and by as many bits as the group's number, the index inside the group.
 * Returns 0 when the code names no table entry.
 */
static int decode_word(ArxBitReader *reader, const u32 *table, u32 *value) {
    u32 length;
    u32 index;

    if (getbit1(reader) == 0) {
        *value = getword(reader);
        return 1;
    }
    length = 1;
    index = 0;
    while (getbit1(reader) != 0) {
        index += 1u << length;
        length++;
        if (length > 4)
            return 0;
    }
    index += getbits(reader, length);
    if (index >= ARX_TABLE_COUNT)
        return 0;
    *value = table[index];
    return 1;
}

/*
 * Expands the ARX stream of `source_words` words at `source` into `destination`, which has
 * room for `destination_bytes` bytes. Returns the decoded size in bytes, or -1 when the
 * header is not that of an ARX stream, the destination is too small or the stream is
 * damaged. The stream codes whole words, so a size that is not a multiple of four writes
 * up to the next multiple. The two areas must not overlap.
 */
static int arx_expand(u32 *destination, size_t destination_bytes, const u32 *source, size_t source_words) {
    ArxBitReader reader;
    u32 table[ARX_TABLE_COUNT];
    u32 size;
    size_t words;
    size_t at;
    int i;

    if (source_words < ARX_DATA_WORD || source[ARX_MAGIC_WORD] != ARX_MAGIC || source[ARX_FLAGS_WORD] != 0)
        return -1;
    size = source[ARX_SIZE_WORD];
    if (size > (u32)INT32_MAX - 3)
        return -1;
    words = ((size_t)size + 3) / 4;
    if (words * 4 > destination_bytes)
        return -1;
    for (i = 0; i < ARX_TABLE_COUNT; i++)
        table[i] = source[ARX_TABLE_WORD + i];
    reader.value = 0;
    reader.bit_count = 0;
    reader.data = source + ARX_DATA_WORD;
    reader.end = source + source_words;
    reader.overrun = 0;
    for (at = 0; at < words; at++) {
        u32 value;

        if (!decode_word(&reader, table, &value) || reader.overrun)
            return -1;
        destination[at] = value;
    }
    return (int)size;
}

/*
 * Expands the ARX stream at `src` into `dest` when both sizes are known. Returns the decoded
 * size in bytes, or -1 as arx_expand does. The areas must not overlap.
 */
int x1_xglArxExtractBounded(u32 *dest, size_t dest_bytes, const u32 *src, size_t src_bytes) {
    return arx_expand(dest, dest_bytes, src, src_bytes / 4);
}

/*
 * Expands the ARX stream at `src` into `dest`. Returns the decoded size in bytes, or -1
 * when the header is not a valid ARX stream or the stream is damaged.
 *
 * The caller gives no sizes: the stream's own header bounds the source, and `dest` must
 * have room for the decoded size rounded up to a whole word. The areas may overlap, with
 * the packed data at the end of the area that receives the expanded data, as the file
 * layer of the original placed them. The original then moved the unread rest of the
 * stream to free memory after the game's work area once the output caught up with it.
 * Here an overlapping stream is copied to a block of its own before it is expanded.
 */
int x1_xglArxExtract(u32 *dest, u32 *src) {
    u32 size;
    u32 packed_size;
    size_t source_words;
    size_t output_words;
    u32 *copy;
    int result;

    if (src[ARX_MAGIC_WORD] != ARX_MAGIC || src[ARX_FLAGS_WORD] != 0)
        return -1;
    size = src[ARX_SIZE_WORD];
    packed_size = src[ARX_PAYLOAD_SIZE_WORD];
    if (size > (u32)INT32_MAX - 3)
        return -1;
    source_words = packed_size / 4;
    output_words = ((size_t)size + 3) / 4;
    if (dest + output_words <= src || src + source_words <= dest)
        return arx_expand(dest, output_words * 4, src, source_words);
    copy = malloc(source_words * 4 + 4);
    if (copy == 0)
        return -1;
    memcpy(copy, src, source_words * 4);
    result = arx_expand(dest, output_words * 4, copy, source_words);
    free(copy);
    return result;
}
