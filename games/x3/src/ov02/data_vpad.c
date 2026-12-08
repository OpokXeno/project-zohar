#include "common.h"
#include "main/xgl_pad.h"
#include "ov02/battle_data_records.h"
#include "ov02/item_pool_bonus.h"
#include "ov02/battle_turn_order.h"
#include "ov02/exp_record.h"
#include "ov02/battle_inventory.h"
#include "ov02/battle_text.h"
#include "ov02/battleMapRecords.h"
#include "ov02/data_vpad.h"
#include "ov02/battle_task.h"
#include "ov02/boost_gauge.h"
#include "ov02/battle_advance.h"
#include "ov02/calc_hit.h"
#include "shared.h"
#include "ov02/unit_tbl.h"
#include "main/battle_shared.h"
#include "ov02/robo.h"
#include "ov02/battle_stat_flags.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/battle_roster.h"
#include "ov02/cursor_memory.h"

void x3_keyBuffClear(void);
void x3_counterSetNonNegative(int mode);
void x3_turnOrderReset(void);
/* Pad mode (set by dataVPadModeSet) and the pad data word of the virtual pad (tu030). */
extern int x3_padMode;
extern short x3_padData;

/* Pad modes of mrPackDispatchMode (src/main/tu357.c, no include header yet), one per button: up 1, down 2, right 3,
 * left 4, circle 5, square 6. */
#define VPAD_MODE_UP 1
#define VPAD_MODE_DOWN 2
#define VPAD_MODE_RIGHT 3
#define VPAD_MODE_LEFT 4
#define VPAD_MODE_CIRCLE 5
#define VPAD_MODE_SQUARE 6

/* Scene slot of the target stats panel (vpadTargetStatsUpdate). */
#define VPAD_TARGET_SCENE_SLOT 5

void x3_mrPackDispatchMode(s32 mode);

s32 x3_sceneStateTick(void);

/* Reads the vertical menu input: up, down, circle and square dispatch pack modes. Plays the voice cue when the
 * scene state changed during the read. Returns the state. */
s32 x3_vpadMenuInputVertical(void) {
    s32 buttons;
    s32 tail;
    s32 previousSceneState;
    s32 sceneState;

    buttons = x3_dataVPadReadButtons(2);
    tail = x3_dataVPadReadTailWord(2);
    previousSceneState = x3_sceneStateTick();
    if (buttons & PAD_UP) {
        x3_mrPackDispatchMode(VPAD_MODE_UP);
    } else if (buttons & PAD_DOWN) {
        x3_mrPackDispatchMode(VPAD_MODE_DOWN);
    } else if (tail & PAD_CIRCLE) {
        x3_mrPackDispatchMode(VPAD_MODE_CIRCLE);
    } else if (tail & PAD_SQUARE) {
        x3_mrPackDispatchMode(VPAD_MODE_SQUARE);
    }
    sceneState = x3_sceneStateTick();
    if (sceneState != previousSceneState) {
        x3_seVoiceStartDefaultCall(1);
    }
    return sceneState;
}

/* Reads the menu input: the four directions and circle and square dispatch pack modes. Plays the voice cue when
 * the scene state changed during the read. Returns the state. */
int x3_vpadMenuInput(void) {
    int buttons;
    int tail;
    int previousSceneState;
    int sceneState;

    buttons = x3_dataVPadReadButtons(2);
    tail = x3_dataVPadReadTailWord(2);
    previousSceneState = x3_sceneStateTick();

    if (buttons & PAD_UP) {
        x3_mrPackDispatchMode(VPAD_MODE_UP);
    } else if (buttons & PAD_DOWN) {
        x3_mrPackDispatchMode(VPAD_MODE_DOWN);
    } else if (buttons & PAD_LEFT) {
        x3_mrPackDispatchMode(VPAD_MODE_LEFT);
    } else if (buttons & PAD_RIGHT) {
        x3_mrPackDispatchMode(VPAD_MODE_RIGHT);
    } else if (tail & PAD_CIRCLE) {
        x3_mrPackDispatchMode(VPAD_MODE_CIRCLE);
    } else if (tail & PAD_SQUARE) {
        x3_mrPackDispatchMode(VPAD_MODE_SQUARE);
    }

    sceneState = x3_sceneStateTick();
    if (sceneState != previousSceneState) {
        x3_seVoiceStartDefaultCall(1);
    }
    return sceneState;
}

