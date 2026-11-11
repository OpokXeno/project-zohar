#include "common.h"
#include "shared.h"
#include "tch.h"
#include "main/fcv2.h"
#include "main/play.h"
#include "main/tch.h"
#include "x1_script_mem.h"

/*
 * The records of the time charts with real curve pointers. The original turned the offsets
 * of a chart into addresses in place the first time the chart was used (getInfoAddr). The
 * port keeps the chart's bytes and builds, beside it, one PlayTCHCurveSet per record whose
 * curves[] point into the chart. A few charts are kept: an event uses one at a time.
 */
#define TCH_CACHE_COUNT 8

typedef struct TchSideTable {
    const TimeChart *chart;
    int recordCount;
    PlayTCHCurveSet **records; /* recordCount entries, in one allocation with the records */
} TchSideTable;

static TchSideTable sideTables[TCH_CACHE_COUNT];
static int nextSideTable;

/* The record after entry. */
static const TchEntry *nextEntry(const TchEntry *entry) {
    return (const TchEntry *)&entry->pointerOffsets[entry->wordCount];
}

/* Whether the fixed part and the curve offsets of entry lie in the game's memory. */
static int entryReadable(const TchEntry *entry) {
    return x1_script_ptr_ok(entry, offsetof(TchEntry, pointerOffsets)) &&
           x1_script_ptr_ok(entry, offsetof(TchEntry, pointerOffsets) + (size_t)entry->wordCount * sizeof(u32));
}

/* The name of a record: its offset added to the chart's address. */
static const char *entryName(const TimeChart *chart, const TchEntry *entry) {
    return (const char *)chart + entry->nameOffset;
}

static void freeSideTable(TchSideTable *table) {
    free(table->records);
    table->chart = 0;
    table->recordCount = 0;
    table->records = 0;
}

/*
 * Builds the side table of chart: for each record a PlayTCHCurveSet whose count is the
 * record's word count and whose curves are the chart's address plus each curve offset. Then
 * marks the chart. Records that do not lie in the game's memory end the table.
 */
static TchSideTable *getInfoAddr(TimeChart *chart) {
    TchSideTable *table = 0;
    const TchEntry *entry;
    size_t bytes;
    unsigned char *cursor;
    int count;
    int i;
    int j;

    for (i = 0; i < TCH_CACHE_COUNT; i++) {
        if (sideTables[i].chart == chart) {
            table = &sideTables[i];
            freeSideTable(table);
            break;
        }
    }
    if (table == 0) {
        table = &sideTables[nextSideTable];
        nextSideTable = (nextSideTable + 1) % TCH_CACHE_COUNT;
        freeSideTable(table);
    }

    /* Measure the records that can be read. */
    count = 0;
    bytes = 0;
    entry = chart->records;
    while (count < chart->recordCount && entryReadable(entry)) {
        bytes += offsetof(PlayTCHCurveSet, curves) + (size_t)entry->wordCount * sizeof(FCV2Value *);
        bytes = (bytes + sizeof(void *) - 1) & ~(sizeof(void *) - 1);
        count++;
        entry = nextEntry(entry);
    }

    table->records = malloc((size_t)count * sizeof(PlayTCHCurveSet *) + bytes + sizeof(PlayTCHCurveSet));
    if (table->records == 0) {
        return 0;
    }
    table->chart = chart;
    table->recordCount = count;
    cursor = (unsigned char *)(table->records + count);
    entry = chart->records;
    for (i = 0; i < count; i++) {
        PlayTCHCurveSet *set = (PlayTCHCurveSet *)cursor;
        size_t size = offsetof(PlayTCHCurveSet, curves) + (size_t)entry->wordCount * sizeof(FCV2Value *);

        memset(set, 0, offsetof(PlayTCHCurveSet, curves));
        set->count = entry->wordCount;
        for (j = 0; j < entry->wordCount; j++) {
            set->curves[j] = (FCV2Value *)((unsigned char *)chart + entry->pointerOffsets[j]);
        }
        table->records[i] = set;
        cursor += (size + sizeof(void *) - 1) & ~(sizeof(void *) - 1);
        entry = nextEntry(entry);
    }
    chart->relocated = 1;
    return table;
}

/* The side table of chart, built when the chart's bytes have not been read yet. */
static TchSideTable *chartSideTable(TimeChart *chart) {
    int i;

    if (chart->relocated != 0) {
        for (i = 0; i < TCH_CACHE_COUNT; i++) {
            if (sideTables[i].chart == chart) {
                return &sideTables[i];
            }
        }
    }
    return getInfoAddr(chart);
}

/*
 * Returns the index of the first record whose name matches name over length bytes (a negative
 * length uses strlen(name)), or -1.
 */
int x1_TCH_getInfoID(TimeChart *chart, const char *name, int length) {
    TchSideTable *table;
    int index;
    int searchLength;
    const TchEntry *entry;

    /* The original read the chart of a script that loaded none. */
    if (chart == 0 || !x1_script_ptr_ok(chart, offsetof(TimeChart, records))) {
        return -1;
    }
    searchLength = length;
    table = chartSideTable(chart);
    if (table == 0) {
        return -1;
    }
    if (searchLength < 0) {
        searchLength = strlen(name);
    }
    entry = chart->records;
    for (index = 0; index < table->recordCount; index++) {
        if (strncmp(entryName(chart, entry), name, searchLength) == 0) {
            return index;
        }
        entry = nextEntry(entry);
    }
    return -1;
}

/* Returns the record at index, or 0 when index is out of range. */
PlayTCHCurveSet *x1_TCH_getInfo(void *timeChart, int index) {
    TimeChart *chart = timeChart;
    TchSideTable *table;

    if (chart == 0 || !x1_script_ptr_ok(chart, offsetof(TimeChart, records))) {
        return 0;
    }
    table = chartSideTable(chart);
    if (table == 0 || index < 0 || index >= chart->recordCount || index >= table->recordCount) {
        return 0;
    }
    return table->records[index];
}
