#ifndef INCLUDE_MAIN_GS_PACKET_SETUP_H
#define INCLUDE_MAIN_GS_PACKET_SETUP_H

typedef int s32;

void x3_gsLetterboxFadeClear(void);

void x3_gsLetterboxFadeSet(s32 enabled);

/*
 * Steps the letterbox fade (up by 0.1 per call while fadeIn is set, down otherwise, held in 0..1) and, while the
 * fade is not zero, adds the two black bands at the top and bottom of the screen to the scratchpad batch and flushes
 * it.
 */
void x3_gsLetterboxFadeDraw(void);

void x3_gsMenuDimFadeClear(void);

void x3_gsMenuDimFadeSet(s32 enabled);

/*
 * Steps the menu dim fade the same way, and while it is not zero adds the frame page 0 and the fade to the
 * batch through fadeLayerAppend (which only appends a fade template to the batch).
 */
void x3_gsMenuDimFadeDraw(void);

#endif /* INCLUDE_MAIN_GS_PACKET_SETUP_H */
