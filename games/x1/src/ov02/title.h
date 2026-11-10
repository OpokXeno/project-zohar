/*
 * TU-local declarations of ov02/tu002 (src/ov02/title.c).
 */

#ifndef SRC_OV02_TITLE_H
#define SRC_OV02_TITLE_H

#include "shared.h"

/*
 * One snow particle. The original kept 256 of these at a fixed address, 16 bytes apart, and
 * used the first ten bytes. Positions and steps have 4 fraction bits. The names are those
 * of the original record: x is the horizontal position, z the vertical one, y the
 * horizontal step per frame, depth the vertical step per frame and speed the edge length
 * of the particle's square.
 */
typedef struct TitleParticleView {
    u16 x;
    s16 z;
    s16 y;
    s16 depth;
    s16 speed;
    u8 unmodeled_0a[6];
} TitleParticleView;

#endif /* SRC_OV02_TITLE_H */
