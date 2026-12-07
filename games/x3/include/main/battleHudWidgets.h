/* header_harvest: hand-maintained (the pointer ring of the battle HUD helpers). */
#ifndef INCLUDE_MAIN_BATTLEHUDWIDGETS_H
#define INCLUDE_MAIN_BATTLEHUDWIDGETS_H

#include "shared.h"

/* A point of the screen, 8-aligned: passed by value in one register with a doubleword load. */
typedef struct PointerRingOrigin {
    f32 x;
    f32 y;
    long long align[0];
} PointerRingOrigin;

void x3_pointerRingSetOrigin(PointerRingOrigin origin);

#endif /* INCLUDE_MAIN_BATTLEHUDWIDGETS_H */
