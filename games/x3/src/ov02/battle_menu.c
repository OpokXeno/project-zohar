/*
 * OV02 original TU 22: 0x00a8a110..0x00a8abb0 (19 functions)
 */
#include "common.h"
#include "main/sceneStateLayout.h"
#include "ov02/battle_data_records.h"
#include "ov02/exp_record.h"
#include "ov02/battle_inventory.h"
#include "ov02/battle_text.h"
#include "ov02/command_usable.h"
#include "ov02/data_vpad.h"
#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"
#include "ov02/battle_menu.h"
#include "ov02/calc.h"
#include "ov02/battle_roster.h"
#include "ov02/cursor_memory.h"

/* First scene slot of the panels filled by vpadReservePanelsUpdate (kept: the scene index, not proven). */
#define BATTLE_PANEL_SCENE_SLOT_BASE 6

extern s8 x3_gVPadSlotIds[];
void x3_hudCommandListOpen(s32 mode);
void x3_mrPackModeBAppendLatchRecords(VPadMenuSlot *records, s32 count);
void x3_sceneStateDispatch(s32 line);

extern VPadMenuSlot x3_battleSlotRecords[];

/* Builds the Arts menu: one line per Arts entry flagged for the unit (entry ids up to 0x58, kept: count not proven),
 * then selects scene plane 2 and dispatches the scene state. */
void x3_vpadArtsMenuBuild(BattleUnit *battleUnit) {
    s32 entryNumber;
    s32 previousEntry;
    s32 activeSlotCount;
    char *nameText;
    char *helpText;
    s32 slotCost;
    s32 isUsable;
    CombatCommand *entryCommand;
    VPadMenuSlot *menuLine;
    activeSlotCount = 0;
    previousEntry = 0;
    menuLine = x3_battleSlotRecords;
    do {
        entryNumber = previousEntry + 1;
        if (x3_techAttackIsLearned(battleUnit->stats->lookupKey, entryNumber) != 0) {
            entryCommand = x3_battleArtsEntryGet(entryNumber);
            slotCost = x3_entryCostGet(battleUnit, entryCommand);
            nameText = x3_battleArtsEntryTextGet(entryNumber, 0);
            menuLine->name = nameText;
            helpText = x3_battleArtsEntryTextGet(entryNumber, 1);
            menuLine->cost = slotCost;
            menuLine->help = helpText;
            isUsable = x3_unitTechAttackUsable(battleUnit, entryNumber);
            x3_gVPadSlotIds[activeSlotCount] = entryNumber;
            activeSlotCount += 1;
            menuLine->isUsable = isUsable;
            menuLine += 1;
        }
        previousEntry = entryNumber;
    } while (previousEntry < 0x58);
    x3_mrPackModeBAppendLatchRecords(x3_battleSlotRecords, activeSlotCount);
    x3_hudCommandListOpen(2);
    x3_sceneStateDispatch(x3_cursorMemoryGet(battleUnit, BATTLE_MENU_ITEM)->line);
}

/* Returns the entry id picked in the Arts menu (0 when the line is not usable) and targets it. */
s8 x3_vpadArtsMenuSelect(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInput();
    if (x3_battleSlotRecords[menuIndex].isUsable != 0) {
        x3_cursorMemorySet(battleUnit, BATTLE_MENU_ITEM, menuIndex, x3_gVPadSlotIds[menuIndex]);
        return x3_gVPadSlotIds[menuIndex];
    }
    return 0;
}

void x3_hudCommandListClose(void);

/* Closes the Arts menu: clears state flag 0x0002 (hudCommandListClose). vpadArtsMenuClose to vpadSmallMenuClose are six
 * identical bodies, one after each menu. */
void x3_vpadArtsMenuClose(void) {
    x3_hudCommandListClose();
}

/* Builds the Ether menu: one line per Ether entry flagged for the unit (entry ids up to 0x57, kept: count not proven).
 */