void x3_sceneStateDispatch(s32 line);
void x3_hudCommandMenuSetOpen(s32 value);
void x3_hudFadingTextSetVisible(s32 value);
void x3_hudQueuedTextSetVisible(s32 value);
void x3_cellMarkerSetActor(struct XenoActor *actor);

/* Enables the virtual pad for a unit: builds its top menu, sets hudCommandMenuSetOpen and state flags 0x10 and 0x80,
 * stores the actor and dispatches the scene state of top line 0. */
void x3_battleUnitVPadEnable(BattleUnit *battleUnit) {
    x3_vpadMenuBuild(battleUnit);
    x3_hudCommandMenuSetOpen(1);
    x3_hudFadingTextSetVisible(1);
    x3_hudQueuedTextSetVisible(1);
    x3_cellMarkerSetActor(battleUnit->motionActor);
    x3_sceneStateDispatch(x3_cursorMemoryGet(battleUnit, 0)->line);
}

static VPadMenuSlot gVPadMenuSlots[8];
extern s8 x3_gVPadSlotIds[];

/* Returns the id of the top menu line at the vertical cursor (0 when the line is not usable) and targets it in mode 0.
 */
s8 x3_vpadSlotValueGet(BattleUnit *battleUnit) {
    int vpadSlotIndex;

    vpadSlotIndex = x3_vpadMenuInputVertical();
    if (gVPadMenuSlots[vpadSlotIndex].isUsable != 0) {
        x3_cursorMemorySet(battleUnit, 0, vpadSlotIndex, 0);
        return x3_gVPadSlotIds[vpadSlotIndex];
    }
    return 0;
}

/* Turns the virtual pad off: hudCommandMenuSetOpen and state flags 0x10 and 0x80 cleared, stored actor cleared. */
void x3_vpadDisableChannels(void) {
    x3_hudCommandMenuSetOpen(0);
    x3_hudFadingTextSetVisible(0);
    x3_hudQueuedTextSetVisible(0);
    x3_cellMarkerSetActor(0);
}

void x3_sceneStateBlocksClear(void);

/* Clears the pending scene state blocks. */
void x3_vpadClearPending(void) {
    x3_sceneStateBlocksClear();
}

typedef struct VPadMenuEntry {
    unsigned char id;
    int nameId;
    int helpId;
} VPadMenuEntry;

typedef struct VPadMenuTable {
    VPadMenuEntry lines[8];
} VPadMenuTable;

extern const VPadMenuTable x3_gVPadMenuTable;


void x3_mrPackModeAAppendRecords(VPadMenuSlot *slots, s32 count);

/* Builds the top command menu of a unit. Each line from VPAD_TOP_LINE_ITEM on is usable when its submenu has an
 * entry for the unit's key (item and slot flags, action keys, battle slot entries, reserve members). Line 0 is always
 * usable, line 5 too; line 7 is unusable while threadFlags bit 2 or the facing-away flag is set. The loop bounds 0x58,
 * 0x40 and 0x36 are kept: the entry counts are not proven as table sizes. */
