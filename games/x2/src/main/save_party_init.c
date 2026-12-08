#include "common.h"
#include "main/save_screen.h"
#include "shared.h"
#include "main/pad.h"
#include "main/save_party_init.h"
#include "main/sound_driver.h"
#include "main/game_camera.h"
#include "main/txd_table_entry.h"
#include "main/msg_state.h"
#include "main/xgl_cd.h"
#include "main/xgl_flags.h"
#include "main/game_data.h"
#include "main/pt_member.h"
#include "main/runtime.h"
#include "main/tya_display_setting.h"
#include "main/menu_selection.h"
#include "x2_options.h"
#include "x2_release.h"

/* PORT: the options of the options page are settings of the program that hold for every save
 * (x2_options.h). Writes them into the save data, in place of the values a save brought. */
void x2_saveDataApplyOptions(void) {
    X2SystemOptions options;

    x2_system_options_get(&options);
    x2_SaveData.soundMode = options.sound;
    x2_SaveData.dolby_digital = options.dolby_digital;
    /* 1 (Japan) or 2 (North America) shows the captions, as the options page sets it. */
    x2_SaveData.caption_all = options.subtitles ? (x2_release_is_japanese() ? 1 : 2) : 0;
    x2_SaveData.actuatorMode = options.vibration ? 0 : 1;
    x2_SaveData.cursor_memory_alt = options.expert_menus;
    x2_SaveData.cursor_memory = options.cursor_memory;
    x2_SaveData.displayOffsetX = options.screen_x;
    x2_SaveData.displayOffsetY = options.screen_y;
}

/* PORT: keeps the options of the save data, which the player has just changed, as settings. */
void x2_saveDataStoreOptions(void) {
    X2SystemOptions options;

    options.sound = x2_SaveData.soundMode;
    options.dolby_digital = x2_SaveData.dolby_digital;
    options.subtitles = x2_SaveData.caption_all != 0;
    options.vibration = x2_SaveData.actuatorMode == 0;
    options.expert_menus = x2_SaveData.cursor_memory_alt;
    options.cursor_memory = x2_SaveData.cursor_memory;
    options.screen_x = x2_SaveData.displayOffsetX;
    options.screen_y = x2_SaveData.displayOffsetY;
    x2_system_options_set(&options);
}

void x2_saveDataSetDefaults(void) {
    x2_SaveData.soundMode = 1;
    x2_SaveData.caption_all = x2_release_is_japanese() ? 1 : 2;
    x2_SaveData.cursor_memory = 0;
    x2_SaveData.cursor_memory_alt = 0;
    x2_SaveData.actuatorMode = 0;
    x2_SaveData.dolby_digital = 0;
    x2_tyaDisplaySetting(TYA_DISPLAY_RESET);
}

/* signed char: ptReset tests it with lb. */
extern signed char x2_menuLoadPending;

/* Sets the load-pending flag that ptReset reads. */
void x2_menuRequestLoad(void) {
    x2_menuLoadPending = 1;
}

extern char x2_menuMainTxdPath[];
extern char x2_menuTutorialTxdPath[];
extern int menuMainTxdBuffer[];
extern int menuTutorialTxdBuffer[];

/* Reads yosikawa\MainMenu.txd and yosikawa\Tutorial.txd from the disc into their buffers, then polls
 * xglCdServiceIfPending until it returns 0. */
void x2_menuLoadTxds(void) {
    x2_xglCdReadFile(x2_menuMainTxdPath, menuMainTxdBuffer, 1, CD_NOTIFY_CURRENT);
    x2_xglCdReadFile(x2_menuTutorialTxdPath, menuTutorialTxdBuffer, 1, CD_NOTIFY_CURRENT);
    do {
    } while (x2_xglCdServiceIfPending() != 0);
}

PartyMemberStatus ptMemberStatuses[10];
extern PartyMemberExpPoints x2_slotRecordTable[];

PartyMember ptMemberRecords[10];

