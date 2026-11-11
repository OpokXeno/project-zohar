/* The game's file layer on the virtual file system, against the converted pack: lookups,
 * synchronous and queued reads with their return values and callback events, streams, the
 * clock, the expander of packed data, timer 0, the disc check and the hard disk layer.
 *
 * The expected values come from the original code of main/xgl_cd.c:
 *   - a synchronous read returns the file size rounded up to 2048 bytes and reports
 *     LOOKUP, SIZE (rounded), PROGRESS, DONE(0)
 *   - an asynchronous read that starts returns the exact file size and reports LOOKUP and
 *     SIZE at once, then PROGRESS_ASYNC on each turn of the service thread (at least once)
 *     and DONE with the number of requests still queued
 *   - an asynchronous read while another one runs returns 0 and reports nothing until its
 *     turn comes, a synchronous read at that time returns -3
 *   - a missing file returns -1 after LOOKUP, with no further event
 *   - a queued request whose file is missing ends the chain: the requests behind it wait
 *     until a later read completes
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/xgl_cd.h"
#include "main/xgl_hdd.h"
#include "main/xgl_thread.h"
#include "main/xgl_timer0.h"
#include "x1_files.h"
#include "zohar/zfs.h"
#include "zohar/zp.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define FONT_PATH "data\\font1.tex"
#define MISSING_PATH "data\\no_such_file.bin"
#define STREAM_PATH "data\\movie\\small\\mvs2027.ipu"
#define SECTOR 2048
#define GUARD 64
#define GUARD_BYTE 0x5a
#define MAX_EVENTS 4096
#define MAX_TURNS 200000

/* Functions of the ported files that no shared header declares. */
CdCompletionCallback *x1_xglCdSetCallback(CdCompletionCallback *new_callback);
void x1_xglCdReadCancel(void);
int x1_xglCdDiskCheck(void);
void x1_xglCdLoadOverlay(int overlay);
int x1_xglCdStreamRead(CdStreamParam *stream, unsigned char *buffer, int bytes);
int x1_xglCdGetFileData(const char *path, CdFilePosition *file_position);
void x1_xglCdSifLoadModule(const char *path, const char *args);
int x1_xglHddCheck2(void);
int x1_xglHddInstall(int (*callback)(int stage, int value, void *param), void *param);

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
unsigned char x1_PadData[0x68];
static int overlay_loads[8];
static int overlay_load_count;

void x1_overlay_load(int overlay) {
    if (overlay_load_count < 8)
        overlay_loads[overlay_load_count] = overlay;
    overlay_load_count++;
}

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* ---- The event log of the completion callbacks ---- */
typedef struct Event {
    int who, event, value;
} Event;
static Event events[MAX_EVENTS];
static int event_count;
static char lookup_names[MAX_EVENTS][64];

static void record(int who, int event, int value) {
    if (event_count < MAX_EVENTS) {
        events[event_count].who = who;
        events[event_count].event = event;
        events[event_count].value = value;
        if (event == CD_EVENT_LOOKUP)
            snprintf(lookup_names[event_count], sizeof(lookup_names[0]), "%s", x1_xglCdLookupName());
    }
    event_count++;
}
static void callback_a(int event, int value) {
    record('A', event, value);
}
static void callback_b(int event, int value) {
    record('B', event, value);
}
static void callback_c(int event, int value) {
    record('C', event, value);
}
static void callback_global(int event, int value) {
    record('G', event, value);
}

/* Removes repeated progress events of one request, so that a sequence can be compared
 * whatever the number of turns the read took. Returns the new count. */
static int collapse_progress(void) {
    int out = 0;
    for (int i = 0; i < event_count && i < MAX_EVENTS; i++) {
        if (out > 0 && events[i].event == CD_EVENT_PROGRESS_ASYNC && events[out - 1].event == CD_EVENT_PROGRESS_ASYNC &&
            events[out - 1].who == events[i].who) {
            events[out - 1].value = events[i].value;
            continue;
        }
        events[out] = events[i];
        memmove(lookup_names[out], lookup_names[i], sizeof(lookup_names[0]));
        out++;
    }
    return out;
}