void x3_vpadEtherMenuBuild(BattleUnit *battleUnit) {
    s32 entryNumber;
    s32 previousEntry;
    s32 activeSlotCount;
    char *nameText;
    char *helpText;
    s32 slotCost;
    s32 isUsable;
    CombatCommand *entryCommand;
    VPadMenuSlot *menuLine;
    activeSlotCount = 0;
    previousEntry = 0;
    menuLine = x3_battleSlotRecords;
    do {
        entryNumber = previousEntry + 1;
        if (x3_etherIsLearned(battleUnit->stats->lookupKey, entryNumber) != 0) {
            entryCommand = x3_battleEtherEntryGet(entryNumber);
            slotCost = x3_entryCostGet(battleUnit, entryCommand);
            nameText = x3_battleEtherEntryTextGet(entryNumber, 0);
            menuLine->name = nameText;
            helpText = x3_battleEtherEntryTextGet(entryNumber, 1);
            menuLine->cost = slotCost;
            menuLine->help = helpText;
            isUsable = x3_unitEtherUsable(battleUnit, entryNumber);
            x3_gVPadSlotIds[activeSlotCount] = entryNumber;
            activeSlotCount += 1;
            menuLine->isUsable = isUsable;
            menuLine += 1;
        }
        previousEntry = entryNumber;
    } while (previousEntry < 0x57);
    x3_mrPackModeBAppendLatchRecords(x3_battleSlotRecords, activeSlotCount);
    x3_hudCommandListOpen(3);
    x3_sceneStateDispatch(x3_cursorMemoryGet(battleUnit, BATTLE_MENU_SLOT)->line);
}

/* Returns the entry id picked in the Ether menu (0 when the line is not usable) and targets it. */
s8 x3_vpadEtherMenuSelect(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInput();
    if (x3_battleSlotRecords[menuIndex].isUsable != 0) {
        x3_cursorMemorySet(battleUnit, BATTLE_MENU_SLOT, menuIndex, x3_gVPadSlotIds[menuIndex]);
        return x3_gVPadSlotIds[menuIndex];
    }
    return 0;
}

void x3_vpadEtherMenuClose(void) {
    x3_hudCommandListClose();
}

/* Builds the item menu: entries with a count above 0 whose readyFlags has both bits of mask 0xA
 * (entry ids up to 0x40, kept: count and mask not proven). */
void x3_vpadBattleItemMenuBuild(BattleUnit *battleUnit) {
    s32 entryNumber;
    s32 previousEntry;
    s32 activeSlotCount;
    char *nameText;
    char *helpText;
    s32 slotCost;
    s32 isUsable;
    VPadMenuSlot *menuLine;

    activeSlotCount = 0;
    previousEntry = 0;
    menuLine = x3_battleSlotRecords;
    do {
        entryNumber = previousEntry + 1;
        slotCost = x3_battleItemCountGet(entryNumber);
        if (slotCost > 0) {
            if ((x3_battleItemRecordGet(entryNumber)->readyFlags & 0xA) == 0xA) {
                nameText = x3_battleItemRecordTextGet(entryNumber, 0);
                menuLine->name = nameText;
                helpText = x3_battleItemRecordTextGet(entryNumber, 1);
                menuLine->cost = slotCost;
                menuLine->help = helpText;
                isUsable = x3_unitItemUsable(battleUnit, entryNumber);
                x3_gVPadSlotIds[activeSlotCount] = entryNumber;
                activeSlotCount += 1;
                menuLine->isUsable = isUsable;
                menuLine += 1;
            }
        }
        previousEntry = entryNumber;
    } while (previousEntry < 0x40);
    x3_mrPackModeBAppendLatchRecords(x3_battleSlotRecords, activeSlotCount);
    x3_hudCommandListOpen(5);
    x3_sceneStateDispatch(x3_cursorMemoryGet(battleUnit, BATTLE_MENU_BATTLE_SLOT)->line);
}

/* Returns the entry id picked in the item menu (0 when the line is not usable) and targets it. */
s8 x3_vpadBattleItemMenuSelect(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInput();
    if (x3_battleSlotRecords[menuIndex].isUsable != 0) {
        x3_cursorMemorySet(battleUnit, BATTLE_MENU_BATTLE_SLOT, menuIndex, x3_gVPadSlotIds[menuIndex]);
        return x3_gVPadSlotIds[menuIndex];
    }
    return 0;
}

void x3_vpadBattleItemMenuClose(void) {
    x3_hudCommandListClose();
}

/* One line of the action menu: a VPadMenuSlot with the level added. */
typedef struct BattleSlotLevelRecord {
    char *name;   /* +0x00 */
    char *help;   /* +0x04 */
    s32 cost;     /* +0x08 */
    s32 level;    /* +0x0C */
    s32 isUsable; /* +0x10 */
} BattleSlotLevelRecord;

