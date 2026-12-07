/* header_harvest: hand-maintained (the pointer ring of the battle HUD helpers). */
#ifndef INCLUDE_MAIN_BATTLEHUDWIDGETS_H
#define INCLUDE_MAIN_BATTLEHUDWIDGETS_H

#include "shared.h"
#include "main/njPlane.h"

/* A point of the screen, 8-aligned: passed by value in one register with a doubleword load. */
typedef struct PointerRingOrigin {
    f32 x;
    f32 y;
    long long align[0];
} PointerRingOrigin;

void x3_pointerRingSetOrigin(PointerRingOrigin origin);

void x3_pointerRingSetActive(s32 active);

void x3_analysisPanelSetEnable(s32 enableCursor);

void x3_battleMessageClose(void);

s32 x3_battleMessageIsOpen(void);

void x3_battleMessageOpen(void);

void x3_battleMessageStart(s32 x, s32 y, const char *textSource);
void x3_battleMessageDraw(void);

/* The draw part of a label is a text record: x, y, size, the text looked up by scene link index and the tint. */
typedef NjTextRecord HudLabelDraw;

typedef struct HudLabel {
    HudLabelDraw draw; /* +0x00 */
    s32 kind;          /* +0x24 */
} HudLabel;

/* Draws one HUD label by its kind. The label is not changed: the text and the tint of the kind go into a copy. */
void x3_hudLabelDraw(const HudLabel *source);

#endif /* INCLUDE_MAIN_BATTLEHUDWIDGETS_H */
