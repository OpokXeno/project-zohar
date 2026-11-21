/*
 * The BATTLE CONFIG debug menu: a main page (THINK, MONSTER SET, the three
 * party rows, invincible (MUTEKI) and ICHIGEKI rows, LEARN ALL, CF FLAG, GATTAI, MEMBER), an equip page
 * for the selected unit, and a script page.
 */
#include "common.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_cd.h"
#include "main/pt_member.h"
#include "main/menu_scene.h"
#include "shared.h"
#include "ov01/calc.h"
#include "ov01/debug_entry.h"
#include "ov01/choice_menu.h"
#include "main/pad.h"
#include "ov01/data_box.h"
#include "ov01/data_file_load.h"
#include "ov01/scene.h"
#include "main/xgl_studio.h"
#include "main/res_get_path.h"
#include "main/save_party_init.h"
#include "ov01/sb_vm.h"

/* Debug menu layout: the menu starts at (CONFIG_MENU_X, CONFIG_MENU_Y), rows are CONFIG_ROW_HEIGHT lines apart,
 * and one value column is CONFIG_GLYPH_WIDTH pixels wide. */
#define CONFIG_MENU_X 12
#define CONFIG_MENU_Y 12
#define CONFIG_ROW_HEIGHT 10
#define CONFIG_GLYPH_WIDTH 8
#define CONFIG_PARTY_COUNT 3
#define CONFIG_NO_MAX 999
#define CONFIG_GATTAI_BASE 0x16000
#define SKILL_CYCLE_LEN 5
#define CONFIG_PARTY_CHARA_MAX 0xF
#define CONFIG_PARTY_POS_MAX 0x1F
#define CONFIG_CF_FLAG_MAX 0xFFFF
#define CONFIG_GATTAI_MAX 0x51
#define CONFIG_MEMBER_MAX 0x3FF
#define CONFIG_UNIT_INDEX_MAX 15
#define CONFIG_SKILL_BYTE_MAX 64
#define CONFIG_ACC_MAX 40
#define CONFIG_LEARN_BYTE_MAX 255
#define CONFIG_CLOTH_MIN 0x10001
#define CONFIG_CLOTH_MAX 0x10028
#define CONFIG_SUBPILOT_MAX 0xA
#define CONFIG_LEVEL_MAX 99
#define CONFIG_SCRIPT_NO_MAX 9999

/* Pages of the debug menu, the values of configPageState. */
enum ConfigPage { CONFIG_PAGE_MAIN = 0, CONFIG_PAGE_EQUIP = 1 };

/* Callees defined outside this allocation. Results are declared only where a caller reads them. */
int x2_valLR(int *, int, int, int);
int x2_configPlayer(int slot);
int x2_configPlPos(int slot);
extern int x2_configMonsSetNo;
extern int x2_configCFFlagValue;
extern int x2_configCpUDispFlag;
extern int x2_configPlMutekiFlag;
extern int x2_configEnMutekiFlag;
extern int x2_configPlIchigekiFlag;
extern int x2_configStockMugenFlag;
extern int x2_configLearnAllFlag;

/* Mute and ICHIGEKI rows of the main page: constant 0 in this build. */
int x2_configPlMutekiGet(void) {
    return 0;
}

int x2_configEnMutekiGet(void) {
    return 0;
}

int x2_configPlIchigekiGet(void) {
    return 0;
}

int x2_configStockMugenGet(void) {
    return 0;
}

void x2_configDummy(void) {}

void x2_configDummy_00AA9368(void) {}

void x2_configDummy_00AA9370(void) {}

void x2_configDummy_00AA9378(void) {}

extern int x2_configThinkNo;
static enum ConfigPage configPageState;
static int configMainColumn;
static int configMainRow;
static int configEquipColumn;
static int configEquipRow;
static int configScriptNumber;

/* Clears the page state and the words after it, then sets the debug defaults of the main page. */
void x2_configInit(void) {
    configMainRow = 0;
    configEquipRow = 0;
    configPageState = CONFIG_PAGE_MAIN;
    configMainColumn = 0;
    configEquipColumn = 0;
    x2_configThinkNo = x2_thinkNoGet();
    x2_configMonsSetNo = x2_cfMonsSetNoGet();
    x2_configCFFlagValue = x2_cfEventGet();
    x2_configCpUDispFlag = 0;
    configScriptNumber = 0;
    x2_ptReset();
}

