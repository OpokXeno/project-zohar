/* The tester's tools of the debug overlay, see x2_debug_tester.h. */
#include "x2_debug_tester.h"
#include "x2_autosave.h"

#include "x2_battle_pilot.h"
#include "x2_battle_tools.h"
#include "x2_boot.h"
#include "x2_debug_actions.h"
#include "x2_debug_content.h"
#include "x2_debug_data.h"
#include "x2_sound_internal.h"
#include "x2_files.h"
#include "main/game_camera.h"
#include "main/game_movie.h"
#include "main/menu_selection.h"
#include "main/game_data.h"
#include "main/msg_balance.h"
#include "main/pt_member.h"
#include "main/res_get_path.h"
#include "main/save_screen.h"
#include "main/se_bank_load.h"
#include "main/sound_driver.h"
#include "main/xgl_cd.h"
#include "ov01/data_box.h"
#include "main/gr_screen.h"
#include "main/xgl_render.h"
#include "ov01/data_box.h"
#include "ov01/calc.h"

#include "zohar/za.h"
#include "zohar/zfs.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MEMBER_ID_LAST 10
#define LEVEL_MAX 99
#define POINTS_MAX 99999999
#define ITEM_CATEGORY_LAST 4
#define ITEM_ID_MAX 255
#define ITEM_COUNT_MAX 99
#define PLAY_HOURS_MAX 999
#define ENEMY_SET_MAX 32767
/* The bank slot of the audio probe actions, as the sound probe's default. */
#define SOUND_SLOT 3

extern int x2_seBankAddressTable[];
/* ov01/calc.c: the experience step of the battle result (not in a header). */
int x2_calcLvUp(int key, int gain, struct BattleResultRow *row);
/* main/menu_scene.c: puts a skill's selection record into an equip slot and makes the unit use it. */
void x2_menuPlaceKey(PartyMember *context, int key, int count);

/* ---- Helpers ---- */

/* "Name (3)", or "3" for a thing the game has no name for. */
static void id_label(char *out, size_t size, const char *name, int id) {
    if (name[0])
        snprintf(out, size, "%s (%d)", name, id);
    else
        snprintf(out, size, "%d", id);
}

/* The members 1 to last as choices named by the game's own table, "Name (3)"; the buffers stay valid until the next call. */
static int member_choices(ZdbgChoice *out, int last) {
    static char labels[16][64];
    int id;

    for (id = 1; id <= last; id++) {
        char name[48];

        x2_debug_member_name(id, name, sizeof(name));
        id_label(labels[id], sizeof(labels[id]), name, id);
        out[id - 1].value = id;
        out[id - 1].name = labels[id];
        out[id - 1].label = labels[id];
    }
    return last;
}

/* The items of a box as choices named by the game's table, "Name (id)": built once for each box. */
static int item_choices(int category, const ZdbgChoice **out) {
    static ZdbgChoice choices[5][112];
    static char labels[5][112][64];
    static int built[5], count[5];

    if (category < 1 || category > ITEM_CATEGORY_LAST)
        return 0;
    if (!built[category] && x2_debug_data_ready()) {
        int id, last = x2_debug_item_last(category);

        for (id = 1; id <= last; id++) {
            char name[48];

            x2_debug_item_name(category, id, name, sizeof(name));
            id_label(labels[category][count[category]], sizeof(labels[0][0]), name, id);
            choices[category][count[category]].value = id;
            choices[category][count[category]].name = labels[category][count[category]];
            choices[category][count[category]].label = labels[category][count[category]];
            count[category]++;
        }
        built[category] = 1;
    }
    *out = choices[category];
    return count[category];
}



static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x2_debug_format(result, size, 1, key, args, count);
}

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[128];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

/* ---- The party ---- */

static int run_party_add(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (x2_ptFindRecord(values[0]) != 0) {
        result_text(result, size, "x2.debug.party_add.already", args, 1);
        return Z_OK;
    }
    x2_ptAddMember(values[0]);
    x2_ptRefresh();
    result_text(result, size, x2_ptFindRecord(values[0]) ? "x2.debug.party_add.done" : "x2.debug.party_add.full", args, 1);
    return Z_OK;
}

static int run_party_remove(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (x2_ptFindRecord(values[0]) == 0) {
        result_text(result, size, "x2.debug.party_remove.absent", args, 1);
        return Z_OK;
    }
    x2_ptRemoveMember(values[0]);
    x2_ptRefresh();
    result_text(result, size, "x2.debug.party_remove.done", args, 1);
    return Z_OK;
}

static int run_leader(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    x2_ptPlaceMember(values[0]);
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.leader.done", args, 1);
    return Z_OK;
}

