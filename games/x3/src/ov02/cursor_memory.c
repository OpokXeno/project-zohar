/*
 * The cursor memory of the battle command menus: for each party unit and each menu mode, the line and the entry number
 * where the cursor was left, so the menu opens there again. The options page can turn it off.
 */
#include "common.h"
#include "main/battle_shared.h"
#include "shared.h"
#include "ov02/battle_inventory.h"
#include "ov02/data_vpad.h"
#include "ov02/robo.h"
#include "ov02/cursor_memory.h"

/* Table size: one row per battle unit table slot (tblSlot), one column per menu mode. */
#define CURSOR_MEMORY_ROWS 3
#define CURSOR_MEMORY_MODES 5

extern CursorMemoryEntry x3_gCursorMemory[CURSOR_MEMORY_ROWS][CURSOR_MEMORY_MODES];
extern CursorMemoryEntry x3_gCursorMemorySharedEntry;

/* Starts the virtual pad task, then clears the per-unit cursor memory table and the shared entry
 * gCursorMemorySharedEntry. */
void x3_cursorMemoryReset(void) {
    x3_vpadTaskStart();
    memset(x3_gCursorMemory, 0, sizeof(x3_gCursorMemory));
    memset(&x3_gCursorMemorySharedEntry, 0, sizeof(x3_gCursorMemorySharedEntry));
}

/* gCursorMemoryOff is the "cursor memory" option of the options page: nonzero turns off the memory of the modes 1 to 4
 * (see cursorMemorySet). */
#include "main/mcSaveImage.h" /* the option bytes are bytes of the save image */

s32 x3_cursorMemoryIsEnabled(void) {
    return x3_gCursorMemoryOff[0] == 0;
}

/* Remembers the line and entry number of the cursor of a unit in a menu mode. Mode 0 is always stored; mode 3 goes to
 * the shared entry gCursorMemorySharedEntry; modes 1, 2 and 4 are stored only while the cursor memory is enabled. Other
 * modes are ignored. */
void x3_cursorMemorySet(BattleUnit *battleUnit, s32 menuMode, s32 line, s32 entryNumber) {
    s32 slotRow = battleUnit->stats->tblSlot;

    if (battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        return;
    }
    if (menuMode == 0) {
        x3_gCursorMemory[slotRow][menuMode].line = line;
        x3_gCursorMemory[slotRow][menuMode].entryNumber = entryNumber;
    } else if (x3_cursorMemoryIsEnabled() != 0) {
        switch (menuMode) {
        case 1:
        case 2:
        case 4:
            x3_gCursorMemory[slotRow][menuMode].line = line;
            x3_gCursorMemory[slotRow][menuMode].entryNumber = entryNumber;
            break;
        case 3:
            x3_gCursorMemorySharedEntry.line = line;
            x3_gCursorMemorySharedEntry.entryNumber = entryNumber;
            break;
        }
    }
}

extern CursorMemoryEntry x3_gCursorMemoryEmptyEntry;

/* Returns the remembered cursor of a unit for a menu mode. Returns gCursorMemoryEmptyEntry when the unit is not in the
 * table, when the cursor memory is disabled (modes 1 to 4), or when mode 3 has no item left in the shared entry. */
CursorMemoryEntry *x3_cursorMemoryGet(BattleUnit *battleUnit, s32 menuMode) {
    s32 slotRow = battleUnit->stats->tblSlot;
    CursorMemoryEntry *sharedSlot;

    if (battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        return &x3_gCursorMemoryEmptyEntry;
    }
    if (menuMode == 0) {
        return &x3_gCursorMemory[slotRow][menuMode];
    }
    if (x3_cursorMemoryIsEnabled() == 0) {
        return &x3_gCursorMemoryEmptyEntry;
    }
    switch (menuMode) {
    case 1:
    case 2:
    case 4: return &x3_gCursorMemory[slotRow][menuMode];
    case 3:
        sharedSlot = &x3_gCursorMemorySharedEntry;
        if (x3_battleItemCountGet(sharedSlot->entryNumber) <= 0) {
            return &x3_gCursorMemoryEmptyEntry;
        }
        return sharedSlot;
    }
    return 0;
}

/* Clears the unit's row of the cursor memory table, but only while the memory is enabled. */
void x3_cursorMemoryClearWhenEnabled(BattleUnit *menuUnit) {
    if ((menuUnit->stats->lookupKey < BATTLE_UNIT_COUNT) && (x3_cursorMemoryIsEnabled() != 0)) {
        memset(x3_gCursorMemory[menuUnit->stats->tblSlot], 0, sizeof(x3_gCursorMemory[0]));
    }
}

/* Clears the unit's row of the cursor memory table, but only while the memory is disabled (the opposite of
 * cursorMemoryClearWhenEnabled). */
void x3_cursorMemoryClearWhenDisabled(BattleUnit *menuUnit) {
    if ((menuUnit->stats->lookupKey < BATTLE_UNIT_COUNT) && (x3_cursorMemoryIsEnabled() == 0)) {
        memset(x3_gCursorMemory[menuUnit->stats->tblSlot], 0, sizeof(x3_gCursorMemory[0]));
    }
}

CursorMemoryEntry x3_gCursorMemoryEmptyEntry = {0};
