/*
 * TU-local declarations of main/tu152 (src/main/tch.c).
 */

#ifndef SRC_MAIN_TCH_H
#define SRC_MAIN_TCH_H

#include "shared.h"

/*
 * One variable-length record of a time chart, as the file stores it: the number of curves,
 * the offset of the record's name from the start of the chart, and the offset of each curve
 * from the start of the chart. Records follow each other, so the next one starts just past
 * the curve offsets: &entry->pointerOffsets[entry->wordCount].
 */
typedef struct TchEntry {
    u16 wordCount; /* +0x00: number of curve offsets that follow */
    unsigned char unmodeled_02[2];
    u32 nameOffset;        /* +0x04: offset of the record's name from the chart */
    u32 pointerOffsets[1]; /* +0x08: offsets of the record's FCV2 curves from the chart */
} TchEntry;

/*
 * A time chart resource (TCH). Its pointer is stored at PlayControl +0x08 (src/main/play.h).
 * The original relocated the offsets of the records into addresses in place and marked the
 * chart in `relocated`. The port leaves the offsets as they are: names are reached by adding
 * the chart's address, and the records with curve pointers live in a side table of tch.c.
 * `relocated` now marks that the side table of these bytes is built.
 */
typedef struct TimeChart {
    unsigned char unmodeled_00[3];
    signed char relocated; /* +0x03: zero until the records have been read */
    u16 recordCount;       /* +0x04 */
    unsigned char unmodeled_06[0x1a];
    TchEntry records[1]; /* +0x20 */
} TimeChart;

int x1_TCH_getInfoID(TimeChart *chart, const char *name, int length);

#endif