void x3_vpadMenuBuild(BattleUnit *battleUnit) {
    VPadMenuTable topMenuTable = x3_gVPadMenuTable;
    int key;
    int i;
    int entryId;

    key = battleUnit->stats->lookupKey;
    memset(gVPadMenuSlots, 0, sizeof(gVPadMenuSlots));
    for (i = 0; i < 8; i++) {
        x3_gVPadSlotIds[i] = topMenuTable.lines[i].id;
        gVPadMenuSlots[i].name = x3_stringTableGet(topMenuTable.lines[i].nameId);
        gVPadMenuSlots[i].help = x3_stringTableGet(topMenuTable.lines[i].helpId);
    }
    gVPadMenuSlots[0].isUsable = 1;
    for (entryId = 1; entryId < 0x58; entryId++) {
        if (x3_techAttackIsLearned(key, entryId) != 0) {
            gVPadMenuSlots[VPAD_TOP_LINE_ITEM].isUsable = 1;
            break;
        }
    }
    if (x3_calcStatGet(battleUnit, 0, 0x200) != 0) {
        gVPadMenuSlots[VPAD_TOP_LINE_ITEM].isUsable = 0;
    }
    for (entryId = 1; entryId < 0x58; entryId++) {
        if (x3_etherIsLearned(key, entryId) != 0) {
            gVPadMenuSlots[VPAD_TOP_LINE_SLOT].isUsable = 1;
            break;
        }
    }
    if (x3_calcStatGet(battleUnit, 0, 0x400) != 0) {
        gVPadMenuSlots[VPAD_TOP_LINE_SLOT].isUsable = 0;
    }
    for (entryId = 1; entryId < 0x40; entryId++) {
        int mask = 0xA;

        if (x3_battleItemCountGet(entryId) != 0) {
            if ((x3_battleItemRecordGet(entryId)->readyFlags & mask) == mask) {
                gVPadMenuSlots[VPAD_TOP_LINE_BATTLE_SLOT].isUsable = 1;
                break;
            }
        }
    }
    if (battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        gVPadMenuSlots[VPAD_TOP_LINE_BATTLE_SLOT].isUsable = 0;
    }
    for (entryId = 1; entryId < 0x36; entryId++) {
        if (x3_specialAttackIsLearned(key, entryId) != 0) {
            gVPadMenuSlots[VPAD_TOP_LINE_ACTION].isUsable = 1;
            break;
        }
    }
    gVPadMenuSlots[5].isUsable = 1;
    if (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) {
        gVPadMenuSlots[VPAD_TOP_LINE_RESERVE].isUsable = x3_reserveMembersGet(battleUnit, 0) > 0;
    } else {
        gVPadMenuSlots[VPAD_TOP_LINE_RESERVE].isUsable = 0;
    }
    if ((x3_gBattleRequest.battleFlags & 2) || (battleUnit->targetingFlags & BATTLE_UNIT_FACING_AWAY)) {
        gVPadMenuSlots[7].isUsable = 0;
    } else {
        gVPadMenuSlots[7].isUsable = 1;
    }
    x3_mrPackModeAAppendRecords(gVPadMenuSlots, 8);
}

static struct FadeTask *gVPadTask;

/* The update of the virtual pad's task: the task record is not read. */
static void vpadTaskUpdate(struct FadeTask *task) {
    (void)task;
    x3_vpadTickAll();
}

/* Claims a battle task for the virtual pad, keeps it in gVPadTask and sets its update to vpadTickAll. Returns 0
 * when no task is free; when a task is claimed the function ends without a return value. */
int x3_vpadTaskStart(void) {
    struct FadeTask *task = x3_battleTaskClaim();

    gVPadTask = task;
    if (task == 0) {
        return 0;
    }
    task->update = vpadTaskUpdate;
    /* The original fell off the end here and returned whatever its register held. The task is the useful value. */
    return 1;
}

/* Per-frame update of the virtual pad: party stats, target stats and boost gauges. */
void x3_vpadTickAll(void) {
    x3_vpadPartyStatsUpdate();
    x3_vpadTargetStatsUpdate();
    x3_vpadBoostGaugesUpdate();
}

void x3_hudPartyPanelSetVisible(int mode, int bitOn);

void x3_hudBoostGaugesSetVisible(s32 value);

void x3_hudBoostPromptsSetOpen(s32 value);

/* Stops the virtual pad: clears the three sub-modes of hudPartyPanelSetVisible, releases its task and clears flag 0x20
 * and hudBoostPromptsSetOpen. */
void x3_vpadTaskStop(void) {
    int i;

    if (gVPadTask != 0) {
        for (i = 0; i < 3; i++) {
            x3_hudPartyPanelSetVisible(i + 1, 0);
        }
        x3_battleTaskRelease(gVPadTask);
        gVPadTask = 0;
    }
    x3_hudBoostGaugesSetVisible(0);
    x3_hudBoostPromptsSetOpen(0);
}

void x3_hudTurnLaneSetVisible(s32 value);

