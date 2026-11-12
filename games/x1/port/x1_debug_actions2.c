/* The game's tester actions of the debug overlay, part 2 (x1_debug_actions.h).
 *
 * Every action calls the functions that the game's own menus, scripts or debug pages call for
 * the same change, and checks the rules those menus check where the game keeps them in plain
 * functions:
 *   weapon        the character menu's equip step: MenuWeaponEquipCheck (who may hold it),
 *                 the weapon and its loaded ammunition into the record, MenuCharParaSet,
 *                 dataWpnBoxDec and dataWpnBoxInc as the menu moves them to and from the box
 *   accessory     the character menu's equip step: MenuAccessoryEquipCheck, MenuCharParaSet,
 *                 dataAccBoxDec and dataAccBoxInc
 *   learn         dataEtherLearnSet, dataSkillLearnSet, dataSpecLearnSet (the ether menu, the
 *                 settlement screen and the scripts' etherTecSet teach with them)
 *   skill slots   MenuSkillEquipCheck and MenuSkillEquip (the skill menu)
 *   tech slots    MenuTecEquipCheck and calcSpecEquipOrg (the tech menu)
 *   ether slots   calcEtherEquipOrg (the ether menu's record of what is set)
 *   A.G.W.S.      PartyTakeAgwsOn and Off (the scripts and the shop), MenuFrameEquipCheck and
 *                 MenuEngineEquipCheck (the shop's rule) with calcFrameEquipOrg and
 *                 calcEngineEquipOrg, and the frame's hit points capped at the menu's maximum
 *   story flags   xglFlagsSet, as Runtime.setFlags; a copy of the flag area kept and put back
 *   movies        GameMpeg2Play, as Runtime.mpeg2 plays a movie of the scripts
 *   display       the original's debug switches of the field objects page (collision boxes,
 *                 object information, shot lines) and the model number tags (GameDispTag)
 *   sound test    Sound.effectPlay, Sound.streamPlay, Sound.sequencePlay and their stops, as
 *                 the scripts call them
 * The rules that the menus keep inside their screens (the tech menu's target and speed checks,
 * the ether menu's weight) are not applied: the help of those actions says so. */
#include "x1_debug_actions.h"

#include "x1_files.h"
#include "x1_overlay.h"
#include "main/data.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/jni.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "main/runtime.h"
#include "main/save_block.h"
#include "main/xgl_flags.h"
#include "main/xgl_sound.h"
#include "ov01/data_unit_org_get.h"

#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <string.h>

#undef printf

/* main/xgl_mc.c, main/menu_1.c, main/menu_para_pt_rate_get.c, main/menu_tec.c, main/game_movie.c */
extern unsigned char x1_SaveData[];
int x1_xglFlagsGet(int bit_offset, int bit_count);
int x1_MenuWeaponEquipCheck(int charId, int weaponId);
int x1_MenuAccessoryEquipCheck(int charId, int accessoryId, int slotIndex);
int x1_MenuSkillEquipCheck(short charId, short skillId);
void x1_MenuSkillEquip(short charId, short skillId, int slot);
int x1_MenuTecEquipCheck(int chrNo, int tecNo);
int x1_MenuFrameEquipCheck(int charId, int frameId);
int x1_MenuEngineEquipCheck(int charId, int engineId);
int x1_MenuBulletCheck(int weaponId, int ammoId);
void x1_MenuCharParaSet(int chrNo, int previewOnly);
void x1_GameMpeg2Play(char *name, int mode);
void x1_AgwsAllRecovery(void);