/* The action menu lines (vpadActionMenuBuild). */
extern BattleSlotLevelRecord x3_gVPadActionSlots[];

void x3_mrPackModeBAppendWideRecords(BattleSlotLevelRecord *records, s32 count);

/* Builds the action menu: each held action key (ids 1..0x36) becomes a line. Ids 0x11 and 0x15 take the slot
 * level, the others the clamped level. */
void x3_vpadActionMenuBuild(BattleUnit *battleUnit) {
    s32 actionNumber;
    s32 lineCount;
    s32 cost;
    s32 level;
    s32 i;

    lineCount = 0;
    /* kept: action ids 1..0x36 (the lineCount is not proven as a table size). */
    for (i = 0; i < 0x36; i++) {
        actionNumber = i + 1;
        if (x3_specialAttackIsLearned(battleUnit->stats->lookupKey, actionNumber) != 0) {
            cost = x3_entryCostGet(battleUnit, x3_battleSpecialEntryGet(actionNumber));
            if (actionNumber == 0x11 || actionNumber == 0x15) {
                level = x3_slotLevelGet(battleUnit->stats->lookupKey);
            } else {
                level = x3_specialAttackLevelGet(battleUnit->stats->lookupKey, actionNumber);
            }
            x3_gVPadActionSlots[lineCount].name = x3_battleSpecialEntryTextGet(actionNumber, 0);
            x3_gVPadActionSlots[lineCount].help = x3_battleSpecialEntryTextGet(actionNumber, 1);
            x3_gVPadActionSlots[lineCount].cost = cost;
            x3_gVPadActionSlots[lineCount].level = level;
            x3_gVPadActionSlots[lineCount].isUsable = x3_unitSpecialAttackUsable(battleUnit, actionNumber);
            x3_gVPadSlotIds[lineCount] = actionNumber;
            lineCount++;
        }
    }
    x3_mrPackModeBAppendWideRecords(x3_gVPadActionSlots, lineCount);
    x3_hudCommandListOpen(4);
    x3_sceneStateDispatch(x3_cursorMemoryGet(battleUnit, BATTLE_MENU_ACTION)->line);
}

/* Returns the action id picked in the action menu (0 when the line is not usable) and targets it. */
s8 x3_vpadActionMenuSelect(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInputVertical();
    if (x3_gVPadActionSlots[menuIndex].isUsable != 0) {
        x3_cursorMemorySet(battleUnit, BATTLE_MENU_ACTION, menuIndex, x3_gVPadSlotIds[menuIndex]);
        return x3_gVPadSlotIds[menuIndex];
    }
    return 0;
}

void x3_vpadActionMenuClose(void) {
    x3_hudCommandListClose();
}

/* Unit keys of the reserve panels (vpadReservePanelsUpdate). */
static s32 battleSlotValues[10];

void x3_sceneSlotParamApply(int slotIndex, VPadStatSnapshot *slotParams);

/* Applies an empty snapshot to the four panel scene slots from BATTLE_PANEL_SCENE_SLOT_BASE, then one snapshot per
 * reserve unit of battleSlotValues. Selects plane 7. */
void x3_vpadReservePanelsUpdate(BattleUnit *battleUnit) {
    VPadStatSnapshot snapshot;
    BattleUnit reserveUnit;
    s32 i;
    s32 reserveCount;
    s32 reserveIndex;
    s32 panelIndex;
    BattleStats *reserveStats;

    snapshot.name = 0;
    for (i = 0; i < 4; i++) {
        x3_sceneSlotParamApply(i + BATTLE_PANEL_SCENE_SLOT_BASE, &snapshot);
    }

    panelIndex = 0;
    reserveCount = x3_reserveMembersGet(battleUnit, battleSlotValues);
    for (reserveIndex = 0; reserveIndex < reserveCount; reserveIndex++) {
        if (battleSlotValues[reserveIndex] != 0) {
            reserveStats = x3_battleEntryFindByKey(battleSlotValues[reserveIndex]);
            if (reserveStats == 0) {
                reserveStats = x3_battleEntrySlot(battleSlotValues[reserveIndex]);
            }
            reserveUnit.stats = reserveStats;
            x3_vpadStatSnapshotFill(&reserveUnit, &snapshot);
            x3_sceneSlotParamApply(panelIndex + BATTLE_PANEL_SCENE_SLOT_BASE, &snapshot);
            panelIndex++;
        }
    }

    x3_hudCommandListOpen(7);
}