static void expect_event(int index, int who, int event, int value, int line) {
    checks++;
    if (index >= event_count || events[index].who != who || events[index].event != event ||
        events[index].value != value) {
        failures++;
        if (index >= event_count)
            printf("FAILED line %d: event %d is missing, expected %c %d %d\n", line, index, who, event, value);
        else
            printf("FAILED line %d: event %d is %c %d %d, expected %c %d %d\n", line, index, events[index].who,
                   events[index].event, events[index].value, who, event, value);
    }
}
#define EXPECT_EVENT(index, who, event, value) expect_event(index, who, event, value, __LINE__)

static int round_sector(int bytes) {
    return (bytes + SECTOR - 1) & -SECTOR;
}

/* A buffer of the sector-rounded size with guard bytes behind it. */
static unsigned char *guarded_buffer(int size) {
    unsigned char *buffer = malloc((size_t)round_sector(size) + GUARD);
    memset(buffer, GUARD_BYTE, (size_t)round_sector(size) + GUARD);
    return buffer;
}

/* The file's bytes, zeros up to the sector boundary and an untouched guard. */
static int buffer_matches(const unsigned char *buffer, const unsigned char *reference, int size) {
    if (memcmp(buffer, reference, (size_t)size) != 0)
        return 0;
    for (int i = size; i < round_sector(size); i++)
        if (buffer[i] != 0)
            return 0;
    for (int i = 0; i < GUARD; i++)
        if (buffer[round_sector(size) + i] != GUARD_BYTE)
            return 0;
    return 1;
}

/* Lets the other threads run until the reader is idle. Returns the number of turns. */
static int wait_idle(void) {
    int turns = 0;
    while (x1_xglCdSync() != 0 && turns < MAX_TURNS) {
        x1_xglSleep();
        turns++;
    }
    return turns;
}

static ZfsSystem *files;
static unsigned char *reference;
static int reference_size;

static void test_lookup_and_sizes(void) {
    char slashes[] = "data/font1.tex";
    CdFilePosition position;

    CHECK_INT(x1_xglCdGetFileSize(FONT_PATH), reference_size);
    /* '/' is accepted as a separator, and the caller's string keeps its form. */
    CHECK_INT(x1_xglCdGetFileSize(slashes), reference_size);
    CHECK(strcmp(slashes, "data/font1.tex") == 0);
    CHECK(strcmp(x1_xglCdLookupName(), FONT_PATH) == 0);
    /* The comparison keeps the case. */
    CHECK_INT(x1_xglCdGetFileSize("DATA\\FONT1.TEX"), -1);
    CHECK_INT(x1_xglCdGetFileSize(MISSING_PATH), -1);
    CHECK_INT(x1_xglCdGetFileData(FONT_PATH, &position), 0);
    CHECK_INT(position.size_bytes, reference_size);
    CHECK_INT(position.stored_bytes, reference_size);
    CHECK_INT(position.source, CD_SOURCE_DISC);
    CHECK_INT(position.packed, 0);
    CHECK_INT(x1_xglCdGetFileData(MISSING_PATH, &position), -1);
}

