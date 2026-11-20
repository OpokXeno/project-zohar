#ifndef INCLUDE_MAIN_TIWATER_H
#define INCLUDE_MAIN_TIWATER_H

/* Functions of src/main/TiWater.c that other files call. */

#include "shared.h"

struct PxyHeader;

void x2_tiWaterSceneLoop(void);
void x2_tiWaterInitStudio(void);
void x2_tiWaterObjectUpdate(struct PxyHeader *header, int stepMode);
f32 x2_tiWaterVectorAngle(f32 x, f32 y);

#endif /* INCLUDE_MAIN_TIWATER_H */