/* Sets the scene state flags 0x8 and 0x20 on together. Nothing to do with the studio camera. */
void x3_vpadSceneFlagsSet(void) {
    x3_hudTurnLaneSetVisible(1);
    x3_hudBoostGaugesSetVisible(1);
}

/* Sets the scene state flags 0x8 and 0x20 off together. Nothing to do with the studio camera or a move. */
void x3_vpadSceneFlagsClear(void) {
    x3_hudTurnLaneSetVisible(0);
    x3_hudBoostGaugesSetVisible(0);
}

/* Fills a stats snapshot from one unit: name, hp, ep, break gauge, row masks, resist bytes and the unk_24 word. */
void x3_vpadStatSnapshotFill(BattleUnit *battleUnit, VPadStatSnapshot *snapshot) {
    snapshot->name = x3_batUnitNameGet(battleUnit->stats->lookupKey);
    snapshot->hp = battleUnit->stats->hp;
    snapshot->maxHp = battleUnit->stats->maxHp;
    snapshot->ep = battleUnit->stats->ep;
    snapshot->maxEp = battleUnit->stats->maxEp;
    snapshot->breakAmount = battleUnit->stats->breakAmount;
    snapshot->maxBreak = battleUnit->stats->maxBreak;
    snapshot->lookupKey = battleUnit->stats->lookupKey;
    snapshot->rowMask1 = x3_calcStatRowMask(battleUnit, 1);
    snapshot->rowMask0 = x3_calcStatRowMask(battleUnit, 0);
    snapshot->byte2C = x3_calcStatGet(battleUnit, 1, 0x1000) == 0 ? battleUnit->stats->resist[0] : 2;
    snapshot->byte2D = battleUnit->stats->resist[1];
    snapshot->byte2E = battleUnit->stats->resist[2];
    snapshot->byte2F = battleUnit->stats->resist[3];
    snapshot->byte30 = battleUnit->stats->resist[4];
    snapshot->field20 = battleUnit->stats->unk_24;
}

void x3_sceneSlotParamApply(int slotIndex, VPadStatSnapshot *slotParams);

void x3_sceneCellBytesSet(s8 cellByte);

static VPadStatSnapshot gVPadPartyStats;

/* Updates the party panels: snapshot and scene slot i + 1 for each unit of the unit table, or a cleared entry when a
 * unit is missing or has targetingFlags 0x4000 (kept). Then sets the cell bytes from L1 and L2. */
void x3_vpadPartyStatsUpdate(void) {
    BattleUnit **unitTable;
    BattleUnit *unitEntry;
    int partyCount;
    int i;

    partyCount = x3_unitTblGet(0, &unitTable);
    i = 0;
    if (partyCount > 0) {
        do {
            unitEntry = unitTable[i];
            if (unitEntry == 0 || (unitEntry->targetingFlags & 0x4000)) {
                x3_hudPartyPanelSetVisible(i + 1, 0);
            } else {
                x3_vpadStatSnapshotFill(unitEntry, &gVPadPartyStats);
                x3_hudPartyPanelSetVisible(i + 1, 1);
                x3_sceneSlotParamApply(i + 1, &gVPadPartyStats);
            }
            i++;
        } while (i < partyCount);
    }
    x3_sceneCellBytesSet((x3_dataVPadReadButtons(0) & (PAD_L2 | PAD_L1)) != 0);
}

static VPadStatSnapshot gVPadTargetStats;

void x3_sceneDataByteSet(signed char value);

/* Shows the picked target in the target stats panel (VPAD_TARGET_SCENE_SLOT) and sets the data byte from the info
 * level. */
void x3_vpadTargetStatsUpdate(void) {
    BattleUnit *pickedTarget;

    pickedTarget = x3_advanceBlockGet()->pickedTarget;
    if (pickedTarget != 0) {
        x3_vpadStatSnapshotFill(pickedTarget, &gVPadTargetStats);
        x3_sceneSlotParamApply(VPAD_TARGET_SCENE_SLOT, &gVPadTargetStats);
        x3_sceneDataByteSet(x3_vpadInfoLevelGet());
    }
}