static void test_synchronous_read(void) {
    unsigned char *buffer = guarded_buffer(reference_size);
    CdCompletionCallback *previous;
    int rounded = round_sector(reference_size);

    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, buffer, 0, callback_a), rounded);
    CHECK(buffer_matches(buffer, reference, reference_size));
    CHECK_INT(event_count, 4);
    EXPECT_EVENT(0, 'A', CD_EVENT_LOOKUP, 0);
    CHECK(strcmp(lookup_names[0], FONT_PATH) == 0);
    EXPECT_EVENT(1, 'A', CD_EVENT_SIZE, rounded);
    EXPECT_EVENT(2, 'A', CD_EVENT_PROGRESS, reference_size);
    EXPECT_EVENT(3, 'A', CD_EVENT_DONE, 0);
    CHECK_INT(x1_xglCdSync(), 0);

    /* The selectors: 1 and 2 report nothing, 0 reports to the global callback. */
    event_count = 0;
    memset(buffer, GUARD_BYTE, (size_t)rounded);
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, buffer, 0, CD_NOTIFY_NONE), rounded);
    CHECK(buffer_matches(buffer, reference, reference_size));
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, buffer, 0, CD_NOTIFY_NONE_2), rounded);
    CHECK_INT(event_count, 0);
    /* Bit 1 of the mode asked for packed data as stored. The data is the same now. */
    memset(buffer, GUARD_BYTE, (size_t)rounded);
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, buffer, 2, CD_NOTIFY_NONE), rounded);
    CHECK(buffer_matches(buffer, reference, reference_size));
    CHECK_INT(event_count, 0);
    previous = x1_xglCdSetCallback(callback_global);
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, buffer, 0, CD_NOTIFY_GLOBAL), rounded);
    CHECK_INT(event_count, 4);
    EXPECT_EVENT(3, 'G', CD_EVENT_DONE, 0);
    CHECK(x1_xglCdSetCallback(previous) == callback_global);

    /* A part: one sector from the second sector on. The return value stays the file's size. */
    if (reference_size > 3 * SECTOR) {
        event_count = 0;
        memset(buffer, GUARD_BYTE, (size_t)rounded);
        CHECK_INT(x1_xglCdReadFilePart(FONT_PATH, buffer, 0, callback_a, SECTOR, SECTOR), rounded);
        CHECK(memcmp(buffer, reference + SECTOR, SECTOR) == 0);
        CHECK_INT(buffer[SECTOR], GUARD_BYTE);
        EXPECT_EVENT(1, 'A', CD_EVENT_SIZE, SECTOR);
        EXPECT_EVENT(2, 'A', CD_EVENT_PROGRESS, SECTOR);
    }

    /* A missing file: the lookup is reported and nothing else. */
    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(MISSING_PATH, buffer, 0, callback_a), -1);
    CHECK_INT(event_count, 1);
    EXPECT_EVENT(0, 'A', CD_EVENT_LOOKUP, 0);
    CHECK(strcmp(lookup_names[0], MISSING_PATH) == 0);
    CHECK_INT(x1_xglCdSync(), 0);
    free(buffer);
}