/* Callees of the debug menu, prototypes from their definitions (src/main/pt_member.c, src/ov01/choice_menu.c,
 * src/ov01/scene.c). */
int x2_configMenuFrame(int param);

/* Runs the debug menu frame until it reports done. Mode 1 copies the three party status bytes first. */
int x2_configMenuRun(int mode) {
    int slot;
    TgtSlot *party;
    int clearGreen;

    x2_xglRenderClearFrame();
    clearGreen = 64;
    x2_ClearEnv.value.color_a = 128;
    x2_ClearEnv.value.color_g = clearGreen;
    x2_ClearEnv.value.color_b = 0;
    x2_ClearEnv.value.color_r = 0;
    x2_studioSceneFlagSet();
    if (mode == 1) {
        party = x2_ov01PartyListGet();
        slot = 0;
        do {
            party[slot].charaId = x2_ptGetStatusBlock()->memberIds[slot];
            slot++;
        } while (slot < CONFIG_PARTY_COUNT);
    }
    while (x2_configMenuFrame(mode) != 1) {
        if (x2_ov01SoftResetPressed() != 0) {
            return 0;
        }
        x2_xglSleep();
    }
    x2_studioSceneFlagClear();
    x2_xglSleep();
    return 1;
}

int x2_valUD(int *value, int min, int max, int step);

/* Row cursor of a debug menu: counts the handlers, moves the cursor, clears the marker column when the
 * cursor row changes, draws the marker and runs the handler of the current row. The original has no return
 * statement: the caller's menuDone takes what the row handler left in the return register, the handler's result,
 * which is returned here. */
int x2_configMenuUpdate(int (**rowHandlers)(void), int baseX, int baseY, int *markerColumn, int *cursorRow) {
    int handlerCount;
    int oldRow;

    handlerCount = 0;
    while (rowHandlers[handlerCount] != 0) {
        handlerCount++;
    }
    oldRow = *cursorRow;
    x2_valUD(cursorRow, 0, handlerCount - 1, 1);
    if (oldRow != *cursorRow) {
        *markerColumn = 0;
    }
    x2_xglFontDebugPrintf(baseX + *markerColumn * CONFIG_GLYPH_WIDTH,
                       baseY + *cursorRow * CONFIG_ROW_HEIGHT + CONFIG_ROW_HEIGHT, ">");
    return rowHandlers[*cursorRow]();
}

void x2_configMainPageDraw(int x, int y);
void x2_configStockMugenApply(void);
void x2_configLearnAllApply(void);
extern int (*x2_configMainRows[])(void);
extern int (*x2_configEquipRows[])(void);
void x2_configEquipPageDraw(int x, int y);

/* Frame of the debug menu: runs the handler of the current page. Cancel on the equip page returns to the main
 * page, cancel on the main page ends the menu. When it ends, applies LEARN ALL and STOCK MUGEN, copies the three
 * party ids to the status blocks and, for param 0, loads the think script. Returns 1 when the menu is done. */
int x2_configMenuFrame(int param) {
    int menuDone;
    TgtSlot *party;

    menuDone = 0;
    switch (configPageState) {
    case CONFIG_PAGE_MAIN:
        menuDone = x2_configMenuUpdate(x2_configMainRows, CONFIG_MENU_X, CONFIG_MENU_Y, &configMainColumn, &configMainRow);
        x2_configMainPageDraw(CONFIG_MENU_X, CONFIG_MENU_Y);
        break;
    case CONFIG_PAGE_EQUIP:
        menuDone = x2_configMenuUpdate(x2_configEquipRows, CONFIG_MENU_X, CONFIG_MENU_Y, &configEquipColumn, &configEquipRow);
        x2_configEquipPageDraw(CONFIG_MENU_X, CONFIG_MENU_Y);
        break;
    }
    if (x2_configCancelPressed()) {
        switch (configPageState) {
        case CONFIG_PAGE_MAIN: menuDone = 1; break;
        case CONFIG_PAGE_EQUIP: configPageState = CONFIG_PAGE_MAIN; break;
        }
    }
    if (menuDone != 0) {
        int slot;

        if (x2_configLearnAllFlag == 1) {
            x2_configLearnAllApply();
        }
        if (x2_configStockMugenGet()) {
            x2_configStockMugenApply();
        }
        {
            party = x2_ov01PartyListGet();
            for (slot = 0; slot < CONFIG_PARTY_COUNT; slot++) {
                x2_ptGetStatusBlock()->memberIds[slot] = party[slot].charaId;
            }
        }
        if (x2_configCpUDispFlag == 0) {
            x2_xglRenderCpUDispOff();
        } else {
            x2_xglRenderCpUDispOn();
        }
        if (param == 0) {
            x2_dataThinkScriptLoad(x2_configThinkNo);
        }
        return 1;
    }
    return 0;
}