static int run_level(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], level[16];
    const char *args[2] = {id, level};
    int reached;
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    reached = x2_battle_tools_raise_member(values[0], values[1]);
    number_text(level, sizeof(level), reached);
    if (reached < 0) {
        result_text(result, size, "x2.debug.level.none", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    result_text(result, size, "x2.debug.level.done", args, 2);
    return Z_OK;
}

static int run_points(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], exp[16], skill[16], klass[16];
    const char *args[4] = {id, exp, skill, klass};
    const PartyMember *member = x2_ptFindRecord(values[0]);
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (member == 0 || member->limits == 0) {
        result_text(result, size, "x2.debug.points.absent", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (values[1] >= 0)
        member->limits->total_exp = values[1];
    if (values[2] >= 0)
        member->limits->skillPoints = values[2];
    if (values[3] >= 0)
        member->limits->classPoints = values[3];
    number_text(exp, sizeof(exp), member->limits->total_exp);
    number_text(skill, sizeof(skill), member->limits->skillPoints);
    number_text(klass, sizeof(klass), member->limits->classPoints);
    result_text(result, size, "x2.debug.points.done", args, 4);
    return Z_OK;
}

/* ---- Items ---- */

static int run_item(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char category[16], id[16], before[16], after[16];
    const char *args[4] = {category, id, before, after};
    int have, want;
    (void)user;
    (void)texts;

    number_text(category, sizeof(category), values[0]);
    number_text(id, sizeof(id), values[1]);
    have = x2_dataBoxChk(values[0], values[1]);
    number_text(before, sizeof(before), have);
    want = values[2];
    /* The data box's own calls move one at a time and keep the cap of the original. */
    while (have < want && x2_dataBoxInc(values[0], values[1]) != 0)
        have++;
    while (have > want && x2_dataBoxDec(values[0], values[1]) != 0)
        have--;
    number_text(after, sizeof(after), x2_dataBoxChk(values[0], values[1]));
    result_text(result, size, "x2.debug.item.done", args, 4);
    return Z_OK;
}

/* ---- Play time, save and load ---- */

static int run_play_time(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char hours[16], minutes[16], seconds[16];
    const char *args[3] = {hours, minutes, seconds};
    XglClock now;
    (void)user;
    (void)texts;

    if (x2_ptState.progress == 0) {
        result_text(result, size, "x2.debug.play_time.none", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* The menus show the clock now less this stored time: the stored time is now less the wanted time. */
    x2_xglClockRead(&now);
    x2_ptState.progress->playTime =
        x2_xglClockDayTime2UInt(&now) - (unsigned int)(values[0] * 3600 + values[1] * 60 + values[2]);
    number_text(hours, sizeof(hours), values[0]);
    number_text(minutes, sizeof(minutes), values[1]);
    number_text(seconds, sizeof(seconds), values[2]);
    result_text(result, size, "x2.debug.play_time.done", args, 3);
    return Z_OK;
}

/* What the field does when Circle is pressed on a save point (game_data.c): the screen runs until the
 * person leaves it, saved or not. */
static int run_save(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    /* The screen refuses to open while a fade runs (a save point is not used then either). */
    if (x2_sRender.fade_update_callback != 0) {
        result_text(result, size, "x2.debug.save.fading", 0, 0);
        return Z_ERROR_BUSY;
    }
    /* The save screen as the menu's Save card opens it (saves.save_anywhere): the field opens it later in this logic
     * frame, at the place where a save point opens it (game_data.c), and the save loads where the party stood. The gate
     * runs before the field draws the map and the effects (x2_cameraUpdateFrame), and the screen takes its thumbnail
     * and its darkened backdrop from the frame drawn so far: opened here, they would show the actors on black. */
    x2_menuSaveChosen = 1;
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.save.opening", 0, 0);
    return Z_OK;
}

/* The title's Continue: the load screen; a save that was loaded takes the party to its place at the
 * stored position. */
static int run_load(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int loaded;
    (void)user;
    (void)values;
    (void)texts;
    if (x2_sRender.fade_update_callback != 0) {
        result_text(result, size, "x2.debug.save.fading", 0, 0);
        return Z_ERROR_BUSY;
    }
    x2_resResetScriptState();
    x2_GameCameraStateSave();
    x2_soundSetMuted(1);
    x2_loadOverField = 1;
    loaded = x2_MenuFileMain(1) == 1;
    x2_loadOverField = 0;
    x2_soundSetMuted(0);
    x2_GameCameraStateRestore();
    if (loaded) {
        x2_gameWork.nextMap = x2_gameWork.mapId;
        x2_gameWork.entryKey = -2;
    }
    x2_debug_action_take_frame();
    result_text(result, size, loaded ? "x2.debug.load.loaded" : "x2.debug.load.closed", 0, 0);
    return Z_OK;
}

/* ---- The battle ---- */

static int run_battle(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char set[16];
    const char *args[1] = {set};
    (void)user;

    number_text(set, sizeof(set), values[0]);
    /* The party, the level and the learning of this battle, as the battle= keys give them. */
    if (!x2_battle_tools_set_start(texts[3], values[1], values[2])) {
        result_text(result, size, "x2.debug.battle.bad_party", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (!x2_boot_encounter(values[0])) {
        result_text(result, size, "x2.debug.battle.no_script", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.battle.started", args, 1);
    return Z_OK;
}

static int run_switches(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char pilot[16], invincible[16], ichigeki[16], stock[16];
    const char *args[4] = {pilot, invincible, ichigeki, stock};
    (void)user;
    (void)texts;

    x2_battle_pilot_enable(values[0]);
    x2_battle_tools_set_invincible(values[1]);
    x2_battle_tools_set_ichigeki(values[2]);
    x2_battle_tools_set_stock(values[3]);
    snprintf(pilot, sizeof(pilot), "%s", zstr_english(values[0] ? "x2.debug.on" : "x2.debug.off"));
    number_text(invincible, sizeof(invincible), values[1]);
    snprintf(ichigeki, sizeof(ichigeki), "%s", zstr_english(values[2] ? "x2.debug.on" : "x2.debug.off"));
    snprintf(stock, sizeof(stock), "%s", zstr_english(values[3] ? "x2.debug.on" : "x2.debug.off"));
    result_text(result, size, "x2.debug.switches.done", args, 4);
    return Z_OK;
}

static int invincible_choices(void *user, ZdbgChoice *out, int max) {
    static const ZdbgChoice choices[] = {
        {X2_INVINCIBLE_NONE, "off", 0},
        {X2_INVINCIBLE_PARTY, "party", 0},
        {X2_INVINCIBLE_ENEMY, "enemy", 0},
        {X2_INVINCIBLE_BOTH, "both", 0},
    };
    int i;
    (void)user;

    for (i = 0; i < 4 && i < max; i++)
        out[i] = choices[i];
    return 4;
}

/* ---- Sound ---- */

static int run_sound_effect(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char bank[48], slot[16], note[16];
    const char *args[3] = {bank, slot, note};
    (void)user;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.sound.no_bank", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(bank, sizeof(bank), "%s", texts[0]);
    number_text(slot, sizeof(slot), values[1]);
    number_text(note, sizeof(note), values[2]);
    if (x2_seBankLoad(values[1], bank, x2_seBankAddressTable[values[1]]) <= 0) {
        result_text(result, size, "x2.debug.sound.not_loaded", args, 2);
        return Z_ERROR_NOT_FOUND;
    }
    x2_seVoiceStartDefault((values[1] << 24) | values[2]);
    result_text(result, size, "x2.debug.sound.effect", args, 3);
    return Z_OK;
}

static int run_sound_music(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char name[48];
    const char *args[1] = {name};
    (void)user;
    (void)values;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.sound.no_name", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(name, sizeof(name), "%s", texts[0]);
    x2_seBgmPlay(0x20001, name, 0x19000);
    result_text(result, size, "x2.debug.sound.music", args, 1);
    return Z_OK;
}

static int run_sound_stop(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    x2_seBgmStop();
    x2_snd_all_sound_off();
    result_text(result, size, "x2.debug.sound.stopped", 0, 0);
    return Z_OK;
}


/* ---- Hit points, experience, abilities and equipment ---- */

#define EXPERIENCE_CAP 99999999
#define SKILL_CODE_LAST 59
#define ETHER_FLAG_LAST 104
#define PAIR_LAST 16
/* The records of the skill tree: (group << 5) + slot * 4 + sub, groups 0 to 2 with eight slots and group 3 with
 * four. The ones from 0x70 up are the extra entries of the equip list. */
#define TREE_RECORD_LAST 0x6F
#define EQUIP_ENTRY_LAST 0x76
#define SKILL_SLOTS_MAX 4
#define ACCESSORY_SLOTS 3
#define ACCESSORY_ID_LAST 254
#define ES_FIRST 11
#define ES_LAST 15

enum { LEARN_SKILL, LEARN_ETHER, LEARN_PAIR, LEARN_TREE };

static int run_hp(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], hp[32], ep[32];
    const char *args[3] = {id, hp, ep};
    StatBlock *held = values[0] >= 1 && values[0] < 16 ? x2_battleSlotGet(values[0]) : 0;
    const StatBlock *total = held ? x2_calcTotalParaMenu(values[0]) : 0;
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (held == 0 || total == 0) {
        result_text(result, size, "x2.debug.level.none", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* The maxima the menus show (calcTotalParaMenu), which the recovery of a save point restores to. */
    if (values[1] >= 0)
        held->hp = values[1] > total->maxHp ? (int)total->maxHp : values[1];
    if (values[2] >= 0)
        held->ep = (short)(values[2] > total->maxEp ? total->maxEp : values[2]);
    snprintf(hp, sizeof(hp), "%d/%d", held->hp, (int)total->maxHp);
    snprintf(ep, sizeof(ep), "%d/%d", held->ep, total->maxEp);
    result_text(result, size, "x2.debug.hp.done", args, 3);
    return Z_OK;
}

static int run_experience(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], gained[16], level[16];
    const char *args[3] = {id, gained, level};
    struct BattleResultRow row;
    StatBlock *slot = values[0] >= 1 && values[0] < 16 ? x2_battleSlotGet(values[0]) : 0;
    SlotRecord *record = slot ? x2_slotRecordByIndex(values[0]) : 0;
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (slot == 0 || record == 0) {
        result_text(result, size, "x2.debug.level.none", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* A battle's share as calcResultSub gives it (the total of the menus, capped), then calcLvUp spends it. */
    record->expGain += values[1];
    if (record->expGain > EXPERIENCE_CAP)
        record->expGain = EXPERIENCE_CAP;
    memset(&row, 0, sizeof(row));
    x2_calcLvUp(values[0], values[1], &row);
    number_text(gained, sizeof(gained), values[1]);
    number_text(level, sizeof(level), slot->expLevel);
    result_text(result, size, "x2.debug.experience.done", args, 3);
    return Z_OK;
}

/* The tree record's text: group, slot and sub. */
static void tree_text(char *out, size_t size, int record) {
    snprintf(out, size, "%d-%d-%d", record >> 5, (record >> 2) & 7, record & 3);
}

static int run_learn(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0], kind = values[1], value = values[2];
    char who[16], what[24];
    const char *args[3] = {who, what, kind == LEARN_SKILL ? "skill" : kind == LEARN_ETHER ? "ether"
                                              : kind == LEARN_PAIR ? "pair" : "tree"};
    (void)user;
    (void)texts;

    number_text(who, sizeof(who), id);
    number_text(what, sizeof(what), value);
    if (kind == LEARN_PAIR) {
        /* The pair attacks are learnt for both members of the link (slotPairSet, the LEARN ALL row). */
        if (value < 1 || value > PAIR_LAST) {
            result_text(result, size, "x2.debug.learn.range", args, 3);
            return Z_ERROR_INVALID_ARGUMENT;
        }
        if (x2_slotPairTest(value)) {
            result_text(result, size, "x2.debug.learn.already", args, 3);
            return Z_OK;
        }
        x2_slotPairSet(value);
        result_text(result, size, "x2.debug.learn.learned", args, 3);
        return Z_OK;
    }
    if (id < 1 || id > 10) {
        result_text(result, size, "x2.debug.level.none", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (kind == LEARN_SKILL || kind == LEARN_ETHER) {
        const int last = kind == LEARN_SKILL ? SKILL_CODE_LAST : ETHER_FLAG_LAST;
        const int known = value >= 1 && value <= last &&
                          (kind == LEARN_SKILL ? x2_dataSkillLearnGet(id, value) : x2_dataEtherLearnGet(id, value));

        if (value < 1 || value > last) {
            result_text(result, size, "x2.debug.learn.range", args, 3);
            return Z_ERROR_INVALID_ARGUMENT;
        }
        if (known) {
            result_text(result, size, "x2.debug.learn.already", args, 3);
            return Z_OK;
        }
        if (kind == LEARN_SKILL)
            x2_dataSkillLearnSet(id, value);
        else
            x2_dataEtherLearnSet(id, value);
        result_text(result, size, "x2.debug.learn.learned", args, 3);
        return Z_OK;
    }
    {
        /* The skill tree of the members' menu: the slot is opened and the sub taken as the menu does, with its
         * costs given back first so that the pools stay as they are. */
        const PartyMember *member = x2_ptFindRecord(id);
        const int group = value >> 5, slot = (value >> 2) & 7, sub = value & 3;

        tree_text(what, sizeof(what), value);
        if (value < 0 || value > TREE_RECORD_LAST || (group == 3 && slot >= 4)) {
            result_text(result, size, "x2.debug.learn.range", args, 3);
            return Z_ERROR_INVALID_ARGUMENT;
        }
        if (member == 0 || member->buffer == 0 || member->limits == 0) {
            result_text(result, size, "x2.debug.points.absent", args, 1);
            return Z_ERROR_INVALID_ARGUMENT;
        }
        if (x2_selectionSubIsTaken((PartyMember *)member, group, slot, sub)) {
            result_text(result, size, "x2.debug.learn.already", args, 3);
            return Z_OK;
        }
        if (member->buffer->openGroup < group)
            member->buffer->openGroup = (unsigned char)group;
        if (!((member->buffer->header[group] >> slot) & 1)) {
            member->limits->classPoints += x2_selectionSlotOpenCostTable[group * 8 + slot];
            x2_selectionSlotOpen((PartyMember *)member, group, slot);
        }
        member->limits->skillPoints += x2_selectionSubCostGet(group, slot, sub);
        x2_selectionApplyEntry((PartyMember *)member, group, slot, sub);
        result_text(result, size, "x2.debug.learn.learned", args, 3);
        return Z_OK;
    }
}

/* The rows of the equip list: three, and four for the member who has opened the sub (1, 7, 1) of the tree. */
static int skill_rows(PartyMember *member) {
    return 3 + x2_selectionSubIsTaken(member, 1, 7, 1);
}

static int run_set_ability(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0], row = values[1] - 1, entry = values[2];
    char who[16], slot_text[8], what[16];
    const char *args[3] = {who, slot_text, what};
    PartyMember *member = id >= 1 && id <= 10 ? x2_ptFindRecord(id) : 0;
    int count, i;
    (void)user;
    (void)texts;

    number_text(who, sizeof(who), id);
    number_text(slot_text, sizeof(slot_text), values[1]);
    number_text(what, sizeof(what), entry);
    if (member == 0 || member->buffer == 0) {
        result_text(result, size, "x2.debug.points.absent", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    count = member->buffer->entry_count;
    if (row >= skill_rows(member)) {
        result_text(result, size, "x2.debug.set_ability.no_slot", args, 3);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (entry >= 0) {
        /* The equip list of the member's menu: what the member has taken, one place for each, filled without
         * gaps (the Circle press of the list: place the key in the cursor's slot or after the last one). */
        if (!x2_selectionHolderHasEntry(member, entry)) {
            result_text(result, size, "x2.debug.set_ability.not_learned", args, 3);
            return Z_ERROR_NOT_FOUND;
        }
        if (row > count) {
            result_text(result, size, "x2.debug.set_ability.gap", args, 3);
            return Z_ERROR_INVALID_ARGUMENT;
        }
        if (row == count && x2_selectionFindIndex(member, entry) != -1) {
            result_text(result, size, "x2.debug.set_ability.already", args, 3);
            return Z_ERROR_BUSY;
        }
        x2_menuPlaceKey(member, entry, row);
        if (row == count)
            member->buffer->entry_count++;
        result_text(result, size, "x2.debug.set_ability.done", args, 3);
        return Z_OK;
    }
    /* Taking the skill out: the slots after it move up, and the last one is emptied. */
    if (row >= count) {
        result_text(result, size, "x2.debug.set_ability.empty", args, 3);
        return Z_OK;
    }
    x2_calcSkillEquipOrg(id, row, 0);
    member->buffer->entries[row] = 0;
    for (i = row + 1; i < count; i++) {
        x2_calcSkillEquipOrg(id, i - 1, x2_selectionRecordTable[member->buffer->entries[i]].dispatch_value);
        member->buffer->entries[i - 1] = member->buffer->entries[i];
    }
    if (row < count - 1) {
        x2_calcSkillEquipOrg(id, count - 1, 0);
        member->buffer->entries[count - 1] = 0;
    }
    member->buffer->entry_count--;
    result_text(result, size, "x2.debug.set_ability.removed", args, 3);
    return Z_OK;
}

static int run_equip_accessory(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int id = values[0], row = values[1] - 1, item = values[2];
    char who[16], slot_text[8], what[16];
    const char *args[3] = {who, slot_text, what};
    PartyMember *member = x2_ptFindRecord(id);
    int count, i, old;
    (void)user;
    (void)texts;

    number_text(who, sizeof(who), id);
    number_text(slot_text, sizeof(slot_text), values[1]);
    number_text(what, sizeof(what), item);
    if (id < ES_FIRST || id > ES_LAST || member == 0 || member->buffer == 0) {
        result_text(result, size, "x2.debug.equip.not_es", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    count = member->buffer->entry_count;
    if (row > count) {
        result_text(result, size, "x2.debug.set_ability.gap", args, 3);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    old = row < count ? member->buffer->entries[row] : 0;
    if (item == 0) {
        /* The menu's take-off: the accessory goes back to the box and the slots after it move up. */
        if (row >= count) {
            result_text(result, size, "x2.debug.set_ability.empty", args, 3);
            return Z_OK;
        }
        x2_dataBoxIncCategory2(old);
        x2_calcAccEquipOrg(id, row, 0);
        member->buffer->entries[row] = 0;
        for (i = row + 1; i < count; i++) {
            x2_calcAccEquipOrg(id, i - 1, member->buffer->entries[i]);
            member->buffer->entries[i - 1] = member->buffer->entries[i];
        }
        if (row < count - 1) {
            x2_calcAccEquipOrg(id, count - 1, 0);
            member->buffer->entries[count - 1] = 0;
        }
        member->buffer->entry_count--;
        result_text(result, size, "x2.debug.equip.removed", args, 3);
        return Z_OK;
    }
    if (x2_dataBoxChkCategory2(item) <= 0) {
        result_text(result, size, "x2.debug.equip.not_in_box", args, 3);
        return Z_ERROR_NOT_FOUND;
    }
    if (x2_selectionFindIndex(member, item) != -1) {
        result_text(result, size, "x2.debug.set_ability.already", args, 3);
        return Z_ERROR_BUSY;
    }
    /* The menu's equip step: the accessory leaves the box, a replaced one goes back into it. */
    member->buffer->entries[row] = (unsigned char)item;
    x2_calcAccEquipOrg(id, row, item);
    x2_dataBoxDecCategory2(item);
    if (row < count)
        x2_dataBoxIncCategory2(old);
    else
        member->buffer->entry_count++;
    result_text(result, size, "x2.debug.equip.done", args, 3);
    return Z_OK;
}

/* ---- The story movies and the streams ---- */

static int run_movie(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char path[96], name[48];
    const char *args[1] = {name};
    ZfsFile *file;
    (void)user;
    (void)values;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.movie.no_name", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(name, sizeof(name), "%s", texts[0]);
    snprintf(path, sizeof(path), "movie\\%s.sfd", name);
    file = x2_files_system() ? zfs_open(x2_files_system(), path) : 0;
    if (file == 0) {
        result_text(result, size, "x2.debug.movie.not_found", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    zfs_close(file);
    /* The movie scene of the scripts' mpeg2 call: it plays to its end, or until it is skipped, and the field goes
     * on where it was. */
    x2_debug_action_take_frame();
    x2_GameMpeg2Play(name);
    result_text(result, size, "x2.debug.movie.done", args, 1);
    return Z_OK;
}

static int run_sound_voice(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char path[96], name[48], level[16];
    const char *args[2] = {name, level};
    ZfsFile *file;
    (void)user;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.sound.no_voice_name", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(name, sizeof(name), "%s", texts[0]);
    number_text(level, sizeof(level), values[1]);
    snprintf(path, sizeof(path), "sound\\adx\\%s.adx", name);
    for (char *c = path; *c; c++) {
        if (*c == '/')
            *c = '\\';
    }
    file = x2_files_system() ? zfs_open(x2_files_system(), path) : 0;
    if (file == 0) {
        result_text(result, size, "x2.debug.sound.no_voice", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    zfs_close(file);
    /* The scripts' adxLoad and adxPlay: the stream of the first slot at the level given, or the slot's level. */
    x2_soundSlotSetPause(0, 1);
    x2_soundSlotSetVolume(0, values[1] < 0 ? -1 : values[1], 0);
    x2_adxSetSlotFile(0, name);
    x2_soundSlotSetPause(0, 0);
    result_text(result, size, "x2.debug.sound.voice", args, 2);
    return Z_OK;
}

static int learn_kind_choices(void *user, ZdbgChoice *out, int max) {
    static const char *const names[4] = {"skill", "ether", "pair", "tree"};
    int i;
    (void)user;

    for (i = 0; i < 4 && i < max; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = 0;
    }
    return 4;
}


static void light_kind_choices_for_panel(ZdbgChoice out[5]) {
    static const char *const names[5] = {"ambient", "light1", "light2", "light3", "fourth"};
    int i;

    for (i = 0; i < 5; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = names[i];
    }
}

static void wind_choices_for_panel(ZdbgChoice out[2]) {
    static const char *const names[2] = {"directional", "point"};
    int i;

    for (i = 0; i < 2; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = names[i];
    }
}

/* ---- The panels of skills, equipment, the look and the media ---- */

static int sAbId = 1, sHpValue = -1, sEpValue = -1, sExpAmount = 1000;
static int sLearnKind = LEARN_SKILL, sLearnValue = 1, sAbSlot = 1, sAbEntry = -1;
static int sEsId = ES_FIRST, sEsSlot = 1, sEsItem = 0;

/* The kinds of learning as choices. */
static void learn_kind_labels(ZdbgChoice *out) {
    static const char *const keys[4] = {"x2.debug.abilities.kind_skill", "x2.debug.abilities.kind_ether",
                                        "x2.debug.abilities.kind_pair", "x2.debug.abilities.kind_tree"};
    int i;

    learn_kind_choices(0, out, 4);
    for (i = 0; i < 4; i++)
        out[i].label = text(keys[i]);
}

/* One row of the learning table: the name, whether the member has it and the button that gives it. */
static void learn_row(int id, int kind, int value, const char *name, int known, int entry) {
    zdbg_table_next_row();
    zdbg_table_next_column();
    zdbg_text("%s %d", name[0] ? name : text("x2.debug.items.no_name"), value);
    zdbg_table_next_column();
    if (known)
        zdbg_text_colored(0xff60e060u, "%s", text("x2.debug.abilities.yes"));
    else
        zdbg_text_colored(0xff909090u, "%s", text("x2.debug.abilities.no"));
    zdbg_table_next_column();
    zdbg_push_id(kind * 1000 + value);
    if (!known && zdbg_button(text("x2.debug.abilities.learn")))
        request("x2.learn id=%d kind=%d value=%d", id, kind, value);
    if (known && entry >= 0 && zdbg_button(text("x2.debug.abilities.put_in_slot")))
        request("x2.set_ability id=%d slot=%d entry=%d", id, sAbSlot, entry);
    zdbg_pop_id();
}

static void draw_learn_table(int id, int kind) {
    char name[64];
    int value;
    PartyMember *member = x2_ptFindRecord(id);

    if (!zdbg_begin_table("learn", 3, 240.0f))
        return;
    zdbg_table_column(text("x2.debug.abilities.name_column"));
    zdbg_table_column(text("x2.debug.abilities.learned_column"));
    zdbg_table_column(text("x2.debug.abilities.do_column"));
    zdbg_table_headers();
    if (kind == LEARN_SKILL && id >= 1 && id <= 10) {
        for (value = 1; value <= SKILL_CODE_LAST; value++)
            learn_row(id, kind, value, x2_debug_skill_name(value, name, sizeof(name)), x2_dataSkillLearnGet(id, value), -1);
    } else if (kind == LEARN_ETHER && id >= 1 && id <= 10) {
        for (value = 1; value <= ETHER_FLAG_LAST; value++)
            learn_row(id, kind, value, x2_debug_ether_name(value, name, sizeof(name)), x2_dataEtherLearnGet(id, value), -1);
    } else if (kind == LEARN_PAIR) {
        for (value = 1; value <= PAIR_LAST; value++)
            learn_row(id, kind, value, x2_debug_pair_name(value, name, sizeof(name)), x2_slotPairTest(value), -1);
    } else if (kind == LEARN_TREE && member != 0 && member->buffer != 0) {
        for (value = 0; value <= TREE_RECORD_LAST; value++) {
            const int group = value >> 5, slot = (value >> 2) & 7, sub = value & 3;

            if (group == 3 && slot >= 4)
                continue;
            learn_row(id, kind, value, x2_debug_tree_name(value, name, sizeof(name)),
                      x2_selectionSubIsTaken(member, group, slot, sub), x2_selectionRecordIndex(group, slot, sub));
        }
    }
    zdbg_end_table();
}

static void draw_abilities(void *user) {
    ZdbgChoice members[16], kinds[4], es_members[5];
    PartyMember *member;
    char name[64];
    int i;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    member_choices(members, 15);
    zdbg_combo(text("x2.debug.members.member"), members, MEMBER_ID_LAST, &sAbId);
    zdbg_separator();
    zdbg_input_int(text("x2.debug.abilities.hp"), &sHpValue);
    zdbg_input_int(text("x2.debug.abilities.ep"), &sEpValue);
    if (zdbg_button(text("x2.debug.abilities.set_hp")))
        request("x2.hp id=%d hp=%d ep=%d", sAbId, sHpValue, sEpValue);
    zdbg_tooltip(text("x2.debug.action.hp.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.button.recover")))
        zdbg_action_request("x2.recover");
    zdbg_tooltip(text("x2.debug.action.recover.help"));
    zdbg_separator();
    zdbg_input_int(text("x2.debug.abilities.exp_amount"), &sExpAmount);
    if (zdbg_button(text("x2.debug.abilities.give_exp")))
        request("x2.experience id=%d amount=%d", sAbId, sExpAmount);
    zdbg_tooltip(text("x2.debug.action.experience.help"));
    zdbg_separator();
    /* The skills in the equip list: what the member has put in each place. */
    member = sAbId >= 1 && sAbId <= MEMBER_ID_LAST ? x2_ptFindRecord(sAbId) : 0;
    zdbg_text("%s", text("x2.debug.abilities.slots"));
    if (member != 0 && member->buffer != 0 && zdbg_begin_table("slots", 3, 0)) {
        const int rows = skill_rows(member);

        zdbg_table_column(text("x2.debug.abilities.slot"));
        zdbg_table_column(text("x2.debug.abilities.name_column"));
        zdbg_table_column(text("x2.debug.abilities.do_column"));
        zdbg_table_headers();
        for (i = 0; i < rows; i++) {
            const int filled = i < member->buffer->entry_count;

            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_text("%d", i + 1);
            zdbg_table_next_column();
            if (filled) {
                x2_debug_entry_name(member->buffer->entries[i], name, sizeof(name));
                zdbg_text("%s", name[0] ? name : text("x2.debug.items.no_name"));
            } else {
                zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.abilities.empty"));
            }
            zdbg_table_next_column();
            zdbg_push_id(i);
            if (filled && zdbg_button(text("x2.debug.abilities.clear_slot")))
                request("x2.set_ability id=%d slot=%d entry=-1", sAbId, i + 1);
            zdbg_pop_id();
        }
        zdbg_end_table();
    }
    zdbg_separator();
    /* What the member has learned, of each kind, with a button for what the member lacks and, for the tree, one that
     * puts a learned skill in the slot below. */
    learn_kind_labels(kinds);
    zdbg_combo(text("x2.debug.abilities.learn_kind"), kinds, 4, &sLearnKind);
    zdbg_input_int(text("x2.debug.abilities.slot"), &sAbSlot);
    draw_learn_table(sAbId, sLearnKind);
    zdbg_tooltip(text("x2.debug.action.learn.help"));
    zdbg_input_int(text("x2.debug.abilities.entry"), &sAbEntry);
    if (zdbg_button(text("x2.debug.abilities.equip")))
        request("x2.set_ability id=%d slot=%d entry=%d", sAbId, sAbSlot, sAbEntry);
    zdbg_tooltip(text("x2.debug.action.set_ability.help"));
    zdbg_separator();
    /* The accessories of the E.S. units. */
    for (i = 0; i < 5; i++) {
        es_members[i] = members[ES_FIRST - 1 + i];
    }
    zdbg_combo(text("x2.debug.abilities.es_unit"), es_members, 5, &sEsId);
    member = x2_ptFindRecord(sEsId);
    if (member != 0 && member->buffer != 0 && zdbg_begin_table("accessories", 3, 0)) {
        zdbg_table_column(text("x2.debug.abilities.es_slot"));
        zdbg_table_column(text("x2.debug.abilities.name_column"));
        zdbg_table_column(text("x2.debug.abilities.do_column"));
        zdbg_table_headers();
        for (i = 0; i < ACCESSORY_SLOTS; i++) {
            const int filled = i < member->buffer->entry_count;

            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_text("%d", i + 1);
            zdbg_table_next_column();
            if (filled) {
                x2_debug_item_name(2, member->buffer->entries[i], name, sizeof(name));
                zdbg_text("%s (%d)", name[0] ? name : text("x2.debug.items.no_name"), member->buffer->entries[i]);
            } else {
                zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.abilities.empty"));
            }
            zdbg_table_next_column();
            zdbg_push_id(100 + i);
            if (filled && zdbg_button(text("x2.debug.abilities.clear_slot")))
                request("x2.equip_accessory id=%d slot=%d item=0", sEsId, i + 1);
            zdbg_pop_id();
        }
        zdbg_end_table();
    }
    {
        const ZdbgChoice *items;
        const int count = item_choices(2, &items);

        zdbg_input_int(text("x2.debug.abilities.es_slot"), &sEsSlot);
        if (count > 0)
            zdbg_combo(text("x2.debug.abilities.es_item"), items, count, &sEsItem);
        else
            zdbg_input_int(text("x2.debug.abilities.es_item"), &sEsItem);
    }
    if (zdbg_button(text("x2.debug.abilities.equip_es")))
        request("x2.equip_accessory id=%d slot=%d item=%d", sEsId, sEsSlot, sEsItem);
    zdbg_tooltip(text("x2.debug.action.equip_accessory.help"));
}

static int sMapR = 255, sMapG = 255, sMapB = 255;
static int sClearR, sClearG, sClearB;
static int sFogNear = 50000, sFogFar = 200000, sFogMin, sFogMax = 100, sFogR = 128, sFogG = 128, sFogB = 128;
static int sLightSet, sLightKind = 1, sLightR = 128, sLightG = 128, sLightB = 128, sLightX, sLightY = -100, sLightZ;
static int sWindKind, sWindIndex, sWindSpeed = 100, sWindX = 100, sWindY, sWindZ;
static bool sWindOn = true, sWindGlobal = true, sHold, sLayer[4];

static void draw_look(void *user) {
    static const char *const layers[4] = {"x2.debug.look.layer_actors", "x2.debug.look.layer_objects",
                                          "x2.debug.look.layer_entries", "x2.debug.look.layer_camera"};
    ZdbgChoice kinds[5], winds[2];
    unsigned held = 0;
    bool changed = false;
    int i;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    zdbg_text_wrapped("%s", text("x2.debug.look.intro"));
    if (zdbg_collapsing_header(text("x2.debug.look.map_and_clear"), true)) {
        zdbg_text("%s: %d %d %d", text("x2.debug.look.now_map"), (int)(x2_gameWork.mapColor.x * 255.0f + 0.5f),
                  (int)(x2_gameWork.mapColor.y * 255.0f + 0.5f), (int)(x2_gameWork.mapColor.z * 255.0f + 0.5f));
        zdbg_input_int(text("x2.debug.look.map_r"), &sMapR);
        zdbg_input_int(text("x2.debug.look.map_g"), &sMapG);
        zdbg_input_int(text("x2.debug.look.map_b"), &sMapB);
        if (zdbg_button(text("x2.debug.look.set_map")))
            request("x2.map_color r=%d g=%d b=%d", sMapR, sMapG, sMapB);
        zdbg_tooltip(text("x2.debug.action.map_color.help"));
        zdbg_input_int(text("x2.debug.look.clear_r"), &sClearR);
        zdbg_input_int(text("x2.debug.look.clear_g"), &sClearG);
        zdbg_input_int(text("x2.debug.look.clear_b"), &sClearB);
        if (zdbg_button(text("x2.debug.look.set_clear")))
            request("x2.clear_color r=%d g=%d b=%d", sClearR, sClearG, sClearB);
        zdbg_tooltip(text("x2.debug.action.clear_color.help"));
    }
    if (zdbg_collapsing_header(text("x2.debug.look.fog"), false)) {
        zdbg_text("%s: %d %d %d %d, %d %d %d", text("x2.debug.look.now_fog"), (int)(x2_gameWork.fogDist.x * 100.0f),
                  (int)(x2_gameWork.fogDist.y * 100.0f), (int)(x2_gameWork.fogDist.z * 100.0f),
                  (int)(x2_gameWork.fogDist.w * 100.0f), (int)x2_gameWork.fogColor.x, (int)x2_gameWork.fogColor.y,
                  (int)x2_gameWork.fogColor.z);
        zdbg_input_int(text("x2.debug.look.near"), &sFogNear);
        zdbg_input_int(text("x2.debug.look.far"), &sFogFar);
        zdbg_input_int(text("x2.debug.look.min"), &sFogMin);
        zdbg_input_int(text("x2.debug.look.max"), &sFogMax);
        zdbg_input_int(text("x2.debug.look.fog_r"), &sFogR);
        zdbg_input_int(text("x2.debug.look.fog_g"), &sFogG);
        zdbg_input_int(text("x2.debug.look.fog_b"), &sFogB);
        if (zdbg_button(text("x2.debug.look.set_fog")))
            request("x2.fog near=%d far=%d min=%d max=%d r=%d g=%d b=%d", sFogNear, sFogFar, sFogMin, sFogMax, sFogR,
                    sFogG, sFogB);
        zdbg_tooltip(text("x2.debug.action.fog.help"));
    }
    if (zdbg_collapsing_header(text("x2.debug.look.lights"), false)) {
        light_kind_choices_for_panel(kinds);
        zdbg_input_int(text("x2.debug.look.set"), &sLightSet);
        if (sLightSet >= 0 && sLightSet < 16) {
            const GameWorkLights *l = &x2_gameWork.lights;
            int k;

            zdbg_text("%s: %d %d %d", text("x2.debug.look.now_ambient"), (int)(l->ambient[sLightSet][0] * 255.0f),
                      (int)(l->ambient[sLightSet][1] * 255.0f), (int)(l->ambient[sLightSet][2] * 255.0f));
            for (k = 0; k < 3; k++)
                zdbg_text("%s %d: %d %d %d, %.2f %.2f %.2f", text("x2.debug.look.now_light"), k + 1,
                          (int)(l->color[sLightSet][k][0] * 255.0f), (int)(l->color[sLightSet][k][1] * 255.0f),
                          (int)(l->color[sLightSet][k][2] * 255.0f), (double)l->direction[sLightSet][k][0],
                          (double)l->direction[sLightSet][k][1], (double)l->direction[sLightSet][k][2]);
        }
        zdbg_combo(text("x2.debug.look.kind"), kinds, 5, &sLightKind);
        zdbg_input_int(text("x2.debug.look.light_r"), &sLightR);
        zdbg_input_int(text("x2.debug.look.light_g"), &sLightG);
        zdbg_input_int(text("x2.debug.look.light_b"), &sLightB);
        zdbg_input_int(text("x2.debug.look.dx"), &sLightX);
        zdbg_input_int(text("x2.debug.look.dy"), &sLightY);
        zdbg_input_int(text("x2.debug.look.dz"), &sLightZ);
        if (zdbg_button(text("x2.debug.look.set_light")))
            request("x2.light set=%d kind=%d r=%d g=%d b=%d dx=%d dy=%d dz=%d", sLightSet, sLightKind, sLightR, sLightG,
                    sLightB, sLightX, sLightY, sLightZ);
        zdbg_tooltip(text("x2.debug.action.light.help"));
    }
    if (zdbg_collapsing_header(text("x2.debug.look.wind"), false)) {
        wind_choices_for_panel(winds);
        zdbg_combo(text("x2.debug.look.wind_kind"), winds, 2, &sWindKind);
        zdbg_input_int(text("x2.debug.look.wind_index"), &sWindIndex);
        zdbg_checkbox(text("x2.debug.look.wind_on"), &sWindOn);
        zdbg_input_int(text("x2.debug.look.wind_speed"), &sWindSpeed);
        zdbg_input_int(text("x2.debug.look.wind_x"), &sWindX);
        zdbg_input_int(text("x2.debug.look.wind_y"), &sWindY);
        zdbg_input_int(text("x2.debug.look.wind_z"), &sWindZ);
        zdbg_checkbox(text("x2.debug.look.wind_global"), &sWindGlobal);
        if (zdbg_button(text("x2.debug.look.set_wind")))
            request("x2.wind kind=%d index=%d on=%d speed=%d dx=%d dy=%d dz=%d global=%d", sWindKind, sWindIndex,
                    sWindOn, sWindSpeed, sWindX, sWindY, sWindZ, sWindGlobal);
        zdbg_tooltip(text("x2.debug.action.wind.help"));
    }
    zdbg_separator();
    x2_debug_light_state(&held);
    sHold = held != 0;
    if (zdbg_checkbox(text("x2.debug.look.hold"), &sHold))
        request("x2.light_hold on=%d", sHold);
    zdbg_tooltip(text("x2.debug.action.light_hold.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.look.restore")))
        request("x2.light_restore");
    zdbg_tooltip(text("x2.debug.action.light_restore.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.look.actions_text")))
        request("x2.light_text form=0");
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.look.script_text")))
        request("x2.light_text form=1");
    zdbg_tooltip(text("x2.debug.action.light_text.help"));
    zdbg_separator();
    zdbg_text("%s", text("x2.debug.look.layers"));
    for (i = 0; i < 4; i++) {
        static const char *const ids[4] = {"x2.actors", "x2.objects", "x2.entries", "x2.camera"};
        bool on = zdbg_world_layer_on(ids[i]);

        if (zdbg_checkbox(text(layers[i]), &on)) {
            sLayer[i] = on;
            changed = true;
        } else {
            sLayer[i] = on;
        }
    }
    if (changed)
        request("x2.display actors=%d objects=%d entries=%d camera=%d", sLayer[0], sLayer[1], sLayer[2], sLayer[3]);
    zdbg_tooltip(text("x2.debug.action.display.help"));
}

static char sMovieName[48] = "s010100";
static char sVoiceName[48];
static int sVoiceVolume = -1;
static int sMovieChoice, sStreamChoice;

/* The names of a list of the packs as choices (the movies, the voice streams, the banks, the songs). */
static int list_choices(int kind, ZdbgChoice *out, int max) {
    return x2_debug_list(kind, out, max);
}

/* Makes the choice of a list the one whose name is typed, when there is one. */
static void follow_name(const ZdbgChoice *choices, int count, const char *name, int *choice) {
    int i;

    for (i = 0; i < count; i++) {
        if (strcmp(choices[i].name, name) == 0) {
            *choice = i;
            return;
        }
    }
}

static void draw_media(void *user) {
    static ZdbgChoice movies[256], streams[1024];
    int movie_count = list_choices(X2_DEBUG_LIST_MOVIES, movies, 256);
    int stream_count = list_choices(X2_DEBUG_LIST_STREAMS, streams, 1024);
    (void)user;

    zdbg_text_wrapped("%s", text("x2.debug.media.intro"));
    follow_name(movies, movie_count, sMovieName, &sMovieChoice);
    follow_name(streams, stream_count, sVoiceName, &sStreamChoice);
    if (movie_count > 0) {
        if (zdbg_combo(text("x2.debug.media.movie_list"), movies, movie_count, &sMovieChoice))
            snprintf(sMovieName, sizeof(sMovieName), "%s", movies[sMovieChoice].name);
    }
    zdbg_input_text(text("x2.debug.media.movie_name"), sMovieName, sizeof(sMovieName));
    if (zdbg_button(text("x2.debug.media.play_movie")) && sMovieName[0])
        request("x2.movie name=\"%s\"", sMovieName);
    zdbg_tooltip(text("x2.debug.action.movie.help"));
    zdbg_separator();
    if (stream_count > 0) {
        if (zdbg_combo(text("x2.debug.media.voice_list"), streams, stream_count, &sStreamChoice))
            snprintf(sVoiceName, sizeof(sVoiceName), "%s", streams[sStreamChoice].name);
    }
    zdbg_input_text(text("x2.debug.media.voice_name"), sVoiceName, sizeof(sVoiceName));
    zdbg_input_int(text("x2.debug.media.voice_volume"), &sVoiceVolume);
    if (zdbg_button(text("x2.debug.media.play_voice")) && sVoiceName[0])
        request("x2.sound_voice name=\"%s\" volume=%d", sVoiceName, sVoiceVolume);
    zdbg_tooltip(text("x2.debug.action.sound_voice.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.media.stop")))
        request("x2.sound_stop");
    zdbg_tooltip(text("x2.debug.action.sound_stop.help"));
    if (movie_count == 0 && stream_count == 0)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.media.no_list"));
}

/* ---- Registration of the actions ---- */

static void add(const char *id, const char *name, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point,
                unsigned flags) {
    ZdbgActionDesc a;
    char *label, *help;
    static char labels[80][64];
    static int used;

    memset(&a, 0, sizeof(a));
    label = labels[used++];
    help = labels[used++];
    snprintf(label, 64, "x2.debug.action.%s", name);
    snprintf(help, 64, "x2.debug.action.%s.help", name);
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? x2_debug_action_at_gate : 0;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

/* ---- The panels of the tester ---- */

static int sBattleSet = 1, sBattleLevel;
static bool sBattleLearn;
static char sBattleParty[16];
static bool sPilot, sStock, sIchigeki;
static int sInvincible;
static int sMemberId = 1, sLevel = 20, sExp = -1, sSkill = -1, sClass = -1;
static int sItemCategory = 1, sItemId = 1, sItemCount = 10;
static int sHours, sMinutes, sSeconds;
static int sMoney = 100000;

static void draw_battle(void *user) {
    ZdbgChoice choices[4];
    const char *wait = x2_debug_gate_wait_reason();
    (void)user;

    invincible_choices(0, choices, 4);
    choices[0].label = text("x2.debug.battle.off");
    choices[1].label = text("x2.debug.battle.party");
    choices[2].label = text("x2.debug.battle.enemy");
    choices[3].label = text("x2.debug.battle.both");
    if (x2_battle_tools_in_battle())
        zdbg_text("%s", text("x2.debug.battle.running"));
    zdbg_input_int(text("x2.debug.battle.set"), &sBattleSet);
    zdbg_input_text(text("x2.debug.battle.party_ids"), sBattleParty, sizeof(sBattleParty));
    zdbg_tooltip(text("x2.debug.battle.party_ids.help"));
    zdbg_input_int(text("x2.debug.battle.level"), &sBattleLevel);
    zdbg_tooltip(text("x2.debug.battle.level.help"));
    zdbg_checkbox(text("x2.debug.battle.learn"), &sBattleLearn);
    zdbg_tooltip(text("x2.debug.battle.learn.help"));
    if (wait)
        zdbg_begin_disabled(text(wait));
    if (zdbg_button(text("x2.debug.battle.start")))
        request("x2.battle set=%d level=%d learn=%d party=\"%s\"", sBattleSet, sBattleLevel, sBattleLearn, sBattleParty);
    zdbg_tooltip(text("x2.debug.action.battle.help"));
    if (wait)
        zdbg_end_disabled();
    zdbg_separator();
    sPilot = x2_battle_pilot_enabled() != 0;
    sInvincible = x2_battle_tools_invincible();
    sIchigeki = x2_battle_tools_ichigeki() != 0;
    sStock = x2_battle_tools_stock() != 0;
    if (zdbg_checkbox(text("x2.debug.battle.pilot"), &sPilot))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.pilot.help"));
    if (zdbg_combo(text("x2.debug.battle.invincible"), choices, 4, &sInvincible))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.invincible.help"));
    if (zdbg_checkbox(text("x2.debug.battle.ichigeki"), &sIchigeki))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.ichigeki.help"));
    if (zdbg_checkbox(text("x2.debug.battle.stock"), &sStock))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.stock.help"));
}

static void member_row(const char *label_key, const char *value) {
    zdbg_table_next_row();
    zdbg_table_next_column();
    zdbg_text("%s", text(label_key));
    zdbg_table_next_column();
    zdbg_text("%s", value);
}

static void draw_members(void *user) {
    ZdbgChoice members[16];
    int slot;
    (void)user;
    if (!x2_debug_in_game() || x2_ptState.progress == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    zdbg_combo(text("x2.debug.members.member"), members, member_choices(members, 15), &sMemberId);
    {
        const PartyMember *member = x2_ptFindRecord(sMemberId);
        const StatBlock *block = member != 0 ? x2_battleSlotGet(sMemberId) : 0;

        if (block != 0 && member->limits != 0 && zdbg_begin_table("member", 2, 0)) {
            char value[96];

            snprintf(value, sizeof(value), "%d", (int)block->expLevel);
            member_row("x2.debug.members.stat.level", value);
            snprintf(value, sizeof(value), "%d", member->limits->total_exp);
            member_row("x2.debug.members.stat.exp", value);
            snprintf(value, sizeof(value), "%d", member->limits->next_level_exp);
            member_row("x2.debug.members.stat.next", value);
            snprintf(value, sizeof(value), "%d / %d", (int)block->hp, (int)block->maxHp);
            member_row("x2.debug.members.stat.hp", value);
            snprintf(value, sizeof(value), "%d / %d", (int)block->ep, (int)block->maxEp);
            member_row("x2.debug.members.stat.ep", value);
            snprintf(value, sizeof(value), "%d / %d", member->limits->skillPoints, member->limits->classPoints);
            member_row("x2.debug.members.stat.points", value);
            zdbg_end_table();
        } else {
            zdbg_text_colored(0xff909090u, "%s", text("x2.debug.members.not_in_party"));
        }
    }
    if (zdbg_button(text("x2.debug.members.add")))
        request("x2.party_add id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.party_add.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.members.remove")))
        request("x2.party_remove id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.party_remove.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.members.leader")))
        request("x2.leader id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.leader.help"));
    zdbg_separator();
    zdbg_input_int(text("x2.debug.members.level"), &sLevel);
    if (zdbg_button(text("x2.debug.members.set_level")))
        request("x2.level id=%d level=%d", sMemberId, sLevel);
    zdbg_tooltip(text("x2.debug.action.level.help"));
    zdbg_separator();
    zdbg_input_int(text("x2.debug.members.exp"), &sExp);
    zdbg_input_int(text("x2.debug.members.skill"), &sSkill);
    zdbg_input_int(text("x2.debug.members.class"), &sClass);
    if (zdbg_button(text("x2.debug.members.set_points")))
        request("x2.points id=%d exp=%d skill=%d class=%d", sMemberId, sExp, sSkill, sClass);
    zdbg_tooltip(text("x2.debug.action.points.help"));
    zdbg_separator();
    /* The party as the slots hold it: who is in front, who is behind, and a button for each member's turn as the
     * leader. */
    zdbg_text("%s", text("x2.debug.members.party"));
    if (x2_ptState.progress != 0 && zdbg_begin_table("members_party", 4, 0)) {
        zdbg_table_column(text("x2.debug.party.slot"));
        zdbg_table_column(text("x2.debug.party.name"));
        zdbg_table_column(text("x2.debug.members.leader"));
        zdbg_table_column(text("x2.debug.members.remove"));
        zdbg_table_headers();
        for (slot = 0; slot < PARTY_SLOTS; slot++) {
            const PartyMember *member = x2_ptState.slots[slot];
            char name[48];

            if (member == 0)
                continue;
            x2_debug_member_name(member->id, name, sizeof(name));
            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_text("%d%s", slot, slot >= PARTY_FRONT_SLOTS ? " (back)" : "");
            zdbg_table_next_column();
            zdbg_text("%s (%d)", name, member->id);
            zdbg_table_next_column();
            zdbg_push_id(slot * 2);
            if (zdbg_button(text("x2.debug.members.leader")))
                request("x2.leader id=%d", member->id);
            zdbg_pop_id();
            zdbg_table_next_column();
            zdbg_push_id(slot * 2 + 1);
            if (zdbg_button(text("x2.debug.members.remove")))
                request("x2.party_remove id=%d", member->id);
            zdbg_pop_id();
        }
        zdbg_end_table();
    }
}

static void draw_items(void *user) {
    static const char *const kCategories[ITEM_CATEGORY_LAST] = {"x2.debug.items.category_1", "x2.debug.items.category_2",
                                                                "x2.debug.items.category_3", "x2.debug.items.category_4"};
    ZdbgChoice categories[ITEM_CATEGORY_LAST];
    const ZdbgChoice *items;
    char name[64];
    int i, id, count;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    zdbg_text("%s: %d G", text("x2.debug.items.money_now"), x2_msgBalanceGet());
    zdbg_input_int(text("x2.debug.param.amount"), &sMoney);
    if (zdbg_button(text("x2.debug.button.money")))
        request("x2.money amount=%d", sMoney);
    zdbg_tooltip(text("x2.debug.action.money.help"));
    zdbg_separator();
    for (i = 0; i < ITEM_CATEGORY_LAST; i++) {
        categories[i].value = i + 1;
        categories[i].name = kCategories[i];
        categories[i].label = text(kCategories[i]);
    }
    zdbg_combo(text("x2.debug.items.category"), categories, ITEM_CATEGORY_LAST, &sItemCategory);
    count = item_choices(sItemCategory, &items);
    if (count > 0)
        zdbg_combo(text("x2.debug.items.item"), items, count, &sItemId);
    else
        zdbg_input_int(text("x2.debug.items.id"), &sItemId);
    zdbg_input_int(text("x2.debug.items.count"), &sItemCount);
    if (sItemCategory >= 1 && sItemCategory <= ITEM_CATEGORY_LAST && sItemId >= 1 && sItemId <= ITEM_ID_MAX)
        zdbg_text("%s: %d", text("x2.debug.items.have"), x2_dataBoxChk(sItemCategory, sItemId));
    if (zdbg_button(text("x2.debug.items.set")))
        request("x2.item category=%d id=%d count=%d", sItemCategory, sItemId, sItemCount);
    zdbg_tooltip(text("x2.debug.action.item.help"));
    zdbg_separator();
    /* What the party holds of the box chosen. */
    zdbg_text("%s", text("x2.debug.items.held"));
    if (zdbg_begin_table("items_held", 3, 200.0f)) {
        int shown = 0;

        zdbg_table_column(text("x2.debug.items.id"));
        zdbg_table_column(text("x2.debug.items.name"));
        zdbg_table_column(text("x2.debug.items.count"));
        zdbg_table_headers();
        for (id = 1; id <= ITEM_ID_MAX && sItemCategory >= 1 && sItemCategory <= ITEM_CATEGORY_LAST; id++) {
            const int have = x2_dataBoxChk(sItemCategory, id);

            if (have <= 0)
                continue;
            x2_debug_item_name(sItemCategory, id, name, sizeof(name));
            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_push_id(id);
            if (zdbg_selectable(name[0] ? name : "-", id == sItemId))
                sItemId = id;
            zdbg_pop_id();
            zdbg_table_next_column();
            zdbg_text("%s", name[0] ? name : text("x2.debug.items.no_name"));
            zdbg_table_next_column();
            zdbg_text("%d", have);
            shown++;
        }
        zdbg_end_table();
        if (shown == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.items.none_held"));
    }
}

static void draw_time_save(void *user) {
    char now[32];
    (void)user;

    x2_debug_play_time_text(now, sizeof(now));
    zdbg_text("%s: %s", text("x2.debug.where.play_time"), now);
    zdbg_input_int(text("x2.debug.time.hours"), &sHours);
    zdbg_input_int(text("x2.debug.time.minutes"), &sMinutes);
    zdbg_input_int(text("x2.debug.time.seconds"), &sSeconds);
    if (zdbg_button(text("x2.debug.time.set")))
        request("x2.play_time h=%d m=%d s=%d", sHours, sMinutes, sSeconds);
    zdbg_tooltip(text("x2.debug.action.play_time.help"));
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x2.debug.save.intro"));
    if (zdbg_button(text("x2.debug.save.open")))
        request("x2.save");
    zdbg_tooltip(text("x2.debug.action.save.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.save.load")))
        request("x2.load");
    zdbg_tooltip(text("x2.debug.action.load.help"));
}

/* ---- The audio panel ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;

static const char *phase_name(int phase) {
    static const char *const names[] = {"off", "attack", "decay", "sustain", "release"};

    return phase >= 0 && phase < 5 ? names[phase] : "?";
}

static void peak_bar(const char *side, int peak, float *hold) {
    char line[64];
    const float level = (float)peak / 32768.0f;
    const float db = peak > 0 ? 20.0f * (float)log10((double)level) : -99.0f;

    if (level > *hold)
        *hold = level;
    else
        *hold *= 0.97f;
    snprintf(line, sizeof(line), "%s %6.1f dB  (%.0f %%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, line);
}

static void draw_audio(void *user) {
    ZaBank *bank = x2_snd_bank();
    int peak[2];
    int voices, v, stream, active = 0;
    bool only_active = sOnlyActive != 0;
    (void)user;

    if (bank == 0) {
        zdbg_text("%s", text("x2.debug.audio.none"));
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("L", peak[0], &sPeakHold[0]);
    zdbg_tooltip(text("x2.debug.audio.peak.help"));
    peak_bar("R", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("##peak", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        if (info.pulled || info.queued > 0)
            zdbg_text(text("x2.debug.audio.stream_on"), stream + 1, (double)info.queued / 48000.0);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, text("x2.debug.audio.stream_off"), stream + 1);
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text(text("x2.debug.audio.voices"), active, voices);
    if (zdbg_checkbox(text("x2.debug.audio.only_active"), &only_active))
        sOnlyActive = only_active;
    if (!zdbg_begin_table("x2voices", 6, 0))
        return;
    zdbg_table_column(text("x2.debug.audio.col.voice"));
    zdbg_table_column(text("x2.debug.audio.col.plays"));
    zdbg_table_column(text("x2.debug.audio.col.envelope"));
    zdbg_table_column(text("x2.debug.audio.col.unit"));
    zdbg_table_column(text("x2.debug.audio.col.pitch"));
    zdbg_table_column(text("x2.debug.audio.col.volume"));
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        X2SndVoice driver;
        char line[64];

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        x2_snd_lock();
        driver = v < X2_SND_VOICES ? x2_snd.voices[v] : (X2SndVoice){0};
        x2_snd_unlock();
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("slot %d, note %d, layer %d", driver.slot, driver.note, driver.layer);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "-");
        zdbg_table_next_column();
        snprintf(line, sizeof(line), "%s %.0f %%", info.active ? phase_name(info.phase) : "idle",
                 100.0 * (double)info.envelope / ZA_ENVELOPE_MAX);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 140.0f, line);
        zdbg_pop_id();
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("%d / %d%s", driver.unit, driver.channel, driver.player >= 0 ? " (song)" : "");
        else
            zdbg_text("-");
        zdbg_table_next_column();
        zdbg_text("%.2f x", info.pitch > 0 ? (double)info.pitch / (double)ZA_PITCH_UNITY : 0.0);
        zdbg_table_next_column();
        zdbg_text("%.0f %% / %.0f %%", 100.0 * fabs((double)info.volume_left) / 0x7FFF,
                  100.0 * fabs((double)info.volume_right) / 0x7FFF);
    }
    zdbg_end_table();
}

static void add_panel(const char *id, const char *title, const char *group, ZdbgAudience audience, void (*draw)(void *),
                      unsigned flags) {
    ZdbgPanelDesc desc = {0};
    static char helps[8][64];
    static int used;

    snprintf(helps[used], sizeof(helps[used]), "%s.help", title);
    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = audience;
    desc.help_key = helps[used++];
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

void x2_debug_tester_register(void) {
    static const ZdbgParam id_only[] = {{"id", ZDBG_PARAM_INT, 1, 15, 1, 0}};
    static const ZdbgParam level[] = {{"id", ZDBG_PARAM_INT, 1, 15, 1, 0}, {"level", ZDBG_PARAM_INT, 1, LEVEL_MAX, 20, 0}};
    static const ZdbgParam points[] = {
        {"id", ZDBG_PARAM_INT, 1, 15, 1, 0},
        {"exp", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"skill", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"class", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
    };
    static const ZdbgParam item[] = {
        {"category", ZDBG_PARAM_INT, 1, ITEM_CATEGORY_LAST, 1, 0},
        {"id", ZDBG_PARAM_INT, 0, ITEM_ID_MAX, 1, 0},
        {"count", ZDBG_PARAM_INT, 0, ITEM_COUNT_MAX, 10, 0},
    };
    static const ZdbgParam play_time[] = {
        {"h", ZDBG_PARAM_INT, 0, PLAY_HOURS_MAX, 0, 0},
        {"m", ZDBG_PARAM_INT, 0, 59, 0, 0},
        {"s", ZDBG_PARAM_INT, 0, 59, 0, 0},
    };
    static const ZdbgParam battle[] = {{"set", ZDBG_PARAM_INT, 0, ENEMY_SET_MAX, 1, 0},
                                       {"level", ZDBG_PARAM_INT, 0, LEVEL_MAX, 0, 0},
                                       {"learn", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
                                       {"party", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
    static const ZdbgParam switches[] = {
        {"pilot", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"invincible", ZDBG_PARAM_CHOICE, 0, 0, X2_INVINCIBLE_NONE, invincible_choices},
        {"ichigeki", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"stock", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
    };
    static const ZdbgParam effect[] = {
        {"bank", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"slot", ZDBG_PARAM_INT, 1, 21, SOUND_SLOT, 0},
        {"note", ZDBG_PARAM_INT, 0, 127, 1, 0},
    };
    static const ZdbgParam music[] = {{"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
    static const ZdbgParam hp[] = {
        {"id", ZDBG_PARAM_INT, 1, 15, 1, 0},
        {"hp", ZDBG_PARAM_INT, -1, 99999999, -1, 0},
        {"ep", ZDBG_PARAM_INT, -1, 9999, -1, 0},
    };
    static const ZdbgParam experience[] = {
        {"id", ZDBG_PARAM_INT, 1, 15, 1, 0},
        {"amount", ZDBG_PARAM_INT, 1, EXPERIENCE_CAP, 1000, 0},
    };
    static const ZdbgParam learn[] = {
        {"id", ZDBG_PARAM_INT, 1, 10, 1, 0},
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, LEARN_SKILL, learn_kind_choices},
        {"value", ZDBG_PARAM_INT, 0, ETHER_FLAG_LAST, 1, 0},
    };
    static const ZdbgParam set_ability[] = {
        {"id", ZDBG_PARAM_INT, 1, 10, 1, 0},
        {"slot", ZDBG_PARAM_INT, 1, SKILL_SLOTS_MAX, 1, 0},
        {"entry", ZDBG_PARAM_INT, -1, EQUIP_ENTRY_LAST, -1, 0},
    };
    static const ZdbgParam equip_accessory[] = {
        {"id", ZDBG_PARAM_INT, ES_FIRST, ES_LAST, ES_FIRST, 0},
        {"slot", ZDBG_PARAM_INT, 1, ACCESSORY_SLOTS, 1, 0},
        {"item", ZDBG_PARAM_INT, 0, ACCESSORY_ID_LAST, 0, 0},
    };
    static const ZdbgParam movie[] = {{"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};
    static const ZdbgParam voice[] = {
        {"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"volume", ZDBG_PARAM_INT, -1, 127, -1, 0},
    };

    add("x2.party_add", "party_add", id_only, 1, run_party_add, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.party_remove", "party_remove", id_only, 1, run_party_remove, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.leader", "leader", id_only, 1, run_leader, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.level", "level", level, 2, run_level, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.points", "points", points, 4, run_points, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.item", "item", item, 3, run_item, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.play_time", "play_time", play_time, 3, run_play_time, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.save", "save", 0, 0, run_save, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.load", "load", 0, 0, run_load, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.battle", "battle", battle, 4, run_battle, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    /* The switches touch no record of the game: they run between two frames. */
    add("x2.battle_switches", "battle_switches", switches, 4, run_switches, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_effect", "sound_effect", effect, 3, run_sound_effect, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_music", "sound_music", music, 1, run_sound_music, ZDBG_AT_ANY_FRAME, 0);
    add("x2.hp", "hp", hp, 3, run_hp, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.experience", "experience", experience, 2, run_experience, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.learn", "learn", learn, 3, run_learn, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.set_ability", "set_ability", set_ability, 3, run_set_ability, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.equip_accessory", "equip_accessory", equip_accessory, 3, run_equip_accessory, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.movie", "movie", movie, 1, run_movie, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.sound_voice", "sound_voice", voice, 2, run_sound_voice, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_stop", "sound_stop", 0, 0, run_sound_stop, ZDBG_AT_ANY_FRAME, 0);

    add_panel("x2.battle", "x2.debug.panel.battle", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_battle, ZDBG_CHANGES_GAME);
    add_panel("x2.members", "x2.debug.panel.members", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_members, ZDBG_CHANGES_GAME);
    add_panel("x2.items", "x2.debug.panel.items", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_items, ZDBG_CHANGES_GAME);
    add_panel("x2.time_save", "x2.debug.panel.time_save", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_time_save,
              ZDBG_CHANGES_GAME);
    add_panel("x2.abilities", "x2.debug.panel.abilities", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_abilities,
              ZDBG_CHANGES_GAME);
    add_panel("x2.look", "x2.debug.panel.look", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_look, ZDBG_CHANGES_GAME);
    add_panel("x2.media", "x2.debug.panel.media", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_media, ZDBG_CHANGES_GAME);
    add_panel("x2.audio", "x2.debug.panel.audio", ZDBG_GROUP_SOUND, ZDBG_FOR_DEVELOPER, draw_audio, 0);
}