static void test_queued_reads(void) {
    unsigned char *first = guarded_buffer(reference_size);
    unsigned char *second = guarded_buffer(reference_size);
    unsigned char *third = guarded_buffer(reference_size);
    int rounded = round_sector(reference_size);
    int count;
    int turns;

    /* Two requests: the first starts, the second waits in the queue. */
    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, first, 1, callback_a), reference_size);
    CHECK_INT(event_count, 2);
    CHECK(x1_xglCdSync() != 0);
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, second, 1, callback_b), 0);
    CHECK_INT(event_count, 2);
    /* A synchronous read cannot start while the reader is busy. */
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, third, 0, callback_c), -3);
    CHECK_INT(event_count, 2);
    turns = wait_idle();
    CHECK(turns >= 2 && turns < MAX_TURNS);
    CHECK(buffer_matches(first, reference, reference_size));
    CHECK(buffer_matches(second, reference, reference_size));
    count = collapse_progress();
    CHECK_INT(count, 8);
    EXPECT_EVENT(0, 'A', CD_EVENT_LOOKUP, 0);
    EXPECT_EVENT(1, 'A', CD_EVENT_SIZE, rounded);
    EXPECT_EVENT(2, 'A', CD_EVENT_PROGRESS_ASYNC, reference_size);
    EXPECT_EVENT(3, 'A', CD_EVENT_DONE, 1);
    EXPECT_EVENT(4, 'B', CD_EVENT_LOOKUP, 0);
    EXPECT_EVENT(5, 'B', CD_EVENT_SIZE, rounded);
    EXPECT_EVENT(6, 'B', CD_EVENT_PROGRESS_ASYNC, reference_size);
    EXPECT_EVENT(7, 'B', CD_EVENT_DONE, 0);
    printf("queued reads: %d turns of the service thread, %d events\n", turns, event_count);

    /* A missing file that is not queued fails at once. */
    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(MISSING_PATH, first, 1, callback_a), -1);
    CHECK_INT(event_count, 1);
    CHECK_INT(x1_xglCdSync(), 0);

    /* A missing file in the queue: its lookup is reported, the reader becomes idle and the
     * request behind it waits until a later read completes. */
    event_count = 0;
    memset(second, GUARD_BYTE, (size_t)rounded);
    memset(third, GUARD_BYTE, (size_t)rounded);
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, first, 1, callback_a), reference_size);
    CHECK_INT(x1_xglCdReadFileCallback(MISSING_PATH, second, 1, callback_b), 0);
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, third, 1, callback_c), 0);
    wait_idle();
    for (int i = 0; i < 8; i++)
        x1_xglSleep();
    count = collapse_progress();
    CHECK_INT(count, 5);
    EXPECT_EVENT(3, 'A', CD_EVENT_DONE, 2);
    EXPECT_EVENT(4, 'B', CD_EVENT_LOOKUP, 0);
    CHECK_INT(third[0], GUARD_BYTE);
    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, second, 1, callback_b), reference_size);
    wait_idle();
    count = collapse_progress();
    CHECK_INT(count, 8);
    EXPECT_EVENT(3, 'B', CD_EVENT_DONE, 1);
    EXPECT_EVENT(4, 'C', CD_EVENT_LOOKUP, 0);
    EXPECT_EVENT(7, 'C', CD_EVENT_DONE, 0);
    CHECK(buffer_matches(third, reference, reference_size));

    /* Cancelling drops the read in progress and the queue, with no further event. */
    event_count = 0;
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, first, 1, callback_a), reference_size);
    CHECK_INT(x1_xglCdReadFileCallback(FONT_PATH, second, 1, callback_b), 0);
    x1_xglCdReadCancel();
    CHECK_INT(x1_xglCdSync(), 0);
    for (int i = 0; i < 8; i++)
        x1_xglSleep();
    CHECK_INT(event_count, 2);
    free(first);
    free(second);
    free(third);
}