extern int x2_configUnitIndex;

/* Main page of the debug menu: the rows of the page, one every 10 lines below y. */
void x2_configMainPageDraw(int x, int y) {
    TgtSlot *partyRecords;

    partyRecords = x2_ov01PartyListGet();
    x2_xglFontDebugPrintf(x, y, "\x0b--BATTLE CONFIG MAIN--");
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0c\x80\0\0 BATTLE START");
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b THINK= %3d", x2_configThinkNo);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b MONSTER SET= %3d", x2_configMonsSetNo);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PLAYER1= %s", x2_batUnitNameGet(partyRecords[0].charaId));
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PLAYER2= %s", x2_batUnitNameGet(partyRecords[1].charaId));
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PLAYER3= %s", x2_batUnitNameGet(partyRecords[2].charaId));
    x2_xglFontDebugPrintf(x, y += CONFIG_ROW_HEIGHT, "\x0b PLAYER1 POS= %2d", partyRecords[0].position);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PLAYER2 POS= %2d", partyRecords[1].position);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PLAYER3 POS= %2d", partyRecords[2].position);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PL MUTEKI= %1d", x2_configPlMutekiGet());
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b EN MUTEKI= %1d", x2_configEnMutekiGet());
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b PL ICHIGEKI= %1d", x2_configPlIchigekiGet());
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b STOCK MUGEN= %1d", x2_configStockMugenGet());
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b LEARN ALL= %1d", x2_configLearnAllFlag);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0c\x80\0\0 TENT");
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b CF FLAG= %4x", x2_configCFFlagValue);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b CPU DISP= %1d", x2_configCpUDispFlag);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b GATTAI= %2d", x2_gattaiCodeGet() - CONFIG_GATTAI_BASE);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b MEMBER= %4x", x2_ptGetStatusBlock()->presentMask);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b EQUIP= %s", x2_batUnitNameGet(x2_configUnitIndex));
}

/* Cloth name of a unit: clothIds[unit - 1] resolved to a name, "NULL" when missing. */
void *x2_unitClothNameGet(int unit) {
    PartyStatusBlock *status;
    void *clothName;

    if (unit < 0xB) {
        status = x2_ptGetStatusBlock();
        clothName = x2_xglCdFindFileName(status->clothIds[unit - 1]);
        if (clothName != 0) {
            return clothName;
        }
    }
    return "NULL";
}

int x2_unitLearnMaskGet(int unit);

/* Equip page: one text row per field of the selected unit, ten pixels apart. */
void x2_configEquipPageDraw(int x, int y) {
    StatBlock *unit;
    unsigned int learnMask;
    int subPilotId;

    unit = x2_battleSlotGet(x2_configUnitIndex);
    subPilotId = unit->linkedSlots[1];
    learnMask = x2_unitLearnMaskGet(x2_configUnitIndex);
    x2_xglFontDebugPrintf(x, y, "\x0b--BATTLE CONFIG EQUIP--");
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b EQUIP SKILL= %2d  %2d  %2d  %2d", unit->effectCode[0], unit->effectCode[1],
                       unit->effectCode[2], unit->effectCode[3]);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b LEARN SKILL= %2x  %2x  %2x  %2x", learnMask >> 24, (learnMask >> 16) & 0xff,
                       (learnMask & 0xff00) >> 8, learnMask & 0xff);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b ACC= %2d  %2d  %2d  %2d", unit->equipId[0], unit->equipId[1], unit->equipId[2],
                       unit->equipId[3]);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b CLOTH= %s", x2_unitClothNameGet(x2_configUnitIndex));
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b SUB PILOT= %s", x2_batUnitNameGet(subPilotId));
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b LV UP = %2d", unit->expLevel);
    y += CONFIG_ROW_HEIGHT;
    x2_xglFontDebugPrintf(x, y, "\x0b EQUIP= %s", x2_batUnitNameGet(x2_configUnitIndex));
}

