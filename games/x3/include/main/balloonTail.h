/* header_harvest: hand-maintained (types of the balloon tail geometry). */
#ifndef INCLUDE_MAIN_BALLOONTAIL_H
#define INCLUDE_MAIN_BALLOONTAIL_H

#include "shared.h"

/* A 2D point of the balloon geometry. */
typedef struct Corner {
    f32 x;
    f32 y;
} Corner;

/* The tail of a balloon (0x80 bytes in the original, with 16-byte blocks for each point): the edge points on the
 * balloon box, the two inset points of each, the results for the primary and secondary edge and the speaker point. */
typedef struct BalloonTailState {
    Corner primaryDest[2];
    Corner gateDest[2];
    Corner secondaryDest[2];
    s32 primaryResult;
    s32 secondaryResult;
    s32 valid;
    s32 tailKind;
    Corner primarySource;
    Corner gateSource;
    Corner secondarySource;
    Corner sourceSnapshot;
} BalloonTailState;

/* The balloon rectangle is left, top, right, bottom. */
s32 x3_balloonTailStateBuild(BalloonTailState *tailState, const f32 *balloonRect, const Corner *speakerPoint,
                             s32 tailKind);

#endif /* INCLUDE_MAIN_BALLOONTAIL_H */
