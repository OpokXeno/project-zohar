#ifndef INCLUDE_OV01_MONS_SLOT_SHOW_H
#define INCLUDE_OV01_MONS_SLOT_SHOW_H

/* Functions of src/ov01/mons_slot_show.c that other files call. */

struct MonsSlot;

void x2_monsSlotShow(struct MonsSlot *slot);
void x2_monsSlotHide(struct MonsSlot *slot);
int x2_monsTblMapNoGet(void);
void x2_monsTblMapNoSet(int value);

#endif /* INCLUDE_OV01_MONS_SLOT_SHOW_H */