/* STOCK MUGEN apply: run by configMenuFrame only when the
 * STOCK MUGEN row value is nonzero. Sets the stock of boost gauge record 0 to its maximum stock count. */
void x2_configStockMugenApply(void) {
    struct BoostGauge *stockRecord;

    stockRecord = x2_boostGaugeSelect(0);
    stockRecord->stock = x2_boostGaugeSelect(0)->maxStockCount;
}

/* LEARN ALL apply (run by configMenuFrame when the LEARN ALL flag is set). */
void x2_configLearnAllApply(void) {
    int slot;
    int code;
    int repeat;

    for (slot = 1; slot < 11; slot++) {
        for (code = 1; code < 60; code++) {
            x2_dataSkillLearnSet(slot, code);
        }
    }
    for (slot = 1; slot < 17; slot++) {
        x2_slotPairSet(slot);
    }
    for (slot = 1; slot < 41; slot++) {
        for (repeat = 98; repeat >= 0; repeat--) {
            x2_dataBoxIncCategory1(slot);
        }
    }
    for (slot = 1; slot < 41; slot++) {
        for (repeat = 98; repeat >= 0; repeat--) {
            x2_dataBoxIncCategory2(slot);
        }
    }
    x2_battleSlotMarkSet(2, 4);
}

/* Bitmask of unit flags 1..32 (the LEARN SKILL row). */
int x2_unitLearnMaskGet(int unit) {
    int mask;
    int flagBit;
    int flagId;

    if (unit == 0) {
        return 0;
    }
    mask = 0;
    flagBit = 1;
    for (flagId = 1; flagId <= UNIT_LEARN_FLAG_COUNT; flagId++) {
        if (x2_dataEtherLearnGet(unit, flagId) != 0) {
            mask |= flagBit;
        }
        flagBit *= 2;
    }
    return mask;
}

/* Sets flags 1..32 of the unit for the bits of mask and clears the others (the LEARN SKILL row). */
void x2_unitLearnMaskSet(int unit, int mask) {
    int flagBit;
    int flagId;

    if (unit == 0) {
        return;
    }
    flagBit = 1;
    for (flagId = 1; flagId <= UNIT_LEARN_FLAG_COUNT; flagId++) {
        if ((mask & flagBit) != 0) {
            x2_dataEtherLearnSet(unit, flagId);
        } else {
            x2_dataEtherLearnClear(unit, flagId);
        }
        flagBit *= 2;
    }
}

extern int (*x2_configScriptRows[])(void);
extern const char x2_configScriptPrefixName[];
extern const char *x2_configScriptPrefix;
/* The script image the script page reads from the disc (an SbImageHeader followed by the code). */
static _Alignas(16) unsigned char configScriptImage[0xC000];
static char configScriptPath[256];

/* Script page: the first two rows of text, then the script file path is built, read into the script image, linked and
 * started. */
int x2_configScriptPage(void) {
    int result;

    result = x2_configMenuUpdate(x2_configScriptRows, CONFIG_MENU_X, CONFIG_MENU_Y, &configMainColumn, &configMainRow);
    x2_xglFontDebugPrintf(CONFIG_MENU_X, CONFIG_MENU_Y, "\x0b--SCRIPT CONFIG--");
    x2_xglFontDebugPrintf(CONFIG_MENU_X, CONFIG_MENU_Y + CONFIG_ROW_HEIGHT, "\x0b SCRIPT= %4d", configScriptNumber);
    if (x2_configCancelPressed() == 0 && result == 0) {
        return 0;
    }
    sprintf(configScriptPath, "%s%04d", x2_configScriptPrefix, configScriptNumber);
    strcat(configScriptPath, ".sb");
    x2_xglCdReadFile(configScriptPath, configScriptImage, 0, CD_NOTIFY_CURRENT);
    /* sbLinkImage does not read its library argument; the original call left it unset. */
    if (x2_sbLinkImage((struct SbImageHeader *)configScriptImage, 0) == 0) {
        while (1) {
        }
    }
    x2_sbStartImage((struct SbImageHeader *)configScriptImage);
    return 1;
}

