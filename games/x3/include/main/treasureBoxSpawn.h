#ifndef INCLUDE_MAIN_TREASUREBOXSPAWN_H
#define INCLUDE_MAIN_TREASUREBOXSPAWN_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* Ground binder of kind 0x200 (treasure boxes, bits 0, class 3): stores the id and, when the box has a model, rebuilds
 * its collision object with a 0x100 ground mesh for that id. */
void x3_treasureBoxBindGround(RgDispModel *spawnSlot, s32 newId);

#endif /* INCLUDE_MAIN_TREASUREBOXSPAWN_H */