/* gameWork.control bit set while ptState.progress is attached to a uwamono (uwamono_objx.c's script
 * native reads it back as a 0/1 value). */
#define CONTROL_PARTY_ATTACHED 0x800

extern int x2_partyAttachMapIdTable[8];

/* Resets the party. On a pending load it first calls selectionFlagTableInit and
 * configScreenStateReset, writes the default settings (saveDataSetDefaults), applies them to the
 * pads, soundStereoSet and the display offset as padApplySaveSettings does, and reads the menu
 * text tables (menuLoadTxds). Then it rebuilds the ten member records, clears the party state,
 * stamps the play time, adds the default members, makes slot 0 current and clears the
 * selection block and the pending flag. */
void x2_ptReset(void) {
    XglClock now;
    int i;
    int j;
    int k;

    if (x2_menuLoadPending) {
        x2_selectionFlagTableInit();
        x2_configScreenStateReset();
        x2_saveDataSetDefaults();
        /* PORT: the options are the program's settings, not the defaults (x2_options.h). */
        x2_saveDataApplyOptions();
        x2_PadData[0].actuatorMode = x2_PadData[1].actuatorMode = x2_SaveData.actuatorMode;
        x2_soundStereoSet(x2_SaveData.soundMode != 0);
        x2_tyaSetDisplayOffset(x2_SaveData.displayOffsetX, x2_SaveData.displayOffsetY);
        x2_menuLoadTxds();
    }
    x2_ptProgressRecord.mapId = -1;
    x2_ptProgressRecord.memberMask = 0;
    x2_ptProgressRecord.mapFlag = 0;
    for (i = 0; i < 10; i++) {
        ptMemberStatuses[i].text = x2_txdTableEntry(menuMainTxdBuffer, i);
        ptMemberStatuses[i].textAlt = x2_txdTableEntry(menuMainTxdBuffer, i + 17);
        ptMemberStatuses[i].memberIndex = i;
        for (j = 0; j < 4; j++) {
            x2_ptMemberTakenTable[i].header[j] = 0;
            for (k = 7; k >= 0; k--) {
                x2_ptMemberTakenTable[i].cells[j][k] = 0;
            }
            x2_ptMemberTakenTable[i].entries[j] = 0;
        }
        x2_ptMemberTakenTable[i].openGroup = 0;
        x2_ptMemberTakenTable[i].takenCount = 0;
        x2_ptMemberTakenTable[i].entry_count = 0;
        /* Members 0-6 are ids 1-7 on slot records 0-6, members 7-9 ids 11-13 on records 10-12. */
        if (i >= 7 && i < 10) {
            ptMemberRecords[i].id = i + 4;
            ptMemberRecords[i].limits = &x2_slotRecordTable[i + 3];
        } else {
            ptMemberRecords[i].limits = &x2_slotRecordTable[i];
            ptMemberRecords[i].id = i + 1;
        }
        ptMemberRecords[i].status = &ptMemberStatuses[i];
        ptMemberRecords[i].buffer = &x2_ptMemberTakenTable[i];
        x2_ptState.slots[i] = 0;
        x2_ptState.roster[i] = 0;
    }
    x2_ptState.progress = &x2_ptProgressRecord;
    x2_ptState.splitMode = 0;
    x2_ptState.frontIndex = 0;
    x2_ptState.backIndex = 0;
    x2_ptState.counts[0] = 0;
    x2_ptState.counts[1] = 0;
    x2_ptState.counts[2] = 0;
    x2_xglClockRead(&now);
    /* The same record as ptProgressRecord, reloaded through the pointer just stored: written as
     * ptProgressRecord.playTime the store goes to the symbol address and the bytes change. */
    x2_ptState.progress->playTime = x2_xglClockDayTime2UInt(&now);
    x2_ptResetStatusBlock();
    x2_ptAddMember(1);
    x2_ptAddMember(4);
    x2_ptAddMember(5);
    x2_ptAddMember(2);
    x2_ptAddMember(3);
    x2_ptAddMember(6);
    x2_ptAddMember(7);
    x2_ptAddMember(11);
    x2_ptAddMember(12);
    x2_ptAddMember(13);
    x2_ptSetCurrentSlot(0);
    x2_ptRefresh();
    x2_selectionKeyItemBitsClear();
    x2_menuLoadPending = 0;
}

