#include "common.h"

typedef int s32;

extern s32 x3_battleItemRecordTextGet(s32, s32);
extern s32 x3_battleAccessoryEntryTextGet(s32, s32);
extern s32 x3_battleWeaponEntryTextGet(s32, s32);
extern s32 x3_battleArmorEntryTextGet(s32, s32);
extern s32 x3_battleEsFrameEntryTextGet(s32, s32);
extern s32 x3_battleEsGeneratorEntryTextGet(s32, s32);
extern s32 x3_battleEsCpuEntryTextGet(s32, s32);
extern s32 x3_battleEsDiskEntryTextGet(s32, s32);
extern s32 x3_battleKeyItemTextGet(s32, s32);

/* Returns the name text of item itemId in item category category (0..8: slot, template, profile, target, def, sequence,
 * effect, motion, small), each through its own overlay getter called with (itemId, 0); any other category returns 0.
 * kept: the unsigned category compare (sltiu) stays. */
s32 x3_itemNameByCategory(s32 category, s32 itemId) {
    s32 result;

    if ((unsigned int)category < 9U) {
        switch (category) {
        case 0: result = x3_battleItemRecordTextGet(itemId, 0); break;
        case 1: result = x3_battleWeaponEntryTextGet(itemId, 0); break;
        case 2: result = x3_battleArmorEntryTextGet(itemId, 0); break;
        case 3: result = x3_battleAccessoryEntryTextGet(itemId, 0); break;
        case 4: result = x3_battleEsFrameEntryTextGet(itemId, 0); break;
        case 5: result = x3_battleEsGeneratorEntryTextGet(itemId, 0); break;
        case 6: result = x3_battleEsCpuEntryTextGet(itemId, 0); break;
        case 7: result = x3_battleEsDiskEntryTextGet(itemId, 0); break;
        case 8: result = x3_battleKeyItemTextGet(itemId, 0); break;
        }
    } else {
        result = 0;
    }
    return result;
}

extern s32 x3_gGameLoopRuntimeStorage[];
s32 x3_bitmapTestBit(s32 bit);

/* Cleared-game test: 1 when bit 0x08000000 of gGameLoopRuntimeStorage[0] is set, or when bitmap flag 0xC7 is set
 * (bitmapTestBit), which forces it on. */
s32 x3_gameClearedTest(void) {
    s32 clearedBit;
    s32 cleared;
    int flagC7Set;
    clearedBit = x3_gGameLoopRuntimeStorage[0];
    cleared = 1;
    clearedBit &= 0x08000000;
    clearedBit = clearedBit != 0;
    flagC7Set = x3_bitmapTestBit(0xC7);
    cleared = 1;
    if (flagC7Set == 0) {
        cleared = clearedBit;
    }
    return cleared;
}

s32 x3_storyProgressGet();
s32 x3_gameClearedTest();

/* Story progress value used by the unlock tests: the constant 0x189 (above every unlock threshold) once the game is
 * cleared (gameClearedTest), otherwise the current save state index (storyProgressGet). */
s32 x3_storyProgressOrClearGet(void) {
    s32 progress;
    s32 cleared;
    cleared = x3_gameClearedTest();
    progress = 0x189;
    if (cleared == 0) {
        progress = x3_storyProgressGet();
    }
    return progress;
}