/* Returns the battleSlotValues entry at the vertical menu cursor. */
s32 x3_activeSlotGetValue(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInputVertical();
    return battleSlotValues[menuIndex];
}

void x3_vpadReserveMenuClose(void) {
    x3_hudCommandListClose();
}

/* Builds the small menu from the robo key table of the unit: keys 0..6 (kept: limit 7) that are nonzero. */
void x3_buildSmallSlotTable(BattleUnit *battleUnit) {
    s16 chunkedId;
    char *nameText;
    s32 keyIndex;
    s32 smallSlotCount;
    s8 *slotIdEntry;
    s16 *slotIdSource;
    VPadMenuSlot *menuLine;
    menuLine = x3_battleSlotRecords;
    keyIndex = 0;
    smallSlotCount = 0;
    do {
        /* element address kept in a pointer local: base first, as in the original */
        slotIdSource = x3_unitCommandListGet(battleUnit->stats->lookupKey) + keyIndex;
        chunkedId = *slotIdSource;
        if (chunkedId != 0) {
            nameText = x3_battleChunkedEntryTextGet(chunkedId, 0);
            menuLine->help = 0;
            menuLine->name = nameText;
            slotIdEntry = &x3_gVPadSlotIds[smallSlotCount];
            menuLine->cost = 0;
            smallSlotCount += 1;
            menuLine->isUsable = 1;
            menuLine += 1;
            *slotIdEntry = keyIndex;
        }
        keyIndex += 1;
    } while (keyIndex < 7);
    x3_mrPackModeBAppendLatchRecords(x3_battleSlotRecords, smallSlotCount);
    x3_hudCommandListOpen(4);
}

/* Returns the 1-based entry at the vertical menu cursor, 0 when the line is not usable. */
s32 x3_activeSlotGetNumber(BattleUnit *battleUnit) {
    s32 menuIndex;

    menuIndex = x3_vpadMenuInputVertical();
    if (x3_battleSlotRecords[menuIndex].isUsable == 0) {
        return 0;
    }
    return x3_gVPadSlotIds[menuIndex] + 1;
}

void x3_vpadSmallMenuClose(void) {
    x3_hudCommandListClose();
}

/* Shows the name text of one command on the scene layout. action->kind picks the table: 0 chunked (robo key
 * table), BATTLE_MENU_ITEM, BATTLE_MENU_SLOT, BATTLE_MENU_BATTLE_SLOT, BATTLE_MENU_ACTION. drawFlagB follows the
 * block phase. */
void x3_unitShowCommandName(BattleUnit *battleUnit, s32 entryNumber, CombatCommand *action) {
    char *text;
    s32 drawFlagB;
    s16 *keyEntry;

    switch (action->kind) {
    case 0:
        keyEntry = x3_unitCommandListGet(battleUnit->stats->lookupKey) + entryNumber;
        text = x3_battleChunkedEntryTextGet(*keyEntry, 0);
        break;
    case BATTLE_MENU_ITEM: text = x3_battleArtsEntryTextGet(entryNumber, 0); break;
    case BATTLE_MENU_SLOT: text = x3_battleEtherEntryTextGet(entryNumber, 0); break;
    case BATTLE_MENU_ACTION: text = x3_battleSpecialEntryTextGet(entryNumber, 0); break;
    case BATTLE_MENU_BATTLE_SLOT: text = x3_battleItemRecordTextGet(entryNumber, 0); break;
    default: text = 0; break;
    }
    if (text == 0) {
        return;
    }
    switch (x3_battleRecordBlockGet()->phase) {
    case 1: drawFlagB = 3; break;
    case 2: drawFlagB = 2; break;
    case 3: drawFlagB = 1; break;
    default: drawFlagB = 0; break;
    }
    x3_captionShow(text, drawFlagB, (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) ? 2 : 1);
}

/* .bss: the uninitialized data of this file, in address order. */
VPadMenuSlot x3_battleSlotRecords[256];
BattleSlotLevelRecord x3_gVPadActionSlots[256];
s8 x3_gVPadSlotIds[256];
static s32 battleSlotValues[10];
u64 x3_gCursorMemory[15];
u64 x3_gCursorMemorySharedEntry[1];
