#ifndef INCLUDE_MAIN_SBNATIVEOWNERS_H
#define INCLUDE_MAIN_SBNATIVEOWNERS_H

#include "shared.h"

/* Posts a message of the given kind to the place script thread whose entry position is stored in
 * gSbEventHandlers[kind]; returns 0 when no handler is set. */
s32 x3_sbEventMessagePost(s32 messageKind, s32 messageFirstWord, s32 messageSecondWord);

/* Clears the event handler words and the VM tables, then registers the six base native owners (deb, runtime, objx,
   cfmap, math, sound). The loaded file numbers survive, so the buffers can be linked again. */
void x3_sbNativeOwnersInit(void);

/* Loads the place script: builds the file name from fileNumber, reads it on the CD channel into buffer 0
 * (gSbPlaceScriptBuffer) and records the number in gSbLoadedFiles[0]; returns 1 on success. */
s32 x3_sbPlaceScriptLoad(short fileNumber, s32 channel);

#endif /* INCLUDE_MAIN_SBNATIVEOWNERS_H */
