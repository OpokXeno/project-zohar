/* header_harvest: hand-maintained (the scene state functions of main/tu361). */
#ifndef INCLUDE_MAIN_SCENESTATELAYOUT_H
#define INCLUDE_MAIN_SCENESTATELAYOUT_H

#include "shared.h"

struct XenoActor;

/* Entry points called by OV02; the names are labels. damageMarkerAdd adds a damage marker, captionShow/Clear show/hide
   the caption line, labelSlotBind binds a label slot, labelSlotsReset resets the label slots. */
void x3_damageMarkerAdd(struct XenoActor *actor, s32 channelMask);
void x3_captionShow(char *text, s32 drawFlagB, s32 drawFlagA);
void x3_captionHide(void);
void x3_labelSlotBind(struct XenoActor *actor);
void x3_labelSlotsReset(void);

#endif /* INCLUDE_MAIN_SCENESTATELAYOUT_H */
