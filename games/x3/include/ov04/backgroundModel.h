/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_BACKGROUNDMODEL_H
#define INCLUDE_OV04_BACKGROUNDMODEL_H

#include "ov04/board.h"

/* Functions of ov04/backgroundModel.c that other OV04 files call. */
void x3_backgroundModelSet(short kind);
void x3_backgroundFadeUpdate(void);
void x3_backgroundFadeColorShown(Vector4 *out, f32 r);
void x3_edgeBuffersReset(void);

#endif
