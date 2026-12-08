#ifndef INCLUDE_MAIN_XGL_PAD_H
#define INCLUDE_MAIN_XGL_PAD_H

/* Functions of src/main/xgl_pad.c that other files call: the controller records are PadData (main/pad.h). */

#include "main/pad.h"

void x2_xglPadInitial(void);
/* Sets the auto-repeat of the buttons in mask (PAD_*) on a port (port -1 sets both): the
 * first repeat comes after delay frames, then one every interval frames. */
void x2_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);
void x2_xglPadRead(void);
/* PORT: polls raw pad button state on non-tick rendered frames and latches newly pressed edges so
 * brief taps between logic ticks are not dropped on the next x2_xglPadRead. */
void x2_xglPadLatchBetween(void);
/* PORT: the pad of a port as it is now, read into out, for frames between two logic frames; the
 * game's records keep the logic frame's read. */
void x2_xglPadReadNow(int port, PadRecord *out);

#endif /* INCLUDE_MAIN_XGL_PAD_H */