s32 x3_vpadInfoLevelGet(void) {
    BattleUnit **units;
    BattleUnit *levelUnit;
    int unitCount;
    int i;
    s32 infoLevel;

    if (x3_advanceBlockGet()->entry != 0 && (x3_advanceBlockGet()->entry->flags & 0x88) != 0)
        return 0;

    unitCount = x3_unitTblGet(0, &units);
    infoLevel = 2;
    for (i = 0; i < unitCount; i++) {
        levelUnit = units[i];
        if (levelUnit == 0)
            continue;
        if (x3_unitPoolBonusGet(levelUnit, 0xB, 2, 0) != 0) {
            infoLevel = 3;
            break;
        }
        if (x3_unitPoolBonusGet(units[i], 0xB, 1, 0) != 0) {
            infoLevel = 2;
            break;
        }
    }
    return infoLevel;
}

/* Virtual pad reset: pad mode and pad data, then the two counter pairs (prototype in battle_init.h). */
/* Virtual pad reset: the non-negative counter (counterSetNonNegative 0), the key list (keyBuffClear) and the wep/sp
 * panel. */
void x3_dataVPadReset(void) {
    x3_counterSetNonNegative(0);
    x3_keyBuffClear();
    x3_turnOrderReset();
}

/* Lookup keys of the live units, 32 ints: keyBuffClear rebuilds them. */
static int gBattleUnitLookupKeys[32];

void x3_turnOrderApplyKeys(s32 *activeSlotLevels);

/* Rebuilds the key list: zeroes the buffer, copies the lookup key of every live unit into it in table order, then walks
 * it. */
/* Rebuilds the key list: zeroes the buffer, copies the lookup key of every live unit into it in table order, then
 * passes it to turnOrderApplyKeys. */
