#ifndef INCLUDE_MAIN_PICKUPHANDLERS_H
#define INCLUDE_MAIN_PICKUPHANDLERS_H

#include "main/rg_dispmodel.h"

/* The handlers of an item pickup (kind 0x400), one per mode. The pickup block at +0x150 of the unit is
 * RgDispModel.block.pickup (mapUnitKinds.h). */
void x3_pickupCollect(RgDispModel *model);
void x3_pickupCopyCameraYaw(RgDispModel *model);
void x3_pickupUpdateLying(RgDispModel *model);
void x3_pickupArmFloat(RgDispModel *model);
void x3_pickupUpdateFloat(RgDispModel *model);
void x3_pickupArmBounce(RgDispModel *model);
void x3_pickupUpdateBounce(RgDispModel *model);
void x3_pickupArmWake(RgDispModel *model);
void x3_pickupUpdateLyingWoken(RgDispModel *model);

#endif /* INCLUDE_MAIN_PICKUPHANDLERS_H */