/* Nonzero while the PAD_CIRCLE bit of PadData[0].pressed is set. */
int x2_configStart(void) {
    int selectBit;

    selectBit = x2_PadData[0].pressed & PAD_CIRCLE;
    return selectBit != 0;
}

/* THINK row: edits the AI script number (0..999) and passes it on. */
int x2_configThink(void) {
    x2_valLR(&x2_configThinkNo, 0, CONFIG_NO_MAX, 1);
    x2_thinkNoSet(x2_configThinkNo);
    return 0;
}

/* MONSTER SET row: edits the enemy group number (0..999) and passes it on. */
int x2_configMonsSet(void) {
    x2_valLR(&x2_configMonsSetNo, 0, CONFIG_NO_MAX, 1);
    x2_cfMonsSetNoSet(x2_configMonsSetNo);
    return 0;
}

/* The PLAYERn rows: each one returns configPlayer's result (the original tail-calls it). */
int x2_configPlayer1(void) {
    return x2_configPlayer(0);
}

int x2_configPlayer2(void) {
    return x2_configPlayer(1);
}

int x2_configPlayer3(void) {
    return x2_configPlayer(2);
}

/* PLAYERn row: cycles the character of party slot `slot` (0..0xF). */
int x2_configPlayer(int slot) {
    TgtSlot *records;
    int charaId;

    records = x2_ov01PartyListGet();
    charaId = records[slot].charaId;
    x2_valLR(&charaId, 0, CONFIG_PARTY_CHARA_MAX, 1);
    records[slot].charaId = charaId;
    return 0;
}

/* The PLAYERn POS rows: each one returns configPlPos's result (the original tail-calls it). */
int x2_configPlPos1(void) {
    return x2_configPlPos(0);
}

int x2_configPlPos2(void) {
    return x2_configPlPos(1);
}

int x2_configPlPos3(void) {
    return x2_configPlPos(2);
}

/* PLAYERn POS row: cycles the position of party slot `slot` (0..0x1F). */
int x2_configPlPos(int slot) {
    TgtSlot *records;
    int position;

    records = x2_ov01PartyListGet();
    position = records[slot].position;
    x2_valLR(&position, 0, CONFIG_PARTY_POS_MAX, 1);
    records[slot].position = position;
    return 0;
}

/* Handler of the PL MUTEKI row: slot 10 of the main-page table configMainRows.
 * The flag it edits is never read in ov01; the row prints the constant from configPlMutekiGet. */
int x2_configPlMuteki(void) {
    x2_valLR(&x2_configPlMutekiFlag, 0, 1, 1);
    return 0;
}

int x2_configEnMuteki(void) {
    x2_valLR(&x2_configEnMutekiFlag, 0, 1, 1);
    return 0;
}

int x2_configPlIchigeki(void) {
    x2_valLR(&x2_configPlIchigekiFlag, 0, 1, 1);
    return 0;
}

int x2_configStockMugen(void) {
    x2_valLR(&x2_configStockMugenFlag, 0, 1, 1);
    return 0;
}

/* LEARN ALL row: a 0..1 flag; when it is 1 the page runs configLearnAllApply. */
int x2_configLearnAll(void) {
    x2_valLR(&x2_configLearnAllFlag, 0, 1, 1);
    return 0;
}

/* Row 14 of the main page: when the select flag is set, refreshes the battle slots. Returns 0. */
int x2_configBattleSlotsRefresh(void) {
    if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
        x2_battleSlotsRestoreAll();
    }
    return 0;
}

/* CF FLAG row: a 16-bit value written through cfEventSet. */
int x2_configCFEvent(void) {
    x2_valLR(&x2_configCFFlagValue, 0, CONFIG_CF_FLAG_MAX, 1);
    x2_cfEventSet(x2_configCFFlagValue);
    return 0;
}

/* CP U DISP row: a 0..1 flag that picks the display routine on the main page. */
int x2_configCpUDisp(void) {
    x2_valLR(&x2_configCpUDispFlag, 0, 1, 1);
    return 0;
}

