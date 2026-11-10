/*
 * OV12 original TU 95: 0x00a4f280..0x00a4f4c4 (5 functions)
 */
#include "common.h"
#include "xrg_event.h"

struct XrgEventWeaponEntry {
    const char *weapon_name;
    int weapon_id;
};

/* Defined here: the weapon names below the functions. */
extern const char x1_eventWeaponSwd21agName[];
extern const char x1_eventWeaponLg24vxName[];
extern const char x1_eventWeaponHg45vxName[];
extern const char x1_eventWeaponLg10agName[];
extern const char x1_eventWeaponSmg99agName[];
extern const char x1_eventWeaponGrd20agName[];
extern const char x1_eventWeaponHmp33agName[];
extern const char x1_eventWeaponPb55agName[];
extern const char x1_eventWeaponShd02agName[];
extern const char x1_eventWeaponShd12vxName[];
extern const char x1_eventWeaponLg100vxName[];
extern const char x1_eventWeaponSwd34vxName[];
extern const char x1_eventWeaponHmr55agName[];
extern const char x1_eventWeaponCb85vxName[];
extern const char x1_eventWeaponEcm1VxName[];
extern const char x1_eventWeaponErVxName[];
extern const char x1_eventWeaponBmp45vxName[];
extern const char x1_eventWeaponHg75vxName[];
extern const char x1_eventWeaponGlg76agName[];
extern const char x1_eventWeaponFlm64agName[];
extern const char x1_eventWeaponDlc02ag4Name[];
extern const char x1_eventWeaponWct02ag4Name[];
extern const char x1_eventWeaponShb67agName[];
extern const char x1_eventWeaponBsw13agName[];
extern const char x1_eventWeaponBl24agName[];
extern const char x1_eventWeaponAxe11agName[];
extern const char x1_eventWeaponSmp53agName[];
extern const char x1_eventWeaponSmg32vxName[];
extern const char x1_eventWeaponEcm2VxName[];
extern const char x1_eventWeaponLm11vxName[];
extern const char x1_eventWeaponBa15vxName[];
extern const char x1_eventWeaponAirdAg2Name[];
extern const char x1_eventWeaponHmrAg5Name[];
extern const char x1_eventWeaponAircAg2Name[];
extern const char x1_eventWeaponBmpAg5Name[];
extern const char x1_eventWeaponHmpAg5Name[];
extern const char x1_eventWeaponHggAg5Name[];
extern const char x1_eventWeaponBbcAg5Name[];
extern const char x1_eventWeaponLcAg5Name[];
extern const char x1_eventWeaponLwVx4Name[];
extern const char x1_eventWeaponDefVxName[];

#define XRG_EVENT_WEAPON_COUNT 41
#define XRG_EVENT_PARTY_MAX 16

static int s_bSetEventLevel = 0;

static int s_eEventLevel = 0;