static void test_stream(void) {
    enum { RING_BYTES = 16 * SECTOR, STEP = 4 * SECTOR };
    static unsigned char ring[RING_BYTES];
    static unsigned char expected[STEP];
    static unsigned char direct[STEP];
    CdStreamParam stream;
    ZfsFile *file = zfs_open(files, STREAM_PATH);
    const char *path = file ? STREAM_PATH : FONT_PATH;
    unsigned char *data;
    int size;
    int consumed = 0;
    int steps = 0;

    if (!file)
        file = zfs_open(files, FONT_PATH);
    size = (int)zfs_size(file);
    data = calloc(1, (size_t)size + RING_BYTES);
    CHECK_INT(zfs_read(file, 0, data, size), 0);
    zfs_close(file);

    memset(&stream, 0xff, sizeof(stream));
    x1_xglCdStreamParamInit(&stream);
    CHECK_INT(stream.descriptor, -1);
    CHECK(stream.ring.buffer == 0 && stream.xss == 0);
    CHECK_INT(x1_xglCdStreamClose(&stream), 0);
    CHECK_INT(x1_xglCdStreamOpen(&stream, MISSING_PATH), -1);
    CHECK_INT(x1_xglCdSync(), 0);

    stream.ring.buffer = ring;
    stream.ring.capacity = RING_BYTES;
    CHECK_INT(x1_xglCdStreamOpen(&stream, path), 0);
    CHECK_INT(stream.file_byte_count, size);
    CHECK_INT(stream.remaining, size);
    CHECK_INT(stream.ring_size, SECTOR);
    CHECK_INT(stream.state, 0);
    CHECK_INT(stream.iop_buffer, 0);
    CHECK(stream.descriptor >= 0);
    /* An open stream keeps the reader busy: ordinary reads are refused, queued or not. */
    CHECK(x1_xglCdSync() != 0);
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, ring, 0, CD_NOTIFY_NONE), -3);
    CHECK_INT(x1_xglCdReadFile(FONT_PATH, ring, 1, CD_NOTIFY_NONE), -3);

    /* The consumer frees a step of the ring and the call refills it, around the wrap, until
     * the file ends. The sectors past the end of the file are zero. */
    while (stream.remaining > 0 && steps < 100000) {
        int at = stream.ring.write_position;
        CHECK_INT(x1_xglCdStreamReadRing(&stream, STEP - 100), 0);
        CHECK_INT(stream.ring.write_position, (at + STEP) % RING_BYTES);
        CHECK_INT(stream.ring.read_position, stream.ring.write_position);
        if (memcmp(ring + at, data + consumed, STEP) != 0) {
            CHECK(!"the ring holds the file's next sectors");
            break;
        }
        consumed += STEP;
        steps++;
    }
    CHECK(consumed >= size && consumed < size + STEP);
    CHECK_INT(stream.state, 1);
    CHECK_INT(stream.remaining, 0);

    /* After a rewind the service thread refills the ring on its own turns. */
    CHECK_INT(x1_xglCdStreamRewind(&stream), 0);
    CHECK_INT(stream.state, 0);
    CHECK_INT(stream.remaining, size);
    memset(ring, GUARD_BYTE, sizeof(ring));
    stream.ring.write_position = 0;
    stream.ring.read_position = STEP;
    for (int i = 0; i < 4; i++)
        x1_xglSleep();
    CHECK_INT(stream.ring.write_position, STEP);
    CHECK(memcmp(ring, data, STEP) == 0);
    CHECK_INT(ring[STEP], GUARD_BYTE);
    CHECK_INT(stream.remaining, size - STEP > 0 ? size - STEP : 0);

    /* A direct read continues at the stream's position. */
    memcpy(expected, data + STEP, STEP);
    CHECK_INT(x1_xglCdStreamRead(&stream, direct, STEP), STEP);
    CHECK(memcmp(direct, expected, STEP) == 0);

    CHECK_INT(x1_xglCdStreamClose(&stream), 0);
    CHECK_INT(stream.descriptor, -1);
    CHECK_INT(x1_xglCdSync(), 0);
    CHECK_INT(x1_xglCdStreamClose(&stream), 0);
    printf("stream: %s, %d bytes, %d ring steps\n", path, size, steps);
    free(data);
}