/* GATTAI row: an id offset by CONFIG_GATTAI_BASE in 1..CONFIG_GATTAI_MAX. */
int x2_configGattai(void) {
    int gattaiId;

    gattaiId = x2_gattaiCodeGet() - CONFIG_GATTAI_BASE;
    x2_valLR(&gattaiId, 1, CONFIG_GATTAI_MAX, 1);
    x2_gattaiCodeSet(gattaiId + CONFIG_GATTAI_BASE);
    return 0;
}

int x2_configMember(void) {
    int member;

    member = x2_ptGetStatusBlock()->presentMask;
    x2_valLR(&member, 0, CONFIG_MEMBER_MAX, 1);
    x2_ptGetStatusBlock()->presentMask = member;
    return 0;
}

/* UNIT row of the config page: edits the selected unit index (1..CONFIG_UNIT_INDEX_MAX). While the select flag is
 * set and a unit is selected, switches the page state to the equip page and clears configEquipColumn. Returns 0. */
int x2_configUnitSelect(void) {
    x2_valLR(&x2_configUnitIndex, 1, CONFIG_UNIT_INDEX_MAX, 1);
    if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0 && x2_configUnitIndex != 0) {
        configPageState = CONFIG_PAGE_EQUIP;
        configEquipColumn = 0;
    }
    return 0;
}

extern int x2_configLearnSkillColumns[SKILL_CYCLE_LEN];
extern int x2_configEquipSkillColumns[SKILL_CYCLE_LEN];

/* EQUIP SKILL row: the skill table entry (configEquipSkillColumns) selects one byte of the unit's StatBlock, edited
 * through the debug value page. */
int x2_equipSkill(void) {
    int skillIndex;
    StatBlock *unit;
    int byteValue;

    unit = x2_battleSlotGet(x2_configUnitIndex);
    skillIndex = 0;
    while (skillIndex < SKILL_CYCLE_LEN && configEquipColumn != x2_configEquipSkillColumns[skillIndex]) {
        skillIndex++;
    }
    if (x2_PadData[0].pressed & PAD_CIRCLE) {
        if (skillIndex < SKILL_CYCLE_LEN - 1) {
            skillIndex = skillIndex + 1;
        } else {
            skillIndex = 1;
        }
        configEquipColumn = x2_configEquipSkillColumns[skillIndex];
    }
    if (skillIndex) {
        byteValue = unit->effectCode[skillIndex - 1];
        x2_valLR(&byteValue, 0, CONFIG_SKILL_BYTE_MAX, 1);
        unit->effectCode[skillIndex - 1] = byteValue;
    }
    return 0;
}

/* LEARN SKILL row: edits one byte of the unit's learn mask, the byte chosen by the skill table entry. */
int x2_configLearnSkill(void) {
    int skillIndex;

    x2_battleSlotGet(x2_configUnitIndex);
    skillIndex = 0;
    while (skillIndex < SKILL_CYCLE_LEN && configEquipColumn != x2_configLearnSkillColumns[skillIndex]) {
        skillIndex++;
    }
    if (x2_PadData[0].pressed & PAD_CIRCLE) {
        int nextEntry;

        if (skillIndex < SKILL_CYCLE_LEN - 1) {
            skillIndex = skillIndex + 1;
        } else {
            skillIndex = 1;
        }
        nextEntry = x2_configLearnSkillColumns[skillIndex];
        configEquipColumn = nextEntry;
    }
    if (skillIndex) {
        unsigned int learnMask;
        int byteValue;

        learnMask = x2_unitLearnMaskGet(x2_configUnitIndex);
        byteValue = (learnMask >> ((4 - skillIndex) << 3)) & 0xff;
        x2_valLR(&byteValue, 0, CONFIG_LEARN_BYTE_MAX, 1);
        learnMask = (learnMask & ~(0xffu << ((4 - skillIndex) << 3))) | (byteValue << ((4 - skillIndex) << 3));
        x2_unitLearnMaskSet(x2_configUnitIndex, learnMask);
    }
    return 0;
}

extern int x2_configAccColumns[SKILL_CYCLE_LEN];

/* ACC row: the skill table entry (configAccColumns) selects one halfword of the unit's StatBlock, edited through the
 * debug value page. */