PartyMember *x2_ptMemberRecordAt(int index) {
    return &ptMemberRecords[index];
}

/* Returns the first of the 10 slots whose id matches, or NULL. */
PartyMember *x2_ptMemberRecordFindById(int id) {
    PartyMember *found = 0;
    int entry_index;

    for (entry_index = 0; entry_index < 10; entry_index++) {
        if (ptMemberRecords[entry_index].id == id) {
            found = &ptMemberRecords[entry_index];
            break;
        }
    }
    return found;
}

/* Saves the current map, the actor's position and the split mode in ptState.progress as the
 * return place, enters or leaves split mode as runSplit asks and starts the transition to the
 * map of kind (partyAttachMapIdTable). Attaches nothing to a uwamono. */
void x2_uwamonoAttachCurrent(unsigned int kind, int runSplit) {
    PartyProgress *progress = x2_ptState.progress;

    if (progress->mapId == -1 && x2_uwamonoCurrentIndex != -1 && kind < 8) {
        progress->mapId = x2_gameWork.mapId;
        /* the 16-byte position, copied as the two 64-bit values saveWriteImage saves */
        __builtin_memcpy(progress->position, &x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor->position,
                         sizeof(progress->position));
        progress->savedSplitMode = x2_ptState.splitMode;
        if (runSplit && x2_ptState.splitMode == 0) {
            x2_ptEnterSplit();
        } else if (!runSplit && x2_ptState.splitMode != 0) {
            x2_ptLeaveSplit();
        }
        if (!runSplit && kind == 7) {
            x2_xglFlagsSet1(0x2F0, 1);
        }
        x2_gameWork.control |= CONTROL_PARTY_ATTACHED;
        x2_uwamonoSetTransition(0, x2_partyAttachMapIdTable[kind], kind == 6 ? 4 : 201, 0);
        x2_msgResetAll();
    }
}

/* Detaches ptState.progress: restores the split mode saved on attach, clears flag 0x2F0 and
 * CONTROL_PARTY_ATTACHED, starts the transition back to the saved map and marks it detached. */
void x2_uwamonoDetachCurrent(void) {
    if (x2_ptState.progress->mapId != -1) {
        if (x2_ptState.progress->savedSplitMode != 0) {
            if (x2_ptState.splitMode == 0) {
                x2_ptEnterSplit();
            }
        } else if (x2_ptState.splitMode != 0) {
            x2_ptLeaveSplit();
        }
        x2_xglFlagsSet1(0x2F0, 0);
        x2_gameWork.control &= ~CONTROL_PARTY_ATTACHED;
        x2_uwamonoSetTransition(0, x2_ptState.progress->mapId, -2, 0);
        x2_msgResetAll();
        x2_ptState.progress->mapId = -1;
    }
}

unsigned char x2_backMemberCounterpartIdTable[3] = {0x02, 0x06, 0x07};

signed char x2_menuLoadPending = 1;

unsigned char x2_selectionWindowCount = 0;

unsigned char x2_selectionPlainCount = 0;

char x2_menuMainTxdPath[24] = "yosikawa\\MainMenu.txd";

char x2_menuTutorialTxdPath[24] = "yosikawa\\Tutorial.txd";

int x2_partyAttachMapIdTable[8] = {1010, 2110, 2210, 3120, 3410, 4310, 4610, 5010};

/* 99 records: the 88 of the members, then the eleven shared command records (menu_draw.c reads them as
 * x2_attackRecordTable[88 + n]; in the original they lay right behind the table and the texts bound by
 * x2_commandRecordTextsBind cover all 99). */
