/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_XZSEGMENTBOX_H
#define INCLUDE_MAIN_XZSEGMENTBOX_H

#include "main/xenoActor.h"

/* Motion ids from 50 up select table 1, lower ids table 0. */
void x3_XenoActorSetMotion(XenoActor *actor, float scale, int motion);
int x3_XenoActorIsMotion(XenoActor *actor, int motion);

#endif /* INCLUDE_MAIN_XZSEGMENTBOX_H */
