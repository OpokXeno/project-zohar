#ifndef INCLUDE_MAIN_MOTIONVIEWER_H
#define INCLUDE_MAIN_MOTIONVIEWER_H

#include "shared.h"

/* Counts gMotionViewerMessageFrames down once per call. While frames remain, draws the fixed font-control line at (10,
 * 400) in white and then the message buffer; called once per frame by the motion viewer loop in motionViewerMenu.c. */
void x3_motionViewerDrawMessage(void);

#endif /* INCLUDE_MAIN_MOTIONVIEWER_H */