struct LookupRecord x2_attackRecordTable[99] = {
    {0, {2, 2, 0}, 1, 1, 1, 1, 0, 0, 0, 0x44},  {0, {2, 1, 0}, 1, 2, 1, 1, 0, 0, 0, 0x44},
    {0, {1, 1, 0}, 1, 3, 1, 1, 0, 0, 0, 0x44},  {0, {1, 2, 0}, 1, 4, 1, 1, 0, 0, 0, 0x44},
    {0, {3, 0, 0}, 1, 10, 1, 1, 0, 2, 0, 0x44}, {0, {3, 0, 0}, 1, 9, 1, 1, 2, 0, 0, 0x44},
    {0, {3, 3, 0}, 1, 12, 1, 1, 2, 0, 0, 0x44}, {0, {2, 2, 0}, 1, 1, 1, 1, 0, 0, 0, 0x4},
    {0, {2, 1, 0}, 1, 2, 1, 1, 0, 0, 0, 0x4},   {0, {1, 1, 0}, 1, 3, 1, 1, 0, 0, 0, 0x4},
    {0, {1, 2, 0}, 1, 4, 1, 1, 0, 0, 0, 0x4},   {0, {3, 0, 0}, 1, 10, 1, 1, 0, 1, 0, 0x4},
    {0, {3, 0, 0}, 1, 7, 1, 1, 0, 0, 0, 0x1},   {0, {3, 3, 0}, 1, 8, 1, 1, 3, 0, 0, 0x1},
    {0, {3, 0, 0}, 1, 11, 2, 2, 0, 0, 0, 0x20}, {0, {3, 3, 0}, 1, 11, 2, 2, 0, 0, 0, 0x80},
    {0, {3, 3, 3}, 1, 11, 2, 2, 0, 0, 0, 0x20}, {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},
    {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},   {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},
    {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},   {0, {2, 2, 0}, 1, 1, 1, 1, 0, 0, 0, 0x1},
    {0, {2, 1, 0}, 1, 2, 1, 1, 0, 0, 0, 0x1},   {0, {1, 1, 0}, 1, 3, 1, 1, 0, 0, 0, 0x1},
    {0, {1, 2, 0}, 1, 4, 1, 1, 0, 0, 0, 0x1},   {0, {3, 0, 0}, 1, 10, 1, 1, 0, 1, 0, 0x4},
    {0, {3, 0, 0}, 1, 7, 1, 1, 0, 0, 0, 0x1},   {0, {3, 3, 0}, 1, 8, 1, 1, 3, 0, 0, 0x1},
    {0, {2, 2, 0}, 1, 1, 1, 1, 0, 0, 0, 0xC},   {0, {2, 1, 0}, 1, 2, 1, 1, 0, 0, 0, 0xC},
    {0, {1, 1, 0}, 1, 3, 1, 1, 0, 0, 0, 0xC},   {0, {1, 2, 0}, 1, 4, 1, 1, 0, 0, 0, 0xC},
    {0, {3, 0, 0}, 1, 10, 1, 1, 0, 2, 0, 0xC},  {0, {3, 0, 0}, 1, 9, 1, 1, 2, 0, 0, 0x9},
    {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},   {0, {3, 0, 0}, 1, 11, 2, 2, 0, 0, 0, 0x2},
    {0, {3, 3, 0}, 1, 11, 2, 2, 0, 0, 0, 0x2},  {0, {3, 3, 3}, 1, 11, 2, 2, 0, 0, 0, 0x2},
    {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},   {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},
    {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},   {0, {0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0x0},
    {0, {2, 2, 0}, 1, 1, 1, 2, 0, 0, 0, 0x2},   {0, {2, 1, 0}, 1, 2, 1, 2, 0, 0, 0, 0x2},
    {0, {1, 1, 0}, 1, 3, 1, 2, 0, 0, 0, 0x2},   {0, {1, 2, 0}, 1, 4, 1, 2, 0, 0, 0, 0x2},
    {0, {3, 0, 0}, 1, 10, 1, 2, 0, 0, 0, 0x2},  {0, {3, 0, 0}, 1, 7, 1, 2, 0, 0, 0, 0x2},
    {0, {3, 3, 0}, 1, 8, 1, 2, 3, 0, 0, 0x2},   {0, {2, 0, 0}, 1, 0, 1, 1, 0, 0, 0, 0x4},
    {0, {1, 0, 0}, 1, 0, 2, 2, 0, 0, 0, 0x80},  {0, {3, 0, 0}, 1, 0, 2, 2, 0, 0, 0, 0x80},
    {0, {1, 29, 0}, 1, 0, 1, 2, 0, 0, 0, 0x4},  {0, {2, 4, 0}, 1, 0, 1, 2, 0, 0, 0, 0x24},
    {0, {2, 8, 0}, 1, 0, 1, 1, 0, 0, 0, 0x1},   {0, {2, 1, 0}, 1, 0, 1, 1, 0, 0, 0, 0x44},
    {0, {2, 16, 0}, 1, 0, 2, 2, 0, 0, 0, 0x8},  {0, {3, 4, 1}, 2, 0, 2, 2, 0, 0, 0, 0x80},
    {0, {3, 8, 1}, 1, 0, 1, 2, 0, 0, 0, 0x41},  {0, {2, 0, 0}, 1, 0, 1, 1, 0, 0, 0, 0x4},
    {0, {1, 0, 0}, 1, 0, 2, 2, 0, 0, 0, 0x2},   {0, {3, 0, 0}, 1, 0, 2, 2, 0, 0, 0, 0x2},
    {0, {1, 29, 0}, 2, 0, 2, 2, 0, 0, 0, 0x2},  {0, {2, 4, 0}, 1, 0, 2, 2, 0, 0, 0, 0x2},
    {0, {2, 8, 0}, 1, 0, 2, 2, 0, 3, 0, 0x42},  {0, {2, 1, 0}, 1, 0, 1, 1, 0, 0, 0, 0x11},
    {0, {2, 16, 0}, 1, 0, 1, 1, 0, 0, 0, 0xC},  {0, {3, 29, 1}, 2, 0, 2, 2, 0, 0, 0, 0x80},
    {0, {3, 16, 1}, 1, 0, 2, 2, 0, 0, 0, 0x8},  {0, {2, 0, 0}, 1, 0, 1, 1, 0, 0, 0, 0x4},
    {0, {1, 0, 0}, 1, 0, 1, 2, 0, 0, 0, 0x2},   {0, {3, 0, 0}, 1, 0, 1, 2, 0, 0, 0, 0x2},
    {0, {1, 29, 0}, 1, 0, 2, 2, 0, 0, 0, 0x80}, {0, {2, 4, 0}, 1, 0, 1, 2, 0, 0, 0, 0x2},
    {0, {2, 8, 0}, 1, 0, 1, 1, 0, 0, 0, 0x41},  {0, {2, 1, 0}, 1, 0, 2, 2, 0, 0, 0, 0x10},
    {0, {2, 16, 0}, 1, 0, 2, 2, 0, 0, 0, 0x8},  {0, {3, 5, 1}, 1, 0, 2, 2, 0, 0, 0, 0x80},
    {0, {3, 8, 1}, 2, 0, 2, 2, 0, 0, 0, 0x40},  {0, {4, 1, 0}, 1, 11, 1, 2, 2, 0, 0, 0x11},
    {0, {3, 6, 1}, 2, 0, 3, 2, 1, 4, 0, 0x0},   {0, {7, 1, 2}, 2, 11, 2, 2, 2, 0, 0, 0x40},
    {0, {7, 3, 3}, 2, 11, 1, 2, 2, 0, 0, 0x2},  {0, {3, 1, 4}, 1, 11, 2, 2, 2, 0, 0, 0x80},
    {0, {5, 2, 5}, 1, 10, 1, 1, 2, 0, 0, 0x4},  {0, {3, 2, 6}, 1, 10, 1, 1, 2, 5, 0, 0x4},
    {0, {7, 6, 7}, 1, 11, 2, 2, 2, 0, 0, 0x0},  {0, {5, 6, 8}, 1, 11, 1, 2, 3, 0, 0, 0xC},
    {0, {4, 3, 9}, 1, 10, 1, 1, 2, 0, 0, 0x1},
    {0, {2, 6, 10}, 2, 11, 4, 2, 2, 6, 0, 0x0},
    {0, {6, 1, 11}, 2, 0, 3, 2, 3, 7, 0, 0x0},
    {0, {3, 2, 12}, 1, 11, 2, 2, 3, 0, 0, 0x80},
    {0, {2, 1, 13}, 1, 10, 1, 1, 3, 0, 0, 0x4},
    {0, {5, 7, 14}, 2, 11, 1, 2, 2, 0, 0, 0xA},
    {0, {4, 3, 15}, 1, 11, 2, 2, 3, 0, 0, 0x40},
    {0, {4, 0, 0}, 1, 0, 1, 2, 4, 0, 0, 0x2},
    {0, {4, 0, 0}, 2, 0, 1, 2, 5, 0, 0, 0x4},
    {0, {4, 0, 0}, 1, 0, 2, 2, 4, 0, 0, 0x80},
    {0, {4, 0, 0}, 3, 0, 2, 2, 6, 0, 0, 0x80},
};

/* Indexed by character id: entry 0 lay on the padding of the last shared command record, the others are the
 * per-kind capacities that menu_scene.c reads at id - 4 (x2_selectionMemberCapacityTable + 1). */
unsigned char x2_selectionMemberCapacityTable[17] = {0, 7, 7, 3, 7, 6, 3, 7, 3, 3, 3, 0, 0, 0, 0, 0, 0};

unsigned short x2_selectionSlotOpenCostTable[28] = {300,  300,  300,  300,  300,  300,  300,  600,  600,  600,
                                                 600,  600,  600,  600,  600,  1200, 1200, 1200, 1200, 1200,
                                                 1200, 1200, 1200, 2400, 2400, 2400, 2400, 4800};

unsigned short x2_selectionSlotRewardTable[28] = {450,  450,  450,  450,  450,  450,  450,  900,  900,  900,
                                               900,  900,  900,  900,  900,  1800, 1800, 1800, 1800, 1800,
                                               1800, 1800, 1800, 1800, 3600, 3600, 3600, 7200};

/* The selection records, 128 of them (the original labelled the first bytes of this table on their own). */
SelectionRecord x2_selectionRecordTable[128] = {
    {2, 1, 200, 0, 0}, {2, 4, 150, 0, 0}, {0, 5, 100, 0, 0}, {0, 7, 100, 0, 0},
    {2, 48, 200, 0, 0}, {2, 49, 200, 0, 0}, {1, 29, 100, 0, 0}, {1, 30, 150, 0, 0},
    {2, 42, 150, 0, 0}, {0, 16, 100, 0, 0}, {1, 33, 150, 0, 0}, {1, 34, 150, 0, 0},
    {2, 9, 150, 0, 0}, {2, 14, 150, 0, 0}, {1, 31, 150, 0, 0}, {1, 32, 150, 0, 0},
    {2, 32, 200, 0, 0}, {2, 31, 200, 0, 0}, {2, 33, 200, 0, 0}, {2, 34, 200, 0, 0},
    {2, 10, 150, 0, 0}, {2, 11, 150, 0, 0}, {2, 12, 150, 0, 0}, {2, 13, 150, 0, 0},
    {2, 15, 150, 0, 0}, {2, 16, 150, 0, 0}, {2, 17, 150, 0, 0}, {2, 18, 150, 0, 0},
    {2, 43, 300, 1, 0}, {0, 17, 400, 2, 0}, {0, 26, 600, 3, 0}, {1, 45, 600, 4, 0},
    {2, 24, 300, 0, 0}, {2, 23, 300, 0, 0}, {2, 22, 300, 0, 0}, {2, 25, 300, 0, 0},
    {2, 29, 300, 0, 0}, {2, 27, 300, 0, 0}, {2, 28, 300, 0, 0}, {2, 30, 300, 0, 0},
    {2, 7, 600, 0, 0}, {2, 2, 600, 0, 0}, {2, 3, 600, 0, 0}, {2, 8, 400, 0, 0},
    {2, 39, 500, 5, 0}, {0, 1, 500, 0, 0}, {0, 3, 400, 0, 0}, {1, 38, 600, 6, 0},
    {0, 8, 200, 0, 0}, {0, 9, 200, 0, 0}, {0, 12, 200, 0, 0}, {0, 13, 200, 0, 0},
    {2, 50, 400, 0, 0}, {2, 51, 400, 0, 0}, {2, 19, 500, 7, 0}, {2, 35, 400, 0, 0},
    {1, 56, 400, 0, 0}, {1, 55, 400, 0, 0}, {1, 57, 400, 0, 0}, {1, 58, 400, 0, 0},
    {2, 40, 1200, 8, 0}, {0, 15, 1000, 9, 0}, {0, 28, 1500, 10, 0}, {1, 53, 1200, 11, 0},
    {2, 5, 800, 0, 0}, {2, 46, 1200, 12, 0}, {0, 4, 600, 0, 0}, {1, 35, 1500, 13, 0},
    {1, 59, 500, 0, 0}, {1, 60, 500, 0, 0}, {1, 61, 500, 0, 0}, {1, 62, 500, 0, 0},
    {2, 6, 800, 0, 0}, {0, 20, 1000, 14, 0}, {1, 36, 1000, 0, 0}, {1, 48, 1200, 15, 0},
    {0, 11, 400, 0, 0}, {0, 6, 400, 0, 0}, {0, 14, 400, 0, 0}, {0, 10, 400, 0, 0},
    {2, 41, 1200, 0, 0}, {2, 44, 800, 0, 0}, {1, 37, 800, 0, 0}, {1, 50, 1000, 16, 0},
    {2, 38, 1200, 0, 0}, {0, 18, 1500, 17, 0}, {1, 43, 1500, 0, 0}, {1, 39, 1800, 18, 0},
    {2, 21, 1000, 0, 0}, {2, 20, 800, 0, 0}, {0, 25, 800, 0, 0}, {1, 49, 1800, 19, 0},
    {0, 23, 3600, 20, 0}, {0, 21, 3600, 21, 0}, {1, 44, 3600, 22, 0}, {1, 41, 3600, 23, 0},
    {2, 36, 2400, 0, 0}, {2, 45, 4000, 24, 0}, {1, 40, 4000, 0, 0}, {1, 46, 3200, 0, 0},
    {2, 37, 2800, 0, 0}, {0, 27, 4800, 25, 0}, {0, 19, 2400, 0, 0}, {1, 47, 3200, 0, 0},
    {1, 52, 3600, 26, 0}, {1, 54, 3200, 0, 0}, {1, 42, 2800, 27, 0}, {0, 2, 2400, 0, 0},
    {2, 47, 9600, 28, 0}, {0, 24, 7200, 29, 0}, {0, 22, 7200, 30, 0}, {1, 51, 8000, 31, 0},
    {1, 63, 0, 0, 0}, {2, 52, 0, 0, 0}, {2, 53, 0, 0, 0}, {2, 54, 0, 0, 0},
    {2, 55, 0, 0, 0}, {2, 56, 0, 0, 0}, {2, 57, 0, 0, 0}, {0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0},
};