int x2_configAcc(void) {
    int skillIndex;
    StatBlock *unit;
    int accValue;

    unit = x2_battleSlotGet(x2_configUnitIndex);
    skillIndex = 0;
    while (skillIndex < SKILL_CYCLE_LEN && configEquipColumn != x2_configAccColumns[skillIndex]) {
        skillIndex++;
    }
    if (x2_PadData[0].pressed & PAD_CIRCLE) {
        if (skillIndex < SKILL_CYCLE_LEN - 1) {
            skillIndex = skillIndex + 1;
        } else {
            skillIndex = 1;
        }
        configEquipColumn = x2_configAccColumns[skillIndex];
    }
    if (skillIndex) {
        accValue = unit->equipId[skillIndex - 1];
        x2_valLR(&accValue, 0, CONFIG_ACC_MAX, 1);
        unit->equipId[skillIndex - 1] = accValue;
    }
    return 0;
}

/* CLOTH row: edits the cloth id in the unit table entry unit + 1,
 * the entry unitClothNameGet resolves to the name printed on the equip page. */
int x2_configCloth(void) {
    int clothId;

    clothId = x2_ptGetStatusBlock()->clothIds[x2_configUnitIndex - 1];
    x2_valLR(&clothId, CONFIG_CLOTH_MIN, CONFIG_CLOTH_MAX, 1);
    x2_ptGetStatusBlock()->clothIds[x2_configUnitIndex - 1] = clothId;
    return 0;
}

/* The base unit of a slot: batUnitRecordGet returns its StatBlock (the LV UP row reads its expLevel). */

/* SUB PILOT row: edits the sub-pilot id (0..0xA) of the selected unit. */
int x2_configSubPilot(void) {
    StatBlock *unit;
    int subPilotId;

    unit = x2_battleSlotGet(x2_configUnitIndex);
    subPilotId = unit->linkedSlots[1];
    x2_valLR(&subPilotId, 0, CONFIG_SUBPILOT_MAX, 1);
    unit->linkedSlots[1] = subPilotId;
    return 0;
}

void x2_unitSetLevel(int slotIndex, int level);

/* LV UP row: the minimum comes from the base unit; a change goes through unitSetLevel. */
int x2_configLvUp(void) {
    StatBlock *unit;
    StatBlock *baseUnit;
    int level;

    unit = x2_battleSlotGet(x2_configUnitIndex);
    baseUnit = x2_batUnitRecordGet(x2_configUnitIndex);
    level = unit->expLevel;
    x2_valLR(&level, baseUnit->expLevel, CONFIG_LEVEL_MAX, 1);
    if (level != unit->expLevel) {
        x2_unitSetLevel(x2_configUnitIndex, level);
    }
    return 0;
}

void x2_unitSetLevel(int slotIndex, int level) {
    StatBlock *unit;
    StatBlock *baseUnit;
    GrowthRecord *growthRecord;
    SlotRecord *slotRecord;
    UnitExpEntry *expTable;
    int counter;

    unit = x2_battleSlotGet(slotIndex);
    baseUnit = x2_batUnitRecordGet(slotIndex);
    growthRecord = x2_growthRecordGet(slotIndex);
    slotRecord = x2_slotRecordByIndex(slotIndex);
    for (counter = 0; counter < 8; counter++) {
        slotRecord->growth[counter] = growthRecord->start[counter];
    }
    unit->expLevel = baseUnit->expLevel;
    unit->physAttack = baseUnit->physAttack;
    unit->physDefence = baseUnit->physDefence;
    unit->magAttack = baseUnit->magAttack;
    unit->magDefence = baseUnit->magDefence;
    unit->hitRate = baseUnit->hitRate;
    unit->evadeRate = baseUnit->evadeRate;
    unit->maxHp = baseUnit->maxHp;
    unit->maxEp = baseUnit->maxEp;
    counter = baseUnit->expLevel;
    if (counter < level) {
        counter = level - counter;
        do {
            counter--;
            unit->expLevel++;
            x2_unitGrowthStep(slotIndex);
        } while (counter != 0);
    }
    unit->expLevel = level;
    unit->hp = unit->maxHp;
    unit->ep = unit->maxEp;
    expTable = x2_dataExpTblGet();
    slotRecord->expCounter = expTable[unit->expLevel].exp;
}

