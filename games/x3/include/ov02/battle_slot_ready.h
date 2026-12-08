#ifndef INCLUDE_OV02_BATTLE_SLOT_READY_H
#define INCLUDE_OV02_BATTLE_SLOT_READY_H

typedef int s32;

/* Returns 1 when the battle slot entryNumber has both ready bits (0x12) set, and stores its item count in *readyValue.
 */
s32 x3_itemReadyCountGet(s32 entryNumber, s32 *readyValue);

/* Returns 1 when some battle slot 1..64 is ready with a nonzero item count, else 0. */
s32 x3_battleAnyItemReady(void);

#endif /* INCLUDE_OV02_BATTLE_SLOT_READY_H */