static void test_clock(void) {
    static const unsigned int samples[] = {0u,         1u,          59u,        86399u,    86400u,
                                           5097600u,   5184000u,    31622399u,  31622400u, 131329496u,
                                           847000000u, 1262304000u, 3155759999u};
    XglClock clock;
    XglClock now;
    ZpDateTime host;
    unsigned int game_seconds;
    long long difference;

    for (unsigned int i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        memset(&clock, 0, sizeof(clock));
        x1_xglClockUInt2DayTime(&clock, samples[i]);
        CHECK_INT(x1_xglClockDayTime2UInt(&clock), samples[i]);
    }
    for (unsigned int seconds = 0; seconds < 3155760000u - 86400u * 37u; seconds += 86400u * 37u + 3601u) {
        x1_xglClockUInt2DayTime(&clock, seconds);
        if (x1_xglClockDayTime2UInt(&clock) != seconds || clock.month < 1 || clock.month > 12 || clock.day < 1 ||
            clock.day > 31) {
            CHECK(!"the conversions agree for every sampled time");
            break;
        }
    }
    x1_xglClockUInt2DayTime(&clock, 0);
    CHECK(clock.year == 2000 && clock.month == 1 && clock.day == 1 && clock.hour == 0 && clock.second == 0);
    /* 2004-02-29 12:34:56 is 1520 days after the base date. */
    clock.year = 2004, clock.month = 2, clock.day = 29, clock.hour = 12, clock.minute = 34, clock.second = 56;
    CHECK_INT(x1_xglClockDayTime2UInt(&clock), 1520u * 86400u + 12u * 3600u + 34u * 60u + 56u);
    x1_xglClockUInt2DayTime(&now, 1520u * 86400u + 86400u);
    CHECK(now.year == 2004 && now.month == 3 && now.day == 1);

    /* The reading: plain numbers with the full year, taken from the host's local time. */
    memset(&now, 0xff, sizeof(now));
    x1_xglClockRead(&now);
    zp_wall_clock(&host);
    CHECK_INT(now.status, 0);
    CHECK(now.year >= 2000 && now.year <= 2099 && now.month >= 1 && now.month <= 12 && now.day >= 1 && now.day <= 31);
    CHECK(now.hour <= 23 && now.minute <= 59 && now.second <= 59);
    clock.status = 0;
    clock.year = (unsigned short)host.year, clock.month = (unsigned char)host.month;
    clock.day = (unsigned char)host.day, clock.hour = (unsigned char)host.hour;
    clock.minute = (unsigned char)host.minute, clock.second = (unsigned char)host.second;
    game_seconds = x1_xglClockDayTime2UInt(&now);
    difference = (long long)x1_xglClockDayTime2UInt(&clock) - (long long)game_seconds;
    CHECK(difference >= 0 && difference <= 5);
    printf("clock: %04d-%02d-%02d %02d:%02d:%02d, %u seconds since 2000\n", now.year, now.month, now.day, now.hour,
           now.minute, now.second, game_seconds);
}

/* ---- A small packer for the expander's test ---- */
typedef struct BitWriter {
    u32 *words;
    int count;
    int bit_word;
    int bits_used;
} BitWriter;

static void put_bit(BitWriter *w, u32 bit) {
    if (w->bits_used == 32) {
        w->bit_word = w->count++;
        w->words[w->bit_word] = 0;
        w->bits_used = 0;
    }
    w->words[w->bit_word] |= (bit & 1u) << (31 - w->bits_used);
    w->bits_used++;
}

/* Packs words with the given table. Returns the number of words of the packed stream. */
static int pack_words(u32 *out, const u32 *input, int words, const u32 table[30]) {
    BitWriter w = {out + 34, 0, 0, 32};

    out[0] = 0x00585241;
    out[1] = (u32)words * 4;
    out[3] = 0;
    memcpy(out + 4, table, 30 * sizeof(u32));
    for (int i = 0; i < words; i++) {
        int index = -1;
        for (int t = 0; t < 30 && index < 0; t++)
            if (table[t] == input[i])
                index = t;
        if (index < 0) {
            put_bit(&w, 0);
            w.words[w.count++] = input[i];
        } else {
            int group = index < 2 ? 1 : index < 6 ? 2 : index < 14 ? 3 : 4;
            int base = (1 << group) - 2;
            put_bit(&w, 1);
            for (int g = 1; g < group; g++)
                put_bit(&w, 1);
            put_bit(&w, 0);
            for (int b = group; b > 0; b--)
                put_bit(&w, (u32)((index - base) >> (b - 1)));
        }
    }
    out[2] = (u32)(34 + w.count) * 4;
    return 34 + w.count;
}

