/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_EFFECT_RECORD_H
#define INCLUDE_OV04_EFFECT_RECORD_H

#include "shared.h"

typedef struct GroupCode {
    u8 effectByteA;
    u8 effectByteB;
} GroupCode;

/* The World.Dat table (the stage groups), loaded by loadingScreenRun. Not sure what the unused header bytes hold. */
typedef struct WorldTable {
    unsigned char unmodeled_00[2];
    s16 shownGroupCount; /* 0x02: also set to the number of displayed stage groups */
    unsigned char unmodeled_04[0xC];
    s16 groupCounts[10];      /* 0x10: number of stages in each group */
    GroupCode groupCodes[10]; /* 0x24: the two-letter code of each group (TU, PZ, AT, TM, MZ, PN, QS, RC, ED, EX) */
    unsigned char groupTexts[10][0x20]; /* 0x38: group names, including the extra group at +0x138 */
} WorldTable;

extern WorldTable *x3_gWorldTable;

#endif