void x3_keyBuffClear(void) {
    int *keyListCursor;
    int i;
    BattleUnit *battleUnit;

    memset(gBattleUnitLookupKeys, 0, sizeof(gBattleUnitLookupKeys));
    keyListCursor = gBattleUnitLookupKeys;
    for (i = 0; i < x3_battleUnitCount(); i++) {
        battleUnit = x3_battleUnitGet(i);
        if (battleUnit != 0 && !(battleUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
            *keyListCursor = battleUnit->stats->lookupKey;
            keyListCursor++;
        }
    }
    x3_turnOrderApplyKeys(gBattleUnitLookupKeys);
}

void x3_turnOrderSetKind(int entry, int panelKind);

/* Walks the unit table once: remembers the panel index of the counter unit, feeds one record per live unit to
 * turnOrderSetKind with a panelKind (4 for untargetable units, 3 when the unit is broken, 2 before / 1 after
 * the counter unit otherwise), then sets the counter from remaining or the counter panel index (useRemaining). */
void x3_vpadTurnOrderPanelUpdate(int useRemaining) {
    int i;
    int panelIndex;
    int counterPanelIndex;
    int remaining;
    int panelKind;
    BattleUnit *turnUnit;

    i = 0;
    panelIndex = 0;
    counterPanelIndex = 0;
    remaining = x3_battleCounterGetRemaining();
    for (; i < x3_battleUnitCount(); i++) {
        turnUnit = x3_battleUnitGet(i);
        if (turnUnit != 0) {
            if (turnUnit == x3_battleUnitGet(remaining)) {
                counterPanelIndex = panelIndex;
            }
            panelKind = 4;
            if (!(turnUnit->targetingFlags & BATTLE_UNIT_UNTARGETABLE)) {
                if (x3_unitIsBroken(turnUnit) != 0) {
                    panelKind = 3;
                } else {
                    panelKind = (i < remaining) ? 2 : 1;
                }
            }
            x3_turnOrderSetKind(panelIndex, panelKind);
            panelIndex++;
        }
    }
    x3_counterSetNonNegative(useRemaining > 0 ? remaining : counterPanelIndex);
}

void x3_turnOrderBoostDrop(int requestedState);

/* Clears the unit's panel entry (kind 4), and when the unit sits in a cell of the 2 by 2 table, sets the alternate
 * state of the panel (kept: the loop bounds of the table are 2). */
void x3_vpadUnitPanelClear(BattleUnit *battleUnit) {
    int i;
    int col;

    for (i = 0; i < x3_battleUnitCount(); i++) {
        if (x3_battleUnitGet(i) == battleUnit) {
            x3_turnOrderSetKind(i, 4);
        }
    }

    for (i = 0; i < 2; i++) {
        for (col = 0; col < 2; col++) {
            if (x3_boostGridCellGet(i, col) == battleUnit) {
                x3_turnOrderBoostDrop(battleUnit->stats->lookupKey >= BATTLE_UNIT_COUNT);
            }
        }
    }
}

/* Enables the action entries (hudBoostPromptsSetOpen with 1). */
void x3_vpadActionEnable(void) {
    x3_hudBoostPromptsSetOpen(1);
}

/* Disables the action entries (hudBoostPromptsSetOpen with 0). */
void x3_vpadActionDisable(void) {
    x3_hudBoostPromptsSetOpen(0);
}

s32 x3_turnOrderBoostWait(s32 battleSlot, s32 unused_arg1, s32 active);

/* Binds the lookup key of a unit to a wep/sp panel; mode 1 passes 0 as the flag, every other mode 1. */
void x3_vpadBindLookupKey(BattleUnit *battleUnit, int wepSpPanelIndex, int panelMode) {
    x3_turnOrderBoostWait(wepSpPanelIndex, battleUnit->stats->lookupKey, panelMode != 1);
}

void x3_turnOrderBoostEnter(s32 side);
void x3_turnOrderBoostCancel(s32 side);

/* limitReached is 1 when the unit's lookup key is at least BATTLE_UNIT_COUNT (kept: the compare with the zeroed local
 * is the original shape). The count argument is not used here. Broken units call turnOrderBoostEnter, the
 * others turnOrderBoostCancel. */
void x3_vpadApplyCountLimit(BattleUnit *battleUnit, s32 limitCount) {
    int limitReached;

    limitReached = 0;
    limitReached = (battleUnit->stats->lookupKey < BATTLE_UNIT_COUNT) == limitReached;
    if (x3_unitIsBroken(battleUnit) != 0) {
        x3_turnOrderBoostEnter(limitReached);
        return;
    }
    x3_turnOrderBoostCancel(limitReached);
}

/* Four words of a boost gauge snapshot: progress, progressMax (100), stock, maxStock. */
typedef struct SceneWordQuad {
    int progress;
    int progressMax;
    int stock;
    int maxStock;
} SceneWordQuad;

void x3_sceneQuadPairSet(s32 mode, SceneWordQuad *source);

/* Copies the two boost gauges into the scene quad pairs 0 and 1 (sceneQuadPairSet). */
void x3_vpadBoostGaugesUpdate(void) {
    SceneWordQuad gaugeSnapshot;
    struct BoostGauge *gauge;

    gauge = x3_boostGaugeAt(0);
    gaugeSnapshot.progress = gauge->progress;
    gaugeSnapshot.progressMax = 100;
    gaugeSnapshot.stock = gauge->stock;
    gaugeSnapshot.maxStock = gauge->maxStock;
    x3_sceneQuadPairSet(0, &gaugeSnapshot);

    gauge = x3_boostGaugeAt(1);
    gaugeSnapshot.progress = gauge->progress;
    gaugeSnapshot.progressMax = 100;
    gaugeSnapshot.stock = gauge->stock;
    gaugeSnapshot.maxStock = gauge->maxStock;
    x3_sceneQuadPairSet(1, &gaugeSnapshot);
}

/* .bss: the uninitialized data of this file, in address order. */
static VPadStatSnapshot gVPadPartyStats;
static VPadStatSnapshot gVPadTargetStats;
static int gBattleUnitLookupKeys[32];
static struct FadeTask *gVPadTask;
static VPadMenuSlot gVPadMenuSlots[8];

/* .rodata: the top command menu lines (id, name string id, help string id). */
const VPadMenuTable x3_gVPadMenuTable = {
    {{1, 1, 2}, {2, 3, 4}, {3, 5, 6}, {4, 9, 10}, {5, 7, 8}, {6, 105, 106}, {7, 11, 12}, {8, 13, 14}}};
