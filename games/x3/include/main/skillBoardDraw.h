#ifndef INCLUDE_MAIN_SKILLBOARDDRAW_H
#define INCLUDE_MAIN_SKILLBOARDDRAW_H

/* Functions of skillBoardDraw.c used by other TUs: the drawing of the skill board of the main menu. */

#include "shared.h"
#include "main/cameraActor.h"

void x3_skillBoardCellsRender(CameraActor *board, s32 drawPass);
void x3_skillBoardGridDraw(CameraActor *board, int pass);
void x3_skillBoardAnchorUpdate(CameraActor *board);
void x3_skillBoardDrawPasses(CameraActor *board);
/* The number of cells of slot mode mode: 8 for modes 0 and 1, 7 from mode 2 up (equipSkill.c). */
s32 x3_slotKindFromMode(s32 unused, s32 mode);
void x3_skillBoardCellPosition(Vector4 *position, int page, int row);

#endif /* INCLUDE_MAIN_SKILLBOARDDRAW_H */