static void test_expander(void) {
    /* A stream built by hand: six words, coded as table entry 0 (bits 100), a literal
     * (bit 0 and the next whole word), entry 1 (101), entry 2 (11000), entry 29 (111101111)
     * and entry 0 again (100). The 24 bits fill the first stream word from the top. */
    static const u32 expected[6] = {0xAAAAAAAA, 0x12345678, 0xBBBBBBBB, 0xCCCCCCCC, 0xDDDDDDDD, 0xAAAAAAAA};
    u32 packed[36];
    u32 output[8];
    u32 overlap[40];
    enum { WORDS = 3000 };
    static u32 input[WORDS];
    static u32 stream[34 + WORDS * 2];
    static u32 decoded[WORDS + 1];
    static u32 in_place[WORDS + 34 + WORDS * 2];
    u32 table[30];
    u32 seed = 12345;
    int stream_words;
    int offset;

    memset(packed, 0, sizeof(packed));
    packed[0] = 0x00585241;
    packed[1] = 24;
    packed[2] = sizeof(packed);
    packed[3] = 0;
    packed[4] = 0xAAAAAAAA;
    packed[5] = 0xBBBBBBBB;
    packed[6] = 0xCCCCCCCC;
    packed[4 + 29] = 0xDDDDDDDD;
    packed[34] = 0x8B8F7C00;
    packed[35] = 0x12345678;
    memset(output, 0x77, sizeof(output));
    CHECK_INT(x1_xglArxExtract(output, packed), 24);
    CHECK(memcmp(output, expected, sizeof(expected)) == 0);
    CHECK_INT(output[6], 0x77777777);
    CHECK_INT(x1_xglArxExtractBounded(output, 24, packed, sizeof(packed)), 24);
    CHECK_INT(x1_xglArxExtractBounded(output, 20, packed, sizeof(packed)), -1);
    CHECK_INT(x1_xglArxExtractBounded(output, 24, packed, sizeof(packed) - 4), -1);
    /* The packed data at the end of the area that receives the expanded data. */
    memcpy(overlap + 4, packed, sizeof(packed));
    CHECK_INT(x1_xglArxExtract(overlap, overlap + 4), 24);
    CHECK(memcmp(overlap, expected, sizeof(expected)) == 0);
    /* Not a packed stream: the signature or the flags word is wrong. */
    packed[3] = 1;
    CHECK_INT(x1_xglArxExtract(output, packed), -1);
    packed[3] = 0;
    packed[0] = 0x00585242;
    CHECK_INT(x1_xglArxExtract(output, packed), -1);

    /* A longer stream from the packer above, so that codes cross word boundaries. */
    for (int i = 0; i < 30; i++)
        table[i] = 0x2000u + (u32)i * 0x01010101u;
    for (int i = 0; i < WORDS; i++) {
        seed = seed * 1103515245u + 12345u;
        input[i] = (seed >> 16) % 5 == 0 ? seed : table[(seed >> 8) % 30];
    }
    stream_words = pack_words(stream, input, WORDS, table);
    decoded[WORDS] = 0x77777777;
    CHECK_INT(x1_xglArxExtract(decoded, stream), WORDS * 4);
    CHECK(memcmp(decoded, input, sizeof(input)) == 0);
    CHECK_INT(decoded[WORDS], 0x77777777);
    /* In place, as the original file layer laid a packed file out: the stream ends where
     * the expanded data ends. */
    offset = WORDS - stream_words;
    if (offset < 0)
        offset = 0;
    memcpy(in_place + offset, stream, (size_t)stream_words * 4);
    CHECK_INT(x1_xglArxExtract(in_place, in_place + offset), WORDS * 4);
    CHECK(memcmp(in_place, input, sizeof(input)) == 0);
    printf("expander: %d words packed into %d\n", WORDS, stream_words);
}

static int install_log[8][2];
static int install_count;
static int install_status;

static int install_callback(int stage, int value, void *param) {
    if (install_count < 8) {
        install_log[install_count][0] = stage;
        install_log[install_count][1] = value;
    }
    install_count++;
    *(int *)param = stage;
    return 0;
}