/* main/sound.c: the script natives of the Sound class. */
void x1_Java_xeno_Sound_streamPlay__IIII(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_xglSoundSequenceFadeOut2(int channel, int time);

/* main/karakama_test.c: the switches of the field objects debug page. */
extern signed char x1_collflg;
extern signed char x1_dispflg;
extern signed char x1_lineflg;

/* ov01 */
void *x1_dataUnitOrgGet(int unitOrgId);
struct CalcCharParaData *x1_calcTotalParaMenu(int charaId, int *attack, int *defense);
WpnRecord *x1_dataWpnGet(int weaponId);
void x1_dataEtherLearnSet(int cid, int techniqueId, int selector);
void x1_dataSkillLearnSet(int cid, int skillId);
void x1_dataSpecLearnSet(int cid, int specialId);
int x1_dataEtherLearnGet(int cid, int techniqueId);
int x1_dataSkillLearnGet(int cid, int skillId);
short x1_dataSpecLearnGet(int cid, int specialId);
int x1_calcSpecEquipOrg(int charaId, int slot, int specialId);
int x1_calcEtherEquipOrg(int charaId, int slot, int etherId);
int x1_calcFrameEquipOrg(int charaId, int frameId);
int x1_calcEngineEquipOrg(int charaId, int engineId);
const char **x1_dataEthNameGet(int ethId);
const char **x1_dataSklNameGet(int index);
const char **x1_dataSpcNameGet(int index);
const char **x1_dataFrmNameGet(int index);
const char **x1_dataEngNameGet(int index);

/* The movie names of the original's movie player (main/yajima_test.c), in its order. */
#define MOVIE_NAMES(X)                                                                                                 \
    X(prologueMovieName) X(resource10OpName) X(resource1001AltName) X(resource10B01AltName) X(resource1003B2Name)      \
    X(resource1004AltName) X(resource1005Name) X(resource1006Name) X(resource1008AltName) X(resource1010AltName)       \
    X(resource1011AltName) X(resource1017Name) X(resource1019AltName) X(resource1020AltName) X(resource1022Name)       \
    X(resource1028Name) X(resource1032Name) X(resource1033Name) X(resource1035Name) X(resource1038BName)               \
    X(movie1039Name) X(movie1039BName) X(movie1040Name) X(movie1041_1Name) X(movie1043_1Name) X(movie1044BName)        \
    X(movie2000_1Name) X(movie2001A_1Name) X(movie2002B_1Name) X(movie2004C_1Name) X(movie2004D_2Name)                 \
    X(movie2006_1Name) X(movie2007Name) X(movie2007BName) X(movie2007C_1Name) X(movie2007C_2Name) X(movie2010Name)     \
    X(movie2012BName) X(movie2015Name) X(movie2017Name) X(movie2018Name) X(movie2031_1Name) X(movie2031_2Name)         \
    X(movie2032Name) X(movie2033AName) X(movie2033BName) X(movie2034Name) X(movie2044AName) X(movie2046Name)           \
    X(movie2048Name) X(movie2051Name) X(movie2053Name) X(movie2055Name) X(movie2056AName) X(movie2057Name)             \
    X(movie2058AName) X(movie2064_1Name) X(movie2064_2Name) X(movie3000Name) X(movie3003AName) X(movie3003EName)       \
    X(movie3007Name) X(movie3008AName) X(movie3008BName) X(movie3009DName) X(movie3010Name) X(movie3011Name)           \
    X(movie3014_1Name) X(movie3015Name) X(movie3016_1Name) X(movie3017_1Name) X(movie3020Name) X(movie3021_1Name)      \
    X(movie3022Name) X(movie3026AName) X(movie3027_1Name) X(movie3028BName) X(movie3035Name) X(movie3036IName)         \
    X(movie3037Name) X(movie3039AName) X(movie3039B_1Name) X(movie3039CName) X(movie3040Name) X(movie3042Name)         \
    X(movie3045Name) X(movie3046AName) X(movie3046BName) X(movie3047BName) X(movie3047CName) X(movie3047DName)         \
    X(movie3048Name) X(movie3050C1_9Name) X(movie3050C2Name) X(movie3052Name) X(movie3054B2Name) X(movie3055_1Name)    \
    X(movie3056AName) X(movie3056BName) X(movie3056CName) X(movie3058AName) X(movie3058BName) X(movie3058DName)

#define MOVIE_EXTERN(name) extern const char x1_##name[];
MOVIE_NAMES(MOVIE_EXTERN)
#undef MOVIE_EXTERN

static const char *const sMovieNames[] = {
#define MOVIE_ENTRY(name) x1_##name,
    MOVIE_NAMES(MOVIE_ENTRY)
#undef MOVIE_ENTRY
};

#define MOVIE_COUNT ((int)(sizeof(sMovieNames) / sizeof(sMovieNames[0])))

/* The menus' sizes of a unit record and of the battle data's name tables. */
#define WEAPON_SLOTS 3
#define ACCESSORY_SLOTS 3
#define SKILL_SLOTS 3
#define TECH_SLOTS 6
#define ETHER_SLOTS 12
#define ETHER_NAMES 79
#define SKILL_NAMES 67
#define TECH_FIRST 45 /* the special techniques' ids follow the 44 normal ones */
#define TECH_LAST 97
#define FRAME_NAMES 40
#define ENGINE_NAMES 40
#define CHARACTER_FIRST 1
#define CHARACTER_LAST 7 /* the playable characters that learn and equip */
#define AGWS_FIRST 17
#define AGWS_LAST 29

/* The character menu's weapon slot of each character and the two characters it treats apart
 * (main/menu_para_pt_rate_get.c, setSlotTbl, CHR_DUAL_WEAPON, CHR_FIXED_WEAPON). */
static const unsigned char kWeaponSlot[8] = {0, 1, 0, 0, 1, 0, 0, 0};
#define CHARACTER_DUAL_WEAPON 7
#define CHARACTER_FIXED_WEAPON 3

/* The tech menu's range of special techniques of each character (main/menu_tec.c). */
static const struct {
    short first, last;
} kTechRange[7] = {
    {0x2D, 0x34}, {0x35, 0x3B}, {0x3C, 0x43}, {0x44, 0x4B}, {0x4C, 0x52}, {0x53, 0x5A}, {0x5B, 0x62},
};

#define OVERLAY_FIELD 1
#define VOICE_RATE 48000
#define CENTRE_PAN 64

/* ---- Names ---- */

static const char *table_name(const char **cell) {
    static char names[4][64];
    static int next;
    char *out = names[next];

    next = (next + 1) % 4;
    if (!cell || !*cell || x1_overlay_current() != OVERLAY_FIELD)
        return 0;
    x1_debug_plain_text(out, sizeof(names[0]), *cell);
    return out[0] && strcmp(out, "NULL") != 0 ? out : 0;
}

const char *x1_debug_ability_name(int kind, int id) {
    if (x1_overlay_current() != OVERLAY_FIELD)
        return 0;
    switch (kind) {
    case X1_ABILITY_ETHER: return id >= 1 && id <= ETHER_NAMES ? table_name(x1_dataEthNameGet(id)) : 0;
    case X1_ABILITY_SKILL: return id >= 1 && id <= SKILL_NAMES ? table_name(x1_dataSklNameGet(id)) : 0;
    case X1_ABILITY_TECH: return id >= TECH_FIRST && id <= TECH_LAST ? table_name(x1_dataSpcNameGet(id)) : 0;
    case X1_ABILITY_FRAME: return id >= 1 && id <= FRAME_NAMES ? table_name(x1_dataFrmNameGet(id)) : 0;
    case X1_ABILITY_ENGINE: return id >= 1 && id <= ENGINE_NAMES ? table_name(x1_dataEngNameGet(id)) : 0;
    default: return 0;
    }
}

int x1_debug_ability_last(int kind) {
    switch (kind) {
    case X1_ABILITY_ETHER: return ETHER_NAMES;
    case X1_ABILITY_SKILL: return SKILL_NAMES;
    case X1_ABILITY_TECH: return TECH_LAST;
    case X1_ABILITY_FRAME: return FRAME_NAMES;
    case X1_ABILITY_ENGINE: return ENGINE_NAMES;
    default: return 0;
    }
}

int x1_debug_ability_learned(int character, int kind, int id) {
    if (x1_overlay_current() != OVERLAY_FIELD || character < CHARACTER_FIRST || character > CHARACTER_LAST)
        return 0;
    switch (kind) {
    case X1_ABILITY_ETHER: return x1_dataEtherLearnGet(character, id) != 0;
    case X1_ABILITY_SKILL: return x1_dataSkillLearnGet(character, id) != 0;
    case X1_ABILITY_TECH:
        return id >= kTechRange[character - 1].first && id <= kTechRange[character - 1].last &&
               x1_dataSpecLearnGet(character, id) != 0;
    default: return 0;
    }
}

int x1_debug_tech_range(int character, int *first, int *last) {
    if (character < CHARACTER_FIRST || character > CHARACTER_LAST)
        return 0;
    *first = kTechRange[character - 1].first;
    *last = kTechRange[character - 1].last;
    if (*last > TECH_LAST)
        *last = TECH_LAST;
    return 1;
}

int x1_debug_movie_count(void) {
    return MOVIE_COUNT;
}

const char *x1_debug_movie_name(int index) {
    return index >= 0 && index < MOVIE_COUNT ? sMovieNames[index] : 0;
}

/* ---- Helpers ---- */

static void number(char *out, size_t size, long long value) {
    snprintf(out, size, "%lld", value);
}

static const char *who(int id, char *buffer, size_t size) {
    const char *name = x1_debug_member_name(id);
    if (name)
        return name;
    number(buffer, size, id);
    return buffer;
}

static const char *thing(const char *name, int id, char *buffer, size_t size) {
    if (name)
        snprintf(buffer, size, "%s (%d)", name, id);
    else
        number(buffer, size, id);
    return buffer;
}

static MenuUnitOrg *unit(int id) {
    return (MenuUnitOrg *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(id);
}

/* ---- Equipment ---- */

static int run_equip_weapon(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int character = values[0], weapon = values[1];
    MenuUnitOrg *org = unit(character);
    char a[48], b[96], c[96];
    const char *args[3] = {who(character, a, sizeof(a)), b, c};
    int slot, old, bullet;
    (void)user;
    (void)texts;

    thing(x1_debug_item_name(ITEM_CATEGORY_WEAPON, weapon), weapon, b, sizeof(b));
    if (character == CHARACTER_FIXED_WEAPON) {
        /* The character menu does not open the weapon list for this character. */
        x1_debug_result(result, size, "x1.debug.equip.fixed_weapon", args, 1);
        return Z_ERROR_UNSUPPORTED;
    }
    if (!x1_MenuWeaponEquipCheck(character, weapon)) {
        x1_debug_result(result, size, "x1.debug.equip.cannot_hold", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (x1_dataBoxChk(ITEM_CATEGORY_WEAPON, weapon) <= 0) {
        x1_debug_result(result, size, "x1.debug.equip.not_in_box", args, 2);
        return Z_ERROR_NOT_FOUND;
    }
    slot = kWeaponSlot[character - 1];
    old = org->weapon[slot];
    bullet = org->bullet[slot];
    thing(old ? x1_debug_item_name(ITEM_CATEGORY_WEAPON, old) : 0, old, c, sizeof(c));
    /* The character menu's equip step (CHAR_STATE_EQUIP_LIST_RUN). */
    org->weapon[slot] = (short)weapon;
    org->bullet[slot] = (unsigned short)X1_OVERLAY_CALL(1, x1_dataWpnGet)(weapon)->bullet;
    x1_MenuCharParaSet(character, 1);
    x1_dataWpnBoxDec(weapon);
    if (old != 0) {
        x1_dataWpnBoxInc(old);
        if (bullet != 0 && x1_MenuBulletCheck(old, -1) != 0) {
            if (X1_OVERLAY_CALL(1, x1_dataWpnGet)(old)->bullet == bullet) {
                if (x1_dataBltBoxChk(bullet) == 0)
                    x1_dataBltBoxInc(bullet);
            } else {
                x1_dataBltBoxInc(bullet);
            }
        }
    }
    if (character == CHARACTER_DUAL_WEAPON)
        org->weapon[1] = (short)weapon;
    x1_debug_result(result, size, old ? "x1.debug.equip.weapon_done" : "x1.debug.equip.weapon_new", args, old ? 3 : 2);
    return Z_OK;
}

static int run_equip_accessory(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int character = values[0], slot = values[1] - 1, accessory = values[2];
    MenuUnitOrg *org = unit(character);
    char a[48], b[96], c[96], d[8];
    const char *args[4] = {who(character, a, sizeof(a)), b, c, d};
    int old = org->accessory[slot];
    (void)user;
    (void)texts;

    number(d, sizeof(d), slot + 1);
    thing(accessory ? x1_debug_item_name(ITEM_CATEGORY_ACCESSORY, accessory) : 0, accessory, b, sizeof(b));
    thing(old ? x1_debug_item_name(ITEM_CATEGORY_ACCESSORY, old) : 0, old, c, sizeof(c));
    if (accessory == 0) {
        /* Taking it off: back into the box, as the menu returns a replaced accessory. */
        if (old == 0) {
            x1_debug_result(result, size, "x1.debug.equip.slot_empty", args, 4);
            return Z_OK;
        }
        org->accessory[slot] = 0;
        x1_MenuCharParaSet(character, 0);
        x1_dataAccBoxInc(old);
        x1_debug_result(result, size, "x1.debug.equip.accessory_off", args, 4);
        return Z_OK;
    }
    if (!x1_MenuAccessoryEquipCheck(character, accessory, slot)) {
        x1_debug_result(result, size, "x1.debug.equip.cannot_wear", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, accessory) <= 0) {
        x1_debug_result(result, size, "x1.debug.equip.not_in_box", args, 2);
        return Z_ERROR_NOT_FOUND;
    }
    org->accessory[slot] = (short)accessory;
    x1_MenuCharParaSet(character, 0);
    x1_dataAccBoxDec(accessory);
    if (old != 0)
        x1_dataAccBoxInc(old);
    x1_debug_result(result, size, "x1.debug.equip.accessory_done", args, 4);
    return Z_OK;
}

/* ---- Abilities ---- */

static const char *kind_key(int kind) {
    switch (kind) {
    case X1_ABILITY_ETHER: return X1_DEBUG_KEY_ARG "x1.debug.ability.ether";
    case X1_ABILITY_SKILL: return X1_DEBUG_KEY_ARG "x1.debug.ability.skill";
    default: return X1_DEBUG_KEY_ARG "x1.debug.ability.tech";
    }
}

static int run_learn(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int character = values[0], kind = values[1], id = values[2];
    const char *name = x1_debug_ability_name(kind, id);
    char a[48], b[96];
    const char *args[3] = {who(character, a, sizeof(a)), b, kind_key(kind)};
    (void)user;
    (void)texts;

    thing(name, id, b, sizeof(b));
    if (!name) {
        x1_debug_result(result, size, "x1.debug.ability.no_name", args, 3);
        return Z_ERROR_NOT_FOUND;
    }
    if (kind == X1_ABILITY_TECH && (id < kTechRange[character - 1].first || id > kTechRange[character - 1].last)) {
        x1_debug_result(result, size, "x1.debug.ability.not_theirs", args, 3);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (x1_debug_ability_learned(character, kind, id)) {
        x1_debug_result(result, size, "x1.debug.ability.already", args, 3);
        return Z_OK;
    }
    if (kind == X1_ABILITY_ETHER)
        X1_OVERLAY_CALL(1, x1_dataEtherLearnSet)(character, id, 0);
    else if (kind == X1_ABILITY_SKILL)
        X1_OVERLAY_CALL(1, x1_dataSkillLearnSet)(character, id);
    else
        X1_OVERLAY_CALL(1, x1_dataSpecLearnSet)(character, id);
    x1_debug_result(result, size, "x1.debug.ability.learned", args, 3);
    return Z_OK;
}

static int run_set_ability(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int character = values[0], kind = values[1], slot = values[2] - 1, id = values[3];
    MenuUnitOrg *org = unit(character);
    const char *name = id ? x1_debug_ability_name(kind, id) : 0;
    char a[48], b[96], c[8];
    const char *args[4] = {who(character, a, sizeof(a)), b, kind_key(kind), c};
    int slots = kind == X1_ABILITY_ETHER ? ETHER_SLOTS : kind == X1_ABILITY_SKILL ? SKILL_SLOTS : TECH_SLOTS;
    int i;
    (void)user;
    (void)texts;

    thing(name, id, b, sizeof(b));
    number(c, sizeof(c), slot + 1);
    if (slot >= slots) {
        x1_debug_result(result, size, "x1.debug.ability.no_slot", args, 4);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (id != 0 && !x1_debug_ability_learned(character, kind, id)) {
        x1_debug_result(result, size, "x1.debug.ability.not_learned", args, 4);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (kind == X1_ABILITY_SKILL) {
        /* The skill menu: a skill is set once. */
        if (id != 0 && x1_MenuSkillEquipCheck((short)character, (short)id) != 0 &&
            x1_MenuSkillEquipCheck((short)character, (short)id) != slot + 1) {
            x1_debug_result(result, size, "x1.debug.ability.already_set", args, 4);
            return Z_ERROR_BUSY;
        }
        x1_MenuSkillEquip((short)character, (short)id, slot);
    } else if (kind == X1_ABILITY_TECH) {
        if (id != 0 && x1_MenuTecEquipCheck(character, id) != 0 && org->techniqueId[slot] != id) {
            x1_debug_result(result, size, "x1.debug.ability.already_set", args, 4);
            return Z_ERROR_BUSY;
        }
        X1_OVERLAY_CALL(1, x1_calcSpecEquipOrg)(character, slot, id);
    } else {
        for (i = 0; id != 0 && i < ETHER_SLOTS; i++) {
            if (i != slot && org->etherId[i] == id) {
                x1_debug_result(result, size, "x1.debug.ability.already_set", args, 4);
                return Z_ERROR_BUSY;
            }
        }
        X1_OVERLAY_CALL(1, x1_calcEtherEquipOrg)(character, slot, id);
    }
    x1_debug_result(result, size, id ? "x1.debug.ability.set" : "x1.debug.ability.cleared", args, 4);
    return Z_OK;
}

/* ---- A.G.W.S. ---- */

static int run_agws_own(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], own = values[1];
    char a[48];
    const char *args[1] = {who(id, a, sizeof(a))};
    (void)user;
    (void)texts;

    if (own)
        x1_PartyTakeAgwsOn(id);
    else
        x1_PartyTakeAgwsOff(id);
    x1_debug_result(result, size, own ? "x1.debug.agws.owned" : "x1.debug.agws.given_up", args, 1);
    return Z_OK;
}

static int run_agws_part(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], kind = values[1], part = values[2];
    const char *name = x1_debug_ability_name(kind, part);
    char a[48], b[96];
    const char *args[2] = {who(id, a, sizeof(a)), b};
    int fits;
    (void)user;
    (void)texts;

    thing(name, part, b, sizeof(b));
    if (!name) {
        x1_debug_result(result, size, "x1.debug.agws.no_part", args, 2);
        return Z_ERROR_NOT_FOUND;
    }
    /* The shop's rule, then the record's own setter. */
    fits = kind == X1_ABILITY_FRAME ? x1_MenuFrameEquipCheck(id, part) : x1_MenuEngineEquipCheck(id, part);
    if (!fits) {
        x1_debug_result(result, size, "x1.debug.agws.part_does_not_fit", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (kind == X1_ABILITY_FRAME)
        fits = X1_OVERLAY_CALL(1, x1_calcFrameEquipOrg)(id, part);
    else
        fits = X1_OVERLAY_CALL(1, x1_calcEngineEquipOrg)(id, part);
    if (!fits) {
        x1_debug_result(result, size, "x1.debug.agws.part_does_not_fit", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    x1_debug_result(result, size, kind == X1_ABILITY_FRAME ? "x1.debug.agws.frame_set" : "x1.debug.agws.engine_set",
                    args, 2);
    return Z_OK;
}

int x1_debug_agws_max_hp(int id) {
    int attack[4], defense[4];
    const MenuUnitOrg *total;

    if (x1_overlay_current() != OVERLAY_FIELD)
        return 0;
    total = (const MenuUnitOrg *)(const void *)x1_calcTotalParaMenu(id, attack, defense);
    return total ? total->maxHp : unit(id)->maxHp;
}

static int run_agws_hp(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int id = values[0], hp = values[1];
    MenuUnitOrg *org = unit(id);
    int max = x1_debug_agws_max_hp(id);
    char a[48], b[24];
    const char *args[2] = {who(id, a, sizeof(a)), b};
    (void)user;
    (void)texts;

    if (hp < 0) {
        x1_AgwsAllRecovery();
    } else {
        org->hp = (short)(hp > max ? max : hp);
    }
    snprintf(b, sizeof(b), "%d/%d", org->hp, max);
    x1_debug_result(result, size, "x1.debug.agws.hp_done", args, 2);
    return Z_OK;
}

/* ---- Story flags ---- */

static unsigned char sFlagCopy[X1_SAVE_FLAGS_SIZE];
static int sFlagCopyKept;

int x1_debug_flags_copy_kept(void) {
    return sFlagCopyKept;
}

static int run_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int bit = values[0], count = values[1], value = values[2];
    char a[16], b[16], c[16], d[16];
    const char *args[4] = {a, b, c, d};
    (void)user;
    (void)texts;

    number(a, sizeof(a), bit);
    number(b, sizeof(b), count);
    if (bit + count > X1_SAVE_FLAGS_SIZE * 8) {
        x1_debug_result(result, size, "x1.debug.flags.outside", args, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    number(c, sizeof(c), x1_xglFlagsGet(bit, count));
    /* Runtime.setFlags */
    x1_xglFlagsSet(bit, count, value);
    number(d, sizeof(d), x1_xglFlagsGet(bit, count));
    x1_debug_result(result, size, "x1.debug.flags.done", args, 4);
    return Z_OK;
}

static int run_flags_keep(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    if (values[0]) {
        memcpy(sFlagCopy, x1_SaveData + X1_SAVE_FLAGS, sizeof(sFlagCopy));
        sFlagCopyKept = 1;
        x1_debug_result(result, size, "x1.debug.flags.kept", 0, 0);
        return Z_OK;
    }
    if (!sFlagCopyKept) {
        x1_debug_result(result, size, "x1.debug.flags.no_copy", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    memcpy(x1_SaveData + X1_SAVE_FLAGS, sFlagCopy, sizeof(sFlagCopy));
    x1_debug_result(result, size, "x1.debug.flags.restored", 0, 0);
    return Z_OK;
}

/* ---- Events and movies ---- */

static int movie_choices(void *user, ZdbgChoice *out, int max) {
    int i;
    (void)user;
    for (i = 0; i < MOVIE_COUNT && i < max; i++) {
        out[i].value = i;
        out[i].name = sMovieNames[i];
        out[i].label = sMovieNames[i];
    }
    return MOVIE_COUNT;
}

static int run_movie(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char path[64];
    const char *args[1] = {sMovieNames[values[0]]};
    (void)user;
    (void)texts;

    /* Runtime.mpeg2 without a fade: the movie plays to its end (or until it is skipped) and the
     * field goes on where it was. */
    snprintf(path, sizeof(path), "data\\movie\\mpeg2\\%s.pss", sMovieNames[values[0]]);
    x1_debug_gate_take();
    x1_GameMpeg2Play(path, 3);
    x1_debug_result(result, size, "x1.debug.movie.done", args, 1);
    return Z_OK;
}

static int run_travel_back(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int scene, entrance;
    char where[16], door[16];
    const char *args[2] = {where, door};
    (void)user;
    (void)values;
    (void)texts;

    if (!x1_debug_travel_origin(&scene, &entrance)) {
        x1_debug_result(result, size, "x1.debug.events.no_origin", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    snprintf(where, sizeof(where), "cf%04d", scene % 10000);
    number(door, sizeof(door), entrance);
    /* The same jump as the travel action and the debug menu's Run CF row. */
    x1_debug_gate_take();
    x1_Java_xeno_util_Runtime_jump_sub(scene, entrance);
    x1_debug_result(result, size, "x1.debug.events.back_done", args, 2);
    return Z_OK;
}

/* ---- The original's display switches ---- */

static int run_display(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;
    /* The field objects page of the debug menu turns these on and off (pause_menu_page_uwamono.c),
     * and the debug menu's model number row the tags. */
    x1_collflg = (signed char)(values[0] != 0);
    x1_dispflg = (signed char)(values[1] != 0);
    x1_lineflg = (signed char)(values[2] != 0);
    if (values[3])
        x1_GameLoopState.flags |= GAME_FLAG_DISP_TAG;
    else
        x1_GameLoopState.flags &= ~GAME_FLAG_DISP_TAG;
    x1_debug_result(result, size, "x1.debug.display.done", 0, 0);
    return Z_OK;
}

/* ---- Sound test ---- */

static int run_sound_effect(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int bank = values[0], id = values[1];
    char a[8], b[8];
    const char *args[2] = {a, b};
    (void)user;
    (void)texts;

    number(a, sizeof(a), bank);
    number(b, sizeof(b), id);
    if (x1_SoundWork.effect_banks[bank].handle == SOUND_HANDLE_NONE) {
        x1_debug_result(result, size, "x1.debug.sound.no_bank", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* Sound.effectPlay */
    x1_xglSoundEffectParamID(bank << 16 | id, values[2], values[3], 0);
    x1_debug_result(result, size, "x1.debug.sound.effect_done", args, 2);
    return Z_OK;
}

static int run_sound_voice(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    VMSlot arguments[4];
    char a[16], path[48];
    const char *args[1] = {a};
    ZfsFile *file;
    (void)user;
    (void)texts;

    number(a, sizeof(a), values[0]);
    snprintf(path, sizeof(path), "data\\sound\\vda\\s%06d.vd%c", values[0] % 1000000, values[0] >= 1000000 ? 's' : 'm');
    file = x1_files_system() ? zfs_open(x1_files_system(), path) : 0;
    if (!file) {
        x1_debug_result(result, size, "x1.debug.sound.no_voice", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    zfs_close(file);
    /* Sound.streamPlay(id, 48000, volume, centre): the field's frame feeds the stream. */
    memset(arguments, 0, sizeof(arguments));
    arguments[0].i = values[0];
    arguments[1].i = VOICE_RATE;
    arguments[2].i = values[1];
    arguments[3].i = CENTRE_PAN;
    x1_Java_xeno_Sound_streamPlay__IIII(0, arguments, 0);
    x1_debug_result(result, size, "x1.debug.sound.voice_done", args, 1);
    return Z_OK;
}

static int run_sound_music(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int channel = values[0];
    char a[8];
    const char *args[1] = {a};
    (void)user;
    (void)texts;

    number(a, sizeof(a), channel);
    if (x1_SoundWork.channels[channel].sequence == SOUND_HANDLE_NONE) {
        x1_debug_result(result, size, "x1.debug.sound.no_music", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* Sound.sequencePlay(channel, volume) */
    x1_xglSoundSequenceNormal2(channel, values[1]);
    x1_debug_result(result, size, "x1.debug.sound.music_done", args, 1);
    return Z_OK;
}

static int run_sound_stop(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int channel;
    (void)user;
    (void)values;
    (void)texts;
    /* Sound.sequenceStop(channel, time) on every loaded channel, and the voice stream. */
    for (channel = 0; channel < SOUND_SEQUENCE_CHANNELS; channel++) {
        if (x1_SoundWork.channels[channel].sequence != SOUND_HANDLE_NONE)
            x1_xglSoundSequenceFadeOut2(channel, 0);
    }
    x1_xglSoundStreamStop(0);
    x1_debug_result(result, size, "x1.debug.sound.stopped", 0, 0);
    return Z_OK;
}

/* The any-frame actions need a field place or an event running: the field's frame sends the
 * effect packets, feeds the voice stream and draws the original's debug drawings. */
static const char *in_field(void *user) {
    (void)user;
    if (x1_overlay_current() != OVERLAY_FIELD)
        return "x1.debug.wait.not_field";
    if (x1_GameLoopState.kind != GAME_MODE_CF_MAIN && x1_GameLoopState.kind != GAME_MODE_CF_EVENT)
        return "x1.debug.wait.not_field";
    return 0;
}

/* ---- Choices ---- */

static ZdbgChoice sCharacterChoices[16];

static int playable_choices(void *user, ZdbgChoice *out, int max) {
    static ZdbgChoice all[40];
    int count = x1_debug_character_choices(all, 40), i, n = 0;
    (void)user;
    for (i = 0; i < count && i < 40; i++) {
        if (all[i].value >= CHARACTER_FIRST && all[i].value <= CHARACTER_LAST && n < 16)
            sCharacterChoices[n++] = all[i];
    }
    for (i = 0; i < n && i < max; i++)
        out[i] = sCharacterChoices[i];
    return n;
}

static int agws_choices(void *user, ZdbgChoice *out, int max) {
    static ZdbgChoice entries[AGWS_LAST - AGWS_FIRST + 1];
    static char words[AGWS_LAST - AGWS_FIRST + 1][40];
    int id, n = 0;
    (void)user;
    for (id = AGWS_FIRST; id <= AGWS_LAST; id++) {
        const char *name = x1_debug_member_name(id);
        size_t k, used = 0;
        if (!name)
            continue;
        for (k = 0; name[k] && used + 1 < sizeof(words[0]); k++) {
            char c = name[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                words[n][used++] = (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            else if (used && words[n][used - 1] != '_')
                words[n][used++] = '_';
        }
        words[n][used] = 0;
        entries[n].value = id;
        entries[n].name = words[n];
        entries[n].label = name;
        n++;
    }
    for (id = 0; id < n && id < max; id++)
        out[id] = entries[id];
    return n;
}

static const ZdbgChoice kAbilityKinds[] = {
    {X1_ABILITY_ETHER, "ether", 0},
    {X1_ABILITY_SKILL, "skill", 0},
    {X1_ABILITY_TECH, "tech", 0},
};

static int ability_choices(void *user, ZdbgChoice *out, int max) {
    int i;
    (void)user;
    for (i = 0; i < 3 && i < max; i++)
        out[i] = kAbilityKinds[i];
    return 3;
}

static const ZdbgChoice kPartKinds[] = {
    {X1_ABILITY_FRAME, "frame", 0},
    {X1_ABILITY_ENGINE, "engine", 0},
};

static int part_choices(void *user, ZdbgChoice *out, int max) {
    int i;
    (void)user;
    for (i = 0; i < 2 && i < max; i++)
        out[i] = kPartKinds[i];
    return 2;
}

int x1_debug_playable_choices(ZdbgChoice *out, int max) {
    return playable_choices(0, out, max);
}

int x1_debug_agws_choices(ZdbgChoice *out, int max) {
    return agws_choices(0, out, max);
}

/* ---- Registration ---- */

static void add(const char *id, const char *key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point) {
    ZdbgActionDesc a;
    char label[96], help[96];

    memset(&a, 0, sizeof(a));
    snprintf(label, sizeof(label), "x1.debug.action.%s", key);
    snprintf(help, sizeof(help), "x1.debug.action.%s.help", key);
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? x1_debug_at_gate : in_field;
    a.run = run;
    a.flags = ZDBG_CHANGES_GAME;
    zdbg_add_action(&a);
}

void x1_debug_actions2_register(void) {
    static const ZdbgParam weapon[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 1, playable_choices},
        {"weapon", ZDBG_PARAM_INT, 1, 114, 1, 0},
    };
    static const ZdbgParam accessory[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, playable_choices},
        {"slot", ZDBG_PARAM_INT, 1, ACCESSORY_SLOTS, 1, 0},
        {"accessory", ZDBG_PARAM_INT, 0, 180, 0, 0},
    };
    static const ZdbgParam learn[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, playable_choices},
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, X1_ABILITY_ETHER, ability_choices},
        {"id", ZDBG_PARAM_INT, 1, TECH_LAST, 1, 0},
    };
    static const ZdbgParam set_ability[] = {
        {"character", ZDBG_PARAM_CHOICE, 0, 0, 3, playable_choices},
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, X1_ABILITY_SKILL, ability_choices},
        {"slot", ZDBG_PARAM_INT, 1, ETHER_SLOTS, 1, 0},
        {"id", ZDBG_PARAM_INT, 0, TECH_LAST, 0, 0},
    };
    static const ZdbgParam agws_own[] = {
        {"unit", ZDBG_PARAM_CHOICE, 0, 0, AGWS_FIRST, agws_choices},
        {"own", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam agws_part[] = {
        {"unit", ZDBG_PARAM_CHOICE, 0, 0, AGWS_FIRST, agws_choices},
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, X1_ABILITY_FRAME, part_choices},
        {"part", ZDBG_PARAM_INT, 1, FRAME_NAMES, 1, 0},
    };
    static const ZdbgParam agws_hp[] = {
        {"unit", ZDBG_PARAM_CHOICE, 0, 0, AGWS_FIRST, agws_choices},
        {"hp", ZDBG_PARAM_INT, -1, 99999, -1, 0},
    };
    static const ZdbgParam flag[] = {
        {"bit", ZDBG_PARAM_INT, 0, X1_SAVE_FLAGS_SIZE * 8 - 1, 0, 0},
        {"count", ZDBG_PARAM_INT, 1, 32, 1, 0},
        {"value", ZDBG_PARAM_INT, 0, 0, 1, 0},
    };
    static const ZdbgParam keep[] = {
        {"keep", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam movie[] = {
        {"name", ZDBG_PARAM_CHOICE, 0, 0, 0, movie_choices},
    };
    static const ZdbgParam display[] = {
        {"collision", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"objects", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"shots", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"tags", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
    };
    static const ZdbgParam effect[] = {
        {"bank", ZDBG_PARAM_INT, 0, SOUND_EFFECT_BANKS - 1, 0, 0},
        {"id", ZDBG_PARAM_INT, 0, 0xFFFF, 0, 0},
        {"volume", ZDBG_PARAM_INT, 0, 127, 127, 0},
        {"pan", ZDBG_PARAM_INT, 0, 127, CENTRE_PAN, 0},
    };
    static const ZdbgParam voice[] = {
        {"id", ZDBG_PARAM_INT, 0, 1999999, 0, 0},
        {"volume", ZDBG_PARAM_INT, 0, 127, 127, 0},
    };
    static const ZdbgParam music[] = {
        {"channel", ZDBG_PARAM_INT, 0, SOUND_SEQUENCE_CHANNELS - 1, 0, 0},
        {"volume", ZDBG_PARAM_INT, 0, 127, 127, 0},
    };
#define COUNT(table) ((int)(sizeof(table) / sizeof((table)[0])))
    add("x1.equip_weapon", "equip_weapon", weapon, COUNT(weapon), run_equip_weapon, ZDBG_AT_GAME_GATE);
    add("x1.equip_accessory", "equip_accessory", accessory, COUNT(accessory), run_equip_accessory, ZDBG_AT_GAME_GATE);
    add("x1.learn", "learn", learn, COUNT(learn), run_learn, ZDBG_AT_GAME_GATE);
    add("x1.set_ability", "set_ability", set_ability, COUNT(set_ability), run_set_ability, ZDBG_AT_GAME_GATE);
    add("x1.agws_own", "agws_own", agws_own, COUNT(agws_own), run_agws_own, ZDBG_AT_GAME_GATE);
    add("x1.agws_part", "agws_part", agws_part, COUNT(agws_part), run_agws_part, ZDBG_AT_GAME_GATE);
    add("x1.agws_hp", "agws_hp", agws_hp, COUNT(agws_hp), run_agws_hp, ZDBG_AT_GAME_GATE);
    add("x1.flag", "flag", flag, COUNT(flag), run_flag, ZDBG_AT_GAME_GATE);
    add("x1.flags_copy", "flags_copy", keep, COUNT(keep), run_flags_keep, ZDBG_AT_GAME_GATE);
    add("x1.movie", "movie", movie, COUNT(movie), run_movie, ZDBG_AT_GAME_GATE);
    add("x1.travel_back", "travel_back", 0, 0, run_travel_back, ZDBG_AT_GAME_GATE);
    add("x1.display", "display", display, COUNT(display), run_display, ZDBG_AT_ANY_FRAME);
    add("x1.sound_effect", "sound_effect", effect, COUNT(effect), run_sound_effect, ZDBG_AT_ANY_FRAME);
    add("x1.sound_voice", "sound_voice", voice, COUNT(voice), run_sound_voice, ZDBG_AT_ANY_FRAME);
    add("x1.sound_music", "sound_music", music, COUNT(music), run_sound_music, ZDBG_AT_ANY_FRAME);
    add("x1.sound_stop", "sound_stop", 0, 0, run_sound_stop, ZDBG_AT_ANY_FRAME);
#undef COUNT
}