/* SCRIPT NO row: edits the script number (0..9999) and reports bit 0x20 of the option flags. */
int x2_configScriptNo(void) {
    int flags;

    x2_valLR(&configScriptNumber, 0, CONFIG_SCRIPT_NO_MAX, 1);
    flags = x2_PadData[0].pressed & PAD_CIRCLE;
    return flags != 0;
}

/* Handlers of the row tables return nothing or a "leave the row" flag. */
typedef int (*ConfigRowHandler)(void);

int x2_configThinkNo = 0;
int x2_configMonsSetNo = 0;
int x2_configCFFlagValue = 0;
int x2_configCpUDispFlag = 0;
int x2_configUnitIndex = 1;
int x2_configPlMutekiFlag = 0;
int x2_configEnMutekiFlag = 0;
int x2_configPlIchigekiFlag = 0;
int x2_configStockMugenFlag = 0;
int x2_configLearnAllFlag = 0;
const char *x2_configScriptPrefix = x2_configScriptPrefixName;

/* Main page rows, in screen order; the list ends with a null entry. */
ConfigRowHandler x2_configMainRows[21] = {x2_configStart,
                                       x2_configThink,
                                       x2_configMonsSet,
                                       x2_configPlayer1,
                                       x2_configPlayer2,
                                       x2_configPlayer3,
                                       x2_configPlPos1,
                                       x2_configPlPos2,
                                       x2_configPlPos3,
                                       x2_configPlMuteki,
                                       x2_configEnMuteki,
                                       x2_configPlIchigeki,
                                       x2_configStockMugen,
                                       x2_configLearnAll,
                                       x2_configBattleSlotsRefresh,
                                       x2_configCFEvent,
                                       x2_configCpUDisp,
                                       x2_configGattai,
                                       x2_configMember,
                                       x2_configUnitSelect,
                                       0};

ConfigRowHandler x2_configEquipRows[8] = {x2_equipSkill,     x2_configLearnSkill, x2_configAcc,        x2_configCloth,
                                       x2_configSubPilot, x2_configLvUp,       x2_configUnitSelect, 0};

ConfigRowHandler x2_configScriptRows[2] = {x2_configScriptNo, 0};

int x2_configEquipSkillColumns[SKILL_CYCLE_LEN] = {0, 13, 16, 20, 23};
int x2_configLearnSkillColumns[SKILL_CYCLE_LEN] = {0, 13, 16, 20, 23};
int x2_configAccColumns[SKILL_CYCLE_LEN] = {0, 5, 8, 11, 14};

/* Nonzero while bit 0x40 (PAD_CROSS) of PadData[0].pressed is set: the back button of the debug menus. */
int x2_configCancelPressed(void) {
    return x2_PadData[0].pressed & PAD_CROSS;
}

/* Up/down step of a debug menu value held with D-pad up or down; wraps at min and max. Returns nonzero when it changed.
 */
int x2_valUD(int *value, int min, int max, int step) {
    int original = *value;
    int current = original;
    int increased = original + step;
    u16 heldButtons = x2_PadData[0].repeated;

    if (heldButtons & PAD_DOWN) {
        *value = increased;
        current = increased;
    } else if (heldButtons & PAD_UP) {
        int decreased = original - step;

        *value = decreased;
        current = decreased;
    }
    if (max < current) {
        *value = min;
        current = min;
    }
    if (current < min) {
        *value = max;
        current = max;
    }
    return current != original;
}

/* Left/right step of a debug menu value (R1/L1 move by ten steps); wraps at min and max. Returns nonzero when it
 * changed. */
int x2_valLR(int *value, int min, int max, int step) {
    int original = *value;
    int current = original;
    u16 heldButtons = x2_PadData[0].repeated;

    if (heldButtons & PAD_R1) {
        int raised = original + 10 * step;

        *value = raised;
        current = raised;
    }
    if (heldButtons & PAD_L1) {
        int lowered = current - 10 * step;

        *value = lowered;
        current = lowered;
    }
    if (heldButtons & PAD_RIGHT) {
        int shifted = current + step;

        *value = shifted;
        current = shifted;
    } else if (heldButtons & PAD_LEFT) {
        int shifted = current - step;

        *value = shifted;
        current = shifted;
    }
    if (max < current) {
        *value = min;
        current = min;
    }
    if (current < min) {
        *value = max;
        current = max;
    }
    return current != original;
}
