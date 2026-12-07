/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). Shared types of
 * src/main/seft.c. */
#ifndef INCLUDE_MAIN_SEFT_H
#define INCLUDE_MAIN_SEFT_H

/* Types owned by main/seft and shared with other TUs (unified 2026-11-20 from the TU-local copies; offsets measured
 * with the compiler). */

#include "shared.h"

/* One 8-byte record of a keyed track: the key is compared with the integer
 * time, 0x1000 ends the track, nextKeyIndex is the index of the next key (-1 when the
 * track stops there), sampleValue is the sample the key holds. */
typedef struct SefTrackKey {
    short key;
    unsigned short nextKeyIndex;
    float sampleValue;
} SefTrackKey;

#endif /* INCLUDE_MAIN_SEFT_H */
