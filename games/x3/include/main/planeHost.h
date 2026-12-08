#ifndef INCLUDE_MAIN_PLANEHOST_H
#define INCLUDE_MAIN_PLANEHOST_H

#include "main/listFrame.h"

/* The lined panel (a framed panel with ruled rows and an optional title) is the list frame record. */
typedef ListFrame LinedPanel;

void x3_njPlaneSetPlacement(NjPlane *plane, s32 width, s32 height, f32 x, f32 y);
void x3_njPlaneSetTintInt(NjPlane *plane, s32 x, s32 y, s32 z);
void x3_njPlaneSetLevelInt(NjPlane *plane, s32 level);
s32 x3_linedPanelGetWidth(LinedPanel *host);
s32 x3_linedPanelGetHeight(LinedPanel *host);
void x3_linedPanelInit(LinedPanel *host);
void x3_linedPanelSetTitle(LinedPanel *host, const char *titleText);
void x3_linedPanelSetLastRow(LinedPanel *host, s32 lastRow);
void x3_linedPanelSetWidth(LinedPanel *host, f32 width);
void x3_linedPanelSetMargin(LinedPanel *host, s32 margin);
void x3_linedPanelSetRowSpacing(LinedPanel *host, s32 rowSpacing);
void x3_linedPanelSetOffset(LinedPanel *host, f32 x, f32 y);

#endif /* INCLUDE_MAIN_PLANEHOST_H */