static struct XrgEventWeaponEntry s_aWepTbl_0[XRG_EVENT_WEAPON_COUNT] = {
    {x1_eventWeaponSwd21agName, 72},  {x1_eventWeaponLg24vxName, 83},   {x1_eventWeaponHg45vxName, 75},
    {x1_eventWeaponLg10agName, 82},   {x1_eventWeaponSmg99agName, 80},  {x1_eventWeaponGrd20agName, 90},
    {x1_eventWeaponHmp33agName, 93},  {x1_eventWeaponPb55agName, 88},   {x1_eventWeaponShd02agName, 102},
    {x1_eventWeaponShd12vxName, 103}, {x1_eventWeaponLg100vxName, 84},  {x1_eventWeaponSwd34vxName, 73},
    {x1_eventWeaponHmr55agName, 77},  {x1_eventWeaponCb85vxName, 96},   {x1_eventWeaponEcm1VxName, 106},
    {x1_eventWeaponErVxName, 109},    {x1_eventWeaponBmp45vxName, 98},  {x1_eventWeaponHg75vxName, 76},
    {x1_eventWeaponGlg76agName, 91},  {x1_eventWeaponFlm64agName, 89},  {x1_eventWeaponDlc02ag4Name, 74},
    {x1_eventWeaponWct02ag4Name, 78}, {x1_eventWeaponShb67agName, 101}, {x1_eventWeaponBsw13agName, 86},
    {x1_eventWeaponBl24agName, 95},   {x1_eventWeaponAxe11agName, 71},  {x1_eventWeaponSmp53agName, 108},
    {x1_eventWeaponSmg32vxName, 81},  {x1_eventWeaponEcm2VxName, 107},  {x1_eventWeaponLm11vxName, 87},
    {x1_eventWeaponBa15vxName, 85},   {x1_eventWeaponAirdAg2Name, 105}, {x1_eventWeaponHmrAg5Name, 79},
    {x1_eventWeaponAircAg2Name, 0},   {x1_eventWeaponBmpAg5Name, 100},  {x1_eventWeaponHmpAg5Name, 94},
    {x1_eventWeaponHggAg5Name, 92},   {x1_eventWeaponBbcAg5Name, 104},  {x1_eventWeaponLcAg5Name, 99},
    {x1_eventWeaponLwVx4Name, 110},   {x1_eventWeaponDefVxName, 111},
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

const char x1_eventWeaponDefVxName[8] = "DEF-VX";

const char x1_eventWeaponLwVx4Name[8] = "LW-VX4";

const char x1_eventWeaponLcAg5Name[8] = "LC-AG5";

const char x1_eventWeaponBbcAg5Name[8] = "BBC-AG5";

const char x1_eventWeaponHggAg5Name[8] = "HGG-AG5";

const char x1_eventWeaponHmpAg5Name[8] = "HMP-AG5";

const char x1_eventWeaponBmpAg5Name[8] = "BMP-AG5";

const char x1_eventWeaponAircAg2Name[16] = "AIRC-AG2";

const char x1_eventWeaponHmrAg5Name[8] = "HMR-AG5";

const char x1_eventWeaponAirdAg2Name[16] = "AIRD-AG2";

const char x1_eventWeaponBa15vxName[8] = "BA15VX";

const char x1_eventWeaponLm11vxName[8] = "LM11VX";

const char x1_eventWeaponEcm2VxName[8] = "ECM2-VX";

const char x1_eventWeaponSmg32vxName[8] = "SMG32VX";

const char x1_eventWeaponSmp53agName[8] = "SMP53AG";

const char x1_eventWeaponAxe11agName[8] = "AXE11AG";

const char x1_eventWeaponBl24agName[8] = "BL24AG";

const char x1_eventWeaponBsw13agName[8] = "BSW13AG";

const char x1_eventWeaponShb67agName[8] = "SHB67AG";

const char x1_eventWeaponWct02ag4Name[16] = "WCT02AG4";

const char x1_eventWeaponDlc02ag4Name[16] = "DLC02AG4";

const char x1_eventWeaponFlm64agName[8] = "FLM64AG";

const char x1_eventWeaponGlg76agName[8] = "GLG76AG";

const char x1_eventWeaponHg75vxName[8] = "HG75VX";

const char x1_eventWeaponBmp45vxName[8] = "BMP45VX";

const char x1_eventWeaponErVxName[8] = "ER-VX";

const char x1_eventWeaponEcm1VxName[8] = "ECM1-VX";

const char x1_eventWeaponCb85vxName[8] = "CB85VX";

const char x1_eventWeaponHmr55agName[8] = "HMR55AG";

const char x1_eventWeaponSwd34vxName[8] = "SWD34VX";

const char x1_eventWeaponLg100vxName[8] = "LG100VX";

const char x1_eventWeaponShd12vxName[8] = "SHD12VX";

const char x1_eventWeaponShd02agName[8] = "SHD02AG";

const char x1_eventWeaponPb55agName[8] = "PB55AG";

const char x1_eventWeaponHmp33agName[8] = "HMP33AG";

const char x1_eventWeaponGrd20agName[8] = "GRD20AG";

const char x1_eventWeaponSmg99agName[8] = "SMG99AG";

const char x1_eventWeaponLg10agName[8] = "LG10AG";

const char x1_eventWeaponHg45vxName[8] = "HG45VX";

const char x1_eventWeaponLg24vxName[8] = "LG24VX";

const char x1_eventWeaponSwd21agName[8] = "SWD21AG";
