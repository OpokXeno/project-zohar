/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_BATTLE_SLOT_H
#define INCLUDE_OV02_BATTLE_SLOT_H

/* The slot record types shared by the battle overlay's slot tables (offsets measured with the compiler). */

#include "shared.h"

typedef struct CallbackSlot CallbackSlot;

typedef void (*SlotCallback)(CallbackSlot *slot);

/*
 * One 0x60-byte entry of the two-entry table at battleCallbackSlotTable. Bit 0x1 of flags
 * is the claim bit (battleSlotClaim). update runs while flags & 2 is clear and
 * is called from the update sweep battleCallbackSlotsRunUpdate; draw runs while flags & 4 is
 * clear. battleCallbackSlotsRunDraw (draw sweep) has no caller inside this overlay.
 */
struct CallbackSlot {
    int claimAndSkipFlags;
    SlotCallback updateHook;
    SlotCallback drawHook;
    unsigned char unmodeled_0C[0x54];
};

void x3_battleCallbackSlotRelease(void *slot);
void *x3_battleCallbackSlotClaim(void);
void x3_battleCallbackSlotsClear(void);
void x3_battleCallbackSlotsRunUpdate(void);
int x3_battleSlotClaim(int *claimFlags);
void x3_battleSlotClear(void *slot);
void x3_battleSlotRelease(void *slot);

/* Flags of a callback slot and the slot count of a callback slot table. */
#define BATTLE_SLOT_CLAIM 0x1
#define BATTLE_SLOT_SKIP_UPDATE 0x2
#define BATTLE_SLOT_SKIP_DRAW 0x4
#define BATTLE_CALLBACK_SLOT_COUNT 2

#endif
