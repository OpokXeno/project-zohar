/*
 * OV12 original TU 95: 0x00a4f280..0x00a4f4c4 (5 functions)
 */
#include "common.h"
#include "xrg_event.h"
#include "x1_text.h"

struct XrgEventWeaponEntry {
    const char *weapon_name;
    int weapon_id;
};

#define XRG_EVENT_WEAPON_COUNT 41
#define XRG_EVENT_PARTY_MAX 16

static int s_bSetEventLevel = 0;

static int s_eEventLevel = 0;

static struct XrgEventWeaponEntry s_aWepTbl_0[XRG_EVENT_WEAPON_COUNT] = {
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SWD21AG_NAME), 72},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LG24VX_NAME), 83},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HG45VX_NAME), 75},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LG10AG_NAME), 82},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SMG99AG_NAME), 80},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_GRD20AG_NAME), 90},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HMP33AG_NAME), 93},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_PB55AG_NAME), 88},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SHD02AG_NAME), 102},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SHD12VX_NAME), 103},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LG100VX_NAME), 84},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SWD34VX_NAME), 73},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HMR55AG_NAME), 77},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_CB85VX_NAME), 96},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_ECM1_VX_NAME), 106},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_ER_VX_NAME), 109},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BMP45VX_NAME), 98},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HG75VX_NAME), 76},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_GLG76AG_NAME), 91},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_FLM64AG_NAME), 89},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_DLC02AG4_NAME), 74},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_WCT02AG4_NAME), 78},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SHB67AG_NAME), 101},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BSW13AG_NAME), 86},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BL24AG_NAME), 95},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_AXE11AG_NAME), 71},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SMP53AG_NAME), 108},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_SMG32VX_NAME), 81},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_ECM2_VX_NAME), 107},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LM11VX_NAME), 87},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BA15VX_NAME), 85},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_AIRD_AG2_NAME), 105},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HMR_AG5_NAME), 79},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_AIRC_AG2_NAME), 0},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BMP_AG5_NAME), 100},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HMP_AG5_NAME), 94},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_HGG_AG5_NAME), 92},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_BBC_AG5_NAME), 104},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LC_AG5_NAME), 99},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_LW_VX4_NAME), 110},
    {X1_TEXT_CELL(X1_TEXT_OV12_EVENT_WEAPON_DEF_VX_NAME), 111},
};

/* Sets the event level that XrgEventGetLevel returns. XRG_EVENT_LEVEL_NONE clears it. */
void x1_XrgSetEventLevel(int level) {
    if (level == XRG_EVENT_LEVEL_NONE) {
        s_bSetEventLevel = 0;
        return;
    }
    s_bSetEventLevel = 1;
    s_eEventLevel = level;
}

/* Returns the level set by XrgSetEventLevel, or else a level derived from two event flags. */
int x1_XrgEventGetLevel(void) {
    int usable;

    if (s_bSetEventLevel != 0) {
        return s_eEventLevel;
    }
    usable = x1_xglFlagsGet1(0x65);
    return (x1_xglFlagsGet1(0x12D) == 0) ? (usable != 0) : 2;
}

/* Returns whether enemy index may appear at the current event level. */
int x1_XrgEventIsUsableEnemy(unsigned int index) {
    int level;

    level = x1_XrgEventGetLevel();
    switch (index) {
    case 2: return level > 0;
    case 0: return level >= 0;
    case 5: return level >= 0;
    case 1: return level >= 2;
    case 3: return level >= 2;
    case 4: return level >= 2;
    default: return 0;
    }
}

/* Returns whether the character at character_index is in the current party. */
int x1_XrgEventIsUsablePlayer(unsigned int character_index) {
    int party_ids[XRG_EVENT_PARTY_MAX];
    int character_id;
    int party_count;
    int i;

    switch (character_index) {
    case 0: character_id = MENU_CHAR_VX_10000; break;
    case 4: character_id = MENU_CHAR_VX_4000; break;
    case 2: character_id = MENU_CHAR_VX_7000; break;
    case 5: character_id = MENU_CHAR_AG_02; break;
    case 3: character_id = MENU_CHAR_AG_04; break;
    case 1: character_id = MENU_CHAR_AG_05; break;
    default: return 0;
    }

    party_count = x1_PartyAgwsGet(party_ids);
    for (i = 0; i < party_count; i++) {
        if (party_ids[i] == character_id) {
            return 1;
        }
    }
    return 0;
}

/*
 * Returns 1 when weapon may be used. A null weapon is usable; otherwise its name
 * must match a table entry whose weapon box check passes.
 */
int x1_XrgEventIsUsableWeapon(RgWeaponEssence *weapon) {
    const struct XrgEventWeaponEntry *entry;
    const char *weapon_name;
    int weapon_id;
    unsigned int i;

    if (weapon == 0) {
        return 1;
    }

    weapon_name = weapon->databaseName;
    entry = s_aWepTbl_0;
    for (i = 0; i < XRG_EVENT_WEAPON_COUNT; i++, entry++) {
        weapon_id = entry->weapon_id;
        if (strcasecmp(entry->weapon_name, weapon_name) == 0) {
            if (x1_dataWpnBoxChk(weapon_id) > 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[0].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SWD21AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[1].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LG24VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[2].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HG45VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[3].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LG10AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[4].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SMG99AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[5].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_GRD20AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[6].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HMP33AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[7].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_PB55AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[8].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SHD02AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[9].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SHD12VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[10].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LG100VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[11].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SWD34VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[12].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HMR55AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[13].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_CB85VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[14].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_ECM1_VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[15].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_ER_VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[16].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BMP45VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[17].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HG75VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[18].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_GLG76AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[19].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_FLM64AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[20].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_DLC02AG4_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[21].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_WCT02AG4_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[22].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SHB67AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[23].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BSW13AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[24].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BL24AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[25].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_AXE11AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[26].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SMP53AG_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[27].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_SMG32VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[28].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_ECM2_VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[29].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LM11VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[30].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BA15VX_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[31].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_AIRD_AG2_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[32].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HMR_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[33].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_AIRC_AG2_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[34].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BMP_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[35].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HMP_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[36].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_HGG_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[37].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_BBC_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[38].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LC_AG5_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[39].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_LW_VX4_NAME),
    X1_TEXT_POINTER_CELL(s_aWepTbl_0[40].weapon_name, X1_TEXT_OV12_EVENT_WEAPON_DEF_VX_NAME),
};
X1_TEXT_CELLS(x1_text_cells)