static void test_devices(void) {
    struct HddExistRequest exist = {-1, 0};
    struct HddCheckState state = {0};
    struct HddSaveRequest save = {0};
    int first;
    int second;
    uint64_t start;

    /* The dual-layer disc is always in the drive. */
    CHECK_INT(x1_xglCdDiskCheck(), CD_DISC_FLAGS_DUAL_LAYER);
    x1_xglCdSifLoadModule("sio2man", 0);

    /* Overlay 2 counts as loaded at start. */
    x1_xglCdLoadOverlay(2);
    CHECK_INT(overlay_load_count, 0);
    x1_xglCdLoadOverlay(1);
    x1_xglCdLoadOverlay(1);
    x1_xglCdLoadOverlay(2);
    CHECK_INT(overlay_load_count, 2);
    CHECK(overlay_loads[0] == 1 && overlay_loads[1] == 2);

    /* No hard disk: the values of the original for a disk that is not connected. */
    CHECK_INT(x1_xglHddMount(), -1);
    CHECK_INT(x1_xglHddCheck(), -1);
    CHECK_INT(x1_xglHddCheck2(), -1);
    CHECK_INT(x1_xglHddActivate(-1), 0);
    CHECK_INT(x1_xglHddMcLoadMount(), -1);
    CHECK_INT(x1_xglHddMcUmount(), -2);
    CHECK_INT(x1_xglHddMcExist(&exist), -1);
    CHECK_INT(x1_xglHddMcLoadCore(&save), -6);
    CHECK_INT(x1_xglHddMcGetFree(), -1);
    CHECK_INT(x1_xglHddMcCreate(&state), -1);
    CHECK_INT(x1_xglHddMcSave(&save), -1);
    CHECK_INT(x1_xglHddInstall(install_callback, &install_status), -1);
    CHECK_INT(install_count, 3);
    CHECK(install_log[0][0] == 0 && install_log[1][0] == 1 && install_log[2][0] == -2);
    CHECK_INT(install_status, -2);

    /* Timer 0 at the bus clock divided by 256: 576 ticks per millisecond, 16 bits. */
    CHECK_INT(x1_xglTimer0Get(), 0);
    x1_xglTimer0Reset(2);
    first = x1_xglTimer0Get();
    start = zp_time_ns();
    zp_sleep_until_ns(start + 20000000u);
    second = x1_xglTimer0Get();
    CHECK(first >= 0 && first <= 0xffff && second >= 0 && second <= 0xffff);
    CHECK(((second - first) & 0xffff) >= 20 * 576 - 64 && ((second - first) & 0xffff) < 60 * 576);
    printf("timer 0: %d ticks in 20 ms at 576 kHz\n", (second - first) & 0xffff);
}

/* ---- The four system threads ---- */
static int service_turns_of_others;

void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;) {
        service_turns_of_others++;
        x1_xglSleep();
    }
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;) {
        service_turns_of_others++;
        x1_xglSleep();
    }
}

void x1_ControlEntry(void *argument) {
    (void)argument;
    test_lookup_and_sizes();
    test_synchronous_read();
    test_queued_reads();
    test_stream();
    test_clock();
    test_expander();
    test_devices();
    zrt_coop_request_exit(0);
}

int main(void) {
    ZfsFile *file;
    FILE *probe = fopen(PACK_PATH, "rb");

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    file = zfs_open(files, FONT_PATH);
    if (!file) {
        printf("%s is not in the pack\n", FONT_PATH);
        return 1;
    }
    reference_size = (int)zfs_size(file);
    reference = malloc((size_t)reference_size);
    if (zfs_read(file, 0, reference, reference_size) != 0) {
        printf("cannot read %s directly\n", FONT_PATH);
        return 1;
    }
    zfs_close(file);
    printf("%s: %d bytes, %d rounded to sectors\n", FONT_PATH, reference_size, round_sector(reference_size));

    x1_files_set_system(files);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    printf("%d checks, %d failures, %d turns of the stand-in threads\n", checks, failures, service_turns_of_others);
    return failures ? 1 : 0;
}
